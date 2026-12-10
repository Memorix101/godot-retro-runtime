# GDScript to C

A component can be written in GDScript instead of C. The translator in
`addons/retro_runtime/translator/` turns the script into a C component of the runtime, so
the game is written in the editor as usual and the consoles still run native code. Hand
written C components keep working next to translated ones.

It does not take every GDScript. There is no Variant at run time: every value must have a
type that the translator can tell, and what it cannot translate stops it with the file
and line. Then nothing is written.

## Use

For now the translator has no button in the editor: it takes too little of GDScript yet.
It runs from the command line:

```
godot --headless --path . --script res://addons/retro_runtime/translator/translate_cli.gd -- res://path/to/script.gd
```

The scripts given are added to the list; every script of the list is translated. With no
script given, the list is translated again.

Then the runtime is built again (`make`, or the console's Makefile): the C is part of the
build like the hand written components. The editor's run buttons translate the scripts
of the list again before they run the platform's build command, so the C they build is
never older than the saved scripts.

The translator reads the script files, so a script must be saved (Ctrl+S) to be
translated as it is in the editor.

A new script with a `class_name` is known to Godot's command line only after an import
(`godot --headless --path . --import`, which `make packages` runs too).

## What is written

`runtime/game/gen/`:

| File | What |
|------|------|
| `<name>.h`, `<name>.c` | the component of one script, named after its `class_name`, or after the file name in PascalCase (`view.gd` becomes `View`) |
| `translated.c` | `gen_register_components()`, which registers them; `game.c` calls it |
| `translated.txt` | the list of translated scripts and their components, a tab between them |

The translated code builds on `runtime/core/gd_api.h`, Godot's value types and functions in
C, which hand written components use as well ([godot-api.md](godot-api.md)).

The generated files are part of the repository, so the consoles build without Godot. They
are not edited by hand: the script is changed and translated again. A script that is
removed from `translated.txt` loses its files at the next translation.

The exporter reads `translated.txt`. A node with a translated script gets the component
of that name, also when the script has no `class_name`. While a scene is exported its
nodes are in Godot's tree for two frames; translated scripts are taken off the nodes for
that time, so that they do not run in the exporter.

## How a script becomes C

- The member variables become a struct, `@export` ones as exported fields of the
  component (float, int, bool and nodes).
- Each function becomes a C function `<Component>_<name>(Node *gd_node, <Component>
  *gd_self, ...)`, and `<Component>_<name>_on(Node *node, ...)` for calls from other
  scripts.
- Before `_ready`, as in Godot, the members get their first values and the `@onready`
  members theirs; `$Path`, `get_node()` and `get_node_or_null()` look the node up by its
  path at run time. Input action names are looked up once there too.
- `_physics_process` and `_process` are the component's update; `delta` is the frame
  time, and `get_physics_process_delta_time()` gives it too.
- The methods that signals of the scenes are connected to become signal handlers. They
  take nothing or one node.
- A member or method of a node with a translated script is reached through the component
  of that node (`target.linear_speed`, `target.get_vehicle_position()` when `target` is a
  `Vehicle`).
- `node.rotation` is kept as the angles that were set, as Godot does: `rotation.x +=
  speed` turns a wheel on past half a turn instead of jumping.

## Types

Where the script gives no type, the translator works one out:

- a variable has the type of the value it starts with; one that is given a whole number
  and a number with a fraction is a float;
- a parameter has the type of the values the function is called with, and a parameter of
  `_process` and `_physics_process` is a float;
- a function returns the type of what its `return` statements give back;
- a node from `$Path` or `get_node()` has the class of the node at that path in the
  project's scenes that use the script. The translator opens those scenes to look.
  Where the path is not in any of them, the variable needs a type.

What cannot be worked out is an error, for example a variable that holds a number in one
place and a node in another.

## What is supported

- Types: `bool`, `int` (32 bits), `float`, `Vector3`, `Basis`, `Transform3D`, nodes.
- Statements: `var`, assignment with `=` and `+=` and the like, `if`/`elif`/`else`,
  `while`, `for` over `range()`, a whole number or a list written out (`for wheel in
  [a, b]`), `break`, `continue`, `return`, `pass`.
- Operators on numbers, bools and vectors, `and`/`or`/`not`, `a if c else b`, `as`.
- Godot's functions `abs`, `sign`, `clamp`, `min`, `max`, `lerp`, `lerp_angle`,
  `inverse_lerp`, `remap`, `move_toward`, `sqrt`, `sin`, `cos`, `tan`, `asin`, `acos`,
  `atan`, `atan2`, `pow`, `exp`, `log`, `floor`, `ceil`, `round`, `fmod`, `fposmod`,
  `posmod`, `wrap`, `smoothstep`, `snappedf`, `pingpong`, `angle_difference`,
  `rotate_toward`, `is_equal_approx`, `is_zero_approx`, `deg_to_rad`, `rad_to_deg`,
  `db_to_linear`, `linear_to_db`, `randf`, `randf_range`, `randi_range`, `randomize`, their
  typed variants (`absf`, `clampi`, ...), and `float()`, `int()`, `bool()`.
- `Vector3`: `x`, `y`, `z`, `dot`, `cross`, `length`, `length_squared`, `normalized`,
  `lerp`, `slerp`, `move_toward`, `distance_to`, `distance_squared_to`, `direction_to`,
  `angle_to`, `signed_angle_to`, `limit_length`, `clamp`, `min`, `max`, `slide`, `bounce`,
  `reflect`, `project`, `rotated`, `abs`, `sign`, `floor`, `ceil`, `round`,
  `is_equal_approx`, `is_zero_approx`, and the constants (`Vector3.UP`, ...).
  `Basis`: `x`, `y`, `z`, `orthonormalized`, `inverse`, `transposed`, `determinant`,
  `rotated`, `scaled`, `slerp`, `get_scale`, `get_euler`.
  `Transform3D`: `basis`, `origin`, `interpolate_with`, `orthonormalized`, `inverse`,
  `affine_inverse`, `looking_at`, `translated`, `translated_local`, `rotated`,
  `rotated_local`, `scaled`, `scaled_local`. Products of bases and transforms with vectors
  and each other.
- `Input.get_axis`, `is_action_pressed`, `is_action_just_pressed`,
  `get_action_strength`, with the action named by a string written out.
- Node3D: `position`, `rotation`, `rotation_degrees`, `scale`, `basis`, `transform`,
  `global_position`, `global_rotation`, `global_basis`, `global_transform`, `visible`,
  `show`, `hide`, `is_visible_in_tree`, `look_at` (with the target alone),
  `rotate_x`/`_y`/`_z`, `rotate`, `rotate_object_local`, `global_rotate`, `translate`,
  `translate_object_local`, `global_translate`, `to_local`, `to_global`, `orthonormalize`,
  `set_identity`, `get_transform`, `get_global_transform`.
- RigidBody3D: `linear_velocity`, `angular_velocity`, `apply_central_impulse`,
  `apply_impulse` (with the position). RayCast3D: `is_colliding`, `get_collision_normal`,
  `get_collision_point`, `force_raycast_update`. AudioStreamPlayer (also 2D and 3D):
  `volume_db`, `pitch_scale`, `playing`, `play`, `stop`. Particles: `emitting` (set only),
  `restart`.

The tables `PROPS` and `METHODS` in `gd_translator.gd` and the functions in
`runtime/core/gd_api.h` are where more of Godot's API goes. What was added last (from
`rotation_degrees` and `look_at` on, and the functions from `wrap` on) is in `gd_api.h`
and compared with Godot there, but no translated script of the repository uses it yet.

Not supported: a script that extends another script, strings other than action names
and node paths, arrays and dictionaries, `match`, `await`, signals emitted by the script,
lambdas, enums, static functions, 2D. A script that uses them is not translated, with the
line that has them.

## The test: Kenney's Starter Kit Racing

`scenes/kenney_racing.tscn` is the Starter Kit Racing demo with the kit's own scripts,
`vehicle.gd` and `view.gd`, as they are in Kenney's repository (only a comment on top was
added), instead of the placeholders of the hand written C port in
`runtime/game/starter_racing.c`. The kit's input actions `left`, `right`, `forward` and
`back` are in the project, with the keys and buttons of the demo's own. The scene is not
in the menu; it is run by name:

```
build/pc/retro --data build/pkg/pc kenney_racing
```

Driven by the same recorded input as the hand written port, the screen showed the same
picture, byte for byte, at frames 120, 300 and 600; at frame 900 a few pixels differed.
The hand written port keeps the wheel angle below a full turn and the translation does
not, as in Godot. The run with the translated scripts was checked on the PC only.
