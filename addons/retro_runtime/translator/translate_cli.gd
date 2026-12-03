## Translates GDScript to C from the command line (see gd_translator.gd):
##
##   godot --headless --path . --script res://addons/retro_runtime/translator/translate_cli.gd -- [res://x.gd ...]
##
## Scripts given are added to the list of translated scripts (runtime/game/gen/
## translated.txt); then every script of the list is translated. Exits with 1 and the
## errors on stderr if the translation failed, which writes nothing.
extends SceneTree

const Translator := preload("gd_translator.gd")
const Manifest := preload("manifest.gd")


func _initialize() -> void:
	var paths := PackedStringArray(Manifest.read().keys())
	for arg in OS.get_cmdline_user_args():
		if not arg.begins_with("res://"):
			printerr("translate: '%s' is not a res:// path" % arg)
			quit(1)
			return
		if not paths.has(arg):
			paths.append(arg)
	if paths.is_empty():
		printerr("translate: no scripts to translate")
		quit(1)
		return
	var translator := Translator.new()
	if not translator.translate(paths):
		for message in translator.errors:
			printerr(message)
		quit(1)
		return
	for path in translator.written:
		print("wrote ", path)
	quit(0)
