# Changelog

All notable changes to **Project Luminaire: Chrono Trigger Remaster** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- **Opt-in 2D Scene Lighting & Shadows:** Real-time dynamic lighting, silhouette and oval character shadows, directional sprite rim highlights, and per-era color moods across field maps, overworld eras, and battles. Toggle between Smooth, Pixel-Snapped, or Classic (Off) any time from the pause menu without affecting gameplay logic, timing, or the optional Cathode Ray CRT filter.
- **Living Story-Aware Scenes & Overworld Atmosphere:** Lighting responds dynamically to story state (such as morning sunlight flooding Crono's bedroom when the curtains open), while overworld eras feature wind-sheared cumulus cloud shadows synced to drifting clouds and 16-bit water glints.
- **Atmospheric 2D Particles:** Instanced embers, fireflies, drifting dust, flickering sanctum flames, and Time Gate spiral motes and portal lensing, with an independent pause-menu toggle and TOML-driven `[[particles]]` emitters.
- **Surface-Aware Battle Elemental VFX:** Modular Ice, Fire, Lightning, Water, and Shadow Tech effects that react to seven ground surfaces (grass, wood, dirt, stone, metal, snow, and cosmic sanctums), alongside tiered magic caster auras, footwork dust puffs, and HUD-safe impact screen shake.
- **Shareable TOML Lighting Configs (`schema_version = "1.0"`):** Human-readable global, preset, and per-scene TOML configs under `native/ct/lighting/` with live hot-reload and built-in factory fallback defaults.
- **Developer Authoring & Testing Tools (Dev Only):** Optional in-game lighting editor (`[F9]` / `[F10]`), startup scene warp (`CT_DEV_SCENE` plus Android `dev_scene.txt` fallback), and standalone `ct_sandbox` battle VFX harness with deterministic clip capture.
- **Project Documentation & Showcase:** Dedicated Project Luminaire `README.md`, verbatim `README.upstream.md` archive, lighting authoring guide, and 1080p 60 FPS showcase media.

### Changed

- **Upstream Engine & Game Sync:** Updated Project Luminaire onto upstream `chronotrigger` v1.5 and `nativeshvc` 6.43.1, bringing 60 FPS phone pacing, merged tile-rectangle rendering, far world map optimization, Cathode CRT beam separation on 120 Hz desktop displays, and the Adreno Mode 7 fix.

### Fixed

- **PowerVR Missing Tile Layers (Pixel 10 Pro XL):** Consolidated `tiles_frag.glsl` to a single exit in companion `nativeshvc` so all tile layers render cleanly at 60 FPS on PowerVR D-Series GPUs without losing sprite or CRT output.
- **Floating Time Gate Ground Shadows:** Excluded floating Time Gate objects from ground shadow casters so idle and opening portals no longer cast dark oval shadows underneath them.
- **Battle Spell Light & Trail Filtering:** Prevented non-magic physical attacks, enemy throws, and Layer-3 full-screen battle effects from spawning unintended spell lights or fixed-center particle trails.

---

## Versioning & Release Policy

- **Keep `[Unreleased]` at the top:** Collect incoming user-facing changes under `[Unreleased]`. When cutting a release, promote it to a dated version header (`## [X.Y.Z] - YYYY-MM-DD`), start a fresh empty `## [Unreleased]` section above it, and update the comparison links at the bottom.
- **Git tags are the source of truth:** Releases are tagged as `vX.Y.Z` (for example, `v0.4.0`). Pre-releases use ordered SemVer identifiers such as `v0.5.0-rc.1`.
- **Traceable test & CI builds:** Android APKs and CI artifacts append the short commit hash as SemVer build metadata (for example, `0.5.0+g4f9a2c`) so screenshots, golden diffs, and crash logs trace back to an exact commit.
- **Decoupled config schema:** Lighting TOML configs carry their own independent `schema_version = "1.0"` field in `native/ct/lighting/global.toml`. App releases increment independently so newer versions continue loading `1.0` lighting files cleanly without forced migrations.
- **Breaking changes:** Any incompatible config, CLI, or save-format change is prefixed with `**Breaking:**` at the top of `Changed` or `Removed`.
- **Visual showcases:** This file stays lightweight Markdown. Before/after screenshots and clips belong in GitHub Release notes.

[Unreleased]: https://github.com/meteorfox/chronotrigger/compare/v1.5...HEAD
