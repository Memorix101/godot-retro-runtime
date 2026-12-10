/* Components of the Starter Kit Racing demo (scenes/starter_racing.tscn).
 * Placeholder scripts: components/starter_vehicle.gd and components/starter_view.gd.
 *
 * After Kenney's Starter Kit Racing (https://github.com/KenneyNL/Starter-Kit-Racing, MIT
 * licence, see assets/kenney/starter-kit-racing/License.txt): its scripts vehicle.gd and
 * view.gd, rewritten in C. The scenes are the kit's, with GPUParticles3D swapped for
 * CPUParticles3D and the input actions of this project.
 *
 * StarterVehicle: the car is a RigidBody3D sphere with a rough physics material. The gas
 * spins the sphere around the car's X axis, and the grip of the ground makes it roll.
 * The model is not part of the physics: it is put where the sphere is every frame, turned
 * by the steering, laid onto the ground that a RayCast3D finds below it, and its body
 * leans and tilts with the steering and the change of speed. Smoke and the skid sound
 * come when the speed of the model and that of the sphere differ (a slide), the engine
 * sound follows the speed, and a knock is heard when the sphere meets a body.
 *
 * StarterView: a rig that eases after the car, with a camera that backs off the faster
 * the car goes. */
#include <math.h>
#include <stdio.h>

#include "../core/gd_api.h"

typedef struct {
    Node *sphere, *ground, *container;                  /* exported */
    Node *vehicle_body, *wheel_fl, *wheel_fr, *wheel_bl; /* exported, optional */
    Node *wheel_br, *trail_left, *trail_right;           /* exported, optional */
    Node *screech_sound, *engine_sound, *impact_sound;   /* exported, optional */

    int    act_gas, act_brake, act_left, act_right;
    float  input_x, input_z; /* steering and gas as the kit's `input.x` and `input.z` */
    float  acceleration, angular_speed, linear_speed;
    bool   colliding;
    GdVec3 linear_velocity, prev_position; /* of the model, in the car's space */
    float  calculated_lean;
    float  body_rot_x, body_rot_z;  /* the body's rotation, Euler angles as in Godot */
    float  wheel_spin, front_steer; /* the wheels' rotation around X, the front's around Y */
} StarterVehicle;

/* --- StarterVehicle --------------------------------------------------------------------- */

static void starter_vehicle_ready(Node *self, StarterVehicle *v)
{
    v->act_gas   = rr_action(self->scene, "accelerate");
    v->act_brake = rr_action(self->scene, "brake");
    v->act_left  = rr_action(self->scene, "steer_left");
    v->act_right = rr_action(self->scene, "steer_right");
    if (v->container != NULL) {
        v->prev_position = gd_get_position(v->container);
    }
}

/* The kit's handle_input: the stick and the gas count while the car is on the ground,
 * and the sphere is spun around the car's X axis as fast as the car is to go. */
static void handle_input(Node *self, StarterVehicle *v, float dt)
{
    GdVec3 spin, axis;

    if (rr_raycast_is_colliding(v->ground)) {
        v->input_x = rr_action_strength(v->act_right) - rr_action_strength(v->act_left);
        v->input_z = rr_action_strength(v->act_gas) - rr_action_strength(v->act_brake);
    }
    /* The container's X axis in the world: the car's basis, then its own. */
    axis = gd_basis_xform(gd_get_global_basis(self), gd_get_basis(v->container).x);
    spin = gd_get_angular_velocity(v->sphere);
    spin = gd_v3_add(spin, gd_v3_scale(gd_v3_scale(axis, v->linear_speed * 100.0f), dt));
    gd_set_angular_velocity(v->sphere, spin);
}

/* The kit's align_with_y, then interpolate_with(.., 0.2): the model is laid a fifth of the
 * way onto the ground every frame. Done in the car's own space. */
static void lay_on_ground(Node *self, StarterVehicle *v, GdVec3 world_normal)
{
    const GdBasis from = gd_get_basis(v->container);
    const GdVec3  n = gd_v3_normalized(gd_basis_xform(gd_basis_inverse(gd_get_global_basis(self)), world_normal));
    GdBasis       to = from;

    /* basis.y = n; basis.x = -basis.z.cross(n); orthonormalized */
    to.y = n;
    to.x = gd_v3_neg(gd_v3_cross(to.z, n));
    to   = gd_basis_orthonormalized(to);
    gd_set_basis(v->container, gd_basis_orthonormalized(gd_basis_slerp(from, to, 0.2f)));
}

static void effect_engine(StarterVehicle *v, float dt)
{
    const float speed = gd_clampf(fabsf(v->linear_speed), 0.0f, 1.0f);
    const float throttle = gd_clampf(fabsf(v->input_z), 0.0f, 1.0f);
    float       volume, pitch;

    if (v->engine_sound == NULL) {
        return;
    }
    volume = gd_remap(speed + throttle * 0.5f, 0.0f, 1.5f, -15.0f, -5.0f);
    rr_audio_set_volume_db(v->engine_sound, gd_lerpf(rr_audio_get_volume_db(v->engine_sound), volume, dt * 5.0f));
    pitch = gd_remap(speed, 0.0f, 1.0f, 0.5f, 3.0f) + (throttle > 0.1f ? 0.2f : 0.0f);
    rr_audio_set_pitch_scale(v->engine_sound, gd_lerpf(rr_audio_get_pitch_scale(v->engine_sound), pitch, dt * 2.0f));
}

static void effect_body(StarterVehicle *v, float dt)
{
    v->calculated_lean = gd_lerp_angle(v->calculated_lean, -v->input_x / 5.0f * v->linear_speed, dt * 5.0f);
    if (v->vehicle_body == NULL) {
        return;
    }
    v->body_rot_x = gd_lerp_angle(v->body_rot_x, -(v->linear_speed - v->acceleration) / 6.0f, dt * 10.0f);
    v->body_rot_z = v->calculated_lean;
    gd_set_basis(v->vehicle_body, gd_basis_from_euler(gd_v3(v->body_rot_x, 0.0f, v->body_rot_z)));
    gd_set_position(v->vehicle_body, gd_v3_lerp(gd_get_position(v->vehicle_body), gd_v3(0.0f, 0.2f, 0.0f), dt * 5.0f));
}

static void effect_wheels(StarterVehicle *v, float dt)
{
    Node *const wheels[4] = { v->wheel_fl, v->wheel_fr, v->wheel_bl, v->wheel_br };
    int         i;

    /* Turned by the acceleration every frame, and the front ones steered. */
    v->wheel_spin  = fmodf(v->wheel_spin + v->acceleration, GD_TAU);
    v->front_steer = gd_lerp_angle(v->front_steer, -v->input_x / 1.5f, dt * 10.0f);
    for (i = 0; i < 4; i++) {
        if (wheels[i] != NULL) {
            gd_set_basis(wheels[i], gd_basis_from_euler(gd_v3(v->wheel_spin, i < 2 ? v->front_steer : 0.0f, 0.0f)));
        }
    }
}

static void effect_trails(StarterVehicle *v, float dt)
{
    const float drift = fabsf(v->linear_speed - v->acceleration) + fabsf(v->calculated_lean) * 2.0f;
    const bool  emit = drift > 0.25f;
    float       volume = -80.0f;

    if (v->trail_left != NULL) {
        rr_particles_set_emitting(v->trail_left, emit);
    }
    if (v->trail_right != NULL) {
        rr_particles_set_emitting(v->trail_right, emit);
    }
    if (v->screech_sound == NULL) {
        return;
    }
    if (emit) {
        volume = gd_remap(gd_clampf(drift, 0.25f, 2.0f), 0.25f, 2.0f, -10.0f, 0.0f);
    }
    rr_audio_set_pitch_scale(v->screech_sound, gd_lerpf(rr_audio_get_pitch_scale(v->screech_sound),
                                                        gd_clampf(fabsf(v->linear_speed), 1.0f, 3.0f), 0.1f));
    rr_audio_set_volume_db(v->screech_sound, gd_lerpf(rr_audio_get_volume_db(v->screech_sound), volume, 10.0f * dt));
}

static void starter_vehicle_update(Node *self, StarterVehicle *v, float dt)
{
    float  direction, grip, target, target_speed;
    GdVec3 sphere_position, position;

    if (v->sphere == NULL || v->ground == NULL || v->container == NULL || dt <= 0.0f) {
        return;
    }
    handle_input(self, v, dt);

    direction = gd_signf(v->linear_speed);
    if (direction == 0.0f) {
        direction = fabsf(v->input_z) > 0.1f ? gd_signf(v->input_z) : 1.0f;
    }
    grip             = gd_clampf(fabsf(v->linear_speed), 0.2f, 1.0f);
    target           = -v->input_x * grip * 4.0f * direction;
    v->angular_speed = gd_lerpf(v->angular_speed, target, dt * 4.0f);
    gd_rotate_y(v->container, v->angular_speed * dt);

    /* On the ground: land with a bounce of the body, and lie down the way the ground does,
     * unless it is steeper than 60 degrees against the car. */
    if (rr_raycast_is_colliding(v->ground)) {
        GdVec3 normal, up;
        if (!v->colliding) {
            if (v->vehicle_body != NULL) {
                gd_set_position(v->vehicle_body, gd_v3(0.0f, 0.1f, 0.0f));
            }
            v->input_z = 0.0f;
        }
        normal = gd_get_collision_normal(v->ground);
        up     = gd_v3_normalized(gd_basis_xform(gd_get_global_basis(self), gd_get_basis(v->container).y));
        if (gd_v3_dot(normal, up) > 0.5f) {
            lay_on_ground(self, v, normal);
        }
    }
    v->colliding = rr_raycast_is_colliding(v->ground);

    target_speed = v->input_z;
    if (target_speed < 0.0f && v->linear_speed > 0.01f) {
        v->linear_speed = gd_lerpf(v->linear_speed, 0.0f, dt * 8.0f); /* braking */
    } else if (target_speed < 0.0f) {
        v->linear_speed = gd_lerpf(v->linear_speed, target_speed / 2.0f, dt * 2.0f); /* reverse */
    } else {
        v->linear_speed = gd_lerpf(v->linear_speed, target_speed, dt * 6.0f);
    }
    v->acceleration = gd_lerpf(
        v->acceleration,
        v->linear_speed + fabsf(gd_v3_length(gd_get_angular_velocity(v->sphere)) * v->linear_speed) / 100.0f, dt);

    /* The model and the ray follow the sphere. */
    sphere_position = gd_get_position(v->sphere);
    position        = gd_v3_sub(sphere_position, gd_v3(0.0f, 0.65f, 0.0f));
    gd_set_position(v->container, position);
    gd_set_position(v->ground, sphere_position);
    v->linear_velocity = gd_v3_divf(gd_v3_sub(position, v->prev_position), dt);
    v->prev_position   = position;

    effect_engine(v, dt);
    effect_body(v, dt);
    effect_wheels(v, dt);
    effect_trails(v, dt);
}

/* A knock when the sphere meets a body, the louder the faster the car went along its
 * nose. */
static void starter_vehicle_on_sphere(Node *self, StarterVehicle *v, Node *body)
{
    float speed;

    (void)self;
    (void)body;
    if (v->vehicle_body == NULL || v->impact_sound == NULL || rr_audio_is_playing(v->impact_sound)) {
        return;
    }
    speed = fabsf(gd_v3_dot(v->linear_velocity, gd_v3_normalized(gd_get_global_basis(v->vehicle_body).z)));
    rr_audio_set_volume_db(v->impact_sound, gd_clampf(gd_remap(speed, 0.0f, 6.0f, -20.0f, 0.0f), -20.0f, 0.0f));
    rr_audio_play(v->impact_sound);
}

COMPONENT_BEGIN(StarterVehicle, "StarterVehicle")
    EXPORT_NODE(sphere)
    EXPORT_NODE(ground)
    EXPORT_NODE(container)
    EXPORT_NODE(vehicle_body)
    EXPORT_NODE(wheel_fl)
    EXPORT_NODE(wheel_fr)
    EXPORT_NODE(wheel_bl)
    EXPORT_NODE(wheel_br)
    EXPORT_NODE(trail_left)
    EXPORT_NODE(trail_right)
    EXPORT_NODE(screech_sound)
    EXPORT_NODE(engine_sound)
    EXPORT_NODE(impact_sound)
    ON_READY(starter_vehicle_ready)
    ON_UPDATE(starter_vehicle_update)
    ON_SIGNAL_NODE("_on_sphere_body_entered", starter_vehicle_on_sphere)
COMPONENT_END()

/* --- StarterView ------------------------------------------------------------------------ */

typedef struct {
    Node       *target, *camera; /* exported */
    const char *menu_scene;      /* exported */

    int act_leave;
} StarterView;

static void starter_view_ready(Node *self, StarterView *w)
{
    w->act_leave = rr_action(self->scene, "leave");
}

static void starter_view_update(Node *self, StarterView *w, float dt)
{
    const StarterVehicle *car;
    float                 speed;
    GdVec3                position;

    if (rr_action_pressed(w->act_leave) && w->menu_scene != NULL && w->menu_scene[0] != '\0') {
        rr_change_scene(w->menu_scene);
        return;
    }
    car = w->target != NULL ? (const StarterVehicle *)rr_node_component(w->target, "StarterVehicle") : NULL;
    if (car == NULL || car->container == NULL) {
        return;
    }
    /* Eases towards the model; the rig stands in the scene's root, as in the kit. */
    gd_set_position(self, gd_v3_lerp(gd_get_position(self), gd_get_global_position(car->container), dt * 4.0f));
    if (w->camera != NULL) {
        speed      = gd_clampf(fabsf(car->linear_speed), 0.0f, 1.0f);
        position   = gd_get_position(w->camera);
        position.z = gd_lerpf(position.z, gd_remap(speed, 0.0f, 1.0f, 10.0f, 20.0f), dt * 0.5f);
        gd_set_position(w->camera, position);
    }
}

COMPONENT_BEGIN(StarterView, "StarterView")
    EXPORT_NODE(target)
    EXPORT_NODE(camera)
    EXPORT_SCENE(menu_scene)
    ON_READY(starter_view_ready)
    ON_UPDATE(starter_view_update)
COMPONENT_END()
