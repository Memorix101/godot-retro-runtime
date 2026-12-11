# Godot's API in C

A component in C can be written the way the script would be written in GDScript.
`runtime/core/gd_api.h` has Godot's value types, the properties and methods of its nodes,
Input and the scene tree under their own names, with the prefix `gd_`. A script is carried
over line by line; no component has to reach into a node's matrix, and none calls the
runtime's own `rr_` functions (`runtime/core/rr_scene.h`), which `gd_api.h` is built on.
The registration block of a component (`runtime/core/rr_component.h`) is all that keeps
the other prefix.

```gdscript
# GDScript
var target := target_node.global_transform
height = lerp(position.y, target.origin.y + 3.0, clamp(damping * delta, 0.0, 1.0))
position = Vector3(target.origin.x, height, target.origin.z + distance)
look_at(target.origin)
```

```c
/* C */
const GdTransform target = gd_get_global_transform(c->target);
const float height = gd_lerpf(gd_get_position(self).y, target.origin.y + 3.0f,
                              gd_clampf(c->damping * dt, 0.0f, 1.0f));
gd_set_position(self, gd_v3(target.origin.x, height, target.origin.z + c->distance));
gd_look_at(self, target.origin, GD_V3_UP);
```

The demos in `runtime/game/` are written this way. In `airplane.c` the camera follows the plane with
`gd_look_at`, the plane is turned with `gd_set_rotation_degrees` and the bullets fly with
`gd_translate`.

The functions do what Godot's do. `make test` compares 91 results of the maths with what
Godot itself gives for the same calls (`tools/gd_api_test.c` and
`tools/gd_api_reference.gd`).

## How GDScript reads in C

| GDScript | C |
|----------|---|
| `float`, `int`, `bool` | `float`, `int32_t`, `bool` |
| `Vector2`, `Vector3`, `Quaternion`, `Color` | `GdVec2`, `GdVec3`, `GdQuat`, `GdColor` |
| `Basis`, `Transform3D` | `GdBasis` (`x`, `y`, `z`), `GdTransform` (`basis`, `origin`) |
| `Vector3(1, 2, 3)`, `Vector3.UP` | `gd_v3(1.0f, 2.0f, 3.0f)`, `GD_V3_UP` |
| `a + b`, `a - b`, `a * 2.0`, `-a` | `gd_v3_add(a, b)`, `gd_v3_sub(a, b)`, `gd_v3_scale(a, 2.0f)`, `gd_v3_neg(a)` |
| `a.dot(b)`, `a.normalized()` | `gd_v3_dot(a, b)`, `gd_v3_normalized(a)` |
| `basis * v`, `transform * v` | `gd_basis_xform(basis, v)`, `gd_xform_xform(transform, v)` |
| `a * b` of two bases or transforms | `gd_basis_mul(a, b)`, `gd_xform_mul(a, b)` |
| `node.position` | `gd_get_position(node)` |
| `node.position = v` | `gd_set_position(node, v)` |
| `node.position.y += 1.0` | `v = gd_get_position(node); v.y += 1.0f; gd_set_position(node, v);` |
| `node.look_at(p)` | `gd_look_at(node, p, GD_V3_UP)` |
| `$Path`, `get_node("Path")` | `gd_get_node(self, "Path", true)` |
| `delta` | the `dt` of the update handler |

C has no default arguments: where Godot leaves one out (`up` of `look_at`), it is written
out. Angles are radians, as in Godot; `gd_deg_to_rad` and `rotation_degrees` are there too.

A node function that is given `NULL` stops the program with a message, as a script error
does in Godot. An exported node that may be left empty is tested first.

## What is there

**Numbers.** `lerpf`, `lerp_angle`, `inverse_lerp`, `remap`, `clampf`/`clampi`,
`move_toward`, `rotate_toward`, `angle_difference`, `smoothstep`, `snappedf`,
`wrapf`/`wrapi`, `pingpong`, `fposmod`/`posmod`, `signf`/`signi`, `absf`/`absi`,
`minf`/`maxf`/`mini`/`maxi`, `deg_to_rad`, `rad_to_deg`, `db_to_linear`, `linear_to_db`,
`is_equal_approx`, `is_zero_approx`. `sin`, `sqrt`, `floor` and the like are C's own
(`sinf`, `sqrtf`, `floorf`).

**Random numbers.** `gd_randf`, `gd_randi`, `gd_randf_range`, `gd_randi_range`, `gd_seed`,
`gd_randomize`. The numbers are the same in every run until `gd_randomize()` is called
(Godot seeds itself at the start).

**Vector2** (`gd_v2_...`) and **Vector3** (`gd_v3_...`). The operators, `dot`, `cross`,
`length`, `length_squared`, `distance_to`, `distance_squared_to`, `direction_to`,
`normalized`, `abs`, `lerp`, `move_toward`, `limit_length`, `clamp`, `slide`, `bounce`,
`reflect`, `project`, `rotated`, `angle_to`; Vector2 also `angle`, `angle_to_point`,
`from_angle`, `orthogonal`; Vector3 also `signed_angle_to`, `slerp`, `sign`, `floor`,
`ceil`, `round`, `min`, `max`, `is_equal_approx`, `is_zero_approx`.

**Quaternion** (`gd_quat_...`). `from_axis_angle`, `from_euler`, `get_euler`, `mul`,
`xform`, `inverse`, `normalized`, `slerp`, `angle_to`, `dot`, `length`.

**Basis** (`gd_basis_...`). `identity`, `from_axis_angle`, `from_euler`, `from_scale`,
`from_quat`, `looking_at`, `xform`, `xform_inv`, `mul`, `inverse`, `transposed`,
`orthonormalized`, `determinant`, `rotated`, `scaled`, `get_scale`, `get_euler`,
`get_rotation_quaternion`, `slerp`.

**Transform3D** (`gd_xform_...`). `identity`, `gd_xform(basis, origin)`, `xform`,
`xform_inv`, `mul`, `inverse`, `affine_inverse`, `orthonormalized`, `interpolate_with`,
`looking_at`, `translated`, `translated_local`, `rotated`, `rotated_local`, `scaled`,
`scaled_local`.

**Color.** `gd_color`, `gd_color_lerp`, `gd_color_from_hsv`.

**Node.** `get_node`, `get_parent`, `get_child_count`, `get_child`, `find_child`,
`is_in_group`, `get_first_node_in_group`, `visible`, `show`, `hide`,
`is_visible_in_tree`.

**Node3D.** `position`, `rotation`, `rotation_degrees`, `scale`, `basis`, `quaternion`,
`transform` and their `global_` forms as `gd_get_...` and `gd_set_...`; `look_at`,
`look_at_from_position`, `rotate`, `rotate_x`/`_y`/`_z`, `rotate_object_local`,
`global_rotate`, `translate`, `translate_object_local`, `global_translate`, `to_local`,
`to_global`, `orthonormalize`, `set_identity`.

**Node2D.** The names end in `_2d` where Node3D has the same: `position_2d`,
`rotation_2d`, `scale_2d`, `global_position_2d`, `global_rotation_2d`, `rotate_2d`,
`translate_2d`, `look_at_2d`, `to_local_2d`, `to_global_2d`; and `move_local_x`,
`move_local_y`, `get_angle_to`.

**Other nodes**, where a vector or a colour goes in or comes out: `modulate`,
`albedo_color`; RigidBody `linear_velocity`, `angular_velocity`, `apply_central_impulse`,
`apply_impulse`, `get_contact_count`, `get_contact_local_normal`; CharacterBody
`move_and_slide`; RayCast `is_colliding`, `get_collider`, `get_collision_point`,
`get_collision_normal`, `force_raycast_update`; audio players `play`, `stop`, `playing`,
`volume_db`, `pitch_scale`; particles `emitting`, `restart`.

CharacterBody also `is_on_floor`, `is_on_wall`, `is_on_ceiling`; ShapeCast
`get_closest_collision_safe_fraction` and `..._unsafe_fraction`; a path's length as
`gd_path_get_length`.

**Nodes whose methods share a name.** Godot has `play()`, `stop()` and `start()` on
several nodes. The audio players have them as `gd_play` and `gd_stop`; the others carry
their node in the name:

- AnimationPlayer: `gd_anim_play(anim, "run")`, `gd_anim_stop`, `gd_anim_is_playing`,
  `gd_anim_get_current_animation`, `gd_anim_set_speed_scale`, `gd_anim_get_speed_scale`,
  `gd_anim_set_blend_time`.
- AnimatedSprite: `gd_sprite_play`, `gd_sprite_stop`, `gd_sprite_is_playing`,
  `gd_sprite_get_animation`, `gd_set_flip_h`, `gd_set_flip_v`.
- Timer: `gd_timer_start(timer, 0.0f)` (0 keeps the wait time of the inspector),
  `gd_timer_stop`, `gd_timer_is_stopped`, `gd_timer_get_time_left`.
- Tweens: `gd_tween_position`, `gd_tween_scale`, `gd_tween_rotation_2d`, `gd_tween_value`
  (each with duration, delay, `GD_TRANS_...` and `GD_EASE_...`), `gd_tween_is_running`,
  `gd_tween_kill`.

**Controls.** `gd_set_text`, `gd_set_disabled`, `gd_is_disabled`, `gd_set_pressed`,
`gd_is_pressed`, `gd_grab_focus`, `gd_get_scroll`, `gd_set_scroll`.

**The tree.** `gd_instantiate(scene)`, `gd_queue_free(self)`, `gd_next_child` (a loop over
the children), `gd_component_or_null`, `gd_emit_signal`, `gd_call`.

**What Godot reaches through `get_tree()` or a singleton** takes the tree, which is
`self->scene`, where it needs one: `gd_next_node_in_group` (a loop over a group),
`gd_get_autoload`, `gd_change_scene`, `gd_quit`, `gd_set_time_scale`, `gd_get_time_scale`,
`gd_tr`, `gd_set_locale`, `gd_get_locale`, `gd_audio_get_bus_index`,
`gd_audio_set_bus_volume_linear`, `gd_audio_get_bus_volume_linear`,
`gd_audio_set_bus_mute`, `gd_audio_is_bus_mute`, `gd_set_background_color`,
`gd_camera2d_reset_smoothing`, and the saved games `gd_save_write` and `gd_save_read`.

**Input.** An action is named once, in the ready handler, and asked for by its id:
`c->act_jump = gd_input_action(self->scene, "jump")`. `gd_input_is_action_pressed`,
`gd_input_is_action_just_pressed`, `gd_input_get_action_strength`, `gd_input_get_axis`,
`gd_input_get_vector`, `gd_input_start_joy_vibration`, `gd_input_stop_joy_vibration`.

## Where Godot does something else

- A CharacterBody keeps no `velocity`: the component has it and passes it to
  `gd_move_and_slide(body, &velocity, dt)`.
- `gd_basis_get_euler` gives the angles of the rotation in a basis, without its scale, as
  Godot's `get_euler` does for a basis that has none.
- `gd_look_at` leaves the node as it is where Godot reports an error (the node is at the
  target, or `up` points along the way to it).
- `gd_find_child` takes a name, not a pattern.
- `gd_input_get_vector` has no dead zone of its own; the strengths of the actions have
  theirs.
- There is no Variant, String, Array or Dictionary: C's own types take their place.

## Adding a function

The maths goes into `runtime/core/gd_math.c`, what needs a node into
`runtime/core/gd_node.c`, both declared in `gd_api.h`. A new maths function gets a line in
`tools/gd_api_test.c` and in `tools/gd_api_reference.gd`, so that the test compares it with
Godot. For translated scripts to use it, it is named in `gd_translator.gd`
([translator.md](translator.md)).
