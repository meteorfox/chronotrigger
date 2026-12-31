/*
 * lighting_battle.c: dynamic 16-bit-tuned battle lighting and pixel-art tech FX.
 *
 * Tracks live battle Tech/Magic positions from effect_sprites[], screen_effect
 * (screen_circles / screen_triangles), and caster wind-up poses, converting them
 * into tier-scaled point lights, restrained incandescent cores, smooth afterglows,
 * and crisp 1:1 SNES-pixel stepped-palette particle accents (particles_battle.c).
 *
 * Drama scales naturally from real Chrono Trigger technique data (MP cost,
 * single vs dual vs triple tech, AoE reach, enemy power): low-MP starter techs
 * stay light and subtle, while high-MP and Dual/Triple techs step up contrast
 * and sparkle cleanly without washing out pixel sprites or damage numbers.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <string.h>

#define EFFECT_NONE ATTACK_EFFECT_NONE
#include "data/battle_attacks_tables.h"
#undef EFFECT_NONE

#define EFFECT_NONE BTLGFX_EFFECT_NONE
#include "btlgfx/btlgfx.h"
#include "btlgfx/btlgfx_art.h"
#include "btlgfx/btlgfx_figures.h"
#include "btlgfx/btlgfx_screen.h"
#include "btlgfx/btlgfx_scripts.h"
#include "data/btlgfx_actions_tables.h"
#undef EFFECT_NONE

#include "battle/fighters.h"
#include "data/field_places_tables.h"
#include "lighting/lighting_battle.h"
#include "lighting/lighting_particles.h"
#include "lighting/lighting_scene_internal.h"
#include "system/game.h"
#include "video/picture.h"
#include "video/view.h"

enum {
    BATTLE_ANCHORS_MAX = 4,
    BATTLE_RESIDUE_LIGHTS_MAX = 4,
    SPELL_KIND_NONE = 0,
    SPELL_KIND_FIRE,
    SPELL_KIND_LIGHTNING,
    SPELL_KIND_ICE,
    SPELL_KIND_SHADOW,
    SPELL_KIND_HEAL,
    SPELL_KIND_PHYSICAL_TECH,
    SPELL_KIND_PHYSICAL_HIT
};

typedef struct SpellPalette {
    int     kind;
    uint8_t fx_elem;           /* BattleFxElem for particles_battle.c */
    float   tier;              /* 0..1 drama weight (MP / single / dual / triple) */
    bool    dramatic;          /* whether arena mood dip + cast shadow boost apply */
    bool    allow_windup;      /* caster hand-charge glow before projectile/effect appears */
    float   r, g, b;           /* primary light linear RGB */
    float   core_r, core_g, core_b;
    float   amb_bias_r, amb_bias_g, amb_bias_b; /* subtle mood tint during dramatic contrast */
    float   radius;
    float   inner_radius;
    float   intensity;
    float   falloff;
    float   core_intensity;
    float   flicker_amt;
    float   drama_ambient_mul; /* arena ambient multiplier at peak drama */
    float   spark_rate;        /* crisp pixel accents per second per active spell anchor */
} SpellPalette;

typedef struct SpellAnchor {
    float x, y;                /* picture-dot position */
    float scale;               /* radius/intensity multiplier */
    bool  casts_shadows;
    bool  is_impact;           /* target-area peak vs projectile/hand charge */
    bool  is_windup;           /* pre-cast hand-charge glow before live effect spawns */
} SpellAnchor;

typedef struct BattleResidueLight {
    bool    active;
    uint8_t kind;
    float   x, y;
    float   radius;
    float   timer;
    float   duration;
} BattleResidueLight;

typedef struct BattleLightState {
    double       last_t;
    float        drama;        /* 0..1 smooth arena contrast envelope during spells */
    float        spark_accum;  /* fractional pixel-accent emission accumulator */
    bool         prev_numbers; /* detects transition into damage-number impact frame */
    u8           prev_page;    /* detects multi-hit blow transitions (e.g. Confuse/Triple Kick) */
    u8           prev_step;    /* detects repeated bounce resets on rapid combos */
    bool         prev_playing;
    u32          prev_action_frames;
    bool         action_had_visual; /* true once effect_sprites/screen_effect fired this action */
    bool         aura_released;     /* true once magic cast release twinkle has fired */
    float        aura_accum;        /* fractional magic caster aura emission accumulator */
    float        aura_pulse_accum;  /* fractional concentric ground-pulse accumulator (combo) */
    float        aura_phase;        /* monotonic caster aura animation phase (rad) */
    /* Snapshot of screen_triangles at action start so we detect unscaled triangles
       (like Luminaire's converging beams) without leaking stale triangles to later spells. */
    ScreenTriangle start_tri[2];
    bool         tri_active[2];
    /* Exact sprite-contact tracking per fighter so sparks, hit-flash, and
       impact shake fire when sprites collide rather than when HP digits pop. */
    bool         action_had_contact;
    bool         prev_hit_pal[FIGHTERS];
    u8           prev_shake_frames[FIGHTERS];
    bool         contact_triggered[FIGHTERS];
    float        hit_cooldown[FIGHTERS];
    /* Per-fighter footwork tracking for dash, hop, landing, and skid dust puffs. */
    bool         foot_valid[FIGHTERS];
    bool         in_air[FIGHTERS];
    s8           peak_air[FIGHTERS];
    float        prev_fx[FIGHTERS];
    float        prev_fy[FIGHTERS];
    float        prev_speed[FIGHTERS];
    float        dust_cooldown[FIGHTERS];
    /* Smoothly damped single shadow-casting focal point per spell so orbiting
       effect sprites never whip or split character shadows. */
    bool         sh_valid;
    float        sh_x, sh_y;
    /* Crisp 2-3 frame physical impact hit-flash accent. */
    bool         has_hit_flash;
    bool         hit_critical;
    float        hit_x, hit_y;
    float        hit_timer;
    float        hit_duration;
    /* Presentation-only directional impact micro-shake (integer SNES dots, HUD-safe). */
    float        shake_timer;
    float        shake_duration;
    float        shake_dir_x, shake_dir_y;
    float        shake_mag;    /* 1.0 normal hit, 1.4 heavy phys tech, 2.0 critical hit */
    /* Smooth afterglow decay when a spell finishes. */
    bool         has_afterglow;
    float        ag_x, ag_y;
    float        ag_timer;
    float        ag_duration;
    SpellPalette ag_pal;
    /* Subtle lingering floor bounce tints for active elemental ground residues. */
    BattleResidueLight res_lights[BATTLE_RESIDUE_LIGHTS_MAX];
} BattleLightState;

static BattleLightState bstate;

static float bl_lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float bl_pic_x(float sx) { return sx + (float)view.margin; }
static float bl_pic_y(float sy) { return sy + (float)picture_rows_above(); }

static bool fighter_uses_magic_aura(u8 f)
{
    if (f >= FIGHTERS) {
        return false;
    }
    /* Robo and Ayla rely on mechanical/physical techniques rather than mana auras. */
    if (!is_enemy(f)) {
        u8 ch = fighters[f].number;
        if (ch == ROBO || ch == AYLA) {
            return false;
        }
    }
    return true;
}

/* Picks the concentric ground ki halo for low-MP single magic techs, or the
   composite ground halo + multi-plane 3D orbiting satellites for higher-MP
   magic techs (>= 8 MP, e.g. Lightning/Ice/Fire 2+, Luminaire, Flare) and
   Dual/Triple magic techs. */
static uint8_t select_magic_aura_style(const SpellPalette *pal)
{
    if (battle_action.kind != ACTION_TECHNIQUE) {
        return BATTLE_AURA_NONE;
    }
    if (!is_enemy(battle_action.actor)) {
        if (battle_action.number >= FIRST_PAIR_TECHNIQUE) {
            return BATTLE_AURA_COMBO;
        }
        if (battle_action.number > 0 && battle_action.number < TECHNIQUE_RECORDS
            && technique_records != NULL) {
            const TechniqueRecord *tr = &technique_records[battle_action.number];
            int mp = 0;
            for (int i = 0; i < STEPS; i++) {
                if (tr->characters[i] != CHARACTER_NONE) {
                    mp += (int)tr->costs[i];
                }
            }
            if (mp == 0) {
                mp = (int)tr->costs[0];
            }
            return (mp >= 8) ? BATTLE_AURA_COMBO : BATTLE_AURA_PULSE_HALO;
        }
        return BATTLE_AURA_PULSE_HALO;
    }
    return (pal->tier >= 0.55f) ? BATTLE_AURA_COMBO : BATTLE_AURA_PULSE_HALO;
}

static bool fighter_aura_anchors(u8 f, float *body_x, float *body_y,
                                 float *foot_x, float *foot_y)
{
    if (f >= FIGHTERS || !figures[f].present || figures[f].hiding != FIGURE_SEEN) {
        return false;
    }
    int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    if (ls_battle_figure_bounds(f, &min_x, &max_x, &min_y, &max_y)) {
        float cx = 0.5f * (float)(min_x + max_x + 1);
        float cy = 0.5f * (float)(min_y + max_y + 1);
        /* Ground plane sits right under the caster's standing boots even if they levitate. */
        float fy = (float)(max_y + 1 - figures[f].shift_y);
        *body_x = bl_pic_x(cx);
        *body_y = bl_pic_y(cy);
        *foot_x = *body_x;
        *foot_y = bl_pic_y(fy);
        return true;
    }
    const BattleFigure *fig = &figures[f];
    const Mover *mv = figure_mover(f);
    float sx = (float)(mv->x + fig->shift_x + field_slide_x);
    *body_x = bl_pic_x(sx + (float)fig->body_x);
    *body_y = bl_pic_y((float)(mv->y + fig->shift_y + fig->body_y + field_slide_y));
    *foot_x = bl_pic_x(sx);
    *foot_y = bl_pic_y((float)(mv->y + field_slide_y));
    return true;
}

/* Returns the body-center screen position of a battle fighter in picture dots. */
static bool fighter_body_pic(u8 f, float *out_x, float *out_y)
{
    if (f >= FIGHTERS || !figures[f].present || figures[f].hiding != FIGURE_SEEN) {
        return false;
    }
    const BattleFigure *fig = &figures[f];
    const Mover *mv = figure_mover(f);
    float sx = (float)(mv->x + fig->shift_x + fig->body_x + field_slide_x);
    float sy = (float)(mv->y + fig->shift_y + fig->body_y + field_slide_y);
    *out_x = bl_pic_x(sx);
    *out_y = bl_pic_y(sy);
    return true;
}

/* Returns the base screen position of a battle fighter in picture dots. */
static bool fighter_base_pic(u8 f, float *out_x, float *out_y)
{
    if (f >= FIGHTERS || !figures[f].present || figures[f].hiding != FIGURE_SEEN) {
        return false;
    }
    const BattleFigure *fig = &figures[f];
    const Mover *mv = figure_mover(f);
    float sx = (float)(mv->x + fig->shift_x + field_slide_x);
    float sy = (float)(mv->y + fig->shift_y + field_slide_y);
    *out_x = bl_pic_x(sx);
    *out_y = bl_pic_y(sy);
    return true;
}

/* Returns the ground-contact center and footprint semi-axes of a fighter for elemental residues. */
static bool fighter_residue_footprint(u8 f, float *out_x, float *out_y,
                                      float *out_rx, float *out_ry)
{
    if (f >= FIGHTERS || !figures[f].present || figures[f].hiding != FIGURE_SEEN) {
        return false;
    }
    int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    if (ls_battle_figure_bounds(f, &min_x, &max_x, &min_y, &max_y)) {
        float cx = 0.5f * (float)(min_x + max_x + 1);
        float fy = (float)(max_y + 1 - figures[f].shift_y);
        float w = (float)(max_x - min_x + 1);
        float rx = ls_clampf(w * 0.64f, 14.0f, 25.0f);
        *out_x = bl_pic_x(cx);
        *out_y = bl_pic_y(fy) - 0.5f;
        *out_rx = rx;
        *out_ry = rx * 0.43f;
        return true;
    }
    float bx = 0.0f, by = 0.0f;
    if (fighter_base_pic(f, &bx, &by)) {
        *out_x = bx;
        *out_y = by - 2.0f;
        *out_rx = 16.0f;
        *out_ry = 6.5f;
        return true;
    }
    return false;
}

/* Maps active battle techniques to elemental ground residue decals (Ice, Fire, Lightning, Water). */
static uint8_t active_action_residue_kind(const SpellPalette *pal)
{
    if (pal == NULL || battle_action.kind != ACTION_TECHNIQUE) {
        return BATTLE_RESIDUE_NONE;
    }
    if (pal->kind == SPELL_KIND_FIRE) {
        return BATTLE_RESIDUE_FIRE;
    }
    if (pal->kind == SPELL_KIND_LIGHTNING) {
        return BATTLE_RESIDUE_LIGHTNING;
    }
    if (pal->kind == SPELL_KIND_SHADOW) {
        return BATTLE_RESIDUE_SHADOW;
    }
    if (pal->kind == SPELL_KIND_ICE) {
        if (!is_enemy(battle_action.actor)) {
            if (battle_action.number > 0 && battle_action.number < TECHNIQUE_RECORDS
                && technique_records != NULL) {
                const TechniqueRecord *tr = &technique_records[battle_action.number];
                for (int i = 0; i < STEPS; i++) {
                    if (tr->characters[i] == MARLE || tr->characters[i] == MAGUS) {
                        return BATTLE_RESIDUE_ICE;
                    }
                }
            }
            /* Frog's Water / Water 2 / Spire / Bubble Hit (without Marle or Magus) are Water. */
            return BATTLE_RESIDUE_WATER;
        }
        return BATTLE_RESIDUE_ICE;
    }
    return BATTLE_RESIDUE_NONE;
}

static void add_residue_light(uint8_t kind, float x, float y, float radius, float duration)
{
    int slot = -1;
    for (int i = 0; i < BATTLE_RESIDUE_LIGHTS_MAX; i++) {
        if (bstate.res_lights[i].active && bstate.res_lights[i].kind == kind) {
            float dx = bstate.res_lights[i].x - x;
            float dy = bstate.res_lights[i].y - y;
            if (dx * dx + dy * dy <= 18.0f * 18.0f) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        for (int i = 0; i < BATTLE_RESIDUE_LIGHTS_MAX; i++) {
            if (!bstate.res_lights[i].active) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        float oldest = -1.0f;
        slot = 0;
        for (int i = 0; i < BATTLE_RESIDUE_LIGHTS_MAX; i++) {
            if (bstate.res_lights[i].timer > oldest) {
                oldest = bstate.res_lights[i].timer;
                slot = i;
            }
        }
    }
    bstate.res_lights[slot] = (BattleResidueLight){
        .active = true,
        .kind = kind,
        .x = x,
        .y = y,
        .radius = radius,
        .timer = 0.0f,
        .duration = duration
    };
}

/* Computes a smooth 0..1 drama tier from native party TechniqueRecord data. */
static float compute_party_tech_tier(u8 tech_num, const TechniqueRecord *tr,
                                     bool has_elem, bool heals)
{
    if (tr == NULL) {
        return 0.25f;
    }

    int casters = 1;
    if (tech_num >= FIRST_TRIPLE_TECHNIQUE) {
        casters = 3;
    } else if (tech_num >= FIRST_PAIR_TECHNIQUE) {
        casters = 2;
    }

    int mp_total = 0;
    for (int i = 0; i < STEPS; i++) {
        if (tr->characters[i] != CHARACTER_NONE) {
            mp_total += (int)tr->costs[i];
        }
    }
    if (mp_total == 0) {
        mp_total = (int)tr->costs[0];
    }

    u8 reach_kind = (u8)(tr->reach & REACH_KIND);
    bool aoe = (tr->area != 0)
            || (reach_kind == REACH_OTHER_SIDE)
            || (reach_kind == REACH_WHOLE_PARTY)
            || (reach_kind == REACH_OWN_SIDE);

    float tier;
    if (casters == 3) {
        /* Triple techs: rich showcase drama, still never crushing or blown out. */
        float mp_u = ls_clampf(((float)mp_total - 10.0f) / 36.0f, 0.0f, 1.0f);
        tier = bl_lerpf(0.80f, 0.98f, mp_u);
    } else if (casters == 2) {
        /* Dual techs: clearly more expressive than low-MP singles, scaling with combined MP. */
        float mp_u = ls_clampf(((float)mp_total - 2.0f) / 26.0f, 0.0f, 1.0f);
        tier = bl_lerpf(0.48f, 0.86f, mp_u) + (aoe ? 0.05f : 0.0f);
    } else {
        /* Single techs: cheap 1-2 MP starters stay subtle; 8 MP Tier-2 moderate; 15-20 MP dramatic. */
        if (mp_total <= 2) {
            tier = 0.20f;
        } else if (mp_total <= 6) {
            tier = bl_lerpf(0.24f, 0.44f, ((float)mp_total - 2.0f) / 4.0f);
        } else if (mp_total <= 12) {
            tier = bl_lerpf(0.44f, 0.68f, ((float)mp_total - 6.0f) / 6.0f);
        } else {
            tier = bl_lerpf(0.68f, 0.88f, ls_clampf(((float)mp_total - 12.0f) / 8.0f, 0.0f, 1.0f));
        }
        if (aoe && mp_total >= 4) {
            tier += 0.06f;
        }
        if (!has_elem && !heals) {
            tier -= 0.06f;
        }
    }

    if (heals) {
        /* Keep healing bright and restorative rather than gloomy. */
        tier *= 0.80f;
    }
    return ls_clampf(tier, 0.12f, 1.00f);
}

/* Computes a smooth 0..1 drama tier from native EnemyAttack data. */
static float compute_enemy_tech_tier(const EnemyAttack *ea, bool has_elem, bool heals)
{
    if (ea == NULL) {
        return 0.22f;
    }
    bool is_mag = has_elem || ((ea->elements & SORT_MAGIC) != 0);
    u8 reach_kind = (u8)(ea->reach & REACH_KIND);
    bool aoe = (ea->area != 0) || (reach_kind == REACH_OTHER_SIDE);
    float pow_u = ls_clampf((float)ea->step.power / 64.0f, 0.0f, 1.0f);

    float tier = (is_mag ? 0.24f : 0.12f)
               + 0.34f * pow_u
               + (aoe ? 0.16f : 0.0f)
               + (ea->special ? 0.12f : 0.0f);
    if (heals) {
        tier *= 0.78f;
    }
    return ls_clampf(tier, 0.12f, 0.86f);
}

/* Builds a tier-scaled, sprite-preserving 16-bit palette for the active battle action. */
static SpellPalette palette_for_kind(int kind, float tier, bool critical)
{
    tier = ls_clampf(tier, 0.0f, 1.0f);

    switch (kind) {
    case SPELL_KIND_FIRE:
        return (SpellPalette){
            .kind = SPELL_KIND_FIRE, .fx_elem = BATTLE_FX_FIRE,
            .tier = tier, .dramatic = true, .allow_windup = (tier >= 0.24f),
            .r = 1.00f, .g = 0.38f, .b = 0.06f,
            .core_r = 1.00f, .core_g = 0.80f, .core_b = 0.28f,
            .amb_bias_r = 0.00f, .amb_bias_g = 0.02f, .amb_bias_b = 0.08f,
            .radius = bl_lerpf(86.0f, 162.0f, tier),
            .inner_radius = bl_lerpf(8.0f, 15.0f, tier),
            .intensity = bl_lerpf(0.88f, 1.62f, tier),
            .falloff = bl_lerpf(1.96f, 1.68f, tier),
            .core_intensity = bl_lerpf(0.22f, 0.50f, tier),
            .flicker_amt = 0.72f,
            .drama_ambient_mul = bl_lerpf(0.86f, 0.46f, tier),
            .spark_rate = bl_lerpf(16.0f, 44.0f, tier)
        };

    case SPELL_KIND_LIGHTNING:
        return (SpellPalette){
            .kind = SPELL_KIND_LIGHTNING, .fx_elem = BATTLE_FX_LIGHTNING,
            .tier = tier, .dramatic = true, .allow_windup = (tier >= 0.24f),
            .r = 0.34f, .g = 0.76f, .b = 1.00f,
            .core_r = 0.84f, .core_g = 0.95f, .core_b = 1.00f,
            .amb_bias_r = 0.00f, .amb_bias_g = 0.03f, .amb_bias_b = 0.10f,
            .radius = bl_lerpf(90.0f, 168.0f, tier),
            .inner_radius = bl_lerpf(8.0f, 15.0f, tier),
            .intensity = bl_lerpf(0.86f, 1.60f, tier),
            .falloff = bl_lerpf(1.94f, 1.66f, tier),
            .core_intensity = bl_lerpf(0.20f, 0.52f, tier),
            .flicker_amt = 0.85f,
            .drama_ambient_mul = bl_lerpf(0.86f, 0.45f, tier),
            .spark_rate = bl_lerpf(18.0f, 46.0f, tier)
        };

    case SPELL_KIND_ICE:
        return (SpellPalette){
            .kind = SPELL_KIND_ICE, .fx_elem = BATTLE_FX_ICE,
            .tier = tier, .dramatic = true, .allow_windup = (tier >= 0.24f),
            .r = 0.22f, .g = 0.74f, .b = 1.00f,
            .core_r = 0.82f, .core_g = 0.96f, .core_b = 1.00f,
            .amb_bias_r = 0.00f, .amb_bias_g = 0.04f, .amb_bias_b = 0.11f,
            .radius = bl_lerpf(84.0f, 154.0f, tier),
            .inner_radius = bl_lerpf(8.0f, 14.0f, tier),
            .intensity = bl_lerpf(0.84f, 1.54f, tier),
            .falloff = bl_lerpf(1.94f, 1.68f, tier),
            .core_intensity = bl_lerpf(0.18f, 0.46f, tier),
            .flicker_amt = 0.28f,
            .drama_ambient_mul = bl_lerpf(0.88f, 0.50f, tier),
            .spark_rate = bl_lerpf(14.0f, 36.0f, tier)
        };

    case SPELL_KIND_SHADOW:
        return (SpellPalette){
            .kind = SPELL_KIND_SHADOW, .fx_elem = BATTLE_FX_SHADOW,
            .tier = tier, .dramatic = true, .allow_windup = (tier >= 0.24f),
            .r = 0.64f, .g = 0.20f, .b = 1.00f,
            .core_r = 0.90f, .core_g = 0.62f, .core_b = 1.00f,
            .amb_bias_r = 0.03f, .amb_bias_g = 0.00f, .amb_bias_b = 0.09f,
            .radius = bl_lerpf(86.0f, 160.0f, tier),
            .inner_radius = bl_lerpf(8.0f, 15.0f, tier),
            .intensity = bl_lerpf(0.90f, 1.64f, tier),
            .falloff = bl_lerpf(1.90f, 1.64f, tier),
            .core_intensity = bl_lerpf(0.22f, 0.50f, tier),
            .flicker_amt = 0.50f,
            .drama_ambient_mul = bl_lerpf(0.84f, 0.44f, tier),
            .spark_rate = bl_lerpf(15.0f, 38.0f, tier)
        };

    case SPELL_KIND_HEAL:
        return (SpellPalette){
            .kind = SPELL_KIND_HEAL, .fx_elem = BATTLE_FX_HEAL,
            .tier = tier, .dramatic = (tier >= 0.30f), .allow_windup = (tier >= 0.38f),
            .r = 0.30f, .g = 0.94f, .b = 0.56f,
            .core_r = 0.88f, .core_g = 1.00f, .core_b = 0.82f,
            .amb_bias_r = 0.01f, .amb_bias_g = 0.04f, .amb_bias_b = 0.03f,
            .radius = bl_lerpf(74.0f, 130.0f, tier),
            .inner_radius = bl_lerpf(6.0f, 12.0f, tier),
            .intensity = bl_lerpf(0.68f, 1.24f, tier),
            .falloff = bl_lerpf(2.04f, 1.78f, tier),
            .core_intensity = bl_lerpf(0.12f, 0.30f, tier),
            .flicker_amt = 0.18f,
            .drama_ambient_mul = bl_lerpf(0.94f, 0.72f, tier),
            .spark_rate = bl_lerpf(12.0f, 28.0f, tier)
        };

    case SPELL_KIND_PHYSICAL_TECH:
        return (SpellPalette){
            .kind = SPELL_KIND_PHYSICAL_TECH, .fx_elem = BATTLE_FX_PHYS_TECH,
            .tier = tier, .dramatic = (tier >= 0.32f), .allow_windup = (tier >= 0.45f),
            .r = 1.00f, .g = 0.80f, .b = 0.40f,
            .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.78f,
            .amb_bias_r = 0.01f, .amb_bias_g = 0.02f, .amb_bias_b = 0.06f,
            .radius = bl_lerpf(64.0f, 132.0f, tier),
            .inner_radius = bl_lerpf(6.0f, 12.0f, tier),
            .intensity = bl_lerpf(0.58f, 1.32f, tier),
            .falloff = bl_lerpf(2.12f, 1.76f, tier),
            .core_intensity = bl_lerpf(0.12f, 0.38f, tier),
            .flicker_amt = 0.28f,
            .drama_ambient_mul = bl_lerpf(0.95f, 0.62f, tier),
            .spark_rate = bl_lerpf(10.0f, 28.0f, tier)
        };

    case SPELL_KIND_PHYSICAL_HIT:
        return (SpellPalette){
            .kind = SPELL_KIND_PHYSICAL_HIT, .fx_elem = BATTLE_FX_PHYS_HIT,
            .tier = critical ? 0.22f : 0.08f, .dramatic = false, .allow_windup = false,
            .r = 1.00f, .g = critical ? 0.78f : 0.88f, .b = critical ? 0.30f : 0.62f,
            .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.84f,
            .radius = critical ? 84.0f : 56.0f,
            .inner_radius = 6.0f,
            .intensity = critical ? 1.08f : 0.64f,
            .falloff = 2.08f,
            .core_intensity = critical ? 0.30f : 0.12f,
            .flicker_amt = 0.15f,
            .drama_ambient_mul = 1.00f,
            .spark_rate = 0.0f
        };

    default:
        return (SpellPalette){ .kind = SPELL_KIND_NONE };
    }
}

/* Classifies the physical ground material of the active Chrono Trigger battle stage
   via exact special-room overrides and the game's 54 active place tile sets. */
static uint8_t battle_ground_surface(u16 place)
{
    /* Special places that share a tile set with another material. */
    if (place == 0x1D1) {
        return BATTLE_SURFACE_STONE;    /* Spekkio's room (stone tile floor inside End of Time ts 10) */
    }
    if (place == 0x110) {
        return BATTLE_SURFACE_DIRT;     /* Mystic Mountains rocky dirt trail (shares ts 20) */
    }
    if ((place >= 0x141 && place <= 0x147) || (place >= 0x151 && place <= 0x154)) {
        return BATTLE_SURFACE_ETHEREAL; /* Enhasa / Zeal floating sky halls */
    }

    if (place_records != NULL && place < PLACES) {
        u8 ts = place_records[place].tile_set;
        switch (ts) {
        /* Lush grass, forests, meadows, canyons, sunlit shrines */
        case 3:  case 14: case 20: case 45:
            return BATTLE_SURFACE_GRASS;

        /* Wooden houses, inns, piers, Zenan Bridge, timber scaffolding */
        case 2:  case 5:  case 13: case 19: case 34: case 38:
            return BATTLE_SURFACE_WOOD;

        /* Dirt, earth, sand, rubble ruins, caverns, wasteland ridges */
        case 7:  case 12: case 15: case 22: case 27: case 41: case 48: case 49: case 52:
            return BATTLE_SURFACE_DIRT;

        /* Metal domes, factory grates, Geno Dome, Blackbird decks & wing, Epoch hangar */
        case 6:  case 9:  case 24: case 25: case 26: case 31: case 39: case 42: case 43:
            return BATTLE_SURFACE_METAL;

        /* Snowfields & frozen terrain (12,000 B.C. snowy surface, Death Peak) */
        case 8:  case 40: case 47:
            return BATTLE_SURFACE_ICE_SNOW;

        /* End of Time, cloud summits, Black Omen space/astral rift, Lavos Core, Time Warp */
        case 10: case 21: case 23: case 29: case 46: case 53:
            return BATTLE_SURFACE_ETHEREAL;

        /* Cobblestone plazas, castles, cathedral, prisons, sewers, temples, ruins */
        case 0:  case 1:  case 4:  case 11: case 17: case 18: case 28: case 30:
        case 32: case 33: case 35: case 36: case 37: case 44: case 50: case 51:
        default:
            return BATTLE_SURFACE_STONE;
        }
    }
    return BATTLE_SURFACE_STONE;
}

static int classify_element_bits(u8 elements, bool heals, bool magic_fallback)
{
    if (elements & 0x10) return SPELL_KIND_FIRE;
    if (elements & 0x80) return SPELL_KIND_LIGHTNING;
    if (elements & 0x20) return SPELL_KIND_ICE;
    if (elements & 0x40) return SPELL_KIND_SHADOW;
    if (heals) return SPELL_KIND_HEAL;
    return magic_fallback ? SPELL_KIND_PHYSICAL_TECH : SPELL_KIND_NONE;
}

static SpellPalette classify_active_action(void)
{
    if (!action_show.playing || battle_action.kind == ACTION_NOTHING) {
        return palette_for_kind(SPELL_KIND_NONE, 0.0f, false);
    }

    if (battle_action.kind == ACTION_TECHNIQUE) {
        if (!is_enemy(battle_action.actor)) {
            if (battle_action.number == 0 || battle_action.number >= TECHNIQUE_RUNS_AWAY) {
                return palette_for_kind(SPELL_KIND_NONE, 0.0f, false);
            }
            if (battle_action.number < TECHNIQUE_RECORDS && technique_records != NULL) {
                const TechniqueRecord *tr = &technique_records[battle_action.number];
                u8 elem_bits = (u8)(tr->elements & ELEMENT_BITS);
                bool heals = (tr->reach & REACH_HEALS) != 0;
                int kind = classify_element_bits(elem_bits, heals, true);
                float tier = compute_party_tech_tier(battle_action.number, tr, elem_bits != 0, heals);
                return palette_for_kind(kind, tier, battle_action.critical);
            }
            return palette_for_kind(SPELL_KIND_PHYSICAL_TECH, 0.22f, battle_action.critical);
        } else {
            if (battle_action.number < ENEMY_TECHNIQUES && enemy_techniques != NULL) {
                const EnemyAttack *ea = &enemy_techniques[battle_action.number];
                u8 elem_bits = (u8)(ea->elements & ELEMENT_BITS);
                bool heals = (ea->reach & REACH_HEALS) != 0;
                bool is_mag = (ea->elements & SORT_MAGIC) != 0;
                int kind = classify_element_bits(elem_bits, heals, is_mag);
                if (kind == SPELL_KIND_NONE) {
                    /* Mundane non-magical enemy attacks (e.g., Rock Throw, Bite, Tackle)
                       should not emit a glowing spell light in flight; only flash on impact. */
                    return palette_for_kind(SPELL_KIND_PHYSICAL_HIT,
                                            battle_action.critical ? 0.22f : 0.08f,
                                            battle_action.critical);
                }
                float tier = compute_enemy_tech_tier(ea, elem_bits != 0, heals);
                return palette_for_kind(kind, tier, battle_action.critical);
            }
            return palette_for_kind(SPELL_KIND_PHYSICAL_HIT,
                                    battle_action.critical ? 0.22f : 0.08f,
                                    battle_action.critical);
        }
    }

    if (battle_action.kind == ACTION_ITEM) {
        return palette_for_kind(SPELL_KIND_HEAL, 0.14f, false);
    }

    if (battle_action.kind == ACTION_ATTACK) {
        return palette_for_kind(SPELL_KIND_PHYSICAL_HIT,
                                battle_action.critical ? 0.22f : 0.08f,
                                battle_action.critical);
    }

    return palette_for_kind(SPELL_KIND_NONE, 0.0f, false);
}

/* Estimates 0..1 full-screen whiteout intensity from SNES fixed-color additive tint
   and BG palette fade (e.g., Luminaire / Flare / Napalm screen flashes) so cast shadows
   fade smoothly out instead of carving dark gray silhouettes onto a bright white flash. */
static float compute_battle_whiteout(void)
{
    float tint_w = 0.0f;
    if (!battle_look.with_sub && !battle_look.subtract
        && battle_look.math_layers != 0 && battle_look.tint.strength > 0) {
        int ch = ((battle_look.tint.parts & TINT_RED) ? 1 : 0)
               + ((battle_look.tint.parts & TINT_GREEN) ? 1 : 0)
               + ((battle_look.tint.parts & TINT_BLUE) ? 1 : 0);
        if (ch >= 2) {
            float str = (float)battle_look.tint.strength / 31.0f;
            float cf = (float)ch / 3.0f;
            tint_w = ls_clampf((str * cf - 0.35f) / 0.45f, 0.0f, 1.0f);
        }
    }

    /* Sample battle BG palette lines 2..7 (indices 32..127, skipping index 0 of each row). */
    float luma_sum = 0.0f;
    int luma_n = 0;
    for (unsigned idx = 32; idx < 128; idx++) {
        if ((idx & 15u) == 0) {
            continue;
        }
        u16 c = shown_colours[idx];
        float r = (float)(c & 31u) / 31.0f;
        float g = (float)((c >> 5) & 31u) / 31.0f;
        float b = (float)((c >> 10) & 31u) / 31.0f;
        luma_sum += 0.299f * r + 0.587f * g + 0.114f * b;
        luma_n++;
    }
    float avg_luma = (luma_n > 0) ? (luma_sum / (float)luma_n) : 0.0f;
    float pal_w = ls_clampf((avg_luma - 0.62f) / 0.24f, 0.0f, 1.0f);

    return (tint_w > pal_w) ? tint_w : pal_w;
}

/* Returns true if fighter f is in the active action's target list. */
static bool is_action_target(u8 f)
{
    for (unsigned i = 0; i < FIGHTERS && action_show.targets[i] != FIGHTER_NONE; i++) {
        if (action_show.targets[i] == f) {
            return true;
        }
    }
    return false;
}

/* Counts how many result pages inflict HP loss on fighter f (0 on miss/heal). */
static int fighter_hp_loss_pages(u8 f)
{
    if (f >= FIGHTERS) {
        return 0;
    }
    int pages = 0;
    for (unsigned p = 0; p < SHOWN_PAGES; p++) {
        if (shown_points[p][f].kind == POINTS_HP_LOSS) {
            pages++;
        }
    }
    return pages;
}

/* Returns true if the current impact page represents a pure miss with no hit/heal landing. */
static bool current_impact_all_missed(void)
{
    unsigned page = action_show.number_page;
    if (page >= SHOWN_PAGES) {
        return false;
    }
    bool saw_any = false;
    for (unsigned f = 0; f < FIGHTERS; f++) {
        u8 pk = shown_points[page][f].kind;
        if (pk == POINTS_NONE) {
            continue;
        }
        saw_any = true;
        if (pk != POINTS_MISS) {
            return false;
        }
    }
    return saw_any;
}

/* Adds or clusters a spell anchor (merges points within merge_dist dots into one coherent light). */
static void add_clustered_anchor(SpellAnchor anchors[BATTLE_ANCHORS_MAX], int *count,
                                 float x, float y, float scale, bool casts_shadows,
                                 bool is_impact, bool is_windup, float merge_dist)
{
    float m2 = merge_dist * merge_dist;
    for (int i = 0; i < *count; i++) {
        float dx = anchors[i].x - x;
        float dy = anchors[i].y - y;
        if (dx * dx + dy * dy <= m2) {
            anchors[i].x = 0.5f * (anchors[i].x + x);
            anchors[i].y = 0.5f * (anchors[i].y + y);
            if (scale > anchors[i].scale) anchors[i].scale = scale;
            anchors[i].casts_shadows = anchors[i].casts_shadows || casts_shadows;
            anchors[i].is_impact = anchors[i].is_impact || is_impact;
            anchors[i].is_windup = anchors[i].is_windup && is_windup;
            return;
        }
    }
    if (*count < BATTLE_ANCHORS_MAX) {
        anchors[(*count)++] = (SpellAnchor){
            .x = x, .y = y, .scale = scale,
            .casts_shadows = casts_shadows, .is_impact = is_impact,
            .is_windup = is_windup
        };
    }
}

/* Collects live screen-space positions of active battle Tech/Magic visual effects. */
static bool effect_piece_has_pixels(unsigned tile)
{
    if (battle_sprite_tiles.tiles == NULL) {
        return true;
    }
    unsigned block = tile & ~0xFFu;
    unsigned row = (tile >> 4) & 0xFu;
    unsigned col = tile & 0xFu;
    unsigned sub[4] = {
        block | (row << 4) | col,
        block | (row << 4) | ((col + 1u) & 0xFu),
        block | (((row + 1u) & 0xFu) << 4) | col,
        block | (((row + 1u) & 0xFu) << 4) | ((col + 1u) & 0xFu)
    };
    for (int q = 0; q < 4; q++) {
        if (sub[q] >= battle_sprite_tiles.count) {
            continue;
        }
        const u8 *dots = &battle_sprite_tiles.tiles[sub[q]].dots[0][0];
        for (int k = 0; k < 64; k++) {
            if (dots[k] != 0) {
                return true;
            }
        }
    }
    return false;
}

static bool effect_sprite_is_listed(const EffectSprite *ef)
{
    for (unsigned fig = 0; fig < FIGHTERS; fig++) {
        if (!figures[fig].present || figures[fig].sprite_count == 0) {
            continue;
        }
        u8 ord = ef->order[fig];
        if (ord == ORDER_BEFORE || ord == ORDER_BEHIND) {
            return true;
        }
    }
    return false;
}

static int collect_spell_anchors(const SpellPalette *pal, bool allow_windup,
                                 SpellAnchor anchors[BATTLE_ANCHORS_MAX],
                                 bool *out_has_visual)
{
    int count = 0;
    *out_has_visual = false;
    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);

    /* 1. Active effect sprites (fireballs, flame toss, slash arcs, lightning sparks, etc.).
       Individual effect sprites illuminate without casting separate competing shadows;
       a single damped focal anchor casts clean unified radial shadows below.
       Skip hidden/unlisted sprites and blank dummy frames (e.g. Water 2's invisible
       post-bubble mover frame) so lights and trails only track visible sprite pixels. */
    if (!action_show.numbers_shown) {
        for (unsigned n = 0; n < EFFECT_SPRITES; n++) {
            const EffectSprite *ef = &effect_sprites[n];
            if (!ef->shown || ef->play.frames_left == 0 || !effect_sprite_is_listed(ef)) {
                continue;
            }
            const EffectLayout *layout = effect_layout(action_look.layouts, ef->picture);
            if (layout == NULL || layout->count == 0 || effect_pieces == NULL) {
                continue;
            }
            float bx = (float)(sprite_mover(n)->x + ef->shift_x + field_slide_x);
            float by = (float)(sprite_mover(n)->y + ef->shift_y + field_slide_y);
            float sx_sum = 0.0f, sy_sum = 0.0f;
            unsigned vis_count = 0;
            for (unsigned i = 0; i < layout->count; i++) {
                const EffectPiece *pc = &effect_pieces[layout->first + i];
                if (!effect_piece_has_pixels((unsigned)(EFFECT_TILES + pc->tile))) {
                    continue;
                }
                sx_sum += bx + (float)pc->x + 8.0f;
                sy_sum += by + (float)pc->y + 8.0f;
                vis_count++;
            }
            if (vis_count == 0) {
                continue;
            }
            float cx = sx_sum / (float)vis_count;
            float cy = sy_sum / (float)vis_count;

            float px = bl_pic_x(cx);
            float py = bl_pic_y(cy);
            if (px < -48.0f || px > pic_w + 48.0f || py < -48.0f || py > pic_h + 48.0f) {
                continue;
            }
            float sc = (vis_count >= 4) ? 1.08f : 0.96f;
            add_clustered_anchor(anchors, &count, px, py, sc, false, false, false, 30.0f);
            *out_has_visual = true;
        }
    }

    /* 2. Active layer-3 screen effects (Fire, Fire 2, Lightning, Ice, Luminaire, Dark Bomb, etc.). */
    if (screen_effect.running) {
        bool found_shape = false;
        for (int i = 0; i < 2; i++) {
            if (screen_circles[i].radius > 2) {
                float px = bl_pic_x((float)(screen_circles[i].x + field_slide_x));
                float py = bl_pic_y((float)(screen_circles[i].y + field_slide_y));
                if (px >= -48.0f && px <= pic_w + 48.0f && py >= -48.0f && py <= pic_h + 48.0f) {
                    float sc = ls_clampf(0.84f + (float)screen_circles[i].radius / 96.0f, 0.88f, 1.24f);
                    add_clustered_anchor(anchors, &count, px, py, sc, false, true, false, 36.0f);
                    found_shape = true;
                    *out_has_visual = true;
                }
            }
        }
        if (!found_shape) {
            for (int i = 0; i < 2; i++) {
                if (screen_triangles[i].scale > 8
                    || (bstate.tri_active[i]
                        && (screen_triangles[i].x != 0 || screen_triangles[i].y != 0))) {
                    float px = bl_pic_x((float)(screen_triangles[i].x + field_slide_x));
                    float py = bl_pic_y((float)(screen_triangles[i].y + field_slide_y));
                    if (px >= -48.0f && px <= pic_w + 48.0f && py >= -48.0f && py <= pic_h + 48.0f) {
                        add_clustered_anchor(anchors, &count, px, py, 1.10f, false, true, false, 36.0f);
                        found_shape = true;
                        *out_has_visual = true;
                    }
                }
            }
        }
        /* Fallback for layer-3 spells without an active circle/triangle yet:
           prefer the script's own effect point (action_show.points[], e.g. Crono during
           Luminaire's converging beams, or the enemy target during Lightning/Fire/Ice)
           before falling back to target centroid, so sparks never jump to enemies early. */
        if (!found_shape && screen_effect.layers_taken) {
            bool used_point = false;
            for (int pass = 0; pass < 2 && !used_point; pass++) {
                for (unsigned p = 0; p < ACTION_POINTS; p++) {
                    if (pass == 0 && action_show.point_ties[p] == 0) {
                        continue;
                    }
                    Point pt = action_show.points[p];
                    if (pt.x == 0 && pt.y == 0) {
                        continue;
                    }
                    if (pt.x < 12 || pt.x > SCREEN_WIDTH - 12
                        || pt.y < 12 || pt.y > SCREEN_LINES - 12) {
                        continue;
                    }
                    float px = bl_pic_x((float)(pt.x + field_slide_x));
                    float py = bl_pic_y((float)(pt.y + field_slide_y));
                    add_clustered_anchor(anchors, &count, px, py, 1.06f, false, true, false, 40.0f);
                    *out_has_visual = true;
                    used_point = true;
                    break;
                }
            }
            if (!used_point) {
                bool has_map = false;
                for (int q = 0; q < 4; q++) {
                    if (screen_effect.shown_map[q] != MAP_NONE) {
                        has_map = true;
                        break;
                    }
                }
                if (has_map) {
                    float tx = 0.0f, ty = 0.0f;
                    int n_targets = 0;
                    for (unsigned i = 0; i < FIGHTERS && action_show.targets[i] != FIGHTER_NONE; i++) {
                        float fx, fy;
                        if (fighter_body_pic(action_show.targets[i], &fx, &fy)) {
                            tx += fx;
                            ty += fy;
                            n_targets++;
                        }
                    }
                    if (n_targets > 0) {
                        add_clustered_anchor(anchors, &count, tx / (float)n_targets, ty / (float)n_targets,
                                             1.12f, false, true, false, 40.0f);
                        *out_has_visual = true;
                    } else {
                        float fx, fy;
                        if (fighter_body_pic(battle_action.main_target, &fx, &fy)) {
                            add_clustered_anchor(anchors, &count, fx, fy, 1.08f, false, true, false, 40.0f);
                            *out_has_visual = true;
                        }
                    }
                }
            }
        }
    }

    /* 3. Caster hand-charge glow during mid/high-tier magic wind-up (strictly BEFORE
       the live spell visual fires so it never re-appears after the spell finishes). */
    if (count == 0 && allow_windup && pal->allow_windup
        && !action_show.numbers_shown && action_show.frames >= 3) {
        float ax, ay;
        if (fighter_base_pic(action_show.actor, &ax, &ay)) {
            float tx, ty;
            float ox = 0.0f, oy = -10.0f;
            if (fighter_base_pic(battle_action.main_target, &tx, &ty)) {
                float dx = tx - ax;
                float dy = ty - ay;
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist > 4.0f) {
                    /* Offset slightly toward target so the caster throws a subtle back-shadow. */
                    ox = (dx / dist) * 12.0f;
                    oy = (dy / dist) * 8.0f - 8.0f;
                }
            }
            float ramp = ls_clampf((float)action_show.frames / 12.0f, 0.30f, 1.0f);
            float w_scale = bl_lerpf(0.56f, 0.84f, pal->tier) * ramp;
            add_clustered_anchor(anchors, &count, ax + ox, ay + oy, w_scale, false, false, true, 24.0f);
        }
    }

    return count;
}

static void emit_spell_pixels(const SpellPalette *pal, float x, float y, int count,
                              bool impact, bool critical,
                              bool directional, float dir_x, float dir_y)
{
    if (pal->fx_elem == BATTLE_FX_NONE) {
        return;
    }
    /* Water techs (Frog's Water / Water 2 / Spire / Bubble Hit) share SNES Ice
       element 0x20, but frosty ice-crystal sparkles do not fit a water tech;
       dedicated water splash droplets, puddles, ripples, and wet drips handle it. */
    if (active_action_residue_kind(pal) == BATTLE_RESIDUE_WATER) {
        return;
    }
    BattleFxBurst b = {
        .x = x, .y = y,
        .spread = 0.0f,
        .elem = pal->fx_elem,
        .tier = pal->tier,
        .impact = impact,
        .critical = critical,
        .directional = directional,
        .dir_x = dir_x,
        .dir_y = dir_y,
        .count = count
    };
    lighting_particles_battle_burst(&b);
}

/* Computes unit strike direction from attacker to target (fallback: horizontal toward target side). */
static void compute_strike_dir(u8 attacker, u8 target, float tx, float ty,
                               float *out_dx, float *out_dy)
{
    float ax = 0.0f, ay = 0.0f;
    if (fighter_body_pic(attacker, &ax, &ay)) {
        float dx = tx - ax;
        float dy = ty - ay;
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 4.0f) {
            *out_dx = dx / len;
            *out_dy = dy / len;
            return;
        }
    }
    *out_dx = is_enemy(target) ? 1.0f : -1.0f;
    *out_dy = -0.15f;
}

/* Triggers a short, snappy, presentation-only directional impact micro-shake. */
static void trigger_impact_shake(float dx, float dy, float mag, float duration)
{
    /* Never stack on top of Chrono Trigger's own native battle screen shake. */
    if (screen_shake.across.on || screen_shake.down.on) {
        return;
    }
    if (mag >= bstate.shake_mag || bstate.shake_timer >= bstate.shake_duration * 0.5f) {
        bstate.shake_dir_x = dx;
        bstate.shake_dir_y = dy;
        bstate.shake_mag = mag;
        bstate.shake_timer = 0.0f;
        bstate.shake_duration = duration;
    }
}

/* Advances the presentation-only micro-shake and returns integer SNES dot offset. */
static void step_impact_shake(float dt, int8_t *out_sx, int8_t *out_sy)
{
    *out_sx = 0;
    *out_sy = 0;
    if (bstate.shake_duration <= 0.001f || bstate.shake_timer >= bstate.shake_duration) {
        bstate.shake_mag = 0.0f;
        return;
    }
    if (screen_shake.across.on || screen_shake.down.on) {
        bstate.shake_timer = bstate.shake_duration;
        bstate.shake_mag = 0.0f;
        return;
    }

    int frame = (int)floorf(bstate.shake_timer * 60.0f);
    bstate.shake_timer += dt;

    /* Quantized 2-frame impact recoil cadence:
       frames 0-1: +mag directional punch
       frames 2-3: -1 counter-recoil (for heavy/critical)
       frames 4-5: +1 crisp settle (critical only) */
    float amp = 0.0f;
    if (frame < 2) {
        amp = bstate.shake_mag;
    } else if (frame < 4) {
        amp = (bstate.shake_mag >= 1.3f) ? -1.0f : -0.65f;
    } else if (frame < 6 && bstate.shake_mag >= 1.8f) {
        amp = 1.0f;
    }

    if (fabsf(amp) < 0.5f) {
        return;
    }

    int sx = (int)lroundf(bstate.shake_dir_x * amp);
    int sy = (int)lroundf(bstate.shake_dir_y * amp * 0.70f);
    /* Guarantee at least 1 dot along the dominant axis on active kick frames. */
    if (sx == 0 && sy == 0) {
        float sgn = (amp >= 0.0f) ? 1.0f : -1.0f;
        if (fabsf(bstate.shake_dir_x) >= fabsf(bstate.shake_dir_y)) {
            sx = (int)((bstate.shake_dir_x >= 0.0f ? 1.0f : -1.0f) * sgn);
        } else {
            sy = (int)((bstate.shake_dir_y >= 0.0f ? 1.0f : -1.0f) * sgn);
        }
    }
    if (sx < -2) sx = -2; else if (sx > 2) sx = 2;
    if (sy < -2) sy = -2; else if (sy > 2) sy = 2;
    *out_sx = (int8_t)sx;
    *out_sy = (int8_t)sy;
}

static void push_spell_light(nshvc_point_light *lights, uint32_t *light_count,
                             const SpellPalette *pal, float x, float y,
                             float scale, float intensity_mul, bool casts_shadows, double t)
{
    if (*light_count >= NSHVC_LIGHTS_MAX || intensity_mul <= 0.01f) {
        return;
    }

    /* Quantize battle flicker & shimmer to 15 FPS so combat lighting matches the
       native 16-bit cadence of field fire, Sanctum flames, and Time Gates. */
    double t15 = floor(t * 15.0) / 15.0;
    int tick15 = (int)floor(t * 15.0);

    float flk = 1.0f;
    float shm = 1.0f;
    float lr = pal->r, lg = pal->g, lb = pal->b;

    if (pal->kind == SPELL_KIND_LIGHTNING) {
        /* Stepped electric crackle: brief crisp peaks without blurry 60 Hz buzz. */
        static const float crackle[8] = { 1.12f, 0.90f, 1.16f, 0.96f, 0.86f, 1.14f, 0.94f, 1.04f };
        float c = crackle[tick15 & 7];
        flk = bl_lerpf(1.0f, c, pal->flicker_amt);
        shm = (c > 1.08f) ? 1.38f : 0.88f;
    } else if (pal->flicker_amt > 0.01f) {
        float w = 0.06f * sinf((float)t15 * 9.5f)
                + 0.04f * sinf((float)t15 * 19.2f + 1.2f);
        flk = 1.0f + w * pal->flicker_amt;
        shm = ls_clampf(1.0f + 0.30f * sinf((float)t15 * 14.0f) * pal->flicker_amt, 0.72f, 1.42f);

        /* Subtle warm-surge amber lift for fire spells, matching campfire warmth. */
        if (pal->kind == SPELL_KIND_FIRE && flk > 1.01f) {
            float surge = ls_clampf((flk - 1.0f) / 0.09f, 0.0f, 1.0f) * 0.28f;
            lr = bl_lerpf(lr, pal->core_r, surge);
            lg = bl_lerpf(lg, pal->core_g, surge);
            lb = bl_lerpf(lb, pal->core_b, surge);
        }
    }

    float rad = pal->radius * scale * (0.97f + 0.03f * flk);
    lights[(*light_count)++] = (nshvc_point_light){
        .x = x, .y = y,
        .radius = rad,
        .inner_radius = pal->inner_radius * scale,
        .r = lr, .g = lg, .b = lb,
        .intensity = pal->intensity * intensity_mul * flk,
        .falloff = pal->falloff,
        .casts_shadows = casts_shadows ? 1 : 0,
        .flags = 0,
        .shape = NSHVC_LIGHT_POINT,
        .shimmer = shm
    };

    if (pal->core_intensity > 0.01f && *light_count < NSHVC_LIGHTS_MAX) {
        lights[(*light_count)++] = (nshvc_point_light){
            .x = x, .y = y,
            .radius = rad * 0.32f,
            .inner_radius = pal->inner_radius * scale * 0.60f,
            .r = pal->core_r, .g = pal->core_g, .b = pal->core_b,
            .intensity = pal->core_intensity * intensity_mul * flk,
            .falloff = pal->falloff + 0.45f,
            .casts_shadows = 0,
            .flags = NSHVC_PLIGHT_CORE,
            .shape = NSHVC_LIGHT_POINT,
            .shimmer = shm
        };
    }
}

void lighting_battle_reset(void)
{
    memset(&bstate, 0, sizeof bstate);
    bstate.last_t = -1.0;
}

void lighting_battle_apply(nshvc_lighting *L,
                           nshvc_point_light *lights, uint32_t *light_count,
                           nshvc_shadow_caster *shadows, uint32_t shadow_count,
                           const LightingGlobal *G, double t)
{
    if (L == NULL || lights == NULL || light_count == NULL || G == NULL) {
        return;
    }

    double dt = (bstate.last_t >= 0.0 && t >= bstate.last_t) ? (t - bstate.last_t) : (1.0 / 60.0);
    if (dt > 0.1) dt = 0.1;
    bstate.last_t = t;

    SpellPalette pal = classify_active_action();
    SpellAnchor anchors[BATTLE_ANCHORS_MAX];
    int anchor_count = 0;

    bool is_phys_hit = (pal.kind == SPELL_KIND_PHYSICAL_HIT);
    bool is_phys_tech = (pal.kind == SPELL_KIND_PHYSICAL_TECH);
    bool is_phys = is_phys_hit || is_phys_tech;
    bool enemy_atk = is_enemy(action_show.actor);

    /* Reset per-action tracking whenever a new battle action begins. */
    if (action_show.playing
        && (!bstate.prev_playing || action_show.frames < bstate.prev_action_frames)) {
        bstate.sh_valid = false;
        bstate.action_had_visual = false;
        bstate.action_had_contact = false;
        bstate.aura_released = false;
        bstate.aura_accum = 0.0f;
        bstate.aura_pulse_accum = 0.85f;
        bstate.aura_phase = 0.0f;
        for (int i = 0; i < 2; i++) {
            bstate.start_tri[i] = screen_triangles[i];
            bstate.tri_active[i] = false;
        }
        for (unsigned f = 0; f < FIGHTERS; f++) {
            bool visible = figures[f].present && figures[f].hiding == FIGURE_SEEN;
            bstate.prev_hit_pal[f] = visible && (figures[f].palette == PALETTE_ROUND);
            bstate.prev_shake_frames[f] = visible ? figures[f].shake.frames : 0;
            bstate.contact_triggered[f] = false;
            bstate.hit_cooldown[f] = 0.0f;
        }
    }

    if (action_show.playing && screen_effect.running) {
        for (int i = 0; i < 2; i++) {
            if (!bstate.tri_active[i]
                && memcmp(&screen_triangles[i], &bstate.start_tri[i], sizeof(ScreenTriangle)) != 0) {
                bstate.tri_active[i] = true;
            }
        }
    }

    bool has_live_visual = false;
    bool prev_had_visual = bstate.action_had_visual;
    bool spell_live = (pal.kind != SPELL_KIND_NONE) && !is_phys_hit && !action_show.numbers_shown;
    if (spell_live) {
        anchor_count = collect_spell_anchors(&pal, !bstate.action_had_visual,
                                             anchors, &has_live_visual);
        if (has_live_visual) {
            bstate.action_had_visual = true;
        }
    }
    float whiteout = compute_battle_whiteout();
    bool screen_engulfed = (whiteout > 0.25f)
                        || (screen_effect.running
                            && (screen_circles[0].radius >= 120 || screen_circles[1].radius >= 120));

    /* Subtle magical caster aura particles during spell wind-up (magical techs only). */
    bool is_magic_tech = (battle_action.kind == ACTION_TECHNIQUE)
        && (pal.kind == SPELL_KIND_FIRE || pal.kind == SPELL_KIND_LIGHTNING
            || pal.kind == SPELL_KIND_ICE || pal.kind == SPELL_KIND_SHADOW
            || pal.kind == SPELL_KIND_HEAL);
    uint8_t aura_style = is_magic_tech ? select_magic_aura_style(&pal) : BATTLE_AURA_NONE;
    u8 aura_casters[3] = { FIGHTER_NONE, FIGHTER_NONE, FIGHTER_NONE };
    int aura_caster_n = 0;
    if (action_show.playing && aura_style != BATTLE_AURA_NONE) {
        if (fighter_uses_magic_aura(action_show.actor)) {
            aura_casters[aura_caster_n++] = action_show.actor;
        }
        for (int i = 0; i < 2; i++) {
            u8 p = battle_action.partners[i];
            if (p != action_show.actor && aura_caster_n < 3 && fighter_uses_magic_aura(p)) {
                aura_casters[aura_caster_n++] = p;
            }
        }
        if (aura_caster_n == 0) {
            aura_style = BATTLE_AURA_NONE;
        }
    }
    if (action_show.playing && aura_style != BATTLE_AURA_NONE
        && !action_show.numbers_shown && action_show.frames >= 2 && whiteout < 0.25f) {
        bstate.aura_phase += (float)dt;
        if (!bstate.action_had_visual) {
            float rate_mul = enemy_atk ? 0.70f : 1.0f;

            /* Ground concentric ki pulse halo (both low-MP Form 4 and high-MP/combo Form 5). */
            float pulse_rate = (aura_style == BATTLE_AURA_COMBO)
                             ? bl_lerpf(3.6f, 4.8f, pal.tier)
                             : bl_lerpf(3.8f, 5.2f, pal.tier);
            bstate.aura_pulse_accum += pulse_rate * rate_mul * (float)dt;
            if (bstate.aura_pulse_accum >= 1.0f) {
                bstate.aura_pulse_accum -= floorf(bstate.aura_pulse_accum);
                for (int c = 0; c < aura_caster_n; c++) {
                    float bx = 0.0f, by = 0.0f, fx = 0.0f, fy = 0.0f;
                    if (fighter_aura_anchors(aura_casters[c], &bx, &by, &fx, &fy)) {
                        BattleCasterAura ca = {
                            .body_x = bx, .body_y = by,
                            .foot_x = fx, .foot_y = fy,
                            .elem = pal.fx_elem,
                            .style = aura_style,
                            .tier = pal.tier,
                            .phase = bstate.aura_phase + (float)c * 2.094f,
                            .release = false
                        };
                        lighting_particles_battle_aura(&ca);
                    }
                }
            }

            /* Multi-plane 3D orbiting satellites layered on top for higher-MP & Dual/Triple techs. */
            if (aura_style == BATTLE_AURA_COMBO) {
                float orbit_rate = bl_lerpf(18.0f, 24.0f, pal.tier) * rate_mul;
                bstate.aura_accum += orbit_rate * (float)dt;
                int ticks = (int)bstate.aura_accum;
                if (ticks > 3) ticks = 3;
                if (ticks > 0) {
                    bstate.aura_accum -= (float)ticks;
                    for (int t_i = 0; t_i < ticks; t_i++) {
                        for (int c = 0; c < aura_caster_n; c++) {
                            float bx = 0.0f, by = 0.0f, fx = 0.0f, fy = 0.0f;
                            if (fighter_aura_anchors(aura_casters[c], &bx, &by, &fx, &fy)) {
                                BattleCasterAura ca = {
                                    .body_x = bx, .body_y = by,
                                    .foot_x = fx, .foot_y = fy,
                                    .elem = pal.fx_elem,
                                    .style = BATTLE_AURA_ORBIT,
                                    .tier = pal.tier,
                                    .phase = bstate.aura_phase + (float)c * 2.094f + (float)t_i * 0.15f,
                                    .release = false
                                };
                                lighting_particles_battle_aura(&ca);
                            }
                        }
                    }
                }
            }
        } else if (!prev_had_visual && !bstate.aura_released) {
            bstate.aura_released = true;
            for (int c = 0; c < aura_caster_n; c++) {
                float bx = 0.0f, by = 0.0f, fx = 0.0f, fy = 0.0f;
                if (fighter_aura_anchors(aura_casters[c], &bx, &by, &fx, &fy)) {
                    BattleCasterAura ca = {
                        .body_x = bx, .body_y = by,
                        .foot_x = fx, .foot_y = fy,
                        .elem = pal.fx_elem,
                        .style = aura_style,
                        .tier = pal.tier,
                        .phase = bstate.aura_phase,
                        .release = true
                    };
                    lighting_particles_battle_aura(&ca);
                }
            }
        }
    }

    for (unsigned f = 0; f < FIGHTERS; f++) {
        if (bstate.hit_cooldown[f] > 0.0f) {
            bstate.hit_cooldown[f] -= (float)dt;
            if (bstate.hit_cooldown[f] < 0.0f) {
                bstate.hit_cooldown[f] = 0.0f;
            }
        }
        if (bstate.dust_cooldown[f] > 0.0f) {
            bstate.dust_cooldown[f] -= (float)dt;
            if (bstate.dust_cooldown[f] < 0.0f) {
                bstate.dust_cooldown[f] = 0.0f;
            }
        }
    }

    /* Subtle footwork dust puffs at grounded fighters' boots on dashes, takeoffs,
       landings, and skid stops (automatically skipping floating/flying enemies). */
    if (whiteout < 0.30f) {
        float dt_f = (float)dt * 60.0f;
        if (dt_f < 0.25f) dt_f = 1.0f;
        for (unsigned f = 0; f < FIGHTERS; f++) {
            const BattleFigure *fig = &figures[f];
            bool grounded_actor = fig->present && !fig->is_out
                               && fig->hiding == FIGURE_SEEN
                               && !(is_enemy((u8)f) && (fig->look.marks & ENEMY_FLOATS));
            if (!grounded_actor) {
                bstate.foot_valid[f] = false;
                bstate.in_air[f] = false;
                bstate.peak_air[f] = 0;
                continue;
            }
            const Mover *mv = figure_mover(f);
            float mx = (float)mv->x;
            float my = (float)mv->y;
            s8 sy = fig->shift_y;

            if (bstate.foot_valid[f]) {
                float dx = mx - bstate.prev_fx[f];
                float dy = my - bstate.prev_fy[f];
                float dist = sqrtf(dx * dx + dy * dy);
                float speed = dist / dt_f; /* dots per 60Hz frame */
                bool magic_levitate = action_show.playing && is_magic_tech && dist < 0.25f;

                int dust_kind = -1;
                if (dist >= 28.0f) {
                    /* Teleport/reposition: reset airborne tracking without spurious puffs. */
                    bstate.in_air[f] = (sy <= -2);
                    bstate.peak_air[f] = sy;
                } else if (sy <= -2) {
                    if (!bstate.in_air[f]) {
                        bstate.in_air[f] = true;
                        bstate.peak_air[f] = sy;
                        if (!magic_levitate) {
                            dust_kind = BATTLE_DUST_TAKEOFF;
                        }
                    } else if (sy < bstate.peak_air[f]) {
                        bstate.peak_air[f] = sy;
                    }
                } else {
                    if (bstate.in_air[f]) {
                        bool was_real_hop = (bstate.peak_air[f] <= -3);
                        bstate.in_air[f] = false;
                        bstate.peak_air[f] = 0;
                        if (was_real_hop && !magic_levitate) {
                            /* Touching down (e.g. hopping back to original stance) always puffs. */
                            dust_kind = BATTLE_DUST_LAND;
                        }
                    } else if (bstate.prev_speed[f] >= 1.55f && speed < 0.45f) {
                        /* Planting boots to a stop (e.g. sliding/running back into formation). */
                        dust_kind = BATTLE_DUST_SKID;
                    } else if (speed >= 1.35f && bstate.dust_cooldown[f] <= 0.0f) {
                        dust_kind = BATTLE_DUST_DASH;
                    }
                }

                if (dust_kind >= 0) {
                    float bx = 0.0f, by = 0.0f, fx = 0.0f, fy = 0.0f;
                    if (fighter_aura_anchors((u8)f, &bx, &by, &fx, &fy)) {
                        BattleDustPuff dp = {
                            .x = fx, .y = fy,
                            .dir_x = (dist > 0.25f) ? (dx / dist) : 0.0f,
                            .dir_y = (dist > 0.25f) ? (dy / dist) : 0.0f,
                            .kind = (uint8_t)dust_kind
                        };
                        lighting_particles_battle_dust(&dp);
                        bstate.dust_cooldown[f] = (dust_kind == BATTLE_DUST_DASH) ? 0.085f : 0.05f;
                    }
                }
                bstate.prev_speed[f] = speed;
            } else {
                bstate.in_air[f] = (sy <= -2);
                bstate.peak_air[f] = sy;
                bstate.prev_speed[f] = 0.0f;
            }

            bstate.prev_fx[f] = mx;
            bstate.prev_fy[f] = my;
            bstate.foot_valid[f] = true;
        }
    }

    /* Detect exact sprite-to-sprite physical contact frames via native target hit-flash
       (PALETTE_ROUND via BattleGfxScriptColourFighters/Flicker) or target knock-shake
       (BattleGfxScriptShake, used by multi-hit combos like Confuse). This fires sparks,
       hit-flash, and micro-shake on contact rather than 23-55 frames later on HP digits. */
    if (action_show.playing && is_phys) {
        float avg_x = 0.0f, avg_y = 0.0f;
        float avg_dx = 0.0f, avg_dy = 0.0f;
        int punch_targets = 0;

        for (unsigned f = 0; f < FIGHTERS; f++) {
            bool visible = figures[f].present && figures[f].hiding == FIGURE_SEEN;
            bool cur_pal = visible && (figures[f].palette == PALETTE_ROUND);
            u8 cur_shk = visible ? figures[f].shake.frames : 0;

            bool pal_rise = cur_pal && !bstate.prev_hit_pal[f];
            bool shk_rise = (cur_shk > 0) && (cur_shk > bstate.prev_shake_frames[f]);

            if (visible && (pal_rise || shk_rise) && is_action_target((u8)f)) {
                int loss_pages = fighter_hp_loss_pages((u8)f);
                if (loss_pages > 0) {
                    bool first_hit = !bstate.contact_triggered[f];
                    bool multi_hit = !first_hit && (loss_pages > 1)
                                     && !figures[f].flicker_other
                                     && bstate.hit_cooldown[f] <= 0.0f;
                    bool spin_pass = !first_hit && is_phys_tech
                                     && figures[f].flicker_other
                                     && bstate.hit_cooldown[f] <= 0.0f;

                    if (first_hit || multi_hit || spin_pass) {
                        float tx = 0.0f, ty = 0.0f;
                        if (fighter_body_pic((u8)f, &tx, &ty)) {
                            float dx = 1.0f, dy = 0.0f;
                            compute_strike_dir(action_show.actor, (u8)f, tx, ty, &dx, &dy);
                            float cx = tx - dx * 4.0f;
                            float cy = ty - dy * 3.0f;
                            int forced_n = 0;
                            if (spin_pass) {
                                forced_n = 3;
                            } else if (is_phys_hit && enemy_atk) {
                                forced_n = battle_action.critical ? 7 : 4;
                            }
                            emit_spell_pixels(&pal, cx, cy, forced_n, true,
                                              battle_action.critical && !spin_pass,
                                              true, dx, dy);
                            bstate.action_had_contact = true;
                            bstate.contact_triggered[f] = true;
                            bstate.hit_cooldown[f] = (loss_pages > 1 && !figures[f].flicker_other)
                                                     ? 0.14f : 0.22f;
                            if (first_hit || multi_hit) {
                                avg_x += cx;
                                avg_y += cy;
                                avg_dx += dx;
                                avg_dy += dy;
                                punch_targets++;
                            }
                        }
                    }
                }
            }
        }

        if (punch_targets > 0) {
            avg_x /= (float)punch_targets;
            avg_y /= (float)punch_targets;
            float dlen = sqrtf(avg_dx * avg_dx + avg_dy * avg_dy);
            if (dlen > 0.001f) {
                avg_dx /= dlen;
                avg_dy /= dlen;
            } else {
                avg_dx = 1.0f;
                avg_dy = 0.0f;
            }

            /* Crisp 3-frame physical impact flash right at sprite contact. */
            bstate.has_hit_flash = true;
            bstate.hit_critical = battle_action.critical;
            bstate.hit_x = avg_x;
            bstate.hit_y = avg_y;
            bstate.hit_timer = 0.0f;
            bstate.hit_duration = battle_action.critical ? 0.16f : 0.11f;

            /* Tactile 4-7 frame directional presentation-only impact micro-shake. */
            float smag = battle_action.critical ? 2.0f
                       : (is_phys_tech ? bl_lerpf(1.0f, 1.6f, pal.tier) : 1.0f);
            float sdur = battle_action.critical ? 0.115f
                       : (is_phys_tech ? 0.095f : (enemy_atk ? 0.060f : 0.072f));
            trigger_impact_shake(avg_dx, avg_dy, smag, sdur);
        }
    }

    for (unsigned f = 0; f < FIGHTERS; f++) {
        bool visible = figures[f].present && figures[f].hiding == FIGURE_SEEN;
        bstate.prev_hit_pal[f] = visible && (figures[f].palette == PALETTE_ROUND);
        bstate.prev_shake_frames[f] = visible ? figures[f].shake.frames : 0;
    }

    /* Detect damage-number transitions (heal bursts, plus fallback for any rare physical
       move that skipped PALETTE_ROUND and target shake). Never resurrect a spell light
       or hard cast shadows once an elemental spell's visual effect has already ended. */
    bool page_hit = action_show.playing && action_show.numbers_shown
                    && (!bstate.prev_numbers
                        || action_show.number_page != bstate.prev_page
                        || action_show.number_step < bstate.prev_step);

    /* Elemental ground residue decals (Step 6a: Ice frost cracks + surrounding environmental
       terrain frosting, tiny crystal spires, and drifting frost specks). */
    if (page_hit && !current_impact_all_missed()) {
        uint8_t rkind = active_action_residue_kind(&pal);
        if (rkind != BATTLE_RESIDUE_NONE) {
            uint8_t surface = battle_ground_surface(game.arrival.place);
            float fire_light_dur = (surface == BATTLE_SURFACE_ICE_SNOW) ? 1.15f
                                 : (surface == BATTLE_SURFACE_ETHEREAL) ? 1.65f
                                 : (surface == BATTLE_SURFACE_GRASS || surface == BATTLE_SURFACE_WOOD) ? 2.55f
                                 : 1.75f;
            float lgt_light_dur = (surface == BATTLE_SURFACE_METAL
                                || surface == BATTLE_SURFACE_ETHEREAL) ? 1.35f : 1.15f;
            float wtr_light_dur = (surface == BATTLE_SURFACE_ETHEREAL) ? 2.95f : 3.35f;
            float shd_light_dur = (surface == BATTLE_SURFACE_ETHEREAL) ? 2.90f : 2.65f;
            float res_light_dur = (rkind == BATTLE_RESIDUE_FIRE)      ? fire_light_dur
                                : (rkind == BATTLE_RESIDUE_LIGHTNING) ? lgt_light_dur
                                : (rkind == BATTLE_RESIDUE_WATER)     ? wtr_light_dur
                                : (rkind == BATTLE_RESIDUE_SHADOW)    ? shd_light_dur
                                : 2.20f;
            float prim_x[FIGHTERS], prim_y[FIGHTERS];
            int spawned = 0;
            float sum_x = 0.0f, sum_y = 0.0f;
            float min_x = 1e6f, max_x = -1e6f, min_y = 1e6f, max_y = -1e6f;

            unsigned page = action_show.number_page;
            if (page < SHOWN_PAGES) {
                for (unsigned f = 0; f < FIGHTERS; f++) {
                    u8 pk = shown_points[page][f].kind;
                    if (pk == POINTS_NONE || pk == POINTS_MISS) {
                        continue;
                    }
                    float gx = 0.0f, gy = 0.0f, grx = 0.0f, gry = 0.0f;
                    if (fighter_residue_footprint((u8)f, &gx, &gy, &grx, &gry)) {
                        float scale = 0.94f + 0.16f * pal.tier;
                        BattleGroundResidueDesc rd = {
                            .x = gx, .y = gy,
                            .rx = grx * scale, .ry = gry * scale,
                            .kind = rkind,
                            .surface = surface,
                            .tier = pal.tier,
                            .delay = 0.0f,
                            .satellite = false
                        };
                        lighting_particles_battle_residue(&rd);
                        if (rkind == BATTLE_RESIDUE_ICE) {
                            lighting_particles_battle_sprite_frost((u8)f, 1.0f, 1.95f, true);
                        } else if (rkind == BATTLE_RESIDUE_FIRE) {
                            int embers = 9 + (int)(pal.tier * 5.0f + 0.5f);
                            lighting_particles_battle_fire_embers(gx, gy, grx * scale, gry * scale,
                                                                  embers, pal.tier, surface);
                        } else if (rkind == BATTLE_RESIDUE_LIGHTNING) {
                            lighting_particles_battle_sprite_static((u8)f, 0.96f,
                                                                    0.40f + 0.08f * pal.tier, surface);
                            int sparks = 10 + (int)(pal.tier * 6.0f + 0.5f);
                            lighting_particles_battle_lightning_sparks(gx, gy, grx * scale, gry * scale,
                                                                       sparks, pal.tier, surface);
                        } else if (rkind == BATTLE_RESIDUE_WATER) {
                            lighting_particles_battle_sprite_wet((u8)f, 0.96f,
                                                                 1.65f + 0.30f * pal.tier, surface);
                            int drops = 14 + (int)(pal.tier * 7.0f + 0.5f);
                            lighting_particles_battle_water_splashes(gx, gy, grx * scale, gry * scale,
                                                                     drops, pal.tier, surface);
                        } else if (rkind == BATTLE_RESIDUE_SHADOW) {
                            lighting_particles_battle_sprite_shadow((u8)f, 0.96f,
                                                                    1.55f + 0.35f * pal.tier, surface);
                            int wisps = 11 + (int)(pal.tier * 6.0f + 0.5f);
                            lighting_particles_battle_shadow_wisps(gx, gy, grx * scale, gry * scale,
                                                                   wisps, pal.tier, surface);
                        }
                        add_residue_light(rkind, gx, gy, grx * 2.5f, res_light_dur);
                        prim_x[spawned] = gx;
                        prim_y[spawned] = gy;
                        sum_x += gx;
                        sum_y += gy;
                        if (gx < min_x) min_x = gx;
                        if (gx > max_x) max_x = gx;
                        if (gy < min_y) min_y = gy;
                        if (gy > max_y) max_y = gy;
                        spawned++;
                    }
                }
            }
            if (spawned == 0) {
                float gx = 0.0f, gy = 0.0f, grx = 0.0f, gry = 0.0f;
                if (fighter_residue_footprint(battle_action.main_target, &gx, &gy, &grx, &gry)) {
                    BattleGroundResidueDesc rd = {
                        .x = gx, .y = gy,
                        .rx = grx, .ry = gry,
                        .kind = rkind,
                        .surface = surface,
                        .tier = pal.tier,
                        .delay = 0.0f,
                        .satellite = false
                    };
                    lighting_particles_battle_residue(&rd);
                    if (rkind == BATTLE_RESIDUE_ICE) {
                        lighting_particles_battle_sprite_frost(battle_action.main_target, 1.0f, 1.95f, true);
                    } else if (rkind == BATTLE_RESIDUE_FIRE) {
                        int embers = 9 + (int)(pal.tier * 5.0f + 0.5f);
                        lighting_particles_battle_fire_embers(gx, gy, grx, gry, embers, pal.tier, surface);
                    } else if (rkind == BATTLE_RESIDUE_LIGHTNING) {
                        lighting_particles_battle_sprite_static(battle_action.main_target,
                                                                0.96f,
                                                                0.40f + 0.08f * pal.tier, surface);
                        int sparks = 10 + (int)(pal.tier * 6.0f + 0.5f);
                        lighting_particles_battle_lightning_sparks(gx, gy, grx, gry, sparks, pal.tier, surface);
                    } else if (rkind == BATTLE_RESIDUE_WATER) {
                        lighting_particles_battle_sprite_wet(battle_action.main_target, 0.96f,
                                                             1.65f + 0.30f * pal.tier, surface);
                        int drops = 14 + (int)(pal.tier * 7.0f + 0.5f);
                        lighting_particles_battle_water_splashes(gx, gy, grx, gry, drops, pal.tier, surface);
                    } else if (rkind == BATTLE_RESIDUE_SHADOW) {
                        lighting_particles_battle_sprite_shadow(battle_action.main_target, 0.96f,
                                                                1.55f + 0.35f * pal.tier, surface);
                        int wisps = 11 + (int)(pal.tier * 6.0f + 0.5f);
                        lighting_particles_battle_shadow_wisps(gx, gy, grx, gry, wisps, pal.tier, surface);
                    }
                    add_residue_light(rkind, gx, gy, grx * 2.5f, res_light_dur);
                    prim_x[0] = gx;
                    prim_y[0] = gy;
                    sum_x = min_x = max_x = gx;
                    sum_y = min_y = max_y = gy;
                    spawned = 1;
                }
            }

            /* Spread secondary rime patches, tiny crystal spires, and drifting frost specks
               across the surrounding battle terrain (wider blast zone on AoE / high-tier Ice). */
            if (spawned > 0 && rkind == BATTLE_RESIDUE_ICE) {
                const float ns = 0.48f;
                const float sat_rad = 42.0f;
                float cx = sum_x / (float)spawned;
                float cy = sum_y / (float)spawned;
                bool wide_blast = (spawned >= 2) || (pal.tier >= 0.45f);
                int sat_n = wide_blast ? 6 : 4;
                float cluster_rx = 0.5f * (max_x - min_x);
                float spread_x = ls_clampf(cluster_rx + sat_rad, 12.0f, 110.0f);
                float spread_y = spread_x * ns;

                static const float sat_dx[6] = { -0.82f,  0.62f, -0.34f,  0.88f, -1.05f,  0.14f };
                static const float sat_dy[6] = { -0.52f,  0.66f,  0.74f, -0.44f,  0.18f, -0.82f };
                static const float sat_sz[6] = {  1.05f,  0.90f,  1.15f,  0.82f,  0.95f,  0.78f };

                float floor_x0 = bl_pic_x(26.0f);
                float floor_x1 = bl_pic_x(234.0f);
                float floor_y0 = bl_pic_y(38.0f);
                float floor_y1 = bl_pic_y(134.0f);
                float min_sep = fminf(18.0f, 9.0f + sat_rad * 0.35f);

                for (int s = 0; s < sat_n; s++) {
                    float sx = ls_clampf(cx + sat_dx[s] * spread_x, floor_x0, floor_x1);
                    float sy = ls_clampf(cy + sat_dy[s] * spread_y, floor_y0, floor_y1);

                    /* Nudge away in isometric ground-plane space if overlapping a primary patch. */
                    for (int p = 0; p < spawned; p++) {
                        float dx = sx - prim_x[p];
                        float dz = (sy - prim_y[p]) / ns;
                        float d2 = dx * dx + dz * dz;
                        if (d2 < min_sep * min_sep) {
                            float d = sqrtf(d2);
                            float nx = (d > 0.5f) ? (dx / d) : sat_dx[s];
                            float nz = (d > 0.5f) ? (dz / d) : sat_dy[s];
                            sx = ls_clampf(prim_x[p] + nx * (min_sep + 2.0f), floor_x0, floor_x1);
                            sy = ls_clampf(prim_y[p] + nz * (min_sep + 2.0f) * ns, floor_y0, floor_y1);
                        }
                    }

                    float dist = hypotf(sx - cx, (sy - cy) / ns);
                    float delay = ls_clampf(0.03f + dist * 0.0016f, 0.03f, 0.16f);
                    float srx = (wide_blast ? 10.5f : 8.5f) * sat_sz[s];
                    float sry = srx * ns;

                    BattleGroundResidueDesc sd = {
                        .x = sx, .y = sy,
                        .rx = srx, .ry = sry,
                        .kind = BATTLE_RESIDUE_ICE,
                        .tier = pal.tier,
                        .delay = delay,
                        .satellite = true
                    };
                    lighting_particles_battle_residue(&sd);
                }

                if (wide_blast) {
                    add_residue_light(BATTLE_RESIDUE_ICE, cx, cy, spread_x * 1.15f, 2.05f);
                }

                /* Coat surrounding background scenery (rocks, cliffs, walls, trees) in crisp white frost,
                   anchored to the enemy cluster and scaled with the isometric blast zone. */
                float bg_rx = ls_clampf(spread_x * 1.15f, 26.0f, 106.0f);
                float bg_ry = ls_clampf(spread_y * 1.25f, 18.0f, 58.0f);
                float bg_cx = cx;
                float bg_cy = cy - 8.0f;
                lighting_particles_battle_bg_frost(bg_cx, bg_cy, bg_rx, bg_ry, pal.tier, wide_blast);

                /* Lightly frost nearby surrounding sprites caught in the freezing wind. */
                float chill_r = wide_blast ? 140.0f : 64.0f;
                for (unsigned f = 0; f < FIGHTERS; f++) {
                    float fx = 0.0f, fy = 0.0f;
                    if (!fighter_body_pic((u8)f, &fx, &fy)) {
                        continue;
                    }
                    float dx = fx - cx;
                    float dy = fy - cy;
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (dist <= chill_r) {
                        float falloff = 1.0f - ls_clampf(dist / chill_r, 0.0f, 1.0f);
                        float str = 0.24f + 0.30f * falloff;
                        lighting_particles_battle_sprite_frost((u8)f, str, 1.25f, false);
                    }
                }

                lighting_particles_battle_frost_mist(cx, cy, spread_x * 1.05f, spread_y * 1.05f,
                                                     wide_blast ? 16 : 9);
            } else if (spawned > 0 && rkind == BATTLE_RESIDUE_FIRE) {
                /* On AoE / high-tier Fire, adapt satellite reach & density to the ground surface:
                   grass catches broadly; wood stays tighter; dirt/stone/metal/snow only get
                   compact secondary ash/thaw spots; ethereal keeps zero ground soot patches. */
                const float ns = 0.48f;
                float sat_rad = (surface == BATTLE_SURFACE_GRASS)    ? 34.0f
                              : (surface == BATTLE_SURFACE_ICE_SNOW) ? 32.0f
                              : (surface == BATTLE_SURFACE_WOOD)     ? 24.0f : 20.0f;
                int sat_count = (surface == BATTLE_SURFACE_GRASS || surface == BATTLE_SURFACE_ICE_SNOW) ? 4
                              : (surface == BATTLE_SURFACE_WOOD)     ? 3
                              : (surface == BATTLE_SURFACE_ETHEREAL) ? 0 : 2;
                float cx = sum_x / (float)spawned;
                float cy = sum_y / (float)spawned;
                bool wide_blast = (spawned >= 2) || (pal.tier >= 0.45f);
                if (wide_blast) {
                    float spread_x = ls_clampf(0.5f * (max_x - min_x) + sat_rad, 16.0f, 96.0f);
                    float spread_y = spread_x * ns;
                    static const float f_dx[4] = { -0.78f,  0.68f, -0.36f,  0.84f };
                    static const float f_dy[4] = { -0.46f,  0.62f,  0.72f, -0.40f };
                    static const float f_sz[4] = {  1.00f,  0.88f,  1.06f,  0.82f };
                    static const float snow_sz[4] = { 1.24f, 0.58f, 0.92f, 0.68f };

                    float floor_x0 = bl_pic_x(26.0f);
                    float floor_x1 = bl_pic_x(234.0f);
                    float floor_y0 = bl_pic_y(38.0f);
                    float floor_y1 = bl_pic_y(134.0f);
                    float min_sep = 17.0f;

                    for (int s = 0; s < sat_count; s++) {
                        float sx = ls_clampf(cx + f_dx[s] * spread_x, floor_x0, floor_x1);
                        float sy = ls_clampf(cy + f_dy[s] * spread_y, floor_y0, floor_y1);
                        for (int p = 0; p < spawned; p++) {
                            float dx = sx - prim_x[p];
                            float dz = (sy - prim_y[p]) / ns;
                            float d2 = dx * dx + dz * dz;
                            if (d2 < min_sep * min_sep) {
                                float d = sqrtf(d2);
                                float nx = (d > 0.5f) ? (dx / d) : f_dx[s];
                                float nz = (d > 0.5f) ? (dz / d) : f_dy[s];
                                sx = ls_clampf(prim_x[p] + nx * (min_sep + 2.0f), floor_x0, floor_x1);
                                sy = ls_clampf(prim_y[p] + nz * (min_sep + 2.0f) * ns, floor_y0, floor_y1);
                            }
                        }
                        float dist = hypotf(sx - cx, (sy - cy) / ns);
                        float delay = ls_clampf(0.02f + dist * 0.0014f, 0.02f, 0.12f);
                        float srx = 9.5f * ((surface == BATTLE_SURFACE_ICE_SNOW) ? snow_sz[s] : f_sz[s]);
                        BattleGroundResidueDesc sd = {
                            .x = sx, .y = sy,
                            .rx = srx, .ry = srx * ns,
                            .kind = BATTLE_RESIDUE_FIRE,
                            .surface = surface,
                            .tier = pal.tier,
                            .delay = delay,
                            .satellite = true
                        };
                        lighting_particles_battle_residue(&sd);
                    }
                    add_residue_light(BATTLE_RESIDUE_FIRE, cx, cy, spread_x * 1.15f, fire_light_dur);
                    int wide_embers = (surface == BATTLE_SURFACE_ETHEREAL) ? 22
                                    : (surface == BATTLE_SURFACE_ICE_SNOW) ? 10 : 16;
                    lighting_particles_battle_fire_embers(cx, cy, spread_x * 0.95f, spread_y * 0.95f,
                                                          wide_embers, pal.tier, surface);
                }
            } else if (spawned > 0 && rkind == BATTLE_RESIDUE_LIGHTNING) {
                /* Lightning propagates directly outward from each struck epicenter in connected
                   branching trees (no disconnected floating satellite patches). Add a unified
                   cluster discharge light + subtle ionized after-glow across the struck zone. */
                float cx = sum_x / (float)spawned;
                float cy = sum_y / (float)spawned;
                float span_r = ls_clampf(0.5f * (max_x - min_x)
                                         + ((surface == BATTLE_SURFACE_METAL) ? 48.0f : 34.0f),
                                         28.0f, 112.0f);
                add_residue_light(BATTLE_RESIDUE_LIGHTNING, cx, cy, span_r * 1.15f, lgt_light_dur);
            } else if (spawned > 0 && rkind == BATTLE_RESIDUE_WATER) {
                /* Scatter organic water puddles tightly around each struck enemy's immediate
                   splash perimeter (13..20px) so puddles cluster naturally near targets instead
                   of landing far across the arena. */
                const float ns = 0.48f;
                float cx = sum_x / (float)spawned;
                float cy = sum_y / (float)spawned;
                bool wide_blast = (spawned >= 2) || (pal.tier >= 0.45f);
                int max_sats = wide_blast
                             ? ((surface == BATTLE_SURFACE_DIRT || surface == BATTLE_SURFACE_WOOD
                                 || surface == BATTLE_SURFACE_ETHEREAL) ? 4 : 5)
                             : 3;

                /* Tight local offsets (in isometric ground-plane units) around each struck enemy. */
                static const float loc_ang[6] = { 2.55f, 0.52f, -1.15f, -2.40f, 1.48f, -0.35f };
                static const float loc_rad[6] = { 16.5f, 19.0f,  15.5f,  18.5f, 17.5f,  16.0f };
                static const float loc_sz[6]  = { 0.96f, 0.72f,  0.84f,  0.66f, 0.88f,  0.70f };

                float floor_x0 = bl_pic_x(24.0f);
                float floor_x1 = bl_pic_x(236.0f);
                float floor_y0 = bl_pic_y(38.0f);
                float floor_y1 = bl_pic_y(134.0f);
                float min_sep = 11.5f;

                for (int s = 0; s < max_sats; s++) {
                    int owner = s % spawned;
                    float r_mul = (surface == BATTLE_SURFACE_STONE || surface == BATTLE_SURFACE_METAL)
                                ? 1.08f : 0.96f;
                    float rad = loc_rad[s] * r_mul;
                    float ang = loc_ang[s] + (float)owner * 0.75f;
                    float sx = ls_clampf(prim_x[owner] + cosf(ang) * rad, floor_x0, floor_x1);
                    float sy = ls_clampf(prim_y[owner] + sinf(ang) * (rad * ns), floor_y0, floor_y1);

                    for (int p = 0; p < spawned; p++) {
                        float dx = sx - prim_x[p];
                        float dz = (sy - prim_y[p]) / ns;
                        float d2 = dx * dx + dz * dz;
                        if (d2 < min_sep * min_sep) {
                            float d = sqrtf(d2);
                            float nx = (d > 0.5f) ? (dx / d) : cosf(ang);
                            float nz = (d > 0.5f) ? (dz / d) : sinf(ang);
                            sx = ls_clampf(prim_x[p] + nx * (min_sep + 1.0f), floor_x0, floor_x1);
                            sy = ls_clampf(prim_y[p] + nz * (min_sep + 1.0f) * ns, floor_y0, floor_y1);
                        }
                    }

                    float delay = ls_clampf(0.03f + (float)s * 0.014f, 0.03f, 0.11f);
                    float srx = (wide_blast ? 8.8f : 7.8f) * loc_sz[s];
                    BattleGroundResidueDesc sd = {
                        .x = sx, .y = sy,
                        .rx = srx, .ry = srx * ns,
                        .kind = BATTLE_RESIDUE_WATER,
                        .surface = surface,
                        .tier = pal.tier,
                        .delay = delay,
                        .satellite = true
                    };
                    lighting_particles_battle_residue(&sd);
                }

                float light_r = ls_clampf(0.5f * (max_x - min_x) + 28.0f, 24.0f, 72.0f);
                add_residue_light(BATTLE_RESIDUE_WATER, cx, cy, light_r, wtr_light_dur);
            } else if (spawned > 0 && rkind == BATTLE_RESIDUE_SHADOW) {
                /* Each primary shadow void splits into multiple staggered drains on its own;
                   add just 1-2 compact nearby umbral pockets on wide AoE strikes plus an
                   eerie deep-violet ambient pool over the struck void zone. */
                const float ns = 0.48f;
                float cx = sum_x / (float)spawned;
                float cy = sum_y / (float)spawned;
                bool wide_blast = (spawned >= 2) || (pal.tier >= 0.48f);
                int max_sats = wide_blast ? 2 : 1;
                static const float shd_ang[2] = { 2.35f, -0.78f };
                static const float shd_rad[2] = { 18.5f, 17.5f };

                float floor_x0 = bl_pic_x(24.0f);
                float floor_x1 = bl_pic_x(236.0f);
                float floor_y0 = bl_pic_y(38.0f);
                float floor_y1 = bl_pic_y(134.0f);
                float min_sep = 12.5f;

                for (int s = 0; s < max_sats; s++) {
                    int owner = s % spawned;
                    float ang = shd_ang[s] + (float)owner * 0.90f;
                    float rad = shd_rad[s];
                    float sx = ls_clampf(prim_x[owner] + cosf(ang) * rad, floor_x0, floor_x1);
                    float sy = ls_clampf(prim_y[owner] + sinf(ang) * (rad * ns), floor_y0, floor_y1);

                    for (int p = 0; p < spawned; p++) {
                        float dx = sx - prim_x[p];
                        float dz = (sy - prim_y[p]) / ns;
                        float d2 = dx * dx + dz * dz;
                        if (d2 < min_sep * min_sep) {
                            float d = sqrtf(d2);
                            float nx = (d > 0.5f) ? (dx / d) : cosf(ang);
                            float nz = (d > 0.5f) ? (dz / d) : sinf(ang);
                            sx = ls_clampf(prim_x[p] + nx * (min_sep + 1.0f), floor_x0, floor_x1);
                            sy = ls_clampf(prim_y[p] + nz * (min_sep + 1.0f) * ns, floor_y0, floor_y1);
                        }
                    }

                    float srx = wide_blast ? 8.2f : 7.0f;
                    BattleGroundResidueDesc sd = {
                        .x = sx, .y = sy,
                        .rx = srx, .ry = srx * ns,
                        .kind = BATTLE_RESIDUE_SHADOW,
                        .surface = surface,
                        .tier = pal.tier,
                        .delay = 0.04f + (float)s * 0.02f,
                        .satellite = true
                    };
                    lighting_particles_battle_residue(&sd);
                }

                float light_r = ls_clampf(0.5f * (max_x - min_x) + 30.0f, 26.0f, 76.0f);
                add_residue_light(BATTLE_RESIDUE_SHADOW, cx, cy, light_r, shd_light_dur);
            }
        }
    }

    bool skip_late_burst = (is_phys && bstate.action_had_contact)
                           || (!is_phys && pal.kind != SPELL_KIND_HEAL && bstate.action_had_visual);
    bool impact_now = page_hit && pal.kind != SPELL_KIND_NONE
                      && !current_impact_all_missed() && !skip_late_burst;
    if (impact_now) {
        bool use_dir = is_phys;

        float avg_x = 0.0f, avg_y = 0.0f;
        float avg_dx = 0.0f, avg_dy = 0.0f;
        int hit_targets = 0;

        unsigned page = action_show.number_page;
        if (page < SHOWN_PAGES) {
            for (unsigned f = 0; f < FIGHTERS; f++) {
                u8 pk = shown_points[page][f].kind;
                if (pk == POINTS_NONE || pk == POINTS_MISS) {
                    continue;
                }
                if (use_dir && pk != POINTS_HP_LOSS) {
                    continue;
                }
                float tx = 0.0f, ty = 0.0f;
                if (!fighter_body_pic((u8)f, &tx, &ty)) {
                    continue;
                }
                float dx = 1.0f, dy = 0.0f;
                compute_strike_dir(action_show.actor, (u8)f, tx, ty, &dx, &dy);
                /* Place physical spark origin on the leading impact edge of the target. */
                float cx = use_dir ? (tx - dx * 4.0f) : tx;
                float cy = use_dir ? (ty - dy * 3.0f) : ty;
                int forced_n = (is_phys_hit && enemy_atk) ? (battle_action.critical ? 7 : 4) : 0;
                emit_spell_pixels(&pal, cx, cy, forced_n, true, battle_action.critical,
                                  use_dir, dx, dy);
                avg_x += cx;
                avg_y += cy;
                avg_dx += dx;
                avg_dy += dy;
                hit_targets++;
            }
        }

        if (hit_targets == 0) {
            float ix = 0.0f, iy = 0.0f;
            bool has_pos = fighter_body_pic(battle_action.main_target, &ix, &iy);
            if (!has_pos && bstate.has_afterglow) {
                ix = bstate.ag_x;
                iy = bstate.ag_y;
                has_pos = true;
            }
            if (has_pos) {
                float dx = 1.0f, dy = 0.0f;
                compute_strike_dir(action_show.actor, battle_action.main_target, ix, iy, &dx, &dy);
                emit_spell_pixels(&pal, ix, iy, 0, true, battle_action.critical, use_dir, dx, dy);
                avg_x = ix; avg_y = iy;
                avg_dx = dx; avg_dy = dy;
                hit_targets = 1;
            }
        }

        if (hit_targets > 0) {
            avg_x /= (float)hit_targets;
            avg_y /= (float)hit_targets;
            float dlen = sqrtf(avg_dx * avg_dx + avg_dy * avg_dy);
            if (dlen > 0.001f) {
                avg_dx /= dlen;
                avg_dy /= dlen;
            } else {
                avg_dx = 1.0f;
                avg_dy = 0.0f;
            }

            if (is_phys_hit || is_phys_tech) {
                /* Crisp 3-frame physical impact flash right at the strike contact. */
                bstate.has_hit_flash = true;
                bstate.hit_critical = battle_action.critical;
                bstate.hit_x = avg_x;
                bstate.hit_y = avg_y;
                bstate.hit_timer = 0.0f;
                bstate.hit_duration = battle_action.critical ? 0.16f : 0.11f;

                /* Tactile 4-7 frame directional presentation-only impact micro-shake. */
                float smag = battle_action.critical ? 2.0f
                           : (is_phys_tech ? bl_lerpf(1.0f, 1.6f, pal.tier) : 1.0f);
                float sdur = battle_action.critical ? 0.115f
                           : (is_phys_tech ? 0.095f : (enemy_atk ? 0.060f : 0.072f));
                trigger_impact_shake(avg_dx, avg_dy, smag, sdur);
            } else if (pal.kind == SPELL_KIND_HEAL && !bstate.action_had_visual) {
                /* Soft non-shadow-casting restorative glow for items/heals with no live anchor. */
                bstate.has_afterglow = true;
                bstate.ag_x = avg_x;
                bstate.ag_y = avg_y;
                bstate.ag_timer = 0.0f;
                bstate.ag_duration = 0.22f;
                bstate.ag_pal = pal;
            }
        }
    }

    if (bstate.has_hit_flash) {
        bstate.hit_timer += (float)dt;
        if (bstate.hit_timer >= bstate.hit_duration) {
            bstate.has_hit_flash = false;
        }
    }

    /* Track single smoothed focal point for unified spell shadows + clean afterglow. */
    if (anchor_count > 0) {
        float cx = 0.0f, cy = 0.0f, wsum = 0.0f;
        for (int i = 0; i < anchor_count; i++) {
            float w = anchors[i].is_impact ? 2.5f : 1.0f;
            cx += anchors[i].x * w;
            cy += anchors[i].y * w;
            wsum += w;
        }
        cx /= wsum;
        cy /= wsum;

        if (!bstate.sh_valid) {
            bstate.sh_x = cx;
            bstate.sh_y = cy;
            bstate.sh_valid = true;
        } else {
            /* Critically-damped slew prevents orbiting sprites from whipping shadows around. */
            float alpha = 1.0f - expf(-5.5f * (float)dt);
            bstate.sh_x = bl_lerpf(bstate.sh_x, cx, alpha);
            bstate.sh_y = bl_lerpf(bstate.sh_y, cy, alpha);
        }

        bstate.has_afterglow = true;
        bstate.ag_x = bstate.sh_x;
        bstate.ag_y = bstate.sh_y;
        bstate.ag_timer = 0.0f;
        bstate.ag_duration = bl_lerpf(0.14f, 0.32f, pal.tier);
        bstate.ag_pal = pal;
    } else if (bstate.has_afterglow) {
        bstate.ag_timer += (float)dt;
        if (bstate.ag_timer >= bstate.ag_duration) {
            bstate.has_afterglow = false;
            bstate.sh_valid = false;
        }
    } else {
        bstate.sh_valid = false;
    }

    /* Smooth dramatic contrast envelope: active ONLY while a live spell effect runs,
       then settles cleanly back to normal arena lighting before HP digits pop up. */
    bool want_drama = (anchor_count > 0 && pal.dramatic);
    float target_drama = want_drama ? 1.0f : 0.0f;
    float rate = want_drama ? 7.5f : 5.5f;
    float step = (float)dt * rate;
    if (bstate.drama < target_drama) {
        bstate.drama = ls_clampf(bstate.drama + step, 0.0f, target_drama);
    } else {
        bstate.drama = ls_clampf(bstate.drama - step, target_drama, 1.0f);
    }

    /* Apply tier-scaled arena contrast: subtle mood focus for low-MP techs,
       tasteful radial-shadow contrast for high-MP and Dual/Triple techs. */
    const SpellPalette *active_pal = (anchor_count > 0) ? &pal
                                   : ((bstate.has_afterglow || bstate.drama > 0.001f)
                                      ? &bstate.ag_pal : NULL);
    if (bstate.drama > 0.001f && active_pal != NULL && active_pal->dramatic) {
        float d = bstate.drama;
        float td = d * active_pal->tier;
        float amb_mul = bl_lerpf(1.0f, active_pal->drama_ambient_mul, d);

        L->ambient_r = ls_clampf(L->ambient_r * amb_mul + active_pal->amb_bias_r * td, 0.12f, 1.0f);
        L->ambient_g = ls_clampf(L->ambient_g * amb_mul + active_pal->amb_bias_g * td, 0.14f, 1.0f);
        L->ambient_b = ls_clampf(L->ambient_b * amb_mul + active_pal->amb_bias_b * td, 0.18f, 1.0f);

        /* Gently ease global sun and strengthen radial cast shadows ONLY while live visual
           anchors are illuminating the arena (never boost shadows after the effect ends). */
        L->dir_intensity *= bl_lerpf(1.0f, 0.34f, td);
        L->rim_strength = ls_clampf(bl_lerpf(L->rim_strength,
                                             bl_lerpf(0.55f, 0.88f, active_pal->tier) * G->rim_scale,
                                             td), 0.0f, 2.0f);
        L->body_shade = bl_lerpf(L->body_shade, bl_lerpf(0.42f, 0.60f, active_pal->tier), td);
        L->warmth_lift = bl_lerpf(L->warmth_lift, 0.12f, td);
        L->contact_ao = bl_lerpf(L->contact_ao, 0.44f, td);

        if (has_live_visual && !screen_engulfed) {
            float sh_w = 1.0f - whiteout;
            L->shadow_length = bl_lerpf(L->shadow_length, bl_lerpf(0.56f, 0.72f, active_pal->tier), td * sh_w);
            L->shadow_softness = bl_lerpf(L->shadow_softness, 0.50f, td * sh_w);

            /* Boost fighter shadow visibility moderately for higher-tier spells on bright maps. */
            float min_shadow_op = ls_clampf(bl_lerpf(0.40f, 0.58f, active_pal->tier) * G->shadow_strength,
                                            0.0f, 1.0f);
            for (uint32_t i = 0; i < shadow_count; i++) {
                if (shadows[i].kind == 0) {
                    float boosted = bl_lerpf(shadows[i].opacity, min_shadow_op, td * sh_w);
                    if (boosted > shadows[i].opacity) {
                        shadows[i].opacity = boosted;
                    }
                }
            }
        }
    }

    /* During full-screen whiteout flashes (e.g., Luminaire / Flare fade-out), softly wash out
       cast shadow opacity so dark gray silhouettes never float over a pure white flash. */
    if (whiteout > 0.01f) {
        float vis = (1.0f - whiteout) * (1.0f - whiteout);
        for (uint32_t i = 0; i < shadow_count; i++) {
            shadows[i].opacity *= vis;
        }
    }

    float light_mul = G->light_scale;

    /* Submit live spell point lights + crisp 16-bit pixel accents.
       For multi-anchor mid/high-tier spells, cast shadows from ONE smoothly damped focal
       anchor only, and ONLY while live spell visuals (not pre-cast windup, full-screen
       whiteouts, or post-cast afterglow) are actively on screen. */
    if (anchor_count > 0) {
        bool allow_spell_shadow = has_live_visual && !screen_engulfed
                               && (pal.tier >= 0.35f && pal.kind != SPELL_KIND_HEAL);
        uint32_t reserve = (uint32_t)(anchor_count * 2 + (allow_spell_shadow ? 2 : 0));
        if (*light_count + reserve > NSHVC_LIGHTS_MAX && *light_count > reserve) {
            *light_count = NSHVC_LIGHTS_MAX - reserve;
        }

        if (anchor_count == 1) {
            float sx = allow_spell_shadow ? bstate.sh_x : anchors[0].x;
            float sy = allow_spell_shadow ? bstate.sh_y : anchors[0].y;
            push_spell_light(lights, light_count, &pal,
                             sx, sy, anchors[0].scale, light_mul,
                             allow_spell_shadow, t);
        } else {
            float max_scale = 1.0f;
            for (int i = 0; i < anchor_count; i++) {
                if (anchors[i].scale > max_scale) max_scale = anchors[i].scale;
            }
            if (allow_spell_shadow) {
                /* Primary unified focal light at damped centroid owns cast shadows. */
                push_spell_light(lights, light_count, &pal,
                                 bstate.sh_x, bstate.sh_y,
                                 max_scale, light_mul * 0.78f, true, t);
            }
            /* Secondary live anchors add localized colored highlight without competing shadows. */
            float sec_mul = allow_spell_shadow ? (0.42f / (float)anchor_count + 0.16f)
                                               : (anchor_count >= 3 ? 0.78f : 0.88f);
            for (int i = 0; i < anchor_count; i++) {
                push_spell_light(lights, light_count, &pal,
                                 anchors[i].x, anchors[i].y,
                                 anchors[i].scale * 0.86f, light_mul * sec_mul,
                                 false, t);
            }
        }

        /* Emit sparse 16-bit trail accents ONLY along visible moving sprite projectiles
           (not fixed geometric centers of Layer-3 fullscreen screen_effects like Dark Matter,
           Fire 2, Water 2, or Ice 2, which would otherwise look like a stuck center emitter).
           Layer-3 screen_effect anchors still drive dynamic 2D point lighting and shadows. */
        int sprite_anchors[BATTLE_ANCHORS_MAX];
        int sprite_anchor_n = 0;
        for (int i = 0; i < anchor_count; i++) {
            if (!anchors[i].is_impact && !anchors[i].is_windup) {
                sprite_anchors[sprite_anchor_n++] = i;
            }
        }
        bool aura_owns_windup = is_magic_tech && !has_live_visual && aura_style != BATTLE_AURA_NONE;
        if (pal.spark_rate > 0.01f && !aura_owns_windup
            && sprite_anchor_n > 0 && whiteout < 0.25f) {
            bstate.spark_accum += pal.spark_rate * (float)dt;
            int emit_n = (int)bstate.spark_accum;
            if (emit_n > 0) {
                bstate.spark_accum -= (float)emit_n;
                if (emit_n > 4) emit_n = 4;
                int per = emit_n / sprite_anchor_n;
                int rem = emit_n % sprite_anchor_n;
                for (int k = 0; k < sprite_anchor_n; k++) {
                    int idx = sprite_anchors[k];
                    int c = per + (k < rem ? 1 : 0);
                    if (c > 0) {
                        emit_spell_pixels(&pal, anchors[idx].x, anchors[idx].y, c, false, false,
                                          false, 0.0f, 0.0f);
                    }
                }
            }
        }
    } else if (bstate.has_afterglow) {
        float u = ls_clampf(bstate.ag_timer / bstate.ag_duration, 0.0f, 1.0f);
        float decay = (1.0f - u) * (1.0f - u);
        if (decay > 0.03f) {
            if (*light_count + 2 > NSHVC_LIGHTS_MAX && *light_count >= 2) {
                *light_count = NSHVC_LIGHTS_MAX - 2;
            }
            /* Afterglow is soft residual ambient scatter only -- never casts hard shadows. */
            push_spell_light(lights, light_count, &bstate.ag_pal,
                             bstate.ag_x, bstate.ag_y,
                             1.0f + 0.14f * u, light_mul * decay * 0.72f,
                             false, t);
        }
    }

    /* Crisp 3-frame physical impact hit-flash (with subtle golden crit pop). */
    if (bstate.has_hit_flash) {
        float u = ls_clampf(bstate.hit_timer / bstate.hit_duration, 0.0f, 1.0f);
        /* Hold crisp 100% peak for ~3 frames (0.05s), then snap cleanly down. */
        float hold = bstate.hit_critical ? 0.34f : 0.42f;
        float env = (u < hold) ? 1.0f : (1.0f - (u - hold) / (1.0f - hold));
        env *= env;
        if (env > 0.03f) {
            if (bstate.hit_critical && u < 0.45f) {
                /* Brief golden crit micro-contrast dip so the gold hit sparks pop. */
                float c_dip = (1.0f - u / 0.45f) * 0.14f;
                L->ambient_r = ls_clampf(L->ambient_r * (1.0f - c_dip), 0.12f, 1.0f);
                L->ambient_g = ls_clampf(L->ambient_g * (1.0f - c_dip), 0.14f, 1.0f);
                L->ambient_b = ls_clampf(L->ambient_b * (1.0f - c_dip * 0.7f), 0.18f, 1.0f);
            }
            if (*light_count + 2 > NSHVC_LIGHTS_MAX && *light_count >= 2) {
                *light_count = NSHVC_LIGHTS_MAX - 2;
            }
            SpellPalette hpal = palette_for_kind(SPELL_KIND_PHYSICAL_HIT,
                                                 bstate.hit_critical ? 0.28f : 0.10f,
                                                 bstate.hit_critical);
            hpal.radius = bstate.hit_critical ? 86.0f : 54.0f;
            hpal.intensity = bstate.hit_critical ? 1.24f : 0.78f;
            hpal.core_intensity = bstate.hit_critical ? 0.42f : 0.22f;
            push_spell_light(lights, light_count, &hpal,
                             bstate.hit_x, bstate.hit_y,
                             1.0f + 0.10f * u, light_mul * env, false, t);
        }
    }

    /* Subtle lingering cool/elemental floor bounce lights for active ground residues. */
    for (int i = 0; i < BATTLE_RESIDUE_LIGHTS_MAX; i++) {
        BattleResidueLight *rl = &bstate.res_lights[i];
        if (!rl->active) {
            continue;
        }
        rl->timer += (float)dt;
        if (rl->timer >= rl->duration) {
            rl->active = false;
            continue;
        }
        if (*light_count < NSHVC_LIGHTS_MAX
            && (rl->kind == BATTLE_RESIDUE_ICE
                || rl->kind == BATTLE_RESIDUE_FIRE
                || rl->kind == BATTLE_RESIDUE_LIGHTNING
                || rl->kind == BATTLE_RESIDUE_WATER
                || rl->kind == BATTLE_RESIDUE_SHADOW)) {
            float u = ls_clampf(rl->timer / rl->duration, 0.0f, 1.0f);
            float env = (1.0f - u) * (1.0f - u);
            if (env > 0.03f) {
                bool is_fire = (rl->kind == BATTLE_RESIDUE_FIRE);
                bool is_lgt  = (rl->kind == BATTLE_RESIDUE_LIGHTNING);
                bool is_wtr  = (rl->kind == BATTLE_RESIDUE_WATER);
                bool is_shd  = (rl->kind == BATTLE_RESIDUE_SHADOW);
                float flick = 1.0f;
                if (is_fire) {
                    flick = 0.84f + 0.16f * sinf((float)t * 15.0f + rl->x * 0.15f);
                } else if (is_lgt) {
                    /* Two-phase light: bright crackling discharge surge during propagation (0..0.38s),
                       then settles into a calm, subtle ionized cyan-blue after-glow fading out smoothly. */
                    if (rl->timer < 0.38f) {
                        int lt = (int)floor(t * 24.0);
                        float surge = 1.0f - ls_clampf(rl->timer / 0.38f, 0.0f, 1.0f);
                        flick = (((lt & 1) == 0) ? 1.15f : 0.78f) * (0.45f + 0.85f * surge);
                    } else {
                        flick = 0.44f + 0.06f * sinf((float)t * 6.0f + rl->x * 0.1f);
                    }
                } else if (is_wtr) {
                    /* Gentle aquatic caustic specular shimmer fading smoothly as puddles dry. */
                    flick = 0.86f + 0.14f * sinf((float)t * 9.5f + rl->x * 0.12f);
                } else if (is_shd) {
                    /* Slow eerie abyssal amethyst pulse as the dimensional rift seals shut. */
                    flick = 0.78f + 0.22f * sinf((float)t * 5.2f + rl->x * 0.11f);
                }
                float r_grow = is_fire ? (0.45f + 0.55f * ls_clampf(rl->timer / 0.72f, 0.0f, 1.0f))
                             : is_lgt  ? (0.52f + 0.58f * ls_clampf(rl->timer / 0.22f, 0.0f, 1.0f))
                             : is_wtr  ? (0.72f + 0.28f * ls_clampf(rl->timer / 0.28f, 0.0f, 1.0f))
                             : is_shd  ? (1.06f - 0.36f * u)
                             : 1.0f;
                float lr = is_fire ? 1.00f : (is_lgt ? 0.58f : (is_wtr ? 0.36f : (is_shd ? 0.56f : 0.70f)));
                float lg = is_fire ? 0.44f : (is_lgt ? 0.86f : (is_wtr ? 0.82f : (is_shd ? 0.18f : 0.86f)));
                float lb = is_fire ? 0.12f : (is_shd ? 0.96f : 1.00f);
                float base_i = is_fire ? 0.34f : (is_lgt ? 0.42f : (is_wtr ? 0.25f : (is_shd ? 0.24f : 0.22f)));
                lights[(*light_count)++] = (nshvc_point_light){
                    .x = rl->x, .y = rl->y,
                    .radius = rl->radius * r_grow,
                    .inner_radius = 4.0f,
                    .r = lr, .g = lg, .b = lb,
                    .intensity = base_i * env * flick * light_mul,
                    .falloff = is_lgt ? 1.95f : 2.1f,
                    .casts_shadows = 0,
                    .flags = 0,
                    .shape = NSHVC_LIGHT_POINT,
                    .shimmer = 1.0f
                };
            }
        }
    }

    /* Advance presentation-only directional impact micro-shake (HUD stays fixed). */
    step_impact_shake((float)dt, &L->shake_x, &L->shake_y);

    bstate.prev_numbers = action_show.playing && action_show.numbers_shown;
    bstate.prev_page = action_show.number_page;
    bstate.prev_step = action_show.number_step;
    bstate.prev_playing = action_show.playing;
    bstate.prev_action_frames = action_show.playing ? action_show.frames : 0;
}
