/* Godot's nodes in C: see gd_api.h. */
#include "gd_api.h"

#include <string.h>

#include "rr_platform.h"

void gd_randomize(void)
{
    gd_seed(rr_plat_time_us());
}

/* --- nodes ------------------------------------------------------------------------------ */

#define NEED(n, what)                                                \
    do {                                                             \
        if ((n) == NULL) {                                           \
            gd_fail("%s of a node that is null", (what));            \
        }                                                            \
    } while (0)

Node *gd_get_node(Node *from, const char *path, bool required)
{
    Node       *at = from;
    const char *p = path;

    NEED(from, "get_node");
    if (path[0] == '/') {
        gd_fail("get_node('%s'): absolute paths are not supported", path);
    }
    while (at != NULL && *p != '\0') {
        const char  *end = strchr(p, '/');
        const size_t length = end != NULL ? (size_t)(end - p) : strlen(p);

        if (length == 2 && p[0] == '.' && p[1] == '.') {
            at = at->parent;
        } else if (!(length == 1 && p[0] == '.') && length > 0) {
            Node *child = NULL;
            while ((child = rr_node_child(at, child)) != NULL) {
                if (child->name != NULL && strlen(child->name) == length && memcmp(child->name, p, length) == 0) {
                    break;
                }
            }
            at = child;
        }
        p += length;
        if (*p == '/') {
            p++;
        }
    }
    if (at == NULL && required) {
        gd_fail("node '%s' not found from '%s'", path, from->name != NULL ? from->name : "?");
    }
    return at;
}

void *gd_component(Node *node, const char *type)
{
    void *data;
    NEED(node, type);
    data = rr_node_component(node, type);
    if (data == NULL) {
        gd_fail("node '%s' has no script %s", node->name != NULL ? node->name : "?", type);
    }
    return data;
}

static GdTransform *local_of(Node *n)
{
    return (GdTransform *)(void *)&n->local;
}

/* Godot keeps the rotation of a Node3D as the angles that were set, and works them out of
 * the basis only when the basis was changed in another way: a wheel turned by
 * `rotation.x += speed` goes on past half a turn. Here the angles and the scale are kept
 * per node with the basis they were made for; a node whose basis is no longer that one
 * has them worked out again. */
typedef struct {
    const Node *node;
    GdBasis     basis;
    GdVec3      euler, scale;
} EulerCache;

static EulerCache g_euler[256];

static EulerCache *euler_of(Node *n)
{
    const uintptr_t key = (uintptr_t)n;
    EulerCache     *c = &g_euler[((key >> 4) ^ (key >> 12)) & 255u];

    if (c->node != n || memcmp(&c->basis, &local_of(n)->basis, sizeof(GdBasis)) != 0) {
        c->node  = n;
        c->basis = local_of(n)->basis;
        c->euler = gd_basis_get_euler(c->basis);
        c->scale = gd_basis_get_scale(c->basis);
    }
    return c;
}

static void set_euler_scale(Node *n, GdVec3 euler, GdVec3 scale)
{
    EulerCache *c = euler_of(n);
    GdBasis     b = gd_basis_from_euler(euler);

    b.x                 = gd_v3_scale(b.x, scale.x);
    b.y                 = gd_v3_scale(b.y, scale.y);
    b.z                 = gd_v3_scale(b.z, scale.z);
    local_of(n)->basis  = b;
    c->basis            = b;
    c->euler            = euler;
    c->scale            = scale;
}

GdVec3 gd_get_position(Node *n)
{
    NEED(n, "position");
    return local_of(n)->origin;
}

void gd_set_position(Node *n, GdVec3 v)
{
    NEED(n, "position");
    local_of(n)->origin = v;
}

GdVec3 gd_get_rotation(Node *n)
{
    NEED(n, "rotation");
    return euler_of(n)->euler;
}

void gd_set_rotation(Node *n, GdVec3 v)
{
    NEED(n, "rotation");
    set_euler_scale(n, v, euler_of(n)->scale);
}

GdVec3 gd_get_scale(Node *n)
{
    NEED(n, "scale");
    return euler_of(n)->scale;
}

void gd_set_scale(Node *n, GdVec3 v)
{
    NEED(n, "scale");
    set_euler_scale(n, euler_of(n)->euler, v);
}

GdBasis gd_get_basis(Node *n)
{
    NEED(n, "basis");
    return local_of(n)->basis;
}

void gd_set_basis(Node *n, GdBasis b)
{
    NEED(n, "basis");
    local_of(n)->basis = b;
}

GdTransform gd_get_transform(Node *n)
{
    NEED(n, "transform");
    return *local_of(n);
}

void gd_set_transform(Node *n, GdTransform t)
{
    NEED(n, "transform");
    *local_of(n) = t;
}

GdTransform gd_get_global_transform(Node *n)
{
    RRMat34     world;
    GdTransform t;

    NEED(n, "global_transform");
    rr_node_world_now(n, &world);
    memcpy(&t, &world, sizeof(t));
    return t;
}

/* The parent's world transform, as it is now. */
static GdTransform parent_world(Node *n)
{
    return n->parent != NULL ? gd_get_global_transform(n->parent) : gd_xform_identity();
}

void gd_set_global_transform(Node *n, GdTransform t)
{
    NEED(n, "global_transform");
    *local_of(n) = gd_xform_mul(gd_xform_affine_inverse(parent_world(n)), t);
}

GdVec3 gd_get_global_position(Node *n)
{
    return gd_get_global_transform(n).origin;
}

void gd_set_global_position(Node *n, GdVec3 v)
{
    GdTransform t = gd_get_global_transform(n);
    t.origin      = v;
    gd_set_global_transform(n, t);
}

GdBasis gd_get_global_basis(Node *n)
{
    return gd_get_global_transform(n).basis;
}

void gd_set_global_basis(Node *n, GdBasis b)
{
    GdTransform t = gd_get_global_transform(n);
    t.basis       = b;
    gd_set_global_transform(n, t);
}

/* Basis(axis, angle) * basis, as Node3D.rotate. */
void gd_rotate(Node *n, GdVec3 axis, float angle)
{
    NEED(n, "rotate");
    local_of(n)->basis = gd_basis_rotated(local_of(n)->basis, axis, angle);
}

void gd_rotate_x(Node *n, float angle)
{
    gd_rotate(n, gd_v3(1.0f, 0.0f, 0.0f), angle);
}

void gd_rotate_y(Node *n, float angle)
{
    gd_rotate(n, gd_v3(0.0f, 1.0f, 0.0f), angle);
}

void gd_rotate_z(Node *n, float angle)
{
    gd_rotate(n, gd_v3(0.0f, 0.0f, 1.0f), angle);
}

void gd_rotate_object_local(Node *n, GdVec3 axis, float angle)
{
    NEED(n, "rotate_object_local");
    *local_of(n) = gd_xform_rotated_local(*local_of(n), axis, angle);
}

void gd_global_rotate(Node *n, GdVec3 axis, float angle)
{
    GdTransform t = gd_get_global_transform(n);
    t.basis       = gd_basis_rotated(t.basis, axis, angle);
    gd_set_global_transform(n, t);
}

GdVec3 gd_get_rotation_degrees(Node *n)
{
    return gd_v3_scale(gd_get_rotation(n), 180.0f / GD_PI);
}

void gd_set_rotation_degrees(Node *n, GdVec3 v)
{
    gd_set_rotation(n, gd_v3_scale(v, GD_PI / 180.0f));
}

GdQuat gd_get_quaternion(Node *n)
{
    NEED(n, "quaternion");
    return gd_basis_get_rotation_quaternion(local_of(n)->basis);
}

void gd_set_quaternion(Node *n, GdQuat q)
{
    GdVec3 scale;
    NEED(n, "quaternion");
    scale = gd_basis_get_scale(local_of(n)->basis);
    local_of(n)->basis = gd_xform_scaled_local(gd_xform(gd_basis_from_quat(q), GD_V3_ZERO), scale).basis;
}

GdVec3 gd_get_global_rotation(Node *n)
{
    return gd_basis_get_euler(gd_get_global_basis(n));
}

void gd_set_global_rotation(Node *n, GdVec3 v)
{
    GdTransform t = gd_get_global_transform(n);
    t.basis = gd_xform_scaled_local(gd_xform(gd_basis_from_euler(v), GD_V3_ZERO), gd_basis_get_scale(t.basis)).basis;
    gd_set_global_transform(n, t);
}

void gd_look_at_from_position(Node *n, GdVec3 position, GdVec3 target, GdVec3 up)
{
    const GdVec3 forward = gd_v3_sub(target, position);
    GdVec3       scale;

    NEED(n, "look_at");
    /* Godot reports these as errors and leaves the node as it is. */
    if (gd_v3_is_equal_approx(position, target) || gd_v3_is_zero_approx(gd_v3_cross(up, forward))) {
        return;
    }
    scale = gd_get_scale(n);
    gd_set_global_transform(n, gd_xform(gd_basis_looking_at(forward, up, false), position));
    gd_set_scale(n, scale);
}

void gd_look_at(Node *n, GdVec3 target, GdVec3 up)
{
    gd_look_at_from_position(n, gd_get_global_position(n), target, up);
}

void gd_translate(Node *n, GdVec3 offset)
{
    NEED(n, "translate");
    *local_of(n) = gd_xform_translated_local(*local_of(n), offset);
}

void gd_translate_object_local(Node *n, GdVec3 offset)
{
    gd_translate(n, offset);
}

void gd_global_translate(Node *n, GdVec3 offset)
{
    gd_set_global_position(n, gd_v3_add(gd_get_global_position(n), offset));
}

GdVec3 gd_to_local(Node *n, GdVec3 global_point)
{
    return gd_xform_xform(gd_xform_affine_inverse(gd_get_global_transform(n)), global_point);
}

GdVec3 gd_to_global(Node *n, GdVec3 local_point)
{
    return gd_xform_xform(gd_get_global_transform(n), local_point);
}

void gd_orthonormalize(Node *n)
{
    NEED(n, "orthonormalize");
    *local_of(n) = gd_xform_orthonormalized(*local_of(n));
}

void gd_set_identity(Node *n)
{
    NEED(n, "set_identity");
    *local_of(n) = gd_xform_identity();
}

/* --- Node2D ----------------------------------------------------------------------------- */

/* A 2D node has its X and Y axes in the XY plane of the same matrix. */
static float rotation_2d(const GdTransform *t)
{
    return atan2f(t->basis.x.y, t->basis.x.x);
}

static GdVec2 scale_2d(const GdTransform *t)
{
    const float det = t->basis.x.x * t->basis.y.y - t->basis.x.y * t->basis.y.x;
    return gd_v2(sqrtf(t->basis.x.x * t->basis.x.x + t->basis.x.y * t->basis.x.y),
                 sqrtf(t->basis.y.x * t->basis.y.x + t->basis.y.y * t->basis.y.y) * (det < 0.0f ? -1.0f : 1.0f));
}

static void set_rotation_scale_2d(Node *n, float radians, GdVec2 scale)
{
    GdTransform *t = local_of(n);
    const float  c = cosf(radians), s = sinf(radians);
    t->basis.x.x = c * scale.x;
    t->basis.x.y = s * scale.x;
    t->basis.y.x = -s * scale.y;
    t->basis.y.y = c * scale.y;
}

GdVec2 gd_get_position_2d(Node *n)
{
    NEED(n, "position");
    return gd_v2(local_of(n)->origin.x, local_of(n)->origin.y);
}

void gd_set_position_2d(Node *n, GdVec2 v)
{
    NEED(n, "position");
    local_of(n)->origin.x = v.x;
    local_of(n)->origin.y = v.y;
}

float gd_get_rotation_2d(Node *n)
{
    NEED(n, "rotation");
    return rotation_2d(local_of(n));
}

void gd_set_rotation_2d(Node *n, float radians)
{
    NEED(n, "rotation");
    set_rotation_scale_2d(n, radians, scale_2d(local_of(n)));
}

GdVec2 gd_get_scale_2d(Node *n)
{
    NEED(n, "scale");
    return scale_2d(local_of(n));
}

void gd_set_scale_2d(Node *n, GdVec2 v)
{
    NEED(n, "scale");
    set_rotation_scale_2d(n, rotation_2d(local_of(n)), v);
}

GdVec2 gd_get_global_position_2d(Node *n)
{
    const GdVec3 v = gd_get_global_position(n);
    return gd_v2(v.x, v.y);
}

void gd_set_global_position_2d(Node *n, GdVec2 v)
{
    GdTransform t = gd_get_global_transform(n);
    t.origin.x    = v.x;
    t.origin.y    = v.y;
    gd_set_global_transform(n, t);
}

float gd_get_global_rotation_2d(Node *n)
{
    const GdTransform t = gd_get_global_transform(n);
    return rotation_2d(&t);
}

void gd_set_global_rotation_2d(Node *n, float radians)
{
    NEED(n, "global_rotation");
    gd_set_rotation_2d(n, radians - (n->parent != NULL ? gd_get_global_rotation_2d(n->parent) : 0.0f));
}

void gd_rotate_2d(Node *n, float radians)
{
    gd_set_rotation_2d(n, gd_get_rotation_2d(n) + radians);
}

void gd_translate_2d(Node *n, GdVec2 offset)
{
    gd_set_position_2d(n, gd_v2_add(gd_get_position_2d(n), offset));
}

void gd_move_local_x(Node *n, float delta)
{
    NEED(n, "move_local_x");
    gd_translate_2d(n, gd_v2_scale(gd_v2_normalized(gd_v2(local_of(n)->basis.x.x, local_of(n)->basis.x.y)), delta));
}

void gd_move_local_y(Node *n, float delta)
{
    NEED(n, "move_local_y");
    gd_translate_2d(n, gd_v2_scale(gd_v2_normalized(gd_v2(local_of(n)->basis.y.x, local_of(n)->basis.y.y)), delta));
}

GdVec2 gd_to_local_2d(Node *n, GdVec2 global_point)
{
    GdTransform t = gd_get_global_transform(n);
    GdVec3      v;
    t.origin.z = 0.0f;
    v = gd_xform_xform(gd_xform_affine_inverse(t), gd_v3(global_point.x, global_point.y, 0.0f));
    return gd_v2(v.x, v.y);
}

GdVec2 gd_to_global_2d(Node *n, GdVec2 local_point)
{
    const GdVec3 v = gd_xform_xform(gd_get_global_transform(n), gd_v3(local_point.x, local_point.y, 0.0f));
    return gd_v2(v.x, v.y);
}

float gd_get_angle_to(Node *n, GdVec2 point)
{
    return gd_v2_angle(gd_v2_mul(gd_to_local_2d(n, point), gd_get_scale_2d(n)));
}

void gd_look_at_2d(Node *n, GdVec2 point)
{
    gd_rotate_2d(n, gd_get_angle_to(n, point));
}

/* --- the tree --------------------------------------------------------------------------- */

Node *gd_get_parent(Node *n)
{
    NEED(n, "get_parent");
    return n->parent;
}

int gd_get_child_count(Node *n)
{
    Node *child = NULL;
    int   count = 0;
    NEED(n, "get_child_count");
    while ((child = rr_node_child(n, child)) != NULL) {
        count++;
    }
    return count;
}

Node *gd_get_child(Node *n, int index)
{
    Node *child = NULL;
    NEED(n, "get_child");
    if (index < 0) {
        index += gd_get_child_count(n);
    }
    while (index >= 0 && (child = rr_node_child(n, child)) != NULL) {
        if (index-- == 0) {
            return child;
        }
    }
    return NULL;
}

Node *gd_find_child(Node *n, const char *name)
{
    Node *child = NULL;
    NEED(n, "find_child");
    while ((child = rr_node_child(n, child)) != NULL) {
        Node *found = child->name != NULL && strcmp(child->name, name) == 0 ? child : gd_find_child(child, name);
        if (found != NULL) {
            return found;
        }
    }
    return NULL;
}

bool gd_is_in_group(Node *n, const char *group)
{
    NEED(n, "is_in_group");
    return rr_node_has_tag(n, group);
}

Node *gd_get_first_node_in_group(Node *n, const char *group)
{
    NEED(n, "get_first_node_in_group");
    return rr_scene_find_tagged(n->scene, group, NULL);
}

void gd_show(Node *n)
{
    gd_set_visible(n, true);
}

void gd_hide(Node *n)
{
    gd_set_visible(n, false);
}

bool gd_is_visible_in_tree(Node *n)
{
    NEED(n, "is_visible_in_tree");
    for (; n != NULL; n = n->parent) {
        if (!(n->flags & RR_NODE_FLAG_VISIBLE)) {
            return false;
        }
    }
    return true;
}

bool gd_get_visible(Node *n)
{
    NEED(n, "visible");
    return (n->flags & RR_NODE_FLAG_VISIBLE) != 0;
}

void gd_set_visible(Node *n, bool visible)
{
    NEED(n, "visible");
    n->flags = (uint8_t)(visible ? n->flags | RR_NODE_FLAG_VISIBLE : n->flags & ~RR_NODE_FLAG_VISIBLE);
}

GdVec3 gd_get_linear_velocity(Node *n)
{
    GdVec3 v;
    NEED(n, "linear_velocity");
    rr_rigid_body_get_linear_velocity(n, &v.x);
    return v;
}

void gd_set_linear_velocity(Node *n, GdVec3 v)
{
    NEED(n, "linear_velocity");
    rr_rigid_body_set_linear_velocity(n, &v.x);
}

GdVec3 gd_get_angular_velocity(Node *n)
{
    GdVec3 v;
    NEED(n, "angular_velocity");
    rr_rigid_body_get_angular_velocity(n, &v.x);
    return v;
}

void gd_set_angular_velocity(Node *n, GdVec3 v)
{
    NEED(n, "angular_velocity");
    rr_rigid_body_set_angular_velocity(n, &v.x);
}

bool gd_is_colliding(Node *n)
{
    NEED(n, "is_colliding");
    return rr_raycast_is_colliding(n);
}

GdVec3 gd_get_collision_normal(Node *n)
{
    GdVec3 v;
    NEED(n, "get_collision_normal");
    rr_raycast_get_collision_normal(n, &v.x);
    return v;
}

GdVec3 gd_get_collision_point(Node *n)
{
    GdVec3 v;
    NEED(n, "get_collision_point");
    rr_raycast_get_collision_point(n, &v.x);
    return v;
}

float gd_get_volume_db(Node *n)
{
    NEED(n, "volume_db");
    return rr_audio_get_volume_db(n);
}

void gd_set_volume_db(Node *n, float db)
{
    NEED(n, "volume_db");
    rr_audio_set_volume_db(n, db);
}

float gd_get_pitch_scale(Node *n)
{
    NEED(n, "pitch_scale");
    return rr_audio_get_pitch_scale(n);
}

void gd_set_pitch_scale(Node *n, float pitch)
{
    NEED(n, "pitch_scale");
    rr_audio_set_pitch_scale(n, pitch);
}

bool gd_get_playing(Node *n)
{
    NEED(n, "playing");
    return rr_audio_is_playing(n);
}

void gd_set_playing(Node *n, bool playing)
{
    NEED(n, "playing");
    if (playing) {
        rr_audio_play(n);
    } else {
        rr_audio_stop(n);
    }
}

void gd_play(Node *n)
{
    NEED(n, "play");
    rr_audio_play(n);
}

void gd_stop(Node *n)
{
    NEED(n, "stop");
    rr_audio_stop(n);
}

void gd_set_emitting(Node *n, bool emitting)
{
    NEED(n, "emitting");
    rr_particles_set_emitting(n, emitting);
}

void gd_restart(Node *n)
{
    NEED(n, "restart");
    rr_particles_restart(n);
}

GdColor gd_get_modulate(Node *n)
{
    GdColor c;
    NEED(n, "modulate");
    rr_canvas_item_get_modulate(n, &c.r);
    return c;
}

void gd_set_modulate(Node *n, GdColor c)
{
    NEED(n, "modulate");
    rr_canvas_item_set_modulate(n, &c.r);
}

GdColor gd_get_albedo_color(Node *n)
{
    GdColor c;
    NEED(n, "albedo_color");
    rr_mesh_get_albedo_color(n, &c.r);
    return c;
}

void gd_set_albedo_color(Node *n, GdColor c)
{
    NEED(n, "albedo_color");
    rr_mesh_set_albedo_color(n, &c.r);
}

void gd_apply_central_impulse(Node *n, GdVec3 impulse)
{
    NEED(n, "apply_central_impulse");
    rr_rigid_body_apply_impulse(n, &impulse.x);
}

void gd_apply_impulse(Node *n, GdVec3 impulse, GdVec3 position)
{
    NEED(n, "apply_impulse");
    rr_rigid_body_apply_impulse_at(n, &impulse.x, &position.x);
}

int gd_get_contact_count(Node *n)
{
    NEED(n, "get_contact_count");
    return rr_rigid_body_get_contact_count(n);
}

GdVec3 gd_get_contact_local_normal(Node *n, int index)
{
    GdVec3 v;
    NEED(n, "get_contact_local_normal");
    rr_rigid_body_get_contact_normal(n, index, &v.x);
    return v;
}

void gd_move_and_slide(Node *n, GdVec3 *velocity, float delta)
{
    NEED(n, "move_and_slide");
    rr_body_move_and_slide(n, &velocity->x, delta);
}

Node *gd_get_collider(Node *n)
{
    NEED(n, "get_collider");
    return rr_raycast_get_collider(n);
}

void gd_force_raycast_update(Node *n)
{
    NEED(n, "force_raycast_update");
    rr_raycast_force_update(n);
}

bool gd_is_on_floor(Node *n)   { NEED(n, "is_on_floor");   return rr_body_is_on_floor(n); }
bool gd_is_on_wall(Node *n)    { NEED(n, "is_on_wall");    return rr_body_is_on_wall(n); }
bool gd_is_on_ceiling(Node *n) { NEED(n, "is_on_ceiling"); return rr_body_is_on_ceiling(n); }

float gd_get_closest_collision_safe_fraction(Node *n)
{
    NEED(n, "get_closest_collision_safe_fraction");
    return rr_shapecast_get_safe_fraction(n);
}

float gd_get_closest_collision_unsafe_fraction(Node *n)
{
    NEED(n, "get_closest_collision_unsafe_fraction");
    return rr_shapecast_get_unsafe_fraction(n);
}

float gd_path_get_length(Node *path) { NEED(path, "get_baked_length"); return rr_path_get_length(path); }

void gd_anim_play(Node *player, const char *clip)  { NEED(player, "play"); rr_anim_play(player, clip); }
void gd_anim_stop(Node *player)                    { NEED(player, "stop"); rr_anim_stop(player); }
bool gd_anim_is_playing(Node *player)              { NEED(player, "is_playing"); return rr_anim_playing(player); }
void gd_anim_set_speed_scale(Node *player, float speed) { NEED(player, "speed_scale"); rr_anim_set_speed_scale(player, speed); }
float gd_anim_get_speed_scale(Node *player)        { NEED(player, "speed_scale"); return rr_anim_get_speed_scale(player); }
void gd_anim_set_blend_time(Node *player, float seconds) { NEED(player, "playback_default_blend_time"); rr_anim_set_blend_time(player, seconds); }

const char *gd_anim_get_current_animation(Node *player)
{
    NEED(player, "current_animation");
    return rr_anim_current(player);
}

void gd_sprite_play(Node *sprite, const char *animation) { NEED(sprite, "play"); rr_sprite_play(sprite, animation); }
void gd_sprite_stop(Node *sprite)        { NEED(sprite, "stop"); rr_sprite_stop(sprite); }
bool gd_sprite_is_playing(Node *sprite)  { NEED(sprite, "is_playing"); return rr_sprite_is_playing(sprite); }
void gd_set_flip_h(Node *sprite, bool flip) { NEED(sprite, "flip_h"); rr_sprite_set_flip_h(sprite, flip); }
void gd_set_flip_v(Node *sprite, bool flip) { NEED(sprite, "flip_v"); rr_sprite_set_flip_v(sprite, flip); }

const char *gd_sprite_get_animation(Node *sprite)
{
    NEED(sprite, "animation");
    return rr_sprite_animation(sprite);
}

void  gd_timer_start(Node *timer, float wait_time) { NEED(timer, "start"); rr_timer_start(timer, wait_time); }
void  gd_timer_stop(Node *timer)          { NEED(timer, "stop"); rr_timer_stop(timer); }
bool  gd_timer_is_stopped(Node *timer)    { NEED(timer, "is_stopped"); return rr_timer_is_stopped(timer); }
float gd_timer_get_time_left(Node *timer) { NEED(timer, "time_left"); return rr_timer_time_left(timer); }

bool gd_tween_position(Node *n, GdVec3 to, float duration, float delay, int trans, int ease)
{
    NEED(n, "tween_property");
    return rr_tween_property(n, RR_TWEEN_POSITION, &to.x, duration, delay, trans, ease);
}

bool gd_tween_scale(Node *n, GdVec3 to, float duration, float delay, int trans, int ease)
{
    NEED(n, "tween_property");
    return rr_tween_property(n, RR_TWEEN_SCALE, &to.x, duration, delay, trans, ease);
}

bool gd_tween_rotation_2d(Node *n, float to, float duration, float delay, int trans, int ease)
{
    NEED(n, "tween_property");
    return rr_tween_property(n, RR_TWEEN_ROTATION_2D, &to, duration, delay, trans, ease);
}

bool gd_tween_value(Node *n, float to, float duration, float delay, int trans, int ease)
{
    NEED(n, "tween_property");
    return rr_tween_property(n, RR_TWEEN_VALUE, &to, duration, delay, trans, ease);
}

bool gd_tween_is_running(Node *n) { NEED(n, "is_running"); return rr_tween_is_running(n); }
void gd_tween_kill(Node *n)       { NEED(n, "kill"); rr_tween_kill(n); }

void gd_set_text(Node *n, const char *text) { NEED(n, "text"); rr_node_set_text(n, text); }

void gd_set_disabled(Node *button, bool disabled) { NEED(button, "disabled"); rr_button_set_disabled(button, disabled); }
bool gd_is_disabled(Node *button)                 { NEED(button, "disabled"); return rr_button_is_disabled(button); }
void gd_set_pressed(Node *button, bool pressed)   { NEED(button, "button_pressed"); rr_button_set_pressed(button, pressed); }
bool gd_is_pressed(Node *button)                  { NEED(button, "button_pressed"); return rr_button_is_pressed(button); }
void gd_grab_focus(Node *control)                 { NEED(control, "grab_focus"); rr_control_grab_focus(control); }

GdVec2 gd_get_scroll(Node *scroll)
{
    GdVec2 v;
    NEED(scroll, "scroll_horizontal");
    rr_scroll_get(scroll, &v.x, &v.y);
    return v;
}

void gd_set_scroll(Node *scroll, GdVec2 v)
{
    NEED(scroll, "scroll_horizontal");
    rr_scroll_set(scroll, v.x, v.y);
}

Node *gd_instantiate(const RRPackedScene *packed) { return rr_instantiate(packed); }
void  gd_queue_free(Node *n)                      { rr_queue_free(n); }

Node *gd_next_child(Node *n, const Node *after)
{
    NEED(n, "get_children");
    return rr_node_child(n, after);
}

void *gd_component_or_null(Node *node, const char *type) { return rr_node_component(node, type); }

void gd_emit_signal(Node *source, const char *signal, Node *arg)
{
    NEED(source, "emit_signal");
    rr_emit(source, signal, arg);
}

bool gd_call(Node *n, const char *method, Node *arg)
{
    NEED(n, "call");
    return rr_node_call(n, method, arg);
}

Node *gd_next_node_in_group(RRScene *tree, const char *group, const Node *after)
{
    return rr_scene_find_tagged(tree, group, after);
}

Node *gd_get_autoload(RRScene *tree, const char *name) { return rr_autoload(tree, name); }
void  gd_change_scene(const char *name)                { rr_change_scene(name); }
void  gd_quit(void)                                    { rr_quit(); }
void  gd_set_time_scale(float scale)                   { rr_set_time_scale(scale); }
float gd_get_time_scale(void)                          { return rr_get_time_scale(); }

const char *gd_tr(const RRScene *tree, const char *key)            { return rr_tr(tree, key); }
void        gd_set_locale(RRScene *tree, const char *locale) { rr_set_locale(tree, locale); }
const char *gd_get_locale(void)                              { return rr_get_locale(); }

int   gd_audio_get_bus_index(const RRScene *tree, const char *name)                { return rr_audio_bus_index(tree, name); }
void  gd_audio_set_bus_volume_linear(RRScene *tree, int bus, float volume)   { rr_audio_bus_set_volume(tree, bus, volume); }
float gd_audio_get_bus_volume_linear(const RRScene *tree, int bus)                 { return rr_audio_bus_get_volume(tree, bus); }
void  gd_audio_set_bus_mute(RRScene *tree, int bus, bool mute)               { rr_audio_bus_set_mute(tree, bus, mute); }
bool  gd_audio_is_bus_mute(const RRScene *tree, int bus)                           { return rr_audio_bus_is_mute(tree, bus); }

void gd_set_background_color(RRScene *tree, GdColor c) { rr_environment_set_background_color(tree, &c.r); }
void gd_camera2d_reset_smoothing(RRScene *tree)        { rr_camera2d_reset_smoothing(tree); }

bool gd_save_write(const char *name, const void *data, uint32_t size) { return rr_save_write(name, data, size); }
bool gd_save_read(const char *name, void *data, uint32_t size)        { return rr_save_read(name, data, size); }

/* --- Input ------------------------------------------------------------------------------ */

float gd_input_get_axis(int negative, int positive)
{
    return rr_action_strength(positive) - rr_action_strength(negative);
}

GdVec2 gd_input_get_vector(int negative_x, int positive_x, int negative_y, int positive_y)
{
    return gd_v2_limit_length(
        gd_v2(gd_input_get_axis(negative_x, positive_x), gd_input_get_axis(negative_y, positive_y)), 1.0f);
}
