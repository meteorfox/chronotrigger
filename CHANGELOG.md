# Changelog

All notable changes to **Project Luminaire: Chrono Trigger Remaster** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- **Opt-in 2D scene lighting:** Dynamic lighting, character shadows, sprite rim highlights, and per-era moods across fields, overworlds, and battles.
  - Switch between Smooth, Pixel-Snapped, or Classic (Off) anytime in the pause menu.
  - Runs pre-CRT without altering gameplay logic, timing, or the optional Cathode Ray filter.
- **Story-aware and overworld atmosphere:** Dynamic scene triggers (like morning bedroom curtains), drifting overworld cloud shadows, and 16-bit water glints.
- **Atmospheric 2D particles:** Instanced embers, fireflies, dust, sanctum flames, and Time Gate spiral motes with an independent pause-menu toggle.
- **Surface-aware battle VFX:** Elemental Tech effects reacting to seven ground surfaces, plus tiered caster auras and HUD-safe impact shake.
- **TOML lighting configs (`schema_version = "1.0"`):** Hot-reloadable global, preset, and per-scene files under `native/ct/lighting/` with built-in fallback defaults.
- **Developer lighting tools:** Optional in-game editor (`[F9]` / `[F10]`), scene warp (`CT_DEV_SCENE` and Android `dev_scene.txt`), and `ct_sandbox` VFX harness.
- **2D wall light blockers, volumetric shafts, and canopy dapple:** Analytic blocker walls, fluted window sunbeams with tunable dark streaks, and swaying forest dapple.
  - Attach beam-aligned turbulent dust motes with pop-in visibility directly to directional window and doorway lights.
  - Adds `glimmer` and `snow_flurries` particle presets plus per-light angle overrides and expanded preset caps.
- **In-game lighting inspector and blocker editor:** Right-side secondary inspector panel for shaft and particle tuning, plus interactive 2D blocker editing.
  - Hold `Space` to temporarily hide dev UI overlays and gizmos while inspecting live scene lighting.
- **Kitchen blocker and bedroom sunbeam showcases:** Added Crono's Kitchen dividing-wall blocker and Crono's Bedroom fluted morning sunbeam with drifting dust motes.
- **1D shaft profiles and 2D projected gobos:** Added declarative window profiles, 2D gobos, live BG/sprite capture, and a 3-tab inspector with placement and angle controls.
- **Per-light shadow toggle and dev overrides:** Added live `casts_shadows` toggle in `LGT` tab and in-memory lighting, particles, and cathode overrides in `dev_scene.txt`.
- **Project documentation:** Dedicated Project Luminaire [README.md](README.md), verbatim [README.upstream.md](README.upstream.md), lighting authoring guide, and showcase media.

### Changed

- **Upstream sync:** Merged upstream `chronotrigger` v1.5 and `nativeshvc` 6.43.1, adding 60 FPS phone pacing, merged tile draws, and 120 Hz CRT support.
- **Split `[F10]` debug guides pass:** Moved lighting debug wireframes into an on-demand overlay pass so normal gameplay pays zero shader overhead.
- **Era-locked lighting presets and canonical scenes:** Migrated all 18 indoor/outdoor era presets, doorway templates, and 13 scene files to canonical `[scene]` headers.

### Fixed

- **Overworld Android lighting performance:** Restored locked 60 FPS with zero jank on sub-pixel overworld scenes with 2D lighting enabled.
- **PowerVR missing tile layers:** Simplified `tiles_frag.glsl` to a single exit so tile layers render cleanly on Pixel 10 Pro XL.
- **Floating Time Gate shadows:** Excluded floating Time Gate portals from casting dark oval shadows onto the ground.
- **Battle spell light filtering:** Stopped physical attacks, enemy throws, and Layer-3 battle effects from spawning unintended spell lights or particle trails.
- **In-game TOML save persistence:** Stopped incremental builds and hot-reload polling from clobbering newer lighting saves made in the dev editor.
- **Android lighting TOML loading:** Bundled `native/ct/lighting/` into mobile app assets with an `nshvc_asset_open` fallback so scenes load on phones.
- **Indoor void masking and sub-screen layer lighting:** Replaced implicit indoor heuristics with explicit `mask_void` and lossless dual-screen layer tagging for crisp shadows and dark exteriors.

---

## Versioning & Release Policy

- **Keep `[Unreleased]` at the top:** Promote it to a dated `## [X.Y.Z] - YYYY-MM-DD` header on release and open a fresh `[Unreleased]` above it.
- **Git tags as source of truth:** Tag releases as `vX.Y.Z` (e.g., `v0.4.0`) and pre-releases as `v0.5.0-rc.1`.
- **Traceable build metadata:** Append short commit hashes (`0.5.0+g4f9a2c`) to Android and CI artifacts so screenshots and logs trace to exact commits.
- **Decoupled config schema:** Track `schema_version = "1.0"` in `native/ct/lighting/global.toml` independently from app release tags.
- **Concise bullets:** Aim for one sentence per bullet (10 to 25 words) and tuck extra headline details into 2 to 3 short sub-bullets.
- **Breaking changes:** Prefix with `**Breaking:**` at the top of `Changed` or `Removed` with a 1-line migration note.
- **Visuals in GitHub Releases:** Keep `CHANGELOG.md` lightweight Markdown and attach before/after screenshots or GIFs to GitHub Release notes.

[Unreleased]: https://github.com/meteorfox/chronotrigger/compare/v1.5...HEAD
