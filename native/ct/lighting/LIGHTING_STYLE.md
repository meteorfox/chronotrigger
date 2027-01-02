# Project Luminaire Lighting Style & Contribution Guide

This guide keeps lighting cohesive across all ~350+ playable Chrono Trigger scenes for both solo authoring and external contributions.

## 1. Core Principles

- **Light-source driven only:** Place lights on real world emitters (windows, doorways, torches, fires, lamps, consoles, portals, sun/moon). Never attach a light to the player party.
- **Preserve the pixel art:** Lighting should deepen mood and depth without burying silhouettes, interactive props, chests, ladders, switches, or doorways in pitch black.
- **Keep PRs TOML-only:** Never mix `native/ct/lighting/*.toml` edits with C, shader, or build changes. Both `.githooks/pre-commit` and GitHub CI block mixed changes.
- **Keep PRs small and reviewable:** Aim for 1 scene or 1 tight interior cluster (for example, Truce Inn 1F + 2F) per PR, always accompanied by before/after contact sheets.

## 2. Era-Locked Indoor & Outdoor Presets (Linear RGB)

Because lighting evaluates in linear light (`(srgb / 255) ^ 2.2`), small changes have big visual impact. Every era defines paired outdoor (`indoor = false`) and indoor (`indoor = true`) presets in `presets.toml` so color temperature and contrast stay consistent across map transitions:

| Era / Setting | Outdoor Preset | Indoor Preset | Linear Ambient Band | Notes |
|---|---|---|---|---|
| 1000 A.D. (Present / Guardia) | `1000ad_outdoor` | `1000ad_indoor` | Out `0.72..0.88` / In `0.32..0.44` | Crisp sky fill outside; warm window-driven cottages inside |
| 600 A.D. (Middle Ages) | `600ad_outdoor`, `600ad_night` | `600ad_indoor`, `magus_castle` | Out `0.64..0.82` (Night `0.06..0.26`) / In `0.22..0.36` | Slightly warmer medieval haze outside; hearth/candle interiors |
| 2300 A.D. (Ruined Future) | `2300ad_outdoor` | `2300ad_indoor` | Out `0.48..0.60` / In `0.20..0.32` | Desaturated olive overcast outside; fluorescent/reactor domes inside |
| 65,000,000 B.C. (Prehistory) | `65mbc_outdoor` | `65mbc_indoor` | Out `0.72..0.82` / In `0.20..0.34` | Bright tropical sun outside; warm firelit huts and caves inside |
| 12,000 B.C. (Kingdom of Zeal) | `zeal_outdoor` | `zeal_indoor` | Out `0.68..0.96` / In `0.44..0.64` | Airy sky-blue fill with crisp crystal accents and sunbeams |
| 12,000 B.C. (Dark Ages & Omen) | `dark_ages_outdoor` | `omen_indoor` | Out `0.48..0.80` / In `0.14..0.28` | Cold snow-glare outdoors; violet high-contrast rims in Black Omen |
| Special & Underground | `eot_void`, `1999ad_outdoor` | `cave_dark`, `dungeon_torch` | Caves/Dungeons `0.14..0.28` | Never drop below `0.10` where paths, stairs, or chests become unreadable |

## 3. Doorway Continuity & Era Light Presets

When authoring an interior or connected dungeon room, walk through its entrances and exits in-game:
- **Adjacent indoor rooms** should share compatible ambient brightness and temperature (avoid jarring jumps like `0.15 -> 0.72` across an interior doorway).
- **Exterior-to-interior doorways (`door_out_<era>`):** Place an era-matched exterior doorway preset (such as `door_out_1000ad`, `door_out_600ad`, `door_out_2300ad`, `door_out_65mbc`, `door_out_zeal`, `door_out_dark_ages`) aimed inward (`angle = 270.0` for south exits, or use a per-placed-light `angle` override on `[[lights]]`) so outdoor daylight spills naturally across the threshold.
- **Interior-to-interior doorways (`door_in_<era>`):** Use `door_in_1000ad`, `door_in_600ad`, `door_in_2300ad`, `door_in_65mbc`, `door_in_zeal`, `door_in_eot`, `omen_doorway`, `door_in_warm`, or `door_in_dim` (`casts_shadows = false`) to hint at adjacent rooms without overspending the shadow budget.
- **Windows & sunbeams (`*_window`, `*_sunbeam`):** Use standard windows (`cottage_window`, `medieval_window`, `ruined_window`, `snow_window`) for general bounce and sunbeam presets (`sunbeam_window`, `cottage_sunbeam`, `medieval_sunbeam`, `palace_sunbeam`, `canopy_shaft`, `broken_skylight`) for hero beams with fluted volumetric streaks and drifting motes.

## 4. Shared Presets vs. Custom Sources

- **Mood presets (`presets.toml`):** Always pick the closest `preset = "..."` in `[scene]` before fine-tuning.
- **Light presets (`light_presets.toml`):** Prefer live preset references (`preset = "warm_torch"`) for standard torches, lamps, windows, doorways, and crystals so era-wide tuning stays consistent.
  - Pure unmodified references save as two lines (`name` + `preset`) and show a cyan `[P]` badge in `[F9]`.
  - Editing any slider, shape, shaft, or beam-mote setting in `[F9]` cleanly detaches the source into a standalone custom block.
  - **Per-placed-light angle override:** A single `[[sources]]` window or doorway template can be reused at different wall orientations by setting `angle = <degrees>` on individual `[[lights]]` entries without duplicating the source.
- **High blast-radius edits:** Changes to `global.toml`, `presets.toml`, or `light_presets.toml` affect many scenes at once and must be visually diffed against all referencing scenes plus the demanding canary pack (`canary = true` in `catalog.toml`).

## 5. Wall Blockers, Volumetric Shafts, Beam Motes, & Canopy Dapple

- **2D Wall Light Blockers (`[[blockers]]`):** Use blockers to stop window, lamp, or doorway light from spilling through solid interior dividing walls (for example, the kitchen dividing wall in `0x001_cronos_kitchen.toml`).
  - Each segment defines `x0`, `y0`, `x1`, `y1`, `opacity` (`0.0..1.0`), `softness` (`0.5..32.0` px penumbra), and optional `only_when`.
  - Author and drag endpoints live in the `[F9]` `BLK` tab; toggle `[F10]` to inspect blocker segments and light cones.
- **Volumetric Shafts & Beam Motes (Tabbed Right-Side Inspector):** Any `spot` or `area` source can project a carved-occlusion shaft, floor/sprite gobo, and turbulent sunlit motes strictly clipped to its cone:
  - **1D RGBA Occluder Profiles (`shaft_profiles.toml`):** Slot 0 (`fluted`) is the built-in procedural cosine wave. Slots 1..15 are data-driven `[profile.<id>]` tables rasterized into a pre-convolved penumbra atlas. Starter profiles: `window`, `curtain_slit`, `bars`, `stone_piers`, `stained_cathedral`, `stained_zeal`, `canopy`, `cave_rim`, `ruined_slats`.
  - **Core keys:** `shaft` (`0.0..1.0` air glow), `shaft_contrast` (`0.0..1.0` carved shadow depth), `shaft_gobo` (`0.0..1.0` floor/sprite gobo strength), `shaft_blur` (`0.0..1.0` distance penumbra softening), `shaft_streaks` (`2.0..10.0`, slot 0 `fluted` only).
  - **Profile keys:** `shaft_profile`, `shaft_secondary` (used by `dual_sway` and `overlay_drift`), `shaft_motion` (`"none"`, `"dual_sway"`, `"overlay_drift"`, `"swell"`), `shaft_scale`, `shaft_offset`, `shaft_mirror`.
  - **Beam motes:** `particles` (`"dust"`, `"glimmer"`, `"spores"`, etc.), `particle_rate` (`0.0..20.0`, keep `1.5..3.5` for calm floating dust), `particle_alpha`, `particle_swirl` (`0.0..2.5` soft turbulent circling), and `particle_pulse` (`0.0..1.0` gentle pop-in/out visibility).
  - Open `[BEAM & MOTES >]` in the `LGT` tab to tune shafts (`[SHAFT]`) and motes (`[MOTES]`) live in the right-edge inspector drawer, and use `[SHD:ON/OFF]` on the `LGT` tab to toggle `casts_shadows` per light.
- **Dappled Canopy (`canopy_dapple`):** Set `canopy_dapple` (`0.0..1.0`) in `[scene]` (or open `[SCENE ATMOS >]` in the `SCENE` tab) for animated komorebi sunlight filtering through forest canopies.
- **Quick-Hide Preview (`Space`):** While `[F9]` is open, hold `Space` to temporarily hide all Dev UI panels, gizmos, and `[F10]` guides so you can inspect the full lit frame; release `Space` to bring the editor back.

## 6. Mobile / PowerVR Performance Budgets

Project Luminaire targets locked 60 FPS on mobile GPUs (including PowerVR) as well as desktop:

| Budget Item | Hard Engine Cap | Soft Mobile Target (Linter Warning) |
|---|---|---|
| Shadow-casting lights (`casts_shadows = true`) | 32 | **<= 8** per scene |
| Total placed lights + tile rules | 32 / 12 | **<= 16** combined |
| Wall light blockers (`[[blockers]]`) | 24 | **<= 8** per scene |
| Particle emitters | 12 | **<= 6** emitters |
| Combined particle spawn rate | 40/s per emitter | **<= 45/s** combined |

**Tips:**
- Set `casts_shadows = false` on decorative bounce fills, interior doorway spills (`door_in_*`), small candles, floor sigils, and secondary glow sources.
- Prefer `[[tile_lights]]` over hand-placing dozens of individual coordinates when a map has animated or scripted flame tiles.
- Use `shadow_layers = "bg2"` on forest/canopy maps so actor shadows tuck cleanly behind overhead foliage.

## 7. Verification Checklist Before Opening a PR

1. Run local validation:
   ```bash
   python3 tools/common/lighting_check.py --staged --all
   python3 tools/common/provcheck.py native/ct/lighting/scenes/0xNNN_your_scene.toml
   ```
2. Generate before/after visual diffs (Smooth + Pixel + all `[[states]]`):
   ```bash
   python3 ../luminaire-testbench/bin/lighting_diff.py --out /tmp/lighting_diff
   ```
   Add `--crt` on dark or high-contrast scenes to verify Cathode Ray readability.
3. Spot-check in-game:
   - Dialogue boxes, shops, menus, and battle transitions remain crisp and unlit.
   - `2D Smooth` and `2D Pixel` both read cleanly without harsh banding or lost particles.
4. Update `native/ct/lighting/catalog.toml` status (`baseline`, `wip`, `review`, or `verified`) and attach the contact sheet PNG(s) to your PR using the PR template.
