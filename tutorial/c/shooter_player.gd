# Declaration only. The logic lives in runtime/game/tutorial_shooter.c.
#
# The ship. Give this body a CollisionShape2D with a rectangle and put it into the group
# "player".
class_name ShooterPlayer
extends CharacterBody2D

## Pixels per second.
@export var speed: float = 260.0
## Seconds between two shots while the fire button is held.
@export var fire_delay: float = 0.25
## What the fire button makes an instance of.
@export var bullet_scene: PackedScene
## How many bullets can exist at the same time. The exporter puts this many instances
## into the package; the runtime only hands them out.
@export var bullet_scene_max: int = 6
@export var shoot_sound: AudioStreamPlayer
