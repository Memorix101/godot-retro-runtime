/* Components of the tutorial's space shooter (tutorial/c/shooter_c.tscn).
 * Placeholder scripts: tutorial/c/shooter_player.gd, shooter_bullet.gd, shooter_enemy.gd,
 * shooter_coin.gd and shooter_game.gd.
 *
 * The same game is written in GDScript in tutorial/gdscript/, script by script, and
 * tutorial/README.md compares the two line by line. */
#include <stdio.h>

#include "../core/gd_api.h"

/* --- ShooterPlayer: the ship. Flies, is kept on the screen and out of the meteors by
 *     move_and_slide(), and fires lasers ---------------------------------------------- */

typedef struct {
    float                speed;            /* exported, pixels per second */
    float                fire_delay;       /* exported, seconds between two shots */
    const RRPackedScene *bullet_scene;     /* exported: what the fire button makes */
    int32_t              bullet_scene_max; /* exported: how many of them exist at most */
    Node                *shoot_sound;      /* exported */

    int    act_left, act_right, act_up, act_down, act_fire;
    GdVec3 velocity; /* Z stays 0 */
    float  cooldown;
} ShooterPlayer;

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
}

COMPONENT_BEGIN(ShooterPlayer, "ShooterPlayer")
    EXPORT_FLOAT(speed)
    EXPORT_FLOAT(fire_delay)
    EXPORT_PACKED_SCENE(bullet_scene)
    EXPORT_INT(bullet_scene_max)
    EXPORT_NODE(shoot_sound)
    ON_READY(shooter_player_ready)
    ON_UPDATE(shooter_player_update)
COMPONENT_END()

/* --- ShooterBullet: a laser. Flies up the screen and is gone when it leaves it or hits a
 *     meteor. The enemy it hits removes it ------------------------------------------- */

typedef struct {
    float speed; /* exported, pixels per second */
} ShooterBullet;

static void shooter_bullet_update(Node *self, ShooterBullet *b, float dt)
{
    gd_translate_2d(self, gd_v2(0.0f, -b->speed * dt));
    if (gd_get_position_2d(self).y < -30.0f) {
        gd_queue_free(self);
    }
}

/* Connected to this area's `body_entered` signal. */
static void shooter_bullet_on_body_entered(Node *self, ShooterBullet *b, Node *body)
{
    (void)b;
    if (gd_is_in_group(body, "meteor")) {
        gd_queue_free(self);
    }
}

COMPONENT_BEGIN(ShooterBullet, "ShooterBullet")
    EXPORT_FLOAT(speed)
    ON_UPDATE(shooter_bullet_update)
    ON_SIGNAL_NODE("_on_body_entered", shooter_bullet_on_body_entered)
COMPONENT_END()

/* --- ShooterEnemy: flies left and right around the place it starts at. A laser that
 *     enters its area destroys it; the game hears of that through `destroyed` --------- */

typedef struct {
    float speed;        /* exported, pixels per second */
    float patrol_range; /* exported: how far it flies to each side of its start */

    float start_x;
    float direction;
} ShooterEnemy;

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

COMPONENT_BEGIN(ShooterEnemy, "ShooterEnemy")
    EXPORT_FLOAT(speed)
    EXPORT_FLOAT(patrol_range)
    ON_READY(shooter_enemy_ready)
    ON_UPDATE(shooter_enemy_update)
    ON_SIGNAL_NODE("_on_area_entered", shooter_enemy_on_area_entered)
COMPONENT_END()

/* --- ShooterCoin: its picture turns, and the ship collects it by flying into its area.
 *     The game hears of that through `collected` -------------------------------------- */

typedef struct {
    float spin_speed; /* exported, radians per second */

    Node *sprite;
} ShooterCoin;

static void shooter_coin_ready(Node *self, ShooterCoin *c)
{
    c->sprite = gd_get_node(self, "Sprite", true);
}

static void shooter_coin_update(Node *self, ShooterCoin *c, float dt)
{
    (void)self;
    gd_rotate_2d(c->sprite, c->spin_speed * dt);
}

/* Connected to this area's `body_entered` signal. */
static void shooter_coin_on_body_entered(Node *self, ShooterCoin *c, Node *body)
{
    (void)c;
    if (gd_is_in_group(body, "player")) {
        gd_emit_signal(self, "collected", NULL);
        gd_queue_free(self);
    }
}

COMPONENT_BEGIN(ShooterCoin, "ShooterCoin")
    EXPORT_FLOAT(spin_speed)
    ON_READY(shooter_coin_ready)
    ON_UPDATE(shooter_coin_update)
    ON_SIGNAL_NODE("_on_body_entered", shooter_coin_on_body_entered)
COMPONENT_END()

/* --- ShooterGame: keeps the score, shows it, plays the sounds, and ends the round when
 *     the last enemy is gone or an enemy touches the ship ----------------------------- */

typedef struct {
    Node       *score_label;     /* exported */
    Node       *message_label;   /* exported */
    Node       *restart_timer;   /* exported: runs from the end of the round to its restart */
    Node       *explosion_sound; /* exported */
    Node       *coin_sound;      /* exported */
    Node       *win_sound;       /* exported */
    Node       *lose_sound;      /* exported */
    Node       *ship_explosion;  /* exported: a one-shot CPUParticles2D */
    Node       *enemy_explosion; /* exported: another one */
    const char *restart_scene;   /* exported: this scene */

    int  act_cancel;
    int  score, coins, coin_total, enemies_left;
    bool finished;
    char score_text[40]; /* the label shows this buffer: gd_set_text does not copy */
} ShooterGame;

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
    n = NULL;
    while ((n = gd_next_node_in_group(self->scene, "enemy", n)) != NULL) {
        g->enemies_left++;
    }
    show_score(g);
}

static void shooter_game_update(Node *self, ShooterGame *g, float dt)
{
    (void)self;
    (void)dt;
    if (gd_input_is_action_just_pressed(g->act_cancel)) {
        gd_quit();
    }
}

/* Connected to the `destroyed` signal of every enemy. */
static void shooter_game_on_enemy_destroyed(Node *self, ShooterGame *g, Node *enemy)
{
    (void)self;
    gd_set_position_2d(g->enemy_explosion, gd_get_position_2d(enemy));
    gd_restart(g->enemy_explosion);
    if (g->finished) {
        return;
    }
    g->score += 100;
    g->enemies_left--;
    show_score(g);
    gd_play(g->explosion_sound);
    if (g->enemies_left == 0) {
        finish(g, "YOU WIN", g->win_sound);
    }
}

/* Connected to the `collected` signal of every coin. */
static void shooter_game_on_coin_collected(Node *self, ShooterGame *g)
{
    (void)self;
    g->score += 50;
    g->coins++;
    show_score(g);
    gd_play(g->coin_sound);
}

/* Connected to the `body_entered` signal of every enemy. */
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

/* Connected to the `timeout` signal of the restart timer. */
static void shooter_game_on_restart_timer_timeout(Node *self, ShooterGame *g)
{
    (void)self;
    gd_change_scene(g->restart_scene);
}

COMPONENT_BEGIN(ShooterGame, "ShooterGame")
    EXPORT_NODE(score_label)
    EXPORT_NODE(message_label)
    EXPORT_NODE(restart_timer)
    EXPORT_NODE(explosion_sound)
    EXPORT_NODE(coin_sound)
    EXPORT_NODE(win_sound)
    EXPORT_NODE(lose_sound)
    EXPORT_NODE(ship_explosion)
    EXPORT_NODE(enemy_explosion)
    EXPORT_SCENE(restart_scene)
    ON_READY(shooter_game_ready)
    ON_UPDATE(shooter_game_update)
    ON_SIGNAL_NODE("_on_enemy_destroyed", shooter_game_on_enemy_destroyed)
    ON_SIGNAL("_on_coin_collected", shooter_game_on_coin_collected)
    ON_SIGNAL_NODE("_on_enemy_body_entered", shooter_game_on_enemy_body_entered)
    ON_SIGNAL("_on_restart_timer_timeout", shooter_game_on_restart_timer_timeout)
COMPONENT_END()
