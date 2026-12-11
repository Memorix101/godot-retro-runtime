# Declaration only. The logic lives in runtime/game/tutorial_shooter.c.
#
# A coin. Put it into the group "coin", give it a Sprite2D child named "Sprite" and
# connect its `body_entered` signal to `_on_body_entered`.
class_name ShooterCoin
extends Area2D

## Emitted from C (gd_emit_signal) when the ship collected the coin.
signal collected

## Radians per second.
@export var spin_speed: float = 2.0

func _on_body_entered(_body: Node2D) -> void: pass
