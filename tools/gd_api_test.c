/* Prints what the maths of runtime/core/gd_api.h gives for a list of calls. The script
 * tools/gd_api_reference.gd prints what Godot gives for the same calls, in the same form:
 * `make test` compares the two. A call that is added here is added there. */
#include <stdio.h>

#include "../runtime/core/gd_api.h"

static void f1(const char *name, float v)
{
    printf("gdapi: %s %.3f\n", name, (double)v);
}

static void v2(const char *name, GdVec2 v)
{
    printf("gdapi: %s %.3f %.3f\n", name, (double)v.x, (double)v.y);
}

static void v3(const char *name, GdVec3 v)
{
    printf("gdapi: %s %.3f %.3f %.3f\n", name, (double)v.x, (double)v.y, (double)v.z);
}

static void q4(const char *name, GdQuat q)
{
    printf("gdapi: %s %.3f %.3f %.3f %.3f\n", name, (double)q.x, (double)q.y, (double)q.z, (double)q.w);
}

static void b9(const char *name, GdBasis b)
{
    printf("gdapi: %s %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f\n", name, (double)b.x.x, (double)b.x.y,
           (double)b.x.z, (double)b.y.x, (double)b.y.y, (double)b.y.z, (double)b.z.x, (double)b.z.y, (double)b.z.z);
}

static void t12(const char *name, GdTransform t)
{
    b9(name, t.basis);
    v3(name, t.origin);
}

int main(void)
{
    const GdVec2 a2 = gd_v2(3.0f, -2.0f), b2 = gd_v2(-1.0f, 4.0f), n2 = gd_v2(0.6f, 0.8f);
    const GdVec3 a = gd_v3(1.0f, 2.0f, -3.0f), b = gd_v3(-2.0f, 0.5f, 4.0f);
    const GdVec3 n = gd_v3(0.0f, 0.6f, 0.8f), axis = gd_v3_normalized(gd_v3(1.0f, 1.0f, 0.0f));
    const GdVec3 e = gd_v3(0.4f, -1.1f, 2.0f), e2 = gd_v3(-0.7f, 0.3f, 1.2f), s = gd_v3(1.0f, 2.0f, 0.5f);
    const GdQuat q = gd_quat_from_euler(e), r = gd_quat_from_euler(e2);
    const GdBasis m = gd_basis_from_euler(e), m2 = gd_basis_from_euler(e2);
    const GdTransform t = gd_xform(gd_basis_scaled(m, s), a), u = gd_xform(m2, b);
    const GdColor c = gd_color_from_hsv(0.6f, 0.7f, 0.8f, 1.0f);

    f1("wrapf", gd_wrapf(370.0f, 0.0f, 360.0f));
    f1("wrapf_negative", gd_wrapf(-30.0f, 0.0f, 360.0f));
    f1("wrapi", (float)gd_wrapi(-1, 0, 5));
    f1("smoothstep", gd_smoothstep(0.0f, 2.0f, 0.5f));
    f1("snappedf", gd_snappedf(7.3f, 0.5f));
    f1("pingpong", gd_pingpong(7.5f, 3.0f));
    f1("angle_difference", gd_angle_difference(0.3f, 5.9f));
    f1("rotate_toward", gd_rotate_toward(0.3f, 5.9f, 0.2f));
    f1("lerp_angle", gd_lerp_angle(0.3f, 5.9f, 0.25f));
    f1("move_toward", gd_move_toward(1.0f, 5.0f, 0.75f));
    f1("remap", gd_remap(3.0f, 1.0f, 5.0f, -10.0f, 10.0f));
    f1("fposmod", gd_fposmod(-7.5f, 2.0f));
    f1("posmod", (float)gd_posmod(-7, 3));
    f1("db_to_linear", gd_db_to_linear(-6.0f));
    f1("linear_to_db", gd_linear_to_db(0.25f));

    f1("v2_angle", gd_v2_angle(a2));
    f1("v2_angle_to", gd_v2_angle_to(a2, b2));
    f1("v2_angle_to_point", gd_v2_angle_to_point(a2, b2));
    f1("v2_cross", gd_v2_cross(a2, b2));
    v2("v2_rotated", gd_v2_rotated(a2, 0.7f));
    v2("v2_slide", gd_v2_slide(a2, n2));
    v2("v2_bounce", gd_v2_bounce(a2, n2));
    v2("v2_reflect", gd_v2_reflect(a2, n2));
    v2("v2_project", gd_v2_project(a2, b2));
    v2("v2_limit_length", gd_v2_limit_length(a2, 2.0f));
    v2("v2_move_toward", gd_v2_move_toward(a2, b2, 1.5f));
    v2("v2_direction_to", gd_v2_direction_to(a2, b2));
    v2("v2_orthogonal", gd_v2_orthogonal(a2));
    v2("v2_from_angle", gd_v2_from_angle(2.2f));

    v3("v3_cross", gd_v3_cross(a, b));
    f1("v3_angle_to", gd_v3_angle_to(a, b));
    f1("v3_signed_angle_to", gd_v3_signed_angle_to(a, b, GD_V3_UP));
    v3("v3_rotated", gd_v3_rotated(a, axis, 0.9f));
    v3("v3_slerp", gd_v3_slerp(a, b, 0.3f));
    v3("v3_slide", gd_v3_slide(a, n));
    v3("v3_bounce", gd_v3_bounce(a, n));
    v3("v3_reflect", gd_v3_reflect(a, n));
    v3("v3_project", gd_v3_project(a, b));
    v3("v3_limit_length", gd_v3_limit_length(a, 2.0f));
    v3("v3_move_toward", gd_v3_move_toward(a, b, 1.5f));
    v3("v3_direction_to", gd_v3_direction_to(a, b));

    printf("gdapi: color_from_hsv %.3f %.3f %.3f\n", (double)c.r, (double)c.g, (double)c.b);

    q4("quat_from_euler", q);
    q4("quat_from_axis_angle", gd_quat_from_axis_angle(axis, 0.9f));
    q4("quat_mul", gd_quat_mul(q, r));
    q4("quat_slerp", gd_quat_slerp(q, r, 0.3f));
    q4("quat_inverse", gd_quat_inverse(q));
    v3("quat_xform", gd_quat_xform(q, a));
    v3("quat_get_euler", gd_quat_get_euler(q));
    f1("quat_angle_to", gd_quat_angle_to(q, r));

    b9("basis_from_euler", m);
    b9("basis_from_axis_angle", gd_basis_from_axis_angle(axis, 0.9f));
    b9("basis_from_quat", gd_basis_from_quat(r));
    b9("basis_looking_at", gd_basis_looking_at(b, GD_V3_UP, false));
    b9("basis_looking_at_front", gd_basis_looking_at(b, GD_V3_UP, true));
    b9("basis_mul", gd_basis_mul(m, m2));
    b9("basis_rotated", gd_basis_rotated(m, axis, 0.9f));
    b9("basis_scaled", gd_basis_scaled(m, s));
    b9("basis_inverse", gd_basis_inverse(gd_basis_scaled(m, s)));
    b9("basis_transposed", gd_basis_transposed(m));
    b9("basis_slerp", gd_basis_slerp(m, m2, 0.3f));
    f1("basis_determinant", gd_basis_determinant(gd_basis_scaled(m, s)));
    v3("basis_get_euler", gd_basis_get_euler(gd_basis_mul(m, m2)));
    v3("basis_get_scale", gd_basis_get_scale(gd_basis_scaled(m, s)));
    v3("basis_xform", gd_basis_xform(m, a));
    v3("basis_xform_inv", gd_basis_xform_inv(m, a));
    q4("basis_get_rotation_quaternion", gd_basis_get_rotation_quaternion(gd_basis_scaled(m, s)));

    v3("xform_xform", gd_xform_xform(t, b));
    v3("xform_xform_inv", gd_xform_xform_inv(u, a));
    t12("xform_mul", gd_xform_mul(t, u));
    t12("xform_inverse", gd_xform_inverse(u));
    t12("xform_affine_inverse", gd_xform_affine_inverse(t));
    t12("xform_interpolate_with", gd_xform_interpolate_with(t, u, 0.3f));
    t12("xform_looking_at", gd_xform_looking_at(t, gd_v3(5.0f, 1.0f, 2.0f), GD_V3_UP, false));
    t12("xform_translated", gd_xform_translated(t, b));
    t12("xform_translated_local", gd_xform_translated_local(t, b));
    t12("xform_rotated", gd_xform_rotated(t, axis, 0.9f));
    t12("xform_rotated_local", gd_xform_rotated_local(t, axis, 0.9f));
    t12("xform_scaled", gd_xform_scaled(t, s));
    t12("xform_scaled_local", gd_xform_scaled_local(t, s));
    return 0;
}
