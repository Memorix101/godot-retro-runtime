/* Component of the ball demo (scenes/ball_roll.tscn).
 * Placeholder script: components/ball_roller.gd.
 *
 * The ball is a RigidBody3D with a sphere shape. The runtime lets it fall, keeps it out
 * of the floors (StaticBody3D nodes with box shapes, flat, sloped or banked) and takes
 * the speed into a floor away, which is all it takes for a ball to run down a slope and
 * drop off an edge. This component adds the push of the stick, as if the floor were
 * leaned that way, and everything one sees: the camera behind the ball that swings round
 * to where the ball is going and leans with the stick, the turning of the ball's shell,
 * and the rider inside who walks as fast as the ball rolls.
 *
 * Coins, checkpoints and the goal are areas in the groups "coin", "checkpoint" and
 * "goal", reported by the `area_entered` signal of the ball's own hitbox area. A ball
 * that falls below `fall_limit` costs a life and starts again at the last checkpoint. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../core/gd_api.h"
#include "game_state.h"

typedef struct {
    float       push;         /* exported: metres per second the stick adds per second */
    float       max_speed;    /* exported: over the ground, metres per second */
    float       tilt_degrees; /* exported: how far the view leans with the stick */
    float       radius;       /* exported: of the ball, for the turning of the shell */
    float       fall_limit;   /* exported: below this height the ball starts again */
    Node       *shell;        /* exported: the mesh that is turned as the ball rolls */
    Node       *rider;        /* exported: turned to face the way the ball rolls */
    Node       *anim;         /* exported: AnimationPlayer with the clips idle and walk */
    Node       *camera;       /* exported */
    Node       *coin_label;   /* exported */
    Node       *coin_sound;   /* exported */
    Node       *coin_burst;   /* exported: particle system fired at every collected coin */
    Node       *shadow_ray;   /* exported: RayCast3D that points down from the ball */
    Node       *shadow;       /* exported: Sprite3D that is put on the floor below */
    Node       *status_label; /* exported: shows lives, time and best time */
    const char *menu_scene;   /* exported */

    int   act_left, act_right, act_up, act_down, act_cancel;
    GdVec3  start;             /* where the ball starts again */
    float   start_yaw;         /* and the view there */
    float   yaw;                 /* the way the camera looks, around Y; 0 is along -Z */
    float   distance, elevation; /* of the camera from the ball: metres, and radians above it */
    GdVec2  lean;                /* the stick, smoothed: x to the right and y forward, -1..1 */
    float   face;                /* the way the rider looks, around Y */
    GdBasis spin;                /* how the shell is turned */
    int   coins, coin_total;
    char  coin_text[24];
    int   lives;
    float time, best; /* seconds; best is 0 before the first finished run */
    float done;       /* seconds since the goal was reached, 0 before */
    char  status_text[64];
} BallRoller;

/* What is kept between runs of the program. */
typedef struct {
    uint32_t magic;
    float    best;
} BallSave;

#define SAVE_NAME  "RR_BALL"
#define SAVE_MAGIC 0x424C4C31u

static void show_coins(BallRoller *b)
{
    if (b->coin_label != NULL) {
        snprintf(b->coin_text, sizeof(b->coin_text), "COINS %d/%d", b->coins, b->coin_total);
        gd_set_text(b->coin_label, b->coin_text);
    }
}

static void show_status(BallRoller *b)
{
    if (b->status_label != NULL) {
        const int now = (int)(b->time * 10.0f), best = (int)(b->best * 10.0f);
        if (b->done > 0.0f) {
            snprintf(b->status_text, sizeof(b->status_text), "GOAL!  TIME %d.%d", now / 10, now % 10);
        } else if (best > 0) {
            snprintf(b->status_text, sizeof(b->status_text), "LIVES %d  TIME %d.%d  BEST %d.%d",
                     b->lives, now / 10, now % 10, best / 10, best % 10);
        } else {
            snprintf(b->status_text, sizeof(b->status_text), "LIVES %d  TIME %d.%d", b->lives,
                     now / 10, now % 10);
        }
        gd_set_text(b->status_label, b->status_text);
    }
}

static void ball_roller_ready(Node *self, BallRoller *b)
{
    GameState *game = game_state(self->scene);
    BallSave   save;
    Node      *n = NULL;

    b->act_left   = gd_input_action(self->scene, "move_left");
    b->act_right  = gd_input_action(self->scene, "move_right");
    b->act_up     = gd_input_action(self->scene, "move_up");
    b->act_down   = gd_input_action(self->scene, "move_down");
    b->act_cancel = gd_input_action(self->scene, "ui_cancel");
    b->start     = gd_get_position(self);
    b->distance  = 7.0f;
    b->elevation = 0.45f;
    if (b->camera != NULL) {
        /* Where the camera is in the scene says how far behind and above the ball it
         * stays. The two must have the same parent. */
        const GdVec3 d = gd_v3_sub(gd_get_position(b->camera), gd_get_position(self));
        b->distance  = gd_v3_length(d);
        b->elevation = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z));
        b->yaw       = atan2f(d.x, d.z);
    }
    b->start_yaw = b->yaw;
    b->face      = b->yaw + GD_PI;
    b->spin      = gd_basis_identity();
    while ((n = gd_next_node_in_group(self->scene, "coin", n)) != NULL) {
        b->coin_total++;
    }
    b->lives = game != NULL && game->start_lives > 0 ? game->start_lives : 3;
    if (gd_save_read(SAVE_NAME, &save, sizeof(save)) && save.magic == SAVE_MAGIC) {
        b->best = save.best;
    }
    show_coins(b);
    show_status(b);
}

/* Turns the shell by `angle` around `axis` (unit length) and writes it to the node. */
static void roll_shell(BallRoller *b, GdVec3 axis, float angle)
{
    /* Many small turns add up their rounding: make the axes square again. */
    b->spin = gd_basis_orthonormalized(gd_basis_rotated(b->spin, axis, angle));
    if (b->shell != NULL) {
        gd_set_basis(b->shell, b->spin);
    }
}

static void place_camera(BallRoller *b, GdVec3 pos)
{
    const float tilt = gd_deg_to_rad(b->tilt_degrees);
    /* Pushing forward leans the floor away from the viewer, which shows more of its top:
     * the camera goes up. Pushing sideways leans the picture that way. */
    const float  elevation = b->elevation + tilt * b->lean.y, roll = tilt * b->lean.x;
    const GdVec3 forward = gd_v3(-sinf(b->yaw), 0.0f, -cosf(b->yaw));
    const GdVec3 target = gd_v3(pos.x, pos.y + 0.6f, pos.z);
    const GdVec3 eye = gd_v3_add(gd_v3_sub(pos, gd_v3_scale(forward, cosf(elevation) * b->distance)),
                                 gd_v3_scale(GD_V3_UP, sinf(elevation) * b->distance));

    if (b->camera == NULL) {
        return;
    }
    /* A camera looks along its -Z; the lean turns it around that axis. */
    gd_set_transform(b->camera, gd_xform(gd_basis_mul(gd_basis_looking_at(gd_v3_sub(target, eye), GD_V3_UP, false),
                                                      gd_basis_from_axis_angle(GD_V3_BACK, roll)),
                                         eye));
}

static void ball_roller_update(Node *self, BallRoller *b, float dt)
{
    GdVec3 pos = gd_get_position(self);
    GdVec3 v, forward, right;
    GdVec2 stick;
    float  speed, blend;

    if (gd_input_is_action_just_pressed(b->act_cancel)) {
        gd_change_scene(b->menu_scene);
        return;
    }
    v = gd_get_linear_velocity(self);
    if (pos.y < b->fall_limit) {
        /* Fallen off: back to the last checkpoint with one life less. */
        if (--b->lives <= 0) {
            gd_change_scene(b->menu_scene);
            return;
        }
        pos = b->start;
        gd_set_position(self, pos);
        v       = GD_V3_ZERO;
        b->yaw  = b->start_yaw;
        b->lean = GD_V2_ZERO;
    }

    /* x to the right, y forward. */
    stick = gd_input_get_vector(b->act_left, b->act_right, b->act_down, b->act_up);
    if (b->done > 0.0f) {
        /* At the goal the ball comes to rest by itself, and a moment later the level ends. */
        const float keep = gd_maxf(1.0f - 6.0f * dt, 0.0f);
        stick = GD_V2_ZERO;
        v.x *= keep;
        v.z *= keep;
        b->done += dt;
        if (b->done > 2.5f) {
            gd_change_scene(b->menu_scene);
            return;
        }
    } else {
        b->time += dt;
    }
    show_status(b);

    /* The stick pushes along the view: up is away from the camera. */
    forward = gd_v3(-sinf(b->yaw), 0.0f, -cosf(b->yaw));
    right   = gd_v3(cosf(b->yaw), 0.0f, -sinf(b->yaw));
    v.x += (right.x * stick.x + forward.x * stick.y) * b->push * dt;
    v.z += (right.z * stick.x + forward.z * stick.y) * b->push * dt;
    speed = sqrtf(v.x * v.x + v.z * v.z);
    if (speed > b->max_speed && speed > 0.0f) {
        v.x *= b->max_speed / speed;
        v.z *= b->max_speed / speed;
        speed = b->max_speed;
    }
    gd_set_linear_velocity(self, v);

    blend   = gd_minf(6.0f * dt, 1.0f);
    b->lean = gd_v2_lerp(b->lean, stick, blend);

    if (speed > 0.05f) {
        /* A ball that rolls turns around the axis across its way. */
        roll_shell(b, gd_v3(v.z / speed, 0.0f, -v.x / speed), speed * dt / (b->radius > 0.01f ? b->radius : 0.5f));
    }
    if (speed > 1.0f) {
        /* The camera swings round to look where the ball is going: fast when the ball is,
         * and not at all for a ball that comes straight back at it, so that pulling the
         * stick back brakes without turning the view round. */
        const float along = (v.x * forward.x + v.z * forward.z) / speed;
        const float rate = 2.5f * (speed < 6.0f ? speed / 6.0f : 1.0f) * 0.5f * (1.0f + along) * dt;
        b->yaw = gd_lerp_angle(b->yaw, atan2f(-v.x, -v.z), gd_minf(rate, 1.0f));
    }
    place_camera(b, pos);

    if (b->rider != NULL) {
        if (speed > 0.5f) {
            b->face = gd_lerp_angle(b->face, atan2f(v.x, v.z), blend); /* the model looks along +Z */
        }
        gd_set_basis(b->rider, gd_basis_from_axis_angle(GD_V3_UP, b->face));
    }
    if (b->anim != NULL) {
        /* The rider keeps up with the ball: the faster it rolls, the faster the walk. */
        const char *clip = speed > 0.6f ? "walk" : "idle";
        const char *current = gd_anim_get_current_animation(b->anim);
        if (current == NULL || strcmp(current, clip) != 0) {
            gd_anim_play(b->anim, clip);
        }
        gd_anim_set_speed_scale(b->anim, speed > 0.6f ? gd_clampf(speed / 3.0f, 0.6f, 4.0f) : 1.0f);
    }
    if (b->shadow_ray != NULL && b->shadow != NULL) {
        gd_force_raycast_update(b->shadow_ray);
        if (gd_is_colliding(b->shadow_ray)) {
            /* Just above the floor, so it does not flicker. */
            gd_set_position(b->shadow, gd_v3_add(gd_get_collision_point(b->shadow_ray), gd_v3(0.0f, 0.03f, 0.0f)));
            gd_show(b->shadow);
        } else {
            gd_hide(b->shadow);
        }
    }
}

/* Connected to the `area_entered` signal of the ball's hitbox area. */
static void ball_roller_on_area(Node *self, BallRoller *b, Node *area)
{
    if (area == NULL || !gd_get_visible(area)) {
        return;
    }
    if (gd_is_in_group(area, "coin")) {
        Node *anim = gd_next_child(area, NULL);
        while (anim != NULL && anim->type != RR_NODE_ANIMATION_PLAYER) {
            anim = gd_next_child(area, anim);
        }
        if (anim != NULL) {
            /* The coin's own "collect" clip shows it off and hides it at the end. That
             * clip being the current one also marks the coin as taken. */
            const char *current = gd_anim_get_current_animation(anim);
            if (current != NULL && strcmp(current, "collect") == 0) {
                return;
            }
            gd_anim_play(anim, "collect");
        } else {
            gd_hide(area);
        }
        if (b->coin_burst != NULL) {
            gd_set_position(b->coin_burst, gd_v3_add(gd_get_global_position(area), gd_v3(0.0f, 0.3f, 0.0f)));
            gd_restart(b->coin_burst);
        }
        b->coins++;
        show_coins(b);
        if (b->coin_sound != NULL) {
            gd_play(b->coin_sound);
        }
    } else if (gd_is_in_group(area, "checkpoint")) {
        /* From now on a fall leads back here, looking the way the ball came through. */
        b->start     = gd_v3_add(gd_get_global_position(area), gd_v3(0.0f, b->radius + 0.1f, 0.0f));
        b->start_yaw = b->yaw;
    } else if (gd_is_in_group(area, "goal") && b->done <= 0.0f) {
        if (b->best <= 0.0f || b->time < b->best) {
            const BallSave save = { SAVE_MAGIC, b->time };
            gd_save_write(SAVE_NAME, &save, sizeof(save));
        }
        b->done = 0.001f;
        gd_input_start_joy_vibration(0.4f, 0.8f, 0.3f);
    }
    (void)self;
}

COMPONENT_BEGIN(BallRoller, "BallRoller")
    EXPORT_FLOAT(push)
    EXPORT_FLOAT(max_speed)
    EXPORT_FLOAT(tilt_degrees)
    EXPORT_FLOAT(radius)
    EXPORT_FLOAT(fall_limit)
    EXPORT_NODE(shell)
    EXPORT_NODE(rider)
    EXPORT_NODE(anim)
    EXPORT_NODE(camera)
    EXPORT_NODE(coin_label)
    EXPORT_NODE(coin_sound)
    EXPORT_NODE(coin_burst)
    EXPORT_NODE(shadow_ray)
    EXPORT_NODE(shadow)
    EXPORT_NODE(status_label)
    EXPORT_SCENE(menu_scene)
    ON_READY(ball_roller_ready)
    ON_UPDATE(ball_roller_update)
    ON_SIGNAL_NODE("_on_hitbox_area_entered", ball_roller_on_area)
COMPONENT_END()
