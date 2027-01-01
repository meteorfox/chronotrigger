#!/usr/bin/env python3
"""Generate an SVG and Shields.io JSON progress badge from native/ct/lighting/catalog.toml."""

from __future__ import annotations

import argparse
import html
import json
import sys
import tomllib
from pathlib import Path
from typing import Any


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def load_stats(catalog_path: Path) -> dict[str, Any]:
    with catalog_path.open("rb") as f:
        data = tomllib.load(f)

    scenes = data.get("scenes", [])
    sequences = data.get("sequences", [])

    counts: dict[str, int] = {
        "verified": 0,
        "review": 0,
        "wip": 0,
        "baseline": 0,
        "unstarted": 0,
        "skip": 0,
    }
    for scene in scenes:
        st = str(scene.get("status", "unstarted"))
        counts[st] = counts.get(st, 0) + 1

    playable_total = len(scenes) - counts["skip"]
    seq_verified = sum(1 for s in sequences if s.get("status") == "verified")

    return {
        "total_places": len(scenes),
        "playable_total": playable_total,
        "verified": counts["verified"],
        "review": counts["review"],
        "wip": counts["wip"],
        "baseline": counts["baseline"],
        "unstarted": counts["unstarted"],
        "skip": counts["skip"],
        "sequences_total": len(sequences),
        "sequences_verified": seq_verified,
    }


def badge_fields(stats: dict[str, Any]) -> tuple[str, str, str]:
    total = stats["playable_total"]
    ver = stats["verified"]
    rev = stats["review"]
    pct = (100.0 * ver / total) if total else 0.0

    label = "lighting"
    if ver > 0 and rev > 0:
        message = f"{ver}/{total} verified ({rev} review)"
    elif ver > 0:
        message = f"{ver}/{total} verified ({pct:.0f}%)"
    elif rev > 0:
        message = f"0/{total} verified ({rev} review)"
    else:
        message = f"0/{total} verified"

    if pct >= 80.0:
        color = "#2da44e"
    elif pct >= 35.0:
        color = "#1f6feb"
    elif ver > 0 or rev > 0:
        color = "#bf8700"
    else:
        color = "#6e7781"

    return label, message, color


def render_svg(label: str, message: str, color: str) -> str:
    lw = max(56, int(len(label) * 7.0 + 14))
    vw = max(96, int(len(message) * 6.5 + 16))
    tw = lw + vw
    lx = lw / 2.0
    vx = lw + vw / 2.0
    esc_label = html.escape(label)
    esc_msg = html.escape(message)

    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{tw}" height="20" '
        f'role="img" aria-label="{esc_label}: {esc_msg}">\n'
        f"  <title>{esc_label}: {esc_msg}</title>\n"
        f'  <linearGradient id="s" x2="0" y2="100%">\n'
        f'    <stop offset="0" stop-color="#bbb" stop-opacity=".1"/>\n'
        f'    <stop offset="1" stop-opacity=".1"/>\n'
        f"  </linearGradient>\n"
        f'  <clipPath id="r">\n'
        f'    <rect width="{tw}" height="20" rx="3" fill="#fff"/>\n'
        f"  </clipPath>\n"
        f'  <g clip-path="url(#r)">\n'
        f'    <rect width="{lw}" height="20" fill="#555"/>\n'
        f'    <rect x="{lw}" width="{vw}" height="20" fill="{color}"/>\n'
        f'    <rect width="{tw}" height="20" fill="url(#s)"/>\n'
        f"  </g>\n"
        f'  <g fill="#fff" text-anchor="middle" '
        f'font-family="Verdana,Geneva,DejaVu Sans,sans-serif" '
        f'text-rendering="geometricPrecision" font-size="11">\n'
        f'    <text x="{lx:.1f}" y="15" fill="#010101" fill-opacity=".3">{esc_label}</text>\n'
        f'    <text x="{lx:.1f}" y="14">{esc_label}</text>\n'
        f'    <text x="{vx:.1f}" y="15" fill="#010101" fill-opacity=".3">{esc_msg}</text>\n'
        f'    <text x="{vx:.1f}" y="14">{esc_msg}</text>\n'
        f"  </g>\n"
        f"</svg>\n"
    )


def render_shields_json(label: str, message: str, color: str) -> str:
    payload = {
        "schemaVersion": 1,
        "label": label,
        "message": message,
        "color": color.lstrip("#"),
    }
    return json.dumps(payload, indent=2) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Generate lighting progress SVG and Shields.io JSON badges from catalog.toml."
    )
    ap.add_argument(
        "--catalog",
        type=Path,
        default=repo_root() / "native/ct/lighting/catalog.toml",
        help="Path to catalog.toml (default: native/ct/lighting/catalog.toml)",
    )
    ap.add_argument("--svg", type=Path, help="Output path for SVG badge")
    ap.add_argument("--json", type=Path, help="Output path for Shields.io endpoint JSON")
    args = ap.parse_args()

    if not args.catalog.is_file():
        print(f"error: catalog not found at {args.catalog}", file=sys.stderr)
        return 2

    stats = load_stats(args.catalog)
    label, message, color = badge_fields(stats)

    if args.svg:
        args.svg.parent.mkdir(parents=True, exist_ok=True)
        args.svg.write_text(render_svg(label, message, color), encoding="utf-8")

    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(render_shields_json(label, message, color), encoding="utf-8")

    if not args.svg and not args.json:
        print(f"{label}: {message} ({color})")

    return 0


if __name__ == "__main__":
    sys.exit(main())
