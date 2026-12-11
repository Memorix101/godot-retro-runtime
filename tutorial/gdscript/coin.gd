# A coin: its picture turns, and the ship collects it by flying into its area. The game
# hears of that through the signal `collected`.
extends Area2D

signal collected

## Radians per second.
@export var spin_speed: float = 2.0

@onready var sprite: Sprite2D = $Sprite


func _process(delta: float) -> void:
	sprite.rotation += spin_speed * delta


# Connected to this area's `body_entered` signal.
func _on_body_entered(body: Node2D) -> void:
	if body.is_in_group("player"):
		collected.emit()
		queue_free()
