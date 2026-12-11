# Declaration only. The logic lives in runtime/game/tutorial_shooter.c.
#
# The game. Connect `destroyed` and `body_entered` of every enemy to `_on_enemy_destroyed`
# and `_on_enemy_body_entered`, `collected` of every coin to `_on_coin_collected`, and
# `timeout` of the restart timer to `_on_restart_timer_timeout`.
class_name ShooterGame
extends Node2D

@export var score_label: Label
@export var message_label: Label
## Runs from the end of the round to its restart.
@export var restart_timer: Timer
@export var explosion_sound: AudioStreamPlayer
@export var coin_sound: AudioStreamPlayer
@export var win_sound: AudioStreamPlayer
@export var lose_sound: AudioStreamPlayer
## Fired where the ship was when an enemy touched it: a one-shot particle system.
@export var ship_explosion: CPUParticles2D
## Fired where an enemy was when a laser hit it.
@export var enemy_explosion: CPUParticles2D
## The scene to load when the round is over: this one.
@export_file("*.tscn") var restart_scene: String

func _on_enemy_destroyed(_enemy: Area2D) -> void: pass
func _on_coin_collected() -> void: pass
func _on_enemy_body_entered(_body: Node2D) -> void: pass
func _on_restart_timer_timeout() -> void: pass
