/*
 * sandbox_main.c: standalone entry point for the Battle Sandbox dev binary (ct_sandbox).
 *
 * Replaces src/system/main.c for the ct_sandbox target while linking the exact
 * same field, battle, graphics, audio, and lighting implementations as `ct`.
 * Compiled in STATE_GROUP=0 so frame_work participates cleanly in state/run-ahead.
 */
#include <string.h>

#include "input/controls.h"
#include "input/pads.h"
#include "input/touch.h"
#include "lighting/lighting.h"
#include "movie/movie.h"
#include "nshvc/nshvc.h"
#include "pause/pause.h"
#include "sandbox.h"
#include "scene/scene.h"
#include "sound/sound.h"
#include "sound/sound_state.h"
#include "system/flow.h"
#include "system/language.h"
#include "system/quick_save.h"
#include "system/settings.h"
#include "system/state.h"
#include "system/system.h"
#include "system/window_shapes.h"
#include "video/picture.h"
#include "video/view.h"

static const FrameWork *frame_work;
STATE_LINK(frame_work);
static bool restart;
static bool turned;

const FrameWork *system_frame_work(const FrameWork *work)
{
    const FrameWork *before = frame_work;

    frame_work = work;
    return before;
}

const FrameWork *system_frame_work_now(void)
{
    return frame_work;
}

void system_restart(void)
{
    restart = true;
}

static void init(void)
{
    state_start();
    lighting_init();
    settings_start();
    language_start();
    sound_state_start();
    movie_quality_start();
    quick_save_start();
    picture_reset();
    sandbox_battle_parse_env_once();
    sandbox_ui_open(!sb_cfg.autostart);
}

static void run_frame(void)
{
    if (restart) {
        restart = false;
        frame_work = NULL;
        flow_restart();
        movie_off();
        scene_title_shows = false;
        picture_reset();
    }
    SystemRandomFrame();
    if (frame_work != NULL) {
        frame_work->run();
    }
    flow_run(SandboxMain);
    picture_send();
}

static void run_ahead_by(u32 least)
{
    u32 late = frame_work != NULL ? frame_work->frames_late : 0;

    nshvc_ahead_set(!STATE_RUNS_AHEAD ? 0 : late > least ? late : least);
}

static void update(const nshvc_input *input)
{
    bool other_view = view_follow_window();

    sandbox_battle_tick();

    nshvc_input masked = *input;
    bool sb_consumed = sandbox_ui_update(input);
    if (sb_consumed || sandbox_ui_is_open()) {
        memset(masked.keys, 0, sizeof masked.keys);
        memset(masked.keys_pressed, 0, sizeof masked.keys_pressed);
        memset(masked.keys_released, 0, sizeof masked.keys_released);
        memset(masked.controller, 0, sizeof masked.controller);
        if (sb_consumed) {
            masked.pointer.inside = 0;
            masked.pointer.buttons = 0;
        }
    }

    controls_read(&masked);
    settings_update();

    /* Lighting editor hotkeys (F7/F8/F9/F10) & pointer always receive raw input
       unless the sandbox modal explicitly consumed the pointer click. */
    nshvc_input light_in = *input;
    if (sb_consumed) {
        light_in.pointer.inside = 0;
        light_in.pointer.buttons = 0;
    }
    nshvc_input pause_in = masked;
    if (lighting_update(&light_in)) {
        pause_in.pointer.inside = 0;
        pause_in.pointer.buttons = 0;
    }

    bool paused_by_sb = sandbox_ui_pauses_battle();
    if (!paused_by_sb && !pause_update(&pause_in)) {
        turned = false;
        pads_read();
        language_update();
        run_frame();
        language_update_ends();
        movie_follow();
        run_ahead_by(0);
    } else if (other_view || turned || paused_by_sb) {
        turned = true;
        run_ahead_by(1);
    }
    state_update_ends();
}

static void run_ahead(const nshvc_input *input)
{
    if (!pause_is_up() && !sandbox_ui_pauses_battle()) {
        if (sandbox_ui_is_open()) {
            nshvc_input blank;
            memset(&blank, 0, sizeof blank);
            controls_read(&blank);
        } else {
            controls_read(input);
        }
        pads_read();
    }
    run_frame();
}

static void draw(float between)
{
    (void)between;
    if (movie_shows()) {
        picture_black_off();
        movie_draw();
    } else {
        picture_draw();
    }
    touch_draw(touch_shows() && !pause_is_up() && !sandbox_ui_is_open());
    pause_draw();
    lighting_draw_overlay();
    sandbox_ui_draw();
}

static void mix(float *lr, u32 fine_frames)
{
    sound_mix(lr, fine_frames);
    movie_mix(lr, fine_frames);
}

int main(int argc, char **argv)
{
    static const nshvc_game game = {
        .title = "Chrono Trigger - Battle Sandbox",
        .id = "ct-battle-sandbox",
        .save_in_game_folder = 1,
        .update_hz = 60,
        .init = init,
        .update = update,
        .draw = draw,
        .run_ahead = STATE_RUNS_AHEAD ? FRAMES_LATE_MOST : 0,
        .ahead = run_ahead,
        .music = { .hz = SOUND_TICK_HZ, .tick = sound_tick, .queue_bytes = SOUND_QUEUE_BYTES,
                   .mix_fine = mix }
    };

    lighting_parse_args(&argc, argv);
    return nshvc_run(&game, argc, argv);
}
