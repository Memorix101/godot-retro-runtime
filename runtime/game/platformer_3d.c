/* Components of the 3D platformer demo (scenes/platformer_3d.tscn).
 * Placeholder script: components/platform_player_3d.gd.
 *
 * The player is a CharacterBody3D and the ground is made of StaticBody3D nodes with box
 * shapes; the runtime's rr_body_move_and_slide() keeps the two apart. Coins, hazards
 * and the goal are areas in the groups "coin", "hazard" and "goal"; the player's own
 * hitbox area reports them through its `area_entered` signal. Areas in the group "enemy"
 * hurt like a hazard from the side and are removed when the player lands on them.
 *
 * A RayCast3D that points down from the player finds the ground below; a Sprite3D is
 * put there as a shadow, which is what makes a jump readable in 3D.
 *
 * More areas the player reacts to: "checkpoint" (where it starts again after a fall),
 * "spring" (throws it up). The player has lives, taken from the autoload "Game"; with
 * the last one gone the level ends. The time to the goal is measured, and the best one
 * is kept in a saved game.
 *
 * A coin may have an AnimationPlayer child with a clip named "collect", which is played
 * when the coin is taken. The spinning of the coins is a clip too, not code. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../core/gd_api.h"
#include "game_state.h"

/* --- PlatformPlayer3D ------------------------------------------------------------------- */

typedef struct {
    float       run_speed;  /* exported, metres per second */
    float       jump_speed; /* exported */
    float       gravity;    /* exported */
    float       fall_limit; /* exported: below this height the player starts again */
    Node       *model;      /* exported: turned to face the way the player walks */
    Node       *anim;       /* exported: AnimationPlayer with the clips idle, walk, jump, fall */
    Node       *camera;     /* exported: follows the player */
    Node       *coin_label; /* exported */
    Node       *coin_sound; /* exported */
    Node       *coin_burst; /* exported: particle system fired at every collected coin */
    Node       *shadow_ray; /* exported: RayCast3D that points down from the player */
    Node       *shadow;     /* exported: Sprite3D that is put on the ground below */
    Node       *status_label; /* exported: shows lives, time and best time */
    const char *menu_scene; /* exported */
    int32_t     level;      /* exported: which of the best times in the saved game is this level's */

    int    act_left, act_right, act_up, act_down, act_jump, act_cancel;
    GdVec3 start;
    GdVec3 camera_offset;
    GdVec3 velocity;
    bool   hit_hazard;
    bool   thrown; /* going up from a spring or an enemy, not from a jump */
    int    coins, coin_total;
    char   coin_text[24];
    int    lives;
    float  time, best; /* seconds; best is 0 before the first finished run */
    char   status_text[64];
} PlatformPlayer3D;

static void show_coins(PlatformPlayer3D *p)
{
    if (p->coin_label != NULL) {
        snprintf(p->coin_text, sizeof(p->coin_text), "COINS %d/%d", p->coins, p->coin_total);
        rr_node_set_text(p->coin_label, p->coin_text);
    }
}

/* What is kept between runs of the program: the best time of every level that uses this
 * player (its `level` field says which one is its own). */
#define SAVE_LEVELS 4

typedef struct {
    uint32_t magic;
    float    best[SAVE_LEVELS];
} PlatformSave;

#define SAVE_NAME  "RR_PLAT3D"
#define SAVE_MAGIC 0x50334432u

/* The saved game, or an empty one if there is none yet. */
static void read_save(PlatformSave *save)
{
    if (!rr_save_read(SAVE_NAME, save, sizeof(*save)) || save->magic != SAVE_MAGIC) {
        const PlatformSave empty = { SAVE_MAGIC, { 0.0f, 0.0f, 0.0f, 0.0f } };
        *save = empty;
    }
}

static void show_status(PlatformPlayer3D *p)
{
    if (p->status_label != NULL) {
        const int now = (int)(p->time * 10.0f), best = (int)(p->best * 10.0f);
        if (best > 0) {
            snprintf(p->status_text, sizeof(p->status_text), "LIVES %d  TIME %d.%d  BEST %d.%d",
                     p->lives, now / 10, now % 10, best / 10, best % 10);
        } else {
            snprintf(p->status_text, sizeof(p->status_text), "LIVES %d  TIME %d.%d", p->lives,
                     now / 10, now % 10);
        }
        rr_node_set_text(p->status_label, p->status_text);
    }
}

/* Gives the mesh of an area a size at once; a tween brings it back to 1 afterwards. */
static void pop(Node *area, GdVec3 size, int trans, float seconds)
{
    const GdVec3 one = GD_V3_ONE;
    Node        *mesh = rr_node_child(area, NULL);

    while (mesh != NULL && mesh->type != RR_NODE_MESH) {
        mesh = rr_node_child(area, mesh);
    }
    if (mesh != NULL) {
        gd_set_basis(mesh, gd_basis_from_scale(size));
        rr_tween_property(mesh, RR_TWEEN_SCALE, &one.x, seconds, 0.0f, trans, RR_EASE_OUT);
    }
}

static void platform_player_3d_ready(Node *self, PlatformPlayer3D *p)
{
    Node *n = NULL;

    p->act_left   = rr_action(self->scene, "move_left");
    p->act_right  = rr_action(self->scene, "move_right");
    p->act_up     = rr_action(self->scene, "move_up");
    p->act_down   = rr_action(self->scene, "move_down");
    p->act_jump   = rr_action(self->scene, "jump");
    p->act_cancel = rr_action(self->scene, "ui_cancel");
    /* The camera follows through the local transforms of both nodes, so the player and
     * the camera must have the same parent. */
    p->start = gd_get_position(self);
    if (p->camera != NULL) {
        p->camera_offset = gd_v3_sub(gd_get_position(p->camera), p->start);
    }
    while ((n = rr_scene_find_tagged(self->scene, "coin", n)) != NULL) {
        p->coin_total++;
    }
    show_coins(p);
    {
        GameState   *game = game_state(self->scene);
        PlatformSave save;
        p->lives = game != NULL && game->start_lives > 0 ? game->start_lives : 3;
        if (p->level < 0 || p->level >= SAVE_LEVELS) {
            p->level = 0;
        }
        read_save(&save);
        p->best = save.best[p->level];
    }
    show_status(p);
}

static void platform_player_3d_update(Node *self, PlatformPlayer3D *p, float dt)
{
    const bool on_ground = rr_body_is_on_floor(self);
    GdVec2     stick;
    float      length;

    if (rr_action_pressed(p->act_cancel)) {
        rr_change_scene(p->menu_scene);
        return;
    }
    if (p->hit_hazard || gd_get_position(self).y < p->fall_limit) {
        /* Back to the last checkpoint after a hazard or a fall, with one life less. */
        if (--p->lives <= 0) {
            rr_change_scene(p->menu_scene);
            return;
        }
        gd_set_position(self, p->start);
        p->velocity.y = 0.0f;
        p->hit_hazard = false;
    }

    p->time += dt;
    show_status(p);

    /* The camera looks along -Z, so "up" on the stick walks away from it. */
    stick  = gd_input_get_vector(p->act_left, p->act_right, p->act_up, p->act_down);
    length = gd_v2_length(stick);
    if (length > 0.01f && p->model != NULL) {
        /* The model looks along its +Z axis. Its basis is replaced by a rotation around
         * Y, so a scale on the node is lost. */
        gd_set_basis(p->model, gd_basis_from_axis_angle(GD_V3_UP, atan2f(stick.x, stick.y)));
    }

    p->velocity.x = stick.x * p->run_speed;
    p->velocity.z = stick.y * p->run_speed;
    if (p->velocity.y <= 0.0f) {
        p->thrown = false;
    }
    if (on_ground && rr_action_pressed(p->act_jump)) {
        p->velocity.y = p->jump_speed;
    } else if (!p->thrown && p->velocity.y > 0.4f * p->jump_speed && !rr_action_down(p->act_jump)) {
        p->velocity.y = 0.4f * p->jump_speed; /* letting go of the button cuts a jump short */
    }
    p->velocity.y -= p->gravity * dt;
    gd_move_and_slide(self, &p->velocity, dt);

    if (p->anim != NULL) {
        /* The clip follows what the player does. Starting a clip rewinds it, so only
         * a change of clip is passed on. */
        const char *clip = !rr_body_is_on_floor(self) ? (p->velocity.y > 0.0f ? "jump" : "fall")
                                                      : (length > 0.01f ? "walk" : "idle");
        const char *current = rr_anim_current(p->anim);
        if (current == NULL || strcmp(current, clip) != 0) {
            rr_anim_play(p->anim, clip);
        }
    }
    if (p->shadow_ray != NULL && p->shadow != NULL) {
        /* Cast from where the player is now, not from where it was a frame ago. */
        gd_force_raycast_update(p->shadow_ray);
        if (gd_is_colliding(p->shadow_ray)) {
            /* Just above the ground, so it does not flicker. */
            gd_set_position(p->shadow, gd_v3_add(gd_get_collision_point(p->shadow_ray), gd_v3(0.0f, 0.03f, 0.0f)));
            gd_show(p->shadow);
        } else {
            gd_hide(p->shadow);
        }
    }
    if (p->camera != NULL) {
        gd_set_position(p->camera, gd_v3_add(gd_get_position(self), p->camera_offset));
    }
}

/* Connected to the `area_entered` signal of the player's hitbox area. */
static void platform_player_3d_on_area(Node *self, PlatformPlayer3D *p, Node *area)
{
    if (area == NULL || !gd_get_visible(area)) {
        return; /* a coin that was collected before */
    }
    if (rr_node_has_tag(area, "coin")) {
        Node *anim = rr_node_child(area, NULL);
        while (anim != NULL && anim->type != RR_NODE_ANIMATION_PLAYER) {
            anim = rr_node_child(area, anim);
        }
        if (anim != NULL) {
            /* The coin's own "collect" clip shows it off and hides it at the end. That
             * clip being the current one also marks the coin as taken. */
            const char *current = rr_anim_current(anim);
            if (current != NULL && strcmp(current, "collect") == 0) {
                return;
            }
            rr_anim_play(anim, "collect");
        } else {
            gd_hide(area);
        }
        if (p->coin_burst != NULL) {
            /* One particle system serves all coins: put it where the coin is and fire it. */
            gd_set_position(p->coin_burst, gd_v3_add(gd_get_global_position(area), gd_v3(0.0f, 0.3f, 0.0f)));
            rr_particles_restart(p->coin_burst);
        }
        p->coins++;
        show_coins(p);
        if (p->coin_sound != NULL) {
            rr_audio_play(p->coin_sound);
        }
    } else if (rr_node_has_tag(area, "enemy")) {
        /* Coming down on it from above squashes it; any other touch hurts. */
        if (p->velocity.y < 0.0f && gd_get_global_position(self).y > gd_get_global_position(area).y + 0.25f) {
            if (p->coin_burst != NULL) {
                gd_set_position(p->coin_burst, gd_v3_add(gd_get_global_position(area), gd_v3(0.0f, 0.3f, 0.0f)));
                rr_particles_restart(p->coin_burst);
            }
            if (p->coin_sound != NULL) {
                rr_audio_play(p->coin_sound);
            }
            rr_queue_free(area);
            p->velocity.y = 0.7f * p->jump_speed; /* and bounces the player up */
            p->thrown     = true;
        } else {
            p->hit_hazard = true;
        }
    } else if (rr_node_has_tag(area, "checkpoint")) {
        /* From now on a fall leads back here. */
        p->start = gd_v3_add(gd_get_global_position(area), gd_v3(0.0f, 0.1f, 0.0f));
        pop(area, gd_v3(1.6f, 1.6f, 1.6f), RR_TRANS_BACK, 0.4f);
    } else if (rr_node_has_tag(area, "spring")) {
        /* Pressed flat, it throws the player up and swings back. */
        p->velocity.y = 1.7f * p->jump_speed;
        p->thrown     = true;
        pop(area, gd_v3(1.2f, 0.3f, 1.2f), RR_TRANS_ELASTIC, 0.6f);
    } else if (rr_node_has_tag(area, "hazard")) {
        p->hit_hazard = true;
    } else if (rr_node_has_tag(area, "goal")) {
        if (p->best <= 0.0f || p->time < p->best) {
            /* The times of the other levels stay as they are. */
            PlatformSave save;
            read_save(&save);
            save.best[p->level] = p->time;
            rr_save_write(SAVE_NAME, &save, sizeof(save));
        }
        rr_change_scene(p->menu_scene);
    }
}

COMPONENT_BEGIN(PlatformPlayer3D, "PlatformPlayer3D")
    EXPORT_FLOAT(run_speed)
    EXPORT_FLOAT(jump_speed)
    EXPORT_FLOAT(gravity)
    EXPORT_FLOAT(fall_limit)
    EXPORT_NODE(model)
    EXPORT_NODE(anim)
    EXPORT_NODE(camera)
    EXPORT_NODE(coin_label)
    EXPORT_NODE(coin_sound)
    EXPORT_NODE(coin_burst)
    EXPORT_NODE(shadow_ray)
    EXPORT_NODE(shadow)
    EXPORT_NODE(status_label)
    EXPORT_SCENE(menu_scene)
    EXPORT_INT(level)
    ON_READY(platform_player_3d_ready)
    ON_UPDATE(platform_player_3d_update)
    ON_SIGNAL_NODE("_on_hitbox_area_entered", platform_player_3d_on_area)
COMPONENT_END()

/* --- CrumblePlatform ---------------------------------------------------------------------
 * A StaticBody3D that gives way a moment after the player steps on it, falls, and is back
 * in its place a few seconds later. An Area3D child above its top reports the player
 * through `body_entered`; two Timer children time the fall and the return, and a tween
 * does the falling. Placeholder script: components/crumble_platform.gd. */

typedef struct {
    Node *fall_timer;   /* exported: Timer from the first step to the fall */
    Node *return_timer; /* exported: Timer from the fall to being back */
    float drop;         /* exported: how far it falls */

    GdVec3 home;
    bool   falling;
} CrumblePlatform;

static void crumble_platform_ready(Node *self, CrumblePlatform *c)
{
    c->home = gd_get_position(self);
}

static void crumble_platform_on_body(Node *self, CrumblePlatform *c, Node *body)
{
    /* The area also sees the platform itself, which is a body too. */
    if (body != NULL && body->type == RR_NODE_CHARACTER_BODY && !c->falling &&
        rr_timer_is_stopped(c->fall_timer)) {
        /* It sags a little first, as a warning. */
        const GdVec3 sag = gd_v3_sub(c->home, gd_v3(0.0f, 0.12f, 0.0f));
        rr_tween_property(self, RR_TWEEN_POSITION, &sag.x, 0.3f, 0.0f, RR_TRANS_BOUNCE, RR_EASE_OUT);
        rr_timer_start(c->fall_timer, 0.0f);
    }
}

static void crumble_platform_on_fall(Node *self, CrumblePlatform *c)
{
    const GdVec3 down = gd_v3_sub(c->home, gd_v3(0.0f, c->drop, 0.0f));
    c->falling = true;
    rr_tween_property(self, RR_TWEEN_POSITION, &down.x, 1.0f, 0.0f, RR_TRANS_QUAD, RR_EASE_IN);
    rr_timer_start(c->return_timer, 0.0f);
}

static void crumble_platform_on_return(Node *self, CrumblePlatform *c)
{
    rr_tween_kill(self);
    gd_set_position(self, c->home);
    c->falling = false;
}

COMPONENT_BEGIN(CrumblePlatform, "CrumblePlatform")
    EXPORT_NODE(fall_timer)
    EXPORT_NODE(return_timer)
    EXPORT_FLOAT(drop)
    ON_READY(crumble_platform_ready)
    ON_SIGNAL_NODE("_on_sense_body_entered", crumble_platform_on_body)
    ON_SIGNAL("_on_fall_timeout", crumble_platform_on_fall)
    ON_SIGNAL("_on_return_timeout", crumble_platform_on_return)
COMPONENT_END()
