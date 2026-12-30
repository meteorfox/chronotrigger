/*
 * sandbox.h: shared interface for the standalone Battle Sandbox dev binary (ct_sandbox).
 *
 * Completely orthogonal to the main `ct` target: links the same engine, battle,
 * field, and lighting libraries, substituting only the top-level entry point.
 */
#ifndef CT_SANDBOX_H
#define CT_SANDBOX_H

#include <stddef.h>

#include "nshvc/nshvc.h"
#include "system/flow.h"
#include "system/types.h"

enum {
    SANDBOX_PARTY_SIZE = 3,
    SANDBOX_MAX_ENEMIES = 4
};

typedef enum SandboxPhase {
    SB_PHASE_LOADING = 0,
    SB_PHASE_SETUP   = 1,
    SB_PHASE_BATTLE  = 2
} SandboxPhase;

typedef struct SandboxStage {
    const char *key;
    const char *label;
    u16 place;
    u8 x, y;
    u8 story_prog;
} SandboxStage;

typedef struct SandboxEncounter {
    const char *key;
    const char *label;
    u8 count;
    u8 kinds[SANDBOX_MAX_ENEMIES];
} SandboxEncounter;

typedef struct SandboxConfig {
    bool env_parsed;
    bool autostart;         /* jump directly into battle on boot (CT_SANDBOX_AUTOSTART=1) */
    bool start_requested;   /* user pressed Start / Restart Fight */
    bool reload_stage;      /* stage changed while previewing in Setup */

    SandboxPhase phase;

    bool custom_stage_mode;
    int  stage_idx;
    u16  custom_stage_place;
    u8   custom_stage_x;
    u8   custom_stage_y;

    u8   party[SANDBOX_PARTY_SIZE];

    bool custom_enemy_mode;
    int  encounter_idx;
    u8   custom_enemy_id;
    u8   custom_enemy_count;

    bool god_mode;          /* keep party HP/MP topped off every frame */
    bool passive_foe;       /* freeze enemy ATB clocks */
    bool big_foe_hp;        /* boost enemy HP to 30,000 for multi-tech testing */
    bool fast_atb;          /* accelerate party ATB fill */
    bool big_hp_applied;
} SandboxConfig;

typedef struct SandboxEnemyStat {
    char name[16];
    u16 hp;
    u16 hp_most;
} SandboxEnemyStat;

/* ---- sandbox_battle.c ---- */

extern SandboxConfig sb_cfg;

Flow SandboxMain(void);

int sandbox_stage_count(void);
const SandboxStage *sandbox_stage_at(int idx);
int sandbox_encounter_count(void);
const SandboxEncounter *sandbox_encounter_at(int idx);
const char *sandbox_char_name(u8 ch);
void sandbox_decode_enemy_name(u8 kind, char *out, size_t cap);

void sandbox_battle_parse_env_once(void);
void sandbox_battle_tick(void);
bool sandbox_battle_in_combat(void);

void sandbox_battle_request_start(void);
void sandbox_battle_request_stage_preview(void);
void sandbox_battle_set_party_slot(int slot, u8 ch);
void sandbox_battle_full_atb(void);
void sandbox_battle_heal_party(void);
void sandbox_battle_refill_foes(void);
int  sandbox_battle_enemy_stats(SandboxEnemyStat *out, int max_out);
u32  sandbox_battle_telemetry_hash(void);

/* ---- sandbox_ui.c ---- */

void sandbox_ui_open(bool open);
bool sandbox_ui_is_open(void);
bool sandbox_ui_pauses_battle(void);
void sandbox_ui_flash(const char *msg);
void sandbox_ui_mark_dirty(void);
bool sandbox_ui_update(const nshvc_input *input);
void sandbox_ui_draw(void);

#endif
