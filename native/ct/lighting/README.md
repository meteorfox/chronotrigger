# Chrono Trigger 2D Lighting Guide (Players & Scene Authors)

[![Lighting Progress](https://raw.githubusercontent.com/meteorfox/chronotrigger/badges/lighting-progress.svg)](catalog.toml)

Chrono Trigger's optional 2D dynamic lighting system adds real-time point/spot/area light sources, dynamic sprite-silhouette cast shadows, warm directional rim highlights, conditional scene states, and overworld atmosphere (drifting cloud shadows and sunlit water shimmer) driven entirely by human-readable TOML files in this folder.

It is strictly opt-in, works identically with or without **Cathode Ray (CRT)**, and never touches gameplay state or run-ahead determinism.

---

## Showcase

Watch the full 1080p walkthrough clip toggling Lighting OFF and ON across Crono's Bedroom, Overworld eras, Fiona's Forest Campfire, Magus's Castle Gate, Magus's Inner Sanctum, and the `[F9]` in-game editor:

- **[Watch / Download 1080p Showcase Clip (`lighting-showcase.mp4`)](../../../docs/ct/native/lighting/lighting-showcase.mp4)**

### Dynamic Point Lighting, Sprite Shadows & Atmospheric Particles

![Fiona's Forest Campfire: Lighting OFF vs 2D Smooth Lighting ON with sprite-silhouette shadows](../../../docs/ct/native/lighting/fionas-campfire-compare.png)

![Fiona's Forest Campfire with rising glowing embers and forest fireflies](../../../docs/ct/native/lighting/particles-campfire.png)

### Live Conditional Scene States (`[[states]]`)

![Crono's Bedroom: base Curtain Slit state vs triggered Curtains Open warm window sunlight](../../../docs/ct/native/lighting/cronos-bedroom-curtains.png)

### Era-Specific Overworld Atmosphere, Cloud Shadows & Water Shimmer

![Overworld era moods across 1000 A.D., 600 A.D., 2300 A.D., and 12,000 B.C. Zeal](../../../docs/ct/native/lighting/overworld-eras.png)

### Exterior & Tile-Driven Dynamic Corridor Lighting

| Magus's Castle Gate (`0x0A5`) | Magus's Inner Sanctum (`0x0AC`) |
|---|---|
| ![Magus's Castle Gate moonlit torches and spire window](../../../docs/ct/native/lighting/magus-gate.png) | ![Magus's Inner Sanctum dynamic blue flames, statue fire, candelabras, and sigil glow](../../../docs/ct/native/lighting/magus-sanctum.png) |

### Battle Elemental Feedback: Ice Frost & 2.5D Break-Off

Ice techs coat struck enemy sprites in frost and rime, trigger a brief micro-shake on HP loss, break off 2.5D oblique-projected ice chunks with ground shadows that tumble and settle nearby, and leave cool frost patches on the battle floor that melt away smoothly:

![Battle Ice frost patches and 2.5D broken ice shards on Hunting Range](../../../docs/ct/native/lighting/battle-ice-residue.png)

- **[Watch / Download Battle Ice Residue Clip (`battle-ice-residue.mp4`)](../../../docs/ct/native/lighting/battle-ice-residue.mp4)** *(Marle casting `Ice 2` on Hunting Range `0x111`)*

### Battle Elemental Feedback: Surface-Aware Fire Residue

Fire techs adapt their lingering floor reaction to the physical battleground surface across all 54 Chrono Trigger tile sets: uneven-rate consuming burn, pitch-black char, curling smoke, and buoyant floating embers on grass (`0x111`); tighter long-smoldering coals on wood; contained ash deposits with dusty smoke on dirt and stone; superheated cooling steel cores with bright metallic sparks on metal; blotchy varied-size meltwater pools with soft billowing steam on snow and ice (`0x1A8`); and clean luminous golden-amber ripples with floating embers on ethereal planes:

| Consuming Burn on Grass (`0x111`) | Snow Melt & Steam (`0x1A8`) |
|---|---|
| ![Battle Fire uneven consuming scorch, smoke, and floating embers on Hunting Range](../../../docs/ct/native/lighting/battle-fire-residue.png) | ![Battle Fire blotchy meltwater pools and soft steam plumes on snowfield 0x1A8](../../../docs/ct/native/lighting/battle-fire-snow.png) |

- **[Watch / Download Fire Grass Residue Clip (`battle-fire-residue.mp4`)](../../../docs/ct/native/lighting/battle-fire-residue.mp4)** *(Lucca casting `Fire 2` on Hunting Range `0x111`)*
- **[Watch / Download Fire Snow Melt Clip (`battle-fire-snow.mp4`)](../../../docs/ct/native/lighting/battle-fire-snow.mp4)** *(Lucca casting `Fire 2` on snowfield `0x1A8`)*

### Battle Elemental Feedback: Surface-Aware Lightning Discharge

Lightning techs propagate outward from struck enemy epicenters as rapid multi-level branching discharges that flash and dissipate cleanly, paired with electrocution micro-shake on shocked enemies, ballistic projectile sparks accented with burning-nitrogen violet-magenta plasma, drifting embers, and a calm ionized after-glow. Surface conductivity shapes the arc behavior: grounding dendritic forks and faint charred strike roots on grass (`0x111`), wood, and dirt (`0x117`); wide conductive chains bridging enemies on metal (`0x07E`) and ethereal planes; upward deflecting branches on stone; and high-contrast cobalt-backed arcs on snow and ice:

| Grass (`0x111`) | Metal (`0x07E`) | Dirt (`0x117`) |
|---|---|---|
| ![Battle Lightning branching discharge and burning-nitrogen sparks on Hunting Range](../../../docs/ct/native/lighting/battle-lightning-grass.png) | ![Battle Lightning wide conductive arc chains on factory metal grating 0x07E](../../../docs/ct/native/lighting/battle-lightning-metal.png) | ![Battle Lightning grounding forks and floating embers on sandy dirt 0x117](../../../docs/ct/native/lighting/battle-lightning-dirt.png) |

- **[Watch / Download Lightning Grass Clip (`battle-lightning-grass.mp4`)](../../../docs/ct/native/lighting/battle-lightning-grass.mp4)** *(Crono casting `Lightning 2` on Hunting Range `0x111`)*
- **[Watch / Download Lightning Metal Clip (`battle-lightning-metal.mp4`)](../../../docs/ct/native/lighting/battle-lightning-metal.mp4)** *(Crono casting `Lightning 2` on factory metal grating `0x07E`)*
- **[Watch / Download Lightning Dirt Clip (`battle-lightning-dirt.mp4`)](../../../docs/ct/native/lighting/battle-lightning-dirt.mp4)** *(Crono casting `Lightning 2` on Ioka sandy clearing `0x117`)*

### Battle Elemental Feedback: Surface-Aware Water Puddles & Splashes

Water techs erupt into parabolic splash droplets with floor micro-splashes, coat struck enemy sprites in wet glints and dripping water drops, and leave clustered scattered puddles with expanding ripples and glistening specular sheen that adapt to each battleground material: damp emerald turf soak collars on grass (`0x111`); rain-soaked dark timber on wood; darkened wet mud that absorbs puddles faster on dirt (`0x117`); broad non-porous glossy pools on stone and metal (`0x07E`); slushy icy pools on snow; and buoyant luminous aqua pools on ethereal planes:

| Grass (`0x111`) | Metal (`0x07E`) | Dirt (`0x117`) |
|---|---|---|
| ![Battle Water scattered puddles, damp emerald grass soak, and specular sheen on Hunting Range](../../../docs/ct/native/lighting/battle-water-grass.png) | ![Battle Water broad glossy puddles and sheen on factory metal grating 0x07E](../../../docs/ct/native/lighting/battle-water-metal.png) | ![Battle Water absorbing puddles and darkened wet mud on sandy dirt 0x117](../../../docs/ct/native/lighting/battle-water-dirt.png) |

- **[Watch / Download Water Grass Clip (`battle-water-grass.mp4`)](../../../docs/ct/native/lighting/battle-water-grass.mp4)** *(Frog casting `Water 2` on Hunting Range `0x111`)*
- **[Watch / Download Water Metal Clip (`battle-water-metal.mp4`)](../../../docs/ct/native/lighting/battle-water-metal.mp4)** *(Frog casting `Water 2` on factory metal grating `0x07E`)*
- **[Watch / Download Water Dirt Clip (`battle-water-dirt.mp4`)](../../../docs/ct/native/lighting/battle-water-dirt.mp4)** *(Frog casting `Water 2` on Ioka sandy clearing `0x117`)*

### Battle Elemental Feedback: Surface-Aware Shadow Multi-Drain Void

Shadow techs open a pitch-obsidian umbral void stain beneath each struck enemy that fractures apart in the middle and dissipates into 3 separate off-center staggered drains, each swirling down into its own pinhole with a brief starlight snap-shut blink. Struck enemies carry OBJ-masked void flecks and rising dark miasma wisps, paired with inward-pulling gravity starlight motes and surface-adapted ground details: withered indigo turf tendrils on grass (`0x111`), etched arcane fractures with lavender rim glints and levitating grit on stone (such as Magus's Inner Sanctum `0x0AC`) and dirt, light-swallowing black blotches with silver-violet edges on metal, high-contrast ink pools on snow, and dense starry cosmic tears on ethereal planes:

| Grass (`0x111`) | Magus's Inner Sanctum (`0x0AC`) |
|---|---|
| ![Battle Shadow multi-drain void breakup, dark wisps, and starlight pinpricks on Hunting Range](../../../docs/ct/native/lighting/battle-shadow-grass.png) | ![Battle Shadow etched stone void drains and amethyst glints in Magus's Inner Sanctum](../../../docs/ct/native/lighting/battle-shadow-sanctum.png) |

- **[Watch / Download Shadow Grass Clip (`battle-shadow-grass.mp4`)](../../../docs/ct/native/lighting/battle-shadow-grass.mp4)** *(Magus casting `Dark Matter` on Hunting Range `0x111`)*
- **[Watch / Download Shadow Inner Sanctum Clip (`battle-shadow-sanctum.mp4`)](../../../docs/ct/native/lighting/battle-shadow-sanctum.mp4)** *(Magus casting `Dark Matter` in Magus's Inner Sanctum `0x0AC`)*

---

## 1. For Players: Building & Using 2D Lighting

### Build Flags

All lighting options default to `OFF` so standard upstream builds stay completely unchanged:

```bash
# Runtime 2D lighting (for players; no dev editor compiled in)
cmake -S native/ct -B native/ct/build/linux \
  -DNSHVC_LIGHT2D=ON \
  -DCT_LIGHTING=ON
cmake --build native/ct/build/linux

# Full lighting + live [F9] in-game editor and dev scene warp (for authors/contributors)
cmake -S native/ct -B native/ct/build/linux \
  -DNSHVC_LIGHT2D=ON \
  -DCT_LIGHTING=ON \
  -DCT_LIGHTING_EDITOR=ON
cmake --build native/ct/build/linux
```

### In-Game Controls & Options

- Open the **Pause Menu** (`Esc` / Start):
  - **Lighting:** cycles `Off` -> `2D Smooth` (native-resolution gradients) -> `2D Pixel` (locked to the SNES 256x224 dot grid).
  - **Filter:** `Off` / `Cathode Ray` works independently and composes cleanly on top of 2D lighting.
  - **Dev Tools** *(editor builds only)*: toggles the `[F9]` lighting editor HUD.
- Saved in `save/settings.sav` alongside your existing settings (48-byte format preserved).

### Command-Line Flags

| Flag | Build Requirement | Description |
|---|---|---|
| `--lighting-dir <path>` or `--lighting-dir=<path>` | `CT_LIGHTING=ON` | Load and save `.toml` configs from a custom directory instead of `./lighting`. |
| `--light-editor` | `CT_LIGHTING_EDITOR=ON` | Open the `[F9]` lighting editor automatically on startup (also defaults lighting to `2D Smooth` if currently `Off`). |

### Installing Community Lighting Packs

To try someone else's scene lighting, simply drop their `0xNNN_<name>.toml` file into `lighting/scenes/` beside the executable (or point `--lighting-dir` to their folder). Every field is clamped by strict guardrails; malformed or missing files never crash and fall back cleanly to built-in defaults.

---

## 2. Folder Layout

```
lighting/
├── global.toml              # Master multipliers & fallback mood preset for unauthored maps
├── presets.toml             # Reusable curated mood presets ([preset.<id>])
├── light_presets.toml       # Reusable era-grouped light templates ([light.<id>]) for the editor
└── scenes/
    ├── 0x001_cronos_kitchen.toml
    ├── 0x002_cronos_bedroom.toml
    ├── 0x0A5_magus_gate.toml
    ├── 0x0AC_magus_sanctum.toml
    ├── 0x1B4_fionas_forest.toml
    ├── 0x1F0_1000_ad.toml
    └── ...                  # Matched automatically by hex place ID prefix (0x000 .. 0x1FF)
```

### How Scene Files Are Matched

When entering any field map (`0x000..0x1EF`) or overworld era (`0x1F0..0x1F7`), the loader scans `lighting/scenes/` for a `.toml` file whose name starts with `0x<HEX>` matching the current `place` ID (case-insensitive, e.g. `0x1B4_fionas_forest.toml`). The descriptive suffix after the hex ID is purely for human readability.

If no scene TOML exists for a map, Chrono Trigger falls back to any built-in factory config or `global.toml`'s `default_preset` (default `"daylight"`).

---

## 3. Using the In-Game Lighting Editor (`[F9]`)

Build with `-DCT_LIGHTING_EDITOR=ON` and press **`F9`** at any time during gameplay (or launch with `--light-editor`).

### Keyboard Shortcuts

- **`F9`**: Toggle the 4-tab Lighting Editor HUD.
- **`F10`**: Toggle live **Debug Guides** directly over the game view:
  - Light centers, inner/outer radius rings, and Spot/Area cone beams
  - Actor (cyan) and prop (lime) shadow-caster foot anchors and height boxes
  - Directional sun/moon compass arrow
  - Unlit UI mask rectangles (dashed magenta)
- **`F8`**: Quick-toggle 2D lighting between `Off` and the last active lighting mode (`2D Smooth` / `2D Pixel`).

![In-game F9 Dev Lighting Editor HUD and F10 debug guides over Fiona's Forest](../../../docs/ct/native/lighting/dev-lighting-editor.png)

### Editor Tabs & Controls

- **Top bar:** `MODE` (`SMOOTH`/`PIXEL`/`OFF`), `SHAD` (`SPRITE`/`OVAL`), `GUIDES` (`ON`/`OFF`).
- **State preview bar:** `< AUTO >` lets live game triggers drive `[[states]]`, `BASE` previews the base `[scene]`, and `< State Name >` force-previews and edits a specific state directly.
- **4 Tabs:**
  1. **`GLOBAL`**: Master `shadow_strength`, `rim_scale`, `light_scale`, `ambient_lift`, global `shadow_style`, and `default_preset`.
  2. **`SCENE`**: Curated mood preset picker (`< PRESET >`), `ambient` RGB, directional sun/moon RGB/intensity/angle/shadow scale, `warmth_lift`, and overworld `cloud_shadow` / `water_shimmer`.
  3. **`LIGHT`**:
     - Select between light source groups (`< 1/N NAME >`), cycle shape (`POINT` / `SPOT` / `AREA`), toggle `only_when` state binding.
     - **Add / Copy / Paste / Delete:** `[+]` drops a new light in the world; `[CPY]` and `[PST]` copy/paste a light's full settings (even across different maps); `[DEL]` removes the selected light.
     - **Era Preset Dropdown:** Click the preset picker to open a dropdown grouped by era (`COMMON`, `1000 AD`, `600 AD`, `2300 AD`, `65M BC`, `12000 BC`, `END OF TIME`). Click a preset to add it immediately, or apply it to the selected light.
     - **Direct In-World Editing:** Click and drag light handles right on the map to reposition them; drag the aim handle on `SPOT` / `AREA` lights to set emit direction live.
  4. **`SPRITE`**: `shadow_opacity`, `shadow_length`, `shadow_softness`, `rim_strength`, `body_shade`, and `contact_ao`.
- **Slider Tick Marks & Reset:** Every slider displays a subtle tick mark showing its last saved (or factory default) value. **Right-click** any slider to snap it directly back to that tick.
- **Footer Actions:**
  - **`[SAVE]`**: Writes the current tab's changes cleanly to `lighting/global.toml` or `lighting/scenes/0xNNN_<name>.toml` (and updates slider saved ticks).
  - **`[RELOAD]`**: Reloads all TOML files from disk (external text-editor edits also hot-reload automatically).
  - **`[RESET]`**: Restores built-in factory defaults for the current tab.

### Quick-Jump Dev Warp (Editor Builds Only)

Jump straight into any map on startup without playing through menus:

```bash
# Built-in named shortcuts: campfire, magus, magus_gate, 1000ad, 600ad,
# 2300ad, 65mbc, 12000bc, zeal, fall, 1999ad, or any hex place ID (0x000..0x1F7)
CT_DEV_SCENE=campfire CT_DEV_LIGHTING=smooth ./native/ct/build/linux/ct --light-editor

# Jump to an arbitrary place ID with custom tile coordinates and story progress
CT_DEV_SCENE=0x002 CT_DEV_X=8 CT_DEV_Y=10 CT_DEV_LIGHTING=smooth ./native/ct/build/linux/ct --light-editor
```

---

## 4. Authoring Scene TOML Files (Complete Reference)

### Color Space Tip (Linear vs sRGB)

The lighting shader evaluates lighting in **linear light** (`pow(col, 2.2)`) and converts back to sRGB (`pow(lit, 1/2.2)`) at output. That means linear `[r, g, b]` values look richer and warmer than raw sRGB numbers:

| Visual Target | Approx. sRGB Hex | Linear TOML `[r, g, b]` |
|---|---|---|
| Cool dark slate-blue night ambient | `#142341` | `[0.06, 0.17, 0.33]` |
| Main campfire glow (~1850K) | `#FF8228` | `[1.00, 0.27, 0.04]` |
| Bright flame flicker peak (~2200K) | `#FFA541` | `[1.00, 0.50, 0.12]` |
| Warm indoor daylight window | `#FFEDC2` | `[1.00, 0.93, 0.76]` |

Conversion formula: `linear = (srgb / 255.0) ^ 2.2`.

### `[scene]` Block

```toml
[scene]
name = "Fiona's Forest"        # Display name in editor
preset = "night_forest"        # Base preset from lighting/presets.toml (optional)
indoor = false                 # true: excludes exterior BACKDROP void from lighting & shadows
shadow_layers = "bg2"          # "all" (BG1+BG2+Backdrop) or "bg2" (tuck shadows behind BG1 canopy)

ambient = [0.06, 0.17, 0.33]   # Linear RGB ambient fill (0.0 .. 1.0)
dir_color = [0.28, 0.56, 0.88] # Linear RGB directional sun/moon color
dir_intensity = 0.05           # Directional strength (0.0 .. 2.0)
dir_angle = 250.0              # Angle toward light source in degrees (0=+X, 90=+Y, 180=-X, 270=-Y)
dir_shadow_scale = 0.85        # Directional cast-shadow length multiplier (0.1 .. 3.0)
warmth_lift = 0.15             # Subtle ambient warm-fill lift near lights (0.0 .. 1.0)

shadow_style = "sprite"        # "sprite" (live silhouette) or "oval" (soft ground ellipse)
shadow_opacity = 0.92          # Cast shadow darkness (0.0 .. 1.0)
shadow_length = 1.00           # Cast shadow length multiplier (0.2 .. 3.0)
shadow_softness = 0.44         # Penumbra softness (0.0 .. 1.0)
rim_strength = 0.68            # Light-facing sprite silhouette rim highlight (0.0 .. 2.0)
body_shade = 0.70              # Directional sprite self-shading (0.0 .. 1.0)
contact_ao = 0.54              # Grounded foot contact ambient occlusion (0.0 .. 1.0)

# Overworld atmosphere (0.0 .. 1.0, ignored on field maps)
cloud_shadow = 0.00            # Drifting soft cloud shadows synced to BG3 clouds
water_shimmer = 0.00           # Sunlit specular shimmer on ocean tiles
```

### `[[sources]]` (Reusable Light Definitions Per Scene)

Define up to 16 named light source templates per scene, then reference them from `[[lights]]` or `[[tile_lights]]`:

```toml
[[sources]]
name = "CAMPFIRE"              # Referenced by [[lights]].source / [[tile_lights]].source
type = "point"                 # "point" | "spot" | "area"
color = [1.00, 0.27, 0.04]     # Primary light linear RGB
core_color = [1.00, 0.50, 0.12]# Hot inner core linear RGB (also blended on fire flicker peaks)
radius = 136.0                 # Outer falloff radius in dots (4.0 .. 320.0)
inner_radius = 14.0            # Full-brightness core plateau in dots
intensity = 1.88               # Brightness multiplier (0.0 .. 4.0)
falloff = 2.15                 # Distance attenuation exponent (0.5 .. 4.0)
flicker_amt = 0.96             # Organic flame flicker & rim shimmer (0.0 .. 1.0)
core_intensity = 0.68          # Additive core-glow sub-light intensity (0.0 .. 3.0)

# Used by "spot" and "area" lights:
angle = 90.0                   # Emit direction in degrees (90 = downward)
cone = 48.0                    # Half-angle spread in degrees (5 .. 88)
width = 36.0                   # Aperture width in dots ("area" only, 0 .. 160)

# Optional flags:
floor_up = false               # true: floor-level source that softly up-lights sprites/pillars
sigil_glow = false             # true: emphasizes emissive floor rune pigments in range
```

### `[[lights]]` (World-Space Placed Lights)

Place up to 32 lights in map pixel coordinates `(x, y)`:

```toml
[[lights]]
source = "CAMPFIRE"            # Must match a [[sources]].name in this scene
x = 128.0                      # World X in dots (tile_col * 16 + 8)
y = 163.0                      # World Y in dots (tile_row * 16 + 8)
radius_scale = 1.00            # Optional per-instance radius multiplier
intensity_scale = 1.00         # Optional per-instance intensity multiplier
phase = 0.00                   # Optional flicker phase offset (avoids sync'd torches)
casts_shadows = true           # Whether nearby actors/props cast shadows away from this light
jitter = true                  # Subtle organic flame position jitter
fade_scroll_y = [124.0, 100.0] # Optional: fades 0 at scroll_y=124 -> 1 at scroll_y=100
only_when = "curtains_open"    # Optional state gate: "state_id" or "!state_id"
```

### `[[tile_lights]]` (Dynamic Tile-Driven Lights)

Automatically illuminate live animated or scripted map tiles (such as igniting braziers or corridor flames in Magus's Castle) without hand-placing every coordinate:

```toml
[[tile_lights]]
source = "BLUE FLAMES"
layer = 2                      # Map layer: 1 = BG1, 2 = BG2, 3 = BG3
tile = 0x165                   # 16x16 metatile ID on that layer
offset = [8.0, 8.0]            # Pixel offset within the 16x16 tile
scale = 1.00                   # Radius & intensity scale
min_row = 2                    # Optional minimum map row to scan
casts_shadows = true
only_when = ""                 # Optional state gate
```

### `[[prop_shadows]]` (Static World Landmarks, Trees & Pillars)

Add up to 24 static shadow casters in map pixel coordinates (ideal for tree trunks, castle pillars, statues, and overworld landmarks):

```toml
[[prop_shadows]]
x = 38.0                       # Foot-base world X in dots
y = 182.0                      # Foot-base world Y in dots
rx = 12.0                      # Base half-width in dots
ry = 6.0                       # Base half-depth in dots
height = 34.0                  # Cast shadow height in dots
opacity_scale = 0.85           # Per-prop opacity multiplier
only_when = "black_omen"       # Optional state gate
```

### `[[particles]]` (Atmospheric 2D Particle Emitters)

Add up to 12 world-space atmospheric emitters per scene (`embers`, `fireflies`, `spores`, `sparks`, or `dust`). Particles run in `NOT_STATE` memory, pre-warm on scene entry, respect `2D Smooth` vs `2D Pixel`, and stay clipped behind dialogue windows and HUD bands:

```toml
[[particles]]
kind = "embers"                # "embers" | "fireflies" | "spores" | "sparks" | "dust"
x = 128.0                      # World X center in dots
y = 158.0                      # World Y center in dots
spread = [14.0, 6.0]           # Spawn half-extents [rx, ry] in dots
color = [1.00, 0.56, 0.14]     # Linear RGB particle color
rate = 15.0                    # Particles spawned per second (0.2 .. 40.0)
size = 1.8                     # Base radius in dots (0.5 .. 8.0)
speed = 1.0                    # Motion speed multiplier (0.1 .. 4.0)
life = 2.5                     # Particle lifetime in seconds (0.3 .. 12.0)
alpha = 0.94                   # Peak opacity/glow intensity (0.05 .. 1.0)
fade_scroll_y = [124.0, 100.0] # Optional: fades 0 at scroll_y=124 -> 1 at scroll_y=100
only_when = "curtains_open"    # Optional state gate: "state_id" or "!state_id"
```

### `[[states]]` (Conditional Scene Transitions)

Up to 8 conditional states per scene can smoothly crossfade mood settings and enable/disable lights or prop shadows based on live map tiles, story flags, or camera scroll:

```toml
[[states]]
id = "curtains_open"           # Referenced by only_when = "curtains_open" / "!curtains_open"
label = "Curtains Open"        # Shown in editor state bar
transition = 0.35              # Smooth crossfade duration in seconds (0.0 = instant)

# Composable triggers (all specified triggers must match):
when_tile = { layer = 2, tile = 0x04B, min_row = 2 }
# Optional tile trigger fields: col = 12, row = 4 (exact cell), absent = true (negate)

# Story flag trigger (game.story[0..511]):
# when_flag = { addr = 0x1F7, mask = 0x08 }
# Optional flag fields: equals = 0x08, min = 0x40, max = 0x90, clear = true

# Camera scroll trigger:
# when_scroll_x = [0.0, 256.0]
# when_scroll_y = [0.0, 128.0]

# Any [scene] mood fields specified below smoothly override the base [scene] while active:
ambient = [0.40, 0.38, 0.44]
warmth_lift = 0.12
```

### Adding Reusable Era Light Presets (`light_presets.toml`)

Add a `[light.<unique_id>]` block to `lighting/light_presets.toml` to make a light reusable across any scene in the `[F9]` preset dropdown:

```toml
[light.my_lantern]
era = "600ad"                  # common | 1000ad | 600ad | 2300ad | 65mbc | 12000bc | eot
name = "TAVERN LANTERN"
type = "point"
color = [1.00, 0.48, 0.12]
core_color = [1.00, 0.84, 0.42]
radius = 68.0
inner_radius = 6.0
intensity = 1.35
falloff = 1.90
flicker_amt = 0.55
core_intensity = 0.28
casts_shadows = true
jitter = false
```

---

## 5. Contributing a Scene TOML (Checklist)

1. Build with `-DNSHVC_LIGHT2D=ON -DCT_LIGHTING=ON -DCT_LIGHTING_EDITOR=ON`.
2. Launch into the map with `CT_DEV_SCENE=0xNNN CT_DEV_LIGHTING=smooth ./ct --light-editor` (or walk there in-game and press `F9`).
3. Keep lighting **light-source driven**: place lights on real world emitters (windows, torches, fires, consoles, lamps) rather than attaching lights to the party.
4. Check readability in both **2D Smooth** and **2D Pixel**, and verify with **Cathode Ray** toggled both `Off` and `On`.
5. Check dialogue boxes, shops, and battle transitions to confirm UI stays crisp and unlit.
6. Verify your file passes repository hygiene checks before opening a PR:
   ```bash
   python3 tools/common/provcheck.py native/ct/lighting/scenes/0xNNN_your_scene.toml
   ```
7. Save cleanly via `[SAVE]` (or hand-polish the `.toml`) and open a PR with before/after screenshots!
