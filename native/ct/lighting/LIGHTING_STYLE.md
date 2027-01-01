# Project Luminaire Lighting Style & Contribution Guide

This guide keeps lighting cohesive across all ~350+ playable Chrono Trigger scenes for both solo authoring and external contributions.

## 1. Core Principles

- **Light-source driven only:** Place lights on real world emitters (windows, torches, fires, lamps, consoles, portals, sun/moon). Never attach a light to the player party.
- **Preserve the pixel art:** Lighting should deepen mood and depth without burying silhouettes, interactive props, chests, ladders, switches, or doorways in pitch black.
- **Keep PRs TOML-only:** Never mix `native/ct/lighting/*.toml` edits with C, shader, or build changes. Both `.githooks/pre-commit` and GitHub CI block mixed changes.
- **Keep PRs small and reviewable:** Aim for 1 scene or 1 tight interior cluster (for example, Truce Inn 1F + 2F) per PR, always accompanied by before/after contact sheets.

## 2. Era & Setting Ambient Bands (Linear RGB)

Because lighting evaluates in linear light (`(srgb / 255) ^ 2.2`), small changes have big visual impact. Stay within these bands unless a story moment explicitly calls for an outlier:

| Setting | Typical Preset | Linear Ambient Range | Notes |
|---|---|---|---|
| Sunny exteriors (1000 A.D. / 600 A.D. / 65M B.C.) | `daylight` | `0.65 .. 0.85` | Warm directional sun (`dir_intensity 0.22..0.35`), crisp readable shadows |
| Warm interiors (homes, inns, shops) | `candle_interior` | `0.28 .. 0.44` | Anchor on windows, hearths, or lamps; keep `indoor = true` |
| Night exteriors & forests | `night_forest` | `0.06 .. 0.24` | Cool blue-slate ambient balanced by warm fire/lantern accents |
| Caves & torchlit dungeons | `cave_dark` / `dungeon_torch` | `0.14 .. 0.26` | Never drop below `0.10` where paths, stairs, or chests become unreadable |
| Magus's Castle & dark strongholds | `magus_castle` | `0.12 .. 0.22` | High-contrast rims, cool ambient, use `[[tile_lights]]` for dynamic flames |
| 2300 A.D. domes & ruined exteriors | `ruined_2300` | `0.42 .. 0.60` | Desaturated cool-olive overcast; punctuate with reactors, vents, and beacons |
| 12,000 B.C. Kingdom of Zeal | `zeal_sky` | `0.60 .. 0.80` | Bright airy sky-blue fill with crisp crystal accents and sunbeams |

## 3. Doorway Continuity Rule

When authoring an interior or connected dungeon room, walk through its entrances and exits in-game:
- Adjacent rooms in the same building or dungeon floor should share compatible ambient brightness and temperature (avoid jarring jumps like `0.15 -> 0.72` across an interior doorway).
- Exterior-to-interior transitions should feel natural: bright daylight outside (`~0.76`) entering a windowed cottage (`~0.36..0.44` + bright window area light).

## 4. Shared Presets vs. Custom Sources

- **Mood presets (`presets.toml`):** Always pick the closest `preset = "..."` in `[scene]` before fine-tuning.
- **Light presets (`light_presets.toml`):** Prefer live preset references (`preset = "warm_torch"`) for standard torches, lamps, windows, and crystals so era-wide tuning stays consistent.
  - Pure unmodified references save as two lines (`name` + `preset`) and show a cyan `[P]` badge in `[F9]`.
  - Editing any slider, shape, or aim angle in `[F9]` cleanly detaches the source into a standalone custom block.
- **High blast-radius edits:** Changes to `global.toml`, `presets.toml`, or `light_presets.toml` affect many scenes at once and must be visually diffed against all referencing scenes plus the demanding canary pack (`canary = true` in `catalog.toml`).

## 5. Mobile / PowerVR Performance Budgets

Project Luminaire targets locked 60 FPS on mobile GPUs (including PowerVR) as well as desktop:

| Budget Item | Hard Engine Cap | Soft Mobile Target (Linter Warning) |
|---|---|---|
| Shadow-casting lights (`casts_shadows = true`) | 32 | **<= 8** per scene |
| Total placed lights + tile rules | 32 / 12 | **<= 16** combined |
| Particle emitters | 12 | **<= 6** emitters |
| Combined particle spawn rate | 40/s per emitter | **<= 45/s** combined |

**Tips:**
- Set `casts_shadows = false` on decorative bounce fills, small candles, floor sigils, and secondary glow sources.
- Prefer `[[tile_lights]]` over hand-placing dozens of individual coordinates when a map has animated or scripted flame tiles.
- Use `shadow_layers = "bg2"` on forest/canopy maps so actor shadows tuck cleanly behind overhead foliage.

## 6. Verification Checklist Before Opening a PR

1. Run local validation:
   ```bash
   python3 tools/common/lighting_check.py --staged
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
