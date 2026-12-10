extends SceneTree
## Prints what Godot gives for the calls of tools/gd_api_test.c, in the form that program
## prints what runtime/core/gd_api.h gives for them. `make test` compares the two.
##
##   godot --headless --path . --script res://tools/gd_api_reference.gd


func f1(name: String, v: float) -> void:
	print("gdapi: %s %.3f" % [name, v])


func v2(name: String, v: Vector2) -> void:
	print("gdapi: %s %.3f %.3f" % [name, v.x, v.y])


func v3(name: String, v: Vector3) -> void:
	print("gdapi: %s %.3f %.3f %.3f" % [name, v.x, v.y, v.z])


func q4(name: String, q: Quaternion) -> void:
	print("gdapi: %s %.3f %.3f %.3f %.3f" % [name, q.x, q.y, q.z, q.w])


func b9(name: String, b: Basis) -> void:
	print("gdapi: %s %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f" % [name, b.x.x, b.x.y, b.x.z,
			b.y.x, b.y.y, b.y.z, b.z.x, b.z.y, b.z.z])


func t12(name: String, t: Transform3D) -> void:
	b9(name, t.basis)
	v3(name, t.origin)


func _initialize() -> void:
	var a2 := Vector2(3.0, -2.0)
	var b2 := Vector2(-1.0, 4.0)
	var n2 := Vector2(0.6, 0.8)
	var a := Vector3(1.0, 2.0, -3.0)
	var b := Vector3(-2.0, 0.5, 4.0)
	var n := Vector3(0.0, 0.6, 0.8)
	var axis := Vector3(1.0, 1.0, 0.0).normalized()
	var e := Vector3(0.4, -1.1, 2.0)
	var e2 := Vector3(-0.7, 0.3, 1.2)
	var s := Vector3(1.0, 2.0, 0.5)
	var q := Quaternion.from_euler(e)
	var r := Quaternion.from_euler(e2)
	var m := Basis.from_euler(e)
	var m2 := Basis.from_euler(e2)
	var t := Transform3D(m.scaled(s), a)
	var u := Transform3D(m2, b)
	var c := Color.from_hsv(0.6, 0.7, 0.8)

	f1("wrapf", wrapf(370.0, 0.0, 360.0))
	f1("wrapf_negative", wrapf(-30.0, 0.0, 360.0))
	f1("wrapi", wrapi(-1, 0, 5))
	f1("smoothstep", smoothstep(0.0, 2.0, 0.5))
	f1("snappedf", snappedf(7.3, 0.5))
	f1("pingpong", pingpong(7.5, 3.0))
	f1("angle_difference", angle_difference(0.3, 5.9))
	f1("rotate_toward", rotate_toward(0.3, 5.9, 0.2))
	f1("lerp_angle", lerp_angle(0.3, 5.9, 0.25))
	f1("move_toward", move_toward(1.0, 5.0, 0.75))
	f1("remap", remap(3.0, 1.0, 5.0, -10.0, 10.0))
	f1("fposmod", fposmod(-7.5, 2.0))
	f1("posmod", posmod(-7, 3))
	f1("db_to_linear", db_to_linear(-6.0))
	f1("linear_to_db", linear_to_db(0.25))

	f1("v2_angle", a2.angle())
	f1("v2_angle_to", a2.angle_to(b2))
	f1("v2_angle_to_point", a2.angle_to_point(b2))
	f1("v2_cross", a2.cross(b2))
	v2("v2_rotated", a2.rotated(0.7))
	v2("v2_slide", a2.slide(n2))
	v2("v2_bounce", a2.bounce(n2))
	v2("v2_reflect", a2.reflect(n2))
	v2("v2_project", a2.project(b2))
	v2("v2_limit_length", a2.limit_length(2.0))
	v2("v2_move_toward", a2.move_toward(b2, 1.5))
	v2("v2_direction_to", a2.direction_to(b2))
	v2("v2_orthogonal", a2.orthogonal())
	v2("v2_from_angle", Vector2.from_angle(2.2))

	v3("v3_cross", a.cross(b))
	f1("v3_angle_to", a.angle_to(b))
	f1("v3_signed_angle_to", a.signed_angle_to(b, Vector3.UP))
	v3("v3_rotated", a.rotated(axis, 0.9))
	v3("v3_slerp", a.slerp(b, 0.3))
	v3("v3_slide", a.slide(n))
	v3("v3_bounce", a.bounce(n))
	v3("v3_reflect", a.reflect(n))
	v3("v3_project", a.project(b))
	v3("v3_limit_length", a.limit_length(2.0))
	v3("v3_move_toward", a.move_toward(b, 1.5))
	v3("v3_direction_to", a.direction_to(b))

	print("gdapi: color_from_hsv %.3f %.3f %.3f" % [c.r, c.g, c.b])

	q4("quat_from_euler", q)
	q4("quat_from_axis_angle", Quaternion(axis, 0.9))
	q4("quat_mul", q * r)
	q4("quat_slerp", q.slerp(r, 0.3))
	q4("quat_inverse", q.inverse())
	v3("quat_xform", q * a)
	v3("quat_get_euler", q.get_euler())
	f1("quat_angle_to", q.angle_to(r))

	b9("basis_from_euler", m)
	b9("basis_from_axis_angle", Basis(axis, 0.9))
	b9("basis_from_quat", Basis(r))
	b9("basis_looking_at", Basis.looking_at(b, Vector3.UP))
	b9("basis_looking_at_front", Basis.looking_at(b, Vector3.UP, true))
	b9("basis_mul", m * m2)
	b9("basis_rotated", m.rotated(axis, 0.9))
	b9("basis_scaled", m.scaled(s))
	b9("basis_inverse", m.scaled(s).inverse())
	b9("basis_transposed", m.transposed())
	b9("basis_slerp", m.slerp(m2, 0.3))
	f1("basis_determinant", m.scaled(s).determinant())
	v3("basis_get_euler", (m * m2).get_euler())
	v3("basis_get_scale", m.scaled(s).get_scale())
	v3("basis_xform", m * a)
	v3("basis_xform_inv", a * m)
	q4("basis_get_rotation_quaternion", m.scaled(s).get_rotation_quaternion())

	v3("xform_xform", t * b)
	v3("xform_xform_inv", a * u)
	t12("xform_mul", t * u)
	t12("xform_inverse", u.inverse())
	t12("xform_affine_inverse", t.affine_inverse())
	t12("xform_interpolate_with", t.interpolate_with(u, 0.3))
	t12("xform_looking_at", t.looking_at(Vector3(5.0, 1.0, 2.0), Vector3.UP))
	t12("xform_translated", t.translated(b))
	t12("xform_translated_local", t.translated_local(b))
	t12("xform_rotated", t.rotated(axis, 0.9))
	t12("xform_rotated_local", t.rotated_local(axis, 0.9))
	t12("xform_scaled", t.scaled(s))
	t12("xform_scaled_local", t.scaled_local(s))
	quit()
