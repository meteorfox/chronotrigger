/*
 * sandbox_battle.c: stage loading, full party loadout, encounter setup,
 * battle flow driver (SandboxMain), and live mid-battle testing aids.
 *
 * NOT_STATE: sandbox configuration persists across system_restart() and
 * never mutates run-ahead state outside real update() / SandboxMain().
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle_flow.h"
#include "battle/fighters.h"
#define EFFECT_NONE BTLGFX_EFFECT_NONE
#include "btlgfx/btlgfx.h"
#include "btlgfx/btlgfx_art.h"
#include "btlgfx/btlgfx_figures.h"
#include "btlgfx/btlgfx_screen.h"
#undef EFFECT_NONE
#include "data/battle_enemies_tables.h"
#include "data/field_figures_tables.h"
#include "data/items_tables.h"
#include "data/text_tables.h"
#include "field/field.h"
#include "field/field_events.h"
#include "field/field_frame.h"
#include "field/field_map.h"
#include "field/field_objects.h"
#ifdef CT_LIGHTING
#include "lighting/lighting_battle.h"
#include "lighting/lighting_particles.h"
#endif
#include "sandbox.h"
#include "sound/sound.h"
#include "system/game.h"
#include "system/system.h"

/* Forward declaration avoids menu_core.h colliding with btlgfx's FIGURE_TILES. */
void MenuNewGameMemory(void);

/* ---- Curated stage presets across eras & lighting moods ---- */

static const SandboxStage k_stages[] = {
    { "truce",      "TRUCE CANYON",   0x070, 0x0B, 0x1A, 0x40 },
    { "forest",     "GUARDIA FOREST", 0x014, 0x07, 0x0B, 0x40 },
    { "campfire",   "FIONA CAMPFIRE", 0x1B4, 0x08, 0x0A, 0x40 },
    { "magus",      "MAGUS SANCTUM",  0x0AC, 0x08, 0x0C, 0x40 },
    { "magus_gate", "MAGUS GATE",     0x0A5, 0x08, 0x16, 0x40 },
    { "woods",      "CURSED WOODS",   0x08C, 0x10, 0x10, 0x40 },
    { "ruins",      "SITE 16 RUINS",  0x0D2, 0x10, 0x10, 0x40 },
    { "mystic",     "MYSTIC MTNS",    0x110, 0x0A, 0x0C, 0x40 },
    { "enhasa",     "ENHASA ZEAL",    0x141, 0x10, 0x12, 0x90 },
    { "fair",       "LEENE SQUARE",   0x005, 0x10, 0x10, 0x10 },
    { "dome",       "ARRIS DOME",     0x0D5, 0x0E, 0x0E, 0x40 }
};
enum { STAGE_COUNT = (int)(sizeof k_stages / sizeof k_stages[0]) };

/* ---- Curated enemy squads & iconic bosses ---- */

static const SandboxEncounter k_encounters[] = {
    { "truce_squad", "TRUCE SQUAD",    3, { 0x0C, 0x10, 0x15, 0x00 } },
    { "nu",          "NU (DUMMY)",     1, { 0x00, 0x00, 0x00, 0x00 } },
    { "fiends",      "FIEND PACK",     3, { 0x48, 0x49, 0x48, 0x00 } },
    { "yakra",       "YAKRA",          1, { 0x90, 0x00, 0x00, 0x00 } },
    { "heckran",     "HECKRAN",        1, { 0xA9, 0x00, 0x00, 0x00 } },
    { "masa_mune",   "MASA & MUNE",    2, { 0x97, 0x98, 0x00, 0x00 } },
    { "masamune",    "MASAMUNE",       1, { 0x99, 0x00, 0x00, 0x00 } },
    { "nizbel",      "NIZBEL",         1, { 0x9B, 0x00, 0x00, 0x00 } },
    { "nizbel2",     "NIZBEL II",      1, { 0x9C, 0x00, 0x00, 0x00 } },
    { "slash",       "SLASH",          1, { 0x9E, 0x00, 0x00, 0x00 } },
    { "flea",        "FLEA",           1, { 0x9F, 0x00, 0x00, 0x00 } },
    { "ozzie_trio",  "OZZIE TRIO",     3, { 0xA8, 0xBA, 0xBB, 0x00 } },
    { "magus",       "MAGUS",          1, { 0xF9, 0x00, 0x00, 0x00 } },
    { "mud_beasts",  "MUD IMP+BEASTS", 3, { 0x0F, 0x7E, 0x7F, 0x00 } },
    { "golem",       "GOLEM",          1, { 0x95, 0x00, 0x00, 0x00 } },
    { "golem_boss",  "GOLEM BOSS",     1, { 0xF3, 0x00, 0x00, 0x00 } },
    { "dalton",      "DALTON",         1, { 0xA1, 0x00, 0x00, 0x00 } },
    { "mother",      "MOTHER BRAIN",   1, { 0xBE, 0x00, 0x00, 0x00 } },
    { "atropos",     "ATROPOS XR",     1, { 0xC0, 0x00, 0x00, 0x00 } },
    { "yakra13",     "YAKRA XIII",     1, { 0xC7, 0x00, 0x00, 0x00 } },
    { "zeal",        "QUEEN ZEAL",     1, { 0x25, 0x00, 0x00, 0x00 } },
    { "gigasaur",    "GIGASAUR",       1, { 0xAA, 0x00, 0x00, 0x00 } },
    { "lavos_core",  "LAVOS CORE",     3, { 0xCE, 0xCF, 0xD0, 0x00 } },
    { "spekkio",     "NU SPEKKIO",     1, { 0xE5, 0x00, 0x00, 0x00 } },
    { "cyrus",       "CYRUS",          1, { 0x8F, 0x00, 0x00, 0x00 } }
};
enum { ENCOUNTER_COUNT = (int)(sizeof k_encounters / sizeof k_encounters[0]) };

static const char *const k_char_names[CHARACTERS] = {
    "CRONO", "MARLE", "LUCCA", "ROBO", "FROG", "AYLA", "MAGUS"
};

SandboxConfig sb_cfg = {
    .stage_idx = 0,
    .custom_stage_place = 0x070,
    .custom_stage_x = 0x0B,
    .custom_stage_y = 0x1A,
    .party = { CRONO, LUCCA, MARLE },
    .custom_enemy_mode = false,
    .encounter_idx = 0,
    .custom_enemy_id = 0xF9,
    .custom_enemy_count = 1,
    .god_mode = true,
    .passive_foe = false,
    .big_foe_hp = true,
    .fast_atb = true
};

static bool s_sound_started = false;
static u32 s_last_tel_hash = 0;

/* ---- Table accessors & helpers ---- */

int sandbox_stage_count(void) { return STAGE_COUNT; }
const SandboxStage *sandbox_stage_at(int idx)
{
    if (idx < 0 || idx >= STAGE_COUNT) idx = 0;
    return &k_stages[idx];
}

int sandbox_encounter_count(void) { return ENCOUNTER_COUNT; }
const SandboxEncounter *sandbox_encounter_at(int idx)
{
    if (idx < 0 || idx >= ENCOUNTER_COUNT) idx = 0;
    return &k_encounters[idx];
}

const char *sandbox_char_name(u8 ch)
{
    return ch < CHARACTERS ? k_char_names[ch] : "NONE";
}

static bool str_ieq(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int parse_char_token(const char *tok)
{
    if (str_ieq(tok, "crono") || str_ieq(tok, "c")) return CRONO;
    if (str_ieq(tok, "marle") || str_ieq(tok, "m")) return MARLE;
    if (str_ieq(tok, "lucca") || str_ieq(tok, "l")) return LUCCA;
    if (str_ieq(tok, "robo")  || str_ieq(tok, "r")) return ROBO;
    if (str_ieq(tok, "frog")  || str_ieq(tok, "f")) return FROG;
    if (str_ieq(tok, "ayla")  || str_ieq(tok, "a")) return AYLA;
    if (str_ieq(tok, "magus") || str_ieq(tok, "mg")) return MAGUS;
    return -1;
}

void sandbox_decode_enemy_name(u8 kind, char *out, size_t cap)
{
    static const char s1[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!?/";
    static const char s2[] = ":&()'.,=-+%#";
    if (cap == 0) {
        return;
    }
    if (enemy_names == NULL || kind >= ENEMY_NAMES) {
        snprintf(out, cap, "ENEMY %02X", (unsigned)kind);
        return;
    }
    size_t len = 0;
    for (unsigned i = 0; i < NAME_ROW && len + 1 < cap; i++) {
        u8 b = enemy_names[kind][i];
        char ch = ' ';
        if (b == 0xFF || b == 0x00) {
            break;
        } else if (b == 0xEF) {
            ch = ' ';
        } else if (b >= 0xA0 && b < 0xA0 + (sizeof s1 - 1)) {
            ch = (char)toupper((unsigned char)s1[b - 0xA0]);
        } else if (b >= 0xE3 && b < 0xE3 + (sizeof s2 - 1)) {
            ch = s2[b - 0xE3];
        }
        out[len++] = ch;
    }
    while (len > 0 && out[len - 1] == ' ') {
        len--;
    }
    out[len] = '\0';
    if (len == 0) {
        snprintf(out, cap, "(UNNAMED %02X)", (unsigned)kind);
    }
}

void sandbox_battle_parse_env_once(void)
{
    if (sb_cfg.env_parsed) {
        return;
    }
    sb_cfg.env_parsed = true;

    const char *env_auto = getenv("CT_SANDBOX_AUTOSTART");
    if (env_auto != NULL && env_auto[0] != '\0') {
        sb_cfg.autostart = (atoi(env_auto) != 0);
    }

    const char *env_stage = getenv("CT_SANDBOX_STAGE");
    if (env_stage != NULL && env_stage[0] != '\0') {
        bool matched = false;
        for (int i = 0; i < STAGE_COUNT; i++) {
            if (str_ieq(env_stage, k_stages[i].key)) {
                sb_cfg.stage_idx = i;
                sb_cfg.custom_stage_mode = false;
                matched = true;
                break;
            }
        }
        if (!matched) {
            char *end = NULL;
            unsigned long id = strtoul(env_stage, &end, 0);
            if (end != env_stage && id < FIRST_WORLD) {
                sb_cfg.custom_stage_mode = true;
                sb_cfg.custom_stage_place = (u16)id;
                sb_cfg.custom_stage_x = 0x0A;
                sb_cfg.custom_stage_y = 0x0C;
            }
        }
    }

    const char *env_party = getenv("CT_SANDBOX_PARTY");
    if (env_party != NULL && env_party[0] != '\0') {
        char buf[64];
        snprintf(buf, sizeof buf, "%s", env_party);
        u8 picked[SANDBOX_PARTY_SIZE] = { CRONO, LUCCA, MARLE };
        int n = 0;
        char *p = buf;
        while (*p != '\0' && n < SANDBOX_PARTY_SIZE) {
            while (*p == ',' || *p == ' ' || *p == '/') p++;
            char *start = p;
            while (*p != '\0' && *p != ',' && *p != ' ' && *p != '/') p++;
            if (*p != '\0') *p++ = '\0';
            int ch = parse_char_token(start);
            if (ch >= 0) {
                bool dup = false;
                for (int j = 0; j < n; j++) {
                    if (picked[j] == (u8)ch) dup = true;
                }
                if (!dup) picked[n++] = (u8)ch;
            }
        }
        for (int c = 0; c < CHARACTERS && n < SANDBOX_PARTY_SIZE; c++) {
            bool dup = false;
            for (int j = 0; j < n; j++) {
                if (picked[j] == (u8)c) dup = true;
            }
            if (!dup) picked[n++] = (u8)c;
        }
        for (int i = 0; i < SANDBOX_PARTY_SIZE; i++) {
            sb_cfg.party[i] = picked[i];
        }
    }

    const char *env_enemy = getenv("CT_SANDBOX_ENEMY");
    if (env_enemy != NULL && env_enemy[0] != '\0') {
        bool matched = false;
        for (int i = 0; i < ENCOUNTER_COUNT; i++) {
            if (str_ieq(env_enemy, k_encounters[i].key)) {
                sb_cfg.encounter_idx = i;
                sb_cfg.custom_enemy_mode = false;
                matched = true;
                break;
            }
        }
        if (!matched) {
            char *end = NULL;
            unsigned long id = strtoul(env_enemy, &end, 0);
            if (end != env_enemy && id < ENEMY_NAMES) {
                sb_cfg.custom_enemy_mode = true;
                sb_cfg.custom_enemy_id = (u8)id;
            }
        }
    }

    const char *env_cnt = getenv("CT_SANDBOX_COUNT");
    if (env_cnt != NULL && env_cnt[0] != '\0') {
        int c = atoi(env_cnt);
        if (c < 1) c = 1;
        if (c > SANDBOX_MAX_ENEMIES) c = SANDBOX_MAX_ENEMIES;
        sb_cfg.custom_enemy_count = (u8)c;
    }

    const char *v;
    if ((v = getenv("CT_SANDBOX_GOD")) != NULL && v[0] != '\0') sb_cfg.god_mode = (atoi(v) != 0);
    if ((v = getenv("CT_SANDBOX_PASSIVE")) != NULL && v[0] != '\0') sb_cfg.passive_foe = (atoi(v) != 0);
    if ((v = getenv("CT_SANDBOX_BIGHP")) != NULL && v[0] != '\0') sb_cfg.big_foe_hp = (atoi(v) != 0);
    if ((v = getenv("CT_SANDBOX_FASTATB")) != NULL && v[0] != '\0') sb_cfg.fast_atb = (atoi(v) != 0);

    if (sb_cfg.autostart) {
        sb_cfg.start_requested = true;
    }
}

bool sandbox_battle_in_combat(void)
{
    const FrameWork *fw = system_frame_work_now();
    return fw != NULL && fw->run == BattleGfxFrameWork;
}

void sandbox_battle_set_party_slot(int slot, u8 ch)
{
    if (slot < 0 || slot >= SANDBOX_PARTY_SIZE || ch >= CHARACTERS) {
        return;
    }
    for (int i = 0; i < SANDBOX_PARTY_SIZE; i++) {
        if (i != slot && sb_cfg.party[i] == ch) {
            sb_cfg.party[i] = sb_cfg.party[slot];
            break;
        }
    }
    sb_cfg.party[slot] = ch;
    sandbox_ui_mark_dirty();
}

void sandbox_battle_request_stage_preview(void)
{
    if (sb_cfg.phase == SB_PHASE_SETUP) {
        sb_cfg.reload_stage = true;
    }
    sandbox_ui_mark_dirty();
}

void sandbox_battle_request_start(void)
{
    sb_cfg.start_requested = true;
    sb_cfg.reload_stage = false;
    sb_cfg.big_hp_applied = false;
    sandbox_ui_open(false);
#ifdef CT_LIGHTING
    lighting_battle_reset();
    lighting_particles_reset();
#endif
    system_restart();
    sandbox_ui_flash("STARTING BATTLE...");
}

/* ---- Full party loadout & battle preparation ---- */

static void populate_bag(void)
{
    memset(game.bag_items, 0, sizeof game.bag_items);
    memset(game.bag_counts, 0, sizeof game.bag_counts);

    unsigned slot = 0;
    for (unsigned item = FIRST_USED_ITEM; item < ITEMS && slot < BAG_PLACES; item++) {
        if (item_facts != NULL && (item_facts[item].flags & ITEM_FOR_BATTLE)) {
            game.bag_items[slot] = (u8)item;
            game.bag_counts[slot] = 99;
            slot++;
        }
    }
    static const u8 extra_items[] = {
        0xAE, 0xAF, 0xB0, 0xB1, 0xB2, /* Black, Blue, Silver, White, Gold Rocks */
        0xA3, 0xBB, 0xAD, 0xBA, 0xA2, /* Gold Stud, PrismSpecs, Speed Belt, Sun Shades, SilverStud */
        0x55, 0x19, 0x28, 0x38, 0x42, 0x4E,
        0x6E, 0x6C, 0x86, 0x91
    };
    for (unsigned i = 0; i < (sizeof extra_items / sizeof extra_items[0]) && slot < BAG_PLACES; i++) {
        game.bag_items[slot] = extra_items[i];
        game.bag_counts[slot] = 5;
        slot++;
    }
}

static void apply_full_loadout_and_arrival(void)
{
    MenuNewGameMemory();
    game.begun = true;
    game.joined = 0xFE;
    game.story[STORY_MAGIC_TAUGHT] = 0xFF;

    for (int i = 0; i < SANDBOX_PARTY_SIZE; i++) {
        game.march[i] = sb_cfg.party[i];
    }
    int reserve = SANDBOX_PARTY_SIZE;
    for (int c = 0; c < CHARACTERS && reserve < MARCHERS; c++) {
        bool in_active = false;
        for (int i = 0; i < SANDBOX_PARTY_SIZE; i++) {
            if (sb_cfg.party[i] == (u8)c) in_active = true;
        }
        if (!in_active) {
            game.march[reserve++] = (u8)c;
        }
    }
    while (reserve < MARCHERS) {
        game.march[reserve++] = NOBODY;
    }

    static const u8 top_weapons[CHARACTERS] = {
        0x55, /* Crono: Rainbow */
        0x19, /* Marle: Valkyrie */
        0x28, /* Lucca: WonderShot */
        0x38, /* Robo: Terra Arm */
        0x42, /* Frog: Masamune II */
        0x44, /* Ayla: Bare Hands */
        0x4E  /* Magus: DoomSickle */
    };

    for (int c = 0; c < CHARACTERS; c++) {
        Character *ch = &game.characters[c];
        ch->level = 50;
        ch->hp = 999;
        ch->hp_most = 999;
        ch->hp_most_with_gear = 999;
        ch->mp = 99;
        ch->mp_most = 99;
        ch->abilities = (Abilities){
            .power = 55, .stamina = 48, .speed = 14, .magic = 52,
            .accuracy = 48, .evasion = 36, .magic_defence = 46
        };
        ch->with_gear = ch->abilities;
        ch->weapon = top_weapons[c];
        ch->armour = 0x6E;    /* Ruby Armor */
        ch->helmet = 0x86;    /* Prism Helm */
        ch->accessory = 0xA3; /* Gold Stud */
        game.techniques[c] = 0xFF;
        game.techniques_counted[c] = 8;
    }
    for (int g = CHARACTERS; g < TECH_GROUPS; g++) {
        game.techniques[g] = 0xE0;
    }
    for (int a = 0; a < 5; a++) {
        game.accessories_worn[a] = 0x80;
    }

    populate_bag();
    game.settings.active_mode = false;
    game.money = 999999;

    if (sb_cfg.custom_stage_mode) {
        u16 p = sb_cfg.custom_stage_place < FIRST_WORLD ? sb_cfg.custom_stage_place : 0x070;
        game.arrival = (Arrival){ .place = p, .x = sb_cfg.custom_stage_x, .y = sb_cfg.custom_stage_y, .facing = 0 };
        game.story[STORY_PROGRESS] = 0x40;
    } else {
        const SandboxStage *stg = sandbox_stage_at(sb_cfg.stage_idx);
        game.arrival = (Arrival){ .place = stg->place, .x = stg->x, .y = stg->y, .facing = 0 };
        game.story[STORY_PROGRESS] = stg->story_prog;
    }
}

static void load_sprite_palette_row(unsigned pal_idx, u16 colour_row)
{
    if (pal_idx >= 8 || figure_colours == NULL || colour_row >= FIGURE_COLOUR_ROWS) {
        return;
    }
    unsigned dst = SPRITE_COLOURS + pal_idx * 16u + 1u;
    memcpy(&screen_colours[dst], figure_colours[colour_row], FIGURE_COLOURS * sizeof *screen_colours);
    memcpy(&shown_colours[dst], figure_colours[colour_row], FIGURE_COLOURS * sizeof *shown_colours);
}

static void prepare_battle_request(void)
{
    if (dialogue.step != DIALOGUE_NONE) {
        FieldDialogueClose();
    }

    memset(battle_request.walls, 0, sizeof battle_request.walls);
    memset(battle_request.enemies, 0, sizeof battle_request.enemies);
    memset(battle_objects, NO_OBJECT, sizeof battle_objects);

    battle_request.setup = SETUP_WINDOWS_LOW;
    battle_request.options = BATTLE_MAY_BE_LOST;
    battle_request.scene_marks = 0;
    battle_request.fixed_orders = 0;
    battle_request.no_spoils = true;

    static const u8 party_pos[PARTY][2] = {
        { 4, 4 }, { 3, 6 }, { 4, 8 }
    };
    for (unsigned m = 0; m < PARTY; m++) {
        battle_request.party[m] = (BattlePlace){
            .column = party_pos[m][0], .row = party_pos[m][1],
            .dot_x = 8, .dot_y = 8, .pose = 0
        };
        if (member_there(m) && character_looks != NULL) {
            u8 ch = game.march[m] & 7;
            load_sprite_palette_row(PALETTE_MEMBERS + m, character_looks[ch].colours);
        }
    }

    u8 kinds[SANDBOX_MAX_ENEMIES] = { 0 };
    unsigned count = 1;
    if (sb_cfg.custom_enemy_mode) {
        count = sb_cfg.custom_enemy_count;
        if (count < 1) count = 1;
        if (count > SANDBOX_MAX_ENEMIES) count = SANDBOX_MAX_ENEMIES;
        for (unsigned i = 0; i < count; i++) {
            kinds[i] = sb_cfg.custom_enemy_id;
        }
    } else {
        const SandboxEncounter *enc = sandbox_encounter_at(sb_cfg.encounter_idx);
        count = enc->count;
        for (unsigned i = 0; i < count && i < SANDBOX_MAX_ENEMIES; i++) {
            kinds[i] = enc->kinds[i];
        }
    }

    static const u8 foe_pos_1[1][2] = { { 11, 6 } };
    static const u8 foe_pos_2[2][2] = { { 10, 5 }, { 12, 7 } };
    static const u8 foe_pos_3[3][2] = { { 10, 4 }, { 12, 6 }, { 10, 8 } };
    static const u8 foe_pos_4[4][2] = { { 10, 4 }, { 12, 5 }, { 10, 7 }, { 12, 8 } };

    for (unsigned i = 0; i < count; i++) {
        u8 kind = kinds[i];
        const FigureLook *lk = &enemy_looks[kind];
        u8 col = 11, row = 6;
        if (count == 1) { col = foe_pos_1[0][0]; row = foe_pos_1[0][1]; }
        else if (count == 2) { col = foe_pos_2[i][0]; row = foe_pos_2[i][1]; }
        else if (count == 3) { col = foe_pos_3[i][0]; row = foe_pos_3[i][1]; }
        else { col = foe_pos_4[i][0]; row = foe_pos_4[i][1]; }

        if (lk->size >= LOOK_LARGE && col > 10) {
            col = 10;
        }
        u8 pal = (i < 3) ? (u8)(PALETTE_ENEMIES + i) : 0;
        if (pal != 0) {
            load_sprite_palette_row(pal, lk->colours);
        }
        battle_request.enemies[i] = (BattleEnemyPlace){
            .place = { .column = col, .row = row, .dot_x = 8, .dot_y = 8, .pose = 0 },
            .there = true,
            .kind = kind,
            .flags = 0,
            .size = lk->size,
            .stays = false,
            .kept_back = false,
            .palette = pal,
            .picture_set = lk->figure,
            .colours = lk->colours
        };
    }

    memcpy(shown_colours, screen_colours, sizeof shown_colours);
    field_screen.main = field_map.main;
    field_screen.sub = field_map.sub;
    field_screen.mixing = field_map.mixing;
    field_screen.unmixed = REGION_NEVER;
}

static void load_stage_now(void)
{
    apply_full_loadout_and_arrival();
    FieldResetState();
    FieldTakeScreen();
    FieldLoadPlace();
    ObjectSpritesClear();
    EventMoviesForget();
    EventStartPlace();
    FieldForgetDoors();
    no_fade_in = false;
    field_leaves = (FieldLeaves){ .way = WAY_NONE };
}

/* ---- Top-level Sandbox coroutine (replaces GameMain in ct_sandbox) ---- */

Flow SandboxMain(void)
{
    enum { INIT, LOAD_STAGE, SHOW_STAGE, SETUP_WAIT, START_BATTLE, IN_BATTLE, POST_BATTLE };
    FlowStep *step = FLOW_ENTER_PLAIN();

    for (;;) {
        switch (step->at) {
        case INIT:
            sandbox_battle_parse_env_once();
            if (!s_sound_started) {
                SoundStart();
                s_sound_started = true;
            }
            step->at = LOAD_STAGE;
            // fall through
        case LOAD_STAGE:
            sb_cfg.phase = SB_PHASE_LOADING;
            load_stage_now();
            step->at = SHOW_STAGE;
            // fall through
        case SHOW_STAGE:
            if (FieldShowAgain() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            step->at = sb_cfg.start_requested ? START_BATTLE : SETUP_WAIT;
            break;
        case SETUP_WAIT:
            sb_cfg.phase = SB_PHASE_SETUP;
            if (sb_cfg.start_requested) {
                /* Re-apply loadout in case party changed while menu was open. */
                load_stage_now();
                step->at = SHOW_STAGE;
                break;
            }
            if (sb_cfg.reload_stage) {
                sb_cfg.reload_stage = false;
                step->at = LOAD_STAGE;
                break;
            }
            return FieldStandStillFrame();
        case START_BATTLE:
            sb_cfg.phase = SB_PHASE_BATTLE;
            sb_cfg.big_hp_applied = false;
            prepare_battle_request();
            step->at = IN_BATTLE;
            // fall through
        case IN_BATTLE:
            if (BattleRun() == FLOW_WAITS) {
                return FLOW_WAITS;
            }
            step->at = POST_BATTLE;
            // fall through
        default:
            /* Battle finished (victory/defeat/escape): return cleanly to Sandbox Setup Menu. */
            sb_cfg.start_requested = false;
            sb_cfg.phase = SB_PHASE_SETUP;
            sandbox_ui_open(true);
            sandbox_ui_flash("BATTLE COMPLETE - PICK NEXT FIGHT");
            step->at = LOAD_STAGE;
            return FieldFrameEnds();
        }
    }
}

/* ---- Live mid-battle aids & telemetry (real update() frames only) ---- */

void sandbox_battle_full_atb(void)
{
    if (!sandbox_battle_in_combat()) {
        return;
    }
    for (unsigned m = 0; m < MEMBERS; m++) {
        if (who_stands[m] != WHO_NONE && clocks[TIMER_TURN][m].left > 1) {
            clocks[TIMER_TURN][m].left = 1;
        }
    }
}

void sandbox_battle_heal_party(void)
{
    if (!sandbox_battle_in_combat()) {
        return;
    }
    for (unsigned m = 0; m < MEMBERS; m++) {
        if (who_takes_part[m] != WHO_NONE) {
            fighters[m].hp = fighters[m].hp_most;
            fighters[m].mp = fighters[m].mp_most;
            memset(fighters[m].states, 0, sizeof fighters[m].states);
            who_stands[m] = who_takes_part[m];
        }
    }
}

void sandbox_battle_refill_foes(void)
{
    if (!sandbox_battle_in_combat()) {
        return;
    }
    for (unsigned e = 0; e < ENEMIES; e++) {
        unsigned f = FIRST_ENEMY + e;
        if (who_stands[f] != WHO_NONE) {
            if (sb_cfg.big_foe_hp && fighters[f].hp_most < 30000) {
                fighters[f].hp_most = 30000;
            }
            fighters[f].hp = fighters[f].hp_most;
        }
    }
}

int sandbox_battle_enemy_stats(SandboxEnemyStat *out, int max_out)
{
    if (!sandbox_battle_in_combat() || out == NULL || max_out <= 0) {
        return 0;
    }
    int n = 0;
    for (unsigned e = 0; e < ENEMIES && n < max_out; e++) {
        unsigned f = FIRST_ENEMY + e;
        if (who_stands[f] != WHO_NONE) {
            sandbox_decode_enemy_name((u8)enemy_figures[e].kind, out[n].name, sizeof out[n].name);
            out[n].hp = fighters[f].hp;
            out[n].hp_most = fighters[f].hp_most;
            n++;
        }
    }
    return n;
}

u32 sandbox_battle_telemetry_hash(void)
{
    bool in_btl = sandbox_battle_in_combat();
    u32 h = (in_btl ? 1u : 0u) ^ ((u32)sb_cfg.phase << 2);
    if (in_btl) {
        for (unsigned f = 0; f < FIGHTERS; f++) {
            h = h * 33u ^ ((u32)fighters[f].hp << 8) ^ (u32)fighters[f].mp;
        }
    }
    return h;
}

void sandbox_battle_tick(void)
{
    sandbox_battle_parse_env_once();
    bool in_btl = sandbox_battle_in_combat();

    /* Clear start_requested only once battle is confirmed active on a real update() frame. */
    if (in_btl && sb_cfg.start_requested) {
        sb_cfg.start_requested = false;
    }

    if (in_btl) {
        if (sb_cfg.big_foe_hp && !sb_cfg.big_hp_applied) {
            bool any_enemy = false;
            for (unsigned e = 0; e < ENEMIES; e++) {
                unsigned f = FIRST_ENEMY + e;
                if (who_stands[f] != WHO_NONE) {
                    any_enemy = true;
                    if (fighters[f].hp_most < 30000) {
                        fighters[f].hp_most = 30000;
                        fighters[f].hp = 30000;
                    }
                }
            }
            if (any_enemy) {
                sb_cfg.big_hp_applied = true;
            }
        }
        if (sb_cfg.god_mode) {
            for (unsigned m = 0; m < MEMBERS; m++) {
                if (who_takes_part[m] != WHO_NONE) {
                    if (fighters[m].hp < fighters[m].hp_most) {
                        fighters[m].hp = fighters[m].hp_most;
                    }
                    if (fighters[m].mp < fighters[m].mp_most) {
                        fighters[m].mp = fighters[m].mp_most;
                    }
                }
            }
        }
        if (sb_cfg.passive_foe) {
            for (unsigned e = 0; e < ENEMIES; e++) {
                unsigned f = FIRST_ENEMY + e;
                if (who_stands[f] != WHO_NONE) {
                    clocks[TIMER_TURN][f].left = LONGEST_WAIT;
                    clocks[TIMER_TURN][f].ran_out = false;
                }
            }
        }
        if (sb_cfg.fast_atb) {
            for (unsigned m = 0; m < MEMBERS; m++) {
                if (who_stands[m] != WHO_NONE && clocks[TIMER_TURN][m].left > 2) {
                    u8 cur = clocks[TIMER_TURN][m].left;
                    clocks[TIMER_TURN][m].left = (cur > 8) ? (u8)(cur - 6) : 2;
                }
            }
        }
    }

    if (sandbox_ui_is_open()) {
        u32 h = sandbox_battle_telemetry_hash();
        if (h != s_last_tel_hash) {
            s_last_tel_hash = h;
            sandbox_ui_mark_dirty();
        }
    }
}
