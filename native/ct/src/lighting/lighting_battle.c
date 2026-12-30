/*
 * lighting_battle.c: dynamic battle lighting and spell spark effects.
 *
 * Tracks live battle Tech/Magic positions from effect_sprites[], screen_effect
 * (screen_circles / screen_triangles / action_show.points), and caster wind-up
 * poses, converting them into bright shadow-casting point lights, hot incandescent
 * cores, smooth impact afterglows, and elemental spark bursts.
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
#include "btlgfx/btlgfx_figures.h"
#include "btlgfx/btlgfx_screen.h"
#include "btlgfx/btlgfx_scripts.h"
#include "data/btlgfx_actions_tables.h"
#undef EFFECT_NONE

#include "battle/fighters.h"
#include "lighting/lighting_battle.h"
#include "lighting/lighting_particles.h"
#include "lighting/lighting_scene_internal.h"
#include "video/picture.h"
#include "video/view.h"

enum {
    BATTLE_ANCHORS_MAX = 4,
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
    int   kind;
    bool  dramatic;          /* darkens arena ambient & makes spell the primary shadow caster */
    float r, g, b;           /* primary light linear RGB */
    float core_r, core_g, core_b;
    float spark_r, spark_g, spark_b;
    float ember_r, ember_g, ember_b;
    float radius;
    float inner_radius;
    float intensity;
    float falloff;
    float core_intensity;
    float flicker_amt;
    float drama_ambient_mul; /* arena ambient multiplier at peak spell drama */
    float spark_rate;        /* sparks per second per active spell anchor */
    float spark_speed_min;
    float spark_speed_max;
    float spark_gravity;
    bool  sparks_streaked;   /* true: NSHVC_PARTICLE_SPARK streaks; false: soft motes */
} SpellPalette;

typedef struct SpellAnchor {
    float x, y;              /* picture-dot position */
    float scale;             /* radius/intensity multiplier */
    bool  casts_shadows;
    bool  is_impact;         /* target-area peak vs projectile/hand charge */
} SpellAnchor;

typedef struct BattleLightState {
    double last_t;
    float  drama;            /* 0..1 smooth arena darkening envelope during dramatic spells */
    float  spark_accum;      /* fractional spark emission accumulator */
    bool   prev_numbers;     /* detects transition into damage-number impact frame */
    bool   prev_playing;
    /* Smooth afterglow decay when a spell finishes. */
    bool   has_afterglow;
    float  ag_x, ag_y;
    float  ag_timer;         /* seconds elapsed since spell ended */
    float  ag_duration;
    SpellPalette ag_pal;
} BattleLightState;

static BattleLightState bstate;

static float bl_lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float bl_pic_x(float sx) { return sx + (float)view.margin; }
static float bl_pic_y(float sy) { return sy + (float)picture_rows_above(); }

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

static SpellPalette palette_for_kind(int kind, bool critical)
{
    switch (kind) {
    case SPELL_KIND_FIRE:
        return (SpellPalette){
            .kind = SPELL_KIND_FIRE, .dramatic = true,
            .r = 1.00f, .g = 0.32f, .b = 0.04f,
            .core_r = 1.00f, .core_g = 0.76f, .core_b = 0.22f,
            .spark_r = 1.00f, .spark_g = 0.68f, .spark_b = 0.16f,
            .ember_r = 1.00f, .ember_g = 0.38f, .ember_b = 0.06f,
            .radius = 158.0f, .inner_radius = 14.0f,
            .intensity = 2.15f, .falloff = 1.68f, .core_intensity = 0.82f,
            .flicker_amt = 0.85f, .drama_ambient_mul = 0.28f,
            .spark_rate = 120.0f, .spark_speed_min = 24.0f, .spark_speed_max = 82.0f,
            .spark_gravity = -22.0f, .sparks_streaked = true
        };
    case SPELL_KIND_LIGHTNING:
        return (SpellPalette){
            .kind = SPELL_KIND_LIGHTNING, .dramatic = true,
            .r = 0.32f, .g = 0.74f, .b = 1.00f,
            .core_r = 0.82f, .core_g = 0.94f, .core_b = 1.00f,
            .spark_r = 0.64f, .spark_g = 0.92f, .spark_b = 1.00f,
            .ember_r = 0.32f, .ember_g = 0.72f, .ember_b = 1.00f,
            .radius = 170.0f, .inner_radius = 14.0f,
            .intensity = 2.10f, .falloff = 1.65f, .core_intensity = 0.85f,
            .flicker_amt = 0.95f, .drama_ambient_mul = 0.26f,
            .spark_rate = 140.0f, .spark_speed_min = 42.0f, .spark_speed_max = 118.0f,
            .spark_gravity = 16.0f, .sparks_streaked = true
        };
    case SPELL_KIND_ICE:
        return (SpellPalette){
            .kind = SPELL_KIND_ICE, .dramatic = true,
            .r = 0.16f, .g = 0.70f, .b = 1.00f,
            .core_r = 0.80f, .core_g = 0.96f, .core_b = 1.00f,
            .spark_r = 0.66f, .spark_g = 0.92f, .spark_b = 1.00f,
            .ember_r = 0.34f, .ember_g = 0.82f, .ember_b = 1.00f,
            .radius = 152.0f, .inner_radius = 14.0f,
            .intensity = 2.35f, .falloff = 1.65f, .core_intensity = 0.95f,
            .flicker_amt = 0.35f, .drama_ambient_mul = 0.38f,
            .spark_rate = 85.0f, .spark_speed_min = 16.0f, .spark_speed_max = 58.0f,
            .spark_gravity = 18.0f, .sparks_streaked = true
        };
    case SPELL_KIND_SHADOW:
        return (SpellPalette){
            .kind = SPELL_KIND_SHADOW, .dramatic = true,
            .r = 0.64f, .g = 0.14f, .b = 1.00f,
            .core_r = 0.92f, .core_g = 0.54f, .core_b = 1.00f,
            .spark_r = 0.86f, .spark_g = 0.38f, .spark_b = 1.00f,
            .ember_r = 0.56f, .ember_g = 0.12f, .ember_b = 0.95f,
            .radius = 158.0f, .inner_radius = 14.0f,
            .intensity = 2.45f, .falloff = 1.62f, .core_intensity = 1.00f,
            .flicker_amt = 0.65f, .drama_ambient_mul = 0.26f,
            .spark_rate = 95.0f, .spark_speed_min = 18.0f, .spark_speed_max = 64.0f,
            .spark_gravity = -12.0f, .sparks_streaked = true
        };
    case SPELL_KIND_HEAL:
        return (SpellPalette){
            .kind = SPELL_KIND_HEAL, .dramatic = true,
            .r = 0.26f, .g = 0.96f, .b = 0.54f,
            .core_r = 0.86f, .core_g = 1.00f, .core_b = 0.82f,
            .spark_r = 0.58f, .spark_g = 1.00f, .spark_b = 0.70f,
            .ember_r = 0.96f, .ember_g = 0.96f, .ember_b = 0.52f,
            .radius = 128.0f, .inner_radius = 12.0f,
            .intensity = 1.90f, .falloff = 1.78f, .core_intensity = 0.70f,
            .flicker_amt = 0.22f, .drama_ambient_mul = 0.56f,
            .spark_rate = 68.0f, .spark_speed_min = 10.0f, .spark_speed_max = 32.0f,
            .spark_gravity = -28.0f, .sparks_streaked = false
        };
    case SPELL_KIND_PHYSICAL_TECH:
        return (SpellPalette){
            .kind = SPELL_KIND_PHYSICAL_TECH, .dramatic = true,
            .r = 1.00f, .g = 0.78f, .b = 0.34f,
            .core_r = 1.00f, .core_g = 0.95f, .core_b = 0.74f,
            .spark_r = 1.00f, .spark_g = 0.88f, .spark_b = 0.48f,
            .ember_r = 1.00f, .ember_g = 0.64f, .ember_b = 0.22f,
            .radius = 122.0f, .inner_radius = 10.0f,
            .intensity = 1.75f, .falloff = 1.80f, .core_intensity = 0.65f,
            .flicker_amt = 0.40f, .drama_ambient_mul = 0.58f,
            .spark_rate = 60.0f, .spark_speed_min = 28.0f, .spark_speed_max = 82.0f,
            .spark_gravity = 24.0f, .sparks_streaked = true
        };
    case SPELL_KIND_PHYSICAL_HIT:
        return (SpellPalette){
            .kind = SPELL_KIND_PHYSICAL_HIT, .dramatic = false,
            .r = 1.00f, .g = critical ? 0.76f : 0.86f, .b = critical ? 0.26f : 0.58f,
            .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.82f,
            .spark_r = 1.00f, .spark_g = critical ? 0.80f : 0.90f, .spark_b = critical ? 0.34f : 0.62f,
            .ember_r = 1.00f, .ember_g = 0.72f, .ember_b = 0.32f,
            .radius = critical ? 102.0f : 72.0f, .inner_radius = 8.0f,
            .intensity = critical ? 1.55f : 0.95f, .falloff = 1.95f,
            .core_intensity = critical ? 0.55f : 0.25f,
            .flicker_amt = 0.20f, .drama_ambient_mul = 0.88f,
            .spark_rate = critical ? 48.0f : 22.0f,
            .spark_speed_min = 24.0f, .spark_speed_max = 72.0f,
            .spark_gravity = 32.0f, .sparks_streaked = true
        };
    default:
        return (SpellPalette){ .kind = SPELL_KIND_NONE };
    }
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
        return palette_for_kind(SPELL_KIND_NONE, false);
    }

    if (battle_action.kind == ACTION_TECHNIQUE) {
        if (!is_enemy(battle_action.actor)) {
            if (battle_action.number == 0 || battle_action.number >= TECHNIQUE_RUNS_AWAY) {
                return palette_for_kind(SPELL_KIND_NONE, false);
            }
            if (battle_action.number < TECHNIQUE_RECORDS && technique_records != NULL) {
                const TechniqueRecord *tr = &technique_records[battle_action.number];
                bool heals = (tr->reach & REACH_HEALS) != 0;
                int kind = classify_element_bits((u8)(tr->elements & ELEMENT_BITS), heals, true);
                return palette_for_kind(kind, battle_action.critical);
            }
            return palette_for_kind(SPELL_KIND_PHYSICAL_TECH, battle_action.critical);
        } else {
            if (battle_action.number < ENEMY_TECHNIQUES && enemy_techniques != NULL) {
                const EnemyAttack *ea = &enemy_techniques[battle_action.number];
                bool heals = (ea->reach & REACH_HEALS) != 0;
                bool is_mag = (ea->elements & SORT_MAGIC) != 0;
                int kind = classify_element_bits((u8)(ea->elements & ELEMENT_BITS), heals, is_mag);
                if (kind == SPELL_KIND_NONE) {
                    kind = SPELL_KIND_PHYSICAL_TECH;
                }
                return palette_for_kind(kind, battle_action.critical);
            }
            return palette_for_kind(SPELL_KIND_PHYSICAL_TECH, battle_action.critical);
        }
    }

    if (battle_action.kind == ACTION_ITEM) {
        return palette_for_kind(SPELL_KIND_HEAL, false);
    }

    if (battle_action.kind == ACTION_ATTACK) {
        return palette_for_kind(SPELL_KIND_PHYSICAL_HIT, battle_action.critical);
    }

    return palette_for_kind(SPELL_KIND_NONE, false);
}

/* Adds or clusters a spell anchor (merges points within merge_dist dots into one coherent light). */
static void add_clustered_anchor(SpellAnchor anchors[BATTLE_ANCHORS_MAX], int *count,
                                 float x, float y, float scale, bool casts_shadows,
                                 bool is_impact, float merge_dist)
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
            return;
        }
    }
    if (*count < BATTLE_ANCHORS_MAX) {
        anchors[(*count)++] = (SpellAnchor){
            .x = x, .y = y, .scale = scale,
            .casts_shadows = casts_shadows, .is_impact = is_impact
        };
    }
}

/* Collects live screen-space positions of active battle Tech/Magic visual effects. */
static int collect_spell_anchors(const SpellPalette *pal, SpellAnchor anchors[BATTLE_ANCHORS_MAX])
{
    int count = 0;
    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);

    /* 1. Active effect sprites (fireballs, flame toss, slash arcs, lightning sparks, etc.). */
    for (unsigned n = 0; n < EFFECT_SPRITES; n++) {
        const EffectSprite *ef = &effect_sprites[n];
        if (!ef->shown || ef->play.frames_left == 0) {
            continue;
        }
        float bx = (float)(sprite_mover(n)->x + ef->shift_x + field_slide_x);
        float by = (float)(sprite_mover(n)->y + ef->shift_y + field_slide_y);
        float cx = bx + 8.0f;
        float cy = by + 8.0f;

        const EffectLayout *layout = effect_layout(action_look.layouts, ef->picture);
        if (layout != NULL && layout->count > 0 && effect_pieces != NULL) {
            float sx_sum = 0.0f, sy_sum = 0.0f;
            for (unsigned i = 0; i < layout->count; i++) {
                const EffectPiece *pc = &effect_pieces[layout->first + i];
                sx_sum += bx + (float)pc->x + 8.0f;
                sy_sum += by + (float)pc->y + 8.0f;
            }
            cx = sx_sum / (float)layout->count;
            cy = sy_sum / (float)layout->count;
        }

        float px = bl_pic_x(cx);
        float py = bl_pic_y(cy);
        if (px < -48.0f || px > pic_w + 48.0f || py < -48.0f || py > pic_h + 48.0f) {
            continue;
        }
        float sc = (layout != NULL && layout->count >= 4) ? 1.12f : 1.00f;
        add_clustered_anchor(anchors, &count, px, py, sc, true, false, 30.0f);
    }

    /* 2. Active layer-3 screen effects (Fire, Fire 2, Lightning, Ice, Luminaire, Dark Bomb, etc.). */
    if (screen_effect.running) {
        bool found_shape = false;
        for (int i = 0; i < 2; i++) {
            if (screen_circles[i].radius > 2) {
                float px = bl_pic_x((float)(screen_circles[i].x + field_slide_x));
                float py = bl_pic_y((float)(screen_circles[i].y + field_slide_y));
                if (px >= -48.0f && px <= pic_w + 48.0f && py >= -48.0f && py <= pic_h + 48.0f) {
                    float sc = ls_clampf(0.85f + (float)screen_circles[i].radius / 88.0f, 0.90f, 1.35f);
                    add_clustered_anchor(anchors, &count, px, py, sc, true, true, 36.0f);
                    found_shape = true;
                }
            }
        }
        if (!found_shape) {
            for (int i = 0; i < 2; i++) {
                if (screen_triangles[i].scale > 8) {
                    float px = bl_pic_x((float)(screen_triangles[i].x + field_slide_x));
                    float py = bl_pic_y((float)(screen_triangles[i].y + field_slide_y));
                    if (px >= -48.0f && px <= pic_w + 48.0f && py >= -48.0f && py <= pic_h + 48.0f) {
                        add_clustered_anchor(anchors, &count, px, py, 1.15f, true, true, 36.0f);
                        found_shape = true;
                    }
                }
            }
        }
        /* Fallback for layer-3 spells that scroll tiles over the target without circle/triangle windows. */
        if (!found_shape && screen_effect.layers_taken) {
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
                                     1.18f, true, true, 40.0f);
            } else {
                float fx, fy;
                if (fighter_body_pic(battle_action.main_target, &fx, &fy)) {
                    add_clustered_anchor(anchors, &count, fx, fy, 1.15f, true, true, 40.0f);
                }
            }
        }
    }

    /* 3. Caster hand-charge glow during dramatic magic wind-up (before projectile/screen effect spawns). */
    if (count == 0 && pal->dramatic && !action_show.numbers_shown && action_show.frames >= 2) {
        float ax, ay;
        if (fighter_base_pic(action_show.actor, &ax, &ay)) {
            float tx, ty;
            float ox = 0.0f, oy = -10.0f;
            if (fighter_base_pic(battle_action.main_target, &tx, &ty)) {
                float dx = tx - ax;
                float dy = ty - ay;
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist > 4.0f) {
                    /* Offset slightly toward the target so the caster throws a crisp shadow backward. */
                    ox = (dx / dist) * 14.0f;
                    oy = (dy / dist) * 10.0f - 8.0f;
                }
            }
            float ramp = ls_clampf((float)action_show.frames / 10.0f, 0.35f, 1.0f);
            add_clustered_anchor(anchors, &count, ax + ox, ay + oy, 0.88f * ramp, true, false, 24.0f);
        }
    }

    return count;
}

static void emit_spell_sparks(const SpellPalette *pal, float x, float y, int count, bool big_burst)
{
    if (count <= 0) {
        return;
    }
    ParticleBurst b = {
        .x = x, .y = y,
        .spread = big_burst ? 10.0f : 6.0f,
        .r = pal->spark_r, .g = pal->spark_g, .b = pal->spark_b,
        .speed_min = pal->spark_speed_min * (big_burst ? 1.25f : 0.85f),
        .speed_max = pal->spark_speed_max * (big_burst ? 1.45f : 1.00f),
        .full_circle = true,
        .gravity = pal->spark_gravity,
        .drag = big_burst ? 2.4f : 1.9f,
        .size_min = big_burst ? 1.4f : 1.1f,
        .size_max = big_burst ? 2.6f : 2.1f,
        .life_min = big_burst ? 0.28f : 0.22f,
        .life_max = big_burst ? 0.68f : 0.52f,
        .alpha = 0.96f,
        .additivity = 0.96f,
        .shape = pal->sparks_streaked ? NSHVC_PARTICLE_SPARK : NSHVC_PARTICLE_SOFT,
        .count = count
    };
    lighting_particles_burst(&b);

    /* Secondary warm/glowing soft motes for fiery/magical depth. */
    int motes = big_burst ? (count / 2) : (count >= 2 ? 1 : 0);
    if (motes > 0) {
        ParticleBurst m = {
            .x = x, .y = y,
            .spread = big_burst ? 12.0f : 7.0f,
            .r = pal->ember_r, .g = pal->ember_g, .b = pal->ember_b,
            .speed_min = 8.0f, .speed_max = big_burst ? 42.0f : 24.0f,
            .full_circle = true,
            .gravity = pal->spark_gravity * 0.7f,
            .drag = 1.4f,
            .size_min = 1.4f, .size_max = 2.6f,
            .life_min = 0.35f, .life_max = 0.85f,
            .alpha = 0.82f,
            .additivity = 0.90f,
            .shape = NSHVC_PARTICLE_SOFT,
            .count = motes
        };
        lighting_particles_burst(&m);
    }
}

static void push_spell_light(nshvc_point_light *lights, uint32_t *light_count,
                             const SpellPalette *pal, float x, float y,
                             float scale, float intensity_mul, bool casts_shadows, double t)
{
    if (*light_count >= NSHVC_LIGHTS_MAX || intensity_mul <= 0.01f) {
        return;
    }

    float flk = 1.0f;
    float shm = 1.0f;
    if (pal->kind == SPELL_KIND_LIGHTNING) {
        /* Crisp high-frequency electric crackle strobe. */
        float w = 0.16f * sinf((float)t * 47.0f) + 0.12f * sinf((float)t * 79.0f + 1.4f);
        flk = ls_clampf(1.0f + w * pal->flicker_amt, 0.72f, 1.32f);
        shm = ls_clampf(1.15f + 0.55f * sinf((float)t * 61.0f), 0.50f, 2.00f);
    } else if (pal->flicker_amt > 0.01f) {
        float w = 0.07f * sinf((float)t * 11.3f)
                + 0.05f * sinf((float)t * 23.7f + 1.1f)
                + 0.03f * sinf((float)t * 41.1f + 2.3f);
        flk = 1.0f + w * pal->flicker_amt;
        shm = ls_clampf(1.0f + 0.45f * sinf((float)t * 19.7f) * pal->flicker_amt, 0.55f, 1.85f);
    }

    float rad = pal->radius * scale * (0.96f + 0.04f * flk);
    lights[(*light_count)++] = (nshvc_point_light){
        .x = x, .y = y,
        .radius = rad,
        .inner_radius = pal->inner_radius * scale,
        .r = pal->r, .g = pal->g, .b = pal->b,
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
            .radius = rad * 0.34f,
            .inner_radius = pal->inner_radius * scale * 0.65f,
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

    bool spell_live = (pal.kind != SPELL_KIND_NONE) && !action_show.numbers_shown;
    if (spell_live) {
        anchor_count = collect_spell_anchors(&pal, anchors);
    }

    /* Detect damage-number impact transition -> trigger crisp radial spark burst + smooth afterglow. */
    bool impact_now = action_show.playing && action_show.numbers_shown && !bstate.prev_numbers
                      && pal.kind != SPELL_KIND_NONE;
    if (impact_now) {
        float ix = 0.0f, iy = 0.0f;
        bool has_pos = fighter_body_pic(battle_action.main_target, &ix, &iy);
        if (!has_pos && bstate.has_afterglow) {
            ix = bstate.ag_x;
            iy = bstate.ag_y;
            has_pos = true;
        }
        if (has_pos) {
            int burst_n = pal.dramatic ? 22 : (battle_action.critical ? 16 : 8);
            emit_spell_sparks(&pal, ix, iy, burst_n, true);
            bstate.has_afterglow = true;
            bstate.ag_x = ix;
            bstate.ag_y = iy;
            bstate.ag_timer = 0.0f;
            bstate.ag_duration = pal.dramatic ? 0.32f : 0.16f;
            bstate.ag_pal = pal;
        }
    }

    /* Track last live dramatic spell position for smooth afterglow when spell finishes. */
    if (anchor_count > 0) {
        bstate.has_afterglow = true;
        bstate.ag_x = anchors[0].x;
        bstate.ag_y = anchors[0].y;
        bstate.ag_timer = 0.0f;
        bstate.ag_duration = pal.dramatic ? 0.30f : 0.14f;
        bstate.ag_pal = pal;
    } else if (bstate.has_afterglow) {
        bstate.ag_timer += (float)dt;
        if (bstate.ag_timer >= bstate.ag_duration) {
            bstate.has_afterglow = false;
        }
    }

    /* Smooth dramatic envelope: ramps up rapidly while a spell fires, decays smoothly afterward. */
    bool want_drama = (anchor_count > 0 && pal.dramatic)
                   || (bstate.has_afterglow && bstate.ag_pal.dramatic && bstate.ag_timer < 0.16f);
    float target_drama = want_drama ? 1.0f : 0.0f;
    float rate = want_drama ? 9.0f : 3.2f;
    float step = (float)dt * rate;
    if (bstate.drama < target_drama) {
        bstate.drama = ls_clampf(bstate.drama + step, 0.0f, target_drama);
    } else {
        bstate.drama = ls_clampf(bstate.drama - step, target_drama, 1.0f);
    }

    /* Apply dramatic arena contrast so spell point lights dominate and cast vivid radial shadows. */
    const SpellPalette *active_pal = (anchor_count > 0) ? &pal
                                   : (bstate.has_afterglow ? &bstate.ag_pal : NULL);
    if (bstate.drama > 0.001f && active_pal != NULL && active_pal->dramatic) {
        float d = bstate.drama;
        float amb_mul = bl_lerpf(1.0f, active_pal->drama_ambient_mul, d);
        /* Keep slight cool cavern/night blue bias in the dimmed ambient floor so warm fire pops. */
        L->ambient_r = ls_clampf(L->ambient_r * amb_mul, 0.05f, 1.0f);
        L->ambient_g = ls_clampf(L->ambient_g * (amb_mul + 0.04f * d), 0.07f, 1.0f);
        L->ambient_b = ls_clampf(L->ambient_b * (amb_mul + 0.16f * d), 0.12f, 1.0f);
        /* Attenuate global directional sun during spell peaks so spell lights drive cast shadows. */
        L->dir_intensity *= bl_lerpf(1.0f, 0.16f, d);
        L->shadow_length = bl_lerpf(L->shadow_length, 0.96f, d);
        L->shadow_softness = bl_lerpf(L->shadow_softness, 0.44f, d);
        L->rim_strength = ls_clampf(bl_lerpf(L->rim_strength, 0.95f * G->rim_scale, d), 0.0f, 2.0f);
        L->body_shade = bl_lerpf(L->body_shade, 0.70f, d);
        L->warmth_lift = bl_lerpf(L->warmth_lift, 0.18f, d);
        L->contact_ao = bl_lerpf(L->contact_ao, 0.52f, d);

        /* Ensure fighter shadows remain bold & crisp during spells even on bright daytime maps. */
        float min_shadow_op = ls_clampf(0.84f * G->shadow_strength, 0.0f, 1.0f);
        for (uint32_t i = 0; i < shadow_count; i++) {
            if (shadows[i].kind == 0) {
                float boosted = bl_lerpf(shadows[i].opacity, min_shadow_op, d);
                if (boosted > shadows[i].opacity) {
                    shadows[i].opacity = boosted;
                }
            }
        }
    }

    float light_mul = G->light_scale;

    /* Submit live spell point lights + continuous trail sparks. */
    if (anchor_count > 0) {
        /* Make sure battle spell lights always fit by trimming tail cores if scene lights filled buffer. */
        uint32_t reserve = (uint32_t)(anchor_count * 2);
        if (*light_count + reserve > NSHVC_LIGHTS_MAX && *light_count > reserve) {
            *light_count = NSHVC_LIGHTS_MAX - reserve;
        }
        for (int i = 0; i < anchor_count; i++) {
            push_spell_light(lights, light_count, &pal,
                             anchors[i].x, anchors[i].y,
                             anchors[i].scale, light_mul, anchors[i].casts_shadows, t);
        }

        /* Emit continuous sparks along active spell flight / charge. */
        bstate.spark_accum += pal.spark_rate * (float)dt;
        int emit_n = (int)bstate.spark_accum;
        if (emit_n > 0) {
            bstate.spark_accum -= (float)emit_n;
            if (emit_n > 8) emit_n = 8;
            int per = emit_n / anchor_count;
            int rem = emit_n % anchor_count;
            for (int i = 0; i < anchor_count; i++) {
                int c = per + (i < rem ? 1 : 0);
                if (c > 0) {
                    emit_spell_sparks(&pal, anchors[i].x, anchors[i].y, c, false);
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
            push_spell_light(lights, light_count, &bstate.ag_pal,
                             bstate.ag_x, bstate.ag_y,
                             1.0f + 0.18f * u, light_mul * decay,
                             bstate.ag_pal.dramatic && decay > 0.25f, t);
        }
    }

    bstate.prev_numbers = action_show.playing && action_show.numbers_shown;
    bstate.prev_playing = action_show.playing;
}
