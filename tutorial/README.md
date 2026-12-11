# Tutorial: one small game, in GDScript and in C

A space shooter, written twice. The ship flies over the screen and fires lasers, four
enemies patrol, three coins wait to be collected, two meteors are in the way. Shooting
all enemies wins the round, touching one loses it; either way it starts again after a
moment.

| Folder | What it is | Where it runs |
|--------|------------|---------------|
| [gdscript/](gdscript/) | the game as one writes it in Godot: five scripts | in Godot |
| [c/](c/) | the same scene with C components of the retro runtime | in the runtime: PC, Dreamcast, PSP, Wii, Xbox |
| [assets/](assets/) | pictures and sounds of both, from Kenney's "Space Shooter" pack (CC0, see `License.txt`) | |

Both scenes have the same nodes, the same groups and the same signal connections. Only
the scripts differ, so the two can be read side by side: every GDScript file has one C
component.

| GDScript | C component | Placeholder script |
|----------|-------------|--------------------|
| `gdscript/player.gd` | `ShooterPlayer` | `c/shooter_player.gd` |
| `gdscript/bullet.gd` | `ShooterBullet` | `c/shooter_bullet.gd` |
| `gdscript/enemy.gd` | `ShooterEnemy` | `c/shooter_enemy.gd` |
| `gdscript/coin.gd` | `ShooterCoin` | `c/shooter_coin.gd` |
| `gdscript/game.gd` | `ShooterGame` | `c/shooter_game.gd` |

The C of all five components is one file,
[runtime/game/tutorial_shooter.c](../runtime/game/tutorial_shooter.c). It is not in this
folder because the builds of all platforms compile what is in `runtime/game/`.

## Running them

**GDScript:** open `tutorial/gdscript/shooter_gd.tscn` in the editor and press Godot's own
"Run Current Scene" (F6).

**C:** open `tutorial/c/shooter_c.tscn` and press the addon's "Run the open scene" button
in the toolbar above the viewport, or from the command line:

```
make                  # builds the runtime, tutorial_shooter.c included
make packages         # exports the game's scenes, shooter_c included
build/pc/retro --data build/pkg/pc shooter_c
```

Controls: WASD, the arrow keys, the d-pad or the stick move; Space or X fires; Escape
quits. These are the actions `move_left`, `move_right`, `move_up`, `move_down`, `fire` and
`ui_cancel` of the project's Input Map.

## The scene

```
Shooter (Node2D)              game script
├─ Background (Sprite2D)
├─ Walls (StaticBody2D)       four rectangles around the screen
├─ Meteors/Meteor1..2         StaticBody2D, group "meteor"
├─ Coins/Coin1..3             Area2D, group "coin", coin script
├─ Enemies/Enemy1..4          Area2D, group "enemy", enemy script
├─ Player (CharacterBody2D)   group "player", player script
├─ ShipExplosion, EnemyExplosion (CPUParticles2D)   one shot, not emitting
├─ Sounds/Shoot, Explosion, Coin, Win, Lose   AudioStreamPlayer
├─ RestartTimer (Timer)       one shot, 2.5 s
└─ Hud (CanvasLayer)          Score, Message, Hint (Label)
bullet.tscn: Bullet (Area2D)  group "bullet", bullet script; instanced by the player
```

What happens in it:

- **Collision:** the ship is a `CharacterBody2D`; `move_and_slide()` stops it at the
  walls and the meteors.
- **Triggers:** coins, enemies and lasers are `Area2D` nodes. A coin's `body_entered`
  tells it the ship came, an enemy's `area_entered` tells it a laser came, a laser's
  `body_entered` tells it that it flew into a meteor.
- **Signals between scripts:** an enemy emits `destroyed` with itself as argument, a
  coin `collected`. Both are
  connected to the game script in the editor, which counts the score.
- **Sound:** five `AudioStreamPlayer` nodes, played by the scripts.
- **Particles:** two one-shot `CPUParticles2D` nodes. One is moved to where the ship was
  and fired when an enemy touches it, the other to an enemy that a laser hit.

## Working in GDScript and working in C

In Godot a script is written, attached to a node, and the scene runs. For the runtime
there are a few steps more, and they are the main difference in how the work feels:

1. Write the component in a `.c` file in `runtime/game/`: a struct, the handlers and a
   registration block.
2. Add it to the list in `runtime/game/game.c` (`COMPONENT_DECLARE` and
   `rr_component_register`).
3. Build the runtime (`make`).
4. Give Godot a placeholder script: the `class_name`, the exported fields, the signals
   and an empty shell for every signal handler. **Project > Tools > Generate Missing
   Placeholder Scripts** writes it into `components/`; the ones of the tutorial are in
   `tutorial/c/` instead, which is fine, as Godot finds a class anywhere in the project.
5. Attach the placeholder to the node, set its fields in the inspector and connect the
   signals in the signal dock, exactly as with a real script.
6. Export and run. The runtime refuses a scene whose fields or connected handlers do not
   match the C.

A change to the logic means building again; a change to the scene or to an exported
value means exporting again. Godot never runs the C scene: its placeholder scripts do
nothing.

## Side by side

### A script and its exported values

GDScript keeps everything in the script. In C the state is a struct, and the
registration block says which members the inspector sets:

```gdscript
# gdscript/enemy.gd
extends Area2D

signal destroyed(enemy: Area2D)

@export var speed: float = 80.0
@export var patrol_range: float = 90.0

var start_x: float = 0.0
var direction: float = 1.0
```

```c
/* runtime/game/tutorial_shooter.c */
typedef struct {
    float speed;        /* exported, pixels per second */
    float patrol_range; /* exported: how far it flies to each side of its start */

    float start_x;
    float direction;
} ShooterEnemy;

COMPONENT_BEGIN(ShooterEnemy, "ShooterEnemy")
    EXPORT_FLOAT(speed)
    EXPORT_FLOAT(patrol_range)
    ON_READY(shooter_enemy_ready)
    ON_UPDATE(shooter_enemy_update)
    ON_SIGNAL_NODE("_on_area_entered", shooter_enemy_on_area_entered)
COMPONENT_END()
```

```gdscript
# c/shooter_enemy.gd, the placeholder: declarations only
class_name ShooterEnemy
extends Area2D

signal destroyed(enemy: Area2D)

@export var speed: float = 80.0
@export var patrol_range: float = 90.0

func _on_area_entered(_area: Area2D) -> void: pass
```

- The default values of exported fields are in the placeholder and the scene, not in C.
- Members that are not exported start at zero. A start value such as `direction = 1.0`
  is set in the ready handler.
- An exported field can be a float, an int, a bool, a node, a scene file or a
  `PackedScene`. There are no strings, arrays or dictionaries.

### `_ready` and `_process`

```gdscript
func _ready() -> void:
	start_x = position.x


func _process(delta: float) -> void:
	position.x += direction * speed * delta
	if position.x > start_x + patrol_range:
		direction = -1.0
	elif position.x < start_x - patrol_range:
		direction = 1.0
```

```c
static void shooter_enemy_ready(Node *self, ShooterEnemy *e)
{
    e->start_x   = gd_get_position_2d(self).x;
    e->direction = 1.0f;
}

static void shooter_enemy_update(Node *self, ShooterEnemy *e, float dt)
{
    GdVec2 position = gd_get_position_2d(self);

    position.x += e->direction * e->speed * dt;
    gd_set_position_2d(self, position);
    if (position.x > e->start_x + e->patrol_range) {
        e->direction = -1.0f;
    } else if (position.x < e->start_x - e->patrol_range) {
        e->direction = 1.0f;
    }
}
```

- Every handler gets the node (`self`) and the component's struct. What GDScript reaches
  as a bare name is `self` for the node and `e->...` for the script's own variables.
- A property is a pair of functions. `position.x += ...` becomes get, change, set.
- The runtime has one update per frame. `_process` and `_physics_process` are both
  `ON_UPDATE`.
- The 2D functions end in `_2d`, because Node3D has the same names.

### Input, movement and collision

```gdscript
func _physics_process(delta: float) -> void:
	velocity = Input.get_vector("move_left", "move_right", "move_up", "move_down") * speed
	move_and_slide()
```

```c
static void shooter_player_ready(Node *self, ShooterPlayer *p)
{
    p->act_left  = gd_input_action(self->scene, "move_left");
    p->act_right = gd_input_action(self->scene, "move_right");
    p->act_up    = gd_input_action(self->scene, "move_up");
    p->act_down  = gd_input_action(self->scene, "move_down");
    p->act_fire  = gd_input_action(self->scene, "fire");
}

static void shooter_player_update(Node *self, ShooterPlayer *p, float dt)
{
    const GdVec2 input = gd_input_get_vector(p->act_left, p->act_right, p->act_up, p->act_down);

    p->velocity = gd_v3(input.x * p->speed, input.y * p->speed, 0.0f);
    gd_move_and_slide(self, &p->velocity, dt);
    ...
```

- An action is looked up by its name once, in the ready handler, and asked for by the
  number that gives. No string is compared while the game runs.
- A `CharacterBody2D` of the runtime keeps no `velocity`. The component has it (a
  `GdVec3` whose Z stays 0) and passes it to `gd_move_and_slide` with the frame time.
- Vectors have no operators in C: `a * speed` is written out, or is `gd_v2_scale(a,
  speed)`.
- The body's motion mode must stay Grounded in both scenes; the exporter stops at
  Floating.

### Making instances: the lasers

```gdscript
	cooldown -= delta
	if Input.is_action_pressed("fire") and cooldown <= 0.0:
		var bullet := bullet_scene.instantiate() as Node2D
		bullet.position = position + Vector2(0.0, -40.0)
		get_parent().add_child(bullet)
		shoot_sound.play()
		cooldown = fire_delay
```

```c
    p->cooldown -= dt;
    if (gd_input_is_action_pressed(p->act_fire) && p->cooldown <= 0.0f) {
        /* NULL if all bullets are in the air. */
        Node *bullet = gd_instantiate(p->bullet_scene);
        if (bullet != NULL) {
            gd_set_position_2d(bullet, gd_v2_add(gd_get_position_2d(self), gd_v2(0.0f, -40.0f)));
            gd_play(p->shoot_sound);
            p->cooldown = p->fire_delay;
        }
    }
```

This is where the two differ most. Godot makes a new bullet whenever it is asked. The
runtime allocates nothing while a scene runs: the exporter puts a fixed number of
bullets into the package, and `gd_instantiate` hands out one that is free. So the
placeholder exports one field more, the size of that pool, and the C tests for `NULL`:

```gdscript
@export var bullet_scene: PackedScene
@export var bullet_scene_max: int = 6
```

An instance is always a child of the scene's root; there is no `add_child`.
`gd_queue_free` gives a bullet back to the pool.

### Triggers and signals

A signal of a node is connected in the signal dock in both projects. In C the handler is
found by the method name of that connection:

```gdscript
# Connected to this area's `area_entered` signal.
func _on_area_entered(area: Area2D) -> void:
	if area.is_in_group("bullet"):
		area.queue_free()
		destroyed.emit(self)
		queue_free()
```

```c
/* Connected to this area's `area_entered` signal. */
static void shooter_enemy_on_area_entered(Node *self, ShooterEnemy *e, Node *area)
{
    (void)e;
    if (gd_is_in_group(area, "bullet")) {
        gd_queue_free(area);
        gd_emit_signal(self, "destroyed", self);
        gd_queue_free(self);
    }
}

    ON_SIGNAL_NODE("_on_area_entered", shooter_enemy_on_area_entered)
```

- `ON_SIGNAL_NODE` is for a signal that passes a node (`area_entered`, `body_entered`),
  `ON_SIGNAL` for one that passes nothing (`timeout`, `collected`). Other arguments do
  not exist.
- A signal of one's own is declared in the placeholder (`signal destroyed(enemy:
  Area2D)`), so that the editor can connect it, and emitted with `gd_emit_signal`. Its
  last argument is the node the signal passes along, or `NULL`: here the enemy itself,
  so that the game knows where to put the explosion.
- Signals are connected in the editor only. There is no `connect()` in C, and a
  connection must go to a node that has a component.
- Groups work the same: `gd_is_in_group`.

### The game: counting, text, sound, timer

```gdscript
func _ready() -> void:
	coin_total = get_tree().get_nodes_in_group("coin").size()
	enemies_left = get_tree().get_nodes_in_group("enemy").size()
	show_score()


func show_score() -> void:
	score_label.text = "SCORE %d   COINS %d/%d" % [score, coins, coin_total]


func finish(message: String, sound: AudioStreamPlayer) -> void:
	finished = true
	message_label.text = message
	message_label.show()
	sound.play()
	restart_timer.start()
```

```c
static void show_score(ShooterGame *g)
{
    snprintf(g->score_text, sizeof(g->score_text), "SCORE %d   COINS %d/%d", g->score, g->coins, g->coin_total);
    gd_set_text(g->score_label, g->score_text);
}

static void finish(ShooterGame *g, const char *message, Node *sound)
{
    g->finished = true;
    gd_set_text(g->message_label, message);
    gd_show(g->message_label);
    gd_play(sound);
    gd_timer_start(g->restart_timer, 0.0f);
}

static void shooter_game_ready(Node *self, ShooterGame *g)
{
    Node *n = NULL;

    g->act_cancel = gd_input_action(self->scene, "ui_cancel");
    while ((n = gd_next_node_in_group(self->scene, "coin", n)) != NULL) {
        g->coin_total++;
    }
    ...
```

- There is no array of the nodes of a group. `gd_next_node_in_group` gives one after the
  other.
- There is no String. A text is put together with `snprintf`, and `gd_set_text` does not
  copy it: the label shows the buffer it was given, so the buffer is a member of the
  struct (`char score_text[40]`), not a local variable. A text written out in the code,
  like `"YOU WIN"`, can be passed as it is.
- Godot has `play()`, `stop()` and `start()` on several nodes; C needs one name each:
  `gd_play` for sounds, `gd_timer_start` for timers, `gd_anim_play` for animations.
  `gd_timer_start(timer, 0.0f)` keeps the wait time of the inspector.
- A function of GDScript that is no handler (`show_score`, `finish`) is a plain `static`
  function in C.

### Particles: the explosions

An effect is made in the inspector and needs no code of its own: a `CPUParticles2D`
with One Shot on, Emitting off, Explosiveness 1, a spread of 180 degrees and a colour
ramp that fades out. There are two, one for the ship and a smaller one for the enemies.
They stand in the scene, not below the ship or an enemy, because those are removed. The
game moves one to where it is needed and fires it:

```gdscript
func _on_enemy_body_entered(body: Node2D) -> void:
	if body.is_in_group("player") and not finished:
		ship_explosion.position = body.position
		ship_explosion.restart()
		body.queue_free()
		finish("GAME OVER", lose_sound)
```

```c
static void shooter_game_on_enemy_body_entered(Node *self, ShooterGame *g, Node *body)
{
    (void)self;
    if (gd_is_in_group(body, "player") && !g->finished) {
        gd_set_position_2d(g->ship_explosion, gd_get_position_2d(body));
        gd_restart(g->ship_explosion);
        gd_queue_free(body);
        finish(g, "GAME OVER", g->lose_sound);
    }
}
```

The enemies' explosion is fired the same way in `_on_enemy_destroyed`, at the place of
the enemy that the signal passes along. All enemies share the one system: a second hit
within its half second starts it again at the new place.

The runtime knows `CPUParticles2D` only (no `GPUParticles2D`), and of its settings the
ones listed in [docs/scenes.md](../docs/scenes.md): amount, lifetime, direction, spread,
gravity, velocity, scale, a colour ramp with two points. The exporter stops at any
other. A particle is a plain square, or the texture if one is set.

### Finding a child node

```gdscript
@onready var sprite: Sprite2D = $Sprite

func _process(delta: float) -> void:
	sprite.rotation += spin_speed * delta
```

```c
static void shooter_coin_ready(Node *self, ShooterCoin *c)
{
    c->sprite = gd_get_node(self, "Sprite", true);
}

static void shooter_coin_update(Node *self, ShooterCoin *c, float dt)
{
    (void)self;
    gd_rotate_2d(c->sprite, c->spin_speed * dt);
}
```

`@onready` is the ready handler. The `true` says that the node must be there, as with
`$Sprite`; with `false` a missing node gives `NULL`, as `get_node_or_null` does.

### Starting again, and leaving

```gdscript
func _on_restart_timer_timeout() -> void:
	get_tree().reload_current_scene()

	# in _process:
	if Input.is_action_just_pressed("ui_cancel"):
		get_tree().quit()
```

```c
static void shooter_game_on_restart_timer_timeout(Node *self, ShooterGame *g)
{
    (void)self;
    gd_change_scene(g->restart_scene);
}

    /* in the update handler: */
    if (gd_input_is_action_just_pressed(g->act_cancel)) {
        gd_quit();
    }
```

The runtime has no `reload_current_scene`. A scene is loaded by its name, which the
component gets from an exported field (`@export_file("*.tscn") var restart_scene` in the
placeholder, `EXPORT_SCENE(restart_scene)` in C). In the scene the field points at the
scene itself.

## The differences at a glance

| | GDScript in Godot | C in the retro runtime |
|---|---|---|
| Where the logic is | a `.gd` file per script | a struct and handlers in `runtime/game/*.c`, plus a placeholder `.gd` |
| After a change | run | build, export, run |
| The node itself | implicit (`position`) | `self`, passed to every handler |
| The script's variables | members of the script | members of the struct (`e->speed`); not exported ones start at zero |
| Properties | `node.position = v` | `gd_set_position_2d(node, v)` |
| Vector maths | operators | functions (`gd_v2_add`, `gd_v2_scale`) |
| `_process`, `_physics_process` | two callbacks | one update handler |
| Input actions | by name, every call | by an id that is looked up once |
| `velocity` of a character body | kept by the body | kept by the component |
| New instances | as many as asked for | a pool of a fixed size; `NULL` when it is empty |
| Signals | connected in the editor or with `connect()`; any arguments | connected in the editor; nothing or one node as argument |
| Text | `String`, `%` formatting | `snprintf` into a buffer that stays valid |
| Lists | `Array`, `Dictionary` | loops over children and groups, C arrays |
| Memory | allocated and freed as the game runs | nothing is allocated while a scene runs |
| A mistake | an error in the debugger at that line | a compile error, a refused scene at load, or `gd_fail` with a message |
| Sounds | any format Godot imports | WAV imported with Compress Mode "PCM (Uncompressed)"; Ogg and MP3 are music |

## Where to go from here

- [docs/components.md](../docs/components.md): writing a component and its placeholder
- [docs/godot-api.md](../docs/godot-api.md): Godot's API in C, name by name
- [docs/scenes.md](../docs/scenes.md): which nodes and properties a scene may use
- [docs/translator.md](../docs/translator.md): letting a translator write the C from a
  GDScript. It takes 3D scripts only for now, so this 2D game is written by hand.
