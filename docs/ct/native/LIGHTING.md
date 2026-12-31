# Optional 2D Dynamic Lighting Architecture

Chrono Trigger's native build includes an optional, data-driven 2D dynamic lighting subsystem isolated under `native/ct/src/lighting/` and `native/ct/lighting/`.

For player usage, the `[F9]` editor guide, and the complete TOML authoring schema, see [native/ct/lighting/README.md](../../../native/ct/lighting/README.md). This document covers the C architecture, build gating, run-ahead safety, and how to extend or replace the lighting layer.

### Visual Overview

- **1080p Showcase Clip (OFF vs ON walkthrough + `[F9]` editor):** [lighting/lighting-showcase.mp4](lighting/lighting-showcase.mp4)
- **Battle Ice Residue & 2.5D Shatter Clip (`Ice 2` on Hunting Range `0x111`):** [lighting/battle-ice-residue.mp4](lighting/battle-ice-residue.mp4) (frost coating on struck enemies, HP-loss micro-shake, 2.5D oblique-projected falling ice shards, and melting floor frost patches)
- **Battle Fire Surface-Aware Residue Clips (`Fire 2`):** [lighting/battle-fire-residue.mp4](lighting/battle-fire-residue.mp4) (uneven-rate consuming burn, blackened char, curling smoke, and lingering floating embers on Hunting Range `0x111`) and [lighting/battle-fire-snow.mp4](lighting/battle-fire-snow.mp4) (blotchy varied-size meltwater pools and rising steam plumes on snowfield `0x1A8`)
- **Battle Lightning Surface-Aware Discharge Clips (`Lightning 2`):** [lighting/battle-lightning-grass.mp4](lighting/battle-lightning-grass.mp4) (center-out dendritic branching arcs, burning-nitrogen violet-magenta sparks, shocked enemy micro-shake, and subtle ionized after-glow on Hunting Range `0x111`), [lighting/battle-lightning-metal.mp4](lighting/battle-lightning-metal.mp4) (wide conductive arc chains bridging enemies across factory metal grating `0x07E`), and [lighting/battle-lightning-dirt.mp4](lighting/battle-lightning-dirt.mp4) (grounding dendritic forks, projectile sparks, and floating embers on Ioka sandy clearing `0x117`)
- **Battle Water Surface-Aware Puddles & Splash Clips (`Water 2`):** [lighting/battle-water-grass.mp4](lighting/battle-water-grass.mp4) (parabolic splash droplets, damp turf soak collar, scattered puddles, glistening specular sheen, and dripping wet enemy sprites on Hunting Range `0x111`), [lighting/battle-water-metal.mp4](lighting/battle-water-metal.mp4) (broad non-porous glossy steel puddles on factory metal grating `0x07E`), and [lighting/battle-water-dirt.mp4](lighting/battle-water-dirt.mp4) (absorbing puddles and darkened wet mud soak on Ioka sandy clearing `0x117`)
- **Battle Shadow Surface-Aware Multi-Drain Void Clips (`Dark Matter`):** [lighting/battle-shadow-grass.mp4](lighting/battle-shadow-grass.mp4) (umbral void stain splitting apart into 3 independent staggered drains, cosmic starlight pinpricks, curling dark miasma wisps, and inward-pulling gravity motes on Hunting Range `0x111`) and [lighting/battle-shadow-sanctum.mp4](lighting/battle-shadow-sanctum.mp4) (etched stone fractures, multi-drain void collapse, and amethyst glints in Magus's Inner Sanctum `0x0AC`)
- **Regenerate battle clips & screenshots deterministically:** `python3 native/ct/sandbox/capture_clips.py --all` (requires `ct_sandbox` built with `-DCT_BATTLE_SANDBOX=ON`)

| Campfire & Sprite Shadows (OFF vs ON) | Live `[[states]]` Curtain Transition |
|---|---|
| ![Fiona's Forest Campfire OFF vs ON](lighting/fionas-campfire-compare.png) | ![Crono's Bedroom Curtains Closed vs Open](lighting/cronos-bedroom-curtains.png) |

| Overworld Era Moods & Atmosphere | Dynamic Tile-Driven Corridor & Altar Lighting |
|---|---|
| ![Overworld Eras 1000 AD, 600 AD, 2300 AD, Zeal](lighting/overworld-eras.png) | ![Magus's Inner Sanctum dynamic lighting](lighting/magus-sanctum.png) |

| Magus's Castle Gate Exterior | Campfire Embers & Forest Fireflies (`[[particles]]`) |
|---|---|
| ![Magus's Castle Gate lighting](lighting/magus-gate.png) | ![Fiona's Forest embers and fireflies](lighting/particles-campfire.png) |

| In-Game `[F9]` Editor & `[F10]` Debug Guides | Battle Ice Frost & 2.5D Shatter (`Ice 2`) |
|---|---|
| ![In-game F9 Dev Lighting Editor](lighting/dev-lighting-editor.png) | ![Battle Ice frost patches and 2.5D broken ice shards on Hunting Range](lighting/battle-ice-residue.png) |

| Battle Fire Consuming Burn on Grass (`0x111`) | Battle Fire Snow Melt & Steam (`0x1A8`) |
|---|---|
| ![Battle Fire uneven consuming scorch, smoke, and floating embers on Hunting Range](lighting/battle-fire-residue.png) | ![Battle Fire blotchy meltwater pools and soft steam plumes on snowfield 0x1A8](lighting/battle-fire-snow.png) |

| Battle Lightning on Grass (`0x111`) | Battle Lightning on Metal (`0x07E`) | Battle Lightning on Dirt (`0x117`) |
|---|---|---|
| ![Battle Lightning branching discharge and burning-nitrogen sparks on Hunting Range](lighting/battle-lightning-grass.png) | ![Battle Lightning wide conductive arc chains on factory metal grating 0x07E](lighting/battle-lightning-metal.png) | ![Battle Lightning grounding forks and floating embers on sandy dirt 0x117](lighting/battle-lightning-dirt.png) |

| Battle Water on Grass (`0x111`) | Battle Water on Metal (`0x07E`) | Battle Water on Dirt (`0x117`) |
|---|---|---|
| ![Battle Water scattered puddles, damp emerald grass soak, and specular sheen on Hunting Range](lighting/battle-water-grass.png) | ![Battle Water broad glossy puddles and sheen on factory metal grating 0x07E](lighting/battle-water-metal.png) | ![Battle Water absorbing puddles and darkened wet mud on sandy dirt 0x117](lighting/battle-water-dirt.png) |

| Battle Shadow on Grass (`0x111`) | Battle Shadow in Magus's Inner Sanctum (`0x0AC`) |
|---|---|
| ![Battle Shadow multi-drain void breakup, dark wisps, and starlight pinpricks on Hunting Range](lighting/battle-shadow-grass.png) | ![Battle Shadow etched stone void drains and amethyst glints in Magus's Inner Sanctum](lighting/battle-shadow-sanctum.png) |

---

## Design Principles

1. **Strictly opt-in (`OFF` by default):**
   - `NSHVC_LIGHT2D=OFF` (in `nativeshvc/CMakeLists.txt`)
   - `CT_LIGHTING=OFF` (in `native/ct/CMakeLists.txt`)
   - `CT_LIGHTING_EDITOR=OFF` (in `native/ct/CMakeLists.txt`)
   - Default upstream builds compile zero lighting sources, link zero lighting symbols, and copy no `lighting/` assets.
2. **Single narrow integration facade (`src/lighting/lighting.h`):**
   - Upstream game files (`main.c`, `main_loop.c`, `picture_draw.c`, `settings.{h,c}`, `pause.c`, `pause_panel.{h,c}`) include only `lighting/lighting.h`.
   - When `CT_LIGHTING` or `CT_LIGHTING_EDITOR` is disabled, every facade function compiles to a `static inline` no-op, leaving zero hard dependencies.
   - `settings_has_lighting()` mirrors upstream's existing `CT_FILTER` / `settings_has_filter()` pattern, and `SavedSettings` keeps its exact 48-byte binary layout across all build configurations.
3. **Orthogonal to Cathode CRT:**
   - Lighting runs in `nativeshvc`'s composable `eng_scene_pass` seam before `eng_picture_shader` (`cathode.c` is untouched). Players can freely combine Lighting (`Off` / `2D Smooth` / `2D Pixel`) with Cathode Ray (`Off` / `On`).
4. **Zero gameplay state (run-ahead safe):**
   - Every file under `src/lighting/.*\.c$` is listed in `NOT_STATE` in `native/ct/CMakeLists.txt`, so lighting caches, editor UI buffers, and smooth state transitions never pollute gameplay state sections or break `--ahead-check` determinism.

---

## Module Layout

| File | Built When | Responsibility |
|---|---|---|
| `src/lighting/lighting.h` | Always (header) | Single public facade with inline no-op stubs when disabled. |
| `src/lighting/lighting_config.{h,c}` | `CT_LIGHTING=ON` | Config registry, guardrail sanitizers, directory resolution, cross-platform hot-reload watcher, query APIs, and CLI/init facade (`--lighting-dir`, `--light-editor`). |
| `src/lighting/lighting_config_internal.h` | `CT_LIGHTING=ON` | Private registry (`LightingConfigStore`) and internal declarations shared across the config modules. |
| `src/lighting/lighting_defaults.c` | `CT_LIGHTING=ON` | Immutable built-in factory defaults (global settings, mood presets, era light templates, and vertical-slice scene baselines). |
| `src/lighting/lighting_toml.c` | `CT_LIGHTING=ON` | Guardrailed TOML parser and serializer for `global.toml`, `presets.toml`, `light_presets.toml`, and per-scene TOML files. |
| `src/lighting/lighting_scene_internal.h` | `CT_LIGHTING=ON` | Private declarations shared between the runtime lighting director and game-state collector. |
| `src/lighting/lighting_scene_collect.c` | `CT_LIGHTING=ON` | Reads live field/world/battle state for coordinate transforms, actor shadow casters, unlit UI rects, and `[[states]]` trigger evaluation. |
| `src/lighting/lighting_particles.{h,c}` | `CT_LIGHTING=ON` | Deterministic `NOT_STATE` 2D atmospheric particle simulator (`[[particles]]` scene emitters + screen-space burst API) feeding `nshvc_particles_set()`. |
| `src/lighting/lighting_battle.c` | `CT_LIGHTING=ON` | Battle lighting director: elemental impact lights, tiered caster auras, 7-surface ground material classification, enemy HP-loss micro-shake, and lingering elemental floor residue. |
| `src/lighting/particles_battle_internal.h` | `CT_LIGHTING=ON` | Private battle VFX types, deterministic hash/pixel helpers, curved lobe renderer, and per-element module seams. |
| `src/lighting/particles_battle.c` | `CT_LIGHTING=ON` | Battle VFX coordinator: shared pixel/lobe helpers, generic impact bursts, tiered caster auras, footwork dust puffs, shared ground residue pool, sprite micro-shake application, and per-element dispatch. |
| `src/lighting/particles_battle_ice.c` | `CT_LIGHTING=ON` | Battle Ice VFX: frost residues, background scenery frost, OBJ-masked sprite frost coatings, enemy frost micro-shake, 2.5D falling ice debris, and drifting frost flakes. |
| `src/lighting/particles_battle_fire.c` | `CT_LIGHTING=ON` | Battle Fire VFX: 7-surface ground reactions (consuming burn, ash deposits, superheated steel glow, blotchy snow meltwater pools + steam, ethereal heat ripples), curling smoke, and floating embers. |
| `src/lighting/particles_battle_lightning.c` | `CT_LIGHTING=ON` | Battle Lightning VFX: 7-surface center-out dendritic branching trees, conductive cross-enemy bridges, burning-nitrogen plasma sparks & embers, and shocked enemy sprite static/shake. |
| `src/lighting/particles_battle_water.c` | `CT_LIGHTING=ON` | Battle Water VFX: 7-surface puddles, damp soak collars, splashdown ripples, glistening specular sheen, parabolic splash droplets with floor landing clamps, and wet sprite glints. |
| `src/lighting/particles_battle_shadow.c` | `CT_LIGHTING=ON` | Battle Shadow VFX: 7-surface multi-drain void breakup, swirling rim flecks, retracting tendrils, cosmic starlight pinpricks, dark miasma wisps, gravity motes, and OBJ-masked enemy shroud. |
| `src/lighting/picture_lighting.c` | `CT_LIGHTING=ON` | Per-frame lighting director: fire flicker/shimmer math, mood blending, light/shadow frame assembly, editor hooks, particle submission, and `nshvc_lighting_set()`. |
| `src/lighting/dev_lighting_ui.{h,c}` | `CT_LIGHTING_EDITOR=ON` | Interactive 4-tab `[F9]` editor HUD lifecycle, hit-testing, input controller, and `lighting.h` editor facade. |
| `src/lighting/dev_ui_internal.h` | `CT_LIGHTING_EDITOR=ON` | Private shared state (`DevUiState`), `DevCanvas`, and layout constants across the editor modules. |
| `src/lighting/dev_ui_canvas.c` | `CT_LIGHTING_EDITOR=ON` | Software RGBA canvas primitives, 5x7 bitmap font, and floating FPS/render-time badge. |
| `src/lighting/dev_ui_actions.c` | `CT_LIGHTING_EDITOR=ON` | Slider bindings, world/picture coordinate transforms, state preview evaluation, and light/preset editing actions. |
| `src/lighting/dev_ui_render.c` | `CT_LIGHTING_EDITOR=ON` | Pure panel rendering onto `DevCanvas` (header, tabs, light bars, sliders with saved ticks, footer, preset dropdown). |
| `src/lighting/dev_scene_warp.c` | `CT_LIGHTING_EDITOR=ON` | `CT_DEV_SCENE` / `CT_DEV_X` / `CT_DEV_Y` / `CT_DEV_STORY_PROG` startup warp helper. |

---

## Build Configuration Matrix

| `NSHVC_LIGHT2D` | `CT_LIGHTING` | `CT_LIGHTING_EDITOR` | Result |
|---|---|---|---|
| `OFF` | `OFF` | `OFF` | Vanilla upstream build; zero lighting symbols or assets. |
| `ON` | `ON` | `OFF` | Player build: runtime 2D lighting + pause menu toggle + `lighting/` TOMLs, no editor/dev warp. |
| `ON` | `ON` | `ON` | Author/contributor build: runtime lighting + `[F9]`/`[F10]` editor + `CT_DEV_SCENE` warp. |
| `OFF` | `ON` | `OFF` | Rejected cleanly at CMake configure time with `FATAL_ERROR`. |

---

## Extending the Subsystem

- **Adding a new TOML field:**
  1. Add the field to `LightingScene` / `LightSourceTuning` / `LightingState` in `src/lighting/lighting_config.h`.
  2. Clamp with guardrails in `src/lighting/lighting_config.c`, parse/serialize in `src/lighting/lighting_toml.c`, and set factory defaults in `src/lighting/lighting_defaults.c`.
  3. Consume it in `src/lighting/picture_lighting.c` (and optionally expose a slider in `src/lighting/dev_ui_actions.c`).
- **Adding new runtime emitters (for example, battle spell lights):**
  - Collect dynamic emitter positions in `src/lighting/picture_lighting.c` inside `build_scene_lighting()` and append `nshvc_point_light` entries before calling `nshvc_lighting_set(&L)`.
- **Replacing the lighting implementation entirely:**
  - Any alternative implementation only needs to provide the functions declared in `src/lighting/lighting.h` (or hook a different `eng_scene_pass` in `nativeshvc/src/engine/scene_pass.h`).
