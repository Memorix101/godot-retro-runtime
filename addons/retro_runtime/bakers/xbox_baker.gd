extends "baker.gd"
## Xbox: little-endian. Vertex = the PC's (position, uv, colour as four bytes r g b a),
## which the graphics chip reads as it is through OpenGL ES 1.1. Textures are 16-bit, padded
## to power-of-two sizes and stored row by row, in the Dreamcast's three formats: the
## OpenGL ES port hands 16-bit pixels to the chip without changing them, and the chip's
## R5G6B5, A1R5G5B5 and A4R4G4B4 are those. Sounds are 16-bit PCM.
##
## The binding codes are those of SDL's game controller, which are Godot's joypad buttons
## and axes by number.
##
## The screen is the project's 640 x 480.

const TEX_RGB565 := 2
const TEX_ARGB1555 := 3
const TEX_ARGB4444 := 4
const SOUND_PCM16 := 1
const MAX_TEXTURE_SIZE := 1024
const MIN_TEXTURE_SIZE := 8

## Godot joypad buttons that an Xbox pad has, by SDL's name. The white and the black button
## are the shoulder buttons, as SDL reports them.
const PAD_BUTTONS: Array[int] = [
	JOY_BUTTON_A, JOY_BUTTON_B, JOY_BUTTON_X, JOY_BUTTON_Y, JOY_BUTTON_BACK, JOY_BUTTON_START,
	JOY_BUTTON_LEFT_STICK, JOY_BUTTON_RIGHT_STICK, JOY_BUTTON_LEFT_SHOULDER, JOY_BUTTON_RIGHT_SHOULDER,
	JOY_BUTTON_DPAD_UP, JOY_BUTTON_DPAD_DOWN, JOY_BUTTON_DPAD_LEFT, JOY_BUTTON_DPAD_RIGHT,
]


func platform_id() -> int:
	return 5


func platform_name() -> String:
	return "xbox"


func vertex_size() -> int:
	return 24


func write_vertex(out: StreamPeerBuffer, position: Vector3, uv: Vector2, color: Color) -> void:
	out.put_float(position.x)
	out.put_float(position.y)
	out.put_float(position.z)
	out.put_float(uv.x)
	out.put_float(uv.y)
	out.put_u8(color.r8)
	out.put_u8(color.g8)
	out.put_u8(color.b8)
	out.put_u8(color.a8)


## Powers of two, because only those textures repeat on this chip.
func texture_size(content: Vector2i) -> Vector2i:
	return Vector2i(maxi(MIN_TEXTURE_SIZE, nearest_po2(content.x)), maxi(MIN_TEXTURE_SIZE, nearest_po2(content.y)))


func bake_texture(image: Image, filter: int, errors: PackedStringArray) -> PackedByteArray:
	var content_width := image.get_width()
	var content_height := image.get_height()
	if content_width > MAX_TEXTURE_SIZE or content_height > MAX_TEXTURE_SIZE:
		errors.append("texture is %dx%d, the Xbox limit is %dx%d"
				% [content_width, content_height, MAX_TEXTURE_SIZE, MAX_TEXTURE_SIZE])
		return PackedByteArray()
	var stored := texture_size(image.get_size())
	var width := stored.x
	var height := stored.y
	var source := image.get_data()

	# No alpha: RGB565. Only fully on or off: ARGB1555. Otherwise ARGB4444.
	var format := TEX_RGB565
	for i in range(3, source.size(), 4):
		var alpha := source[i]
		if alpha != 255:
			if alpha != 0:
				format = TEX_ARGB4444
				break
			format = TEX_ARGB1555

	var out := _new_buffer()
	out.put_u16(width)
	out.put_u16(height)
	out.put_u16(content_width)
	out.put_u16(content_height)
	out.put_u8(format)
	out.put_u8(filter)
	out.put_u16(0)
	for y in height:
		# The padding repeats the last row and column, so filtering at the edge of the
		# image does not pick up a foreign colour.
		var row := mini(y, content_height - 1) * content_width
		for x in width:
			var i := (row + mini(x, content_width - 1)) * 4
			var r := source[i]
			var g := source[i + 1]
			var b := source[i + 2]
			var a := source[i + 3]
			match format:
				TEX_RGB565:
					out.put_u16(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
				TEX_ARGB1555:
					out.put_u16(((a >> 7) << 15) | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3))
				_:
					out.put_u16(((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4))
	return out.data_array


## The rate the Xbox plays at, so music is not resampled while it plays.
func music_rate() -> int:
	return 48000


func bake_sound(samples: PackedInt32Array, sample_rate: int, channels: int) -> PackedByteArray:
	var out := _new_buffer()
	out.put_u32(sample_rate)
	out.put_u32(samples.size() / channels)
	out.put_u8(SOUND_PCM16)
	out.put_u8(channels)
	out.put_u16(0)
	out.put_u32(samples.size() * 2)
	for sample in samples:
		out.put_16(sample)
	return out.data_array


func pad_button_code(button: int) -> int:
	return button if PAD_BUTTONS.has(button) else NOT_AVAILABLE


func pad_axis_code(axis: int) -> int:
	# Both count 0..5: left X/Y, right X/Y, left trigger, right trigger.
	return axis if axis >= JOY_AXIS_LEFT_X and axis <= JOY_AXIS_TRIGGER_RIGHT else NOT_AVAILABLE


func default_ui_bindings(action: String) -> Array:
	match action:
		"ui_accept":
			return [[BIND_PAD_BUTTON, JOY_BUTTON_A, 0], [BIND_PAD_BUTTON, JOY_BUTTON_START, 0]]
		"ui_cancel":
			return [[BIND_PAD_BUTTON, JOY_BUTTON_B, 0]]
		"ui_left":
			return [[BIND_PAD_BUTTON, JOY_BUTTON_DPAD_LEFT, 0]]
		"ui_right":
			return [[BIND_PAD_BUTTON, JOY_BUTTON_DPAD_RIGHT, 0]]
		"ui_up":
			return [[BIND_PAD_BUTTON, JOY_BUTTON_DPAD_UP, 0]]
		"ui_down":
			return [[BIND_PAD_BUTTON, JOY_BUTTON_DPAD_DOWN, 0]]
	return []
