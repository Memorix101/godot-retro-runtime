# Declaration only. The logic lives in runtime/game/tutorial_shooter.c.
#
# A laser. Put it into the group "bullet" and connect its `body_entered` signal to
# `_on_body_entered`.
class_name ShooterBullet
extends Area2D

## Pixels per second, up the screen.
@export var speed: float = 520.0

func _on_body_entered(_body: Node2D) -> void: pass
