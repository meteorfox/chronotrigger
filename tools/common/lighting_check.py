#!/usr/bin/env python3
"""Validate Chrono Trigger lighting TOMLs, catalog consistency, and code/content separation.

Enforces three guardrails for Project Luminaire:
  1. Strict separation: commits and PRs touching native/ct/lighting/*.toml must not
     mix engine, shader, build, or tooling code changes (override only via
     LUMINAIRE_ALLOW_MIXED=1 for rare schema migrations).
  2. Schema, referential integrity, and engine hard caps matching lighting_config.h.
  3. Non-blocking mobile/PowerVR performance budget warnings.

Usage:
  python3 tools/common/lighting_check.py --staged
  python3 tools/common/lighting_check.py --git-range origin/main..HEAD
  python3 tools/common/lighting_check.py --all
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tomllib
from pathlib import Path
from typing import Any

# Engine hard caps from native/ct/src/lighting/lighting_config.h
CAP_PRESETS = 32
CAP_TEMPLATES = 96
CAP_SOURCES = 16
CAP_LIGHTS = 32
CAP_TILE_RULES = 12
CAP_PROP_SHADOWS = 24
CAP_BLOCKERS = 24
CAP_STATES = 8
CAP_EMITTERS = 12
CAP_SHAFT_PROFILES = 15
CAP_SHAFT_SPANS = 12

# Soft mobile/PowerVR performance guidance (non-blocking warnings)
WARN_SHADOW_LIGHTS = 8
WARN_TOTAL_LIGHTS = 16
WARN_EMITTERS = 6
WARN_PARTICLE_RATE = 45.0

SCENE_FILE_RE = re.compile(r"^0x([0-9A-F]{3})(?:_[a-z0-9_]+)?\.toml$")
PLACE_ID_RE = re.compile(r"^0x([0-9A-F]{3})$")

VALID_SHADOW_STYLES = {"sprite", "oval"}
VALID_SHADOW_LAYERS = {"all", "bg2"}
VALID_LIGHT_SHAPES = {"point", "spot", "area"}
VALID_SHAFT_MOTIONS = {
    "auto", "none", "static",
    "dual_sway", "sway", "canopy_sway",
    "overlay_drift", "drift", "window_foliage",
    "swell", "cloud_swell",
}
BUILTIN_SHAFT_PROFILES = {
    "fluted", "window", "curtain_slit", "bars", "stone_piers",
    "stained_cathedral", "stained_zeal", "canopy", "cave_rim", "ruined_slats",
}
VALID_LIGHT_ERAS = {
    "common", "1000ad", "600ad", "2300ad", "65mbc", "12000bc", "eot",
}
VALID_CATALOG_ERAS = {
    "1000ad", "600ad", "2300ad", "65mbc", "12000bc", "eot", "overworld", "special",
}
VALID_CATALOG_STATUS = {"unstarted", "baseline", "wip", "review", "verified", "skip"}
ACTIVE_CATALOG_STATUS = {"baseline", "wip", "review", "verified"}
VALID_CATALOG_PRIORITY = {"P0", "P1", "P2", "skip"}
VALID_PARTICLE_KINDS = {
    "embers", "ember",
    "fireflies", "firefly",
    "spores", "spore",
    "sparks", "spark",
    "dust", "motes",
    "canopy_motes", "canopy",
    "blue_brazier", "brazier",
    "black_wind",
    "mana_siphon",
    "altar_static",
    "time_gate",
    "fair_motes", "era_fair",
    "woods_mist", "era_woods",
    "future_grit", "era_future",
    "zeal_updraft", "era_zeal",
    "volcanic_ash", "era_volcanic",
    "glimmer", "glimmers",
    "snow_flurries", "era_snow", "snow",
}
VALID_Z_LAYERS = {"auto", "behind", "bg2", "floor", "under", "front", "over"}

CODE_EXTENSIONS = {
    ".c", ".h", ".cc", ".cpp", ".hpp", ".m", ".mm",
    ".frag", ".vert", ".comp", ".glsl", ".hlsl", ".metal", ".spv",
    ".py", ".sh", ".cmake", ".s", ".asm",
}


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def is_lighting_toml(rel_path: str) -> bool:
    return rel_path.startswith("native/ct/lighting/") and rel_path.endswith(".toml")


def is_code_path(rel_path: str) -> bool:
    if rel_path.startswith("native/ct/lighting/"):
        return False
    name = Path(rel_path).name
    if name in {"CMakeLists.txt", "Makefile"}:
        return True
    if rel_path.startswith(("native/ct/src/", "src/", "asm/", "tools/", "native/ct/tools/")):
        return True
    return Path(rel_path).suffix.lower() in CODE_EXTENSIONS


def git_changed_files(root: Path, staged: bool, git_range: str | None) -> list[str]:
    if staged:
        cmd = ["git", "diff", "--cached", "--name-only", "--diff-filter=ACMRD"]
    elif git_range:
        cmd = ["git", "diff", "--name-only", "--diff-filter=ACMRD", git_range]
    else:
        return []
    proc = subprocess.run(cmd, cwd=root, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        raise RuntimeError(f"git diff failed: {proc.stderr.strip()}")
    return [line.strip() for line in proc.stdout.splitlines() if line.strip()]


def check_rgb(val: Any, ctx: str, errors: list[str]) -> None:
    if not isinstance(val, list) or len(val) != 3 or not all(isinstance(x, (int, float)) for x in val):
        errors.append(f"{ctx}: expected 3-element linear RGB float array [r, g, b]")
        return
    for ch, x in zip(("r", "g", "b"), val):
        if x < 0.0 or x > 1.0:
            hint = " (looks like sRGB 0..255 instead of linear 0..1)" if x > 1.0 else ""
            errors.append(f"{ctx}.{ch}: {x} out of range [0.0, 1.0]{hint}")


def check_num(val: Any, lo: float, hi: float, ctx: str, errors: list[str]) -> None:
    if isinstance(val, bool) or not isinstance(val, (int, float)):
        errors.append(f"{ctx}: expected number")
        return
    if val < lo or val > hi:
        errors.append(f"{ctx}: {val} out of range [{lo}, {hi}]")


def load_toml(path: Path, errors: list[str]) -> dict[str, Any] | None:
    try:
        with path.open("rb") as f:
            return tomllib.load(f)
    except Exception as exc:
        errors.append(f"{path.name}: invalid TOML syntax ({exc})")
        return None


def validate_presets(path: Path, errors: list[str]) -> set[str]:
    ids: set[str] = set()
    if not path.is_file():
        errors.append("native/ct/lighting/presets.toml: file missing")
        return ids
    data = load_toml(path, errors)
    if data is None:
        return ids
    presets = data.get("preset", {})
    if not isinstance(presets, dict):
        errors.append("presets.toml: expected [preset.<id>] tables")
        return ids
    if len(presets) > CAP_PRESETS:
        errors.append(f"presets.toml: {len(presets)} presets exceeds engine cap {CAP_PRESETS}")
    for pid, block in presets.items():
        ids.add(pid.lower())
        if not isinstance(block, dict):
            errors.append(f"presets.toml [preset.{pid}]: expected table")
            continue
        if "ambient" in block:
            check_rgb(block["ambient"], f"presets.toml [preset.{pid}].ambient", errors)
        if "dir_color" in block:
            check_rgb(block["dir_color"], f"presets.toml [preset.{pid}].dir_color", errors)
        if "shadow_style" in block and str(block["shadow_style"]).lower() not in VALID_SHADOW_STYLES:
            errors.append(f"presets.toml [preset.{pid}].shadow_style: invalid value {block['shadow_style']!r}")
        if "indoor" in block and not isinstance(block["indoor"], bool):
            errors.append(f"presets.toml [preset.{pid}].indoor: expected boolean")
        if "canopy_dapple" in block:
            check_num(block["canopy_dapple"], 0.0, 1.0, f"presets.toml [preset.{pid}].canopy_dapple", errors)
    return ids


def validate_shaft_profiles(path: Path, errors: list[str]) -> tuple[set[str], set[str]]:
    ids: set[str] = set(BUILTIN_SHAFT_PROFILES)
    gobo_ids: set[str] = {"none", "off"}
    if not path.is_file():
        return ids, gobo_ids
    data = load_toml(path, errors)
    if data is None:
        return ids, gobo_ids
    profiles = data.get("profile", {})
    if not isinstance(profiles, dict):
        errors.append("shaft_profiles.toml: expected [profile.<id>] tables")
        profiles = {}
    if len(profiles) > CAP_SHAFT_PROFILES:
        errors.append(
            f"shaft_profiles.toml: {len(profiles)} profiles exceeds engine cap {CAP_SHAFT_PROFILES}"
        )
    for pid, block in profiles.items():
        if pid.lower() == "fluted":
            errors.append("shaft_profiles.toml: 'fluted' is reserved for built-in slot 0")
            continue
        ids.add(pid.lower())
        ctx = f"shaft_profiles.toml [profile.{pid}]"
        if not isinstance(block, dict):
            errors.append(f"{ctx}: expected table")
            continue
        if "wrap" in block and not isinstance(block["wrap"], bool):
            errors.append(f"{ctx}.wrap: expected boolean")
        if "edge_softness" in block:
            check_num(block["edge_softness"], 0.0, 0.15, f"{ctx}.edge_softness", errors)
        dm = block.get("default_motion", block.get("motion"))
        if dm is not None and str(dm).lower() not in (VALID_SHAFT_MOTIONS - {"auto"}):
            errors.append(f"{ctx}.default_motion: invalid value {dm!r}")
        spans = block.get("spans", [])
        if not isinstance(spans, list):
            errors.append(f"{ctx}.spans: expected array of [u0, u1, alpha(, r, g, b)] tuples")
            continue
        if len(spans) > CAP_SHAFT_SPANS:
            errors.append(f"{ctx}.spans: {len(spans)} spans exceeds cap {CAP_SHAFT_SPANS}")
        for idx, sp in enumerate(spans):
            if (
                not isinstance(sp, list)
                or len(sp) not in (3, 6)
                or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in sp)
            ):
                errors.append(f"{ctx}.spans[{idx}]: expected 3 or 6 floats [u0, u1, alpha(, r, g, b)]")
                continue
            for v in sp:
                if v < 0.0 or v > 1.0:
                    errors.append(f"{ctx}.spans[{idx}]: value {v} out of range [0.0, 1.0]")
    for pid, block in profiles.items():
        if not isinstance(block, dict):
            continue
        sec = block.get("default_secondary", block.get("secondary"))
        if sec is not None and str(sec).strip() != "" and str(sec).lower() not in ids:
            errors.append(
                f"shaft_profiles.toml [profile.{pid}].default_secondary: unknown profile {sec!r}"
            )
    gobos = data.get("gobo", {})
    if not isinstance(gobos, dict):
        errors.append("shaft_profiles.toml: expected [gobo.<id>] tables")
        gobos = {}
    if len(gobos) > 15:
        errors.append(f"shaft_profiles.toml: {len(gobos)} gobos exceeds engine cap 15")
    for gid, block in gobos.items():
        if gid.lower() in ("none", "off"):
            errors.append("shaft_profiles.toml: 'none'/'off' are reserved for gobo slot 0")
            continue
        gobo_ids.add(gid.lower())
        ctx = f"shaft_profiles.toml [gobo.{gid}]"
        if not isinstance(block, dict):
            errors.append(f"{ctx}: expected table")
            continue
        kind = str(block.get("kind", block.get("type", "grid"))).lower()
        if kind not in ("grid", "mosaic"):
            errors.append(f"{ctx}.kind: expected 'grid' or 'mosaic', got {kind!r}")
        for key, (lo, hi) in (
            ("arch", (0.0, 0.8)),
            ("mullion", (0.0, 0.5)),
            ("transom", (0.0, 0.5)),
            ("border", (0.0, 0.4)),
            ("edge_softness", (0.0, 0.2)),
        ):
            if key in block:
                check_num(block[key], lo, hi, f"{ctx}.{key}", errors)
        if "color" in block:
            check_rgb(block["color"], f"{ctx}.color", errors)
        if kind == "mosaic":
            pal = block.get("palette", {})
            if not isinstance(pal, dict) or not pal:
                errors.append(f"{ctx}.palette: expected non-empty table")
            else:
                if len(pal) > 16:
                    errors.append(f"{ctx}.palette: {len(pal)} entries exceeds cap 16")
                for pk, pv in pal.items():
                    if len(pk) != 1:
                        errors.append(f"{ctx}.palette.{pk}: key must be 1 character")
                    if (
                        not isinstance(pv, list)
                        or len(pv) not in (3, 4)
                        or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in pv)
                    ):
                        errors.append(f"{ctx}.palette.{pk}: expected [a, r, g, b] or [r, g, b]")
            rows = block.get("rows", [])
            if not isinstance(rows, list) or not rows:
                errors.append(f"{ctx}.rows: expected non-empty array of strings")
            elif len(rows) > 32:
                errors.append(f"{ctx}.rows: {len(rows)} rows exceeds cap 32")
            else:
                for ri, rs in enumerate(rows):
                    if not isinstance(rs, str) or len(rs) > 32:
                        errors.append(f"{ctx}.rows[{ri}]: expected string <= 32 chars")
        else:
            for key in ("cols", "rows"):
                if key in block:
                    check_num(block[key], 1, 12, f"{ctx}.{key}", errors)
    return ids, gobo_ids


def validate_light_presets(
    path: Path, shaft_profile_ids: set[str], gobo_ids: set[str], errors: list[str]
) -> set[str]:
    ids: set[str] = set()
    if not path.is_file():
        errors.append("native/ct/lighting/light_presets.toml: file missing")
        return ids
    data = load_toml(path, errors)
    if data is None:
        return ids
    lights = data.get("light", {})
    if not isinstance(lights, dict):
        errors.append("light_presets.toml: expected [light.<id>] tables")
        return ids
    if len(lights) > CAP_TEMPLATES:
        errors.append(f"light_presets.toml: {len(lights)} templates exceeds engine cap {CAP_TEMPLATES}")
    for lid, block in lights.items():
        ids.add(lid.lower())
        if not isinstance(block, dict):
            errors.append(f"light_presets.toml [light.{lid}]: expected table")
            continue
        era = str(block.get("era", "common")).lower()
        if era not in VALID_LIGHT_ERAS:
            errors.append(f"light_presets.toml [light.{lid}].era: invalid era {era!r}")
        shape = str(block.get("type", block.get("shape", "point"))).lower()
        if shape not in VALID_LIGHT_SHAPES:
            errors.append(f"light_presets.toml [light.{lid}].type: invalid shape {shape!r}")
        if "color" in block:
            check_rgb(block["color"], f"light_presets.toml [light.{lid}].color", errors)
        if "core_color" in block:
            check_rgb(block["core_color"], f"light_presets.toml [light.{lid}].core_color", errors)
        if "radius" in block:
            check_num(block["radius"], 4.0, 320.0, f"light_presets.toml [light.{lid}].radius", errors)
        if "intensity" in block:
            check_num(block["intensity"], 0.0, 4.0, f"light_presets.toml [light.{lid}].intensity", errors)
        if "shaft" in block:
            check_num(block["shaft"], 0.0, 1.0, f"light_presets.toml [light.{lid}].shaft", errors)
        if "shaft_contrast" in block:
            check_num(block["shaft_contrast"], 0.0, 1.0, f"light_presets.toml [light.{lid}].shaft_contrast", errors)
        if "shaft_streaks" in block:
            check_num(block["shaft_streaks"], 2.0, 10.0, f"light_presets.toml [light.{lid}].shaft_streaks", errors)
        for sp_key in ("shaft_profile", "shaft_secondary"):
            if sp_key in block and str(block[sp_key]).strip() != "":
                if str(block[sp_key]).lower() not in shaft_profile_ids:
                    errors.append(
                        f"light_presets.toml [light.{lid}].{sp_key}: unknown profile {block[sp_key]!r}"
                    )
        if "shaft_motion" in block and str(block["shaft_motion"]).lower() not in VALID_SHAFT_MOTIONS:
            errors.append(
                f"light_presets.toml [light.{lid}].shaft_motion: invalid value {block['shaft_motion']!r}"
            )
        for s_key, (lo, hi) in (
            ("shaft_blur", (0.0, 1.0)),
            ("shaft_gobo", (0.0, 1.0)),
            ("shaft_scale", (0.25, 4.0)),
            ("shaft_uv_scale", (0.25, 4.0)),
            ("shaft_offset", (0.0, 1.0)),
            ("shaft_uv_offset", (0.0, 1.0)),
            ("gobo_start", (0.0, 0.98)),
            ("gobo_end", (0.02, 1.0)),
            ("gobo_width", (0.25, 4.0)),
            ("gobo_angle", (-90.0, 90.0)),
            ("gobo_offset_x", (-128.0, 128.0)),
        ):
            if s_key in block:
                check_num(block[s_key], lo, hi, f"light_presets.toml [light.{lid}].{s_key}", errors)
        if "gobo_profile" in block and str(block["gobo_profile"]).strip() != "":
            if str(block["gobo_profile"]).lower() not in gobo_ids:
                errors.append(
                    f"light_presets.toml [light.{lid}].gobo_profile: unknown gobo {block['gobo_profile']!r}"
                )
        if "gobo_capture_source" in block:
            gs = str(block["gobo_capture_source"]).lower()
            if gs not in ("none", "off", "bg", "bg1", "bg2", "bg3", "sprites", "sprite", "bg+sprites", "bg_sprites"):
                errors.append(
                    f"light_presets.toml [light.{lid}].gobo_capture_source: invalid value {block['gobo_capture_source']!r}"
                )
        if "gobo_capture_rect" in block:
            r = block["gobo_capture_rect"]
            if (
                not isinstance(r, list) or len(r) != 4
                or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in r)
                or r[2] <= 0 or r[3] <= 0
            ):
                errors.append(
                    f"light_presets.toml [light.{lid}].gobo_capture_rect: expected [x, y, w, h] with w, h > 0"
                )
        if "gobo_capture_threshold" in block:
            check_num(block["gobo_capture_threshold"], 0.0, 0.9, f"light_presets.toml [light.{lid}].gobo_capture_threshold", errors)
        if "shaft_mirror" in block and not isinstance(block["shaft_mirror"], bool):
            errors.append(f"light_presets.toml [light.{lid}].shaft_mirror: expected boolean")
        if "particles" in block:
            pk = str(block["particles"]).lower()
            if pk not in ("", "none", "off") and pk not in VALID_PARTICLE_KINDS:
                errors.append(f"light_presets.toml [light.{lid}].particles: unknown kind {pk!r}")
        if "particle_rate" in block:
            check_num(block["particle_rate"], 0.0, 20.0, f"light_presets.toml [light.{lid}].particle_rate", errors)
        if "particle_alpha" in block:
            check_num(block["particle_alpha"], 0.0, 1.0, f"light_presets.toml [light.{lid}].particle_alpha", errors)
        if "particle_swirl" in block:
            check_num(block["particle_swirl"], 0.0, 2.5, f"light_presets.toml [light.{lid}].particle_swirl", errors)
        if "particle_pulse" in block:
            check_num(block["particle_pulse"], 0.0, 1.0, f"light_presets.toml [light.{lid}].particle_pulse", errors)
    return ids


def validate_global(path: Path, preset_ids: set[str], errors: list[str]) -> None:
    if not path.is_file():
        errors.append("native/ct/lighting/global.toml: file missing")
        return
    data = load_toml(path, errors)
    if data is None:
        return
    g = data.get("global", {})
    if not isinstance(g, dict):
        errors.append("global.toml: missing [global] table")
        return
    if not g.get("schema_version"):
        errors.append("global.toml: missing [global].schema_version")
    ss = str(g.get("shadow_style", "sprite")).lower()
    if ss not in VALID_SHADOW_STYLES:
        errors.append(f"global.toml: invalid shadow_style {ss!r}")
    dp = str(g.get("default_preset", "daylight")).lower()
    if preset_ids and dp not in preset_ids:
        errors.append(f"global.toml: default_preset {dp!r} not found in presets.toml")
    for key, (lo, hi) in (
        ("shadow_strength", (0.0, 2.0)),
        ("rim_scale", (0.0, 2.0)),
        ("light_scale", (0.0, 2.0)),
        ("ambient_lift", (-0.25, 0.50)),
    ):
        if key in g:
            check_num(g[key], lo, hi, f"global.toml [global].{key}", errors)


def validate_only_when(cond: Any, state_ids: set[str], ctx: str, errors: list[str]) -> None:
    if cond is None or cond == "":
        return
    if not isinstance(cond, str):
        errors.append(f"{ctx}.only_when: expected string")
        return
    target = cond[1:] if cond.startswith("!") else cond
    if target.lower() not in state_ids:
        errors.append(f"{ctx}.only_when: state {target!r} not defined in [[states]]")


def validate_scene_file(
    path: Path,
    preset_ids: set[str],
    light_template_ids: set[str],
    shaft_profile_ids: set[str],
    gobo_ids: set[str],
    errors: list[str],
    warnings: list[str],
) -> tuple[str | None, dict[str, Any]]:
    fname = path.name
    metrics: dict[str, Any] = {"file": fname}
    m = SCENE_FILE_RE.match(fname)
    place_id: str | None = None
    if not m:
        errors.append(
            f"scenes/{fname}: filename must match 0xNNN_<slug>.toml with uppercase 3-hex digits"
        )
    else:
        hex_num = int(m.group(1), 16)
        if hex_num > 0x1F7:
            errors.append(f"scenes/{fname}: place ID 0x{m.group(1)} exceeds max place 0x1F7")
        place_id = f"0x{m.group(1)}"

    data = load_toml(path, errors)
    if data is None:
        return place_id, metrics

    # Warn if scene-level fields sit at top-level instead of canonical [scene]
    for legacy_key in ("name", "preset", "indoor", "shadow_layers"):
        if legacy_key in data:
            warnings.append(
                f"scenes/{fname}: top-level '{legacy_key}' should live inside [scene] (canonical format)"
            )

    scene = data.get("scene")
    if not isinstance(scene, dict):
        errors.append(f"scenes/{fname}: missing [scene] table")
        scene = {}

    preset = scene.get("preset", data.get("preset"))
    if preset is not None and preset_ids and str(preset).lower() not in preset_ids:
        errors.append(f"scenes/{fname}: [scene].preset {preset!r} not found in presets.toml")

    sl = scene.get("shadow_layers", data.get("shadow_layers"))
    if sl is not None and str(sl).lower() not in VALID_SHADOW_LAYERS:
        errors.append(f"scenes/{fname}: invalid shadow_layers {sl!r} (expected 'all' or 'bg2')")

    ss = scene.get("shadow_style")
    if ss is not None and str(ss).lower() not in VALID_SHADOW_STYLES:
        errors.append(f"scenes/{fname}: invalid shadow_style {ss!r}")

    for rgb_key in ("ambient", "dir_color"):
        if rgb_key in scene:
            check_rgb(scene[rgb_key], f"scenes/{fname} [scene].{rgb_key}", errors)
    for num_key, (lo, hi) in (
        ("dir_intensity", (0.0, 2.0)),
        ("dir_angle", (-720.0, 720.0)),
        ("dir_shadow_scale", (0.1, 3.0)),
        ("warmth_lift", (0.0, 1.0)),
        ("shadow_opacity", (0.0, 1.0)),
        ("shadow_length", (0.2, 3.0)),
        ("shadow_softness", (0.0, 1.0)),
        ("rim_strength", (0.0, 2.0)),
        ("body_shade", (0.0, 1.0)),
        ("contact_ao", (0.0, 1.0)),
        ("cloud_shadow", (0.0, 1.0)),
        ("water_shimmer", (0.0, 1.0)),
        ("canopy_dapple", (0.0, 1.0)),
    ):
        if num_key in scene:
            check_num(scene[num_key], lo, hi, f"scenes/{fname} [scene].{num_key}", errors)

    # [[states]]
    states = data.get("states", [])
    if not isinstance(states, list):
        errors.append(f"scenes/{fname}: [[states]] must be an array of tables")
        states = []
    if len(states) > CAP_STATES:
        errors.append(f"scenes/{fname}: {len(states)} states exceeds engine cap {CAP_STATES}")
    state_ids: set[str] = set()
    for idx, st in enumerate(states):
        ctx = f"scenes/{fname} [[states]][{idx}]"
        if not isinstance(st, dict):
            errors.append(f"{ctx}: expected table")
            continue
        sid = str(st.get("id", "")).strip()
        if not sid:
            errors.append(f"{ctx}: missing non-empty 'id'")
        elif sid.lower() in state_ids:
            errors.append(f"{ctx}: duplicate state id {sid!r}")
        else:
            state_ids.add(sid.lower())
        if "preset" in st and preset_ids and str(st["preset"]).lower() not in preset_ids:
            errors.append(f"{ctx}.preset: {st['preset']!r} not found in presets.toml")
        if "transition" in st:
            check_num(st["transition"], 0.0, 10.0, f"{ctx}.transition", errors)
        for rgb_key in ("ambient", "dir_color"):
            if rgb_key in st:
                check_rgb(st[rgb_key], f"{ctx}.{rgb_key}", errors)

    # [[sources]]
    sources = data.get("sources", [])
    if not isinstance(sources, list):
        errors.append(f"scenes/{fname}: [[sources]] must be an array of tables")
        sources = []
    if len(sources) > CAP_SOURCES:
        errors.append(f"scenes/{fname}: {len(sources)} sources exceeds engine cap {CAP_SOURCES}")
    source_names: set[str] = set()
    for idx, src in enumerate(sources):
        ctx = f"scenes/{fname} [[sources]][{idx}]"
        if not isinstance(src, dict):
            errors.append(f"{ctx}: expected table")
            continue
        sname = str(src.get("name", "")).strip()
        spreset = src.get("preset", src.get("template"))
        if spreset is not None:
            if light_template_ids and str(spreset).lower() not in light_template_ids:
                errors.append(f"{ctx}.preset: {spreset!r} not found in light_presets.toml")
        if not sname and spreset is None:
            errors.append(f"{ctx}: missing 'name'")
        elif sname:
            if sname.lower() in source_names:
                errors.append(f"{ctx}: duplicate source name {sname!r}")
            source_names.add(sname.lower())
        shape = src.get("type", src.get("shape"))
        if shape is not None and str(shape).lower() not in VALID_LIGHT_SHAPES:
            errors.append(f"{ctx}.type: invalid shape {shape!r}")
        for rgb_key in ("color", "core_color"):
            if rgb_key in src:
                check_rgb(src[rgb_key], f"{ctx}.{rgb_key}", errors)
        for num_key, (lo, hi) in (
            ("radius", (4.0, 320.0)),
            ("inner_radius", (0.0, 120.0)),
            ("intensity", (0.0, 4.0)),
            ("falloff", (0.4, 4.0)),
            ("flicker_amt", (0.0, 2.5)),
            ("core_intensity", (0.0, 3.0)),
            ("angle", (-720.0, 720.0)),
            ("cone", (5.0, 88.0)),
            ("width", (0.0, 160.0)),
            ("shaft", (0.0, 1.0)),
            ("shaft_contrast", (0.0, 1.0)),
            ("shaft_streaks", (2.0, 10.0)),
            ("shaft_blur", (0.0, 1.0)),
            ("shaft_gobo", (0.0, 1.0)),
            ("shaft_scale", (0.25, 4.0)),
            ("shaft_uv_scale", (0.25, 4.0)),
            ("shaft_offset", (0.0, 1.0)),
            ("shaft_uv_offset", (0.0, 1.0)),
            ("gobo_start", (0.0, 0.98)),
            ("gobo_end", (0.02, 1.0)),
            ("gobo_width", (0.25, 4.0)),
            ("gobo_angle", (-90.0, 90.0)),
            ("gobo_offset_x", (-128.0, 128.0)),
            ("particle_rate", (0.0, 20.0)),
            ("particle_alpha", (0.0, 1.0)),
            ("particle_swirl", (0.0, 2.5)),
            ("particle_pulse", (0.0, 1.0)),
        ):
            if num_key in src:
                check_num(src[num_key], lo, hi, f"{ctx}.{num_key}", errors)
        for sp_key in ("shaft_profile", "shaft_secondary"):
            if sp_key in src and str(src[sp_key]).strip() != "":
                if str(src[sp_key]).lower() not in shaft_profile_ids:
                    errors.append(f"{ctx}.{sp_key}: unknown profile {src[sp_key]!r}")
        if "gobo_profile" in src and str(src["gobo_profile"]).strip() != "":
            if str(src["gobo_profile"]).lower() not in gobo_ids:
                errors.append(f"{ctx}.gobo_profile: unknown gobo {src['gobo_profile']!r}")
        if "gobo_capture_source" in src:
            gs = str(src["gobo_capture_source"]).lower()
            if gs not in ("none", "off", "bg", "bg1", "bg2", "bg3", "sprites", "sprite", "bg+sprites", "bg_sprites"):
                errors.append(f"{ctx}.gobo_capture_source: invalid value {src['gobo_capture_source']!r}")
        if "gobo_capture_rect" in src:
            r = src["gobo_capture_rect"]
            if (
                not isinstance(r, list) or len(r) != 4
                or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in r)
                or r[2] <= 0 or r[3] <= 0
            ):
                errors.append(f"{ctx}.gobo_capture_rect: expected [x, y, w, h] with w, h > 0")
        if "gobo_capture_threshold" in src:
            check_num(src["gobo_capture_threshold"], 0.0, 0.9, f"{ctx}.gobo_capture_threshold", errors)
        if "shaft_motion" in src and str(src["shaft_motion"]).lower() not in VALID_SHAFT_MOTIONS:
            errors.append(f"{ctx}.shaft_motion: invalid value {src['shaft_motion']!r}")
        if "shaft_mirror" in src and not isinstance(src["shaft_mirror"], bool):
            errors.append(f"{ctx}.shaft_mirror: expected boolean")
        if "particles" in src:
            pk = str(src["particles"]).lower()
            if pk not in ("", "none", "off") and pk not in VALID_PARTICLE_KINDS:
                errors.append(f"{ctx}.particles: unknown kind {pk!r}")

    # [[lights]]
    lights = data.get("lights", [])
    if not isinstance(lights, list):
        errors.append(f"scenes/{fname}: [[lights]] must be an array of tables")
        lights = []
    if len(lights) > CAP_LIGHTS:
        errors.append(f"scenes/{fname}: {len(lights)} lights exceeds engine cap {CAP_LIGHTS}")
    shadow_lights = 0
    for idx, pl in enumerate(lights):
        ctx = f"scenes/{fname} [[lights]][{idx}]"
        if not isinstance(pl, dict):
            errors.append(f"{ctx}: expected table")
            continue
        ref = str(pl.get("source", "")).strip()
        if not ref:
            errors.append(f"{ctx}: missing 'source'")
        elif ref.lower() not in source_names:
            errors.append(f"{ctx}.source: {ref!r} not defined in [[sources]]")
        if pl.get("casts_shadows", True):
            shadow_lights += 1
        if "angle" in pl:
            check_num(pl["angle"], -720.0, 720.0, f"{ctx}.angle", errors)
        if "shaft_mirror" in pl and not isinstance(pl["shaft_mirror"], bool):
            errors.append(f"{ctx}.shaft_mirror: expected boolean")
        for s_key in ("shaft_offset", "shaft_uv_offset"):
            if s_key in pl:
                check_num(pl[s_key], 0.0, 1.0, f"{ctx}.{s_key}", errors)
        if "gobo_angle" in pl:
            check_num(pl["gobo_angle"], -90.0, 90.0, f"{ctx}.gobo_angle", errors)
        if "gobo_offset_x" in pl:
            check_num(pl["gobo_offset_x"], -128.0, 128.0, f"{ctx}.gobo_offset_x", errors)
        if "gobo_capture_rect" in pl:
            r = pl["gobo_capture_rect"]
            if (
                not isinstance(r, list) or len(r) != 4
                or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in r)
                or r[2] <= 0 or r[3] <= 0
            ):
                errors.append(f"{ctx}.gobo_capture_rect: expected [x, y, w, h] with w, h > 0")
        validate_only_when(pl.get("only_when"), state_ids, ctx, errors)

    # [[tile_lights]]
    tile_lights = data.get("tile_lights", [])
    if not isinstance(tile_lights, list):
        errors.append(f"scenes/{fname}: [[tile_lights]] must be an array of tables")
        tile_lights = []
    if len(tile_lights) > CAP_TILE_RULES:
        errors.append(
            f"scenes/{fname}: {len(tile_lights)} tile_lights exceeds engine cap {CAP_TILE_RULES}"
        )
    for idx, tr in enumerate(tile_lights):
        ctx = f"scenes/{fname} [[tile_lights]][{idx}]"
        if not isinstance(tr, dict):
            errors.append(f"{ctx}: expected table")
            continue
        ref = str(tr.get("source", "")).strip()
        if not ref:
            errors.append(f"{ctx}: missing 'source'")
        elif ref.lower() not in source_names:
            errors.append(f"{ctx}.source: {ref!r} not defined in [[sources]]")
        if "layer" in tr:
            check_num(tr["layer"], 1, 3, f"{ctx}.layer", errors)
        if "tile" in tr:
            check_num(tr["tile"], 0, 0x3FF, f"{ctx}.tile", errors)
        if tr.get("casts_shadows", True):
            shadow_lights += 1
        validate_only_when(tr.get("only_when"), state_ids, ctx, errors)

    # [[blockers]]
    blockers = data.get("blockers", [])
    if not isinstance(blockers, list):
        errors.append(f"scenes/{fname}: [[blockers]] must be an array of tables")
        blockers = []
    if len(blockers) > CAP_BLOCKERS:
        errors.append(f"scenes/{fname}: {len(blockers)} blockers exceeds engine cap {CAP_BLOCKERS}")
    for idx, bl in enumerate(blockers):
        ctx = f"scenes/{fname} [[blockers]][{idx}]"
        if not isinstance(bl, dict):
            errors.append(f"{ctx}: expected table")
            continue
        for num_key, (lo, hi) in (
            ("x0", (-512.0, 4096.0)),
            ("y0", (-512.0, 4096.0)),
            ("x1", (-512.0, 4096.0)),
            ("y1", (-512.0, 4096.0)),
            ("opacity", (0.0, 1.0)),
            ("softness", (0.5, 32.0)),
        ):
            if num_key in bl:
                check_num(bl[num_key], lo, hi, f"{ctx}.{num_key}", errors)
        validate_only_when(bl.get("only_when"), state_ids, ctx, errors)

    # [[prop_shadows]]
    props = data.get("prop_shadows", [])
    if not isinstance(props, list):
        errors.append(f"scenes/{fname}: [[prop_shadows]] must be an array of tables")
        props = []
    if len(props) > CAP_PROP_SHADOWS:
        errors.append(
            f"scenes/{fname}: {len(props)} prop_shadows exceeds engine cap {CAP_PROP_SHADOWS}"
        )
    for idx, ps in enumerate(props):
        ctx = f"scenes/{fname} [[prop_shadows]][{idx}]"
        if isinstance(ps, dict):
            validate_only_when(ps.get("only_when"), state_ids, ctx, errors)

    # [[particles]]
    emitters = data.get("particles", [])
    if not isinstance(emitters, list):
        errors.append(f"scenes/{fname}: [[particles]] must be an array of tables")
        emitters = []
    if len(emitters) > CAP_EMITTERS:
        errors.append(f"scenes/{fname}: {len(emitters)} particles exceeds engine cap {CAP_EMITTERS}")
    total_rate = 0.0
    for idx, em in enumerate(emitters):
        ctx = f"scenes/{fname} [[particles]][{idx}]"
        if not isinstance(em, dict):
            errors.append(f"{ctx}: expected table")
            continue
        kind = str(em.get("kind", em.get("type", ""))).lower()
        if not kind or kind not in VALID_PARTICLE_KINDS:
            errors.append(f"{ctx}.kind: invalid particle kind {kind!r}")
        if "z_layer" in em and str(em["z_layer"]).lower() not in VALID_Z_LAYERS:
            errors.append(f"{ctx}.z_layer: invalid z_layer {em['z_layer']!r}")
        if "color" in em:
            check_rgb(em["color"], f"{ctx}.color", errors)
        if "rate" in em:
            check_num(em["rate"], 0.05, 40.0, f"{ctx}.rate", errors)
            if isinstance(em["rate"], (int, float)):
                total_rate += float(em["rate"])
        validate_only_when(em.get("only_when"), state_ids, ctx, errors)

    # Non-blocking mobile/PowerVR performance warnings
    total_lights = len(lights) + len(tile_lights)
    if shadow_lights > WARN_SHADOW_LIGHTS:
        warnings.append(
            f"scenes/{fname}: {shadow_lights} shadow-casting lights/rules "
            f"(mobile/PowerVR soft budget <= {WARN_SHADOW_LIGHTS}; consider casts_shadows = false on fill lights)"
        )
    if total_lights > WARN_TOTAL_LIGHTS:
        warnings.append(
            f"scenes/{fname}: {total_lights} total lights/tile rules "
            f"(mobile/PowerVR soft budget <= {WARN_TOTAL_LIGHTS})"
        )
    if len(emitters) > WARN_EMITTERS:
        warnings.append(
            f"scenes/{fname}: {len(emitters)} particle emitters "
            f"(mobile/PowerVR soft budget <= {WARN_EMITTERS})"
        )
    if total_rate > WARN_PARTICLE_RATE:
        warnings.append(
            f"scenes/{fname}: combined particle spawn rate {total_rate:.1f}/s "
            f"(mobile/PowerVR soft budget <= {WARN_PARTICLE_RATE:.0f}/s)"
        )

    metrics.update({
        "place": place_id,
        "states": len(states),
        "sources": len(sources),
        "lights": len(lights),
        "tile_lights": len(tile_lights),
        "shadow_lights": shadow_lights,
        "prop_shadows": len(props),
        "emitters": len(emitters),
        "particle_rate": round(total_rate, 1),
    })
    return place_id, metrics


def validate_catalog(
    catalog_path: Path,
    scene_files_by_id: dict[str, Path],
    errors: list[str],
    warnings: list[str],
) -> None:
    if not catalog_path.is_file():
        return
    data = load_toml(catalog_path, errors)
    if data is None:
        return
    entries = data.get("scenes", [])
    if not isinstance(entries, list):
        errors.append("catalog.toml: expected [[scenes]] array of tables")
        return

    seen_ids: set[str] = set()
    catalog_status: dict[str, str] = {}
    for idx, entry in enumerate(entries):
        ctx = f"catalog.toml [[scenes]][{idx}]"
        if not isinstance(entry, dict):
            errors.append(f"{ctx}: expected table")
            continue
        pid = str(entry.get("id", "")).strip()
        if not PLACE_ID_RE.match(pid):
            errors.append(f"{ctx}.id: {pid!r} must match 0xNNN (uppercase hex)")
            continue
        if pid in seen_ids:
            errors.append(f"{ctx}.id: duplicate entry for {pid}")
            continue
        seen_ids.add(pid)
        status = str(entry.get("status", "")).strip()
        if status not in VALID_CATALOG_STATUS:
            errors.append(f"{ctx} ({pid}).status: invalid status {status!r}")
        catalog_status[pid] = status
        era = str(entry.get("era", "")).strip()
        if era not in VALID_CATALOG_ERAS:
            errors.append(f"{ctx} ({pid}).era: invalid era {era!r}")
        prio = str(entry.get("priority", "")).strip()
        if prio not in VALID_CATALOG_PRIORITY:
            errors.append(f"{ctx} ({pid}).priority: invalid priority {prio!r}")
        if not str(entry.get("name", "")).strip():
            errors.append(f"{ctx} ({pid}).name: missing scene name")

    # Cross-check catalog status against scenes/*.toml files on disk
    for pid, fpath in sorted(scene_files_by_id.items()):
        st = catalog_status.get(pid)
        if st is None:
            errors.append(f"catalog.toml: missing entry for authored scene {pid} (scenes/{fpath.name})")
        elif st not in ACTIVE_CATALOG_STATUS:
            errors.append(
                f"catalog.toml: scene {pid} (scenes/{fpath.name}) exists on disk "
                f"but catalog status is {st!r} (expected one of {sorted(ACTIVE_CATALOG_STATUS)})"
            )

    for pid, st in sorted(catalog_status.items()):
        if st in ACTIVE_CATALOG_STATUS and pid not in scene_files_by_id:
            errors.append(
                f"catalog.toml: scene {pid} is marked {st!r} but no scenes/{pid}_*.toml file exists"
            )


def main() -> int:
    ap = argparse.ArgumentParser(description="Validate Project Luminaire lighting TOMLs and commit scope.")
    ap.add_argument("--staged", action="store_true", help="Check staged git changes (pre-commit hook)")
    ap.add_argument("--git-range", help="Check git diff range, e.g. origin/main..HEAD (CI)")
    ap.add_argument("--all", action="store_true", help="Validate all lighting TOMLs and catalog.toml")
    ap.add_argument("--json", action="store_true", help="Emit compact JSON summary")
    args = ap.parse_args()

    root = repo_root()
    lighting_dir = root / "native/ct/lighting"
    scenes_dir = lighting_dir / "scenes"

    errors: list[str] = []
    warnings: list[str] = []
    scene_metrics: list[dict[str, Any]] = []

    changed: list[str] = []
    if args.staged or args.git_range:
        try:
            changed = git_changed_files(root, args.staged, args.git_range)
        except RuntimeError as exc:
            errors.append(str(exc))

    lighting_changed = [p for p in changed if is_lighting_toml(p)]
    code_changed = [p for p in changed if is_code_path(p)]

    # 1. Enforce strict TOML vs code separation
    if lighting_changed and code_changed:
        if os.environ.get("LUMINAIRE_ALLOW_MIXED") == "1":
            warnings.append(
                "mixed lighting TOML + code change allowed via LUMINAIRE_ALLOW_MIXED=1"
            )
        else:
            errors.append(
                "mixed lighting TOML and code changes are not allowed in the same commit/PR.\n"
                f"  Lighting TOMLs ({len(lighting_changed)}): {', '.join(lighting_changed[:6])}\n"
                f"  Code files ({len(code_changed)}): {', '.join(code_changed[:6])}\n"
                "  Split into separate lighting-only and code-only commits/PRs "
                "(or set LUMINAIRE_ALLOW_MIXED=1 only for a coordinated schema migration)."
            )

    # 2. Validate lighting TOMLs when --all is set or any lighting TOML changed
    should_validate_tomls = args.all or bool(lighting_changed)
    if should_validate_tomls and lighting_dir.is_dir():
        preset_ids = validate_presets(lighting_dir / "presets.toml", errors)
        shaft_profile_ids, gobo_ids = validate_shaft_profiles(lighting_dir / "shaft_profiles.toml", errors)
        light_template_ids = validate_light_presets(
            lighting_dir / "light_presets.toml", shaft_profile_ids, gobo_ids, errors
        )
        validate_global(lighting_dir / "global.toml", preset_ids, errors)

        scene_files_by_id: dict[str, Path] = {}
        if scenes_dir.is_dir():
            for sp in sorted(scenes_dir.glob("*.toml")):
                pid, metrics = validate_scene_file(
                    sp, preset_ids, light_template_ids, shaft_profile_ids, gobo_ids, errors, warnings
                )
                scene_metrics.append(metrics)
                if pid is not None:
                    if pid in scene_files_by_id:
                        errors.append(
                            f"scenes/{sp.name}: duplicate place ID {pid} "
                            f"(already claimed by scenes/{scene_files_by_id[pid].name})"
                        )
                    else:
                        scene_files_by_id[pid] = sp

        validate_catalog(lighting_dir / "catalog.toml", scene_files_by_id, errors, warnings)

    ok = len(errors) == 0
    if args.json:
        print(json.dumps({
            "ok": ok,
            "lighting_changed": lighting_changed,
            "code_changed": code_changed,
            "errors": errors,
            "warnings": warnings,
            "scenes_checked": len(scene_metrics),
        }))
    else:
        for w in warnings:
            print(f"lighting-check WARNING: {w}", file=sys.stderr)
        for e in errors:
            print(f"lighting-check ERROR: {e}", file=sys.stderr)
        if ok and should_validate_tomls:
            print(
                f"lighting-check: OK ({len(scene_metrics)} scenes validated, "
                f"{len(warnings)} perf/style warning(s))"
            )
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
