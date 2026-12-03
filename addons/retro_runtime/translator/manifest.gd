## The list of the scripts that the translator turns into C, with the name of the C
## component of each: runtime/game/gen/translated.txt, one line per script, the script's
## path and the component's name separated by a tab. The translator writes it; the
## exporter reads it to name the component of a node whose script has no class_name, and
## to keep translated scripts from running while a scene is exported.
extends RefCounted

const PATH := "res://runtime/game/gen/translated.txt"


## Script path -> component name, in the order of the file. Empty if there is no file.
static func read() -> Dictionary:
	var entries := {}
	if not FileAccess.file_exists(PATH):
		return entries
	var text := FileAccess.get_file_as_string(PATH)
	for line in text.split("\n"):
		line = line.strip_edges()
		if line == "" or line.begins_with("#"):
			continue
		var parts := line.split("\t")
		if parts.size() == 2:
			entries[parts[0]] = parts[1]
	return entries


static func write(entries: Dictionary) -> Error:
	var file := FileAccess.open(PATH, FileAccess.WRITE)
	if file == null:
		return FileAccess.get_open_error()
	file.store_string("# Written by the GDScript translator: script path, tab, C component.\n")
	for path: String in entries:
		file.store_string("%s\t%s\n" % [path, entries[path]])
	return OK
