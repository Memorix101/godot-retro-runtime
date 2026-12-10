/* Component of the self-checking test scene (scenes/features.tscn).
 * Placeholder script: components/tests/feature_test.gd.
 *
 * It changes a few things in its first frame, looks at what the nodes report two frames
 * later, prints "features: ok" or one line per failed check, and quits. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../core/rr_internal.h" /* rr_audio_mix: what a player sounds like, which only a test asks */
#include "../core/gd_api.h"
#include "../core/rr_platform.h" /* the size of the screen */
#include "game_state.h"

/* A custom resource: components/tests/test_stats.gd. */
typedef struct TestStats TestStats;
struct TestStats {
    float            power; /* exported */
    int32_t          gears; /* exported */
    const TestStats *next;  /* exported */
};

RESOURCE_BEGIN(TestStats)
    EXPORT_FLOAT(power)
    EXPORT_INT(gears)
    EXPORT_RESOURCE(next, TestStats)
RESOURCE_END()

typedef struct {
    Node *ray_down, *ray_miss, *ray_2d;             /* exported */
    Node *track, *follower, *follower_loop, *follower_2d; /* exported */
    Node *bar;                                      /* exported */
    Node *speaker, *speaker_2d, *beep, *music; /* exported */
    Node *mover, *tween_target;                /* exported */
    Node *greeting;                            /* exported: a label with a key as its text */
    const TestStats *stats;      /* exported */
    const char      *self_scene; /* exported: this scene, to load it a second time */

    int  frame, failed;
    bool beep_finished, anim_finished;
    int  anim_marks;
    int  body_hits;
    Node *walker, *ball; /* found by their groups */
    float walker_fall, walker_start_x;
    bool  ball_bounced, ball_sank;
    Node *last_body;
    float since; /* seconds the tweens have been running */

    /* Started from the menu, the scene stays and shows what the checks found. */
    Node  *result; /* the label for the report, found by its group */
    bool   done;
    int    act_cancel;
    size_t report_length;
    char   report[480];
} FeatureTest;

static void report(FeatureTest *test, const char *line)
{
    const int written = snprintf(test->report + test->report_length,
                                 sizeof(test->report) - test->report_length, "%s\n", line);
    if (written > 0 && test->report_length + (size_t)written < sizeof(test->report)) {
        test->report_length += (size_t)written;
    }
}

static void check(FeatureTest *test, bool ok, const char *what)
{
    if (!ok) {
        printf("features: FAIL %s\n", what);
        report(test, what);
        test->failed++;
    }
}

static bool near(float a, float b)
{
    return fabsf(a - b) < 0.01f;
}

static void feature_test_update(Node *self, FeatureTest *test, float dt)
{
    GdVec3 v;
    float  volume, pan;
    Node  *hit;
    GameState *game = game_state(self->scene);
    uint32_t   block[2] = { 0x52455452u, 77u }, back[2] = { 0u, 0u };

    if (test->done) {
        /* The checks are over: something to look at, until the player leaves. */
        test->follower_loop->value += 2.0f * dt;
        if (rr_action_pressed(test->act_cancel)) {
            game->from_menu = false;
            rr_change_scene("main_menu");
        }
        return;
    }
    test->frame++;
    /* A capsule walks up a ramp that is turned by 30 degrees; a ball falls on a pad. */
    if (test->frame == 1) {
        test->result     = rr_scene_find_tagged(self->scene, "result", NULL);
        test->act_cancel = rr_action(self->scene, "ui_cancel");
        test->walker         = rr_scene_find_tagged(self->scene, "walker", NULL);
        test->ball           = rr_scene_find_tagged(self->scene, "ball", NULL);
        test->walker_start_x = gd_get_position(test->walker).x;
    }
    {
        GdVec3 walk = gd_v3(2.0f, test->walker_fall - 9.8f * dt, 0.0f);
        gd_move_and_slide(test->walker, &walk, dt);
        test->walker_fall = walk.y;
        if (gd_get_linear_velocity(test->ball).y > 0.5f) {
            test->ball_bounced = true;
        }
        if (gd_get_position(test->ball).y < 0.95f) {
            test->ball_sank = true; /* the pad's top is at 0.5, the ball's radius is 0.5 */
        }
    }
    if (test->frame == 1) {
        test->follower->value      = 25.0f; /* past the end of a path that does not loop */
        test->follower_loop->value = 12.0f; /* once around a path of length 10 */
        test->bar->value           = 75.0f;
        {
            const GdVec3 to = gd_v3(4.0f, 0.0f, 0.0f);
            const float  full = 100.0f;
            rr_tween_property(test->tween_target, RR_TWEEN_POSITION, &to.x, 0.25f, 0.0f,
                              RR_TRANS_QUAD, RR_EASE_OUT);
            rr_tween_property(test->bar, RR_TWEEN_VALUE, &full, 0.2f, 0.1f, RR_TRANS_LINEAR,
                              RR_EASE_IN);
        }
        test->since = dt; /* the tweens are advanced by this frame time right after */
        return;
    }
    if (test->frame == 5 || test->frame == 8) {
        /* Where the tweens must be after the time that has passed: a quadratic ease-out
         * over 0.25 s, and a linear one over 0.2 s that waited 0.1 s first. */
        const float t = test->since < 0.25f ? test->since / 0.25f : 1.0f;
        const float late = test->since - 0.1f;
        const float u = late < 0.0f ? 0.0f : (late < 0.2f ? late / 0.2f : 1.0f);
        check(test, near(gd_get_position(test->tween_target).x, 4.0f * (1.0f - (1.0f - t) * (1.0f - t))),
              "tween on its way");
        check(test, near(test->bar->value, 75.0f + 25.0f * u), "tween with a delay");
    }
    test->since += dt;
    if (test->frame != 40) {
        return;
    }

    /* RayCast3D */
    check(test, gd_is_colliding(test->ray_down), "RayDown is colliding");
    hit = gd_get_collider(test->ray_down);
    check(test, hit != NULL && strcmp(hit->name, "Floor") == 0, "RayDown hits Floor");
    v = gd_get_collision_point(test->ray_down);
    check(test, near(v.x, 0.0f) && near(v.y, 1.0f) && near(v.z, 0.0f), "RayDown point");
    v = gd_get_collision_normal(test->ray_down);
    check(test, near(v.x, 0.0f) && near(v.y, 1.0f) && near(v.z, 0.0f), "RayDown normal");
    check(test, !gd_is_colliding(test->ray_miss), "RayMiss hits nothing");
    v   = gd_get_position(test->ray_miss);
    v.x = 1.0f; /* over the floor now */
    gd_set_position(test->ray_miss, v);
    check(test, !gd_is_colliding(test->ray_miss), "RayMiss keeps its result until updated");
    gd_force_raycast_update(test->ray_miss);
    check(test, gd_is_colliding(test->ray_miss), "RayMiss hits after force_update");

    /* RayCast2D against an Area2D with a circle */
    hit = gd_get_collider(test->ray_2d);
    check(test, hit != NULL && strcmp(hit->name, "Bubble") == 0, "Ray2D hits Bubble");
    v = gd_get_collision_point(test->ray_2d);
    check(test, near(v.x, 40.0f) && near(v.y, 0.0f), "Ray2D point");
    v = gd_get_collision_normal(test->ray_2d);
    check(test, near(v.x, -1.0f) && near(v.y, 0.0f), "Ray2D normal");

    /* Path3D, PathFollow3D */
    check(test, near(rr_path_get_length(test->track), 10.0f), "Track length");
    check(test, near(test->follower->value, 10.0f), "Follower stops at the end");
    check(test, near(gd_get_position(test->follower).x, 10.0f), "Follower position");
    check(test, near(test->follower_loop->value, 2.0f), "FollowerLoop wraps");
    check(test, near(gd_get_position(test->follower_loop).x, 2.0f), "FollowerLoop position");
    /* -Z looks along the path, which runs along +X. */
    check(test, near(gd_get_basis(test->follower_loop).z.x, -1.0f) && near(gd_get_basis(test->follower_loop).y.y, 1.0f),
          "FollowerLoop rotation");
    /* The world matrix the runtime keeps, not one worked out from the local ones: that the
     * runtime has brought it up to date is what is checked. */
    check(test, near(test->follower_loop->world.m[9], 2.0f), "FollowerLoop world position");

    /* Path2D, PathFollow2D: X looks along the path, which runs down the screen. */
    check(test,
          near(gd_get_position_2d(test->follower_2d).x, 0.0f) && near(gd_get_position_2d(test->follower_2d).y, 30.0f),
          "Follower2D position");
    check(test, near(gd_get_basis(test->follower_2d).x.x, 0.0f) && near(gd_get_basis(test->follower_2d).x.y, 1.0f),
          "Follower2D rotation");

    /* Audio: a 3D player one unit size to the right of the camera, a 2D player half way
     * to its maximum distance and to the right edge of the screen. */
    rr_audio_mix(test->speaker, &volume, &pan);
    check(test, near(volume, 1.0f) && near(pan, 1.0f), "AudioStreamPlayer3D volume and pan");
    rr_audio_mix(test->speaker_2d, &volume, &pan);
    {
        /* The listener is the middle of the screen, which is not as wide on every
         * platform: on one of 640 pixels both values are 0.5. */
        const RRPkgAudioNode *a = (const RRPkgAudioNode *)test->speaker_2d->data;
        const float           half = (float)RR_SCREEN_WIDTH * 0.5f;
        const GdVec2          at = gd_get_global_position_2d(test->speaker_2d);
        const float           dx = at.x - half;
        check(test, near(at.y, (float)RR_SCREEN_HEIGHT * 0.5f) &&
                        near(volume, 1.0f - fabsf(dx) / a->max_distance) && near(pan, dx / half),
              "AudioStreamPlayer2D volume and pan");
    }
    check(test, test->beep_finished && !rr_audio_is_playing(test->beep), "finished signal");
    check(test, rr_audio_is_playing(test->music), "music plays");
    {
        /* The buses of the project's bus layout, and how fast a player plays. */
        const int sfx = rr_audio_bus_index(self->scene, "SFX");
        check(test, sfx > 0 && rr_audio_bus_index(self->scene, "Nope") == -1, "audio bus by name");
        check(test, near(rr_audio_bus_get_volume(self->scene, sfx), 1.0f), "audio bus volume at the start");
        rr_audio_bus_set_volume(self->scene, sfx, 0.25f);
        rr_audio_bus_set_mute(self->scene, sfx, true);
        check(test, near(rr_audio_bus_get_volume(self->scene, sfx), 0.25f) &&
                    rr_audio_bus_is_mute(self->scene, sfx), "audio bus volume and mute");
        rr_audio_bus_set_volume(self->scene, sfx, 1.0f);
        rr_audio_bus_set_mute(self->scene, sfx, false);
        check(test, near(rr_audio_get_pitch_scale(test->beep), 1.0f), "pitch scale at the start");
        rr_audio_set_pitch_scale(test->beep, 2.0f);
        check(test, near(rr_audio_get_pitch_scale(test->beep), 2.0f), "pitch scale");
        rr_audio_set_pitch_scale(test->beep, 1.0f);
    }
    {
        /* Translations: the label's text is a key. Whatever language the machine has,
         * the checks start from English. */
        static const char not_a_key[] = "NOT_A_KEY";
        rr_set_locale(self->scene, "en");
        check(test, strcmp(rr_tr(self->scene, "FAREWELL"), "Goodbye") == 0, "tr of a key");
        check(test, rr_tr(self->scene, not_a_key) == not_a_key, "tr of a text that is no key");
        check(test, strcmp(test->greeting->text, "Hello") == 0, "label text is translated");
        rr_set_locale(self->scene, "de_AT");
        check(test, strcmp(test->greeting->text, "Hallo") == 0 &&
                    strcmp(rr_tr(self->scene, "FAREWELL"), "Auf Wiedersehen") == 0,
              "locale of the same language");
        rr_node_set_text(test->greeting, "FAREWELL");
        check(test, strcmp(test->greeting->text, "Auf Wiedersehen") == 0, "a new text is translated");
        rr_set_locale(self->scene, "en");
        check(test, strcmp(test->greeting->text, "Hello") == 0, "back to the first locale");
    }

    /* An Area3D that sits inside the floor's box sees that body once. */
    check(test, test->body_hits == 1 && test->last_body != NULL &&
                    strcmp(test->last_body->name, "Floor") == 0,
          "body_entered");

    /* Bodies with round shapes, a rotated static box and a rigid body */
    check(test, rr_body_is_on_floor(test->walker), "capsule stands on the ramp");
    check(test, gd_get_position(test->walker).x > test->walker_start_x + 0.8f, "capsule walks along the ramp");
    check(test, gd_get_position(test->walker).y > 1.6f, "capsule climbs the ramp");
    check(test, test->ball_bounced && !test->ball_sank, "rigid body bounces off the pad");
    check(test, near(gd_get_position(test->ball).x, -8.0f), "rigid body falls straight");

    /* Tweens */
    check(test, near(gd_get_position(test->tween_target).x, 4.0f) && !rr_tween_is_running(test->tween_target),
          "tween end");
    check(test, near(test->bar->value, 100.0f), "tween of a value");

    /* AnimationPlayer: 2D tracks, a method track and the finished signal */
    check(test, near(gd_get_position_2d(test->mover).x, 100.0f) && near(gd_get_position_2d(test->mover).y, 50.0f),
          "2D position track");
    check(test, near(gd_get_basis(test->mover).x.x, 0.0f) && near(gd_get_basis(test->mover).x.y, 1.0f),
          "2D rotation track");
    check(test, test->anim_marks == 1, "method track");
    check(test, test->anim_finished, "animation_finished signal");

    /* Custom resources */
    check(test, test->stats != NULL && near(test->stats->power, 2.5f) && test->stats->gears == 6,
          "resource values");
    check(test, test->stats != NULL && test->stats->next != NULL && test->stats->next->gears == 4 &&
                    test->stats->next->next == NULL,
          "resource inside a resource");

    /* Saved games */
    check(test, rr_save_write("RR_TEST", block, sizeof(block)), "save write");
    check(test, rr_save_read("RR_TEST", back, sizeof(back)) && back[0] == block[0] && back[1] == 77u,
          "save read");
    check(test, !rr_save_read("RR_TEST", back, sizeof(back) - 4), "save read with a wrong size");
    check(test, !rr_save_read("RR_NONE", back, sizeof(back)), "save read of a missing block");
    check(test, !rr_save_write("bad name", block, sizeof(block)), "save name is checked");

    /* Autoload: its state survives a scene change, its exports are set anew. */
    check(test, game != NULL, "autoload Game");
    if (game != NULL && game->marker != 1234) {
        /* First time through: leave a mark and load this scene once more. */
        game->marker        = 1234;
        game->marker_visits = game->visits;
        game->start_lives   = 99;
        if (test->failed == 0) {
            rr_change_scene(test->self_scene);
            return;
        }
    } else if (game != NULL) {
        check(test, game->visits == game->marker_visits + 1, "autoload keeps its state");
        check(test, game->start_lives == 3, "autoload exports are set again");
    }
    if (game != NULL) {
        game->marker = 0; /* the next run starts from the beginning */
    }

    if (test->failed == 0) {
        printf("features: ok\n");
        report(test, "ALL CHECKS OK");
    }
    fflush(stdout);
    if (game != NULL && game->from_menu) {
        if (test->result != NULL) {
            rr_node_set_text(test->result, test->report);
        }
        test->done = true;
    } else {
        rr_quit();
    }
}

static void feature_test_on_beep_finished(Node *self, FeatureTest *test)
{
    (void)self;
    test->beep_finished = true;
}

static void feature_test_on_sensor_body_entered(Node *self, FeatureTest *test, Node *body)
{
    (void)self;
    test->body_hits++;
    test->last_body = body;
}

static void feature_test_on_anim_mark(Node *self, FeatureTest *test)
{
    (void)self;
    test->anim_marks++;
}

static void feature_test_on_anim_finished(Node *self, FeatureTest *test)
{
    (void)self;
    test->anim_finished = true;
}

COMPONENT_BEGIN(FeatureTest, "FeatureTest")
    EXPORT_NODE(ray_down)
    EXPORT_NODE(ray_miss)
    EXPORT_NODE(ray_2d)
    EXPORT_NODE(track)
    EXPORT_NODE(follower)
    EXPORT_NODE(follower_loop)
    EXPORT_NODE(follower_2d)
    EXPORT_NODE(bar)
    EXPORT_NODE(speaker)
    EXPORT_NODE(speaker_2d)
    EXPORT_NODE(beep)
    EXPORT_NODE(music)
    EXPORT_NODE(mover)
    EXPORT_NODE(tween_target)
    EXPORT_NODE(greeting)
    EXPORT_RESOURCE(stats, TestStats)
    EXPORT_SCENE(self_scene)
    ON_UPDATE(feature_test_update)
    ON_SIGNAL("_on_beep_finished", feature_test_on_beep_finished)
    ON_SIGNAL_NODE("_on_sensor_body_entered", feature_test_on_sensor_body_entered)
    ON_SIGNAL("_on_anim_mark", feature_test_on_anim_mark)
    ON_SIGNAL("_on_anim_finished", feature_test_on_anim_finished)
COMPONENT_END()

/* --- TriggerStress: counts the overlaps of scenes/tests/stress_triggers.tscn ----------- */

typedef struct {
    Node *row; /* exported: moved away after the first count */
    Node *free_walker, *blocked_walker; /* exported */

    int frame, entered, exited;
} TriggerStress;

static void trigger_stress_update(Node *self, TriggerStress *t, float dt)
{
    GdVec3 walk = gd_v3(2.0f, 0.0f, 0.0f);

    gd_move_and_slide(t->free_walker, &walk, dt);
    walk.x = 2.0f;
    gd_move_and_slide(t->blocked_walker, &walk, dt);
    t->frame++;
    if (t->frame == 3) {
        /* All signals of the start are in: two per overlapping pair. */
        printf("stress: entered %d\n", t->entered);
        /* Breaks the 10 pairs between the first two rows. */
        gd_set_position(t->row, gd_v3_sub(gd_get_position(t->row), gd_v3(0.0f, 5.0f, 0.0f)));
    } else if (t->frame == 6) {
        printf("stress: exited %d\n", t->exited);
        {
            Node *ray = NULL;
            int   hits = 0, gaps = 0, rays = 0;
            while ((ray = rr_scene_find_tagged(self->scene, "hit_ray", ray)) != NULL) {
                Node        *hit = gd_get_collider(ray);
                const GdVec3 point = gd_get_collision_point(ray);
                const GdVec3 from = gd_get_global_position(ray);
                /* The body in line with the ray, at the front of its box. */
                hits += hit != NULL && fabsf(gd_get_global_position(hit).x - from.x) < 0.01f &&
                        fabsf(gd_get_global_position(hit).y - from.y) < 0.01f &&
                        fabsf(point.z + 19.8f) < 0.01f;
                rays++;
            }
            while ((ray = rr_scene_find_tagged(self->scene, "gap_ray", ray)) != NULL) {
                gaps += !gd_is_colliding(ray);
            }
            printf("stress: rays %d/%d hit, %d/10 through the gaps\n", hits, rays, gaps);
        }
    } else if (t->frame == 30) {
        /* 30 steps of 2 m/s at 1/60 s from x = -1, and the other one stopped by the box
         * at x = 0 (half size 0.2) with its radius of 0.2. */
        printf("stress: walkers at %.2f and %.2f\n", (double)gd_get_position(t->free_walker).x,
               (double)gd_get_position(t->blocked_walker).x);
        fflush(stdout);
    }
}

static void trigger_stress_on_entered(Node *self, TriggerStress *t, Node *area)
{
    (void)self;
    (void)area;
    t->entered++;
}

static void trigger_stress_on_exited(Node *self, TriggerStress *t, Node *area)
{
    (void)self;
    (void)area;
    t->exited++;
}

COMPONENT_BEGIN(TriggerStress, "TriggerStress")
    EXPORT_NODE(row)
    EXPORT_NODE(free_walker)
    EXPORT_NODE(blocked_walker)
    ON_UPDATE(trigger_stress_update)
    ON_SIGNAL_NODE("_on_area_entered", trigger_stress_on_entered)
    ON_SIGNAL_NODE("_on_area_exited", trigger_stress_on_exited)
COMPONENT_END()

/* --- UiTest: prints the signals of the controls in scenes/tests/ui_test.tscn ----------- */

typedef struct {
    Node *locked; /* exported: the disabled button */
    Node *engine; /* exported: a sound that loops on the SFX bus, to hear the controls work */
} UiTest;

static void ui_test_on_plain(Node *self, UiTest *t)
{
    (void)self;
    (void)t;
    printf("ui: pressed Plain\n");
}

static void ui_test_on_picture(Node *self, UiTest *t)
{
    (void)self;
    (void)t;
    printf("ui: pressed Picture\n");
}

static void ui_test_on_unlock(Node *self, UiTest *t)
{
    (void)self;
    rr_button_set_disabled(t->locked, false);
    printf("ui: pressed Unlock\n");
}

/* Only reachable once it was enabled; ends the test. */
static void ui_test_on_locked(Node *self, UiTest *t)
{
    (void)self;
    (void)t;
    printf("ui: pressed Locked\n");
    rr_quit();
}

static void ui_test_on_toggled(Node *self, UiTest *t, Node *button)
{
    printf("ui: toggled %s %s\n", button->name, rr_button_is_pressed(button) ? "on" : "off");
    if (strcmp(button->name, "Check") == 0) {
        /* The box mutes the bus of the sound, the switch plays it faster when it is off. */
        rr_audio_bus_set_mute(self->scene, rr_audio_bus_index(self->scene, "SFX"),
                              rr_button_is_pressed(button));
    } else {
        rr_audio_set_pitch_scale(t->engine, rr_button_is_pressed(button) ? 1.0f : 1.5f);
    }
}

/* The slider is the volume of the sound's bus. */
static void ui_test_on_value_changed(Node *self, UiTest *t, Node *slider)
{
    (void)t;
    printf("ui: value %s %.2f\n", slider->name, (double)slider->value);
    rr_audio_bus_set_volume(self->scene, rr_audio_bus_index(self->scene, "SFX"), slider->value / 10.0f);
}

COMPONENT_BEGIN(UiTest, "UiTest")
    EXPORT_NODE(locked)
    EXPORT_NODE(engine)
    ON_SIGNAL("_on_plain", ui_test_on_plain)
    ON_SIGNAL("_on_picture", ui_test_on_picture)
    ON_SIGNAL("_on_unlock", ui_test_on_unlock)
    ON_SIGNAL("_on_locked", ui_test_on_locked)
    ON_SIGNAL_NODE("_on_toggled", ui_test_on_toggled)
    ON_SIGNAL_NODE("_on_value_changed", ui_test_on_value_changed)
COMPONENT_END()

/* --- TileTest: one-way platforms in scenes/tests/tile_test.tscn ------------------------ */

typedef struct {
    Node *jumper, *roller; /* exported: up through the one-way tiles, then down onto them */
    Node *faller, *riser;  /* exported: onto the one-way ledge from above and from below */
    Node *sider;           /* exported: sideways through the one-way tiles */

    int   frame;
    float fall[4]; /* downward speed of the first four, pixels per second */
} TileTest;

static void tile_test_update(Node *self, TileTest *t, float dt)
{
    Node *const bodies[4] = { t->jumper, t->roller, t->faller, t->riser };
    GdVec3      walk = gd_v3(200.0f, 0.0f, 0.0f);
    int         i;

    (void)self;
    t->frame++;
    for (i = 0; i < 4; i++) {
        GdVec3 velocity = GD_V3_ZERO;
        /* The ones that start below are thrown up for a third of a second; after that
         * everything falls. Down is +Y in 2D. */
        if (i != 2 && t->frame <= 20) {
            t->fall[i] = -400.0f;
        } else {
            t->fall[i] += 900.0f * dt;
        }
        velocity.y = t->fall[i];
        gd_move_and_slide(bodies[i], &velocity, dt);
        if (rr_body_is_on_floor(bodies[i])) {
            t->fall[i] = 0.0f;
        }
    }
    if (t->frame <= 60) {
        gd_move_and_slide(t->sider, &walk, dt);
    }
    if (t->frame == 120) {
        printf("tiles: jumper %.1f roller %.1f faller %.1f riser %.1f sider %.1f\n",
               (double)gd_get_position_2d(t->jumper).y, (double)gd_get_position_2d(t->roller).y,
               (double)gd_get_position_2d(t->faller).y, (double)gd_get_position_2d(t->riser).y,
               (double)gd_get_position_2d(t->sider).x);
        fflush(stdout);
    }
}

COMPONENT_BEGIN(TileTest, "TileTest")
    EXPORT_NODE(jumper)
    EXPORT_NODE(roller)
    EXPORT_NODE(faller)
    EXPORT_NODE(riser)
    EXPORT_NODE(sider)
    ON_UPDATE(tile_test_update)
COMPONENT_END()

/* --- CanvasTest: the 2D view in scenes/tests/canvas_test.tscn -------------------------- */

typedef struct {
    Node *target;              /* exported: moves; the Camera2D is its child */
    Node *far, *strip, *bound; /* exported: Parallax2D nodes */

    int frame;
} CanvasTest;

/* The same as tools/canvas_reference.gd does in Godot: the two lines must be equal. */
static void canvas_test_update(Node *self, CanvasTest *t, float dt)
{
    const RRScene *scene = self->scene;

    if (t->frame == 150) {
        /* What the previous frame left: the view after 150 frames. */
        const GdVec2 far = gd_get_position_2d(t->far), strip = gd_get_position_2d(t->strip);
        const GdVec2 bound = gd_get_position_2d(t->bound);
        printf("canvas: center %.1f %.1f far %.1f %.1f strip %.1f %.1f bound %.1f %.1f\n",
               (double)(scene->screen_offset[0] + (float)RR_SCREEN_WIDTH * 0.5f),
               (double)(scene->screen_offset[1] + (float)RR_SCREEN_HEIGHT * 0.5f),
               (double)far.x, (double)far.y, (double)strip.x, (double)strip.y, (double)bound.x,
               (double)bound.y);
        fflush(stdout);
    }
    t->frame++;
    if (t->frame <= 90) {
        gd_translate_2d(t->target, gd_v2(240.0f * dt, 60.0f * dt));
    }
}

COMPONENT_BEGIN(CanvasTest, "CanvasTest")
    EXPORT_NODE(target)
    EXPORT_NODE(far)
    EXPORT_NODE(strip)
    EXPORT_NODE(bound)
    ON_UPDATE(canvas_test_update)
COMPONENT_END()

/* --- ScrollTest: the ScrollContainer in scenes/tests/scroll_test.tscn ------------------ */

typedef struct {
    Node *list; /* exported: the ScrollContainer */

    int frame;
} ScrollTest;

/* The scripted input moves the focus down to the last item by frame 100 and up again by
 * five by frame 160. tools/scroll_reference.gd does the same in Godot. */
static void scroll_test_update(Node *self, ScrollTest *t, float dt)
{
    static float bottom;
    float        h, v;

    (void)self;
    (void)dt;
    t->frame++;
    rr_scroll_get(t->list, &h, &v);
    if (t->frame == 100) {
        bottom = v;
    } else if (t->frame == 160) {
        printf("scroll: bottom %d back %d\n", (int)(bottom + 0.5f), (int)(v + 0.5f));
        fflush(stdout);
    }
}

COMPONENT_BEGIN(ScrollTest, "ScrollTest")
    EXPORT_NODE(list)
    ON_UPDATE(scroll_test_update)
COMPONENT_END()

/* --- AnimTest: speed and blending in scenes/tests/anim_test.tscn ----------------------- */

typedef struct {
    Node *mover; /* exported: what the clips move */
    Node *anim;  /* exported: their player */

    int frame;
} AnimTest;

/* The same as tools/anim_reference.gd does in Godot. `frame` counts the frames that are
 * done, as that script does. */
static void anim_test_update(Node *self, AnimTest *t, float dt)
{
    (void)self;
    (void)dt;
    if (t->frame == 10 || t->frame == 26 || t->frame == 36 || t->frame == 70) {
        const GdVec3 at = gd_get_position(t->mover);
        const GdVec3 facing = gd_v3_normalized(gd_get_basis(t->mover).z);
        printf("anim: frame %d at %.2f %.2f %.2f facing %.2f %.2f %.2f\n", t->frame, (double)at.x,
               (double)at.y, (double)at.z, (double)facing.x, (double)facing.y, (double)facing.z);
        fflush(stdout);
    }
    if (t->frame == 20) {
        rr_anim_play(t->anim, "b");
    }
    t->frame++;
}

COMPONENT_BEGIN(AnimTest, "AnimTest")
    EXPORT_NODE(mover)
    EXPORT_NODE(anim)
    ON_UPDATE(anim_test_update)
COMPONENT_END()

/* --- GridTest: a GridMap's floor and wall in scenes/tests/grid_test.tscn --------------- */

typedef struct {
    Node *walker; /* exported */

    int   frame;
    float fall; /* upward speed */
} GridTest;

/* The same as tools/grid_reference.gd does in Godot with its own physics. */
static void grid_test_update(Node *self, GridTest *t, float dt)
{
    GdVec3 velocity;

    (void)self;
    if (t->frame == 480) {
        const GdVec3 at = gd_get_position(t->walker);
        printf("grid: walker at %.1f %.1f %.1f\n", (double)at.x, (double)at.y, (double)at.z);
        fflush(stdout);
    }
    t->frame++;
    t->fall -= 9.8f * dt;
    velocity = gd_v3(3.0f, t->fall, 0.0f);
    gd_move_and_slide(t->walker, &velocity, dt);
    if (rr_body_is_on_floor(t->walker)) {
        t->fall = 0.0f;
    }
}

COMPONENT_BEGIN(GridTest, "GridTest")
    EXPORT_NODE(walker)
    ON_UPDATE(grid_test_update)
COMPONENT_END()

/* --- CastTest: the shape casts in scenes/tests/cast_test.tscn -------------------------- */

typedef struct {
    Node *sphere_cast, *box_cast, *capsule_cast, *miss_cast, *circle_cast; /* exported */

    int frame;
} CastTest;

/* The same lines tools/cast_reference.gd prints from Godot's physics. */
static void cast_test_update(Node *self, CastTest *t, float dt)
{
    Node *const casts[5] = { t->sphere_cast, t->box_cast, t->capsule_cast, t->miss_cast, t->circle_cast };
    int         i;

    (void)self;
    (void)dt;
    if (++t->frame != 3) {
        return;
    }
    for (i = 0; i < 5; i++) {
        const Node  *hit = gd_get_collider(casts[i]);
        const GdVec3 normal = gd_get_collision_normal(casts[i]);
        /* The sum with 0 turns a negative zero into a plain one. */
        printf("cast: %s hits %s at %.1f to %.1f normal %.1f %.1f %.1f\n", casts[i]->name,
               hit != NULL ? hit->name : "nothing", (double)rr_shapecast_get_safe_fraction(casts[i]),
               (double)rr_shapecast_get_unsafe_fraction(casts[i]), (double)(normal.x + 0.0f),
               (double)(normal.y + 0.0f), (double)(normal.z + 0.0f));
    }
    fflush(stdout);
}

COMPONENT_BEGIN(CastTest, "CastTest")
    EXPORT_NODE(sphere_cast)
    EXPORT_NODE(box_cast)
    EXPORT_NODE(capsule_cast)
    EXPORT_NODE(miss_cast)
    EXPORT_NODE(circle_cast)
    ON_UPDATE(cast_test_update)
COMPONENT_END()

/* --- ConcaveTest: a ConcavePolygonShape3D in scenes/tests/concave_test.tscn ----------- */

typedef struct {
    Node *down0, *down1, *down2, *down3, *wall_front, *wall_back, *wall_back_hit; /* exported */
    Node *fence_back, *fence_back_hit;                                            /* exported */
    Node *walker, *ball;                                                          /* exported */

    int   frame;
    float fall;   /* the walker's upward speed */
    bool  landed; /* the ball's first body_entered came */
} ConcaveTest;

/* The same lines tools/concave_reference.gd prints from Godot's physics. The sum with 0
 * turns a negative zero into a plain one. */
static void concave_test_update(Node *self, ConcaveTest *t, float dt)
{
    /* From the middle of the bowl to its wall: (1, 0, 0) turned 30 degrees around Y. */
    static const GdVec3 out = { 0.8660254f, 0.0f, -0.5f };
    GdVec3              velocity;
    int                 i;

    (void)self;
    if (t->frame == 3) {
        Node *const rays[9] = { t->down0,     t->down1,     t->down2,         t->down3,        t->wall_front,
                                t->wall_back, t->wall_back_hit, t->fence_back, t->fence_back_hit };
        for (i = 0; i < 9; i++) {
            if (gd_is_colliding(rays[i])) {
                const GdVec3 point = gd_get_collision_point(rays[i]);
                const GdVec3 normal = gd_get_collision_normal(rays[i]);
                printf("concave: %s hits at %.2f %.2f %.2f normal %.2f %.2f %.2f\n", rays[i]->name,
                       (double)(point.x + 0.0f), (double)(point.y + 0.0f), (double)(point.z + 0.0f),
                       (double)(normal.x + 0.0f), (double)(normal.y + 0.0f), (double)(normal.z + 0.0f));
            } else {
                printf("concave: %s hits nothing\n", rays[i]->name);
            }
        }
        fflush(stdout);
    }
    if (t->frame == 480) {
        const GdVec3 w = gd_get_position(t->walker), b = gd_get_position(t->ball);
        printf("concave: walker at %.1f %.1f %.1f\n", (double)(w.x + 0.0f), (double)(w.y + 0.0f),
               (double)(w.z + 0.0f));
        printf("concave: ball at %.1f %.1f %.1f\n", (double)(b.x + 0.0f), (double)(b.y + 0.0f),
               (double)(b.z + 0.0f));
        fflush(stdout);
    }
    t->frame++;
    t->fall -= 9.8f * dt;
    velocity   = gd_v3_scale(out, 2.0f);
    velocity.y = t->fall;
    gd_move_and_slide(t->walker, &velocity, dt);
    if (rr_body_is_on_floor(t->walker)) {
        t->fall = 0.0f;
    }
}

/* The first body the ball touches. It bounces when it lands, and how often depends on the
 * physics engine, so only the first one is printed. */
static void concave_test_on_ball(Node *self, ConcaveTest *t, Node *body)
{
    (void)self;
    if (!t->landed) {
        t->landed = true;
        printf("concave: %s entered %s\n", t->ball->name, body != NULL ? body->name : "nothing");
        fflush(stdout);
    }
}

COMPONENT_BEGIN(ConcaveTest, "ConcaveTest")
    EXPORT_NODE(down0)
    EXPORT_NODE(down1)
    EXPORT_NODE(down2)
    EXPORT_NODE(down3)
    EXPORT_NODE(wall_front)
    EXPORT_NODE(wall_back)
    EXPORT_NODE(wall_back_hit)
    EXPORT_NODE(fence_back)
    EXPORT_NODE(fence_back_hit)
    EXPORT_NODE(walker)
    EXPORT_NODE(ball)
    ON_UPDATE(concave_test_update)
    ON_SIGNAL_NODE("_on_ball_body_entered", concave_test_on_ball)
COMPONENT_END()

/* --- SkinTest: a mesh that two bones bend, in scenes/tests/skin_test.tscn -------------- */

typedef struct {
    Node *tube; /* exported: the mesh with the skin */

    int frame;
} SkinTest;

/* Where the vertex of a posed mesh is that is nearest to `probe` in the mesh at rest. */
static GdVec3 skin_test_vertex(const RRPkgMesh *rest, const RRPkgMesh *posed, GdVec3 probe)
{
    const uint32_t position = rr_vertex_position_offset(rr_plat_id());
    GdVec3         out = GD_V3_ZERO;
    float          best = 1.0e30f;
    uint32_t       s, v;

    for (s = 0; s < rest->surface_count; s++) {
        const uint8_t *from = (const uint8_t *)rr_surface_verts(rest, &rest->surfaces[s]) + position;
        const uint8_t *to = (const uint8_t *)rr_surface_verts(posed, &posed->surfaces[s]) + position;
        for (v = 0; v < rest->surfaces[s].vertex_count; v++, from += RR_VERTEX_SIZE, to += RR_VERTEX_SIZE) {
            const float *p = (const float *)(const void *)from, *q = (const float *)(const void *)to;
            const float  d = gd_v3_distance_squared_to(gd_v3(p[0], p[1], p[2]), probe);
            if (d < best) {
                best = d;
                out  = gd_v3(q[0], q[1], q[2]);
            }
        }
    }
    return out;
}

/* The same line tools/skin_reference.gd works out from the pose of Godot's skeleton. */
static void skin_test_update(Node *self, SkinTest *t, float dt)
{
    static const GdVec3 probes[2] = { { 0.3f, 2.0f, 0.0f }, { 0.3f, 1.0f, 0.0f } };
    const RRPkgMesh    *rest = rr_package_mesh(self->scene->pkg, ((const RRPkgMeshNode *)t->tube->data)->mesh);
    const RRPkgMesh    *posed = rr_skin_mesh(self->scene, t->tube);
    GdVec3              at[2];
    int                 i;

    (void)dt;
    if (++t->frame != 80 || posed == NULL) {
        return;
    }
    for (i = 0; i < 2; i++) {
        at[i] = skin_test_vertex(rest, posed, probes[i]);
    }
    /* The sum with 0 turns a negative zero into a plain one. */
    printf("skin: %.2f %.2f %.2f %.2f %.2f %.2f\n", (double)(at[0].x + 0.0f), (double)(at[0].y + 0.0f),
           (double)(at[0].z + 0.0f), (double)(at[1].x + 0.0f), (double)(at[1].y + 0.0f),
           (double)(at[1].z + 0.0f));
    fflush(stdout);
}

COMPONENT_BEGIN(SkinTest, "SkinTest")
    EXPORT_NODE(tube)
    ON_UPDATE(skin_test_update)
COMPONENT_END()

/* --- Rigid2DTest: RigidBody2D nodes in scenes/tests/rigid2d_test.tscn ------------------ */

typedef struct {
    Node *box;                         /* exported: dropped at an angle */
    Node *stack_a, *stack_b, *stack_c; /* exported: become a stack */
    Node *ball;                        /* exported: bounces */
    Node *ghost;                       /* exported: its mask misses the floor */
    Node *riser;                       /* exported: up through the one-way ledge */
    Node *slider;                      /* exported: gets a push */
    Node *tile_box, *tile_riser;       /* exported: on the tiles */

    int   frame, failed;
    bool  ball_fell, ball_rose;
    float pushed; /* the slider's speed right after the push */
} Rigid2DTest;

static void rigid2d_check(Rigid2DTest *t, bool ok, const char *what)
{
    if (!ok) {
        printf("rigid2d: FAILED: %s\n", what);
        t->failed++;
    }
}

static bool rigid2d_at(Node *node, float x, float y)
{
    const GdVec2 at = gd_get_position_2d(node);
    return fabsf(at.x - x) < 2.0f && fabsf(at.y - y) < 1.5f;
}

/* The same as tools/rigid2d_reference.gd does in Godot. */
static void rigid2d_test_update(Node *self, Rigid2DTest *t, float dt)
{
    const GdVec3 v = gd_get_linear_velocity(t->ball);

    (void)self;
    (void)dt;
    t->ball_fell = t->ball_fell || v.y > 100.0f;
    t->ball_rose = t->ball_rose || (t->ball_fell && v.y < -50.0f);
    if (t->frame == 30) {
        gd_apply_central_impulse(t->slider, gd_v3(-40.0f, 0.0f, 0.0f));
        t->pushed = gd_get_linear_velocity(t->slider).x;
    }
    if (t->frame == 300) {
        const GdVec2 box = gd_get_position_2d(t->box);
        /* How far the box is from lying on one of its four sides, in degrees. */
        const float  turned = fmodf(fabsf(gd_get_rotation_2d(t->box)) * 57.29578f + 45.0f, 90.0f) - 45.0f;
        GdVec3       normal = GD_V3_ZERO;

        if (gd_get_contact_count(t->box) > 0) {
            normal = gd_get_contact_local_normal(t->box, 0);
        }
        rigid2d_check(t, rigid2d_at(t->box, box.x, 374.0f) && fabsf(turned) < 2.0f,
                      "a box dropped at an angle comes to lie flat on the floor");
        rigid2d_check(t, normal.y < -0.9f, "a body that monitors its contacts is told of the floor below it");
        rigid2d_check(t,
                      rigid2d_at(t->stack_a, 200.0f, 374.0f) && rigid2d_at(t->stack_b, 200.0f, 342.0f) &&
                          rigid2d_at(t->stack_c, 200.0f, 310.0f),
                      "three boxes stack");
        rigid2d_check(t, t->ball_rose && rigid2d_at(t->ball, 300.0f, 374.0f), "a ball bounces and comes to rest");
        rigid2d_check(t, gd_get_position_2d(t->ghost).y > 600.0f,
                      "a body whose mask misses the floor falls through it");
        rigid2d_check(t, rigid2d_at(t->riser, 480.0f, 279.0f), "up through a one-way shape and down onto it");
        rigid2d_check(t, fabsf(t->pushed + 20.0f) < 0.5f, "an impulse of 40 gives a mass of 2 a speed of 20");
        rigid2d_check(t,
                      gd_get_position_2d(t->slider).x < 550.0f && gd_get_position_2d(t->slider).x > 450.0f &&
                          gd_get_basis(t->slider).x.y == 0.0f,
                      "a pushed body slides without friction and, locked, does not turn");
        rigid2d_check(t, rigid2d_at(t->tile_box, 835.0f, 352.0f), "a body lands on solid tiles");
        rigid2d_check(t, rigid2d_at(t->tile_riser, 763.0f, 244.0f), "up through one-way tiles and down onto them");
        printf("rigid2d: box %.0f turned %.0f stack %.0f %.0f %.0f ball %.0f ghost %s riser %.0f slider %.0f tiles "
               "%.0f %.0f\n",
               (double)box.y, (double)turned, (double)gd_get_position_2d(t->stack_a).y,
               (double)gd_get_position_2d(t->stack_b).y, (double)gd_get_position_2d(t->stack_c).y,
               (double)gd_get_position_2d(t->ball).y, gd_get_position_2d(t->ghost).y > 600.0f ? "fell" : "held",
               (double)gd_get_position_2d(t->riser).y, (double)gd_get_position_2d(t->slider).x,
               (double)gd_get_position_2d(t->tile_box).y, (double)gd_get_position_2d(t->tile_riser).y);
        if (t->failed == 0) {
            printf("rigid2d: ok\n");
        }
        fflush(stdout);
    }
    t->frame++;
}

COMPONENT_BEGIN(Rigid2DTest, "Rigid2DTest")
    EXPORT_NODE(box)
    EXPORT_NODE(stack_a)
    EXPORT_NODE(stack_b)
    EXPORT_NODE(stack_c)
    EXPORT_NODE(ball)
    EXPORT_NODE(ghost)
    EXPORT_NODE(riser)
    EXPORT_NODE(slider)
    EXPORT_NODE(tile_box)
    EXPORT_NODE(tile_riser)
    ON_UPDATE(rigid2d_test_update)
COMPONENT_END()
