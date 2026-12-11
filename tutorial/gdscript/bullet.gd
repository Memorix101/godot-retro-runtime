# A laser: flies up the screen and is gone when it leaves it or hits a meteor. The enemy
# it hits removes it (enemy.gd).
extends Area2D

## Pixels per second, up the screen.
@export var speed: float = 520.0


func _process(delta: float) -> void:
	position.y -= speed * delta
	if position.y < -30.0:
		queue_free()


# Connected to this area's `body_entered` signal.
func _on_body_entered(body: Node2D) -> void:
	if body.is_in_group("meteor"):
		queue_free()
