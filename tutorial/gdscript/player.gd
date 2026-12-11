# The ship: flies with the stick or the arrow keys, is kept on the screen and out of the
# meteors by move_and_slide(), and fires lasers.
extends CharacterBody2D

## Pixels per second.
@export var speed: float = 260.0
## Seconds between two shots while the fire button is held.
@export var fire_delay: float = 0.25
## What the fire button makes an instance of.
@export var bullet_scene: PackedScene
@export var shoot_sound: AudioStreamPlayer

var cooldown: float = 0.0


func _physics_process(delta: float) -> void:
	velocity = Input.get_vector("move_left", "move_right", "move_up", "move_down") * speed
	move_and_slide()

	cooldown -= delta
	if Input.is_action_pressed("fire") and cooldown <= 0.0:
		var bullet := bullet_scene.instantiate() as Node2D
		bullet.position = position + Vector2(0.0, -40.0)
		get_parent().add_child(bullet)
		shoot_sound.play()
		cooldown = fire_delay
