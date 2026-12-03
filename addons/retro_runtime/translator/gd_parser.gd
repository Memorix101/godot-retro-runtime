## Parses the tokens of gd_lexer.gd into a syntax tree of Dictionaries, each with a "kind"
## and the "line" it starts on. It reads the GDScript a component script uses; what it does
## not read stops it with `error` and `error_line` set. That a construct is read here does
## not mean the translator can translate it: gd_translator.gd decides that.
##
## The tree:
##   class:   { kind, class_name, extends, members }
##   members: var, const ({ name, type, value, infer, annotations }), signal ({ name,
##            params }), func ({ name, params: [{ name, type, default }], return_type, body,
##            is_static }), enum ({ name })
##   statements: var, assign ({ target, op, value }), expr ({ expr }), if ({ branches:
##            [{ cond, body }], else_body }), for ({ var, var_type, iter, body }), while
##            ({ cond, body }), return ({ value }), pass, break, continue
##   expressions: literal ({ type: int|float|bool|string|null, value }), name ({ name }),
##            self, node_path ({ path }), attr ({ base, name }), call ({ callee, args }),
##            index ({ base, index }), unary ({ op, operand }), binary ({ op, left, right }),
##            ternary ({ cond, a, b }), array ({ items }), cast ({ expr, type }), is
##            ({ expr, type })
extends RefCounted

const Lexer := preload("gd_lexer.gd")

const ASSIGN_OPS: Array[String] = ["=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "**="]

var error := ""
var error_line := 0

var _tokens: Array[Dictionary] = []
var _pos := 0


## Parses `source`. Returns the class node, or an empty Dictionary with `error` set.
func parse(source: String) -> Dictionary:
	var lexer := Lexer.new()
	_tokens = lexer.tokenize(source)
	if lexer.error != "":
		error = lexer.error
		error_line = lexer.error_line
		return {}
	_pos = 0
	var result := _class_body()
	return {} if error != "" else result


# --- tokens -------------------------------------------------------------------------------

func _peek(offset: int = 0) -> Dictionary:
	return _tokens[mini(_pos + offset, _tokens.size() - 1)]


func _next() -> Dictionary:
	var t := _peek()
	if _pos < _tokens.size() - 1:
		_pos += 1
	return t


func _is(text: String, offset: int = 0) -> bool:
	var t := _peek(offset)
	return (t.kind == "op" or t.kind == "keyword") and t.text == text


func _is_kind(kind: String) -> bool:
	return _peek().kind == kind


func _accept(text: String) -> bool:
	if _is(text):
		_next()
		return true
	return false


func _expect(text: String) -> bool:
	if _accept(text):
		return true
	_fail("expected '%s' here, found %s" % [text, _describe(_peek())])
	return false


func _expect_name() -> String:
	var t := _peek()
	if t.kind == "name":
		_next()
		return t.text
	_fail("expected a name here, found %s" % _describe(t))
	return ""


func _describe(t: Dictionary) -> String:
	match t.kind:
		"newline": return "the end of the line"
		"indent": return "an indented line"
		"dedent": return "the end of the block"
		"eof": return "the end of the file"
		_: return "'%s'" % t.text


func _fail(message: String, line: int = -1) -> void:
	if error == "":
		error = message
		error_line = line if line >= 0 else int(_peek().line)
		_pos = _tokens.size() - 1  # stop: everything after this reads as the end


func _skip_newlines() -> void:
	while _is_kind("newline"):
		_next()


func _end_of_statement() -> void:
	if _accept(";"):
		return
	if _is_kind("newline"):
		_next()
	elif not (_is_kind("dedent") or _is_kind("eof")):
		_fail("expected the end of the line, found %s" % _describe(_peek()))


# --- the class ------------------------------------------------------------------------------

func _class_body() -> Dictionary:
	var result := { "kind": "class", "line": 1, "class_name": "", "extends": "", "members": [] }
	var annotations: Array[Dictionary] = []
	while error == "" and not _is_kind("eof"):
		_skip_newlines()
		if _is_kind("eof"):
			break
		var t := _peek()
		if t.kind == "annotation":
			annotations.append(_annotation())
			if _is_kind("newline"):
				_next()
			continue
		if _accept("class_name"):
			result.class_name = _expect_name()
			if _accept("extends"):
				result.extends = _type_name()
			_end_of_statement()
		elif _accept("extends"):
			result.extends = _type_name()
			_end_of_statement()
		elif _is("var") or _is("const"):
			var v := _var_decl()
			v.annotations = annotations
			annotations = []
			result.members.append(v)
		elif _is("static") or _is("func"):
			var f := _func()
			f.annotations = annotations
			annotations = []
			result.members.append(f)
		elif _accept("signal"):
			var s := { "kind": "signal", "line": t.line, "name": _expect_name(), "params": [] }
			if _accept("("):
				while error == "" and not _is(")"):
					s.params.append(_param())
					if not _accept(","):
						break
				_expect(")")
			_end_of_statement()
			result.members.append(s)
		elif _accept("enum"):
			var e := { "kind": "enum", "line": t.line, "name": "" }
			if _is_kind("name"):
				e.name = _next().text
			_skip_braces()
			_end_of_statement()
			result.members.append(e)
		elif _is("class"):
			_fail("inner classes are not read")
		else:
			_fail("expected a member (var, const, func, signal), found %s" % _describe(t))
	return result


func _annotation() -> Dictionary:
	var t := _next()
	var a := { "name": t.text, "args": [], "line": t.line }
	if _accept("("):
		while error == "" and not _is(")"):
			a.args.append(_expression())
			if not _accept(","):
				break
		_expect(")")
	return a


func _skip_braces() -> void:
	if not _expect("{"):
		return
	var depth := 1
	while error == "" and depth > 0 and not _is_kind("eof"):
		var t := _next()
		if t.kind == "op" and t.text == "{":
			depth += 1
		elif t.kind == "op" and t.text == "}":
			depth -= 1


## A type: Name, Name.Inner, or Array[Name].
func _type_name() -> String:
	var t := _peek()
	if t.kind == "string":
		_next()
		return t.text  # extends "res://path.gd"
	if t.kind != "name" and not (t.kind == "keyword" and t.text == "void"):
		_fail("expected a type here, found %s" % _describe(t))
		return ""
	_next()
	var name: String = t.text
	while _is(".") and _peek(1).kind == "name":
		_next()
		name += "." + _next().text
	if _accept("["):
		name += "[" + _type_name() + "]"
		_expect("]")
	return name


func _var_decl() -> Dictionary:
	var t := _next()
	var v := { "kind": t.text, "line": t.line, "name": _expect_name(), "type": "", "value": null,
			"infer": false, "annotations": [] }
	if _accept(":"):
		if _is("="):
			_next()
			v.infer = true
			v.value = _expression()
		else:
			v.type = _type_name()
	elif _accept(":="):
		v.infer = true
		v.value = _expression()
	if v.value == null and _accept("="):
		v.value = _expression()
	if _is(":") and _peek(1).kind == "newline":
		_fail("properties with get and set are not read")
	_end_of_statement()
	return v


func _param() -> Dictionary:
	var p := { "name": _expect_name(), "type": "", "default": null, "line": _peek().line }
	if _accept(":"):
		if _accept("="):
			p.default = _expression()
			p.infer = true
		else:
			p.type = _type_name()
	elif _accept(":="):
		p.default = _expression()
		p.infer = true
	if p.default == null and _accept("="):
		p.default = _expression()
	return p


func _func() -> Dictionary:
	var is_static := _accept("static")
	var t := _peek()
	_expect("func")
	var f := { "kind": "func", "line": t.line, "name": _expect_name(), "params": [],
			"return_type": "", "body": [], "is_static": is_static, "annotations": [] }
	_expect("(")
	while error == "" and not _is(")"):
		f.params.append(_param())
		if not _accept(","):
			break
	_expect(")")
	if _accept("->"):
		f.return_type = _type_name()
	f.body = _block()
	return f


# --- statements -----------------------------------------------------------------------------

## After a ':': an indented block, or statements on the same line.
func _block() -> Array:
	var body := []
	if not _expect(":"):
		return body
	if _is_kind("newline"):
		_next()
		if not _is_kind("indent"):
			_fail("expected an indented block here")
			return body
		_next()
		while error == "" and not _is_kind("dedent") and not _is_kind("eof"):
			_skip_newlines()
			if _is_kind("dedent") or _is_kind("eof"):
				break
			body.append(_statement())
		_accept_dedent()
	else:
		# One line: `if x: y = 1` or `func f() -> int: return 1`.
		body.append(_simple_statement())
		while error == "" and _is(";") and not _peek(1).kind in ["newline", "eof", "dedent"]:
			_next()
			body.append(_simple_statement())
		_end_of_statement()
	return body


func _accept_dedent() -> void:
	if _is_kind("dedent"):
		_next()


func _statement() -> Dictionary:
	var t := _peek()
	if _is("if"):
		return _if()
	if _is("for"):
		_next()
		var s := { "kind": "for", "line": t.line, "var": _expect_name(), "var_type": "" }
		if _accept(":"):
			s.var_type = _type_name()
		_expect("in")
		s.iter = _expression()
		s.body = _block()
		return s
	if _is("while"):
		_next()
		var s := { "kind": "while", "line": t.line, "cond": _expression() }
		s.body = _block()
		return s
	if _is("match"):
		_fail("match is not read")
		return {}
	var s := _simple_statement()
	_end_of_statement()
	return s


func _if() -> Dictionary:
	var t := _next()  # if
	var s := { "kind": "if", "line": t.line, "branches": [], "else_body": [] }
	var cond := _expression()
	s.branches.append({ "cond": cond, "body": _block() })
	while error == "":
		_skip_blank_before_else()
		if _is("elif"):
			_next()
			var c := _expression()
			s.branches.append({ "cond": c, "body": _block() })
		elif _is("else"):
			_next()
			s.else_body = _block()
			break
		else:
			break
	return s


## `else` and `elif` may follow after empty lines; the lexer already dropped those.
func _skip_blank_before_else() -> void:
	pass


func _simple_statement() -> Dictionary:
	var t := _peek()
	if _is("var") or _is("const"):
		var v := _var_decl_inline()
		return v
	if _accept("pass"):
		return { "kind": "pass", "line": t.line }
	if _accept("break"):
		return { "kind": "break", "line": t.line }
	if _accept("continue"):
		return { "kind": "continue", "line": t.line }
	if _accept("return"):
		var r := { "kind": "return", "line": t.line, "value": null }
		if not (_is_kind("newline") or _is_kind("dedent") or _is_kind("eof") or _is(";")):
			r.value = _expression()
		return r
	var e := _expression()
	for op in ASSIGN_OPS:
		if _is(op):
			_next()
			return { "kind": "assign", "line": t.line, "target": e, "op": op, "value": _expression() }
	return { "kind": "expr", "line": t.line, "expr": e }


## A local `var`, which ends where the statement ends (the caller takes the newline).
func _var_decl_inline() -> Dictionary:
	var t := _next()
	var v := { "kind": t.text, "line": t.line, "name": _expect_name(), "type": "", "value": null,
			"infer": false, "annotations": [] }
	if _accept(":"):
		if _accept("="):
			v.infer = true
			v.value = _expression()
		else:
			v.type = _type_name()
	elif _accept(":="):
		v.infer = true
		v.value = _expression()
	if v.value == null and _accept("="):
		v.value = _expression()
	return v


# --- expressions, lowest precedence first ----------------------------------------------------

func _expression() -> Dictionary:
	var e := _or()
	if _is("if"):
		# a if cond else b
		var t := _next()
		var cond := _or()
		_expect("else")
		var other := _expression()
		return { "kind": "ternary", "line": t.line, "cond": cond, "a": e, "b": other }
	return e


func _or() -> Dictionary:
	var e := _and()
	while _is("or") or _is("||"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": "or", "left": e, "right": _and() }
	return e


func _and() -> Dictionary:
	var e := _not()
	while _is("and") or _is("&&"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": "and", "left": e, "right": _not() }
	return e


func _not() -> Dictionary:
	if _is("not"):
		var t := _next()
		return { "kind": "unary", "line": t.line, "op": "not", "operand": _not() }
	return _comparison()


func _comparison() -> Dictionary:
	var e := _bit_or()
	while _is("==") or _is("!=") or _is("<") or _is(">") or _is("<=") or _is(">=") or _is("in") \
			or (_is("not") and _is("in", 1)):
		var t := _next()
		var op: String = t.text
		if op == "not":
			_next()
			op = "not in"
		e = { "kind": "binary", "line": t.line, "op": op, "left": e, "right": _bit_or() }
	return e


func _bit_or() -> Dictionary:
	var e := _bit_xor()
	while _is("|"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": "|", "left": e, "right": _bit_xor() }
	return e


func _bit_xor() -> Dictionary:
	var e := _bit_and()
	while _is("^"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": "^", "left": e, "right": _bit_and() }
	return e


func _bit_and() -> Dictionary:
	var e := _shift()
	while _is("&"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": "&", "left": e, "right": _shift() }
	return e


func _shift() -> Dictionary:
	var e := _sum()
	while _is("<<") or _is(">>"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": t.text, "left": e, "right": _sum() }
	return e


func _sum() -> Dictionary:
	var e := _product()
	while _is("+") or _is("-"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": t.text, "left": e, "right": _product() }
	return e


func _product() -> Dictionary:
	var e := _unary()
	while _is("*") or _is("/") or _is("%"):
		var t := _next()
		e = { "kind": "binary", "line": t.line, "op": t.text, "left": e, "right": _unary() }
	return e


func _unary() -> Dictionary:
	# `!` binds as tightly as the minus sign, `not` loosely.
	if _is("!"):
		var bang := _next()
		return { "kind": "unary", "line": bang.line, "op": "not", "operand": _unary() }
	if _is("-") or _is("+") or _is("~"):
		var t := _next()
		return { "kind": "unary", "line": t.line, "op": t.text, "operand": _unary() }
	return _power()


func _power() -> Dictionary:
	var e := _cast()
	if _is("**"):
		var t := _next()
		return { "kind": "binary", "line": t.line, "op": "**", "left": e, "right": _unary() }
	return e


func _cast() -> Dictionary:
	var e := _postfix()
	while _is("as") or _is("is"):
		var t := _next()
		var negated: bool = t.text == "is" and _accept("not")
		e = { "kind": "cast" if t.text == "as" else "is", "line": t.line, "expr": e, "type": _type_name(),
				"negated": negated }
	return e


func _postfix() -> Dictionary:
	var e := _primary()
	while error == "":
		if _is("."):
			var t := _next()
			var name_token := _peek()
			if name_token.kind != "name" and name_token.kind != "keyword":
				_fail("expected a name after '.', found %s" % _describe(name_token))
				break
			_next()
			e = { "kind": "attr", "line": t.line, "base": e, "name": name_token.text }
		elif _is("("):
			var t := _next()
			var args := []
			while error == "" and not _is(")"):
				args.append(_expression())
				if not _accept(","):
					break
			_expect(")")
			e = { "kind": "call", "line": t.line, "callee": e, "args": args }
		elif _is("["):
			var t := _next()
			var index := _expression()
			_expect("]")
			e = { "kind": "index", "line": t.line, "base": e, "index": index }
		else:
			break
	return e


func _primary() -> Dictionary:
	var t := _peek()
	match t.kind:
		"int":
			_next()
			return { "kind": "literal", "line": t.line, "type": "int", "value": t.text }
		"float":
			_next()
			return { "kind": "literal", "line": t.line, "type": "float", "value": t.text }
		"string":
			_next()
			return { "kind": "literal", "line": t.line, "type": "string", "value": t.text }
		"node_path":
			_next()
			return { "kind": "node_path", "line": t.line, "path": t.text }
		"name":
			_next()
			return { "kind": "name", "line": t.line, "name": t.text }
		"keyword":
			match t.text:
				"true", "false":
					_next()
					return { "kind": "literal", "line": t.line, "type": "bool", "value": t.text }
				"null":
					_next()
					return { "kind": "literal", "line": t.line, "type": "null", "value": "null" }
				"self":
					_next()
					return { "kind": "self", "line": t.line }
				"super", "preload", "await":
					_fail("'%s' is not read" % t.text)
					return {}
		"op":
			if t.text == "(":
				_next()
				var e := _expression()
				_expect(")")
				return e
			if t.text == "[":
				_next()
				var items := []
				while error == "" and not _is("]"):
					items.append(_expression())
					if not _accept(","):
						break
				_expect("]")
				return { "kind": "array", "line": t.line, "items": items }
			if t.text == "{":
				_fail("dictionaries are not read")
				return {}
	_fail("expected a value here, found %s" % _describe(t))
	return {}
