/* Godot's API in C: what a script written in GDScript uses, under the same names with the
 * prefix gd_, so that it can be carried over to a C component line by line.
 *
 *     look_at(target.global_position)             gd_look_at(self, gd_get_global_position(target), GD_V3_UP);
 *     position += -basis.z * speed * delta        gd_translate(self, gd_v3(0.0f, 0.0f, -speed * dt));
 *     rotation.y = lerp_angle(rotation.y, a, t)   r = gd_get_rotation(self); r.y = gd_lerp_angle(r.y, a, t);
 *                                                 gd_set_rotation(self, r);
 *
 * What is here:
 *   - Godot's maths functions (lerp, clamp, move_toward, wrapf, smoothstep, randf, ...)
 *   - Vector2, Vector3, Quaternion, Basis, Transform3D and Color as value types with their
 *     methods; an operator is a function: a + b is gd_v3_add(a, b), basis * v is
 *     gd_basis_xform(basis, v), transform * transform is gd_xform_mul(a, b)
 *   - the properties and methods of Node, Node3D and Node2D, and those of other nodes that
 *     take or return such a value
 *
 *   - the methods of the other nodes (Timer, AnimationPlayer, AudioStreamPlayer, RayCast,
 *     CharacterBody, buttons, ...), of Input and of the scene tree
 *
 * A component needs nothing but this file and rr_component.h. rr_scene.h, which it is
 * built on, is the runtime's side.
 *
 * The functions do what the Godot functions of the same names do. Hand written components
 * and the C that the GDScript translator writes (addons/retro_runtime/translator/) both
 * build on this file. Angles are radians, as in Godot.
 *
 * A node function that is given NULL stops the program with a message, as a script error
 * in Godot: test a node that may be missing before using it. */
#ifndef GD_API_H
#define GD_API_H

#include <math.h>

#include "rr_scene.h"

#define GD_PI  3.14159265358979f
#define GD_TAU 6.28318530717959f
#define GD_CMP_EPSILON 0.00001f

typedef struct {
    float x, y;
} GdVec2;

typedef struct {
    float x, y, z;
} GdVec3;

typedef struct {
    float x, y, z, w;
} GdQuat;

typedef struct {
    float r, g, b, a;
} GdColor;

/* The columns: Godot's basis.x, basis.y and basis.z. */
typedef struct {
    GdVec3 x, y, z;
} GdBasis;

/* Laid out as RRMat34, so a node's transform is one of these. */
typedef struct {
    GdBasis basis;
    GdVec3  origin;
} GdTransform;

_Static_assert(sizeof(GdTransform) == sizeof(RRMat34), "GdTransform must match RRMat34");

/* The `delta` of the frame that is being updated, in translated scripts:
 * get_physics_process_delta_time(). A hand written component has it as the `dt` of its
 * update handler. */
extern float gd_delta;

/* Stops the program with a message: what Godot reports as a script error. */
void gd_fail(const char *fmt, ...);

/* --- numbers ---------------------------------------------------------------------------- */

static inline float gd_lerpf(float from, float to, float weight) { return from + (to - from) * weight; }
static inline float gd_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int32_t gd_clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float gd_signf(float v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); }
static inline int32_t gd_signi(int32_t v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }
static inline float gd_absf(float v) { return fabsf(v); }
static inline int32_t gd_absi(int32_t v) { return v < 0 ? -v : v; }
static inline float gd_minf(float a, float b) { return a < b ? a : b; }
static inline float gd_maxf(float a, float b) { return a > b ? a : b; }
static inline int32_t gd_mini(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t gd_maxi(int32_t a, int32_t b) { return a > b ? a : b; }
static inline float gd_deg_to_rad(float d) { return d * (GD_PI / 180.0f); }
static inline float gd_rad_to_deg(float r) { return r * (180.0f / GD_PI); }
static inline float gd_db_to_linear(float db) { return expf(db * 0.11512925464970228f); }
static inline float gd_linear_to_db(float linear) { return logf(linear) * 8.6858896380650366f; }

static inline bool gd_is_zero_approx(float v) { return fabsf(v) < GD_CMP_EPSILON; }

static inline bool gd_is_equal_approx(float a, float b)
{
    float tolerance = GD_CMP_EPSILON * fabsf(a);
    if (a == b) {
        return true;
    }
    if (tolerance < GD_CMP_EPSILON) {
        tolerance = GD_CMP_EPSILON;
    }
    return fabsf(a - b) < tolerance;
}

/* The shortest way from one angle to another, -PI..PI. */
static inline float gd_angle_difference(float from, float to)
{
    const float difference = fmodf(to - from, GD_TAU);
    return fmodf(2.0f * difference, GD_TAU) - difference;
}

static inline float gd_lerp_angle(float from, float to, float weight)
{
    return from + gd_angle_difference(from, to) * weight;
}

/* Turns `from` towards `to` by `delta` radians at most, the short way round. */
static inline float gd_rotate_toward(float from, float to, float delta)
{
    const float difference = gd_angle_difference(from, to);
    const float distance = fabsf(difference);
    return from + gd_clampf(delta, distance - GD_PI, distance) * (difference >= 0.0f ? 1.0f : -1.0f);
}

static inline float gd_inverse_lerp(float from, float to, float value)
{
    return (value - from) / (to - from);
}

static inline float gd_remap(float value, float istart, float istop, float ostart, float ostop)
{
    return gd_lerpf(ostart, ostop, gd_inverse_lerp(istart, istop, value));
}

static inline float gd_move_toward(float from, float to, float delta)
{
    return fabsf(to - from) <= delta ? to : from + gd_signf(to - from) * delta;
}

static inline float gd_smoothstep(float from, float to, float s)
{
    if (gd_is_equal_approx(from, to)) {
        return from <= to ? (s <= from ? 0.0f : 1.0f) : (s <= to ? 1.0f : 0.0f);
    }
    s = gd_clampf((s - from) / (to - from), 0.0f, 1.0f);
    return s * s * (3.0f - 2.0f * s);
}

/* The multiple of `step` that is nearest to `value`. */
static inline float gd_snappedf(float value, float step)
{
    return step != 0.0f ? floorf(value / step + 0.5f) * step : value;
}

/* GDScript's `%` and posmod for whole numbers. */
static inline int32_t gd_posmod(int32_t a, int32_t b)
{
    int32_t m = a % b;
    return (m < 0 && b > 0) || (m > 0 && b < 0) ? m + b : m;
}

static inline float gd_fposmod(float a, float b)
{
    float m = fmodf(a, b);
    return (m < 0.0f && b > 0.0f) || (m > 0.0f && b < 0.0f) ? m + b : m;
}

/* Keeps a value inside min..max by going round: wrapf(370, 0, 360) is 10. */
static inline float gd_wrapf(float value, float min, float max)
{
    const float range = max - min;
    float       result;
    if (gd_is_zero_approx(range)) {
        return min;
    }
    result = value - range * floorf((value - min) / range);
    return gd_is_equal_approx(result, max) ? min : result;
}

static inline int32_t gd_wrapi(int32_t value, int32_t min, int32_t max)
{
    const int32_t range = max - min;
    return range == 0 ? min : min + ((((value - min) % range) + range) % range);
}

/* Goes from 0 up to `length` and back again as `value` grows. */
static inline float gd_pingpong(float value, float length)
{
    float t;
    if (length == 0.0f) {
        return 0.0f;
    }
    t = (value - length) / (length * 2.0f);
    return fabsf((t - floorf(t)) * length * 2.0f - length);
}

/* Random numbers, after Godot's functions: the same generator for the whole game. It
 * starts with the same seed in every run; gd_randomize() seeds it from the clock.
 * gd_randf() is 0..1, gd_randi_range() includes both ends. */
void     gd_seed(uint32_t seed);
void     gd_randomize(void);
uint32_t gd_randi(void);
float    gd_randf(void);
float    gd_randf_range(float from, float to);
int32_t  gd_randi_range(int32_t from, int32_t to);

/* --- Vector2 ---------------------------------------------------------------------------- */

static inline GdVec2 gd_v2(float x, float y) { GdVec2 v; v.x = x; v.y = y; return v; }

#define GD_V2_ZERO  gd_v2(0.0f, 0.0f)
#define GD_V2_ONE   gd_v2(1.0f, 1.0f)
#define GD_V2_LEFT  gd_v2(-1.0f, 0.0f)
#define GD_V2_RIGHT gd_v2(1.0f, 0.0f)
#define GD_V2_UP    gd_v2(0.0f, -1.0f) /* up the screen */
#define GD_V2_DOWN  gd_v2(0.0f, 1.0f)

static inline GdVec2 gd_v2_add(GdVec2 a, GdVec2 b) { return gd_v2(a.x + b.x, a.y + b.y); }
static inline GdVec2 gd_v2_sub(GdVec2 a, GdVec2 b) { return gd_v2(a.x - b.x, a.y - b.y); }
static inline GdVec2 gd_v2_mul(GdVec2 a, GdVec2 b) { return gd_v2(a.x * b.x, a.y * b.y); }
static inline GdVec2 gd_v2_div(GdVec2 a, GdVec2 b) { return gd_v2(a.x / b.x, a.y / b.y); }
static inline GdVec2 gd_v2_scale(GdVec2 a, float s) { return gd_v2(a.x * s, a.y * s); }
static inline GdVec2 gd_v2_divf(GdVec2 a, float s) { return gd_v2(a.x / s, a.y / s); }
static inline GdVec2 gd_v2_neg(GdVec2 a) { return gd_v2(-a.x, -a.y); }
static inline bool gd_v2_eq(GdVec2 a, GdVec2 b) { return a.x == b.x && a.y == b.y; }
static inline float gd_v2_dot(GdVec2 a, GdVec2 b) { return a.x * b.x + a.y * b.y; }
static inline float gd_v2_cross(GdVec2 a, GdVec2 b) { return a.x * b.y - a.y * b.x; }
static inline float gd_v2_length_squared(GdVec2 a) { return gd_v2_dot(a, a); }
static inline float gd_v2_length(GdVec2 a) { return sqrtf(gd_v2_dot(a, a)); }
static inline float gd_v2_distance_to(GdVec2 a, GdVec2 b) { return gd_v2_length(gd_v2_sub(b, a)); }
static inline float gd_v2_distance_squared_to(GdVec2 a, GdVec2 b) { return gd_v2_length_squared(gd_v2_sub(b, a)); }
static inline GdVec2 gd_v2_abs(GdVec2 a) { return gd_v2(fabsf(a.x), fabsf(a.y)); }
static inline GdVec2 gd_v2_orthogonal(GdVec2 a) { return gd_v2(a.y, -a.x); }
static inline GdVec2 gd_v2_from_angle(float angle) { return gd_v2(cosf(angle), sinf(angle)); }
/* The angle of the vector from the X axis, clockwise on the screen. */
static inline float gd_v2_angle(GdVec2 a) { return atan2f(a.y, a.x); }
static inline float gd_v2_angle_to(GdVec2 a, GdVec2 b) { return atan2f(gd_v2_cross(a, b), gd_v2_dot(a, b)); }
static inline float gd_v2_angle_to_point(GdVec2 a, GdVec2 b) { return gd_v2_angle(gd_v2_sub(b, a)); }

static inline GdVec2 gd_v2_normalized(GdVec2 a)
{
    const float length = gd_v2_length(a);
    return length == 0.0f ? gd_v2(0.0f, 0.0f) : gd_v2_divf(a, length);
}

static inline GdVec2 gd_v2_direction_to(GdVec2 a, GdVec2 b) { return gd_v2_normalized(gd_v2_sub(b, a)); }

static inline GdVec2 gd_v2_rotated(GdVec2 a, float angle)
{
    const float s = sinf(angle), c = cosf(angle);
    return gd_v2(a.x * c - a.y * s, a.x * s + a.y * c);
}

static inline GdVec2 gd_v2_lerp(GdVec2 from, GdVec2 to, float weight)
{
    return gd_v2(gd_lerpf(from.x, to.x, weight), gd_lerpf(from.y, to.y, weight));
}

static inline GdVec2 gd_v2_move_toward(GdVec2 from, GdVec2 to, float delta)
{
    const GdVec2 v = gd_v2_sub(to, from);
    const float  length = gd_v2_length(v);
    return length <= delta || length < GD_CMP_EPSILON ? to : gd_v2_add(from, gd_v2_scale(v, delta / length));
}

static inline GdVec2 gd_v2_limit_length(GdVec2 a, float length)
{
    const float l = gd_v2_length(a);
    return l > 0.0f && length < l ? gd_v2_scale(gd_v2_divf(a, l), length) : a;
}

static inline GdVec2 gd_v2_clamp(GdVec2 a, GdVec2 min, GdVec2 max)
{
    return gd_v2(gd_clampf(a.x, min.x, max.x), gd_clampf(a.y, min.y, max.y));
}

/* `normal` has the length 1. slide takes away the part of the vector that goes into a
 * surface, bounce throws it back from the surface, reflect mirrors it at the normal. */
static inline GdVec2 gd_v2_slide(GdVec2 a, GdVec2 normal) { return gd_v2_sub(a, gd_v2_scale(normal, gd_v2_dot(a, normal))); }
static inline GdVec2 gd_v2_reflect(GdVec2 a, GdVec2 normal) { return gd_v2_sub(gd_v2_scale(normal, 2.0f * gd_v2_dot(a, normal)), a); }
static inline GdVec2 gd_v2_bounce(GdVec2 a, GdVec2 normal) { return gd_v2_neg(gd_v2_reflect(a, normal)); }
static inline GdVec2 gd_v2_project(GdVec2 a, GdVec2 b) { return gd_v2_scale(b, gd_v2_dot(a, b) / gd_v2_length_squared(b)); }

/* --- Vector3 ---------------------------------------------------------------------------- */

static inline GdVec3 gd_v3(float x, float y, float z) { GdVec3 v; v.x = x; v.y = y; v.z = z; return v; }

#define GD_V3_ZERO    gd_v3(0.0f, 0.0f, 0.0f)
#define GD_V3_ONE     gd_v3(1.0f, 1.0f, 1.0f)
#define GD_V3_LEFT    gd_v3(-1.0f, 0.0f, 0.0f)
#define GD_V3_RIGHT   gd_v3(1.0f, 0.0f, 0.0f)
#define GD_V3_UP      gd_v3(0.0f, 1.0f, 0.0f)
#define GD_V3_DOWN    gd_v3(0.0f, -1.0f, 0.0f)
#define GD_V3_FORWARD gd_v3(0.0f, 0.0f, -1.0f)
#define GD_V3_BACK    gd_v3(0.0f, 0.0f, 1.0f)

static inline GdVec3 gd_v3_add(GdVec3 a, GdVec3 b) { return gd_v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline GdVec3 gd_v3_sub(GdVec3 a, GdVec3 b) { return gd_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline GdVec3 gd_v3_mul(GdVec3 a, GdVec3 b) { return gd_v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline GdVec3 gd_v3_div(GdVec3 a, GdVec3 b) { return gd_v3(a.x / b.x, a.y / b.y, a.z / b.z); }
static inline GdVec3 gd_v3_scale(GdVec3 a, float s) { return gd_v3(a.x * s, a.y * s, a.z * s); }
static inline GdVec3 gd_v3_divf(GdVec3 a, float s) { return gd_v3(a.x / s, a.y / s, a.z / s); }
static inline GdVec3 gd_v3_neg(GdVec3 a) { return gd_v3(-a.x, -a.y, -a.z); }
static inline bool gd_v3_eq(GdVec3 a, GdVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
static inline float gd_v3_dot(GdVec3 a, GdVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float gd_v3_length_squared(GdVec3 a) { return gd_v3_dot(a, a); }
static inline float gd_v3_length(GdVec3 a) { return sqrtf(gd_v3_dot(a, a)); }
static inline float gd_v3_distance_to(GdVec3 a, GdVec3 b) { return gd_v3_length(gd_v3_sub(b, a)); }
static inline float gd_v3_distance_squared_to(GdVec3 a, GdVec3 b) { return gd_v3_length_squared(gd_v3_sub(b, a)); }
static inline GdVec3 gd_v3_abs(GdVec3 a) { return gd_v3(fabsf(a.x), fabsf(a.y), fabsf(a.z)); }
static inline GdVec3 gd_v3_sign(GdVec3 a) { return gd_v3(gd_signf(a.x), gd_signf(a.y), gd_signf(a.z)); }
static inline GdVec3 gd_v3_floor(GdVec3 a) { return gd_v3(floorf(a.x), floorf(a.y), floorf(a.z)); }
static inline GdVec3 gd_v3_ceil(GdVec3 a) { return gd_v3(ceilf(a.x), ceilf(a.y), ceilf(a.z)); }
static inline GdVec3 gd_v3_round(GdVec3 a) { return gd_v3(roundf(a.x), roundf(a.y), roundf(a.z)); }
static inline GdVec3 gd_v3_min(GdVec3 a, GdVec3 b) { return gd_v3(gd_minf(a.x, b.x), gd_minf(a.y, b.y), gd_minf(a.z, b.z)); }
static inline GdVec3 gd_v3_max(GdVec3 a, GdVec3 b) { return gd_v3(gd_maxf(a.x, b.x), gd_maxf(a.y, b.y), gd_maxf(a.z, b.z)); }

static inline GdVec3 gd_v3_clamp(GdVec3 a, GdVec3 min, GdVec3 max)
{
    return gd_v3(gd_clampf(a.x, min.x, max.x), gd_clampf(a.y, min.y, max.y), gd_clampf(a.z, min.z, max.z));
}

static inline GdVec3 gd_v3_cross(GdVec3 a, GdVec3 b)
{
    return gd_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static inline GdVec3 gd_v3_normalized(GdVec3 a)
{
    const float length = gd_v3_length(a);
    return length == 0.0f ? gd_v3(0.0f, 0.0f, 0.0f) : gd_v3_divf(a, length);
}

static inline bool gd_v3_is_zero_approx(GdVec3 a)
{
    return gd_is_zero_approx(a.x) && gd_is_zero_approx(a.y) && gd_is_zero_approx(a.z);
}

static inline bool gd_v3_is_equal_approx(GdVec3 a, GdVec3 b)
{
    return gd_is_equal_approx(a.x, b.x) && gd_is_equal_approx(a.y, b.y) && gd_is_equal_approx(a.z, b.z);
}

static inline GdVec3 gd_v3_direction_to(GdVec3 a, GdVec3 b) { return gd_v3_normalized(gd_v3_sub(b, a)); }

/* The angle between two vectors, 0..PI. */
static inline float gd_v3_angle_to(GdVec3 a, GdVec3 b)
{
    return atan2f(gd_v3_length(gd_v3_cross(a, b)), gd_v3_dot(a, b));
}

/* The same with a sign: positive when `b` is counterclockwise of `a`, seen from the side
 * `axis` points to. */
static inline float gd_v3_signed_angle_to(GdVec3 a, GdVec3 b, GdVec3 axis)
{
    const GdVec3 cross = gd_v3_cross(a, b);
    const float  angle = atan2f(gd_v3_length(cross), gd_v3_dot(a, b));
    return gd_v3_dot(cross, axis) < 0.0f ? -angle : angle;
}

static inline GdVec3 gd_v3_lerp(GdVec3 from, GdVec3 to, float weight)
{
    return gd_v3(gd_lerpf(from.x, to.x, weight), gd_lerpf(from.y, to.y, weight), gd_lerpf(from.z, to.z, weight));
}

static inline GdVec3 gd_v3_move_toward(GdVec3 from, GdVec3 to, float delta)
{
    const GdVec3 v = gd_v3_sub(to, from);
    const float  length = gd_v3_length(v);
    return length <= delta || length < 1e-5f ? to : gd_v3_add(from, gd_v3_scale(v, delta / length));
}

static inline GdVec3 gd_v3_limit_length(GdVec3 a, float length)
{
    const float l = gd_v3_length(a);
    return l > 0.0f && length < l ? gd_v3_scale(gd_v3_divf(a, l), length) : a;
}

/* As for Vector2: `normal` has the length 1. */
static inline GdVec3 gd_v3_slide(GdVec3 a, GdVec3 normal) { return gd_v3_sub(a, gd_v3_scale(normal, gd_v3_dot(a, normal))); }
static inline GdVec3 gd_v3_reflect(GdVec3 a, GdVec3 normal) { return gd_v3_sub(gd_v3_scale(normal, 2.0f * gd_v3_dot(a, normal)), a); }
static inline GdVec3 gd_v3_bounce(GdVec3 a, GdVec3 normal) { return gd_v3_neg(gd_v3_reflect(a, normal)); }
static inline GdVec3 gd_v3_project(GdVec3 a, GdVec3 b) { return gd_v3_scale(b, gd_v3_dot(a, b) / gd_v3_length_squared(b)); }

/* Turned around an axis of the length 1. */
GdVec3 gd_v3_rotated(GdVec3 v, GdVec3 axis, float angle);
/* Turned towards `to` and brought to its length, both by `weight`. */
GdVec3 gd_v3_slerp(GdVec3 from, GdVec3 to, float weight);

/* --- Color ------------------------------------------------------------------------------ */

static inline GdColor gd_color(float r, float g, float b, float a) { GdColor c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }

#define GD_COLOR_WHITE gd_color(1.0f, 1.0f, 1.0f, 1.0f)
#define GD_COLOR_BLACK gd_color(0.0f, 0.0f, 0.0f, 1.0f)

static inline GdColor gd_color_lerp(GdColor from, GdColor to, float weight)
{
    return gd_color(gd_lerpf(from.r, to.r, weight), gd_lerpf(from.g, to.g, weight), gd_lerpf(from.b, to.b, weight),
                    gd_lerpf(from.a, to.a, weight));
}

/* Hue, saturation and value, 0..1 each. */
GdColor gd_color_from_hsv(float h, float s, float v, float alpha);

/* --- Quaternion ------------------------------------------------------------------------- */

static inline GdQuat gd_quat(float x, float y, float z, float w) { GdQuat q; q.x = x; q.y = y; q.z = z; q.w = w; return q; }
static inline GdQuat gd_quat_identity(void) { return gd_quat(0.0f, 0.0f, 0.0f, 1.0f); }
static inline float gd_quat_dot(GdQuat a, GdQuat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
static inline float gd_quat_length(GdQuat q) { return sqrtf(gd_quat_dot(q, q)); }
/* Of a quaternion of the length 1, as all that stand for a rotation are. */
static inline GdQuat gd_quat_inverse(GdQuat q) { return gd_quat(-q.x, -q.y, -q.z, q.w); }

GdQuat gd_quat_normalized(GdQuat q);
GdQuat gd_quat_from_axis_angle(GdVec3 axis, float angle);
GdQuat gd_quat_from_euler(GdVec3 euler); /* order YXZ, as Quaternion.from_euler */
GdVec3 gd_quat_get_euler(GdQuat q);
GdQuat gd_quat_mul(GdQuat a, GdQuat b);   /* a * b: b is applied first */
GdVec3 gd_quat_xform(GdQuat q, GdVec3 v); /* quaternion * v */
GdQuat gd_quat_slerp(GdQuat from, GdQuat to, float weight); /* the short way round */
float  gd_quat_angle_to(GdQuat from, GdQuat to);

/* --- Basis ------------------------------------------------------------------------------ */

GdBasis gd_basis_identity(void);
GdBasis gd_basis_from_axis_angle(GdVec3 axis, float angle); /* Basis(axis, angle); the axis has the length 1 */
GdBasis gd_basis_from_euler(GdVec3 euler);                  /* order YXZ: Godot's `rotation` */
GdBasis gd_basis_from_scale(GdVec3 scale);
GdBasis gd_basis_from_quat(GdQuat q);                       /* Basis(quaternion) */
/* A basis whose -Z points along `target` (its +Z if `use_model_front`) with Y as near to
 * `up` as that allows. */
GdBasis gd_basis_looking_at(GdVec3 target, GdVec3 up, bool use_model_front);

GdVec3  gd_basis_xform(GdBasis b, GdVec3 v);     /* basis * v */
GdVec3  gd_basis_xform_inv(GdBasis b, GdVec3 v); /* v * basis: the inverse of a basis without scale */
GdBasis gd_basis_mul(GdBasis a, GdBasis b);      /* a * b */
GdBasis gd_basis_inverse(GdBasis b);
GdBasis gd_basis_transposed(GdBasis b);
GdBasis gd_basis_orthonormalized(GdBasis b);
float   gd_basis_determinant(GdBasis b);
GdBasis gd_basis_rotated(GdBasis b, GdVec3 axis, float angle); /* Basis(axis, angle) * b */
GdBasis gd_basis_scaled(GdBasis b, GdVec3 scale);              /* Basis.from_scale(scale) * b */
GdVec3  gd_basis_get_scale(GdBasis b);
GdVec3  gd_basis_get_euler(GdBasis b); /* of the rotation alone, order YXZ, as get_euler_normalized */
GdQuat  gd_basis_get_rotation_quaternion(GdBasis b);
GdBasis gd_basis_slerp(GdBasis from, GdBasis to, float weight); /* bases without scale */

/* --- Transform3D ------------------------------------------------------------------------ */

GdTransform gd_xform_identity(void);
GdTransform gd_xform(GdBasis basis, GdVec3 origin);           /* Transform3D(basis, origin) */
GdVec3      gd_xform_xform(GdTransform t, GdVec3 v);          /* transform * v */
GdVec3      gd_xform_xform_inv(GdTransform t, GdVec3 v);      /* v * transform: for one without scale */
GdTransform gd_xform_mul(GdTransform a, GdTransform b);       /* a * b */
GdTransform gd_xform_inverse(GdTransform t);                  /* of a transform without scale */
GdTransform gd_xform_affine_inverse(GdTransform t);           /* of any transform */
GdTransform gd_xform_orthonormalized(GdTransform t);
GdTransform gd_xform_interpolate_with(GdTransform from, GdTransform to, float weight);
/* Stays where it is and turns its -Z towards the point `target`. */
GdTransform gd_xform_looking_at(GdTransform t, GdVec3 target, GdVec3 up, bool use_model_front);
GdTransform gd_xform_translated(GdTransform t, GdVec3 offset);       /* along the axes of its parent */
GdTransform gd_xform_translated_local(GdTransform t, GdVec3 offset); /* along its own axes */
GdTransform gd_xform_rotated(GdTransform t, GdVec3 axis, float angle);       /* around the parent's origin */
GdTransform gd_xform_rotated_local(GdTransform t, GdVec3 axis, float angle); /* around its own origin and axis */
GdTransform gd_xform_scaled(GdTransform t, GdVec3 scale);
GdTransform gd_xform_scaled_local(GdTransform t, GdVec3 scale);

/* --- Node ------------------------------------------------------------------------------- */

/* The node at `path` from `from`, with names and ".." separated by slashes, as get_node.
 * A node that is not there stops the program if `required` (get_node, $Path) and is NULL
 * otherwise (get_node_or_null). */
Node *gd_get_node(Node *from, const char *path, bool required);

/* get_parent(), get_child_count(), get_child(index) (a negative index counts from the
 * last child) and find_child(name): the first node of that name anywhere below. A loop
 * over all children is cheaper with rr_node_child. */
Node *gd_get_parent(Node *n);
int   gd_get_child_count(Node *n);
Node *gd_get_child(Node *n, int index);
Node *gd_find_child(Node *n, const char *name);

/* is_in_group(), and get_tree().get_first_node_in_group() for the scene `n` is in. */
bool  gd_is_in_group(Node *n, const char *group);
Node *gd_get_first_node_in_group(Node *n, const char *group);

/* The component `type` of a node, which must have it: the script of that class. */
void *gd_component(Node *node, const char *type);

/* visible, show(), hide() and is_visible_in_tree() of Node3D, Node2D and controls. */
bool gd_get_visible(Node *n);
void gd_set_visible(Node *n, bool visible);
void gd_show(Node *n);
void gd_hide(Node *n);
bool gd_is_visible_in_tree(Node *n);

/* --- Node3D ----------------------------------------------------------------------------- */

GdVec3      gd_get_position(Node *n);
void        gd_set_position(Node *n, GdVec3 v);
GdVec3      gd_get_rotation(Node *n); /* radians, order YXZ; kept as set, see gd_node.c */
void        gd_set_rotation(Node *n, GdVec3 v);
GdVec3      gd_get_rotation_degrees(Node *n);
void        gd_set_rotation_degrees(Node *n, GdVec3 v);
GdVec3      gd_get_scale(Node *n);
void        gd_set_scale(Node *n, GdVec3 v);
GdBasis     gd_get_basis(Node *n);
void        gd_set_basis(Node *n, GdBasis b);
GdQuat      gd_get_quaternion(Node *n);
void        gd_set_quaternion(Node *n, GdQuat q); /* the scale is kept */
GdTransform gd_get_transform(Node *n);
void        gd_set_transform(Node *n, GdTransform t);
GdVec3      gd_get_global_position(Node *n);
void        gd_set_global_position(Node *n, GdVec3 v);
GdVec3      gd_get_global_rotation(Node *n);
void        gd_set_global_rotation(Node *n, GdVec3 v);
GdBasis     gd_get_global_basis(Node *n);
void        gd_set_global_basis(Node *n, GdBasis b);
GdTransform gd_get_global_transform(Node *n);
void        gd_set_global_transform(Node *n, GdTransform t);

/* look_at(target, up): turns the node so that its -Z points at `target`, a place in the
 * world, with its Y as near to `up` as that allows (GD_V3_UP as a rule). The scale is
 * kept. Nothing changes if the node is at `target` or `up` points along the way there.
 * look_at_from_position() moves the node to `position` in the world first. */
void gd_look_at(Node *n, GdVec3 target, GdVec3 up);
void gd_look_at_from_position(Node *n, GdVec3 position, GdVec3 target, GdVec3 up);

/* rotate(axis, angle) turns around an axis of the parent's space, rotate_object_local()
 * around one of the node's own, global_rotate() around one of the world. The axis has the
 * length 1. */
void gd_rotate(Node *n, GdVec3 axis, float angle);
void gd_rotate_x(Node *n, float angle);
void gd_rotate_y(Node *n, float angle);
void gd_rotate_z(Node *n, float angle);
void gd_rotate_object_local(Node *n, GdVec3 axis, float angle);
void gd_global_rotate(Node *n, GdVec3 axis, float angle);

/* translate(offset) and translate_object_local() move along the node's own axes (as they
 * are: a node of twice the size moves twice as far), global_translate() along the world's
 * axes. */
void gd_translate(Node *n, GdVec3 offset);
void gd_translate_object_local(Node *n, GdVec3 offset);
void gd_global_translate(Node *n, GdVec3 offset);

/* to_local(): a place in the world as seen from the node. to_global(): the other way. */
GdVec3 gd_to_local(Node *n, GdVec3 global_point);
GdVec3 gd_to_global(Node *n, GdVec3 local_point);

void gd_orthonormalize(Node *n);
void gd_set_identity(Node *n);

/* --- Node2D ----------------------------------------------------------------------------- */

/* The same properties as Vector2 and one angle, under names that end in _2d. Positions
 * are pixels; an angle turns clockwise on the screen. */
GdVec2 gd_get_position_2d(Node *n);
void   gd_set_position_2d(Node *n, GdVec2 v);
float  gd_get_rotation_2d(Node *n);
void   gd_set_rotation_2d(Node *n, float radians);
GdVec2 gd_get_scale_2d(Node *n);
void   gd_set_scale_2d(Node *n, GdVec2 v);
GdVec2 gd_get_global_position_2d(Node *n);
void   gd_set_global_position_2d(Node *n, GdVec2 v);
float  gd_get_global_rotation_2d(Node *n);
void   gd_set_global_rotation_2d(Node *n, float radians);

void   gd_rotate_2d(Node *n, float radians);    /* rotate() */
void   gd_translate_2d(Node *n, GdVec2 offset); /* translate() */
void   gd_move_local_x(Node *n, float delta);   /* along the node's own X axis */
void   gd_move_local_y(Node *n, float delta);
void   gd_look_at_2d(Node *n, GdVec2 point);    /* look_at(): turns the node's X axis to a place in the world */
float  gd_get_angle_to(Node *n, GdVec2 point);
GdVec2 gd_to_local_2d(Node *n, GdVec2 global_point);
GdVec2 gd_to_global_2d(Node *n, GdVec2 local_point);

/* --- other nodes ------------------------------------------------------------------------ */

/* CanvasItem.modulate, and material_override.albedo_color of a MeshInstance3D: see
 * rr_canvas_item_set_modulate and rr_mesh_set_albedo_color. */
GdColor gd_get_modulate(Node *n);
void    gd_set_modulate(Node *n, GdColor c);
GdColor gd_get_albedo_color(Node *n);
void    gd_set_albedo_color(Node *n, GdColor c);

/* RigidBody3D. A RigidBody2D takes the same with Z as 0. */
GdVec3 gd_get_linear_velocity(Node *n);
void   gd_set_linear_velocity(Node *n, GdVec3 v);
GdVec3 gd_get_angular_velocity(Node *n);
void   gd_set_angular_velocity(Node *n, GdVec3 v);
void   gd_apply_central_impulse(Node *n, GdVec3 impulse);
void   gd_apply_impulse(Node *n, GdVec3 impulse, GdVec3 position);
int    gd_get_contact_count(Node *n);
GdVec3 gd_get_contact_local_normal(Node *n, int index);

/* CharacterBody3D: move_and_slide(). Godot keeps the velocity in the body; here the
 * component keeps it and passes it in. What it ran into is taken out of it. */
void gd_move_and_slide(Node *n, GdVec3 *velocity, float delta);

/* RayCast3D */
bool   gd_is_colliding(Node *n);
Node  *gd_get_collider(Node *n);
GdVec3 gd_get_collision_normal(Node *n);
GdVec3 gd_get_collision_point(Node *n);
void   gd_force_raycast_update(Node *n);

/* AudioStreamPlayer, 2D and 3D */
float gd_get_volume_db(Node *n);
void  gd_set_volume_db(Node *n, float db);
float gd_get_pitch_scale(Node *n);
void  gd_set_pitch_scale(Node *n, float pitch);
bool  gd_get_playing(Node *n);
void  gd_set_playing(Node *n, bool playing);
void  gd_play(Node *n);
void  gd_stop(Node *n);

/* GPUParticles and CPUParticles, 2D and 3D */
void gd_set_emitting(Node *n, bool emitting);
void gd_restart(Node *n);

/* CharacterBody, after move_and_slide(). */
bool gd_is_on_floor(Node *n);
bool gd_is_on_wall(Node *n);
bool gd_is_on_ceiling(Node *n);

/* ShapeCast3D: get_closest_collision_safe_fraction() and its unsafe twin; 1 if nothing
 * is in the way. */
float gd_get_closest_collision_safe_fraction(Node *n);
float gd_get_closest_collision_unsafe_fraction(Node *n);

/* Path3D and Path2D: curve.get_baked_length(). The progress of a PathFollow is the
 * `value` of its node. */
float gd_path_get_length(Node *path);

/* --- nodes with methods of the same names ------------------------------------------------
 * Godot has play(), stop() and start() on several nodes. The audio players have them as
 * gd_play() and gd_stop() above; the others carry their node in the name. */

/* AnimationPlayer: play(clip), stop(), is_playing(), current_animation (NULL if none),
 * speed_scale and playback_default_blend_time. */
void        gd_anim_play(Node *player, const char *clip);
void        gd_anim_stop(Node *player);
bool        gd_anim_is_playing(Node *player);
const char *gd_anim_get_current_animation(Node *player);
void        gd_anim_set_speed_scale(Node *player, float speed);
float       gd_anim_get_speed_scale(Node *player);
void        gd_anim_set_blend_time(Node *player, float seconds);

/* AnimatedSprite2D and 3D: play(animation), stop(), is_playing(), animation, flip_h and
 * flip_v. */
void        gd_sprite_play(Node *sprite, const char *animation);
void        gd_sprite_stop(Node *sprite);
bool        gd_sprite_is_playing(Node *sprite);
const char *gd_sprite_get_animation(Node *sprite);
void        gd_set_flip_h(Node *sprite, bool flip);
void        gd_set_flip_v(Node *sprite, bool flip);

/* Timer: start(time_sec) (0 keeps the wait time of the inspector), stop(), is_stopped()
 * and time_left. */
void  gd_timer_start(Node *timer, float wait_time);
void  gd_timer_stop(Node *timer);
bool  gd_timer_is_stopped(Node *timer);
float gd_timer_get_time_left(Node *timer);

/* Tweens: create_tween().tween_property(node, "position", to, duration) with
 * set_delay(), set_trans() and set_ease() in one call. The property goes from the value
 * it has when the delay is over to `to`. false if all tweens of the scene are busy.
 * gd_tween_value is for the `value` of a ProgressBar or the progress of a PathFollow.
 * gd_tween_kill stops all tweens of a node where they are. */
enum {
    GD_TRANS_LINEAR = RR_TRANS_LINEAR, GD_TRANS_SINE = RR_TRANS_SINE, GD_TRANS_QUINT = RR_TRANS_QUINT,
    GD_TRANS_QUART = RR_TRANS_QUART, GD_TRANS_QUAD = RR_TRANS_QUAD, GD_TRANS_EXPO = RR_TRANS_EXPO,
    GD_TRANS_ELASTIC = RR_TRANS_ELASTIC, GD_TRANS_CUBIC = RR_TRANS_CUBIC, GD_TRANS_CIRC = RR_TRANS_CIRC,
    GD_TRANS_BOUNCE = RR_TRANS_BOUNCE, GD_TRANS_BACK = RR_TRANS_BACK
};
enum { GD_EASE_IN = RR_EASE_IN, GD_EASE_OUT = RR_EASE_OUT, GD_EASE_IN_OUT = RR_EASE_IN_OUT, GD_EASE_OUT_IN = RR_EASE_OUT_IN };

bool gd_tween_position(Node *n, GdVec3 to, float duration, float delay, int trans, int ease);
bool gd_tween_scale(Node *n, GdVec3 to, float duration, float delay, int trans, int ease);
bool gd_tween_rotation_2d(Node *n, float to, float duration, float delay, int trans, int ease);
bool gd_tween_value(Node *n, float to, float duration, float delay, int trans, int ease);
bool gd_tween_is_running(Node *n);
void gd_tween_kill(Node *n);

/* --- controls --------------------------------------------------------------------------- */

/* `text` of a Label, Button, Label3D or RichTextLabel. The string is not copied and must
 * stay valid. */
void gd_set_text(Node *n, const char *text);

/* BaseButton: disabled, button_pressed; Control.grab_focus(); ScrollContainer's
 * scroll_horizontal and scroll_vertical as one vector. */
void   gd_set_disabled(Node *button, bool disabled);
bool   gd_is_disabled(Node *button);
void   gd_set_pressed(Node *button, bool pressed);
bool   gd_is_pressed(Node *button);
void   gd_grab_focus(Node *control);
GdVec2 gd_get_scroll(Node *scroll);
void   gd_set_scroll(Node *scroll, GdVec2 v);

/* --- the tree and the game -------------------------------------------------------------- */

/* scene.instantiate(): the next unused instance of an exported PackedScene, put into the
 * tree; NULL if all of them are in use, or `packed` is NULL. queue_free(): out of the
 * tree at the end of the frame; nothing happens for NULL. See rr_instantiate. */
Node *gd_instantiate(const RRPackedScene *packed);
void  gd_queue_free(Node *n);

/* The children of a node one after the other: NULL as `after` gives the first, and NULL
 * comes back after the last.
 *     Node *child = NULL;
 *     while ((child = gd_next_child(n, child)) != NULL) { ... } */
Node *gd_next_child(Node *n, const Node *after);

/* The component `type` of a node, or NULL if the node is NULL or has no such script. */
void *gd_component_or_null(Node *node, const char *type);

/* emit_signal(): calls the handlers that are connected to the signal in the editor; `arg`
 * goes to ON_SIGNAL_NODE handlers and may be NULL. call(): the handler `method` of the
 * node's own script, false if it has none. */
void gd_emit_signal(Node *source, const char *signal, Node *arg);
bool gd_call(Node *n, const char *method, Node *arg);

/* What Godot reaches through get_tree() or a singleton takes the tree: `self->scene`.
 *
 * get_tree().get_nodes_in_group(), one node after the other, as gd_next_child. An
 * autoload by its name, NULL if there is none. change_scene_to_file() with the name of
 * the scene, and quit(). */
Node *gd_next_node_in_group(RRScene *tree, const char *group, const Node *after);
Node *gd_get_autoload(RRScene *tree, const char *name);
void  gd_change_scene(const char *name);
void  gd_quit(void);

/* Engine.time_scale */
void  gd_set_time_scale(float scale);
float gd_get_time_scale(void);

/* tr(), TranslationServer.set_locale() and get_locale(). */
const char *gd_tr(const RRScene *tree, const char *key);
void        gd_set_locale(RRScene *tree, const char *locale);
const char *gd_get_locale(void);

/* AudioServer: get_bus_index() (-1 if there is none of that name),
 * set_bus_volume_linear(), get_bus_volume_linear(), set_bus_mute(), is_bus_mute(). */
int   gd_audio_get_bus_index(const RRScene *tree, const char *name);
void  gd_audio_set_bus_volume_linear(RRScene *tree, int bus, float volume);
float gd_audio_get_bus_volume_linear(const RRScene *tree, int bus);
void  gd_audio_set_bus_mute(RRScene *tree, int bus, bool mute);
bool  gd_audio_is_bus_mute(const RRScene *tree, int bus);

/* Environment.background_color of the scene, and Camera2D.reset_smoothing() of its
 * camera. */
void gd_set_background_color(RRScene *tree, GdColor c);
void gd_camera2d_reset_smoothing(RRScene *tree);

/* Saved games are not Godot's FileAccess: a named block of bytes, see rr_save_write. */
bool gd_save_write(const char *name, const void *data, uint32_t size);
bool gd_save_read(const char *name, void *data, uint32_t size);

/* --- Input ------------------------------------------------------------------------------ */

/* An action of the input map is named once, in the ready handler, and asked for by the
 * id that gives:
 *     c->act_jump = gd_input_action(self->scene, "jump");
 *     if (gd_input_is_action_just_pressed(c->act_jump)) { ... }
 * Input.is_action_pressed(), is_action_just_pressed(), get_action_strength(),
 * start_joy_vibration() and stop_joy_vibration(). */
static inline int gd_input_action(const RRScene *tree, const char *name) { return rr_action(tree, name); }
static inline bool gd_input_is_action_pressed(int action) { return rr_action_down(action); }
static inline bool gd_input_is_action_just_pressed(int action) { return rr_action_pressed(action); }
static inline float gd_input_get_action_strength(int action) { return rr_action_strength(action); }
static inline void gd_input_start_joy_vibration(float weak, float strong, float seconds) { rr_input_vibrate(weak, strong, seconds); }
static inline void gd_input_stop_joy_vibration(void) { rr_input_stop_vibration(); }

/* Input.get_axis() and Input.get_vector() with such ids. The vector is never longer than
 * 1. */
float  gd_input_get_axis(int negative, int positive);
GdVec2 gd_input_get_vector(int negative_x, int positive_x, int negative_y, int positive_y);

#endif
