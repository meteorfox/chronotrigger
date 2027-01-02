/*
 * lighting_defaults.c: immutable built-in factory defaults for global settings, curated mood presets,
 * era light source templates, and vertical-slice scene baselines.
 */
#include <stdio.h>
#include <string.h>

#include "lighting/lighting_config_internal.h"

static const LightingGlobal factory_global = {
    .schema_version = LIGHTING_SCHEMA_VERSION,
    .shadow_style = NSHVC_SHADOW_SPRITE,
    .shadow_strength = 1.00f,
    .rim_scale = 1.00f,
    .light_scale = 1.00f,
    .ambient_lift = 0.00f,
    .default_preset = "1000ad_outdoor"
};

static const LightingPreset factory_presets[] = {
    {
        .id = "1000ad_outdoor", .label = "1000AD OUTDOOR", .indoor = false,
        .ambient_r = 0.76f, .ambient_g = 0.80f, .ambient_b = 0.88f,
        .dir_r = 1.00f, .dir_g = 0.94f, .dir_b = 0.80f,
        .dir_intensity = 0.34f, .dir_angle = 235.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.06f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.50f, .shadow_length = 0.95f,
        .shadow_softness = 0.46f, .rim_strength = 0.32f, .body_shade = 0.38f, .contact_ao = 0.42f
    },
    {
        .id = "1000ad_indoor", .label = "1000AD INDOOR", .indoor = true,
        .ambient_r = 0.36f, .ambient_g = 0.35f, .ambient_b = 0.40f,
        .dir_r = 1.00f, .dir_g = 0.93f, .dir_b = 0.76f,
        .dir_intensity = 0.00f, .dir_angle = 265.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.08f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.62f, .shadow_length = 0.90f,
        .shadow_softness = 0.50f, .rim_strength = 0.45f, .body_shade = 0.54f, .contact_ao = 0.45f
    },
    {
        .id = "600ad_outdoor", .label = "600AD OUTDOOR", .indoor = false,
        .ambient_r = 0.68f, .ambient_g = 0.73f, .ambient_b = 0.82f,
        .dir_r = 1.00f, .dir_g = 0.90f, .dir_b = 0.74f,
        .dir_intensity = 0.28f, .dir_angle = 240.0f, .dir_shadow_scale = 0.95f, .warmth_lift = 0.10f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.58f, .shadow_length = 0.98f,
        .shadow_softness = 0.50f, .rim_strength = 0.38f, .body_shade = 0.42f, .contact_ao = 0.45f
    },
    {
        .id = "600ad_indoor", .label = "600AD INDOOR", .indoor = true,
        .ambient_r = 0.32f, .ambient_g = 0.26f, .ambient_b = 0.24f,
        .dir_r = 1.00f, .dir_g = 0.82f, .dir_b = 0.58f,
        .dir_intensity = 0.00f, .dir_angle = 260.0f, .dir_shadow_scale = 0.85f, .warmth_lift = 0.16f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.70f, .shadow_length = 0.95f,
        .shadow_softness = 0.48f, .rim_strength = 0.48f, .body_shade = 0.58f, .contact_ao = 0.50f
    },
    {
        .id = "600ad_night", .label = "600AD NIGHT", .indoor = false,
        .ambient_r = 0.20f, .ambient_g = 0.24f, .ambient_b = 0.44f,
        .dir_r = 0.58f, .dir_g = 0.72f, .dir_b = 1.00f,
        .dir_intensity = 0.22f, .dir_angle = 250.0f, .dir_shadow_scale = 0.85f, .warmth_lift = 0.14f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.82f, .shadow_length = 1.00f,
        .shadow_softness = 0.42f, .rim_strength = 0.52f, .body_shade = 0.65f, .contact_ao = 0.50f
    },
    {
        .id = "magus_castle", .label = "600AD MAGUS", .indoor = false,
        .ambient_r = 0.16f, .ambient_g = 0.18f, .ambient_b = 0.32f,
        .dir_r = 0.55f, .dir_g = 0.65f, .dir_b = 1.00f,
        .dir_intensity = 0.00f, .dir_angle = 270.0f, .dir_shadow_scale = 1.00f, .warmth_lift = 0.18f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.75f, .shadow_length = 1.00f,
        .shadow_softness = 0.40f, .rim_strength = 0.85f, .body_shade = 0.65f, .contact_ao = 0.50f
    },
    {
        .id = "2300ad_outdoor", .label = "2300AD OUTDOOR", .indoor = false,
        .ambient_r = 0.54f, .ambient_g = 0.58f, .ambient_b = 0.56f,
        .dir_r = 0.84f, .dir_g = 0.86f, .dir_b = 0.78f,
        .dir_intensity = 0.22f, .dir_angle = 260.0f, .dir_shadow_scale = 1.10f, .warmth_lift = 0.04f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.58f, .shadow_length = 1.02f,
        .shadow_softness = 0.62f, .rim_strength = 0.34f, .body_shade = 0.46f, .contact_ao = 0.46f
    },
    {
        .id = "2300ad_indoor", .label = "2300AD INDOOR", .indoor = true,
        .ambient_r = 0.22f, .ambient_g = 0.27f, .ambient_b = 0.29f,
        .dir_r = 0.76f, .dir_g = 0.94f, .dir_b = 0.86f,
        .dir_intensity = 0.00f, .dir_angle = 270.0f, .dir_shadow_scale = 0.95f, .warmth_lift = 0.02f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.72f, .shadow_length = 0.95f,
        .shadow_softness = 0.46f, .rim_strength = 0.55f, .body_shade = 0.58f, .contact_ao = 0.50f
    },
    {
        .id = "65mbc_outdoor", .label = "65MBC OUTDOOR", .indoor = false,
        .ambient_r = 0.78f, .ambient_g = 0.78f, .ambient_b = 0.74f,
        .dir_r = 1.00f, .dir_g = 0.92f, .dir_b = 0.72f,
        .dir_intensity = 0.38f, .dir_angle = 225.0f, .dir_shadow_scale = 0.88f, .warmth_lift = 0.10f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.52f, .shadow_length = 0.95f,
        .shadow_softness = 0.42f, .rim_strength = 0.36f, .body_shade = 0.40f, .contact_ao = 0.44f
    },
    {
        .id = "65mbc_indoor", .label = "65MBC INDOOR", .indoor = true,
        .ambient_r = 0.32f, .ambient_g = 0.24f, .ambient_b = 0.19f,
        .dir_r = 1.00f, .dir_g = 0.76f, .dir_b = 0.44f,
        .dir_intensity = 0.00f, .dir_angle = 265.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.18f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.72f, .shadow_length = 0.95f,
        .shadow_softness = 0.46f, .rim_strength = 0.48f, .body_shade = 0.58f, .contact_ao = 0.54f
    },
    {
        .id = "zeal_outdoor", .label = "12KBC ZEAL OUT", .indoor = false,
        .ambient_r = 0.74f, .ambient_g = 0.82f, .ambient_b = 0.96f,
        .dir_r = 1.00f, .dir_g = 0.97f, .dir_b = 0.88f,
        .dir_intensity = 0.36f, .dir_angle = 230.0f, .dir_shadow_scale = 0.85f, .warmth_lift = 0.14f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.44f, .shadow_length = 0.88f,
        .shadow_softness = 0.48f, .rim_strength = 0.52f, .body_shade = 0.42f, .contact_ao = 0.38f
    },
    {
        .id = "zeal_indoor", .label = "12KBC ZEAL IN", .indoor = true,
        .ambient_r = 0.46f, .ambient_g = 0.52f, .ambient_b = 0.64f,
        .dir_r = 0.88f, .dir_g = 0.94f, .dir_b = 1.00f,
        .dir_intensity = 0.00f, .dir_angle = 265.0f, .dir_shadow_scale = 0.85f, .warmth_lift = 0.10f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.52f, .shadow_length = 0.90f,
        .shadow_softness = 0.52f, .rim_strength = 0.48f, .body_shade = 0.46f, .contact_ao = 0.42f
    },
    {
        .id = "dark_ages_outdoor", .label = "12KBC SNOW OUT", .indoor = false,
        .ambient_r = 0.52f, .ambient_g = 0.62f, .ambient_b = 0.80f,
        .dir_r = 0.80f, .dir_g = 0.90f, .dir_b = 1.00f,
        .dir_intensity = 0.24f, .dir_angle = 255.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.10f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.50f, .shadow_length = 0.92f,
        .shadow_softness = 0.60f, .rim_strength = 0.48f, .body_shade = 0.44f, .contact_ao = 0.42f
    },
    {
        .id = "omen_indoor", .label = "12KBC OMEN IN", .indoor = true,
        .ambient_r = 0.18f, .ambient_g = 0.14f, .ambient_b = 0.28f,
        .dir_r = 0.68f, .dir_g = 0.36f, .dir_b = 1.00f,
        .dir_intensity = 0.00f, .dir_angle = 270.0f, .dir_shadow_scale = 1.00f, .warmth_lift = 0.14f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.78f, .shadow_length = 1.00f,
        .shadow_softness = 0.40f, .rim_strength = 0.80f, .body_shade = 0.66f, .contact_ao = 0.52f
    },
    {
        .id = "eot_void", .label = "END OF TIME", .indoor = false,
        .ambient_r = 0.18f, .ambient_g = 0.22f, .ambient_b = 0.34f,
        .dir_r = 0.64f, .dir_g = 0.76f, .dir_b = 1.00f,
        .dir_intensity = 0.08f, .dir_angle = 260.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.12f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.72f, .shadow_length = 0.96f,
        .shadow_softness = 0.48f, .rim_strength = 0.62f, .body_shade = 0.58f, .contact_ao = 0.48f
    },
    {
        .id = "1999ad_outdoor", .label = "1999AD LAVOS", .indoor = false,
        .ambient_r = 0.54f, .ambient_g = 0.42f, .ambient_b = 0.44f,
        .dir_r = 1.00f, .dir_g = 0.62f, .dir_b = 0.34f,
        .dir_intensity = 0.36f, .dir_angle = 260.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.20f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.58f, .shadow_length = 0.96f,
        .shadow_softness = 0.54f, .rim_strength = 0.60f, .body_shade = 0.50f, .contact_ao = 0.44f
    },
    {
        .id = "cave_dark", .label = "CAVE DARK", .indoor = true,
        .ambient_r = 0.18f, .ambient_g = 0.20f, .ambient_b = 0.28f,
        .dir_r = 0.52f, .dir_g = 0.65f, .dir_b = 0.85f,
        .dir_intensity = 0.00f, .dir_angle = 270.0f, .dir_shadow_scale = 0.95f, .warmth_lift = 0.12f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.80f, .shadow_length = 1.05f,
        .shadow_softness = 0.45f, .rim_strength = 0.55f, .body_shade = 0.60f, .contact_ao = 0.55f
    },
    {
        .id = "dungeon_torch", .label = "DUNGEON TORCH", .indoor = true,
        .ambient_r = 0.22f, .ambient_g = 0.22f, .ambient_b = 0.30f,
        .dir_r = 0.60f, .dir_g = 0.68f, .dir_b = 0.90f,
        .dir_intensity = 0.00f, .dir_angle = 270.0f, .dir_shadow_scale = 0.90f, .warmth_lift = 0.16f,
        .shadow_style = NSHVC_SHADOW_SPRITE, .shadow_opacity = 0.78f, .shadow_length = 1.05f,
        .shadow_softness = 0.42f, .rim_strength = 0.65f, .body_shade = 0.62f, .contact_ao = 0.52f
    }
};

static const LightTemplate factory_light_templates[] = {
    /* ---- COMMON (reusable across any era) ---- */
    {
        .id = "warm_torch", .era = "common", .era_index = LIGHT_ERA_COMMON,
        .tuning = {
            .name = "WARM TORCH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.56f, .b = 0.16f, .core_r = 1.00f, .core_g = 0.88f, .core_b = 0.48f,
            .radius = 72.0f, .inner_radius = 6.0f, .intensity = 1.45f, .falloff = 1.85f,
            .flicker_amt = 0.85f, .core_intensity = 0.35f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },
    {
        .id = "day_window", .era = "common", .era_index = LIGHT_ERA_COMMON,
        .tuning = {
            .name = "DAY WINDOW", .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.93f, .b = 0.76f, .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.88f,
            .radius = 155.0f, .inner_radius = 10.0f, .intensity = 0.96f, .falloff = 1.80f,
            .flicker_amt = 0.00f, .core_intensity = 0.06f, .dir_angle = 90.0f, .cone_deg = 52.0f, .width = 32.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "curtain_slit", .era = "common", .era_index = LIGHT_ERA_COMMON,
        .tuning = {
            .name = "CURTAIN SLIT", .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.88f, .b = 0.66f, .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.82f,
            .radius = 115.0f, .inner_radius = 6.0f, .intensity = 0.58f, .falloff = 1.60f,
            .flicker_amt = 0.00f, .core_intensity = 0.08f, .dir_angle = 90.0f, .cone_deg = 16.0f, .width = 6.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "moon_window", .era = "common", .era_index = LIGHT_ERA_COMMON,
        .tuning = {
            .name = "MOON WINDOW", .shape = NSHVC_LIGHT_AREA,
            .r = 0.58f, .g = 0.74f, .b = 1.00f, .core_r = 0.84f, .core_g = 0.92f, .core_b = 1.00f,
            .radius = 140.0f, .inner_radius = 8.0f, .intensity = 0.82f, .falloff = 1.75f,
            .flicker_amt = 0.00f, .core_intensity = 0.05f, .dir_angle = 90.0f, .cone_deg = 46.0f, .width = 30.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "wall_sconce", .era = "common", .era_index = LIGHT_ERA_COMMON,
        .tuning = {
            .name = "WALL SCONCE", .shape = NSHVC_LIGHT_SPOT,
            .r = 1.00f, .g = 0.76f, .b = 0.42f, .core_r = 1.00f, .core_g = 0.94f, .core_b = 0.72f,
            .radius = 88.0f, .inner_radius = 6.0f, .intensity = 1.25f, .falloff = 1.75f,
            .flicker_amt = 0.25f, .core_intensity = 0.18f, .dir_angle = 90.0f, .cone_deg = 52.0f, .width = 20.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "cozy_hearth", .era = "common", .era_index = LIGHT_ERA_COMMON,
        .tuning = {
            .name = "COZY HEARTH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.48f, .b = 0.14f, .core_r = 1.00f, .core_g = 0.86f, .core_b = 0.44f,
            .radius = 96.0f, .inner_radius = 10.0f, .intensity = 1.55f, .falloff = 1.70f,
            .flicker_amt = 0.75f, .core_intensity = 0.42f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },

    /* ---- 1000 A.D. (Present / Guardia) ---- */
    {
        .id = "cottage_window", .era = "1000ad", .era_index = LIGHT_ERA_1000AD,
        .tuning = {
            .name = "COTTAGE WIN", .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.94f, .b = 0.78f, .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.90f,
            .radius = 148.0f, .inner_radius = 8.0f, .intensity = 1.05f, .falloff = 1.85f,
            .flicker_amt = 0.00f, .core_intensity = 0.06f, .dir_angle = 90.0f, .cone_deg = 62.0f, .width = 22.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "fair_lantern", .era = "1000ad", .era_index = LIGHT_ERA_1000AD,
        .tuning = {
            .name = "FAIR LANTERN", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.80f, .b = 0.38f, .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.74f,
            .radius = 68.0f, .inner_radius = 8.0f, .intensity = 1.15f, .falloff = 1.75f,
            .flicker_amt = 0.18f, .core_intensity = 0.24f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = false, .jitter = false
    },
    {
        .id = "truce_lamp", .era = "1000ad", .era_index = LIGHT_ERA_1000AD,
        .tuning = {
            .name = "TRUCE LAMP", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.82f, .b = 0.50f, .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.82f,
            .radius = 84.0f, .inner_radius = 6.0f, .intensity = 1.10f, .falloff = 1.80f,
            .flicker_amt = 0.08f, .core_intensity = 0.16f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "castle_torch", .era = "1000ad", .era_index = LIGHT_ERA_1000AD,
        .tuning = {
            .name = "CASTLE TORCH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.62f, .b = 0.22f, .core_r = 1.00f, .core_g = 0.90f, .core_b = 0.54f,
            .radius = 78.0f, .inner_radius = 6.0f, .intensity = 1.35f, .falloff = 1.85f,
            .flicker_amt = 0.68f, .core_intensity = 0.28f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },
    {
        .id = "hall_skylight", .era = "1000ad", .era_index = LIGHT_ERA_1000AD,
        .tuning = {
            .name = "HALL SKYLIGHT", .shape = NSHVC_LIGHT_SPOT,
            .r = 1.00f, .g = 0.95f, .b = 0.82f, .core_r = 1.00f, .core_g = 0.99f, .core_b = 0.92f,
            .radius = 150.0f, .inner_radius = 14.0f, .intensity = 1.00f, .falloff = 1.65f,
            .flicker_amt = 0.00f, .core_intensity = 0.08f, .dir_angle = 90.0f, .cone_deg = 42.0f, .width = 28.0f
        },
        .casts_shadows = true, .jitter = false
    },

    /* ---- 600 A.D. (Middle Ages / Magus's Castle) ---- */
    {
        .id = "forest_campfire", .era = "600ad", .era_index = LIGHT_ERA_600AD,
        .tuning = {
            .name = "CAMPFIRE", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.27f, .b = 0.04f, .core_r = 1.00f, .core_g = 0.50f, .core_b = 0.12f,
            .radius = 136.0f, .inner_radius = 14.0f, .intensity = 1.88f, .falloff = 2.15f,
            .flicker_amt = 0.96f, .core_intensity = 0.68f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },
    {
        .id = "medieval_torch", .era = "600ad", .era_index = LIGHT_ERA_600AD,
        .tuning = {
            .name = "MEDIEVAL TORCH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.50f, .b = 0.14f, .core_r = 1.00f, .core_g = 0.82f, .core_b = 0.40f,
            .radius = 68.0f, .inner_radius = 5.0f, .intensity = 1.48f, .falloff = 1.95f,
            .flicker_amt = 0.95f, .core_intensity = 0.34f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },
    {
        .id = "magus_blue_flame", .era = "600ad", .era_index = LIGHT_ERA_600AD,
        .tuning = {
            .name = "BLUE FLAME", .shape = NSHVC_LIGHT_POINT,
            .r = 0.09f, .g = 0.46f, .b = 1.00f, .core_r = 0.62f, .core_g = 0.92f, .core_b = 1.00f,
            .radius = 56.0f, .inner_radius = 6.0f, .intensity = 1.15f, .falloff = 1.70f,
            .flicker_amt = 0.82f, .core_intensity = 0.28f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f,
            .floor_up = true
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "candelabra", .era = "600ad", .era_index = LIGHT_ERA_600AD,
        .tuning = {
            .name = "CANDELABRA", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.44f, .b = 0.10f, .core_r = 1.00f, .core_g = 0.88f, .core_b = 0.55f,
            .radius = 60.0f, .inner_radius = 4.0f, .intensity = 1.18f, .falloff = 1.90f,
            .flicker_amt = 0.85f, .core_intensity = 0.14f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = false, .jitter = false
    },
    {
        .id = "spire_window", .era = "600ad", .era_index = LIGHT_ERA_600AD,
        .tuning = {
            .name = "SPIRE WINDOW", .shape = NSHVC_LIGHT_AREA,
            .r = 0.56f, .g = 0.64f, .b = 1.00f, .core_r = 0.84f, .core_g = 0.88f, .core_b = 1.00f,
            .radius = 128.0f, .inner_radius = 8.0f, .intensity = 0.92f, .falloff = 1.75f,
            .flicker_amt = 0.15f, .core_intensity = 0.08f, .dir_angle = 90.0f, .cone_deg = 44.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "dark_sigil", .era = "600ad", .era_index = LIGHT_ERA_600AD,
        .tuning = {
            .name = "DARK SIGIL", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.14f, .b = 0.48f, .core_r = 1.00f, .core_g = 0.72f, .core_b = 0.86f,
            .radius = 56.0f, .inner_radius = 12.0f, .intensity = 1.55f, .falloff = 1.48f,
            .flicker_amt = 0.42f, .core_intensity = 0.00f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f,
            .floor_up = true, .sigil_glow = true
        },
        .casts_shadows = false, .jitter = false
    },

    /* ---- 2300 A.D. (Ruined Future / Domes & Factory) ---- */
    {
        .id = "dome_reactor", .era = "2300ad", .era_index = LIGHT_ERA_2300AD,
        .tuning = {
            .name = "DOME REACTOR", .shape = NSHVC_LIGHT_POINT,
            .r = 0.24f, .g = 0.84f, .b = 0.94f, .core_r = 0.76f, .core_g = 0.98f, .core_b = 1.00f,
            .radius = 84.0f, .inner_radius = 10.0f, .intensity = 1.18f, .falloff = 1.65f,
            .flicker_amt = 0.16f, .core_intensity = 0.28f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "fluorescent", .era = "2300ad", .era_index = LIGHT_ERA_2300AD,
        .tuning = {
            .name = "FLUORESCENT", .shape = NSHVC_LIGHT_AREA,
            .r = 0.76f, .g = 0.96f, .b = 0.86f, .core_r = 0.92f, .core_g = 1.00f, .core_b = 0.96f,
            .radius = 124.0f, .inner_radius = 8.0f, .intensity = 0.88f, .falloff = 1.80f,
            .flicker_amt = 0.28f, .core_intensity = 0.10f, .dir_angle = 90.0f, .cone_deg = 58.0f, .width = 36.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "furnace_vent", .era = "2300ad", .era_index = LIGHT_ERA_2300AD,
        .tuning = {
            .name = "FURNACE VENT", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.42f, .b = 0.10f, .core_r = 1.00f, .core_g = 0.80f, .core_b = 0.40f,
            .radius = 82.0f, .inner_radius = 10.0f, .intensity = 1.38f, .falloff = 1.60f,
            .flicker_amt = 0.48f, .core_intensity = 0.32f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f,
            .floor_up = true
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "alarm_beacon", .era = "2300ad", .era_index = LIGHT_ERA_2300AD,
        .tuning = {
            .name = "ALARM BEACON", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.16f, .b = 0.12f, .core_r = 1.00f, .core_g = 0.64f, .core_b = 0.56f,
            .radius = 74.0f, .inner_radius = 6.0f, .intensity = 1.30f, .falloff = 1.65f,
            .flicker_amt = 1.15f, .core_intensity = 0.35f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = false, .jitter = false
    },
    {
        .id = "broken_skylight", .era = "2300ad", .era_index = LIGHT_ERA_2300AD,
        .tuning = {
            .name = "SKYLIGHT", .shape = NSHVC_LIGHT_AREA,
            .r = 0.80f, .g = 0.84f, .b = 0.76f, .core_r = 0.94f, .core_g = 0.96f, .core_b = 0.90f,
            .radius = 145.0f, .inner_radius = 10.0f, .intensity = 0.76f, .falloff = 1.75f,
            .flicker_amt = 0.00f, .core_intensity = 0.04f, .dir_angle = 90.0f, .cone_deg = 48.0f, .width = 34.0f
        },
        .casts_shadows = true, .jitter = false
    },

    /* ---- 65,000,000 B.C. (Prehistory) ---- */
    {
        .id = "cave_bonfire", .era = "65mbc", .era_index = LIGHT_ERA_65MBC,
        .tuning = {
            .name = "CAVE BONFIRE", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.52f, .b = 0.14f, .core_r = 1.00f, .core_g = 0.88f, .core_b = 0.44f,
            .radius = 112.0f, .inner_radius = 12.0f, .intensity = 1.65f, .falloff = 1.65f,
            .flicker_amt = 1.05f, .core_intensity = 0.52f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },
    {
        .id = "lava_pool", .era = "65mbc", .era_index = LIGHT_ERA_65MBC,
        .tuning = {
            .name = "LAVA POOL", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.30f, .b = 0.06f, .core_r = 1.00f, .core_g = 0.74f, .core_b = 0.28f,
            .radius = 96.0f, .inner_radius = 16.0f, .intensity = 1.35f, .falloff = 1.50f,
            .flicker_amt = 0.58f, .core_intensity = 0.38f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f,
            .floor_up = true
        },
        .casts_shadows = false, .jitter = false
    },
    {
        .id = "canopy_shaft", .era = "65mbc", .era_index = LIGHT_ERA_65MBC,
        .tuning = {
            .name = "CANOPY SHAFT", .shape = NSHVC_LIGHT_AREA,
            .r = 0.96f, .g = 0.94f, .b = 0.62f, .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.80f,
            .radius = 148.0f, .inner_radius = 10.0f, .intensity = 0.90f, .falloff = 1.70f,
            .flicker_amt = 0.08f, .core_intensity = 0.06f, .dir_angle = 105.0f, .cone_deg = 40.0f, .width = 28.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "reptite_torch", .era = "65mbc", .era_index = LIGHT_ERA_65MBC,
        .tuning = {
            .name = "REPTITE TORCH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.42f, .b = 0.12f, .core_r = 1.00f, .core_g = 0.82f, .core_b = 0.38f,
            .radius = 74.0f, .inner_radius = 6.0f, .intensity = 1.42f, .falloff = 1.85f,
            .flicker_amt = 0.90f, .core_intensity = 0.36f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },

    /* ---- 12,000 B.C. (Kingdom of Zeal / Dark Ages / Black Omen) ---- */
    {
        .id = "zeal_crystal", .era = "12000bc", .era_index = LIGHT_ERA_12KBC,
        .tuning = {
            .name = "ZEAL CRYSTAL", .shape = NSHVC_LIGHT_POINT,
            .r = 0.42f, .g = 0.86f, .b = 1.00f, .core_r = 0.88f, .core_g = 0.98f, .core_b = 1.00f,
            .radius = 86.0f, .inner_radius = 10.0f, .intensity = 1.22f, .falloff = 1.60f,
            .flicker_amt = 0.22f, .core_intensity = 0.34f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "palace_sunbeam", .era = "12000bc", .era_index = LIGHT_ERA_12KBC,
        .tuning = {
            .name = "PALACE BEAM", .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.96f, .b = 0.84f, .core_r = 1.00f, .core_g = 0.99f, .core_b = 0.94f,
            .radius = 165.0f, .inner_radius = 12.0f, .intensity = 0.98f, .falloff = 1.70f,
            .flicker_amt = 0.00f, .core_intensity = 0.08f, .dir_angle = 90.0f, .cone_deg = 48.0f, .width = 36.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "skyway_portal", .era = "12000bc", .era_index = LIGHT_ERA_12KBC,
        .tuning = {
            .name = "SKYWAY PORTAL", .shape = NSHVC_LIGHT_POINT,
            .r = 0.30f, .g = 0.78f, .b = 1.00f, .core_r = 0.84f, .core_g = 0.96f, .core_b = 1.00f,
            .radius = 74.0f, .inner_radius = 12.0f, .intensity = 1.32f, .falloff = 1.55f,
            .flicker_amt = 0.34f, .core_intensity = 0.40f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f,
            .floor_up = true
        },
        .casts_shadows = false, .jitter = false
    },
    {
        .id = "ice_hearth", .era = "12000bc", .era_index = LIGHT_ERA_12KBC,
        .tuning = {
            .name = "ICE HEARTH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.62f, .b = 0.24f, .core_r = 1.00f, .core_g = 0.90f, .core_b = 0.56f,
            .radius = 86.0f, .inner_radius = 8.0f, .intensity = 1.48f, .falloff = 1.70f,
            .flicker_amt = 0.65f, .core_intensity = 0.38f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = true
    },
    {
        .id = "omen_core", .era = "12000bc", .era_index = LIGHT_ERA_12KBC,
        .tuning = {
            .name = "OMEN CORE", .shape = NSHVC_LIGHT_POINT,
            .r = 0.64f, .g = 0.20f, .b = 0.98f, .core_r = 0.88f, .core_g = 0.58f, .core_b = 1.00f,
            .radius = 96.0f, .inner_radius = 14.0f, .intensity = 1.36f, .falloff = 1.55f,
            .flicker_amt = 0.38f, .core_intensity = 0.36f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = false
    },

    /* ---- END OF TIME ---- */
    {
        .id = "eot_lamp", .era = "eot", .era_index = LIGHT_ERA_EOT,
        .tuning = {
            .name = "EOT LAMP", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.82f, .b = 0.44f, .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.78f,
            .radius = 104.0f, .inner_radius = 8.0f, .intensity = 1.42f, .falloff = 1.75f,
            .flicker_amt = 0.14f, .core_intensity = 0.30f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = true, .jitter = false
    },
    {
        .id = "time_gate", .era = "eot", .era_index = LIGHT_ERA_EOT,
        .tuning = {
            .name = "TIME GATE", .shape = NSHVC_LIGHT_POINT,
            .r = 0.28f, .g = 0.76f, .b = 1.00f, .core_r = 0.80f, .core_g = 0.96f, .core_b = 1.00f,
            .radius = 80.0f, .inner_radius = 12.0f, .intensity = 1.35f, .falloff = 1.55f,
            .flicker_amt = 0.42f, .core_intensity = 0.36f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f,
            .floor_up = true
        },
        .casts_shadows = false, .jitter = false
    },
    {
        .id = "spekkio_glow", .era = "eot", .era_index = LIGHT_ERA_EOT,
        .tuning = {
            .name = "SPEKKIO GLOW", .shape = NSHVC_LIGHT_POINT,
            .r = 0.52f, .g = 0.42f, .b = 1.00f, .core_r = 0.84f, .core_g = 0.80f, .core_b = 1.00f,
            .radius = 110.0f, .inner_radius = 14.0f, .intensity = 1.15f, .falloff = 1.65f,
            .flicker_amt = 0.20f, .core_intensity = 0.22f, .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        },
        .casts_shadows = false, .jitter = false
    }
};

static const ShaftProfileDef factory_shaft_profiles[] = {
    {
        /* Slot 0: built-in procedural fluted cosine/sine wave in light2d_atmosphere.glsl */
        .id = "fluted", .label = "FLUTED", .wrap = false, .edge_softness = 0.0f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "",
        .span_count = 0
    },
    {
        .id = "window", .label = "WINDOW", .wrap = false, .edge_softness = 0.018f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "canopy",
        .span_count = 2,
        .spans = {
            { 0.07f, 0.46f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.54f, 0.93f, 1.00f, 1.00f, 1.00f, 1.00f }
        }
    },
    {
        .id = "curtain_slit", .label = "CURTAIN", .wrap = false, .edge_softness = 0.025f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "",
        .span_count = 2,
        .spans = {
            { 0.36f, 0.48f, 0.95f, 1.00f, 0.96f, 0.88f },
            { 0.53f, 0.64f, 1.00f, 1.00f, 0.98f, 0.92f }
        }
    },
    {
        .id = "bars", .label = "BARS", .wrap = false, .edge_softness = 0.008f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "canopy",
        .span_count = 5,
        .spans = {
            { 0.06f, 0.17f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.25f, 0.36f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.44f, 0.56f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.64f, 0.75f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.83f, 0.94f, 1.00f, 1.00f, 1.00f, 1.00f }
        }
    },
    {
        .id = "stone_piers", .label = "STONE PIERS", .wrap = false, .edge_softness = 0.012f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "",
        .span_count = 3,
        .spans = {
            { 0.06f, 0.28f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.39f, 0.61f, 1.00f, 1.00f, 1.00f, 1.00f },
            { 0.72f, 0.94f, 1.00f, 1.00f, 1.00f, 1.00f }
        }
    },
    {
        .id = "stained_cathedral", .label = "CATHEDRAL", .wrap = false, .edge_softness = 0.010f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "canopy",
        .span_count = 5,
        .spans = {
            { 0.05f, 0.20f, 0.96f, 0.34f, 0.56f, 1.00f },
            { 0.23f, 0.38f, 0.96f, 1.00f, 0.32f, 0.36f },
            { 0.42f, 0.58f, 1.00f, 1.00f, 0.82f, 0.36f },
            { 0.62f, 0.77f, 0.96f, 0.72f, 0.36f, 1.00f },
            { 0.80f, 0.95f, 0.96f, 0.34f, 0.88f, 0.84f }
        }
    },
    {
        .id = "stained_zeal", .label = "ZEAL GLASS", .wrap = false, .edge_softness = 0.014f,
        .default_motion = NSHVC_SHAFT_MOTION_SWELL, .default_secondary = "",
        .span_count = 4,
        .spans = {
            { 0.06f, 0.26f, 0.98f, 0.38f, 0.88f, 1.00f },
            { 0.30f, 0.48f, 1.00f, 0.76f, 0.96f, 1.00f },
            { 0.52f, 0.70f, 0.98f, 0.64f, 0.44f, 1.00f },
            { 0.74f, 0.94f, 0.98f, 1.00f, 0.92f, 0.62f }
        }
    },
    {
        .id = "canopy", .label = "CANOPY", .wrap = true, .edge_softness = 0.032f,
        .default_motion = NSHVC_SHAFT_MOTION_DUAL_SWAY, .default_secondary = "canopy",
        .span_count = 5,
        .spans = {
            { 0.02f, 0.14f, 0.95f, 1.00f, 0.98f, 0.84f },
            { 0.22f, 0.31f, 0.78f, 0.96f, 1.00f, 0.82f },
            { 0.40f, 0.58f, 1.00f, 1.00f, 0.97f, 0.86f },
            { 0.68f, 0.79f, 0.86f, 0.94f, 1.00f, 0.80f },
            { 0.87f, 0.96f, 0.72f, 1.00f, 0.96f, 0.82f }
        }
    },
    {
        .id = "cave_rim", .label = "CAVE RIM", .wrap = false, .edge_softness = 0.030f,
        .default_motion = NSHVC_SHAFT_MOTION_SWELL, .default_secondary = "",
        .span_count = 3,
        .spans = {
            { 0.14f, 0.32f, 0.82f, 0.88f, 0.95f, 1.00f },
            { 0.36f, 0.64f, 1.00f, 0.96f, 0.99f, 1.00f },
            { 0.68f, 0.86f, 0.76f, 0.84f, 0.93f, 1.00f }
        }
    },
    {
        .id = "ruined_slats", .label = "RUINED SLATS", .wrap = false, .edge_softness = 0.014f,
        .default_motion = NSHVC_SHAFT_MOTION_NONE, .default_secondary = "",
        .span_count = 4,
        .spans = {
            { 0.08f, 0.21f, 0.88f, 0.88f, 0.95f, 0.86f },
            { 0.30f, 0.38f, 0.96f, 0.94f, 0.98f, 0.90f },
            { 0.50f, 0.69f, 0.92f, 0.90f, 0.96f, 0.88f },
            { 0.78f, 0.87f, 0.78f, 0.86f, 0.92f, 0.84f }
        }
    }
};

const LightingGlobal *lc_factory_global(void)
{
    return &factory_global;
}

const LightingPreset *lc_factory_presets(int *out_count)
{
    if (out_count != NULL) {
        *out_count = (int)(sizeof factory_presets / sizeof factory_presets[0]);
    }
    return factory_presets;
}

const LightTemplate *lc_factory_light_templates(int *out_count)
{
    if (out_count != NULL) {
        *out_count = (int)(sizeof factory_light_templates / sizeof factory_light_templates[0]);
    }
    return factory_light_templates;
}

const ShaftProfileDef *lc_factory_shaft_profiles(int *out_count)
{
    if (out_count != NULL) {
        *out_count = (int)(sizeof factory_shaft_profiles / sizeof factory_shaft_profiles[0]);
    }
    return factory_shaft_profiles;
}

/* ---- Preset Application & Built-in Factory Scene Builders ---- */

void lighting_state_apply_preset(LightingState *st, int preset_index)
{
    if (st == NULL || lc_store.preset_count <= 0) {
        return;
    }
    if (preset_index < 0 || preset_index >= lc_store.preset_count) {
        preset_index = 0;
    }
    const LightingPreset *p = &lc_store.presets[preset_index];
    lc_copy_str(st->preset_id, sizeof st->preset_id, p->id);
    st->ambient_r = p->ambient_r;
    st->ambient_g = p->ambient_g;
    st->ambient_b = p->ambient_b;
    st->dir_r = p->dir_r;
    st->dir_g = p->dir_g;
    st->dir_b = p->dir_b;
    st->dir_intensity = p->dir_intensity;
    st->dir_angle = p->dir_angle;
    st->dir_shadow_scale = p->dir_shadow_scale;
    st->warmth_lift = p->warmth_lift;
    st->shadow_style = p->shadow_style;
    st->shadow_opacity = p->shadow_opacity;
    st->shadow_length = p->shadow_length;
    st->shadow_softness = p->shadow_softness;
    st->rim_strength = p->rim_strength;
    st->body_shade = p->body_shade;
    st->contact_ao = p->contact_ao;
    st->canopy_dapple = p->canopy_dapple;
    st->mood_mask |= LIGHT_MOOD_AMBIENT | LIGHT_MOOD_DIR_COLOR | LIGHT_MOOD_DIR_INTENSITY
                  | LIGHT_MOOD_DIR_ANGLE | LIGHT_MOOD_DIR_SHADOW_SCL | LIGHT_MOOD_WARMTH_LIFT
                  | LIGHT_MOOD_SHADOW_OPACITY | LIGHT_MOOD_SHADOW_LENGTH | LIGHT_MOOD_SHADOW_SOFTNESS
                  | LIGHT_MOOD_RIM_STRENGTH | LIGHT_MOOD_BODY_SHADE | LIGHT_MOOD_CONTACT_AO;
    if (p->canopy_dapple > 0.001f) {
        st->mood_mask |= LIGHT_MOOD_CANOPY_DAPPLE;
    }
}

void lighting_scene_apply_preset(LightingScene *sc, int preset_index)
{
    if (lc_store.preset_count <= 0) {
        return;
    }
    if (preset_index < 0 || preset_index >= lc_store.preset_count) {
        preset_index = 0;
    }
    const LightingPreset *p = &lc_store.presets[preset_index];
    lc_copy_str(sc->preset_id, sizeof sc->preset_id, p->id);
    sc->indoor = p->indoor;
    sc->ambient_r = p->ambient_r;
    sc->ambient_g = p->ambient_g;
    sc->ambient_b = p->ambient_b;
    sc->dir_r = p->dir_r;
    sc->dir_g = p->dir_g;
    sc->dir_b = p->dir_b;
    sc->dir_intensity = p->dir_intensity;
    sc->dir_angle = p->dir_angle;
    sc->dir_shadow_scale = p->dir_shadow_scale;
    sc->warmth_lift = p->warmth_lift;
    sc->shadow_style = lc_store.live_global.shadow_style;
    sc->shadow_opacity = p->shadow_opacity;
    sc->shadow_length = p->shadow_length;
    sc->shadow_softness = p->shadow_softness;
    sc->rim_strength = p->rim_strength;
    sc->body_shade = p->body_shade;
    sc->contact_ao = p->contact_ao;
    sc->canopy_dapple = p->canopy_dapple;
}

void lighting_config_factory_scene(u16 place, LightingScene *out)
{
    lighting_config_init();
    memset(out, 0, sizeof *out);
    out->place = place;

    int def_idx = lighting_config_find_preset(lc_store.live_global.default_preset);
    if (def_idx < 0) def_idx = 0;
    lighting_scene_apply_preset(out, def_idx);
    snprintf(out->name, sizeof out->name, "Place 0x%03X", (unsigned)place);

    if (place == PLACE_CRONO_KITCHEN) {
        lc_copy_str(out->name, sizeof out->name, "Crono's Kitchen");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "1000ad_indoor");
        out->indoor = true;
        out->ambient_r = 0.36f; out->ambient_g = 0.35f; out->ambient_b = 0.40f;
        out->dir_r = 1.00f; out->dir_g = 0.92f; out->dir_b = 0.72f;
        out->dir_intensity = 0.00f; out->dir_angle = 265.0f; out->dir_shadow_scale = 0.90f;
        out->warmth_lift = 0.07f;
        out->shadow_opacity = 0.65f; out->shadow_length = 0.90f; out->shadow_softness = 0.50f;
        out->rim_strength = 0.45f; out->body_shade = 0.55f; out->contact_ao = 0.45f;

        out->source_count = 2;
        out->sources[0] = (LightSourceTuning){
            .name = "KITCHEN WINDOW",
            .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.93f, .b = 0.75f,
            .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.88f,
            .radius = 196.0f, .inner_radius = 14.0f,
            .intensity = 1.12f, .falloff = 1.38f, .flicker_amt = 0.00f, .core_intensity = 0.10f,
            .dir_angle = 90.0f, .cone_deg = 66.0f, .width = 20.0f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "STAIR LAMP",
            .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.68f, .b = 0.28f,
            .core_r = 1.00f, .core_g = 0.92f, .core_b = 0.62f,
            .radius = 96.0f, .inner_radius = 5.0f,
            .intensity = 0.88f, .falloff = 1.85f, .flicker_amt = 0.22f, .core_intensity = 0.26f,
            .dir_angle = 90.0f, .cone_deg = 55.0f, .width = 24.0f
        };
        out->light_count = 2;
        out->lights[0] = (PlacedLight){ .source_name = "KITCHEN WINDOW", .wx = 104.0f, .wy = 40.0f, .radius_scale = 1.0f, .intensity_scale = 1.0f, .casts_shadows = true };
        out->lights[1] = (PlacedLight){ .source_name = "STAIR LAMP", .wx = 200.0f, .wy = 56.0f, .radius_scale = 1.0f, .intensity_scale = 1.0f, .phase = 1.4f, .casts_shadows = true };
    } else if (place == PLACE_CRONO_BEDROOM) {
        lc_copy_str(out->name, sizeof out->name, "Crono's Bedroom");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "1000ad_indoor");
        out->indoor = true;
        out->ambient_r = 0.25f; out->ambient_g = 0.25f; out->ambient_b = 0.34f;
        out->dir_r = 1.00f; out->dir_g = 0.93f; out->dir_b = 0.74f;
        out->dir_intensity = 0.00f; out->dir_angle = 265.0f; out->dir_shadow_scale = 0.90f;
        out->warmth_lift = 0.05f;
        out->shadow_opacity = 0.65f; out->shadow_length = 0.90f; out->shadow_softness = 0.50f;
        out->rim_strength = 0.46f; out->body_shade = 0.56f; out->contact_ao = 0.45f;

        out->state_count = 1;
        out->states[0] = (LightingState){
            .id = "curtains_open",
            .label = "Curtains Open",
            .transition = 0.35f,
            .has_when_tile = true,
            .tile_layer = 1,
            .tile_id = 0x04B,
            .tile_min_row = 2,
            .tile_col = -1,
            .tile_row = -1,
            .flag_mask = 0xFFu,
            .mood_mask = LIGHT_MOOD_AMBIENT | LIGHT_MOOD_WARMTH_LIFT,
            .ambient_r = 0.40f, .ambient_g = 0.38f, .ambient_b = 0.44f,
            .warmth_lift = 0.12f,
            .shadow_style = NSHVC_SHADOW_SPRITE
        };

        out->source_count = 2;
        out->sources[0] = (LightSourceTuning){
            .name = "BEDROOM WINDOW",
            .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.93f, .b = 0.76f,
            .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.88f,
            .radius = 165.0f, .inner_radius = 10.0f,
            .intensity = 0.96f, .falloff = 1.85f, .flicker_amt = 0.00f, .core_intensity = 0.06f,
            .dir_angle = 90.0f, .cone_deg = 48.0f, .width = 36.0f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "CURTAIN SLIT",
            .shape = NSHVC_LIGHT_AREA,
            .r = 1.00f, .g = 0.88f, .b = 0.66f,
            .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.82f,
            .radius = 115.0f, .inner_radius = 6.0f,
            .intensity = 0.56f, .falloff = 1.60f, .flicker_amt = 0.00f, .core_intensity = 0.08f,
            .dir_angle = 90.0f, .cone_deg = 16.0f, .width = 6.0f
        };
        out->light_count = 2;
        out->lights[0] = (PlacedLight){ .source_name = "BEDROOM WINDOW", .wx = 392.0f, .wy = 44.0f, .radius_scale = 1.0f, .intensity_scale = 1.0f, .casts_shadows = true, .only_when = "curtains_open" };
        out->lights[1] = (PlacedLight){ .source_name = "CURTAIN SLIT", .wx = 392.0f, .wy = 62.0f, .radius_scale = 1.0f, .intensity_scale = 1.0f, .casts_shadows = true, .only_when = "!curtains_open" };
    } else if (place == PLACE_FIONA_CAMPFIRE) {
        lc_copy_str(out->name, sizeof out->name, "Fiona's Forest");
        lighting_scene_apply_preset(out, lighting_config_find_preset("600ad_night"));
        out->shadow_bg2_only = true;
        out->ambient_r = 0.06f; out->ambient_g = 0.17f; out->ambient_b = 0.33f;
        out->dir_r = 0.28f; out->dir_g = 0.56f; out->dir_b = 0.88f;
        out->dir_intensity = 0.05f;
        out->warmth_lift = 0.15f;
        out->shadow_opacity = 0.92f;
        out->shadow_softness = 0.44f;
        out->rim_strength = 0.68f;
        out->body_shade = 0.70f;
        out->contact_ao = 0.54f;

        out->source_count = 1;
        out->sources[0] = (LightSourceTuning){
            .name = "CAMPFIRE",
            .r = 1.00f, .g = 0.27f, .b = 0.04f,
            .core_r = 1.00f, .core_g = 0.50f, .core_b = 0.12f,
            .radius = 136.0f, .inner_radius = 14.0f,
            .intensity = 1.88f, .falloff = 2.15f, .flicker_amt = 0.96f, .core_intensity = 0.68f
        };
        out->light_count = 1;
        out->lights[0] = (PlacedLight){
            .source_name = "CAMPFIRE", .wx = 128.0f, .wy = 163.0f,
            .radius_scale = 1.0f, .intensity_scale = 1.0f, .phase = 0.0f,
            .casts_shadows = true, .jitter = true
        };
        out->prop_shadow_count = 4;
        out->prop_shadows[0] = (PropShadow){ 38.0f, 182.0f, 12.0f, 6.0f, 34.0f, 0.85f, "" };
        out->prop_shadows[1] = (PropShadow){ 230.0f, 178.0f, 12.0f, 6.0f, 34.0f, 0.85f, "" };
        out->prop_shadows[2] = (PropShadow){ 82.0f, 98.0f, 9.0f, 5.0f, 26.0f, 0.85f, "" };
        out->prop_shadows[3] = (PropShadow){ 182.0f, 98.0f, 9.0f, 5.0f, 26.0f, 0.85f, "" };
        out->emitter_count = 3;
        out->emitters[0] = (ParticleEmitter){
            PARTICLE_EMBERS, 128.0f, 155.0f, 3.0f, 1.5f, 1.00f, 0.65f, 0.25f,
            5.0f, 1.0f, 1.0f, 1.15f, 1.00f, 0.0f, 0.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
        out->emitters[1] = (ParticleEmitter){
            PARTICLE_FIREFLIES, 128.0f, 160.0f, 122.0f, 96.0f, 0.62f, 0.77f, 0.42f,
            4.0f, 1.0f, 1.0f, 8.0f, 1.00f, 0.0f, 0.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
        out->emitters[2] = (ParticleEmitter){
            PARTICLE_CANOPY, 128.0f, 48.0f, 120.0f, 38.0f, 0.17f, 0.23f, 0.36f,
            5.0f, 1.0f, 1.0f, 7.5f, 1.00f, 0.0f, 0.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
    } else if (place == PLACE_MAGUS_SANCTUM) {
        lc_copy_str(out->name, sizeof out->name, "Magus's Inner Sanctum");
        lighting_scene_apply_preset(out, lighting_config_find_preset("magus_castle"));

        out->source_count = 5;
        out->sources[0] = (LightSourceTuning){
            .name = "BLUE FLAMES",
            .r = 0.05f, .g = 0.22f, .b = 0.82f,
            .core_r = 0.38f, .core_g = 0.72f, .core_b = 1.00f,
            .radius = 30.0f, .inner_radius = 2.4f,
            .intensity = 0.86f, .falloff = 2.40f, .flicker_amt = 0.22f, .core_intensity = 0.72f,
            .floor_up = true
        };
        out->sources[1] = (LightSourceTuning){
            .name = "STATUE FIRE",
            .r = 1.00f, .g = 0.35f, .b = 0.06f,
            .core_r = 1.00f, .core_g = 0.80f, .core_b = 0.34f,
            .radius = 96.0f, .inner_radius = 12.0f,
            .intensity = 1.85f, .falloff = 1.48f, .flicker_amt = 0.96f, .core_intensity = 0.82f
        };
        out->sources[2] = (LightSourceTuning){
            .name = "CANDELABRAS",
            .r = 1.00f, .g = 0.44f, .b = 0.10f,
            .core_r = 1.00f, .core_g = 0.88f, .core_b = 0.55f,
            .radius = 56.0f, .inner_radius = 4.0f,
            .intensity = 1.12f, .falloff = 1.95f, .flicker_amt = 0.85f, .core_intensity = 0.08f
        };
        out->sources[3] = (LightSourceTuning){
            .name = "SIGIL GLOW",
            .r = 1.00f, .g = 0.12f, .b = 0.44f,
            .core_r = 1.00f, .core_g = 0.70f, .core_b = 0.84f,
            .radius = 54.0f, .inner_radius = 12.0f,
            .intensity = 1.65f, .falloff = 1.45f, .flicker_amt = 0.45f, .core_intensity = 0.00f,
            .floor_up = true, .sigil_glow = true
        };
        out->sources[4] = (LightSourceTuning){
            .name = "ALTAR BACKLIGHT",
            .r = 0.22f, .g = 0.08f, .b = 0.72f,
            .core_r = 0.46f, .core_g = 0.22f, .core_b = 0.92f,
            .radius = 52.0f, .inner_radius = 16.0f,
            .intensity = 0.82f, .falloff = 1.85f, .flicker_amt = 0.14f, .core_intensity = 0.48f,
            .bg_only = true
        };

        out->light_count = 7;
        out->lights[0] = (PlacedLight){ .source_name = "STATUE FIRE", .wx = 87.5f, .wy = 87.2f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .fade_scroll_y0 = 124.0f, .fade_scroll_y1 = 100.0f, .casts_shadows = true };
        out->lights[1] = (PlacedLight){ .source_name = "STATUE FIRE", .wx = 151.5f, .wy = 87.2f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 1.9f, .fade_scroll_y0 = 124.0f, .fade_scroll_y1 = 100.0f, .casts_shadows = true };
        out->lights[2] = (PlacedLight){ .source_name = "CANDELABRAS", .wx = 87.5f, .wy = 121.8f, .radius_scale = 0.95f, .intensity_scale = 0.92f, .phase = 3.1f, .fade_scroll_y0 = 124.0f, .fade_scroll_y1 = 100.0f };
        out->lights[3] = (PlacedLight){ .source_name = "CANDELABRAS", .wx = 119.5f, .wy = 109.1f, .radius_scale = 1.12f, .intensity_scale = 1.08f, .phase = 4.4f, .fade_scroll_y0 = 124.0f, .fade_scroll_y1 = 100.0f };
        out->lights[4] = (PlacedLight){ .source_name = "CANDELABRAS", .wx = 151.5f, .wy = 121.8f, .radius_scale = 0.95f, .intensity_scale = 0.92f, .phase = 5.6f, .fade_scroll_y0 = 124.0f, .fade_scroll_y1 = 100.0f };
        out->lights[5] = (PlacedLight){ .source_name = "SIGIL GLOW", .wx = 120.0f, .wy = 200.5f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.7f, .fade_scroll_y0 = 215.0f, .fade_scroll_y1 = 175.0f };
        out->lights[6] = (PlacedLight){ .source_name = "ALTAR BACKLIGHT", .wx = 120.0f, .wy = 196.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 1.2f, .fade_scroll_y0 = 215.0f, .fade_scroll_y1 = 175.0f };

        out->tile_rule_count = 3;
        out->tile_rules[0] = (TileLightRule){ "BLUE FLAMES", 1, 0x165, 8.0f, 8.0f, 1.00f, 2, true, "" };
        out->tile_rules[1] = (TileLightRule){ "BLUE FLAMES", 1, 0x175, 8.0f, 14.0f, 0.92f, 2, true, "" };
        out->tile_rules[2] = (TileLightRule){ "BLUE FLAMES", 1, 0x166, 16.0f, 16.0f, 0.92f, 2, true, "" };

        out->emitter_count = 4;
        out->emitters[0] = (ParticleEmitter){
            PARTICLE_BRAZIER, 120.0f, 260.0f, 80.0f, 180.0f, 0.55f, 0.91f, 1.00f,
            8.0f, 1.0f, 1.0f, 0.75f, 1.00f, 0.0f, 0.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
        out->emitters[1] = (ParticleEmitter){
            PARTICLE_BLACK_WIND, 128.0f, 220.0f, 120.0f, 90.0f, 0.29f, 0.24f, 0.43f,
            5.0f, 1.0f, 1.0f, 0.45f, 1.00f, 0.0f, 0.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
        out->emitters[2] = (ParticleEmitter){
            PARTICLE_MANA_SIPHON, 120.0f, 186.0f, 72.0f, 44.0f, 0.56f, 0.33f, 0.91f,
            7.0f, 1.0f, 1.0f, 0.85f, 1.00f, 220.0f, 175.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
        out->emitters[3] = (ParticleEmitter){
            PARTICLE_ALTAR_STATIC, 120.0f, 200.0f, 44.0f, 28.0f, 0.85f, 0.38f, 1.00f,
            2.0f, 2.0f, 1.0f, 0.07f, 1.00f, 220.0f, 175.0f, "", 0, 0.0f, 0.0f, 0.0f, 0.0f
        };
    } else if (place == PLACE_MAGUS_GATE) {
        lc_copy_str(out->name, sizeof out->name, "Magus's Castle Gate");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "magus_castle");
        out->ambient_r = 0.22f; out->ambient_g = 0.24f; out->ambient_b = 0.38f;
        out->dir_r = 1.00f; out->dir_g = 0.92f; out->dir_b = 0.72f;
        out->dir_intensity = 0.52f; out->dir_angle = 270.0f; out->dir_shadow_scale = 1.35f;
        out->warmth_lift = 0.22f;
        out->shadow_opacity = 0.70f; out->shadow_length = 1.00f; out->shadow_softness = 0.45f;
        out->rim_strength = 0.65f; out->body_shade = 0.55f; out->contact_ao = 0.50f;

        out->source_count = 2;
        out->sources[0] = (LightSourceTuning){
            .name = "SPIRE WINDOW",
            .r = 1.00f, .g = 0.62f, .b = 0.20f,
            .core_r = 1.00f, .core_g = 0.85f, .core_b = 0.50f,
            .radius = 64.0f, .inner_radius = 6.0f,
            .intensity = 1.45f, .falloff = 2.00f, .flicker_amt = 0.60f, .core_intensity = 0.00f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "WALL TORCHES",
            .r = 1.00f, .g = 0.52f, .b = 0.16f,
            .core_r = 1.00f, .core_g = 0.80f, .core_b = 0.40f,
            .radius = 48.0f, .inner_radius = 4.0f,
            .intensity = 1.35f, .falloff = 2.10f, .flicker_amt = 1.00f, .core_intensity = 0.00f
        };

        out->light_count = 7;
        out->lights[0] = (PlacedLight){ .source_name = "SPIRE WINDOW", .wx = 128.0f, .wy = 246.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "WALL TORCHES", .wx = 39.0f, .wy = 369.0f, .radius_scale = 1.10f, .intensity_scale = 1.00f, .phase = 1.1f };
        out->lights[2] = (PlacedLight){ .source_name = "WALL TORCHES", .wx = 217.0f, .wy = 369.0f, .radius_scale = 1.10f, .intensity_scale = 1.00f, .phase = 2.3f };
        out->lights[3] = (PlacedLight){ .source_name = "WALL TORCHES", .wx = 101.0f, .wy = 349.0f, .radius_scale = 0.85f, .intensity_scale = 1.00f, .phase = 3.2f };
        out->lights[4] = (PlacedLight){ .source_name = "WALL TORCHES", .wx = 155.0f, .wy = 349.0f, .radius_scale = 0.85f, .intensity_scale = 1.00f, .phase = 4.1f };
        out->lights[5] = (PlacedLight){ .source_name = "WALL TORCHES", .wx = 76.0f, .wy = 434.0f, .radius_scale = 0.95f, .intensity_scale = 1.00f, .phase = 5.0f };
        out->lights[6] = (PlacedLight){ .source_name = "WALL TORCHES", .wx = 180.0f, .wy = 434.0f, .radius_scale = 0.95f, .intensity_scale = 1.00f, .phase = 5.8f };
    } else if (place == PLACE_WORLD_1000AD) {
        lc_copy_str(out->name, sizeof out->name, "1000 A.D. Overworld");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "1000ad_outdoor");
        out->ambient_r = 0.76f; out->ambient_g = 0.80f; out->ambient_b = 0.88f;
        out->dir_r = 1.00f; out->dir_g = 0.94f; out->dir_b = 0.80f;
        out->dir_intensity = 0.34f; out->dir_angle = 235.0f; out->dir_shadow_scale = 0.65f;
        out->warmth_lift = 0.08f;
        out->shadow_opacity = 0.42f; out->shadow_length = 0.72f; out->shadow_softness = 0.52f;
        out->rim_strength = 0.32f; out->body_shade = 0.35f; out->contact_ao = 0.32f;
        out->cloud_shadow = 0.36f; out->water_shimmer = 0.36f;

        out->state_count = 1;
        out->states[0] = (LightingState){
            .id = "black_omen", .label = "Black Omen", .transition = 1.20f,
            .tile_layer = 1, .tile_col = -1, .tile_row = -1,
            .has_when_flag = true, .flag_addr = 0x1F7, .flag_mask = 0x08u,
            .mood_mask = LIGHT_MOOD_AMBIENT | LIGHT_MOOD_DIR_INTENSITY | LIGHT_MOOD_CLOUD_SHADOW | LIGHT_MOOD_WATER_SHIMMER,
            .ambient_r = 0.64f, .ambient_g = 0.66f, .ambient_b = 0.78f,
            .dir_intensity = 0.28f, .cloud_shadow = 0.46f, .water_shimmer = 0.24f,
            .shadow_style = NSHVC_SHADOW_SPRITE
        };

        out->source_count = 4;
        out->sources[0] = (LightSourceTuning){
            .name = "FAIR GLOW", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.78f, .b = 0.36f, .core_r = 1.00f, .core_g = 0.94f, .core_b = 0.70f,
            .radius = 52.0f, .inner_radius = 10.0f, .intensity = 0.52f, .falloff = 1.65f,
            .flicker_amt = 0.18f, .core_intensity = 0.16f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "TOWN HEARTH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.74f, .b = 0.38f, .core_r = 1.00f, .core_g = 0.92f, .core_b = 0.68f,
            .radius = 44.0f, .inner_radius = 8.0f, .intensity = 0.34f, .falloff = 1.75f,
            .flicker_amt = 0.10f, .core_intensity = 0.08f
        };
        out->sources[2] = (LightSourceTuning){
            .name = "SUN KEEP", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.90f, .b = 0.48f, .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.80f,
            .radius = 42.0f, .inner_radius = 6.0f, .intensity = 0.48f, .falloff = 1.70f,
            .flicker_amt = 0.25f, .core_intensity = 0.18f
        };
        out->sources[3] = (LightSourceTuning){
            .name = "OMEN AURA", .shape = NSHVC_LIGHT_POINT,
            .r = 0.62f, .g = 0.22f, .b = 0.96f, .core_r = 0.86f, .core_g = 0.56f, .core_b = 1.00f,
            .radius = 86.0f, .inner_radius = 16.0f, .intensity = 0.92f, .falloff = 1.55f,
            .flicker_amt = 0.35f, .core_intensity = 0.28f
        };

        out->light_count = 7;
        out->lights[0] = (PlacedLight){ .source_name = "FAIR GLOW", .wx = 344.0f, .wy = 428.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "TOWN HEARTH", .wx = 400.0f, .wy = 290.0f, .radius_scale = 1.00f, .intensity_scale = 0.90f, .phase = 0.8f };
        out->lights[2] = (PlacedLight){ .source_name = "TOWN HEARTH", .wx = 952.0f, .wy = 376.0f, .radius_scale = 1.05f, .intensity_scale = 0.95f, .phase = 1.6f };
        out->lights[3] = (PlacedLight){ .source_name = "TOWN HEARTH", .wx = 400.0f, .wy = 856.0f, .radius_scale = 1.00f, .intensity_scale = 0.90f, .phase = 2.4f };
        out->lights[4] = (PlacedLight){ .source_name = "TOWN HEARTH", .wx = 1170.0f, .wy = 824.0f, .radius_scale = 0.95f, .intensity_scale = 0.85f, .phase = 3.2f };
        out->lights[5] = (PlacedLight){ .source_name = "SUN KEEP", .wx = 1256.0f, .wy = 152.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 4.0f };
        out->lights[6] = (PlacedLight){ .source_name = "OMEN AURA", .wx = 656.0f, .wy = 444.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.5f, .only_when = "black_omen" };

        out->prop_shadow_count = 3;
        out->prop_shadows[0] = (PropShadow){ 280.0f, 206.0f, 16.0f, 7.0f, 26.0f, 0.72f, "" };
        out->prop_shadows[1] = (PropShadow){ 952.0f, 384.0f, 14.0f, 6.0f, 18.0f, 0.58f, "" };
        out->prop_shadows[2] = (PropShadow){ 656.0f, 480.0f, 22.0f, 10.0f, 34.0f, 0.82f, "black_omen" };

        out->emitter_count = 1;
        out->emitters[0] = (ParticleEmitter){
            .kind = PARTICLE_ERA_FAIR, .wx = 128.0f, .wy = 112.0f, .spread_x = 128.0f, .spread_y = 112.0f,
            .r = 1.00f, .g = 0.96f, .b = 0.80f, .rate = 6.0f, .size = 1.0f, .speed = 1.0f, .life = 3.6f, .alpha = 0.85f
        };
    } else if (place == PLACE_WORLD_600AD) {
        lc_copy_str(out->name, sizeof out->name, "600 A.D. Overworld");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "600ad_outdoor");
        out->ambient_r = 0.68f; out->ambient_g = 0.73f; out->ambient_b = 0.82f;
        out->dir_r = 1.00f; out->dir_g = 0.90f; out->dir_b = 0.74f;
        out->dir_intensity = 0.28f; out->dir_angle = 240.0f; out->dir_shadow_scale = 0.70f;
        out->warmth_lift = 0.10f;
        out->shadow_opacity = 0.48f; out->shadow_length = 0.75f; out->shadow_softness = 0.55f;
        out->rim_strength = 0.38f; out->body_shade = 0.40f; out->contact_ao = 0.35f;
        out->cloud_shadow = 0.44f; out->water_shimmer = 0.28f;

        out->state_count = 1;
        out->states[0] = (LightingState){
            .id = "black_omen", .label = "Black Omen", .transition = 1.20f,
            .tile_layer = 1, .tile_col = -1, .tile_row = -1,
            .has_when_flag = true, .flag_addr = 0x1F7, .flag_mask = 0x04u,
            .mood_mask = LIGHT_MOOD_AMBIENT | LIGHT_MOOD_DIR_INTENSITY | LIGHT_MOOD_CLOUD_SHADOW,
            .ambient_r = 0.56f, .ambient_g = 0.60f, .ambient_b = 0.74f,
            .dir_intensity = 0.24f, .cloud_shadow = 0.52f,
            .shadow_style = NSHVC_SHADOW_SPRITE
        };

        out->source_count = 3;
        out->sources[0] = (LightSourceTuning){
            .name = "MAGUS AURA", .shape = NSHVC_LIGHT_POINT,
            .r = 0.54f, .g = 0.22f, .b = 0.94f, .core_r = 0.84f, .core_g = 0.58f, .core_b = 1.00f,
            .radius = 66.0f, .inner_radius = 10.0f, .intensity = 0.68f, .falloff = 1.65f,
            .flicker_amt = 0.40f, .core_intensity = 0.22f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "TOWN TORCH", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.68f, .b = 0.28f, .core_r = 1.00f, .core_g = 0.90f, .core_b = 0.60f,
            .radius = 42.0f, .inner_radius = 6.0f, .intensity = 0.42f, .falloff = 1.75f,
            .flicker_amt = 0.22f, .core_intensity = 0.10f
        };
        out->sources[2] = (LightSourceTuning){
            .name = "OMEN AURA", .shape = NSHVC_LIGHT_POINT,
            .r = 0.62f, .g = 0.22f, .b = 0.96f, .core_r = 0.86f, .core_g = 0.56f, .core_b = 1.00f,
            .radius = 86.0f, .inner_radius = 16.0f, .intensity = 0.92f, .falloff = 1.55f,
            .flicker_amt = 0.35f, .core_intensity = 0.28f
        };

        out->light_count = 6;
        out->lights[0] = (PlacedLight){ .source_name = "MAGUS AURA", .wx = 680.0f, .wy = 422.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "TOWN TORCH", .wx = 384.0f, .wy = 300.0f, .radius_scale = 1.00f, .intensity_scale = 0.90f, .phase = 0.9f };
        out->lights[2] = (PlacedLight){ .source_name = "TOWN TORCH", .wx = 304.0f, .wy = 560.0f, .radius_scale = 1.00f, .intensity_scale = 0.90f, .phase = 1.8f };
        out->lights[3] = (PlacedLight){ .source_name = "TOWN TORCH", .wx = 408.0f, .wy = 860.0f, .radius_scale = 1.00f, .intensity_scale = 0.90f, .phase = 2.7f };
        out->lights[4] = (PlacedLight){ .source_name = "TOWN TORCH", .wx = 1160.0f, .wy = 808.0f, .radius_scale = 1.00f, .intensity_scale = 0.85f, .phase = 3.6f };
        out->lights[5] = (PlacedLight){ .source_name = "OMEN AURA", .wx = 656.0f, .wy = 444.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.5f, .only_when = "black_omen" };

        out->prop_shadow_count = 4;
        out->prop_shadows[0] = (PropShadow){ 280.0f, 206.0f, 16.0f, 7.0f, 26.0f, 0.72f, "" };
        out->prop_shadows[1] = (PropShadow){ 200.0f, 286.0f, 11.0f, 5.0f, 20.0f, 0.65f, "" };
        out->prop_shadows[2] = (PropShadow){ 680.0f, 444.0f, 18.0f, 8.0f, 34.0f, 0.85f, "" };
        out->prop_shadows[3] = (PropShadow){ 656.0f, 480.0f, 22.0f, 10.0f, 34.0f, 0.82f, "black_omen" };

        out->emitter_count = 1;
        out->emitters[0] = (ParticleEmitter){
            .kind = PARTICLE_ERA_WOODS, .wx = 128.0f, .wy = 112.0f, .spread_x = 128.0f, .spread_y = 112.0f,
            .r = 0.66f, .g = 0.78f, .b = 0.91f, .rate = 5.0f, .size = 1.0f, .speed = 1.0f, .life = 3.2f, .alpha = 0.80f
        };
    } else if (place == PLACE_WORLD_2300AD) {
        lc_copy_str(out->name, sizeof out->name, "2300 A.D. Overworld");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "2300ad_outdoor");
        out->ambient_r = 0.54f; out->ambient_g = 0.58f; out->ambient_b = 0.56f;
        out->dir_r = 0.84f; out->dir_g = 0.86f; out->dir_b = 0.78f;
        out->dir_intensity = 0.22f; out->dir_angle = 260.0f; out->dir_shadow_scale = 0.75f;
        out->warmth_lift = 0.06f;
        out->shadow_opacity = 0.46f; out->shadow_length = 0.72f; out->shadow_softness = 0.65f;
        out->rim_strength = 0.34f; out->body_shade = 0.42f; out->contact_ao = 0.36f;
        out->cloud_shadow = 0.22f; out->water_shimmer = 0.00f;

        out->state_count = 1;
        out->states[0] = (LightingState){
            .id = "black_omen", .label = "Black Omen", .transition = 1.20f,
            .tile_layer = 1, .tile_col = -1, .tile_row = -1,
            .has_when_flag = true, .flag_addr = 0x1F7, .flag_mask = 0x10u,
            .mood_mask = LIGHT_MOOD_AMBIENT | LIGHT_MOOD_CLOUD_SHADOW,
            .ambient_r = 0.46f, .ambient_g = 0.48f, .ambient_b = 0.52f,
            .cloud_shadow = 0.34f,
            .shadow_style = NSHVC_SHADOW_SPRITE
        };

        out->source_count = 3;
        out->sources[0] = (LightSourceTuning){
            .name = "DOME REACTOR", .shape = NSHVC_LIGHT_POINT,
            .r = 0.26f, .g = 0.82f, .b = 0.92f, .core_r = 0.72f, .core_g = 0.98f, .core_b = 1.00f,
            .radius = 48.0f, .inner_radius = 8.0f, .intensity = 0.62f, .falloff = 1.65f,
            .flicker_amt = 0.14f, .core_intensity = 0.18f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "FACTORY FURNACE", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.46f, .b = 0.14f, .core_r = 1.00f, .core_g = 0.82f, .core_b = 0.44f,
            .radius = 56.0f, .inner_radius = 10.0f, .intensity = 0.74f, .falloff = 1.60f,
            .flicker_amt = 0.35f, .core_intensity = 0.22f
        };
        out->sources[2] = (LightSourceTuning){
            .name = "OMEN AURA", .shape = NSHVC_LIGHT_POINT,
            .r = 0.62f, .g = 0.22f, .b = 0.96f, .core_r = 0.86f, .core_g = 0.56f, .core_b = 1.00f,
            .radius = 86.0f, .inner_radius = 16.0f, .intensity = 0.92f, .falloff = 1.55f,
            .flicker_amt = 0.35f, .core_intensity = 0.28f
        };

        out->light_count = 8;
        out->lights[0] = (PlacedLight){ .source_name = "DOME REACTOR", .wx = 216.0f, .wy = 440.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "DOME REACTOR", .wx = 192.0f, .wy = 552.0f, .radius_scale = 0.95f, .intensity_scale = 0.90f, .phase = 0.7f };
        out->lights[2] = (PlacedLight){ .source_name = "DOME REACTOR", .wx = 448.0f, .wy = 360.0f, .radius_scale = 1.05f, .intensity_scale = 1.00f, .phase = 1.4f };
        out->lights[3] = (PlacedLight){ .source_name = "DOME REACTOR", .wx = 912.0f, .wy = 408.0f, .radius_scale = 1.00f, .intensity_scale = 0.95f, .phase = 2.1f };
        out->lights[4] = (PlacedLight){ .source_name = "DOME REACTOR", .wx = 624.0f, .wy = 616.0f, .radius_scale = 0.95f, .intensity_scale = 0.90f, .phase = 2.8f };
        out->lights[5] = (PlacedLight){ .source_name = "DOME REACTOR", .wx = 1160.0f, .wy = 744.0f, .radius_scale = 1.05f, .intensity_scale = 1.00f, .phase = 3.5f };
        out->lights[6] = (PlacedLight){ .source_name = "FACTORY FURNACE", .wx = 920.0f, .wy = 296.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 4.2f };
        out->lights[7] = (PlacedLight){ .source_name = "OMEN AURA", .wx = 656.0f, .wy = 444.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.5f, .only_when = "black_omen" };

        out->prop_shadow_count = 6;
        out->prop_shadows[0] = (PropShadow){ 216.0f, 446.0f, 14.0f, 6.0f, 20.0f, 0.70f, "" };
        out->prop_shadows[1] = (PropShadow){ 448.0f, 366.0f, 15.0f, 7.0f, 22.0f, 0.70f, "" };
        out->prop_shadows[2] = (PropShadow){ 912.0f, 414.0f, 14.0f, 6.0f, 20.0f, 0.70f, "" };
        out->prop_shadows[3] = (PropShadow){ 920.0f, 304.0f, 16.0f, 7.0f, 24.0f, 0.74f, "" };
        out->prop_shadows[4] = (PropShadow){ 1160.0f, 750.0f, 16.0f, 7.0f, 24.0f, 0.72f, "" };
        out->prop_shadows[5] = (PropShadow){ 656.0f, 480.0f, 22.0f, 10.0f, 34.0f, 0.82f, "black_omen" };

        out->emitter_count = 1;
        out->emitters[0] = (ParticleEmitter){
            .kind = PARTICLE_ERA_FUTURE, .wx = 128.0f, .wy = 112.0f, .spread_x = 128.0f, .spread_y = 112.0f,
            .r = 0.52f, .g = 0.47f, .b = 0.42f, .rate = 7.0f, .size = 1.0f, .speed = 1.0f, .life = 2.0f, .alpha = 0.85f
        };
    } else if (place == PLACE_WORLD_65MBC) {
        lc_copy_str(out->name, sizeof out->name, "65,000,000 B.C. Overworld");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "65mbc_outdoor");
        out->ambient_r = 0.78f; out->ambient_g = 0.78f; out->ambient_b = 0.74f;
        out->dir_r = 1.00f; out->dir_g = 0.92f; out->dir_b = 0.72f;
        out->dir_intensity = 0.38f; out->dir_angle = 225.0f; out->dir_shadow_scale = 0.65f;
        out->warmth_lift = 0.10f;
        out->shadow_opacity = 0.46f; out->shadow_length = 0.74f; out->shadow_softness = 0.48f;
        out->rim_strength = 0.36f; out->body_shade = 0.38f; out->contact_ao = 0.34f;
        out->cloud_shadow = 0.38f; out->water_shimmer = 0.38f;

        out->source_count = 3;
        out->sources[0] = (LightSourceTuning){
            .name = "IOKA BONFIRE", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.62f, .b = 0.22f, .core_r = 1.00f, .core_g = 0.88f, .core_b = 0.52f,
            .radius = 52.0f, .inner_radius = 8.0f, .intensity = 0.56f, .falloff = 1.65f,
            .flicker_amt = 0.42f, .core_intensity = 0.18f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "TYRANO LAVA", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.32f, .b = 0.08f, .core_r = 1.00f, .core_g = 0.76f, .core_b = 0.32f,
            .radius = 72.0f, .inner_radius = 12.0f, .intensity = 0.92f, .falloff = 1.55f,
            .flicker_amt = 0.52f, .core_intensity = 0.30f
        };
        out->sources[2] = (LightSourceTuning){
            .name = "SUN KEEP", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.90f, .b = 0.48f, .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.80f,
            .radius = 44.0f, .inner_radius = 6.0f, .intensity = 0.52f, .falloff = 1.70f,
            .flicker_amt = 0.25f, .core_intensity = 0.18f
        };

        out->light_count = 3;
        out->lights[0] = (PlacedLight){ .source_name = "IOKA BONFIRE", .wx = 520.0f, .wy = 504.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "TYRANO LAVA", .wx = 856.0f, .wy = 568.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 1.2f };
        out->lights[2] = (PlacedLight){ .source_name = "SUN KEEP", .wx = 1304.0f, .wy = 152.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 2.5f };

        out->prop_shadow_count = 2;
        out->prop_shadows[0] = (PropShadow){ 856.0f, 578.0f, 22.0f, 9.0f, 32.0f, 0.80f, "" };
        out->prop_shadows[1] = (PropShadow){ 520.0f, 272.0f, 16.0f, 7.0f, 24.0f, 0.68f, "" };

        out->emitter_count = 1;
        out->emitters[0] = (ParticleEmitter){
            .kind = PARTICLE_ERA_VOLCANIC, .wx = 128.0f, .wy = 112.0f, .spread_x = 128.0f, .spread_y = 112.0f,
            .r = 0.61f, .g = 0.56f, .b = 0.49f, .rate = 7.0f, .size = 1.0f, .speed = 1.0f, .life = 3.2f, .alpha = 0.85f
        };
    } else if (place == PLACE_WORLD_12000BC) {
        lc_copy_str(out->name, sizeof out->name, "12,000 B.C. Dark Ages");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "dark_ages_outdoor");
        out->ambient_r = 0.52f; out->ambient_g = 0.62f; out->ambient_b = 0.80f;
        out->dir_r = 0.80f; out->dir_g = 0.90f; out->dir_b = 1.00f;
        out->dir_intensity = 0.24f; out->dir_angle = 255.0f; out->dir_shadow_scale = 0.72f;
        out->warmth_lift = 0.10f;
        out->shadow_opacity = 0.44f; out->shadow_length = 0.70f; out->shadow_softness = 0.60f;
        out->rim_strength = 0.48f; out->body_shade = 0.42f; out->contact_ao = 0.34f;
        out->cloud_shadow = 0.18f; out->water_shimmer = 0.20f;

        out->source_count = 2;
        out->sources[0] = (LightSourceTuning){
            .name = "SKYWAY BEACON", .shape = NSHVC_LIGHT_POINT,
            .r = 0.36f, .g = 0.78f, .b = 1.00f, .core_r = 0.82f, .core_g = 0.96f, .core_b = 1.00f,
            .radius = 56.0f, .inner_radius = 10.0f, .intensity = 0.92f, .falloff = 1.55f,
            .flicker_amt = 0.28f, .core_intensity = 0.32f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "HEARTH GLOW", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.66f, .b = 0.28f, .core_r = 1.00f, .core_g = 0.90f, .core_b = 0.58f,
            .radius = 48.0f, .inner_radius = 8.0f, .intensity = 0.68f, .falloff = 1.65f,
            .flicker_amt = 0.30f, .core_intensity = 0.18f
        };

        out->light_count = 4;
        out->lights[0] = (PlacedLight){ .source_name = "SKYWAY BEACON", .wx = 872.0f, .wy = 696.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "SKYWAY BEACON", .wx = 1144.0f, .wy = 456.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 1.3f };
        out->lights[2] = (PlacedLight){ .source_name = "SKYWAY BEACON", .wx = 1000.0f, .wy = 200.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 2.6f };
        out->lights[3] = (PlacedLight){ .source_name = "HEARTH GLOW", .wx = 420.0f, .wy = 424.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.7f };
    } else if (place == PLACE_WORLD_ZEAL) {
        lc_copy_str(out->name, sizeof out->name, "12,000 B.C. Kingdom of Zeal");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "zeal_outdoor");
        out->shadow_bg2_only = true;
        out->ambient_r = 0.74f; out->ambient_g = 0.82f; out->ambient_b = 0.96f;
        out->dir_r = 1.00f; out->dir_g = 0.97f; out->dir_b = 0.88f;
        out->dir_intensity = 0.36f; out->dir_angle = 230.0f; out->dir_shadow_scale = 0.62f;
        out->warmth_lift = 0.14f;
        out->shadow_opacity = 0.36f; out->shadow_length = 0.68f; out->shadow_softness = 0.50f;
        out->rim_strength = 0.52f; out->body_shade = 0.38f; out->contact_ao = 0.28f;
        out->cloud_shadow = 0.00f; out->water_shimmer = 0.00f;

        out->source_count = 3;
        out->sources[0] = (LightSourceTuning){
            .name = "ZEAL RADIANCE", .shape = NSHVC_LIGHT_POINT,
            .r = 0.48f, .g = 0.86f, .b = 1.00f, .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.82f,
            .radius = 74.0f, .inner_radius = 14.0f, .intensity = 0.72f, .falloff = 1.55f,
            .flicker_amt = 0.20f, .core_intensity = 0.26f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "MAGIC CITY", .shape = NSHVC_LIGHT_POINT,
            .r = 0.44f, .g = 0.82f, .b = 1.00f, .core_r = 0.86f, .core_g = 0.96f, .core_b = 1.00f,
            .radius = 52.0f, .inner_radius = 10.0f, .intensity = 0.48f, .falloff = 1.65f,
            .flicker_amt = 0.14f, .core_intensity = 0.16f
        };
        out->sources[2] = (LightSourceTuning){
            .name = "SKYWAY PAD", .shape = NSHVC_LIGHT_POINT,
            .r = 0.36f, .g = 0.84f, .b = 1.00f, .core_r = 0.86f, .core_g = 0.98f, .core_b = 1.00f,
            .radius = 36.0f, .inner_radius = 6.0f, .intensity = 0.64f, .falloff = 1.70f,
            .flicker_amt = 0.26f, .core_intensity = 0.22f
        };

        out->light_count = 6;
        out->lights[0] = (PlacedLight){ .source_name = "ZEAL RADIANCE", .wx = 808.0f, .wy = 408.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "MAGIC CITY", .wx = 928.0f, .wy = 664.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 1.0f };
        out->lights[2] = (PlacedLight){ .source_name = "MAGIC CITY", .wx = 648.0f, .wy = 512.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 2.0f };
        out->lights[3] = (PlacedLight){ .source_name = "SKYWAY PAD", .wx = 936.0f, .wy = 600.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.5f };
        out->lights[4] = (PlacedLight){ .source_name = "SKYWAY PAD", .wx = 840.0f, .wy = 536.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 1.5f };
        out->lights[5] = (PlacedLight){ .source_name = "SKYWAY PAD", .wx = 888.0f, .wy = 648.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 2.5f };

        out->prop_shadow_count = 1;
        out->prop_shadows[0] = (PropShadow){ 808.0f, 418.0f, 20.0f, 8.0f, 28.0f, 0.65f, "" };

        out->emitter_count = 1;
        out->emitters[0] = (ParticleEmitter){
            .kind = PARTICLE_ERA_ZEAL, .wx = 128.0f, .wy = 112.0f, .spread_x = 128.0f, .spread_y = 112.0f,
            .r = 0.72f, .g = 0.89f, .b = 1.00f, .rate = 7.0f, .size = 1.0f, .speed = 1.0f, .life = 3.4f, .alpha = 0.90f
        };
    } else if (place == PLACE_WORLD_FALL) {
        lc_copy_str(out->name, sizeof out->name, "12,000 B.C. After the Fall");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "dark_ages_outdoor");
        out->ambient_r = 0.42f; out->ambient_g = 0.48f; out->ambient_b = 0.64f;
        out->dir_r = 0.76f; out->dir_g = 0.82f; out->dir_b = 0.96f;
        out->dir_intensity = 0.20f; out->dir_angle = 260.0f; out->dir_shadow_scale = 0.72f;
        out->warmth_lift = 0.12f;
        out->shadow_opacity = 0.48f; out->shadow_length = 0.72f; out->shadow_softness = 0.62f;
        out->rim_strength = 0.48f; out->body_shade = 0.45f; out->contact_ao = 0.36f;
        out->cloud_shadow = 0.28f; out->water_shimmer = 0.12f;

        out->state_count = 1;
        out->states[0] = (LightingState){
            .id = "black_omen", .label = "Black Omen", .transition = 1.20f,
            .tile_layer = 1, .tile_col = -1, .tile_row = -1,
            .has_when_flag = true, .flag_addr = 0x1F7, .flag_mask = 0x02u,
            .mood_mask = LIGHT_MOOD_AMBIENT | LIGHT_MOOD_CLOUD_SHADOW,
            .ambient_r = 0.36f, .ambient_g = 0.40f, .ambient_b = 0.58f,
            .cloud_shadow = 0.38f,
            .shadow_style = NSHVC_SHADOW_SPRITE
        };

        out->source_count = 2;
        out->sources[0] = (LightSourceTuning){
            .name = "VILLAGE FIRE", .shape = NSHVC_LIGHT_POINT,
            .r = 1.00f, .g = 0.62f, .b = 0.22f, .core_r = 1.00f, .core_g = 0.88f, .core_b = 0.54f,
            .radius = 52.0f, .inner_radius = 8.0f, .intensity = 0.76f, .falloff = 1.65f,
            .flicker_amt = 0.38f, .core_intensity = 0.22f
        };
        out->sources[1] = (LightSourceTuning){
            .name = "OMEN AURA", .shape = NSHVC_LIGHT_POINT,
            .r = 0.62f, .g = 0.22f, .b = 0.96f, .core_r = 0.86f, .core_g = 0.56f, .core_b = 1.00f,
            .radius = 86.0f, .inner_radius = 16.0f, .intensity = 0.96f, .falloff = 1.55f,
            .flicker_amt = 0.35f, .core_intensity = 0.30f
        };

        out->light_count = 2;
        out->lights[0] = (PlacedLight){ .source_name = "VILLAGE FIRE", .wx = 1144.0f, .wy = 396.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->lights[1] = (PlacedLight){ .source_name = "OMEN AURA", .wx = 656.0f, .wy = 444.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f, .phase = 0.5f, .only_when = "black_omen" };

        out->prop_shadow_count = 1;
        out->prop_shadows[0] = (PropShadow){ 656.0f, 480.0f, 22.0f, 10.0f, 34.0f, 0.84f, "black_omen" };
    } else if (place == PLACE_WORLD_1999AD) {
        lc_copy_str(out->name, sizeof out->name, "1999 A.D. Day of Lavos");
        lc_copy_str(out->preset_id, sizeof out->preset_id, "1999ad_outdoor");
        out->ambient_r = 0.54f; out->ambient_g = 0.42f; out->ambient_b = 0.44f;
        out->dir_r = 1.00f; out->dir_g = 0.62f; out->dir_b = 0.34f;
        out->dir_intensity = 0.36f; out->dir_angle = 260.0f; out->dir_shadow_scale = 0.72f;
        out->warmth_lift = 0.20f;
        out->shadow_opacity = 0.52f; out->shadow_length = 0.75f; out->shadow_softness = 0.55f;
        out->rim_strength = 0.60f; out->body_shade = 0.48f; out->contact_ao = 0.38f;
        out->cloud_shadow = 0.32f; out->water_shimmer = 0.22f;

        out->source_count = 1;
        out->sources[0] = (LightSourceTuning){
            .name = "CITY DOME", .shape = NSHVC_LIGHT_POINT,
            .r = 0.78f, .g = 0.88f, .b = 1.00f, .core_r = 1.00f, .core_g = 0.98f, .core_b = 0.92f,
            .radius = 68.0f, .inner_radius = 16.0f, .intensity = 0.44f, .falloff = 1.65f,
            .flicker_amt = 0.08f, .core_intensity = 0.14f
        };
        out->light_count = 1;
        out->lights[0] = (PlacedLight){ .source_name = "CITY DOME", .wx = 392.0f, .wy = 280.0f, .radius_scale = 1.00f, .intensity_scale = 1.00f };
        out->prop_shadow_count = 1;
        out->prop_shadows[0] = (PropShadow){ 392.0f, 300.0f, 26.0f, 10.0f, 30.0f, 0.72f, "" };
    }
    for (int i = 0; i < out->source_count; i++) {
        if (out->sources[i].cone_deg <= 0.0f && out->sources[i].width <= 0.0f) {
            out->sources[i].dir_angle = 90.0f;
            out->sources[i].cone_deg = 55.0f;
            out->sources[i].width = 24.0f;
        }
    }
    lc_sanitize_scene(out);
}
