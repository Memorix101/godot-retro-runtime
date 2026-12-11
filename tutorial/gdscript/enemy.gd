# An enemy: flies left and right around the place it starts at. A laser that enters its
# area destroys it; the game hears of that through the signal `destroyed`.
extends Area2D

signal destroyed(enemy: Area2D)

## Pixels per second.
@export var speed: float = 80.0
## How far it flies to each side of its start.
@export var patrol_range: float = 90.0

var start_x: float = 0.0
var direction: float = 1.0


func _ready() -> void:
	start_x = position.x


func _process(delta: float) -> void:
	position.x += direction * speed * delta
	if position.x > start_x + patrol_range:
		direction = -1.0
	elif position.x < start_x - patrol_range:
		direction = 1.0


# Connected to this area's `area_entered` signal.
func _on_area_entered(area: Area2D) -> void:
	if area.is_in_group("bullet"):
		area.queue_free()
		destroyed.emit(self)
		queue_free()
