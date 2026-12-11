# The game: keeps the score, shows it, plays the sounds, and ends the round when the last
# enemy is gone or an enemy touches the ship. The signals of the enemies, the coins and
# the timer are connected to it in the editor.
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

var score: int = 0
var coins: int = 0
var coin_total: int = 0
var enemies_left: int = 0
var finished: bool = false


func _ready() -> void:
	coin_total = get_tree().get_nodes_in_group("coin").size()
	enemies_left = get_tree().get_nodes_in_group("enemy").size()
	show_score()


func _process(_delta: float) -> void:
	if Input.is_action_just_pressed("ui_cancel"):
		get_tree().quit()


func show_score() -> void:
	score_label.text = "SCORE %d   COINS %d/%d" % [score, coins, coin_total]


func finish(message: String, sound: AudioStreamPlayer) -> void:
	finished = true
	message_label.text = message
	message_label.show()
	sound.play()
	restart_timer.start()


# Connected to the `destroyed` signal of every enemy.
func _on_enemy_destroyed(enemy: Area2D) -> void:
	enemy_explosion.position = enemy.position
	enemy_explosion.restart()
	if finished:
		return
	score += 100
	enemies_left -= 1
	show_score()
	explosion_sound.play()
	if enemies_left == 0:
		finish("YOU WIN", win_sound)


# Connected to the `collected` signal of every coin.
func _on_coin_collected() -> void:
	score += 50
	coins += 1
	show_score()
	coin_sound.play()


# Connected to the `body_entered` signal of every enemy.
func _on_enemy_body_entered(body: Node2D) -> void:
	if body.is_in_group("player") and not finished:
		ship_explosion.position = body.position
		ship_explosion.restart()
		body.queue_free()
		finish("GAME OVER", lose_sound)


# Connected to the `timeout` signal of the restart timer.
func _on_restart_timer_timeout() -> void:
	get_tree().reload_current_scene()
