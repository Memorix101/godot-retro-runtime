/* Components of the 2D test scene (scenes/sprites_2d.tscn).
 * Placeholder scripts: components/ship_2d.gd, bullet_2d.gd and spinner_2d.gd. */
#include <math.h>

#include "../core/gd_api.h"
#include "../core/rr_platform.h"

/* --- Ship2D: moves left and right, and fires bullets at the targets ------------------ */

typedef struct {
    float                speed;            /* exported, pixels per second */
    const RRPackedScene *bullet_scene;     /* exported: what the fire button makes */
    int32_t              bullet_scene_max; /* exported: how many of them exist at most */
    const char          *menu_scene;       /* exported */

    int act_left, act_right, act_fire, act_cancel;
} Ship2D;

#define SCREEN_MARGIN 40.0f

static void ship_2d_ready(Node *self, Ship2D *ship)
{
    ship->act_left   = gd_input_action(self->scene, "steer_left");
    ship->act_right  = gd_input_action(self->scene, "steer_right");
    ship->act_fire   = gd_input_action(self->scene, "jump");
    ship->act_cancel = gd_input_action(self->scene, "ui_cancel");
}

static void ship_2d_update(Node *self, Ship2D *ship, float dt)
{
    const float steer = gd_input_get_axis(ship->act_left, ship->act_right);
    GdVec2      position = gd_get_position_2d(self);

    position.x = gd_clampf(position.x + steer * ship->speed * dt, SCREEN_MARGIN, (float)RR_SCREEN_WIDTH - SCREEN_MARGIN);
    gd_set_position_2d(self, position);

    if (gd_input_is_action_just_pressed(ship->act_fire)) {
        /* NULL if all bullets are in the air. */
        Node *bullet = gd_instantiate(ship->bullet_scene);
        if (bullet != NULL) {
            gd_set_position_2d(bullet, gd_v2(position.x, position.y - 30.0f));
        }
    }

    /* Back to the menu on cancel, or when the last target is gone. */
    if (gd_input_is_action_just_pressed(ship->act_cancel) ||
        gd_get_first_node_in_group(self, "target") == NULL) {
        gd_change_scene(ship->menu_scene);
    }
}

COMPONENT_BEGIN(Ship2D, "Ship2D")
    EXPORT_FLOAT(speed)
    EXPORT_PACKED_SCENE(bullet_scene)
    EXPORT_INT(bullet_scene_max)
    EXPORT_SCENE(menu_scene)
    ON_READY(ship_2d_ready)
    ON_UPDATE(ship_2d_update)
COMPONENT_END()

/* --- Bullet2D: flies up, removes the target it hits and itself ----------------------- */

typedef struct {
    float speed; /* exported, pixels per second */
} Bullet2D;

static void bullet_2d_update(Node *self, Bullet2D *bullet, float dt)
{
    gd_translate_2d(self, gd_v2(0.0f, -bullet->speed * dt));
    if (gd_get_position_2d(self).y < -20.0f) {
        gd_queue_free(self);
    }
}

static void bullet_2d_on_area_entered(Node *self, Bullet2D *bullet, Node *other)
{
    (void)bullet;
    if (gd_is_in_group(other, "target")) {
        gd_queue_free(other);
        gd_queue_free(self);
    }
}

COMPONENT_BEGIN(Bullet2D, "Bullet2D")
    EXPORT_FLOAT(speed)
    ON_UPDATE(bullet_2d_update)
    ON_SIGNAL_NODE("_on_area_entered", bullet_2d_on_area_entered)
COMPONENT_END()

/* --- Spinner2D: rotates its node, and with it all child sprites --------------------- */

typedef struct {
    float degrees_per_second; /* exported */
} Spinner2D;

static void spinner_2d_update(Node *self, Spinner2D *spinner, float dt)
{
    gd_rotate_2d(self, gd_deg_to_rad(spinner->degrees_per_second) * dt);
}

COMPONENT_BEGIN(Spinner2D, "Spinner2D")
    EXPORT_FLOAT(degrees_per_second)
    ON_UPDATE(spinner_2d_update)
COMPONENT_END()
