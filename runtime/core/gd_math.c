/* Godot's value types in C: see gd_api.h. This file has no node in it, so a tool can use
 * it without the rest of the runtime (tools/gd_api_test.c). */
#include "gd_api.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

float gd_delta;

void gd_fail(const char *fmt, ...)
{
    va_list args;
    fputs("retro: script error: ", stderr);
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    fflush(stderr);
    abort();
}

/* Element of a basis by row and column, as Godot's basis.rows[r][c]. The columns are the
 * axes, stored one after the other. */
#define AT(b, r, c) (((float *)&(b))[(c) * 3 + (r)])

/* --- random numbers --------------------------------------------------------------------- */

/* PCG32, the generator Godot uses. */
static uint64_t g_rng_state = 0x853c49e6748fea9bull;
static const uint64_t g_rng_inc = 0xda3e39cb94b95bdbull;

uint32_t gd_randi(void)
{
    const uint64_t old = g_rng_state;
    const uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    const uint32_t rot = (uint32_t)(old >> 59u);

    g_rng_state = old * 6364136223846793005ull + g_rng_inc;
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

void gd_seed(uint32_t seed)
{
    g_rng_state = 0u;
    gd_randi();
    g_rng_state += seed;
    gd_randi();
}

float gd_randf(void)
{
    return (float)(gd_randi() >> 8) * (1.0f / 16777215.0f);
}

float gd_randf_range(float from, float to)
{
    return from + (to - from) * gd_randf();
}

int32_t gd_randi_range(int32_t from, int32_t to)
{
    if (to < from) {
        const int32_t swap = from;
        from = to;
        to   = swap;
    }
    return (int32_t)((uint32_t)from + gd_randi() % ((uint32_t)to - (uint32_t)from + 1u));
}

/* --- Vector3 and Color ------------------------------------------------------------------ */

GdVec3 gd_v3_rotated(GdVec3 v, GdVec3 axis, float angle)
{
    return gd_basis_xform(gd_basis_from_axis_angle(axis, angle), v);
}

GdVec3 gd_v3_slerp(GdVec3 from, GdVec3 to, float weight)
{
    const float start_squared = gd_v3_length_squared(from), end_squared = gd_v3_length_squared(to);
    GdVec3      axis = gd_v3_cross(from, to);
    const float axis_squared = gd_v3_length_squared(axis);
    float       start, length;

    if (start_squared == 0.0f || end_squared == 0.0f || axis_squared == 0.0f) {
        return gd_v3_lerp(from, to, weight); /* nothing to turn, or no one way to turn */
    }
    axis   = gd_v3_divf(axis, sqrtf(axis_squared));
    start  = sqrtf(start_squared);
    length = gd_lerpf(start, sqrtf(end_squared), weight);
    return gd_v3_scale(gd_v3_rotated(from, axis, gd_v3_angle_to(from, to) * weight), length / start);
}

GdColor gd_color_from_hsv(float h, float s, float v, float alpha)
{
    float f, p, q, t;
    int   i;

    if (s == 0.0f) {
        return gd_color(v, v, v, alpha);
    }
    h = fmodf(h * 6.0f, 6.0f);
    i = (int)floorf(h);
    f = h - (float)i;
    p = v * (1.0f - s);
    q = v * (1.0f - s * f);
    t = v * (1.0f - s * (1.0f - f));
    switch (i) {
    case 0: return gd_color(v, t, p, alpha);
    case 1: return gd_color(q, v, p, alpha);
    case 2: return gd_color(p, v, t, alpha);
    case 3: return gd_color(p, q, v, alpha);
    case 4: return gd_color(t, p, v, alpha);
    default: return gd_color(v, p, q, alpha);
    }
}

/* --- Basis ------------------------------------------------------------------------------ */

GdBasis gd_basis_identity(void)
{
    GdBasis b;
    b.x = gd_v3(1.0f, 0.0f, 0.0f);
    b.y = gd_v3(0.0f, 1.0f, 0.0f);
    b.z = gd_v3(0.0f, 0.0f, 1.0f);
    return b;
}

GdBasis gd_basis_from_axis_angle(GdVec3 axis, float angle)
{
    const float c = cosf(angle), s = sinf(angle), t = 1.0f - c;
    GdBasis     r;

    AT(r, 0, 0) = axis.x * axis.x + c * (1.0f - axis.x * axis.x);
    AT(r, 1, 1) = axis.y * axis.y + c * (1.0f - axis.y * axis.y);
    AT(r, 2, 2) = axis.z * axis.z + c * (1.0f - axis.z * axis.z);
    AT(r, 0, 1) = axis.x * axis.y * t - axis.z * s;
    AT(r, 1, 0) = axis.x * axis.y * t + axis.z * s;
    AT(r, 0, 2) = axis.x * axis.z * t + axis.y * s;
    AT(r, 2, 0) = axis.x * axis.z * t - axis.y * s;
    AT(r, 1, 2) = axis.y * axis.z * t - axis.x * s;
    AT(r, 2, 1) = axis.y * axis.z * t + axis.x * s;
    return r;
}

/* Y * X * Z, Godot's default order. */
GdBasis gd_basis_from_euler(GdVec3 e)
{
    const float cx = cosf(e.x), sx = sinf(e.x), cy = cosf(e.y), sy = sinf(e.y), cz = cosf(e.z), sz = sinf(e.z);
    GdBasis     b;
    b.x = gd_v3(cy * cz + sy * sx * sz, cx * sz, -sy * cz + cy * sx * sz);
    b.y = gd_v3(-cy * sz + sy * sx * cz, cx * cz, sy * sz + cy * sx * cz);
    b.z = gd_v3(sy * cx, -sx, cy * cx);
    return b;
}

GdBasis gd_basis_from_scale(GdVec3 scale)
{
    GdBasis b;
    b.x = gd_v3(scale.x, 0.0f, 0.0f);
    b.y = gd_v3(0.0f, scale.y, 0.0f);
    b.z = gd_v3(0.0f, 0.0f, scale.z);
    return b;
}

GdBasis gd_basis_looking_at(GdVec3 target, GdVec3 up, bool use_model_front)
{
    GdBasis b;

    b.z = gd_v3_normalized(target);
    if (!use_model_front) {
        b.z = gd_v3_neg(b.z);
    }
    b.x = gd_v3_cross(up, b.z);
    if (gd_v3_is_zero_approx(b.x)) {
        /* `up` points along the target: any direction across it will do, as in Godot. */
        const GdVec3 a = gd_v3_abs(up);
        b.x = gd_v3_cross(a.x <= a.y && a.x <= a.z ? gd_v3(1.0f, 0.0f, 0.0f) : gd_v3(0.0f, 1.0f, 0.0f), up);
    }
    b.x = gd_v3_normalized(b.x);
    b.y = gd_v3_cross(b.z, b.x);
    return b;
}

GdVec3 gd_basis_xform(GdBasis b, GdVec3 v)
{
    return gd_v3_add(gd_v3_add(gd_v3_scale(b.x, v.x), gd_v3_scale(b.y, v.y)), gd_v3_scale(b.z, v.z));
}

GdVec3 gd_basis_xform_inv(GdBasis b, GdVec3 v)
{
    return gd_v3(gd_v3_dot(b.x, v), gd_v3_dot(b.y, v), gd_v3_dot(b.z, v));
}

GdBasis gd_basis_mul(GdBasis a, GdBasis b)
{
    GdBasis out;
    out.x = gd_basis_xform(a, b.x);
    out.y = gd_basis_xform(a, b.y);
    out.z = gd_basis_xform(a, b.z);
    return out;
}

float gd_basis_determinant(GdBasis b)
{
    return gd_v3_dot(b.x, gd_v3_cross(b.y, b.z));
}

GdBasis gd_basis_inverse(GdBasis b)
{
    /* The rows of the inverse are the cross products of the columns, over the determinant. */
    const float  det = gd_basis_determinant(b);
    const GdVec3 r0 = gd_v3_divf(gd_v3_cross(b.y, b.z), det);
    const GdVec3 r1 = gd_v3_divf(gd_v3_cross(b.z, b.x), det);
    const GdVec3 r2 = gd_v3_divf(gd_v3_cross(b.x, b.y), det);
    GdBasis      out;

    if (det == 0.0f) {
        gd_fail("a basis that cannot be inverted (its determinant is 0)");
    }
    out.x = gd_v3(r0.x, r1.x, r2.x);
    out.y = gd_v3(r0.y, r1.y, r2.y);
    out.z = gd_v3(r0.z, r1.z, r2.z);
    return out;
}

GdBasis gd_basis_transposed(GdBasis b)
{
    GdBasis out;
    out.x = gd_v3(b.x.x, b.y.x, b.z.x);
    out.y = gd_v3(b.x.y, b.y.y, b.z.y);
    out.z = gd_v3(b.x.z, b.y.z, b.z.z);
    return out;
}

/* Gram-Schmidt in the order X, Y, Z, as Basis.orthonormalized. */
GdBasis gd_basis_orthonormalized(GdBasis b)
{
    b.x = gd_v3_normalized(b.x);
    b.y = gd_v3_normalized(gd_v3_sub(b.y, gd_v3_scale(b.x, gd_v3_dot(b.x, b.y))));
    b.z = gd_v3_normalized(gd_v3_sub(gd_v3_sub(b.z, gd_v3_scale(b.x, gd_v3_dot(b.x, b.z))),
                                     gd_v3_scale(b.y, gd_v3_dot(b.y, b.z))));
    return b;
}

GdBasis gd_basis_rotated(GdBasis b, GdVec3 axis, float angle)
{
    return gd_basis_mul(gd_basis_from_axis_angle(axis, angle), b);
}

GdBasis gd_basis_scaled(GdBasis b, GdVec3 scale)
{
    b.x = gd_v3_mul(b.x, scale);
    b.y = gd_v3_mul(b.y, scale);
    b.z = gd_v3_mul(b.z, scale);
    return b;
}

GdVec3 gd_basis_get_scale(GdBasis b)
{
    const float det = gd_basis_determinant(b);
    const float sign = det > 0.0f ? 1.0f : (det < 0.0f ? -1.0f : 0.0f);
    return gd_v3_scale(gd_v3(gd_v3_length(b.x), gd_v3_length(b.y), gd_v3_length(b.z)), sign);
}

/* The rotation without scale, turned the right way round if the basis mirrors. */
static GdBasis rotation_of(GdBasis b)
{
    b = gd_basis_orthonormalized(b);
    if (gd_basis_determinant(b) < 0.0f) {
        b.x = gd_v3_neg(b.x);
        b.y = gd_v3_neg(b.y);
        b.z = gd_v3_neg(b.z);
    }
    return b;
}

GdVec3 gd_basis_get_euler(GdBasis b)
{
    const float epsilon = 0.00001f;
    GdVec3      e;
    float       m12;

    b   = rotation_of(b);
    m12 = AT(b, 1, 2);
    if (m12 < 1.0f - epsilon) {
        if (m12 > -(1.0f - epsilon)) {
            if (AT(b, 1, 0) == 0.0f && AT(b, 0, 1) == 0.0f && AT(b, 0, 2) == 0.0f && AT(b, 2, 0) == 0.0f &&
                AT(b, 0, 0) == 1.0f) {
                /* A pure rotation around X: the simplest angles, as Godot gives them. */
                return gd_v3(atan2f(-m12, AT(b, 1, 1)), 0.0f, 0.0f);
            }
            e.x = asinf(-m12);
            e.y = atan2f(AT(b, 0, 2), AT(b, 2, 2));
            e.z = atan2f(AT(b, 1, 0), AT(b, 1, 1));
        } else {
            e.x = GD_PI * 0.5f;
            e.y = atan2f(AT(b, 0, 1), AT(b, 0, 0));
            e.z = 0.0f;
        }
    } else {
        e.x = -GD_PI * 0.5f;
        e.y = -atan2f(AT(b, 0, 1), AT(b, 0, 0));
        e.z = 0.0f;
    }
    return e;
}

/* --- Quaternion ------------------------------------------------------------------------- */

/* Of a basis that is a rotation. */
static GdQuat quat_of(GdBasis b)
{
    const float trace = AT(b, 0, 0) + AT(b, 1, 1) + AT(b, 2, 2);
    float       q[4], s;

    if (trace > 0.0f) {
        s    = sqrtf(trace + 1.0f);
        q[3] = s * 0.5f;
        s    = 0.5f / s;
        q[0] = (AT(b, 2, 1) - AT(b, 1, 2)) * s;
        q[1] = (AT(b, 0, 2) - AT(b, 2, 0)) * s;
        q[2] = (AT(b, 1, 0) - AT(b, 0, 1)) * s;
    } else {
        const int i = AT(b, 0, 0) < AT(b, 1, 1) ? (AT(b, 1, 1) < AT(b, 2, 2) ? 2 : 1)
                                                : (AT(b, 0, 0) < AT(b, 2, 2) ? 2 : 0);
        const int j = (i + 1) % 3, k = (i + 2) % 3;
        s    = sqrtf(AT(b, i, i) - AT(b, j, j) - AT(b, k, k) + 1.0f);
        q[i] = s * 0.5f;
        s    = 0.5f / s;
        q[3] = (AT(b, k, j) - AT(b, j, k)) * s;
        q[j] = (AT(b, j, i) + AT(b, i, j)) * s;
        q[k] = (AT(b, k, i) + AT(b, i, k)) * s;
    }
    return gd_quat(q[0], q[1], q[2], q[3]);
}

GdQuat gd_basis_get_rotation_quaternion(GdBasis b)
{
    return quat_of(rotation_of(b));
}

GdBasis gd_basis_from_quat(GdQuat q)
{
    const float d = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w, s = 2.0f / d;
    const float xs = q.x * s, ys = q.y * s, zs = q.z * s;
    const float wx = q.w * xs, wy = q.w * ys, wz = q.w * zs;
    const float xx = q.x * xs, xy = q.x * ys, xz = q.x * zs;
    const float yy = q.y * ys, yz = q.y * zs, zz = q.z * zs;
    GdBasis     b;

    AT(b, 0, 0) = 1.0f - (yy + zz);
    AT(b, 0, 1) = xy - wz;
    AT(b, 0, 2) = xz + wy;
    AT(b, 1, 0) = xy + wz;
    AT(b, 1, 1) = 1.0f - (xx + zz);
    AT(b, 1, 2) = yz - wx;
    AT(b, 2, 0) = xz - wy;
    AT(b, 2, 1) = yz + wx;
    AT(b, 2, 2) = 1.0f - (xx + yy);
    return b;
}

GdQuat gd_quat_normalized(GdQuat q)
{
    const float length = gd_quat_length(q);
    q.x /= length;
    q.y /= length;
    q.z /= length;
    q.w /= length;
    return q;
}

GdQuat gd_quat_from_axis_angle(GdVec3 axis, float angle)
{
    const float d = gd_v3_length(axis);
    float       s;

    if (d == 0.0f) {
        return gd_quat(0.0f, 0.0f, 0.0f, 0.0f);
    }
    s = sinf(angle * 0.5f) / d;
    return gd_quat(axis.x * s, axis.y * s, axis.z * s, cosf(angle * 0.5f));
}

GdQuat gd_quat_from_euler(GdVec3 e)
{
    const float c1 = cosf(e.y * 0.5f), s1 = sinf(e.y * 0.5f);
    const float c2 = cosf(e.x * 0.5f), s2 = sinf(e.x * 0.5f);
    const float c3 = cosf(e.z * 0.5f), s3 = sinf(e.z * 0.5f);

    return gd_quat(s1 * c2 * s3 + c1 * s2 * c3, s1 * c2 * c3 - c1 * s2 * s3, -s1 * s2 * c3 + c1 * c2 * s3,
                   s1 * s2 * s3 + c1 * c2 * c3);
}

GdVec3 gd_quat_get_euler(GdQuat q)
{
    return gd_basis_get_euler(gd_basis_from_quat(q));
}

GdQuat gd_quat_mul(GdQuat a, GdQuat b)
{
    return gd_quat(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y + a.y * b.w + a.z * b.x - a.x * b.z,
                   a.w * b.z + a.z * b.w + a.x * b.y - a.y * b.x, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}

GdVec3 gd_quat_xform(GdQuat q, GdVec3 v)
{
    const GdVec3 u = gd_v3(q.x, q.y, q.z);
    const GdVec3 uv = gd_v3_cross(u, v);
    return gd_v3_add(v, gd_v3_scale(gd_v3_add(gd_v3_scale(uv, q.w), gd_v3_cross(u, uv)), 2.0f));
}

GdQuat gd_quat_slerp(GdQuat a, GdQuat b, float t)
{
    float cosine = gd_quat_dot(a, b), wa, wb;

    if (cosine < 0.0f) {
        cosine = -cosine;
        b.x = -b.x;
        b.y = -b.y;
        b.z = -b.z;
        b.w = -b.w;
    }
    if (1.0f - cosine > 0.00001f) {
        const float omega = acosf(cosine), sine = sinf(omega);
        wa = sinf((1.0f - t) * omega) / sine;
        wb = sinf(t * omega) / sine;
    } else {
        wa = 1.0f - t;
        wb = t;
    }
    return gd_quat(wa * a.x + wb * b.x, wa * a.y + wb * b.y, wa * a.z + wb * b.z, wa * a.w + wb * b.w);
}

float gd_quat_angle_to(GdQuat from, GdQuat to)
{
    const float d = gd_quat_dot(from, to);
    return acosf(gd_clampf(d * d * 2.0f - 1.0f, -1.0f, 1.0f));
}

GdBasis gd_basis_slerp(GdBasis from, GdBasis to, float weight)
{
    return gd_basis_from_quat(gd_quat_slerp(quat_of(from), quat_of(to), weight));
}

/* --- Transform3D ------------------------------------------------------------------------ */

GdTransform gd_xform_identity(void)
{
    GdTransform t;
    t.basis  = gd_basis_identity();
    t.origin = gd_v3(0.0f, 0.0f, 0.0f);
    return t;
}

GdTransform gd_xform(GdBasis basis, GdVec3 origin)
{
    GdTransform t;
    t.basis  = basis;
    t.origin = origin;
    return t;
}

GdVec3 gd_xform_xform(GdTransform t, GdVec3 v)
{
    return gd_v3_add(gd_basis_xform(t.basis, v), t.origin);
}

GdVec3 gd_xform_xform_inv(GdTransform t, GdVec3 v)
{
    return gd_basis_xform_inv(t.basis, gd_v3_sub(v, t.origin));
}

GdTransform gd_xform_mul(GdTransform a, GdTransform b)
{
    GdTransform out;
    out.basis  = gd_basis_mul(a.basis, b.basis);
    out.origin = gd_xform_xform(a, b.origin);
    return out;
}

GdTransform gd_xform_inverse(GdTransform t)
{
    GdTransform out;
    out.basis  = gd_basis_transposed(t.basis);
    out.origin = gd_basis_xform(out.basis, gd_v3_neg(t.origin));
    return out;
}

GdTransform gd_xform_affine_inverse(GdTransform t)
{
    GdTransform out;
    out.basis  = gd_basis_inverse(t.basis);
    out.origin = gd_basis_xform(out.basis, gd_v3_neg(t.origin));
    return out;
}

GdTransform gd_xform_orthonormalized(GdTransform t)
{
    t.basis = gd_basis_orthonormalized(t.basis);
    return t;
}

GdTransform gd_xform_interpolate_with(GdTransform from, GdTransform to, float weight)
{
    const GdVec3 scale = gd_v3_lerp(gd_basis_get_scale(from.basis), gd_basis_get_scale(to.basis), weight);
    GdTransform  out;

    out.basis   = gd_basis_from_quat(gd_quat_normalized(
        gd_quat_slerp(quat_of(rotation_of(from.basis)), quat_of(rotation_of(to.basis)), weight)));
    out.basis.x = gd_v3_scale(out.basis.x, scale.x);
    out.basis.y = gd_v3_scale(out.basis.y, scale.y);
    out.basis.z = gd_v3_scale(out.basis.z, scale.z);
    out.origin  = gd_v3_lerp(from.origin, to.origin, weight);
    return out;
}

GdTransform gd_xform_looking_at(GdTransform t, GdVec3 target, GdVec3 up, bool use_model_front)
{
    t.basis = gd_basis_looking_at(gd_v3_sub(target, t.origin), up, use_model_front);
    return t;
}

GdTransform gd_xform_translated(GdTransform t, GdVec3 offset)
{
    t.origin = gd_v3_add(t.origin, offset);
    return t;
}

GdTransform gd_xform_translated_local(GdTransform t, GdVec3 offset)
{
    t.origin = gd_v3_add(t.origin, gd_basis_xform(t.basis, offset));
    return t;
}

GdTransform gd_xform_rotated(GdTransform t, GdVec3 axis, float angle)
{
    const GdBasis r = gd_basis_from_axis_angle(axis, angle);
    t.basis  = gd_basis_mul(r, t.basis);
    t.origin = gd_basis_xform(r, t.origin);
    return t;
}

GdTransform gd_xform_rotated_local(GdTransform t, GdVec3 axis, float angle)
{
    t.basis = gd_basis_mul(t.basis, gd_basis_from_axis_angle(axis, angle));
    return t;
}

GdTransform gd_xform_scaled(GdTransform t, GdVec3 scale)
{
    t.basis  = gd_basis_scaled(t.basis, scale);
    t.origin = gd_v3_mul(t.origin, scale);
    return t;
}

GdTransform gd_xform_scaled_local(GdTransform t, GdVec3 scale)
{
    t.basis.x = gd_v3_scale(t.basis.x, scale.x);
    t.basis.y = gd_v3_scale(t.basis.y, scale.y);
    t.basis.z = gd_v3_scale(t.basis.z, scale.z);
    return t;
}
