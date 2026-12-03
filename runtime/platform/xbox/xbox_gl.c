/* Xbox graphics on OpenGL ES 1.1, through the nxdk-gles11 port, which drives the graphics
 * chip (the NV2A) with its own command buffer.
 *
 * The chip transforms, clips and fogs by itself. A baked vertex is the PC's (position,
 * texture coordinates, colour as bytes r, g, b, a), which the chip reads as it is. It reads
 * vertices from memory that is physically contiguous, which the package is not: the port
 * copies the vertices of every draw into such memory first, into a ring that is used up
 * in two frames (its size is set in the Makefile).
 *
 * Textures are 16-bit and padded to powers of two, in the formats the chip has; the port
 * swizzles them into its own memory when they are loaded.
 *
 * Quads, the ones on the screen and the particles, are collected and drawn together while
 * nothing about the state changes between them: one draw for a line of text instead of
 * one per letter. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GLES/gl.h>
#include <hal/video.h>

#include "gles_private.h" /* nxdk-gles11's context: its staging ring, see staging_room */

/* The register that says which buffer the screen shows (the NV2A's PCRTC_START). */
#define PCRTC_START_REG (*(volatile uint32_t *)0xFD600800u)

#include "../../core/rr_platform.h"
#include "xbox_gfx.h"

#define MAX_TEXTURES    256
#define MAX_TRANSLUCENT 256
#define MAX_BATCH       1024 /* quads drawn together at most */
#define STATE_UNKNOWN   0xFFFFFFFFu

enum { CULL_NONE, CULL_BACK, CULL_FRONT };

/* What the model-view matrix holds. */
enum { MODEL_OTHER, MODEL_VIEW, MODEL_SCREEN };

typedef struct {
    GLuint name;  /* 0: free slot */
    bool   clamp; /* its wrap mode is clamp, not repeat */
} Texture;

/* The PC's vertex layout, for the quads. */
typedef struct {
    float   pos[3];
    float   uv[2];
    uint8_t rgba[4];
} QuadVertex;

typedef struct {
    const RRPkgMesh    *mesh;
    const RRPkgSurface *surface;
    const uint32_t     *textures;
    RRMat34             world;
    float               distance; /* squared, from the camera to the middle of the mesh */
} Translucent;

static Texture g_textures[MAX_TEXTURES];

static uint32_t g_state;         /* see set_state; STATE_UNKNOWN: not known */
static uint32_t g_state_texture; /* handle + 1, 0 for none */
static int      g_model;
static bool     g_in_2d;

static GLfloat g_view[16]; /* column by column, as OpenGL takes it */
static float   g_eye[3];
static bool    g_fog;

static Translucent g_translucent[MAX_TRANSLUCENT];
static uint16_t    g_translucent_order[MAX_TRANSLUCENT];
static uint32_t    g_translucent_count;

static QuadVertex g_batch[MAX_BATCH * 6];
static uint32_t   g_batch_vertices;

bool xbox_gfx_init(void)
{
    if (!XVideoSetMode(RR_SCREEN_WIDTH, RR_SCREEN_HEIGHT, 32, REFRESH_DEFAULT)) {
        rr_set_error("the video mode %d x %d is not available", RR_SCREEN_WIDTH, RR_SCREEN_HEIGHT);
        return false;
    }
    glContextInit(RR_SCREEN_WIDTH, RR_SCREEN_HEIGHT);
    glViewport(0, 0, RR_SCREEN_WIDTH, RR_SCREEN_HEIGHT);

    /* The colour of a pixel is the vertex colour, times the texture if there is one. The
     * lighting is baked into the vertex colours, so the chip's own lights stay off. */
    glDisable(GL_LIGHTING);
    glShadeModel(GL_SMOOTH);
    glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, (GLfloat)GL_MODULATE);
    /* Front faces are counter-clockwise, as in Godot. Culling on and off again: the port's
     * start state says it is off without telling the chip, which pbkit left culling, so a
     * plain glDisable changes nothing. A scene of quads only never switches it itself, and
     * mirrored sprites (turned the other way round on the screen) went missing. */
    glFrontFace(GL_CCW);
    glEnable(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    glDepthFunc(GL_LEQUAL);
    /* Punch-through: a pixel is drawn from half the alpha on, and only then written to
     * the depth. */
    glAlphaFunc(GL_GEQUAL, 0.5f);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    g_state = STATE_UNKNOWN;
    return true;
}

void xbox_gfx_shutdown(void)
{
    glFinish();
}

/* Before a draw: room in the port's staging ring, where it copies the draw's vertex arrays
 * for the chip, which reads them from contiguous memory.
 * - Each draw's vertices start on a page of their own. In xemu a draw now and then got the
 *   vertices that had been at its place in the ring before, when the next draw's were
 *   written into the page the chip was still reading for the last one: sprites and the
 *   2D world jumped for a frame. (The MonoGame Homebrew Toolkit met the same.)
 * - When a draw does not fit, the ring starts again at the front here, after the chip has
 *   drawn everything it was given. The port starts again by itself without waiting. And
 *   with a margin: the port checks the room against the exact size and then takes the size
 *   rounded up to 32 bytes, and where that difference decides, the draw is dropped. */
static void staging_room(size_t bytes, int arrays)
{
    arena_t *arena = &gliGetContext()->staging_arena;

    arena->used = (arena->used + 4095u) & ~(size_t)4095u;
    if (arena->used > arena->size) {
        arena->used = arena->size;
    }
    if (arena_available(arena) < bytes + (size_t)arrays * 64u) {
        glFinish();
        arena_reset(arena);
    }
}

/* --- quads that wait to be drawn together --------------------------------------------- */

static void flush_batch(void)
{
    if (g_batch_vertices == 0) {
        return;
    }
    staging_room((size_t)g_batch_vertices * sizeof(QuadVertex), 3);
    glVertexPointer(3, GL_FLOAT, sizeof(QuadVertex), g_batch[0].pos);
    glTexCoordPointer(2, GL_FLOAT, sizeof(QuadVertex), g_batch[0].uv);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(QuadVertex), g_batch[0].rgba);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)g_batch_vertices);
    g_batch_vertices = 0;
}

/* Adds a quad to the batch: corners top left, top right, bottom right, bottom left, as
 * x,y,z triples (`xyz`) or as x,y pairs at depth 0 (`xy`), and their texture coordinates. */
static void batch_quad(const float *xyz, const float *xy, const float *uv, uint32_t rgba)
{
    /* Two triangles, both counter-clockwise on the screen in 2D. */
    static const int corners[6] = { 0, 3, 1, 1, 3, 2 };
    int              i;

    if (g_batch_vertices + 6u > MAX_BATCH * 6u) {
        flush_batch();
    }
    for (i = 0; i < 6; i++) {
        const int   c = corners[i];
        QuadVertex *v = &g_batch[g_batch_vertices++];

        if (xyz != NULL) {
            v->pos[0] = xyz[c * 3];
            v->pos[1] = xyz[c * 3 + 1];
            v->pos[2] = xyz[c * 3 + 2];
        } else {
            v->pos[0] = xy[c * 2];
            v->pos[1] = xy[c * 2 + 1];
            v->pos[2] = 0.0f;
        }
        v->uv[0] = uv != NULL ? uv[c * 2] : 0.0f;
        v->uv[1] = uv != NULL ? uv[c * 2 + 1] : 0.0f;
        v->rgba[0] = (uint8_t)(rgba >> 24);
        v->rgba[1] = (uint8_t)(rgba >> 16);
        v->rgba[2] = (uint8_t)(rgba >> 8);
        v->rgba[3] = (uint8_t)rgba;
    }
}

/* --- state --------------------------------------------------------------------------- */

/* Puts the chip into the state for what is drawn next. `texture` is a handle or
 * RR_NONE32; `clamp` keeps the texture from repeating (the sky, whose edges would show
 * the other side of the picture). Quads that wait are drawn first if anything changes. */
static void set_state(uint32_t texture, uint8_t blend, bool depth_test, bool depth_write,
                      int cull, bool fog, bool clamp)
{
    Texture *t = texture < MAX_TEXTURES && g_textures[texture].name != 0 ? &g_textures[texture] : NULL;
    const uint32_t tex = t != NULL ? texture + 1u : 0u;
    const uint32_t state = (uint32_t)blend | (depth_test ? 4u : 0u) | (depth_write ? 8u : 0u) |
                           ((uint32_t)cull << 4) | (fog ? 64u : 0u) | (tex != 0 ? 256u : 0u);
    const uint32_t changed = g_state ^ state;
    const bool     all = g_state == STATE_UNKNOWN;

    if (changed == 0 && tex == g_state_texture && (t == NULL || t->clamp == clamp)) {
        return;
    }
    flush_batch();
    if (all || (changed & 3u) != 0) {
        if (blend == RR_BLEND_TRANSLUCENT) {
            glEnable(GL_BLEND);
        } else {
            glDisable(GL_BLEND);
        }
        if (blend == RR_BLEND_PUNCH_THROUGH) {
            glEnable(GL_ALPHA_TEST);
        } else {
            glDisable(GL_ALPHA_TEST);
        }
    }
    if (all || (changed & 4u) != 0) {
        if (depth_test) {
            glEnable(GL_DEPTH_TEST);
        } else {
            glDisable(GL_DEPTH_TEST);
        }
    }
    if (all || (changed & 8u) != 0) {
        glDepthMask(depth_write ? GL_TRUE : GL_FALSE);
    }
    if (all || (changed & 0x30u) != 0) {
        if (cull == CULL_NONE) {
            glDisable(GL_CULL_FACE);
        } else {
            glEnable(GL_CULL_FACE);
            glCullFace(cull == CULL_BACK ? GL_BACK : GL_FRONT);
        }
    }
    if (all || (changed & 64u) != 0) {
        if (fog) {
            glEnable(GL_FOG);
        } else {
            glDisable(GL_FOG);
        }
    }
    if (all || (changed & 256u) != 0) {
        if (tex != 0) {
            glEnable(GL_TEXTURE_2D);
        } else {
            glDisable(GL_TEXTURE_2D);
        }
    }
    if (t != NULL) {
        if (all || tex != g_state_texture) {
            glBindTexture(GL_TEXTURE_2D, t->name);
        }
        if (t->clamp != clamp) {
            const GLfloat wrap = (GLfloat)(clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
            t->clamp = clamp;
        }
    }
    g_state = state;
    g_state_texture = tex;
}

/* The transform of what is drawn next; NULL for things that are in world space. */
static void set_model(const RRMat34 *world)
{
    if (world == NULL) {
        if (g_model != MODEL_VIEW) {
            flush_batch();
            glLoadMatrixf(g_view);
            g_model = MODEL_VIEW;
        }
    } else {
        const float  *m = world->m;
        const GLfloat model[16] = { m[0], m[1], m[2],  0.0f, m[3], m[4],  m[5],  0.0f,
                                    m[6], m[7], m[8],  0.0f, m[9], m[10], m[11], 1.0f };
        flush_batch();
        glLoadMatrixf(g_view);
        glMultMatrixf(model);
        g_model = MODEL_OTHER;
    }
}

/* --- frame --------------------------------------------------------------------------- */

void rr_gfx_begin_frame(uint32_t clear_rgba)
{
    g_state = STATE_UNKNOWN;
    g_state_texture = 0;
    g_model = MODEL_OTHER;
    g_translucent_count = 0;
    g_batch_vertices = 0;
    g_fog = false;
    g_in_2d = false;

    /* The depth is only cleared where it may be written. */
    glDepthMask(GL_TRUE);
    glClearColor((float)(clear_rgba >> 24) * (1.0f / 255.0f),
                 (float)((clear_rgba >> 16) & 0xFFu) * (1.0f / 255.0f),
                 (float)((clear_rgba >> 8) & 0xFFu) * (1.0f / 255.0f), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void rr_gfx_set_camera(const RRMat34 *world, float fov_y_degrees, float z_near, float z_far,
                       float ortho_size)
{
    const float *m = world->m;
    const float  aspect = (float)RR_SCREEN_WIDTH / (float)RR_SCREEN_HEIGHT;
    int          i, k;

    flush_batch();
    /* The rows of the view matrix are the unit axes of the camera; it looks along -Z. */
    for (i = 0; i < 3; i++) {
        const float *a = &m[i * 3];
        const float  length = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        const float  inv = length > 0.0f ? 1.0f / length : 0.0f;
        float        t = 0.0f;

        for (k = 0; k < 3; k++) {
            g_view[k * 4 + i] = a[k] * inv;
            t -= a[k] * inv * m[9 + k];
        }
        g_view[12 + i] = t;
    }
    g_view[3] = g_view[7] = g_view[11] = 0.0f;
    g_view[15] = 1.0f;

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    if (ortho_size > 0.0f) {
        const float half = ortho_size * 0.5f;
        glOrthof(-half * aspect, half * aspect, -half, half, z_near, z_far);
    } else {
        const float half_height = z_near * tanf(fov_y_degrees * (3.14159265f / 360.0f));
        const float half_width = half_height * aspect;
        glFrustumf(-half_width, half_width, -half_height, half_height, z_near, z_far);
    }
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(g_view);
    g_model = MODEL_VIEW;
    g_eye[0] = m[9];
    g_eye[1] = m[10];
    g_eye[2] = m[11];
    g_in_2d = false;
}

/* The chip's exponential fog, 1 - exp(-density * depth), is Godot's. */
void rr_gfx_set_fog(const RRPkgEnvironmentNode *environment)
{
    const RRPkgEnvironmentNode *e = environment;
    GLfloat                     color[4];

    flush_batch();
    g_fog = e != NULL && e->fog_enabled;
    if (!g_fog) {
        return;
    }
    color[0] = (float)(e->fog_color >> 24) * (1.0f / 255.0f);
    color[1] = (float)((e->fog_color >> 16) & 0xFFu) * (1.0f / 255.0f);
    color[2] = (float)((e->fog_color >> 8) & 0xFFu) * (1.0f / 255.0f);
    color[3] = 1.0f;
    glFogfv(GL_FOG_COLOR, color);
    if (e->fog_mode == RR_FOG_DEPTH) {
        glFogf(GL_FOG_MODE, (GLfloat)GL_LINEAR);
        glFogf(GL_FOG_START, e->fog_begin);
        glFogf(GL_FOG_END, e->fog_end > e->fog_begin ? e->fog_end : e->fog_begin + 0.001f);
    } else {
        glFogf(GL_FOG_MODE, (GLfloat)GL_EXP);
        glFogf(GL_FOG_DENSITY, e->fog_density);
    }
}

/* --- drawing ------------------------------------------------------------------------- */

/* The triangles of a surface's strips as one list of vertex numbers, in g_indices. The
 * exporter's strips are often short, a few vertices each; a draw per strip would cost the
 * port a copy of the vertices and a new set of pointers for the chip each time, which is
 * what made frames late. One list draws the whole surface at once. False if there is no
 * memory for the list. */
static uint16_t *g_indices;
static uint32_t  g_index_count, g_index_room;

static bool strip_triangles(const uint16_t *strips, uint32_t strip_count)
{
    uint32_t i, k, first = 0, need = 0;

    for (i = 0; i < strip_count; i++) {
        need += strips[i] >= 3 ? (strips[i] - 2u) * 3u : 0u;
    }
    if (need > g_index_room) {
        uint16_t *more = (uint16_t *)realloc(g_indices, need * sizeof(uint16_t));
        if (more == NULL) {
            return false;
        }
        g_indices = more;
        g_index_room = need;
    }
    g_index_count = 0;
    for (i = 0; i < strip_count; i++) {
        /* Every second triangle of a strip is wound the other way round; it is turned
         * back so that all of them face the way the strip does. */
        for (k = 0; k + 2u < strips[i]; k++) {
            const uint16_t a = (uint16_t)(first + k);
            g_indices[g_index_count++] = (k & 1u) == 0 ? a : (uint16_t)(a + 1u);
            g_indices[g_index_count++] = (k & 1u) == 0 ? (uint16_t)(a + 1u) : a;
            g_indices[g_index_count++] = (uint16_t)(a + 2u);
        }
        first += strips[i];
    }
    return true;
}

static void draw_surface(const RRPkgMesh *mesh, const RRPkgSurface *surf, const RRMat34 *world,
                         const uint32_t *textures, bool depth_write)
{
    const float *m = world->m;
    /* A mirroring transform turns the faces round on the screen. */
    const float  det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) +
                       m[2] * (m[3] * m[7] - m[4] * m[6]);
    const uint16_t   *strips = rr_surface_strips(mesh, surf);
    const RRVertexPC *v = (const RRVertexPC *)rr_surface_verts(mesh, surf);
    GLint             first = 0;
    uint32_t          i;

    set_model(world);
    set_state(surf->texture != RR_NONE32 ? textures[surf->texture] : RR_NONE32, surf->blend, true,
              depth_write, det < 0.0f ? CULL_FRONT : CULL_BACK, g_fog, false);
    glVertexPointer(3, GL_FLOAT, sizeof(RRVertexPC), v->pos);
    glTexCoordPointer(2, GL_FLOAT, sizeof(RRVertexPC), v->uv);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(RRVertexPC), v->rgba);
    if (surf->strip_count > 1 && surf->vertex_count <= 65536u && strip_triangles(strips, surf->strip_count)) {
        /* The port copies the vertices from the first to the highest index: all of them. */
        staging_room((size_t)surf->vertex_count * sizeof(RRVertexPC), 3);
        glDrawElements(GL_TRIANGLES, (GLsizei)g_index_count, GL_UNSIGNED_SHORT, g_indices);
        return;
    }
    for (i = 0; i < surf->strip_count; i++) {
        if (strips[i] >= 3) {
            staging_room((size_t)strips[i] * sizeof(RRVertexPC), 3);
            glDrawArrays(GL_TRIANGLE_STRIP, first, strips[i]);
        }
        first += strips[i];
    }
}

/* Translucent surfaces are not drawn where they come in the tree: as in Godot they wait
 * until everything solid is there, and are then drawn from the far ones to the near ones
 * without writing the depth, so that what is behind or inside one stays visible. */
void rr_gfx_draw_mesh(const RRPkgMesh *mesh, const RRMat34 *world, const uint32_t *textures)
{
    uint32_t s;
    int      k;

    for (s = 0; s < mesh->surface_count; s++) {
        const RRPkgSurface *surf = &mesh->surfaces[s];

        if (surf->blend == RR_BLEND_TRANSLUCENT && g_translucent_count < MAX_TRANSLUCENT) {
            Translucent *t = &g_translucent[g_translucent_count++];
            const float *m = world->m, *c = mesh->center;
            t->mesh     = mesh;
            t->surface  = surf;
            t->textures = textures;
            t->world    = *world;
            t->distance = 0.0f;
            for (k = 0; k < 3; k++) {
                const float d = m[k] * c[0] + m[3 + k] * c[1] + m[6 + k] * c[2] + m[9 + k] - g_eye[k];
                t->distance += d * d;
            }
        } else {
            draw_surface(mesh, surf, world, textures, true);
        }
    }
}

/* Draws the translucent surfaces that were held back. Called when the meshes of the
 * frame are through: before the first particle, or at the end of the 3D part. */
static void draw_translucent(void)
{
    uint32_t i, k;

    for (i = 0; i < g_translucent_count; i++) {
        /* Sorted by insertion, the furthest first; equal ones stay in tree order. */
        for (k = i; k > 0 && g_translucent[g_translucent_order[k - 1]].distance < g_translucent[i].distance; k--) {
            g_translucent_order[k] = g_translucent_order[k - 1];
        }
        g_translucent_order[k] = (uint16_t)i;
    }
    for (i = 0; i < g_translucent_count; i++) {
        const Translucent *t = &g_translucent[g_translucent_order[i]];
        draw_surface(t->mesh, t->surface, &t->world, t->textures, false);
    }
    g_translucent_count = 0;
}

void rr_gfx_mesh_changed(const RRPkgMesh *mesh, uint32_t size)
{
    /* The vertices are copied for the chip each time they are drawn. */
    (void)mesh;
    (void)size;
}

void rr_gfx_draw_sky(uint32_t texture, const float *xyz, const float *uv)
{
    /* Neither tested against the depth nor written to it, so the meshes that follow cover
     * the sky wherever they are. */
    set_model(NULL);
    set_state(texture, RR_BLEND_OPAQUE, false, false, CULL_NONE, false, true);
    batch_quad(xyz, NULL, uv, 0xFFFFFFFFu);
    flush_batch();
}

void rr_gfx_draw_quad_3d(uint32_t texture, const float *xyz, const float *uv, uint32_t rgba)
{
    if (g_translucent_count != 0) {
        draw_translucent();
    }
    /* Particles are tested against the depth buffer but do not write to it, so they do
     * not cut holes into each other. */
    set_model(NULL);
    set_state(texture, RR_BLEND_TRANSLUCENT, true, false, CULL_NONE, g_fog, false);
    batch_quad(xyz, NULL, texture != RR_NONE32 ? uv : NULL, rgba);
}

void rr_gfx_begin_2d(void)
{
    if (g_translucent_count != 0) {
        draw_translucent();
    }
    flush_batch();
    g_fog = false;
    /* Screen pixels, Y down. */
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthof(0.0f, (float)RR_SCREEN_WIDTH, (float)RR_SCREEN_HEIGHT, 0.0f, -1.0f, 1.0f);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    g_model = MODEL_SCREEN;
    g_in_2d = true;
}

void rr_gfx_draw_quad(uint32_t texture, const float *xy, const float *uv, uint32_t rgba)
{
    if (!g_in_2d) {
        rr_gfx_begin_2d();
    }
    /* Without a depth test every quad lies over what was drawn before it. */
    set_state(texture, RR_BLEND_TRANSLUCENT, false, false, CULL_NONE, false, false);
    batch_quad(NULL, xy, texture != RR_NONE32 ? uv : NULL, rgba);
}

void rr_gfx_end_frame(void)
{
    if (g_translucent_count != 0) {
        draw_translucent(); /* a scene without a 2D pass */
    }
    flush_batch();
    /* Waits for the picture to be shown (on the next vertical blank) and starts the next. */
    {
        const uint32_t drawn = (uint32_t)(uintptr_t)pb_back_buffer() & 0x03FFFFFFu;

        glFlipNV2A();
        /* pbkit shows a finished picture only from its interrupt routine, at the vertical
         * blank. When the blank comes while its DPC runs with the interrupts held back, the
         * DPC sees it anyway and counts the picture as shown, which it never was: in xemu
         * one picture in 28 was lost so, and the screen stayed on the one before, so that
         * a moving 2D world jumped back and forth. The picture is put on the screen here
         * then; pbkit has passed its buffer on already, so nothing draws into it. */
        if ((PCRTC_START_REG & 0x03FFFFFFu) != drawn) {
            PCRTC_START_REG = drawn;
        }
    }
    xbox_frame_done();
}

/* --- textures ------------------------------------------------------------------------ */

uint32_t rr_gfx_texture_load(const RRPkgTexture *texture)
{
    GLenum   format, type;
    GLfloat  filter;
    uint32_t i;

    /* The port takes the 16-bit pixels as they are; its 4_4_4_4 and 5_5_5_1 are the
     * chip's A4R4G4B4 and A1R5G5B5, which the package's formats are. */
    switch (texture->format) {
    case RR_TEX_RGBA8888: format = GL_RGBA; type = GL_UNSIGNED_BYTE; break;
    case RR_TEX_RGB565:   format = GL_RGB;  type = GL_UNSIGNED_SHORT_5_6_5; break;
    case RR_TEX_ARGB1555: format = GL_RGBA; type = GL_UNSIGNED_SHORT_5_5_5_1; break;
    case RR_TEX_ARGB4444: format = GL_RGBA; type = GL_UNSIGNED_SHORT_4_4_4_4; break;
    default:              return RR_NONE32;
    }
    for (i = 0; i < MAX_TEXTURES; i++) {
        Texture *t = &g_textures[i];
        if (t->name == 0) {
            flush_batch();
            filter = (GLfloat)(texture->filter == RR_FILTER_NEAREST ? GL_NEAREST : GL_LINEAR);
            glGenTextures(1, &t->name);
            glBindTexture(GL_TEXTURE_2D, t->name);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLfloat)GL_REPEAT);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLfloat)GL_REPEAT);
            t->clamp = false;
            glGetError();
            glTexImage2D(GL_TEXTURE_2D, 0, (GLint)format, texture->width, texture->height, 0, format, type,
                         texture + 1);
            g_state = STATE_UNKNOWN; /* the texture that is bound has changed */
            if (glGetError() != GL_NO_ERROR) {
                printf("retro: no memory for a texture of %u x %u\n", (unsigned)texture->width,
                       (unsigned)texture->height);
                glDeleteTextures(1, &t->name);
                t->name = 0;
                return RR_NONE32;
            }
            return i;
        }
    }
    printf("retro: more than %d textures, one is missing\n", MAX_TEXTURES);
    return RR_NONE32;
}

void rr_gfx_texture_unload(uint32_t handle)
{
    if (handle < MAX_TEXTURES && g_textures[handle].name != 0) {
        flush_batch();
        /* What is still on its way to the screen may use the texture. */
        glFinish();
        glDeleteTextures(1, &g_textures[handle].name);
        g_textures[handle].name = 0;
        g_state = STATE_UNKNOWN;
    }
}
