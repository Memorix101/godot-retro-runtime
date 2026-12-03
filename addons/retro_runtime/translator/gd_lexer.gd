## Splits GDScript source into tokens for gd_parser.gd: names, keywords, numbers, strings,
## operators, and NEWLINE, INDENT and DEDENT for the structure that indentation gives.
## Lines inside brackets and after a backslash continue the line before.
##
## A token is a Dictionary { "kind": String, "text": String, "line": int }. Kinds: "name",
## "keyword", "int", "float", "string", "node_path" ($Path, $"Path", %Name), "op",
## "annotation" (@name), "newline", "indent", "dedent", "eof".
extends RefCounted

const KEYWORDS: Array[String] = [
	"and", "as", "break", "class", "class_name", "const", "continue", "elif", "else",
	"enum", "extends", "false", "for", "func", "if", "in", "is", "match", "not", "null",
	"or", "pass", "return", "self", "signal", "static", "super", "true", "var", "while",
	"await", "breakpoint", "preload", "yield", "void",
]

## Longest first, so that "**=" is not read as "**" and "=".
const OPERATORS: Array[String] = [
	"**=", "<<=", ">>=",
	"->", "==", "!=", "<=", ">=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=",
	"^=", "<<", ">>", "**", ":=",
	"+", "-", "*", "/", "%", "<", ">", "=", "!", "&", "|", "^", "~", "(", ")", "[", "]",
	"{", "}", ",", ":", ".", ";",
]

var error := ""      ## the first error, "" when there is none
var error_line := 0


## Returns the tokens of `source`, or an empty array with `error` set.
func tokenize(source: String) -> Array[Dictionary]:
	var tokens: Array[Dictionary] = []
	var indents: Array[int] = [0]
	var depth := 0          # open brackets
	var line := 1
	var i := 0
	var n := source.length()
	var at_line_start := true

	while i < n:
		if at_line_start and depth == 0:
			# Measure the indentation of a line that holds something.
			var width := 0
			var j := i
			while j < n and (source[j] == " " or source[j] == "\t"):
				width += 4 if source[j] == "\t" else 1
				j += 1
			if j >= n:
				break
			if source[j] == "\n" or source[j] == "\r" or source[j] == "#":
				# An empty line or one with only a comment: no structure.
				i = j
				while i < n and source[i] != "\n":
					i += 1
				if i < n:
					i += 1
					line += 1
				continue
			i = j
			at_line_start = false
			if width > indents.back():
				indents.append(width)
				tokens.append(_token("indent", "", line))
			else:
				while width < indents.back():
					indents.pop_back()
					tokens.append(_token("dedent", "", line))
				if width != indents.back():
					return _fail("the indentation does not match any outer level", line)
			continue

		var c := source[i]
		if c == "\n":
			if depth == 0:
				if not tokens.is_empty() and tokens.back().kind != "newline":
					tokens.append(_token("newline", "", line))
				at_line_start = true
			line += 1
			i += 1
			continue
		if c == " " or c == "\t" or c == "\r":
			i += 1
			continue
		if c == "\\" and i + 1 < n and (source[i + 1] == "\n" or source[i + 1] == "\r"):
			# A line that goes on in the next one.
			i += 1
			if source[i] == "\r":
				i += 1
			if i < n and source[i] == "\n":
				i += 1
			line += 1
			continue
		if c == "#":
			while i < n and source[i] != "\n":
				i += 1
			continue
		if c == "\"" or c == "'":
			var s := _read_string(source, i, line)
			if s.is_empty():
				return []
			tokens.append(_token("string", s.text, line))
			line += int(s.lines)
			i = int(s.end)
			continue
		if c == "$" or (c == "%" and i + 1 < n and _is_name_start(source[i + 1])):
			# A node path: $Name/Child, $"Some/Path", %UniqueName.
			var prefix := "%" if c == "%" else ""
			i += 1
			if i < n and (source[i] == "\"" or source[i] == "'"):
				var s := _read_string(source, i, line)
				if s.is_empty():
					return []
				tokens.append(_token("node_path", prefix + s.text, line))
				i = int(s.end)
			else:
				var start := i
				while i < n and (_is_name_char(source[i]) or source[i] == "/"):
					i += 1
				tokens.append(_token("node_path", prefix + source.substr(start, i - start), line))
			continue
		if c == "@":
			var start := i + 1
			i += 1
			while i < n and _is_name_char(source[i]):
				i += 1
			tokens.append(_token("annotation", source.substr(start, i - start), line))
			continue
		if _is_digit(c) or (c == "." and i + 1 < n and _is_digit(source[i + 1])):
			var start := i
			var is_float := false
			if c == "0" and i + 1 < n and (source[i + 1] == "x" or source[i + 1] == "b"):
				i += 2
				while i < n and (_is_name_char(source[i])):
					i += 1
			else:
				while i < n and (_is_digit(source[i]) or source[i] == "_"):
					i += 1
				if i < n and source[i] == "." and not (i + 1 < n and _is_name_start(source[i + 1])):
					is_float = true
					i += 1
					while i < n and (_is_digit(source[i]) or source[i] == "_"):
						i += 1
				if i < n and (source[i] == "e" or source[i] == "E"):
					is_float = true
					i += 1
					if i < n and (source[i] == "+" or source[i] == "-"):
						i += 1
					while i < n and _is_digit(source[i]):
						i += 1
			var text := source.substr(start, i - start).replace("_", "")
			tokens.append(_token("float" if is_float else "int", text, line))
			continue
		if _is_name_start(c):
			var start := i
			while i < n and _is_name_char(source[i]):
				i += 1
			var word := source.substr(start, i - start)
			tokens.append(_token("keyword" if word in KEYWORDS else "name", word, line))
			continue
		var matched := ""
		for op in OPERATORS:
			if source.substr(i, op.length()) == op:
				matched = op
				break
		if matched == "":
			return _fail("unexpected character '%s'" % c, line)
		if matched in ["(", "[", "{"]:
			depth += 1
		elif matched in [")", "]", "}"]:
			depth = maxi(depth - 1, 0)
		tokens.append(_token("op", matched, line))
		i += matched.length()

	if not tokens.is_empty() and tokens.back().kind != "newline":
		tokens.append(_token("newline", "", line))
	while indents.size() > 1:
		indents.pop_back()
		tokens.append(_token("dedent", "", line))
	tokens.append(_token("eof", "", line))
	return tokens


func _token(kind: String, text: String, line: int) -> Dictionary:
	return { "kind": kind, "text": text, "line": line }


func _fail(message: String, line: int) -> Array[Dictionary]:
	if error == "":
		error = message
		error_line = line
	return []


## Reads a string literal starting at `start` (its quote). Returns { text, end, lines }, or
## an empty Dictionary with `error` set.
func _read_string(source: String, start: int, line: int) -> Dictionary:
	var quote := source[start]
	var triple := source.substr(start, 3) == quote.repeat(3)
	var i := start + (3 if triple else 1)
	var n := source.length()
	var text := ""
	var lines := 0
	while i < n:
		var c := source[i]
		if triple and source.substr(i, 3) == quote.repeat(3):
			return { "text": text, "end": i + 3, "lines": lines }
		if not triple and c == quote:
			return { "text": text, "end": i + 1, "lines": lines }
		if c == "\n":
			if not triple:
				break
			lines += 1
		if c == "\\" and i + 1 < n:
			var e := source[i + 1]
			match e:
				"n": text += "\n"
				"t": text += "\t"
				"r": text += "\r"
				"\\": text += "\\"
				"\"": text += "\""
				"'": text += "'"
				_: text += "\\" + e
			i += 2
			continue
		text += c
		i += 1
	_fail("a string is not closed", line)
	return {}


func _is_digit(c: String) -> bool:
	return c >= "0" and c <= "9"


func _is_name_start(c: String) -> bool:
	return (c >= "a" and c <= "z") or (c >= "A" and c <= "Z") or c == "_"


func _is_name_char(c: String) -> bool:
	return _is_name_start(c) or _is_digit(c)
