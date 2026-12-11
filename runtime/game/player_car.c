/* PlayerCar: a drivable car with a follow camera and a speed display. The run ends when
 * the car's hitbox enters the finish area. Placeholder script: components/player_car.gd. */
#include <stdio.h>

#include "../core/gd_api.h"

typedef struct {
    float       max_speed;        /* exported */
    float       acceleration;     /* exported */
    float       steer_speed;      /* exported */
    float       track_half_width; /* exported */
    Node       *camera;           /* exported */
    Node       *speed_label;      /* exported */
    const char *menu_scene;       /* exported */

    int    act_accelerate, act_brake, act_left, act_right;
    float  speed;
    float  start_x;
    GdVec3 camera_offset;
    char   speed_text[16];
} PlayerCar;

/* Share of the acceleration that slows the car down when no pedal is pressed. */
#define COASTING_DRAG 0.3f

/* The car and its camera are moved through their local transforms, so the camera offset
 * is only right while both have the same parent. */
static void player_car_ready(Node *self, PlayerCar *car)
{
    car->act_accelerate = gd_input_action(self->scene, "accelerate");
    car->act_brake      = gd_input_action(self->scene, "brake");
    car->act_left       = gd_input_action(self->scene, "steer_left");
    car->act_right      = gd_input_action(self->scene, "steer_right");
    car->start_x        = gd_get_position(self).x;
    if (car->camera != NULL) {
        car->camera_offset = gd_v3_sub(gd_get_position(car->camera), gd_get_position(self));
    }
}

static void player_car_update(Node *self, PlayerCar *car, float dt)
{
    const float pedal = gd_input_get_action_strength(car->act_accelerate) - gd_input_get_action_strength(car->act_brake);
    const float steer = gd_input_get_action_strength(car->act_right) - gd_input_get_action_strength(car->act_left);
    GdVec3      position;

    car->speed += (pedal != 0.0f ? pedal : -COASTING_DRAG) * car->acceleration * dt;
    car->speed = gd_clampf(car->speed, 0.0f, car->max_speed);

    /* Forward is the node's local -Z axis; steering slides the car sideways, more the
     * faster it goes. */
    position = gd_v3_sub(gd_get_position(self), gd_v3_scale(gd_v3_scale(gd_get_basis(self).z, car->speed), dt));
    position.x = gd_clampf(position.x + steer * car->steer_speed * (car->speed / car->max_speed) * dt,
                           car->start_x - car->track_half_width, car->start_x + car->track_half_width);
    gd_set_position(self, position);

    if (car->camera != NULL) {
        gd_set_position(car->camera, gd_v3_add(position, car->camera_offset));
    }
    if (car->speed_label != NULL) {
        snprintf(car->speed_text, sizeof(car->speed_text), "%d km/h", (int)(car->speed * 3.6f));
        gd_set_text(car->speed_label, car->speed_text);
    }
}

/* Connected to the finish area's `area_entered`. Other areas may cross the finish too,
 * so only the car's own hitbox (group "player") ends the run. */
static void player_car_on_finish(Node *self, PlayerCar *car, Node *area)
{
    (void)self;
    if (area != NULL && gd_is_in_group(area, "player")) {
        gd_change_scene(car->menu_scene);
    }
}

COMPONENT_BEGIN(PlayerCar, "PlayerCar")
    EXPORT_FLOAT(max_speed)
    EXPORT_FLOAT(acceleration)
    EXPORT_FLOAT(steer_speed)
    EXPORT_FLOAT(track_half_width)
    EXPORT_NODE(camera)
    EXPORT_NODE(speed_label)
    EXPORT_SCENE(menu_scene)
    ON_READY(player_car_ready)
    ON_UPDATE(player_car_update)
    ON_SIGNAL_NODE("_on_finish_area_entered", player_car_on_finish)
COMPONENT_END()
