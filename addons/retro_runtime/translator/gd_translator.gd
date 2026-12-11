## Translates GDScript component scripts to C components of the runtime.
##
## Each script becomes runtime/game/gen/<name>.c and .h: a struct with the script's member
## variables, a C function per GDScript function, and the registration block of a
## component (rr_component.h) under the script's class_name, or its file name in
## PascalCase. runtime/game/gen/translated.c registers them all, translated.txt lists them
## (see manifest.gd). The C builds on runtime/core/gd_api.h, which has Godot's value types and the node
## properties as functions.
##
## There is no Variant at run time: every value has a type that is known when translating.
## Where the script gives none, it is worked out: from the value a variable starts with
## and the values given to it later, from the arguments a function is called with, from
## what a function returns, and for nodes from the scenes of the project that use the
## script (the class of the node at a path). What cannot be worked out, and what the
## translator does not support, stops the translation with the file and line.
##
## Supported: the types bool, int (32 bits in C), float, Vector3, Basis, Transform3D and
## nodes; the properties and methods of nodes in PROPS and METHODS; Godot's maths
## functions; Input actions; @export of numbers, bools and nodes; @onready; signal
## handlers connected in the editor with no argument or one node; calls between translated
## scripts. Not supported: inheritance between scripts, strings, arrays except for a list
## written out after `for ... in`, dictionaries, match, await, lambdas, enums.
extends RefCounted

const Parser := preload("gd_parser.gd")
const Manifest := preload("manifest.gd")

const OUT_DIR := "res://runtime/game/gen"

## Folders that hold no scenes of the game.
const SKIP_DIRS: Array[String] = ["res://.godot", "res://addons", "res://build", "res://godot",
		"res://runtime", "res://third_party", "res://tools"]

const VALUE_TYPES: Array[String] = ["bool", "int", "float", "Vector3", "Basis", "Transform3D"]

const C_KEYWORDS: Array[String] = ["auto", "break", "case", "char", "const", "continue", "default",
		"do", "double", "else", "enum", "extern", "float", "for", "goto", "if", "inline", "int",
		"long", "register", "restrict", "return", "short", "signed", "sizeof", "static", "struct",
		"switch", "typedef", "union", "unsigned", "void", "volatile", "while", "bool", "true",
		"false", "NULL", "node", "abs", "free", "main", "exit", "abort", "printf"]

const AUDIO: Array[String] = ["AudioStreamPlayer", "AudioStreamPlayer2D", "AudioStreamPlayer3D"]
const PARTICLES: Array[String] = ["GPUParticles3D", "CPUParticles3D", "GPUParticles2D", "CPUParticles2D"]

## Node properties: name -> [classes that have it, type, getter, setter]. "" for none.
const PROPS := {
	"position": [["Node3D"], "Vector3", "gd_get_position", "gd_set_position"],
	"rotation": [["Node3D"], "Vector3", "gd_get_rotation", "gd_set_rotation"],
	"rotation_degrees": [["Node3D"], "Vector3", "gd_get_rotation_degrees", "gd_set_rotation_degrees"],
	"scale": [["Node3D"], "Vector3", "gd_get_scale", "gd_set_scale"],
	"basis": [["Node3D"], "Basis", "gd_get_basis", "gd_set_basis"],
	"transform": [["Node3D"], "Transform3D", "gd_get_transform", "gd_set_transform"],
	"global_position": [["Node3D"], "Vector3", "gd_get_global_position", "gd_set_global_position"],
	"global_rotation": [["Node3D"], "Vector3", "gd_get_global_rotation", "gd_set_global_rotation"],
	"global_basis": [["Node3D"], "Basis", "gd_get_global_basis", "gd_set_global_basis"],
	"global_transform": [["Node3D"], "Transform3D", "gd_get_global_transform", "gd_set_global_transform"],
	"visible": [["Node3D"], "bool", "gd_get_visible", "gd_set_visible"],
	"linear_velocity": [["RigidBody3D"], "Vector3", "gd_get_linear_velocity", "gd_set_linear_velocity"],
	"angular_velocity": [["RigidBody3D"], "Vector3", "gd_get_angular_velocity", "gd_set_angular_velocity"],
	"volume_db": [AUDIO, "float", "gd_get_volume_db", "gd_set_volume_db"],
	"pitch_scale": [AUDIO, "float", "gd_get_pitch_scale", "gd_set_pitch_scale"],
	"playing": [AUDIO, "bool", "gd_get_playing", "gd_set_playing"],
	"emitting": [PARTICLES, "bool", "", "gd_set_emitting"],
}

## Node methods: name -> [classes that have it, parameter types, return type, C with the
## node first and then the arguments in place of the %s].
const METHODS := {
	"rotate_x": [["Node3D"], ["float"], "void", "gd_rotate(%s, gd_v3(1.0f, 0.0f, 0.0f), %s)"],
	"rotate_y": [["Node3D"], ["float"], "void", "gd_rotate(%s, gd_v3(0.0f, 1.0f, 0.0f), %s)"],
	"rotate_z": [["Node3D"], ["float"], "void", "gd_rotate(%s, gd_v3(0.0f, 0.0f, 1.0f), %s)"],
	"rotate": [["Node3D"], ["Vector3", "float"], "void", "gd_rotate(%s, %s, %s)"],
	"rotate_object_local": [["Node3D"], ["Vector3", "float"], "void", "gd_rotate_object_local(%s, %s, %s)"],
	"global_rotate": [["Node3D"], ["Vector3", "float"], "void", "gd_global_rotate(%s, %s, %s)"],
	"look_at": [["Node3D"], ["Vector3"], "void", "gd_look_at(%s, %s, GD_V3_UP)"],
	"translate": [["Node3D"], ["Vector3"], "void", "gd_translate(%s, %s)"],
	"translate_object_local": [["Node3D"], ["Vector3"], "void", "gd_translate_object_local(%s, %s)"],
	"global_translate": [["Node3D"], ["Vector3"], "void", "gd_global_translate(%s, %s)"],
	"to_local": [["Node3D"], ["Vector3"], "Vector3", "gd_to_local(%s, %s)"],
	"to_global": [["Node3D"], ["Vector3"], "Vector3", "gd_to_global(%s, %s)"],
	"orthonormalize": [["Node3D"], [], "void", "gd_orthonormalize(%s)"],
	"set_identity": [["Node3D"], [], "void", "gd_set_identity(%s)"],
	"show": [["Node3D"], [], "void", "gd_show(%s)"],
	"hide": [["Node3D"], [], "void", "gd_hide(%s)"],
	"is_visible_in_tree": [["Node3D"], [], "bool", "gd_is_visible_in_tree(%s)"],
	"apply_central_impulse": [["RigidBody3D"], ["Vector3"], "void", "gd_apply_central_impulse(%s, %s)"],
	"apply_impulse": [["RigidBody3D"], ["Vector3", "Vector3"], "void", "gd_apply_impulse(%s, %s, %s)"],
	"force_raycast_update": [["RayCast3D"], [], "void", "gd_force_raycast_update(%s)"],
	"restart": [PARTICLES, [], "void", "gd_restart(%s)"],
	"get_transform": [["Node3D"], [], "Transform3D", "gd_get_transform(%s)"],
	"get_global_transform": [["Node3D"], [], "Transform3D", "gd_get_global_transform(%s)"],
	"is_colliding": [["RayCast3D"], [], "bool", "gd_is_colliding(%s)"],
	"get_collision_normal": [["RayCast3D"], [], "Vector3", "gd_get_collision_normal(%s)"],
	"get_collision_point": [["RayCast3D"], [], "Vector3", "gd_get_collision_point(%s)"],
	"play": [AUDIO, [], "void", "gd_play(%s)"],
	"stop": [AUDIO, [], "void", "gd_stop(%s)"],
	"is_playing": [AUDIO, [], "bool", "gd_get_playing(%s)"],
}

var errors: PackedStringArray = []
## The files that were written, as res:// paths.
var written: PackedStringArray = []

var _scripts: Array[Dictionary] = []
var _by_comp := {}        # component name -> script
var _by_path := {}        # script path -> script
var _class_names := {}    # class_name -> component name
var _probe_roots: Array[Node] = []

# The state of the pass that is running.
var _passes := false      # the passes over the functions run
var _final := false       # the last pass: report what is unknown, and keep the C
var _changed := false     # a type was learned in this pass
var _error_set := {}
var _cur: Dictionary      # the script
var _fn: Dictionary       # the function
var _scopes: Array = []   # of Dictionary name -> local
var _locals := {}         # key -> local, kept across passes so that types add up
var _out: PackedStringArray = []
var _ind := 0
var _tmp := 0


## Translates the scripts at `paths` (res:// paths) together and writes the C files.
## Returns false with `errors` set if anything could not be translated; then nothing is
## written.
func translate(paths: PackedStringArray) -> bool:
	for path in paths:
		_load_script(path)
	if not errors.is_empty():
		return false
	for s in _scripts:
		_find_probes(s)
	_collect_signal_handlers()
	if not errors.is_empty():
		_free_probes()
		return false

	# Every pass learns types from what the one before learned; the last one writes.
	_passes = true
	for pass_index in 16:
		_changed = false
		for s in _scripts:
			_translate_script(s)
		if not _changed:
			break
	_final = true
	var files := {}
	for s in _scripts:
		var c := _translate_script(s)
		files[s.stem + ".h"] = c[0]
		files[s.stem + ".c"] = c[1]
	_free_probes()
	if not errors.is_empty():
		return false

	files["translated.c"] = _registration()
	return _write(files)


# --- reading the scripts ------------------------------------------------------------------

func _load_script(path: String) -> void:
	if not FileAccess.file_exists(path):
		errors.append("%s: the file does not exist" % path)
		return
	var parser := Parser.new()
	var ast := parser.parse(FileAccess.get_file_as_string(path))
	if parser.error != "":
		errors.append("%s:%d: %s" % [path, parser.error_line, parser.error])
		return
	var comp: String = ast.class_name
	if comp == "":
		comp = path.get_file().get_basename().to_pascal_case()
	var base: String = ast.extends
	if base == "":
		base = "RefCounted"
	var s := {
		"path": path, "ast": ast, "comp": comp, "stem": comp.to_snake_case(), "base": base,
		"members": {}, "member_order": [], "funcs": {}, "consts": {}, "probes": [],
		"handlers": {}, "actions": {}, "uses": {},
	}
	if _by_comp.has(comp):
		errors.append("%s: the component name %s is taken by %s too" % [path, comp, _by_comp[comp].path])
		return
	_scripts.append(s)
	_by_comp[comp] = s
	_by_path[path] = s
	if ast.class_name != "":
		_class_names[ast.class_name] = comp


func _find_probes(s: Dictionary) -> void:
	var base: String = s.base
	if base.begins_with("res://") or base.ends_with(".gd") or _class_names.has(base) \
			or not ClassDB.class_exists(base):
		_error_in(s, 1, "it extends '%s': only a node class of Godot is supported, not another script" % base)
		return
	if not ClassDB.is_parent_class(base, "Node"):
		_error_in(s, 1, "it extends %s, which is not a node" % base)
		return
	for member: Dictionary in s.ast.members:
		match member.kind:
			"var":
				_add_member(s, member)
			"const":
				s.consts[member.name] = { "decl": member, "t": "?", "c": "%s_%s" % [s.comp, member.name] }
			"func":
				_add_func(s, member)
			"signal":
				pass  # declared signals are fine; emitting them is not supported
			"enum":
				_error_in(s, member.line, "enums are not supported")

	# The nodes that have this script, in every scene of the project that uses it.
	for scene_path in _scenes_using(s.path):
		var packed := load(scene_path) as PackedScene
		if packed == null:
			continue
		var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
		if root == null:
			continue
		_probe_roots.append(root)
		for node in [root] + root.find_children("*", "", true, false):
			var script: Script = node.get_script()
			if script != null and script.resource_path == s.path:
				s.probes.append(node)


func _add_member(s: Dictionary, decl: Dictionary) -> void:
	var m := { "decl": decl, "name": decl.name, "c": _c_name(decl.name), "t": "?", "declared": false,
			"exported": false, "onready": false }
	for a: Dictionary in decl.annotations:
		match a.name:
			"export", "export_range", "export_exp_easing", "export_node_path", "export_flags":
				m.exported = true
			"onready":
				m.onready = true
			"tool", "icon", "export_group", "export_subgroup", "export_category", "warning_ignore":
				pass
			_:
				_error_in(s, a.line, "@%s is not supported" % a.name)
	if decl.type != "":
		m.declared = true
		m.t = _resolve_type(s, decl.type, decl.line)
	if m.exported and m.c != decl.name:
		_error_in(s, decl.line, "the exported variable '%s' has the name of a C keyword: rename it" % decl.name)
	s.members[decl.name] = m
	s.member_order.append(decl.name)


func _add_func(s: Dictionary, decl: Dictionary) -> void:
	if decl.is_static:
		_error_in(s, decl.line, "static functions are not supported")
	var f := { "decl": decl, "name": decl.name, "c": "%s_%s" % [s.comp, decl.name], "params": [],
			"ret": { "t": "?", "declared": false } }
	for p: Dictionary in decl.params:
		var param := { "name": p.name, "c": _c_name(p.name), "t": "?", "declared": false, "default": p.default,
				"infer": p.get("infer", false) }
		if p.type != "":
			param.declared = true
			param.t = _resolve_type(s, p.type, decl.line)
		elif decl.name in ["_process", "_physics_process"]:
			param.declared = true
			param.t = "float"
		f.params.append(param)
	if decl.return_type != "":
		f.ret.declared = true
		f.ret.t = _resolve_type(s, decl.return_type, decl.line)
	elif not _has_value_return(decl.body):
		f.ret.declared = true
		f.ret.t = "void"
	s.funcs[decl.name] = f


func _has_value_return(body: Array) -> bool:
	for st: Dictionary in body:
		match st.kind:
			"return":
				if st.value != null:
					return true
			"if":
				for b: Dictionary in st.branches:
					if _has_value_return(b.body):
						return true
				if _has_value_return(st.else_body):
					return true
			"for", "while":
				if _has_value_return(st.body):
					return true
	return false


func _scenes_using(script_path: String) -> PackedStringArray:
	var found: PackedStringArray = []
	var needle := '"%s"' % script_path
	var dirs: PackedStringArray = ["res://"]
	while not dirs.is_empty():
		var dir_path: String = dirs[dirs.size() - 1]
		dirs.remove_at(dirs.size() - 1)
		var dir := DirAccess.open(dir_path)
		if dir == null:
			continue
		for sub in dir.get_directories():
			var sub_path := dir_path.path_join(sub)
			if not sub.begins_with(".") and not SKIP_DIRS.has(sub_path):
				dirs.append(sub_path)
		for file in dir.get_files():
			if file.ends_with(".tscn"):
				var file_path := dir_path.path_join(file)
				if FileAccess.get_file_as_string(file_path).contains(needle):
					found.append(file_path)
	return found


func _free_probes() -> void:
	for root in _probe_roots:
		root.free()
	_probe_roots.clear()


## The methods that signals of the scenes are connected to become signal handlers.
func _collect_signal_handlers() -> void:
	for s in _scripts:
		for node: Node in s.probes:
			for connection in node.get_incoming_connections():
				var callable: Callable = connection.callable
				if callable.get_object() != node:
					continue
				var method := String(callable.get_method())
				if s.handlers.has(method):
					continue
				if not s.funcs.has(method):
					_error_in(s, 1, "the signal '%s' is connected to '%s', which the script does not have"
							% [String(connection.signal.get_name()), method])
					continue
				s.handlers[method] = true
				# Untyped parameters of a handler take what the signal passes: a node.
				for param: Dictionary in s.funcs[method].params:
					if not param.declared:
						param.declared = true
						param.t = "Node:Node"


# --- types ----------------------------------------------------------------------------------
#
# A type is a String: "bool", "int", "float", "Vector3", "Basis", "Transform3D", "void",
# "Node:<class>" for a node, "Comp:<component>" for a node with a translated script,
# "null", "String" (only for literals that functions take as names), "Type:<name>" for a
# name like Input or Vector3 before a dot, "?" for not known yet and "!" after an error.

func _resolve_type(s: Dictionary, name: String, line: int) -> String:
	if name in VALUE_TYPES or name == "void":
		return name
	if _class_names.has(name):
		return "Comp:" + _class_names[name]
	if ClassDB.class_exists(name) and ClassDB.is_parent_class(name, "Node"):
		return "Node:" + name
	_error_in(s, line, "the type %s is not supported" % name)
	return "!"


func _is_num(t: String) -> bool:
	return t == "int" or t == "float"


func _is_node(t: String) -> bool:
	return t.begins_with("Node:") or t.begins_with("Comp:")


func _unknown(t: String) -> bool:
	return t == "?" or t == "!"


## The Godot class of a node type.
func _node_class(t: String) -> String:
	if t.begins_with("Comp:"):
		return _by_comp[t.substr(5)].base
	return t.substr(5)


func _c_type(t: String) -> String:
	match t:
		"bool": return "bool"
		"int": return "int32_t"
		"float": return "float"
		"Vector3": return "GdVec3"
		"Basis": return "GdBasis"
		"Transform3D": return "GdTransform"
		"void": return "void"
	if _is_node(t):
		return "Node *"
	return "int"  # not known: only in a pass that is thrown away


## The value a variable of type `t` has before anything is given to it, as in Godot.
func _zero(t: String) -> String:
	match t:
		"bool": return "false"
		"int": return "0"
		"float": return "0.0f"
		"Vector3": return "gd_v3(0.0f, 0.0f, 0.0f)"
		"Basis": return "gd_basis_identity()"
		"Transform3D": return "gd_xform_identity()"
	if _is_node(t):
		return "NULL"
	return "0"


## The type that holds values of both types, "" if there is none.
func _join(a: String, b: String) -> String:
	if a == "?" or a == "null" and _is_node(b):
		return b
	if b == "?" or b == "null" and _is_node(a):
		return a
	if a == "!" or b == "!":
		return "!"
	if a == b:
		return a
	if _is_num(a) and _is_num(b):
		return "float"
	if _is_node(a) and _is_node(b):
		return "Node:" + _common_class(_node_class(a), _node_class(b))
	return ""


func _common_class(a: String, b: String) -> String:
	var ancestors := {}
	var c := a
	while c != "":
		ancestors[c] = true
		c = ClassDB.get_parent_class(c)
	c = b
	while c != "" and not ancestors.has(c):
		c = ClassDB.get_parent_class(c)
	return c if c != "" else "Node"


## Adds a type that a variable without a declared type is given. `holder` is the
## member, parameter, local or return value, with "t" and "declared".
func _widen(holder: Dictionary, t: String, line: int, what: String) -> void:
	if holder.declared or t == "?":
		return
	var joined := _join(holder.t, t)
	if joined == "":
		_error(line, "%s holds a %s and a %s; give it a type" % [what, _show(holder.t), _show(t)])
		return
	if joined != holder.t:
		holder.t = joined
		_changed = true


func _show(t: String) -> String:
	if t.begins_with("Node:") or t.begins_with("Comp:") or t.begins_with("Type:"):
		return t.substr(5)
	return t


# --- errors ---------------------------------------------------------------------------------

func _error(line: int, message: String) -> void:
	_error_in(_cur, line, message)


func _error_in(s: Dictionary, line: int, message: String) -> void:
	# Before the last pass, types may still be missing that later passes find.
	if _passes and not _final:
		return
	var text := "%s:%d: %s" % [s.path, line, message]
	if not _error_set.has(text):
		_error_set[text] = true
		errors.append(text)


func _x(c: String, t: String) -> Dictionary:
	return { "c": c, "t": t }


func _bad() -> Dictionary:
	return { "c": "0", "t": "!" }


# --- a script -------------------------------------------------------------------------------

## Returns [header, source].
func _translate_script(s: Dictionary) -> Array:
	_cur = s
	_fn = {}
	s.uses = {}
	var functions: PackedStringArray = []
	for fname: String in s.funcs:
		functions.append(_function(s.funcs[fname]))
	var ready := _ready_function()
	var consts := _consts()
	_fn = {}
	return [_header(s, consts), _source(s, functions, ready)]


func _consts() -> PackedStringArray:
	var lines: PackedStringArray = []
	_begin_context({ "name": "const", "params": [], "ret": { "t": "void", "declared": true } })
	for cname: String in _cur.consts:
		var k: Dictionary = _cur.consts[cname]
		var v := _expr(k.decl.value)
		var t: String = v.t
		if k.decl.type != "":
			t = _resolve_type(_cur, k.decl.type, k.decl.line)
		if t != k.t and not _unknown(t):
			k.t = t
			_changed = true
		lines.append("#define %s (%s)" % [k.c, _convert(v, t, k.decl.line)])
	return lines


func _header(s: Dictionary, consts: PackedStringArray) -> String:
	var h: PackedStringArray = []
	var guard: String = "GEN_%s_H" % String(s.stem).to_upper()
	h.append_array(_banner(s))
	h.append("#ifndef " + guard)
	h.append("#define " + guard)
	h.append("")
	h.append("#include \"../../core/gd_api.h\"")
	h.append("")
	h.append("typedef struct {")
	for mname: String in s.member_order:
		var m: Dictionary = s.members[mname]
		if _final and _unknown(m.t):
			_error_in(s, m.decl.line, "the type of '%s' is not known; give it a type" % mname)
		h.append("    %s %s;" % [_c_type(m.t), m.c] if not _is_node(m.t) else "    Node *%s;" % m.c)
	for action: String in s.actions:
		h.append("    int %s;" % s.actions[action])
	if s.member_order.is_empty() and s.actions.is_empty():
		h.append("    int gd_unused;")
	h.append("} %s;" % s.comp)
	h.append("")
	h.append_array(consts)
	if not consts.is_empty():
		h.append("")
	for fname: String in s.funcs:
		var f: Dictionary = s.funcs[fname]
		h.append(_signature(f, false) + ";")
		h.append(_signature(f, true) + ";")
	h.append("")
	h.append("static inline %s *%s_of(Node *node)" % [s.comp, s.comp])
	h.append("{")
	h.append("    return (%s *)gd_component(node, \"%s\");" % [s.comp, s.comp])
	h.append("}")
	h.append("")
	h.append("#endif")
	return "\n".join(h) + "\n"


func _banner(s: Dictionary) -> PackedStringArray:
	return PackedStringArray([
		"/* Translated from %s by the GDScript translator" % s.path,
		" * (addons/retro_runtime/translator): change the script and translate again instead",
		" * of this file. */",
	])


## The C declaration of a function. `on_node`: the one that takes only the node.
func _signature(f: Dictionary, on_node: bool) -> String:
	var params: PackedStringArray = []
	if on_node:
		params.append("Node *node")
	else:
		params.append("Node *gd_node")
		params.append("%s *gd_self" % _cur.comp)
	for p: Dictionary in f.params:
		params.append("%s %s" % [_c_type(p.t), p.c] if not _is_node(p.t) else "Node *%s" % p.c)
	return "%s %s%s(%s)" % [_c_type(f.ret.t), f.c, "_on" if on_node else "", ", ".join(params)]


func _source(s: Dictionary, functions: PackedStringArray, ready: String) -> String:
	var c: PackedStringArray = []
	c.append_array(_banner(s))
	c.append("#include \"%s.h\"" % s.stem)
	var used: Array = s.uses.keys()
	used.sort()
	for comp: String in used:
		if comp != s.comp:
			c.append("#include \"%s.h\"" % _by_comp[comp].stem)
	c.append("")
	for text in functions:
		c.append(text)
	for fname: String in s.funcs:
		var f: Dictionary = s.funcs[fname]
		var args: PackedStringArray = ["node", "%s_of(node)" % s.comp]
		for p: Dictionary in f.params:
			args.append(p.c)
		c.append(_signature(f, true))
		c.append("{")
		c.append("    %s%s(%s);" % ["" if f.ret.t == "void" else "return ", f.c, ", ".join(args)])
		c.append("}")
		c.append("")
	c.append(ready)

	var update := ""
	if s.funcs.has("_physics_process") or s.funcs.has("_process"):
		update = "%s_update_" % s.comp
		c.append("static void %s(Node *gd_node, %s *gd_self, float dt)" % [update, s.comp])
		c.append("{")
		c.append("    gd_delta = dt;")
		for fname in ["_physics_process", "_process"]:
			if s.funcs.has(fname):
				c.append("    %s(gd_node, gd_self, dt);" % s.funcs[fname].c)
		c.append("}")
		c.append("")

	c.append("COMPONENT_BEGIN(%s, \"%s\")" % [s.comp, s.comp])
	for mname: String in s.member_order:
		var m: Dictionary = s.members[mname]
		if not m.exported:
			continue
		match m.t:
			"float": c.append("    EXPORT_FLOAT(%s)" % m.c)
			"int": c.append("    EXPORT_INT(%s)" % m.c)
			"bool": c.append("    EXPORT_BOOL(%s)" % m.c)
			_:
				if _is_node(m.t):
					c.append("    EXPORT_NODE(%s)" % m.c)
				else:
					_error_in(s, m.decl.line, "an exported %s is not supported (only float, int, bool and nodes)" % _show(m.t))
	c.append("    ON_READY(%s_ready_)" % s.comp)
	if update != "":
		c.append("    ON_UPDATE(%s)" % update)
	for method: String in s.handlers:
		var f: Dictionary = s.funcs[method]
		if f.ret.t != "void":
			_error_in(s, f.decl.line, "the signal handler '%s' returns a value" % method)
		elif f.params.is_empty():
			c.append("    ON_SIGNAL(\"%s\", %s)" % [method, f.c])
		elif f.params.size() == 1 and _is_node(f.params[0].t):
			c.append("    ON_SIGNAL_NODE(\"%s\", %s)" % [method, f.c])
		else:
			_error_in(s, f.decl.line, "the signal handler '%s' must take nothing or one node" % method)
	c.append("COMPONENT_END()")
	return "\n".join(c) + "\n"


## What Godot does before _ready: the members' first values, the input actions the script
## names, the @onready members; then the script's _ready.
func _ready_function() -> String:
	_begin_context({ "name": "_ready_", "params": [], "ret": { "t": "void", "declared": true } })
	_ind = 1
	for mname: String in _cur.member_order:
		var m: Dictionary = _cur.members[mname]
		if m.exported:
			continue  # set from the scene
		var decl: Dictionary = m.decl
		if decl.value == null:
			if m.t in ["Basis", "Transform3D"]:
				_line("gd_self->%s = %s;" % [m.c, _zero(m.t)])
			continue
		var v := _expr(decl.value, m.t if m.declared else "")
		_widen(m, v.t, decl.line, "'%s'" % mname)
		_line("gd_self->%s = %s;" % [m.c, _convert(v, m.t, decl.line)])
	if _cur.funcs.has("_ready"):
		_line("%s(gd_node, gd_self);" % _cur.funcs["_ready"].c)
	var body := _out
	var head: PackedStringArray = []
	head.append("static void %s_ready_(Node *gd_node, %s *gd_self)" % [_cur.comp, _cur.comp])
	head.append("{")
	head.append("    (void)gd_node;")
	head.append("    (void)gd_self;")
	# The actions are known only now, after all functions.
	for action: String in _cur.actions:
		head.append("    gd_self->%s = gd_input_action(gd_node->scene, \"%s\");" % [_cur.actions[action], action.c_escape()])
	head.append_array(body)
	head.append("}")
	head.append("")
	return "\n".join(head)


# --- functions and statements ---------------------------------------------------------------

func _begin_context(f: Dictionary) -> void:
	_fn = f
	_scopes = [{}]
	_out = []
	_ind = 1
	_tmp = 0


func _line(text: String) -> void:
	_out.append("    ".repeat(_ind) + text)


func _function(f: Dictionary) -> String:
	_begin_context(f)
	var scope: Dictionary = _scopes[0]
	for p: Dictionary in f.params:
		scope[p.name] = p
	_line("(void)gd_node;")
	_line("(void)gd_self;")
	for p: Dictionary in f.params:
		_line("(void)%s;" % p.c)
	_block(f.decl.body)
	var body: Array = f.decl.body
	var ends_in_return: bool = not body.is_empty() and body[body.size() - 1].kind == "return"
	if f.ret.t != "void" and not _unknown(f.ret.t) and not ends_in_return:
		# Godot gives back the empty value of the type when the end is reached.
		_line("return %s;" % _zero(f.ret.t))
	if _final and _unknown(f.ret.t):
		_error(f.decl.line, "what '%s' returns is not known; give it a return type" % f.name)
	for p: Dictionary in f.params:
		if _final and p.t == "?":
			_error(f.decl.line, "the type of parameter '%s' is not known: it is never called with a value; give it a type" % p.name)
	var text := _signature(f, false) + "\n{\n" + "\n".join(_out) + "\n}\n"
	return text


func _block(body: Array) -> void:
	_scopes.append({})
	for st: Dictionary in body:
		_statement(st)
	_scopes.pop_back()


func _statement(st: Dictionary) -> void:
	match st.kind:
		"var":
			_var_statement(st)
		"const":
			_error(st.line, "local constants are not supported")
		"assign":
			_assign_statement(st)
		"expr":
			var e: Dictionary = st.expr
			var v := _expr(e)
			if e.kind == "call":
				_line(v.c + ";")
			else:
				_line("(void)%s;" % v.c)
		"if":
			for i in st.branches.size():
				var b: Dictionary = st.branches[i]
				var cond := _cond(_expr(b.cond), b.cond.line)
				_line(("if (%s) {" if i == 0 else "} else if (%s) {") % _bare(cond))
				_ind += 1
				_block(b.body)
				_ind -= 1
			if not st.else_body.is_empty():
				_line("} else {")
				_ind += 1
				_block(st.else_body)
				_ind -= 1
			_line("}")
		"while":
			_line("while (%s) {" % _bare(_cond(_expr(st.cond), st.line)))
			_ind += 1
			_block(st.body)
			_ind -= 1
			_line("}")
		"for":
			_for_statement(st)
		"return":
			_return_statement(st)
		"pass":
			pass
		"break":
			_line("break;")
		"continue":
			_line("continue;")
		_:
			_error(st.line, "this statement is not supported")


func _local_key(name: String, line: int) -> String:
	return "%s|%s|%d|%s" % [_cur.path, _fn.name, line, name]


func _declare_local(name: String, line: int, declared_type: String) -> Dictionary:
	var key := _local_key(name, line)
	if not _locals.has(key):
		_locals[key] = { "name": name, "c": _c_name(name), "t": "?", "declared": false }
	var local: Dictionary = _locals[key]
	if declared_type != "":
		local.declared = true
		local.t = declared_type
	_scopes[_scopes.size() - 1][name] = local
	return local


func _var_statement(st: Dictionary) -> void:
	var declared := ""
	if st.type != "":
		declared = _resolve_type(_cur, st.type, st.line)
	var v := {}
	if st.value != null:
		v = _expr(st.value, declared)
	var local := _declare_local(st.name, st.line, declared)
	if not v.is_empty():
		if st.infer and declared == "":
			local.declared = true
			if v.t == "null" or v.t == "String":
				_error(st.line, "the type of '%s' cannot be inferred from this value" % st.name)
			elif not _unknown(v.t) and local.t != v.t:
				local.t = v.t
				_changed = true
		else:
			_widen(local, v.t, st.line, "'%s'" % st.name)
	if _final and _unknown(local.t):
		_error(st.line, "the type of '%s' is not known; give it a type" % st.name)
	var init: String = _convert(v, local.t, st.line) if not v.is_empty() else _zero(local.t)
	_line("%s %s = %s;" % [_c_type(local.t), local.c, init] if not _is_node(local.t)
			else "Node *%s = %s;" % [local.c, init])


func _return_statement(st: Dictionary) -> void:
	if st.value == null:
		if _fn.ret.t != "void" and not _unknown(_fn.ret.t):
			_error(st.line, "'%s' returns a value elsewhere" % _fn.name)
		_line("return;")
		return
	var v := _expr(st.value, _fn.ret.t if _fn.ret.declared else "")
	if _fn.ret.declared and _fn.ret.t == "void":
		_error(st.line, "'%s' returns nothing" % _fn.name)
		return
	_widen(_fn.ret, v.t, st.line, "the return value of '%s'" % _fn.name)
	_line("return %s;" % _convert(v, _fn.ret.t, st.line))


func _for_statement(st: Dictionary) -> void:
	var iter: Dictionary = st.iter
	var declared := ""
	if st.var_type != "":
		declared = _resolve_type(_cur, st.var_type, st.line)
	_scopes.append({})
	if iter.kind == "array":
		var items: Array = []
		var t := "?"
		for item: Dictionary in iter.items:
			var v := _expr(item)
			items.append(v)
			var joined := _join(t, v.t)
			if joined == "":
				_error(item.line, "the list mixes a %s and a %s" % [_show(t), _show(v.t)])
				joined = "!"
			t = joined
		if declared != "":
			t = declared
		var n := _tmp
		_tmp += 1
		var values: PackedStringArray = []
		for v: Dictionary in items:
			values.append(_convert(v, t, st.line))
		var ct := "Node *" if _is_node(t) else _c_type(t) + " "
		_line("{")
		_ind += 1
		_line("%sgd_list%d[%d] = { %s };" % [ct, n, items.size(), ", ".join(values)])
		_line("for (int32_t gd_i%d = 0; gd_i%d < %d; gd_i%d++) {" % [n, n, items.size(), n])
		_ind += 1
		var local := _declare_local(st.var, st.line, t)
		_line("%s%s = gd_list%d[gd_i%d];" % [ct, local.c, n, n])
		_block(st.body)
		_ind -= 1
		_line("}")
		_ind -= 1
		_line("}")
	else:
		var from := "0"
		var to := ""
		var step := 1
		if iter.kind == "call" and iter.callee.kind == "name" and iter.callee.name == "range" \
				and not _is_known_name("range"):
			var args: Array = iter.args
			if args.is_empty() or args.size() > 3:
				_error(iter.line, "range() takes one to three numbers")
				args = [{ "kind": "literal", "type": "int", "value": "0", "line": iter.line }]
			if args.size() == 1:
				to = _int_arg(args[0])
			else:
				from = _int_arg(args[0])
				to = _int_arg(args[1])
			if args.size() == 3:
				var s: Dictionary = args[2]
				var text := ""
				if s.kind == "literal" and s.type == "int":
					text = s.value
				elif s.kind == "unary" and s.op == "-" and s.operand.kind == "literal" and s.operand.type == "int":
					text = "-" + String(s.operand.value)
				if text == "" or int(text) == 0:
					_error(s.line, "the step of range() must be a whole number other than 0, written out")
				else:
					step = int(text)
		else:
			var v := _expr(iter)
			if v.t == "int":
				to = v.c
			elif not _unknown(v.t):
				_error(iter.line, "'for' goes over range(), a whole number or a list written out, not a %s" % _show(v.t))
		var n := _tmp
		_tmp += 1
		var local := _declare_local(st.var, st.line, "int")
		if declared != "" and declared != "int":
			_error(st.line, "the counter of range() is an int")
		_line("for (int32_t %s = %s, gd_end%d = %s; %s %s gd_end%d; %s += %d) {"
				% [local.c, from, n, to, local.c, "<" if step > 0 else ">", n, local.c, step])
		_ind += 1
		_block(st.body)
		_ind -= 1
		_line("}")
	_scopes.pop_back()


func _int_arg(e: Dictionary) -> String:
	var v := _expr(e)
	if v.t == "float":
		return "(int32_t)(%s)" % v.c
	if v.t != "int" and not _unknown(v.t):
		_error(e.line, "range() takes numbers, not a %s" % _show(v.t))
	return v.c


# --- assignment -----------------------------------------------------------------------------
#
# The left side is a place: a C variable ("c"), a property of a node that has a setter
# ("prop"), or a field of a vector, basis or transform inside another place ("field").

func _assign_statement(st: Dictionary) -> void:
	var place := _place(st.target)
	if place.is_empty():
		return
	var op: String = st.op
	var v := _expr(st.value, place.t if not _unknown(place.t) else "")
	if op == "=":
		_widen_place(place, v.t, st.line)
	else:
		v = _arith(op.substr(0, op.length() - 1), _x(_read(place), place.t), v, st.line)
		_widen_place(place, v.t, st.line)
	_store(place, v, st.line)


func _widen_place(place: Dictionary, t: String, line: int) -> void:
	if place.has("holder"):
		_widen(place.holder, t, line, "'%s'" % place.holder.name)
		place.t = place.holder.t


func _place(e: Dictionary) -> Dictionary:
	match e.kind:
		"name":
			var local := _find_local(e.name)
			if not local.is_empty():
				return { "kind": "c", "c": local.c, "t": local.t, "holder": local }
			if _cur.members.has(e.name):
				var m: Dictionary = _cur.members[e.name]
				return { "kind": "c", "c": "gd_self->" + m.c, "t": m.t, "holder": m }
			if PROPS.has(e.name):
				return _prop_place(_x("gd_node", "Comp:" + _cur.comp), e.name, e.line)
			_error(e.line, "'%s' is not known here" % e.name)
			return {}
		"attr":
			var base_e: Dictionary = e.base
			if base_e.kind == "self":
				return _place({ "kind": "name", "name": e.name, "line": e.line }) \
						if _cur.members.has(e.name) or PROPS.has(e.name) else _no_place(e)
			# Fields of values.
			var base_v := _peek_type(base_e)
			if base_v in ["Vector3", "Basis", "Transform3D"]:
				var inner := _place(base_e)
				if inner.is_empty():
					return {}
				var ft := _field_type(base_v, e.name, e.line)
				if ft == "!":
					return {}
				if inner.kind == "c":
					return { "kind": "c", "c": "%s.%s" % [inner.c, e.name], "t": ft }
				return { "kind": "field", "base": inner, "name": e.name, "t": ft }
			if _is_node(base_v):
				var node := _expr(base_e)
				if base_v.begins_with("Comp:"):
					var other: Dictionary = _by_comp[base_v.substr(5)]
					if other.members.has(e.name):
						var m: Dictionary = other.members[e.name]
						return { "kind": "c", "c": "%s->%s" % [_comp_data(node, other), m.c], "t": m.t }
				return _prop_place(node, e.name, e.line)
			if not _unknown(base_v):
				_error(e.line, "'%s' of a %s cannot be changed" % [e.name, _show(base_v)])
			return {}
	return _no_place(e)


func _no_place(e: Dictionary) -> Dictionary:
	_error(e.line, "this cannot be assigned to")
	return {}


func _prop_place(node: Dictionary, name: String, line: int) -> Dictionary:
	var prop := _prop(node.t, name, line)
	if prop.is_empty():
		return {}
	if prop[3] == "":
		_error(line, "'%s' cannot be set" % name)
		return {}
	return { "kind": "prop", "node": node.c, "prop": prop, "t": prop[1] }


## The type of an expression, without writing anything.
func _peek_type(e: Dictionary) -> String:
	var saved_out := _out
	var saved_tmp := _tmp
	_out = []
	var t: String = _expr(e).t
	_out = saved_out
	_tmp = saved_tmp
	return t


func _read(place: Dictionary) -> String:
	match place.kind:
		"c":
			return place.c
		"prop":
			if place.prop[2] == "":
				return "0"
			return "%s(%s)" % [place.prop[2], place.node]
		"field":
			return "%s.%s" % [_read(place.base), place.name]
	return "0"


func _store(place: Dictionary, v: Dictionary, line: int) -> void:
	var value := _convert(v, place.t, line)
	match place.kind:
		"c":
			_line("%s = %s;" % [place.c, value])
		"prop":
			_line("%s(%s, %s);" % [place.prop[3], place.node, value])
		"field":
			# Godot does the same: read the whole value, change the field, write it back.
			var base: Dictionary = place.base
			var n := "gd_t%d" % _tmp
			_tmp += 1
			_line("{")
			_ind += 1
			_line("%s %s = %s;" % [_c_type(base.t), n, _read(base)])
			_line("%s.%s = %s;" % [n, place.name, value])
			_store(base, _x(n, base.t), line)
			_ind -= 1
			_line("}")


# --- expressions ----------------------------------------------------------------------------

## Returns { c, t }. `hint` is the type the value is wanted as, if known: it gives the
## type of a node that get_node finds.
func _expr(e: Dictionary, hint: String = "") -> Dictionary:
	match e.kind:
		"literal":
			return _literal(e)
		"name":
			return _name(e)
		"self":
			return _x("gd_node", "Comp:" + _cur.comp)
		"node_path":
			return _get_node(_x("gd_node", "Comp:" + _cur.comp), e.path, true, e.line, hint)
		"attr":
			return _attr(e)
		"call":
			return _call(e, hint)
		"unary":
			return _unary(e)
		"binary":
			return _binary(e)
		"ternary":
			var cond := _cond(_expr(e.cond), e.line)
			var a := _expr(e.a, hint)
			var b := _expr(e.b, hint)
			var t := _join(a.t, b.t)
			if t == "":
				_error(e.line, "the two values are a %s and a %s" % [_show(a.t), _show(b.t)])
				return _bad()
			return _x("(%s ? %s : %s)" % [cond, _convert(a, t, e.line), _convert(b, t, e.line)], t)
		"cast":
			var v := _expr(e.expr)
			var t := _resolve_type(_cur, e.type, e.line)
			if _is_node(t) and (_is_node(v.t) or _unknown(v.t)):
				return _x(v.c, t)
			return _x(_convert(v, t, e.line, true), t)
		"array":
			_error(e.line, "lists are only supported right after 'for ... in'")
		"index":
			_error(e.line, "indexing with [] is not supported")
		"is":
			_error(e.line, "'is' is not supported")
		_:
			_error(e.line, "this expression is not supported")
	return _bad()


func _literal(e: Dictionary) -> Dictionary:
	match e.type:
		"int":
			var text: String = e.value
			var value := 0
			if text.begins_with("0x"):
				value = text.hex_to_int()
			elif text.begins_with("0b"):
				value = text.bin_to_int()
			else:
				value = text.to_int()
			if value > 0x7FFFFFFF:
				_error(e.line, "%s does not fit into 32 bits" % text)
			return _x(str(value), "int")
		"float":
			var text: String = e.value
			if not ("." in text or "e" in text or "E" in text):
				text += ".0"
			return _x(text + "f", "float")
		"bool":
			return _x(e.value, "bool")
		"null":
			return _x("NULL", "null")
		"string":
			return _x("\"%s\"" % String(e.value).c_escape(), "String")
	return _bad()


func _find_local(name: String) -> Dictionary:
	for i in range(_scopes.size() - 1, -1, -1):
		if _scopes[i].has(name):
			return _scopes[i][name]
	return {}


## Whether a name means something of the script, so that it hides a built-in one.
func _is_known_name(name: String) -> bool:
	return not _find_local(name).is_empty() or _cur.members.has(name) or _cur.consts.has(name) \
			or _cur.funcs.has(name)


func _name(e: Dictionary) -> Dictionary:
	var n: String = e.name
	var local := _find_local(n)
	if not local.is_empty():
		return _x(local.c, local.t)
	if _cur.members.has(n):
		var m: Dictionary = _cur.members[n]
		return _x("gd_self->" + m.c, m.t)
	if _cur.consts.has(n):
		var k: Dictionary = _cur.consts[n]
		return _x(k.c, k.t)
	match n:
		"PI": return _x("GD_PI", "float")
		"TAU": return _x("GD_TAU", "float")
		"INF": return _x("INFINITY", "float")
		"Input", "Vector3", "Basis", "Transform3D":
			return _x("", "Type:" + n)
	if PROPS.has(n):
		return _node_attr(_x("gd_node", "Comp:" + _cur.comp), n, e.line)
	_error(e.line, "'%s' is not known here" % n)
	return _bad()


func _field_type(t: String, name: String, line: int) -> String:
	match t:
		"Vector3":
			if name in ["x", "y", "z"]:
				return "float"
		"Basis":
			if name in ["x", "y", "z"]:
				return "Vector3"
		"Transform3D":
			if name == "basis":
				return "Basis"
			if name == "origin":
				return "Vector3"
	_error(line, "a %s has no '%s' here" % [t, name])
	return "!"


func _attr(e: Dictionary) -> Dictionary:
	var base := _expr(e.base)
	var name: String = e.name
	match base.t:
		"Type:Vector3":
			var v: Dictionary = {
				"ZERO": "0.0f, 0.0f, 0.0f", "ONE": "1.0f, 1.0f, 1.0f", "UP": "0.0f, 1.0f, 0.0f",
				"DOWN": "0.0f, -1.0f, 0.0f", "LEFT": "-1.0f, 0.0f, 0.0f", "RIGHT": "1.0f, 0.0f, 0.0f",
				"FORWARD": "0.0f, 0.0f, -1.0f", "BACK": "0.0f, 0.0f, 1.0f" }
			if v.has(name):
				return _x("gd_v3(%s)" % v[name], "Vector3")
		"Type:Basis":
			if name == "IDENTITY":
				return _x("gd_basis_identity()", "Basis")
		"Type:Transform3D":
			if name == "IDENTITY":
				return _x("gd_xform_identity()", "Transform3D")
		"Vector3", "Basis", "Transform3D":
			var ft := _field_type(base.t, name, e.line)
			return _x("%s.%s" % [base.c, name], ft) if ft != "!" else _bad()
		"?", "!":
			return _x("0", base.t)
		_:
			if _is_node(base.t):
				return _node_attr(base, name, e.line)
	_error(e.line, "'%s' of a %s is not supported" % [name, _show(base.t)])
	return _bad()


## The C of the struct of a translated component on the node `node`.
func _comp_data(node: Dictionary, s: Dictionary) -> String:
	if s == _cur and node.c == "gd_node":
		return "gd_self"
	_cur.uses[s.comp] = true
	return "%s_of(%s)" % [s.comp, node.c]


func _node_attr(node: Dictionary, name: String, line: int) -> Dictionary:
	if node.t.begins_with("Comp:"):
		var s: Dictionary = _by_comp[node.t.substr(5)]
		if s.members.has(name):
			var m: Dictionary = s.members[name]
			return _x("%s->%s" % [_comp_data(node, s), m.c], m.t)
	var prop := _prop(node.t, name, line)
	if prop.is_empty():
		return _bad()
	if prop[2] == "":
		_error(line, "'%s' can only be set" % name)
		return _bad()
	return _x("%s(%s)" % [prop[2], node.c], prop[1])


func _prop(t: String, name: String, line: int) -> Array:
	var cls := _node_class(t)
	if not PROPS.has(name):
		_error(line, "the property '%s' of %s is not supported" % [name, cls])
		return []
	var prop: Array = PROPS[name]
	if not _has_class(cls, prop[0]):
		_error(line, "'%s' is a property of %s, and this node is a %s" % [name, " or ".join(prop[0]), cls])
		return []
	return prop


func _has_class(cls: String, classes: Array) -> bool:
	for c: String in classes:
		if cls == c or ClassDB.is_parent_class(cls, c):
			return true
	return false


# --- calls ----------------------------------------------------------------------------------

func _call(e: Dictionary, hint: String) -> Dictionary:
	var callee: Dictionary = e.callee
	var args: Array = e.args
	var self_node := _x("gd_node", "Comp:" + _cur.comp)
	if callee.kind == "name":
		var n: String = callee.name
		if _cur.funcs.has(n):
			return _call_script(self_node, _cur, n, args, e.line)
		if not _is_known_name(n):
			return _call_builtin(self_node, n, args, e.line, hint, true)
		_error(e.line, "'%s' is not a function" % n)
		return _bad()
	if callee.kind == "attr":
		var name: String = callee.name
		if callee.base.kind == "self":
			if _cur.funcs.has(name):
				return _call_script(self_node, _cur, name, args, e.line)
			return _call_builtin(self_node, name, args, e.line, hint, false)
		if callee.base.kind == "name" and callee.base.name == "Input" and not _is_known_name("Input"):
			return _call_input(name, args, e.line)
		var base := _expr(callee.base)
		if _unknown(base.t):
			return _x("0", base.t)
		if base.t in ["Vector3", "Basis", "Transform3D"]:
			return _call_value(base, name, args, e.line)
		if _is_node(base.t):
			if base.t.begins_with("Comp:"):
				var s: Dictionary = _by_comp[base.t.substr(5)]
				if s.funcs.has(name):
					return _call_script(base, s, name, args, e.line)
			return _call_builtin(base, name, args, e.line, hint, false)
		_error(e.line, "'%s' of a %s is not supported" % [name, _show(base.t)])
		return _bad()
	_error(e.line, "this cannot be called")
	return _bad()


## A call of a function of a translated script, on the node `node`.
func _call_script(node: Dictionary, s: Dictionary, name: String, args: Array, line: int) -> Dictionary:
	var f: Dictionary = s.funcs[name]
	var params: Array = f.params
	if args.size() > params.size():
		_error(line, "'%s' takes %d arguments, not %d" % [name, params.size(), args.size()])
		return _bad()
	var c_args: PackedStringArray = []
	var own: bool = s == _cur and node.c == "gd_node"
	if own:
		c_args.append("gd_node")
		c_args.append("gd_self")
	else:
		c_args.append(node.c)
		if s != _cur:
			_cur.uses[s.comp] = true
	for i in params.size():
		var p: Dictionary = params[i]
		var v := {}
		if i < args.size():
			v = _expr(args[i], p.t if p.declared else "")
		elif p.default != null:
			var d: Dictionary = p.default
			if not (d.kind == "literal" or (d.kind == "unary" and d.operand.kind == "literal")):
				_error(line, "the default value of '%s' must be written out for a call that leaves it out" % p.name)
			v = _expr(d)
		else:
			_error(line, "'%s' needs a value for '%s'" % [name, p.name])
			return _bad()
		if p.get("infer", false) and not p.declared and not _unknown(v.t):
			p.declared = true
			p.t = v.t
			_changed = true
		# A parameter without a type has the type of what it is called with.
		var saved := _cur
		_cur = s
		_widen(p, v.t, line, "the parameter '%s' of '%s'" % [p.name, name])
		_cur = saved
		c_args.append(_convert(v, p.t, line))
	return _x("%s%s(%s)" % [f.c, "" if own else "_on", ", ".join(c_args)], f.ret.t)


func _call_input(name: String, args: Array, line: int) -> Dictionary:
	match name:
		"get_axis":
			if args.size() == 2:
				return _x("(gd_input_get_action_strength(gd_self->%s) - gd_input_get_action_strength(gd_self->%s))"
						% [_action(args[1]), _action(args[0])], "float")
		"is_action_pressed":
			if args.size() == 1:
				return _x("gd_input_is_action_pressed(gd_self->%s)" % _action(args[0]), "bool")
		"is_action_just_pressed":
			if args.size() == 1:
				return _x("gd_input_is_action_just_pressed(gd_self->%s)" % _action(args[0]), "bool")
		"get_action_strength":
			if args.size() == 1:
				return _x("gd_input_get_action_strength(gd_self->%s)" % _action(args[0]), "float")
		_:
			_error(line, "Input.%s is not supported" % name)
			return _bad()
	_error(line, "Input.%s does not take %d arguments here" % [name, args.size()])
	return _bad()


## The member that holds the index of an input action named by a literal.
func _action(e: Dictionary) -> String:
	if not (e.kind == "literal" and e.type == "string"):
		_error(e.line, "an action must be named by a string written out")
		return "gd_unused"
	var action: String = e.value
	if not _cur.actions.has(action):
		var field := "gd_act_"
		for ch in action.to_snake_case():
			field += ch if (ch >= "a" and ch <= "z") or (ch >= "0" and ch <= "9") else "_"
		while field in _cur.actions.values():
			field += "_"
		_cur.actions[action] = field
		_changed = true
	return _cur.actions[action]


func _get_node(node: Dictionary, path: String, required: bool, line: int, hint: String) -> Dictionary:
	if path.begins_with("%") or path.begins_with("/"):
		_error(line, "the node path '%s' is not supported: only paths relative to the node" % path)
		return _bad()
	var c := "gd_get_node(%s, \"%s\", %s)" % [node.c, path.c_escape(), "true" if required else "false"]
	if _is_node(hint):
		return _x(c, hint)
	if not (node.c == "gd_node" and node.t == "Comp:" + _cur.comp):
		_error(line, "the type of the node at '%s' is not known; give the variable a type" % path)
		return _x(c, "!")
	# The class of the node at the path, in the scenes that use the script.
	var t := "?"
	for probe: Node in _cur.probes:
		var found := probe.get_node_or_null(NodePath(path))
		if found == null:
			continue
		var script: Script = found.get_script()
		var found_t := "Node:" + found.get_class()
		if script != null and _by_path.has(script.resource_path):
			found_t = "Comp:" + _by_path[script.resource_path].comp
		var joined := _join(t, found_t)
		t = joined if joined != "" else "Node:Node"
	if t == "?":
		if _cur.probes.is_empty():
			_error(line, "no scene of the project uses this script, so the type of the node at '%s' is not known; give the variable a type" % path)
		else:
			_error(line, "there is no node at '%s' in the scenes that use this script, so its type is not known; give the variable a type" % path)
		return _x(c, "!")
	return _x(c, t)


## Methods of a node, and on `self` Godot's global functions too.
func _call_builtin(node: Dictionary, name: String, args: Array, line: int, hint: String, globals: bool) -> Dictionary:
	match name:
		"get_node", "get_node_or_null":
			if args.size() == 1 and args[0].kind == "literal" and args[0].type == "string":
				return _get_node(node, args[0].value, name == "get_node", line, hint)
			if args.size() == 1 and args[0].kind == "node_path":
				return _get_node(node, args[0].path, name == "get_node", line, hint)
			_error(line, "%s takes a path written out" % name)
			return _bad()
		"get_physics_process_delta_time", "get_process_delta_time":
			return _x("gd_delta", "float")
	if METHODS.has(name):
		var m: Array = METHODS[name]
		var cls := _node_class(node.t)
		if not _has_class(cls, m[0]):
			_error(line, "%s is a method of %s, and this node is a %s" % [name, " or ".join(m[0]), cls])
			return _bad()
		var types: Array = m[1]
		if args.size() != types.size():
			_error(line, "%s takes %d arguments here" % [name, types.size()])
			return _bad()
		var c_args: Array = [node.c]
		for i in args.size():
			c_args.append(_convert(_expr(args[i]), types[i], line))
		return _x(String(m[3]) % c_args, m[2])
	if globals:
		return _call_global(name, args, line)
	_error(line, "the method %s is not supported" % name)
	return _bad()


## Methods of Vector3, Basis and Transform3D.
func _call_value(base: Dictionary, name: String, args: Array, line: int) -> Dictionary:
	var a: Array = []
	for arg: Dictionary in args:
		a.append(_expr(arg))
	var key := "%s.%s/%d" % [base.t, name, a.size()]
	match key:
		"Vector3.dot/1": return _x("gd_v3_dot(%s, %s)" % [base.c, _convert(a[0], "Vector3", line)], "float")
		"Vector3.cross/1": return _x("gd_v3_cross(%s, %s)" % [base.c, _convert(a[0], "Vector3", line)], "Vector3")
		"Vector3.length/0": return _x("gd_v3_length(%s)" % base.c, "float")
		"Vector3.length_squared/0": return _x("gd_v3_length_squared(%s)" % base.c, "float")
		"Vector3.normalized/0": return _x("gd_v3_normalized(%s)" % base.c, "Vector3")
		"Vector3.abs/0": return _x("gd_v3_abs(%s)" % base.c, "Vector3")
		"Vector3.distance_to/1": return _x("gd_v3_distance_to(%s, %s)" % [base.c, _convert(a[0], "Vector3", line)], "float")
		"Vector3.lerp/2":
			return _x("gd_v3_lerp(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "float", line)], "Vector3")
		"Vector3.move_toward/2":
			return _x("gd_v3_move_toward(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "float", line)], "Vector3")
		"Vector3.distance_squared_to/1", "Vector3.angle_to/1":
			return _x("gd_v3_%s(%s, %s)" % [name, base.c, _convert(a[0], "Vector3", line)], "float")
		"Vector3.direction_to/1", "Vector3.slide/1", "Vector3.bounce/1", "Vector3.reflect/1", "Vector3.project/1", "Vector3.min/1", "Vector3.max/1":
			return _x("gd_v3_%s(%s, %s)" % [name, base.c, _convert(a[0], "Vector3", line)], "Vector3")
		"Vector3.sign/0", "Vector3.floor/0", "Vector3.ceil/0", "Vector3.round/0":
			return _x("gd_v3_%s(%s)" % [name, base.c], "Vector3")
		"Vector3.is_zero_approx/0": return _x("gd_v3_is_zero_approx(%s)" % base.c, "bool")
		"Vector3.is_equal_approx/1":
			return _x("gd_v3_is_equal_approx(%s, %s)" % [base.c, _convert(a[0], "Vector3", line)], "bool")
		"Vector3.limit_length/1":
			return _x("gd_v3_limit_length(%s, %s)" % [base.c, _convert(a[0], "float", line)], "Vector3")
		"Vector3.signed_angle_to/2":
			return _x("gd_v3_signed_angle_to(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "Vector3", line)], "float")
		"Vector3.clamp/2":
			return _x("gd_v3_clamp(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "Vector3", line)], "Vector3")
		"Vector3.rotated/2":
			return _x("gd_v3_rotated(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "float", line)], "Vector3")
		"Vector3.slerp/2":
			return _x("gd_v3_slerp(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "float", line)], "Vector3")
		"Basis.transposed/0": return _x("gd_basis_transposed(%s)" % base.c, "Basis")
		"Basis.determinant/0": return _x("gd_basis_determinant(%s)" % base.c, "float")
		"Basis.scaled/1": return _x("gd_basis_scaled(%s, %s)" % [base.c, _convert(a[0], "Vector3", line)], "Basis")
		"Basis.rotated/2":
			return _x("gd_basis_rotated(%s, %s, %s)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "float", line)], "Basis")
		"Basis.slerp/2":
			return _x("gd_basis_slerp(%s, %s, %s)" % [base.c, _convert(a[0], "Basis", line), _convert(a[1], "float", line)], "Basis")
		"Transform3D.inverse/0": return _x("gd_xform_inverse(%s)" % base.c, "Transform3D")
		"Transform3D.translated/1", "Transform3D.translated_local/1", "Transform3D.scaled/1", "Transform3D.scaled_local/1":
			return _x("gd_xform_%s(%s, %s)" % [name, base.c, _convert(a[0], "Vector3", line)], "Transform3D")
		"Transform3D.rotated/2", "Transform3D.rotated_local/2":
			return _x("gd_xform_%s(%s, %s, %s)" % [name, base.c, _convert(a[0], "Vector3", line), _convert(a[1], "float", line)], "Transform3D")
		"Transform3D.looking_at/1":
			return _x("gd_xform_looking_at(%s, %s, GD_V3_UP, false)" % [base.c, _convert(a[0], "Vector3", line)], "Transform3D")
		"Transform3D.looking_at/2":
			return _x("gd_xform_looking_at(%s, %s, %s, false)" % [base.c, _convert(a[0], "Vector3", line), _convert(a[1], "Vector3", line)], "Transform3D")
		"Basis.orthonormalized/0": return _x("gd_basis_orthonormalized(%s)" % base.c, "Basis")
		"Basis.inverse/0": return _x("gd_basis_inverse(%s)" % base.c, "Basis")
		"Basis.get_scale/0": return _x("gd_basis_get_scale(%s)" % base.c, "Vector3")
		"Basis.get_euler/0": return _x("gd_basis_get_euler(%s)" % base.c, "Vector3")
		"Transform3D.orthonormalized/0": return _x("gd_xform_orthonormalized(%s)" % base.c, "Transform3D")
		"Transform3D.affine_inverse/0": return _x("gd_xform_affine_inverse(%s)" % base.c, "Transform3D")
		"Transform3D.interpolate_with/2":
			return _x("gd_xform_interpolate_with(%s, %s, %s)" % [base.c, _convert(a[0], "Transform3D", line),
					_convert(a[1], "float", line)], "Transform3D")
	_error(line, "%s.%s with %d arguments is not supported" % [base.t, name, a.size()])
	return _bad()


## Godot's global functions and the constructors of the value types.
func _call_global(name: String, args: Array, line: int) -> Dictionary:
	var a: Array = []
	for arg: Dictionary in args:
		a.append(_expr(arg))
	for v: Dictionary in a:
		if _unknown(v.t):
			return _x("0", v.t)
	var all_int := true
	for v: Dictionary in a:
		all_int = all_int and v.t == "int"
	var t0: String = a[0].t if a.size() > 0 else ""
	var f := func(i: int) -> String: return _convert(a[i], "float", line)
	var key := "%s/%d" % [name, a.size()]
	match key:
		"Vector3/0":
			return _x("gd_v3(0.0f, 0.0f, 0.0f)", "Vector3")
		"Vector3/3":
			return _x("gd_v3(%s, %s, %s)" % [f.call(0), f.call(1), f.call(2)], "Vector3")
		"Basis/0":
			return _x("gd_basis_identity()", "Basis")
		"Basis/3":
			return _x("((GdBasis){ %s, %s, %s })" % [_convert(a[0], "Vector3", line), _convert(a[1], "Vector3", line),
					_convert(a[2], "Vector3", line)], "Basis")
		"Transform3D/0":
			return _x("gd_xform_identity()", "Transform3D")
		"Transform3D/2":
			return _x("((GdTransform){ %s, %s })" % [_convert(a[0], "Basis", line), _convert(a[1], "Vector3", line)], "Transform3D")
		"float/1":
			return _x(_convert(a[0], "float", line, true), "float")
		"int/1":
			return _x(_convert(a[0], "int", line, true), "int")
		"bool/1":
			return _x(_cond(a[0], line), "bool")
		"abs/1":
			if t0 == "Vector3":
				return _x("gd_v3_abs(%s)" % a[0].c, "Vector3")
			return _x("gd_absi(%s)" % a[0].c, "int") if all_int else _x("fabsf(%s)" % f.call(0), "float")
		"absf/1":
			return _x("fabsf(%s)" % f.call(0), "float")
		"absi/1":
			return _x("gd_absi(%s)" % _convert(a[0], "int", line), "int")
		"sign/1":
			return _x("gd_signi(%s)" % a[0].c, "int") if all_int else _x("gd_signf(%s)" % f.call(0), "float")
		"signf/1":
			return _x("gd_signf(%s)" % f.call(0), "float")
		"signi/1":
			return _x("gd_signi(%s)" % _convert(a[0], "int", line), "int")
		"clamp/3":
			if all_int:
				return _x("gd_clampi(%s, %s, %s)" % [a[0].c, a[1].c, a[2].c], "int")
			return _x("gd_clampf(%s, %s, %s)" % [f.call(0), f.call(1), f.call(2)], "float")
		"clampf/3":
			return _x("gd_clampf(%s, %s, %s)" % [f.call(0), f.call(1), f.call(2)], "float")
		"clampi/3":
			return _x("gd_clampi(%s, %s, %s)" % [_convert(a[0], "int", line), _convert(a[1], "int", line),
					_convert(a[2], "int", line)], "int")
		"min/2", "max/2":
			if all_int:
				return _x("gd_%si(%s, %s)" % [name, a[0].c, a[1].c], "int")
			return _x("gd_%sf(%s, %s)" % [name, f.call(0), f.call(1)], "float")
		"minf/2", "maxf/2":
			return _x("gd_%s(%s, %s)" % [name, f.call(0), f.call(1)], "float")
		"mini/2", "maxi/2":
			return _x("gd_%s(%s, %s)" % [name, _convert(a[0], "int", line), _convert(a[1], "int", line)], "int")
		"lerp/3":
			if t0 == "Vector3":
				return _x("gd_v3_lerp(%s, %s, %s)" % [a[0].c, _convert(a[1], "Vector3", line), f.call(2)], "Vector3")
			return _x("gd_lerpf(%s, %s, %s)" % [f.call(0), f.call(1), f.call(2)], "float")
		"lerpf/3":
			return _x("gd_lerpf(%s, %s, %s)" % [f.call(0), f.call(1), f.call(2)], "float")
		"lerp_angle/3", "inverse_lerp/3", "move_toward/3":
			return _x("gd_%s(%s, %s, %s)" % [name, f.call(0), f.call(1), f.call(2)], "float")
		"remap/5":
			return _x("gd_remap(%s, %s, %s, %s, %s)" % [f.call(0), f.call(1), f.call(2), f.call(3), f.call(4)], "float")
		"sqrt/1", "sin/1", "cos/1", "tan/1", "asin/1", "acos/1", "atan/1", "exp/1", "log/1":
			return _x("%sf(%s)" % [name, f.call(0)], "float")
		"floor/1", "ceil/1", "round/1", "floorf/1", "ceilf/1", "roundf/1":
			if all_int and not name.ends_with("f"):
				return a[0]
			return _x("%sf(%s)" % [name.trim_suffix("f"), f.call(0)], "float")
		"floori/1", "ceili/1", "roundi/1":
			return _x("(int32_t)%sf(%s)" % [name.trim_suffix("i"), f.call(0)], "int")
		"atan2/2", "pow/2", "fmod/2":
			return _x("%sf(%s, %s)" % [name, f.call(0), f.call(1)], "float")
		"fposmod/2":
			return _x("gd_fposmod(%s, %s)" % [f.call(0), f.call(1)], "float")
		"posmod/2":
			return _x("gd_posmod(%s, %s)" % [_convert(a[0], "int", line), _convert(a[1], "int", line)], "int")
		"deg_to_rad/1", "rad_to_deg/1", "db_to_linear/1", "linear_to_db/1":
			return _x("gd_%s(%s)" % [name, f.call(0)], "float")
		"wrapf/3", "smoothstep/3", "rotate_toward/3":
			return _x("gd_%s(%s, %s, %s)" % [name, f.call(0), f.call(1), f.call(2)], "float")
		"wrapi/3":
			return _x("gd_wrapi(%s, %s, %s)" % [_convert(a[0], "int", line), _convert(a[1], "int", line),
					_convert(a[2], "int", line)], "int")
		"wrap/3":
			if all_int:
				return _x("gd_wrapi(%s, %s, %s)" % [a[0].c, a[1].c, a[2].c], "int")
			return _x("gd_wrapf(%s, %s, %s)" % [f.call(0), f.call(1), f.call(2)], "float")
		"snappedf/2", "pingpong/2", "angle_difference/2", "randf_range/2":
			return _x("gd_%s(%s, %s)" % [name, f.call(0), f.call(1)], "float")
		"is_equal_approx/2":
			return _x("gd_is_equal_approx(%s, %s)" % [f.call(0), f.call(1)], "bool")
		"is_zero_approx/1":
			return _x("gd_is_zero_approx(%s)" % f.call(0), "bool")
		"randf/0":
			return _x("gd_randf()", "float")
		"randi_range/2":
			return _x("gd_randi_range(%s, %s)" % [_convert(a[0], "int", line), _convert(a[1], "int", line)], "int")
		"randomize/0":
			return _x("gd_randomize()", "void")
	_error(line, "%s() with %d arguments is not supported" % [name, a.size()])
	return _bad()


# --- operators ------------------------------------------------------------------------------

func _cond(v: Dictionary, line: int) -> String:
	match v.t:
		"bool":
			return v.c
		"int", "float":
			return "(%s != 0)" % v.c
		"?", "!":
			return v.c
	if _is_node(v.t):
		return "(%s != NULL)" % v.c
	_error(line, "a %s cannot be a condition" % _show(v.t))
	return "0"


func _unary(e: Dictionary) -> Dictionary:
	var v := _expr(e.operand)
	if _unknown(v.t):
		return _x("0", v.t)
	match e.op:
		"not":
			return _x("(!%s)" % _cond(v, e.line), "bool")
		"-":
			if _is_num(v.t):
				return _x("(-%s)" % v.c, v.t)
			if v.t == "Vector3":
				return _x("gd_v3_neg(%s)" % v.c, "Vector3")
		"+":
			if _is_num(v.t) or v.t == "Vector3":
				return v
		"~":
			if v.t == "int":
				return _x("(~%s)" % v.c, "int")
	_error(e.line, "'%s' does not work on a %s" % [e.op, _show(v.t)])
	return _bad()


func _binary(e: Dictionary) -> Dictionary:
	var op: String = e.op
	if op == "and" or op == "or":
		var l := _cond(_expr(e.left), e.line)
		var r := _cond(_expr(e.right), e.line)
		return _x("(%s %s %s)" % [l, "&&" if op == "and" else "||", r], "bool")
	var a := _expr(e.left)
	var b := _expr(e.right)
	if _unknown(a.t) or _unknown(b.t):
		return _x("0", "!" if a.t == "!" or b.t == "!" else "?")
	match op:
		"==", "!=":
			if (_is_num(a.t) and _is_num(b.t)) or (a.t == "bool" and b.t == "bool") \
					or ((_is_node(a.t) or a.t == "null") and (_is_node(b.t) or b.t == "null")):
				return _x("(%s %s %s)" % [a.c, op, b.c], "bool")
			if a.t == "Vector3" and b.t == "Vector3":
				return _x("%sgd_v3_eq(%s, %s)" % ["" if op == "==" else "!", a.c, b.c], "bool")
		"<", ">", "<=", ">=":
			if _is_num(a.t) and _is_num(b.t):
				return _x("(%s %s %s)" % [a.c, op, b.c], "bool")
		"&", "|", "^", "<<", ">>":
			if a.t == "int" and b.t == "int":
				return _x("(%s %s %s)" % [a.c, op, b.c], "int")
		"in", "not in":
			_error(e.line, "'%s' is not supported" % op)
			return _bad()
		_:
			return _arith(op, a, b, e.line)
	_error(e.line, "'%s' does not work on a %s and a %s" % [op, _show(a.t), _show(b.t)])
	return _bad()


## + - * / % ** on two values.
func _arith(op: String, a: Dictionary, b: Dictionary, line: int) -> Dictionary:
	if _unknown(a.t) or _unknown(b.t):
		return _x("0", "!" if a.t == "!" or b.t == "!" else "?")
	if _is_num(a.t) and _is_num(b.t):
		var t := "int" if a.t == "int" and b.t == "int" else "float"
		match op:
			"+", "-", "*", "/":
				return _x("(%s %s %s)" % [a.c, op, b.c], t)
			"%":
				if t == "int":
					return _x("(%s %% %s)" % [a.c, b.c], "int")
				return _x("fmodf(%s, %s)" % [_convert(a, "float", line), _convert(b, "float", line)], "float")
			"**":
				var p := "powf(%s, %s)" % [_convert(a, "float", line), _convert(b, "float", line)]
				return _x("(int32_t)" + p if t == "int" else p, t)
	var key := "%s %s %s" % [a.t if a.t in ["Vector3", "Basis", "Transform3D"] else ("num" if _is_num(a.t) else a.t),
			op, b.t if b.t in ["Vector3", "Basis", "Transform3D"] else ("num" if _is_num(b.t) else b.t)]
	match key:
		"Vector3 + Vector3": return _x("gd_v3_add(%s, %s)" % [a.c, b.c], "Vector3")
		"Vector3 - Vector3": return _x("gd_v3_sub(%s, %s)" % [a.c, b.c], "Vector3")
		"Vector3 * Vector3": return _x("gd_v3_mul(%s, %s)" % [a.c, b.c], "Vector3")
		"Vector3 / Vector3": return _x("gd_v3_div(%s, %s)" % [a.c, b.c], "Vector3")
		"Vector3 * num": return _x("gd_v3_scale(%s, %s)" % [a.c, _convert(b, "float", line)], "Vector3")
		"num * Vector3": return _x("gd_v3_scale(%s, %s)" % [b.c, _convert(a, "float", line)], "Vector3")
		"Vector3 / num": return _x("gd_v3_divf(%s, %s)" % [a.c, _convert(b, "float", line)], "Vector3")
		"Basis * Vector3": return _x("gd_basis_xform(%s, %s)" % [a.c, b.c], "Vector3")
		"Basis * Basis": return _x("gd_basis_mul(%s, %s)" % [a.c, b.c], "Basis")
		"Transform3D * Vector3": return _x("gd_xform_xform(%s, %s)" % [a.c, b.c], "Vector3")
		"Transform3D * Transform3D": return _x("gd_xform_mul(%s, %s)" % [a.c, b.c], "Transform3D")
	_error(line, "'%s' does not work on a %s and a %s" % [op, _show(a.t), _show(b.t)])
	return _bad()


## The C of `v` as a value of type `to`. `explicit`: float(x), int(x) and `as`.
func _convert(v: Dictionary, to: String, line: int, explicit: bool = false) -> String:
	if v.is_empty():
		return _zero(to)
	var t: String = v.t
	if t == to or _unknown(t) or _unknown(to):
		return v.c
	if to == "float" and t == "int":
		return "(float)(%s)" % v.c if explicit else v.c
	if to == "int" and t == "float":
		return "(int32_t)(%s)" % v.c
	if to == "int" and t == "bool" and explicit:
		return "(int32_t)(%s)" % v.c
	if to == "float" and t == "bool" and explicit:
		return "(float)(%s)" % v.c
	if _is_node(to) and (t == "null" or _is_node(t)):
		return v.c
	if t == "String":
		_error(line, "strings are not supported here")
	else:
		_error(line, "a %s cannot be used as a %s" % [_show(t), _show(to)])
	return v.c


func _c_name(name: String) -> String:
	if name in C_KEYWORDS or name.begins_with("gd_"):
		return name + "_"
	return name


# --- output ---------------------------------------------------------------------------------

func _registration() -> String:
	var c: PackedStringArray = []
	c.append("/* Written by the GDScript translator: the components it translated, for")
	c.append(" * game_register_components(). */")
	c.append("#include \"../game.h\"")
	c.append("")
	c.append("#include \"../../core/rr_component.h\"")
	c.append("")
	for s in _scripts:
		c.append("COMPONENT_DECLARE(%s)" % s.comp)
	if not _scripts.is_empty():
		c.append("")
	c.append("bool gen_register_components(void)")
	c.append("{")
	var calls: PackedStringArray = []
	for s in _scripts:
		calls.append("rr_component_register(&%s_component)" % s.comp)
	c.append("    return %s;" % (" &&\n           ".join(calls) if not calls.is_empty() else "true"))
	c.append("}")
	return "\n".join(c) + "\n"


func _write(files: Dictionary) -> bool:
	# The files of scripts that are no longer translated go.
	var entries := {}
	for s in _scripts:
		entries[s.path] = s.comp
	var old_entries := Manifest.read()
	for path: String in old_entries:
		var comp: String = old_entries[path]
		if not entries.values().has(comp):
			for ext in [".c", ".h"]:
				var old := OUT_DIR.path_join(comp.to_snake_case() + ext)
				if FileAccess.file_exists(old):
					DirAccess.remove_absolute(old)
	for name: String in files:
		var path := OUT_DIR.path_join(name)
		var file := FileAccess.open(path, FileAccess.WRITE)
		if file == null:
			errors.append("%s: cannot write the file (%s)" % [path, error_string(FileAccess.get_open_error())])
			return false
		file.store_string(files[name])
		file.close()
		written.append(path)
	if Manifest.write(entries) != OK:
		errors.append("%s: cannot write the file" % Manifest.PATH)
		return false
	written.append(Manifest.PATH)
	return true


## A condition without the parentheses around all of it, which `if (...)` has already:
## clang warns about `if ((a == b))`.
func _bare(c: String) -> String:
	if not (c.begins_with("(") and c.ends_with(")")):
		return c
	var depth := 0
	for i in c.length() - 1:
		if c[i] == "(":
			depth += 1
		elif c[i] == ")":
			depth -= 1
		if depth == 0:
			return c  # the first parenthesis closes before the end: (a) && (b)
	return c.substr(1, c.length() - 2)
