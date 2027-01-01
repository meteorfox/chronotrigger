# Project Luminaire: Chrono Trigger Remaster

[![Lighting Progress](https://raw.githubusercontent.com/meteorfox/chronotrigger/badges/lighting-progress.svg)](native/ct/lighting/catalog.toml)

*Pre-Alpha (Work in Progress)*

> [!NOTE]
> **Project Luminaire is an active work in progress with no release yet**, though you are welcome to [build and try it yourself](#building--documentation). We are still fine-tuning lighting and particle effects for every scene and Tech across different story states and battle conditions, so visuals and behavior are still evolving.

[![Project Luminaire 1080p 60 FPS Showcase](docs/ct/native/lighting/luminaire-hero-poster.png)](docs/ct/native/lighting/luminaire-hero.mp4)

*Watch the 1080p 60 FPS highlight reel: [luminaire-hero.mp4](docs/ct/native/lighting/luminaire-hero.mp4) | Full field & editor walkthrough: [lighting-showcase.mp4](docs/ct/native/lighting/lighting-showcase.mp4)*

---

**Project Luminaire** is a visual remaster layer for *Chrono Trigger* designed to elevate the original 16-bit artwork rather than replace it. Every hand-placed sprite, tile, and readable palette stays intact, while modern lighting, shadows, particles, and shaders add depth and atmosphere around them.

Our baseline discipline is **pixel-first, light-second**. Grounded environmental effects respect the native pixel grid so nothing looks muddy, plastic, or mismatched.

We only bend those rules when the story itself bends reality: Time Gates, cosmic Techs, and cataclysmic setpieces reach beyond 16-bit hardware limits with smooth lighting, distortion, and layered energy effects.

---

## Visual Showcase

### World Lighting, Shadows & Atmosphere

#### Time Gate: Classic vs Project Luminaire (Idle & Open)

[![Time Gate Classic vs Project Luminaire: idle orb with inward spiral motes and open vortex with portal halo and rim shear](docs/ct/native/lighting/time-gate-compare-poster.png)](docs/ct/native/lighting/time-gate-compare.mp4)

*1080p 60 FPS side-by-side clip (idle orb -> open vortex): [time-gate-compare.mp4](docs/ct/native/lighting/time-gate-compare.mp4)*

| Campfire & Sprite Shadows (OFF vs ON) | Live Curtain Transition |
|---|---|
| ![Fiona's Forest Campfire OFF vs ON](docs/ct/native/lighting/fionas-campfire-compare.png) | ![Crono's Bedroom Curtains Closed vs Open](docs/ct/native/lighting/cronos-bedroom-curtains.png) |

| Overworld Era Moods (1000 A.D., 600 A.D., 2300 A.D., Zeal) | Magus's Inner Sanctum (Dynamic Flames & Altar) |
|---|---|
| ![Overworld era moods across 1000 A.D., 600 A.D., 2300 A.D., and Zeal](docs/ct/native/lighting/overworld-eras.png) | ![Magus's Inner Sanctum dynamic lighting](docs/ct/native/lighting/magus-sanctum.png) |

| Magus's Castle Gate (Moonlight & Torches) | Campfire Embers & Forest Fireflies |
|---|---|
| ![Magus's Castle Gate lighting](docs/ct/native/lighting/magus-gate.png) | ![Fiona's Forest embers and fireflies](docs/ct/native/lighting/particles-campfire.png) |

| In-Game Lighting Editor (Dev Only) | 1080p Field & Editor Walkthrough |
|---|---|
| ![In-game F9 Dev Lighting Editor](docs/ct/native/lighting/dev-lighting-editor.png) | Watch the full 1080p OFF vs ON showcase across Crono's Bedroom, Overworld eras, Fiona's Forest, Magus's Castle, and the live dev editor:<br><br>[`docs/ct/native/lighting/lighting-showcase.mp4`](docs/ct/native/lighting/lighting-showcase.mp4) |

### Battle Elemental Effects

| Ice 2 (Frost & Shatter) | Fire 2 (Grass Burn) | Fire 2 (Snow Melt & Steam) |
|---|---|---|
| ![Battle Ice frost patches and broken ice shards](docs/ct/native/lighting/battle-ice-residue.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-ice-residue.mp4) | ![Battle Fire scorch, smoke, and embers on grass](docs/ct/native/lighting/battle-fire-residue.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-fire-residue.mp4) | ![Battle Fire snow meltwater pools and steam plumes](docs/ct/native/lighting/battle-fire-snow.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-fire-snow.mp4) |

| Lightning 2 (Grass) | Lightning 2 (Metal) | Lightning 2 (Dirt) |
|---|---|---|
| ![Battle Lightning discharge on grass](docs/ct/native/lighting/battle-lightning-grass.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-lightning-grass.mp4) | ![Battle Lightning arc chains on metal grating](docs/ct/native/lighting/battle-lightning-metal.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-lightning-metal.mp4) | ![Battle Lightning forks on dirt](docs/ct/native/lighting/battle-lightning-dirt.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-lightning-dirt.mp4) |

| Water 2 (Grass) | Water 2 (Metal) | Water 2 (Dirt) |
|---|---|---|
| ![Battle Water puddles and wet grass sheen](docs/ct/native/lighting/battle-water-grass.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-water-grass.mp4) | ![Battle Water glossy puddles on metal grating](docs/ct/native/lighting/battle-water-metal.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-water-metal.mp4) | ![Battle Water absorbing puddles and wet mud on dirt](docs/ct/native/lighting/battle-water-dirt.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-water-dirt.mp4) |

| Dark Matter (Grass) | Dark Matter (Magus's Sanctum) |
|---|---|
| ![Battle Shadow void breakup on grass](docs/ct/native/lighting/battle-shadow-grass.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-shadow-grass.mp4) | ![Battle Shadow etched stone void drains in Magus's Inner Sanctum](docs/ct/native/lighting/battle-shadow-sanctum.png)<br>[60 FPS Clip](docs/ct/native/lighting/battle-shadow-sanctum.mp4) |

---

## Features

- **Dynamic Lighting & Shadows:** Campfires, torches, windows, and altars cast real-time light, subtle highlights, and character shadows across the scene. Switch between smooth lighting, pixel-snapped lighting, or classic unlit visuals any time from the pause menu.
- **Living Scenes & Eras:** Lighting reacts to what happens in the story, such as morning sunlight flooding Crono's bedroom the moment the curtains open. Each overworld era has its own color mood, drifting cloud shadows, and shimmering water.
- **Atmospheric Particles:** Subtle embers, fireflies, drifting dust, flickering flames, and reality-bending Time Gate effects add motion and depth without ever cluttering the original sprites.
- **Surface-Aware Battle Effects:** Elemental Techs react to the ground you are fighting on (grass, wood, dirt, stone, metal, snow, and cosmic arenas), alongside caster auras, footwork dust, and impact shake:
  - **Ice:** Coats struck enemies in frost, breaks off tumbling ice chunks with ground shadows, and leaves frost patches that slowly melt away.
  - **Fire:** Burns grass into smoldering char with curling smoke and floating embers, leaves glowing sparks on metal, and melts snow into steaming puddles.
  - **Lightning:** Branches outward from struck targets with crackling sparks, jumping across enemies on metal floors.
  - **Water:** Splashes into shimmering puddles that soak into grass and dirt, pool cleanly on metal and stone, and leave struck enemies dripping wet.
  - **Shadow:** Opens dark void stains beneath enemies that break apart into separate swirling drains, etched stone cracks, rising dark mist, and starlight motes.
- **Optional & CRT-Friendly:** Visual enhancements can be toggled on or off in-game, never touch gameplay logic or timing, and still work with the optional Cathode Ray CRT filter (lighting and effects are applied before the CRT pass).
- **Customizable Lighting Files:** Every scene's lighting and mood lives in simple text config files under [`native/ct/lighting/`](native/ct/lighting/) that can be tweaked, shared, and reloaded live.

### Developer Tools (Dev Only)

The following tools are compiled out of normal player builds and are intended strictly for development and authoring:

- **In-Game Lighting Editor (`[F9]` / `[F10]`):** Live overlay for tuning scene moods, lights, shadows, and debug guides (`-DCT_LIGHTING_EDITOR=ON`).
- **Dev Scene Warp (`CT_DEV_SCENE`):** Jump straight into a scene on startup when built with `-DCT_LIGHTING_EDITOR=ON` (e.g., `CT_DEV_SCENE=campfire ./native/ct/build/linux/ct`). Supports named shortcuts (`campfire`, `magus`, `magus_gate`, `gate`, `fair`, `woods`, `ruins`, `enhasa`, `mystic`, `battle`, `1000ad`, `600ad`, `2300ad`, `65mbc`, `12000bc`, `zeal`, `fall`, `1999ad`) or any hex map ID (`0xNNN`), plus optional `CT_DEV_X`, `CT_DEV_Y`, and `CT_DEV_STORY_PROG` overrides.
- **Battle Sandbox (`ct_sandbox`):** Standalone dev-only harness for testing elemental battle effects across stages and capturing deterministic clips (`-DCT_BATTLE_SANDBOX=ON`).

### Building & Documentation

Requires the companion [`nativeshvc`](https://github.com/meteorfox/nativeshvc) fork (with Project Luminaire's 2D lighting and particle support) and your own legally obtained *Chrono Trigger* ROMs (see [docs/ct/native/BUILD.md](docs/ct/native/BUILD.md) for prerequisites).

```bash
# Player build (2D lighting + pause menu toggle)
cmake -S native/ct -B native/ct/build/linux \
  -DNSHVC_LIGHT2D=ON \
  -DCT_LIGHTING=ON
cmake --build native/ct/build/linux

# Dev-only build (adds [F9]/[F10] lighting editor and ct_sandbox battle harness)
cmake -S native/ct -B native/ct/build/linux \
  -DNSHVC_LIGHT2D=ON \
  -DCT_LIGHTING=ON \
  -DCT_LIGHTING_EDITOR=ON \
  -DCT_BATTLE_SANDBOX=ON
cmake --build native/ct/build/linux
```

- **Changelog:** [CHANGELOG.md](CHANGELOG.md)
- **Player & Scene Author Guide:** [native/ct/lighting/README.md](native/ct/lighting/README.md)
- **Lighting & Battle VFX Architecture:** [docs/ct/native/LIGHTING.md](docs/ct/native/LIGHTING.md)
- **Native Build Instructions:** [docs/ct/native/BUILD.md](docs/ct/native/BUILD.md)

---

## Disclaimer & Acknowledgments

**Project Luminaire** is an independent, non-commercial fan project and does not include or distribute any copyrighted game assets, ROMs, graphics, scripts, or audio. Legally obtained copies of the original game are required to build and play. *Chrono Trigger* and all related trademarks, characters, and assets are the property of **Square Enix**.

This remaster layer is only possible because of the extraordinary work of **Jeffrey Wilbur (Strut B, LLC / [`jeff-strutb`](https://github.com/jeff-strutb))**, who created the bit-exact *Chrono Trigger* decompilation, the native C port, and the [`nativeshvc`](https://github.com/jeff-strutb/nativeshvc) engine that Project Luminaire builds upon.

---

## Original Upstream README

A verbatim copy of Jeffrey Wilbur's original repository README covering the bit-exact decompilation standard, native port features, ROM setup, and decompilation progress is preserved here:

- **[Read the original upstream README (`README.upstream.md`)](README.upstream.md)**
