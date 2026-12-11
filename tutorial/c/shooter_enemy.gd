# Declaration only. The logic lives in runtime/game/tutorial_shooter.c.
#
# An enemy. Put it into the group "enemy" and connect its `area_entered` signal to
# `_on_area_entered`.
class_name ShooterEnemy
extends Area2D

## Emitted from C (gd_emit_signal) when a laser hit the enemy, with the enemy itself.
signal destroyed(enemy: Area2D)

## Pixels per second.
@export var speed: float = 80.0
## How far it flies to each side of its start.
@export var patrol_range: float = 90.0

func _on_area_entered(_area: Area2D) -> void: pass
