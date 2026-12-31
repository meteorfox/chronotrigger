#!/usr/bin/env python3
"""Deterministic battle lighting & VFX clip/screenshot generator for ct_sandbox.

Runs headless ct_sandbox sessions with scripted inputs to deterministically
reproduce 60 FPS nearest-neighbor showcase MP4s and 3x hero PNG screenshots
for docs/ct/native/lighting/.

Examples:
    # List registered clips
    python3 native/ct/sandbox/capture_clips.py --list

    # Regenerate all doc clips + hero PNGs
    python3 native/ct/sandbox/capture_clips.py --all

    # Regenerate specific clips only
    python3 native/ct/sandbox/capture_clips.py --only fire-residue fire-snow

    # Generate a 6-frame candidate sheet around hero_frame to pick a new hero shot
    python3 native/ct/sandbox/capture_clips.py --only fire-snow --hero-sheet

    # Verify frame-level determinism (runs twice and checks exact pixel hash)
    python3 native/ct/sandbox/capture_clips.py --only fire-snow --png-only --verify-determinism
"""

import argparse
import concurrent.futures
import dataclasses
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Dict, List, Optional, Tuple

try:
    from PIL import Image, ImageDraw
except ImportError:
    sys.exit("error: Pillow (PIL) is required: pip install pillow")


REPO_ROOT = Path(__file__).resolve().parents[3]
DEFAULT_BIN = REPO_ROOT / "native/ct/build/linux/ct_sandbox"
DEFAULT_OUT = REPO_ROOT / "docs/ct/native/lighting"

# Key codes recognized by nativeshvc --input
KEY_DOWN = "28"
KEY_CONFIRM = "58"  # 'X'


@dataclasses.dataclass(frozen=True)
class ClipSpec:
    """Declarative specification for one deterministic battle showcase clip."""
    name: str
    out_stem: str
    stage: str
    party: str
    enemy: str
    enemy_count: int
    tech_slot: int          # 0-based index in the opening character's Tech list
    updates: int            # Total headless 60 Hz updates to run
    clip_start: int         # First frame index included in MP4
    clip_end: int           # Exclusive last frame index included in MP4
    hero_frame: int         # Exact frame index exported as crisp 3x PNG
    description: str
    start_input: int = 140  # Frame when menu navigation begins
    extra_env: Tuple[Tuple[str, str], ...] = ()


# Registry of deterministic battle showcase clips.
# Note: in ct_sandbox, party slot 1 (middle character) opens its command menu first.
CLIPS: Dict[str, ClipSpec] = {
    "ice-residue": ClipSpec(
        name="ice-residue",
        out_stem="battle-ice-residue",
        stage="0x111",
        party="lucca,marle,robo",   # Marle opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=5,                # Ice 2
        updates=720,
        clip_start=360,
        clip_end=710,
        hero_frame=620,
        description="Marle casting Ice 2 on Hunting Range (0x111): frost, micro-shake, 2.5D shatter",
    ),
    "fire-residue": ClipSpec(
        name="fire-residue",
        out_stem="battle-fire-residue",
        stage="0x111",
        party="marle,lucca,robo",   # Lucca opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=5,                # Fire 2
        updates=835,
        clip_start=430,
        clip_end=825,
        hero_frame=665,
        description="Lucca casting Fire 2 on Hunting Range (0x111): uneven grass burn, smoke, embers",
    ),
    "fire-snow": ClipSpec(
        name="fire-snow",
        out_stem="battle-fire-snow",
        stage="0x1A8",
        party="marle,lucca,robo",   # Lucca opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=5,                # Fire 2
        updates=835,
        clip_start=430,
        clip_end=825,
        hero_frame=662,
        description="Lucca casting Fire 2 on open snowfield (0x1A8): blotchy meltwater pools and steam",
    ),
    "lightning-grass": ClipSpec(
        name="lightning-grass",
        out_stem="battle-lightning-grass",
        stage="0x111",
        party="marle,crono,lucca",  # Crono opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=4,                # Lightning 2
        updates=735,
        clip_start=425,
        clip_end=730,
        hero_frame=623,
        description="Crono casting Lightning 2 on Hunting Range (0x111): branching forks, shock shake, sparks, nitrogen motes",
    ),
    "lightning-metal": ClipSpec(
        name="lightning-metal",
        out_stem="battle-lightning-metal",
        stage="0x07E",
        party="marle,crono,lucca",  # Crono opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=4,                # Lightning 2
        updates=735,
        clip_start=425,
        clip_end=730,
        hero_frame=613,
        description="Crono casting Lightning 2 on Factory Metal (0x07E): conductive enemy chains, wide branching forks, afterglow",
    ),
    "lightning-dirt": ClipSpec(
        name="lightning-dirt",
        out_stem="battle-lightning-dirt",
        stage="0x117",
        party="marle,crono,lucca",  # Crono opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=4,                # Lightning 2
        updates=735,
        clip_start=425,
        clip_end=730,
        hero_frame=623,
        description="Crono casting Lightning 2 on Ioka Dirt (0x117): grounding forks, Lichtenberg roots, sparks, nitrogen motes",
    ),
    "water-grass": ClipSpec(
        name="water-grass",
        out_stem="battle-water-grass",
        stage="0x111",
        party="marle,frog,crono",   # Frog opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=5,                # Water 2
        updates=835,
        clip_start=446,
        clip_end=816,
        hero_frame=665,
        description="Frog casting Water 2 on Hunting Range (0x111): splash droplets, scatter puddles, damp grass soak, wet sheen",
    ),
    "water-metal": ClipSpec(
        name="water-metal",
        out_stem="battle-water-metal",
        stage="0x07E",
        party="marle,frog,crono",   # Frog opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=5,                # Water 2
        updates=835,
        clip_start=440,
        clip_end=810,
        hero_frame=659,
        description="Frog casting Water 2 on Factory Metal (0x07E): glossy non-porous puddles, crisp specular sheen, splash droplets",
    ),
    "water-dirt": ClipSpec(
        name="water-dirt",
        out_stem="battle-water-dirt",
        stage="0x117",
        party="marle,frog,crono",   # Frog opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=5,                # Water 2
        updates=835,
        clip_start=446,
        clip_end=816,
        hero_frame=665,
        description="Frog casting Water 2 on Ioka Dirt (0x117): absorbing scatter puddles, darkening wet mud soak, splash droplets",
    ),
    "shadow-grass": ClipSpec(
        name="shadow-grass",
        out_stem="battle-shadow-grass",
        stage="0x111",
        party="marle,magus,crono",  # Magus opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=7,                # Dark Matter
        updates=975,
        clip_start=455,
        clip_end=940,
        hero_frame=822,
        description="Magus casting Dark Matter on Hunting Range (0x111): umbral void stain splitting into 3 staggered drains, rising dark wisps, gravity motes",
    ),
    "shadow-sanctum": ClipSpec(
        name="shadow-sanctum",
        out_stem="battle-shadow-sanctum",
        stage="0x0AC",
        party="marle,magus,crono",  # Magus opens menu first
        enemy="truce_squad",
        enemy_count=3,
        tech_slot=7,                # Dark Matter
        updates=975,
        clip_start=455,
        clip_end=940,
        hero_frame=822,
        description="Magus casting Dark Matter in Magus's Inner Sanctum (0x0AC): etched stone fissures, multi-drain void collapse, amethyst glints, rising miasma",
    ),
}


def build_tech_input_script(tech_slot: int, start_frame: int = 140) -> str:
    """Build a deterministic nativeshvc --input script that picks Tech[tech_slot]."""
    lines: List[str] = []
    t = start_frame

    def press(key_hex: str, hold: int = 4, gap: int = 12) -> None:
        nonlocal t
        lines.append(f"{t} key={key_hex}")
        lines.append(f"{t + hold}")
        t += gap

    # Down -> Tech, X -> open Tech list
    press(KEY_DOWN, hold=4, gap=12)
    press(KEY_CONFIRM, hold=4, gap=12)

    # Scroll down to the target Tech slot
    for _ in range(tech_slot):
        press(KEY_DOWN, hold=4, gap=10)

    # Select tech and confirm target(s)
    t += 2
    press(KEY_CONFIRM, hold=4, gap=12)
    press(KEY_CONFIRM, hold=4, gap=12)
    return "\n".join(lines) + "\n"


def detect_encoder(preferred: str) -> str:
    """Pick an available MP4 encoder (gstreamer or ffmpeg)."""
    if preferred != "auto":
        return preferred
    if shutil.which("gst-launch-1.0"):
        return "gstreamer"
    if shutil.which("ffmpeg"):
        return "ffmpeg"
    sys.exit("error: neither gst-launch-1.0 nor ffmpeg found in PATH")


def run_sandbox_capture(spec: ClipSpec, ct_bin: Path, shot_dir: Path) -> None:
    """Execute ct_sandbox headless and dump raw PPM frames to shot_dir."""
    shot_dir.mkdir(parents=True, exist_ok=True)
    input_path = shot_dir / "input.txt"
    input_path.write_text(build_tech_input_script(spec.tech_slot, spec.start_input), encoding="utf-8")

    env = os.environ.copy()
    env.update({
        "CT_SANDBOX_AUTOSTART": "1",
        "CT_SANDBOX_STAGE": spec.stage,
        "CT_SANDBOX_PARTY": spec.party,
        "CT_SANDBOX_ENEMY": spec.enemy,
        "CT_SANDBOX_COUNT": str(spec.enemy_count),
        "CT_SANDBOX_GOD": "1",
        "CT_SANDBOX_PASSIVE": "1",
        "CT_SANDBOX_BIGHP": "1",
        "CT_SANDBOX_FASTATB": "1",
    })
    for k, v in spec.extra_env:
        env[k] = v

    cmd = [
        str(ct_bin),
        "--headless",
        "--updates", str(spec.updates),
        "--input", str(input_path),
        "--shots", str(shot_dir),
    ]
    res = subprocess.run(cmd, cwd=str(REPO_ROOT), env=env, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"ct_sandbox failed for {spec.name} (rc={res.returncode}):\n{res.stderr}")


def scale_image(ppm_path: Path, scale: int) -> Image.Image:
    """Load a 256x224 PPM frame and integer-upscale with nearest-neighbor filtering."""
    with Image.open(ppm_path) as im:
        if scale <= 1:
            return im.copy()
        return im.resize((im.width * scale, im.height * scale), Image.NEAREST)


def encode_mp4(shot_dir: Path, start_f: int, end_f: int, scale: int, fps: int,
               out_mp4: Path, encoder: str, work_dir: Path) -> None:
    """Encode frame slice [start_f, end_f) to a crisp H.264 MP4."""
    png_dir = work_dir / "pngs"
    png_dir.mkdir(parents=True, exist_ok=True)
    for idx, f in enumerate(range(start_f, end_f)):
        ppm = shot_dir / f"{f:06d}.ppm"
        if not ppm.exists():
            raise FileNotFoundError(f"Missing frame {ppm}")
        scale_image(ppm, scale).save(png_dir / f"{idx:04d}.png")

    out_mp4.parent.mkdir(parents=True, exist_ok=True)
    if encoder == "gstreamer":
        cmd = [
            "gst-launch-1.0", "-q",
            "multifilesrc", f"location={png_dir}/%04d.png",
            f"caps=image/png,framerate={fps}/1",
            "!", "pngdec",
            "!", "videoconvert",
            "!", "video/x-raw,format=I420",
            "!", "x264enc", "tune=zerolatency", "speed-preset=fast", "bitrate=4500",
            "!", "mp4mux",
            "!", "filesink", f"location={out_mp4}",
        ]
    elif encoder == "ffmpeg":
        cmd = [
            "ffmpeg", "-y", "-loglevel", "error",
            "-framerate", str(fps),
            "-i", str(png_dir / "%04d.png"),
            "-c:v", "libx264", "-preset", "fast", "-crf", "18",
            "-pix_fmt", "yuv420p", "-movflags", "+faststart",
            str(out_mp4),
        ]
    else:
        raise ValueError(f"Unknown encoder: {encoder}")

    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"{encoder} failed for {out_mp4}:\n{res.stderr}")


def write_hero_sheet(shot_dir: Path, center_frame: int, out_path: Path) -> None:
    """Write a 2x3 contact sheet around center_frame to inspect hero shot candidates."""
    offsets = [-20, -10, 0, 10, 20, 30]
    w, h = 512, 448
    sheet = Image.new("RGB", (w * 3, h * 2), (16, 18, 22))
    draw = ImageDraw.Draw(sheet)
    for i, off in enumerate(offsets):
        f = max(0, center_frame + off)
        ppm = shot_dir / f"{f:06d}.ppm"
        if not ppm.exists():
            continue
        im = scale_image(ppm, 2)
        x, y = (i % 3) * w, (i // 3) * h
        sheet.paste(im, (x, y))
        draw.rectangle([x + 6, y + 6, x + 84, y + 26], fill=(12, 14, 20))
        draw.text((x + 12, y + 10), f"f={f}", fill=(255, 240, 120))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def process_clip(spec: ClipSpec, ct_bin: Path, out_dir: Path, scale: int, fps: int,
                 encoder: str, png_only: bool, hero_sheet: bool,
                 verify_determinism: bool) -> str:
    """Capture and export one registered clip cleanly inside a temporary workspace."""
    with tempfile.TemporaryDirectory(prefix=f"ct_clip_{spec.name}_") as td:
        tmp = Path(td)
        shot_dir = tmp / "shots"
        run_sandbox_capture(spec, ct_bin, shot_dir)

        hero_ppm = shot_dir / f"{spec.hero_frame:06d}.ppm"
        if not hero_ppm.exists():
            raise FileNotFoundError(f"Hero frame missing: {hero_ppm}")

        if verify_determinism:
            shot_dir2 = tmp / "shots_verify"
            run_sandbox_capture(spec, ct_bin, shot_dir2)
            h1 = sha256_file(hero_ppm)
            h2 = sha256_file(shot_dir2 / f"{spec.hero_frame:06d}.ppm")
            if h1 != h2:
                raise RuntimeError(f"Determinism check FAILED for {spec.name}: {h1} != {h2}")

        out_dir.mkdir(parents=True, exist_ok=True)
        out_png = out_dir / f"{spec.out_stem}.png"
        scale_image(hero_ppm, scale).save(out_png)

        notes = [f"{out_png.name} ({out_png.stat().st_size // 1024} KB)"]

        if hero_sheet:
            sheet_path = out_dir / f"{spec.out_stem}_hero_candidates.png"
            write_hero_sheet(shot_dir, spec.hero_frame, sheet_path)
            notes.append(f"{sheet_path.name}")

        if not png_only:
            out_mp4 = out_dir / f"{spec.out_stem}.mp4"
            encode_mp4(shot_dir, spec.clip_start, spec.clip_end, scale, fps,
                       out_mp4, encoder, tmp / "enc")
            notes.append(f"{out_mp4.name} ({out_mp4.stat().st_size // 1024} KB)")

        if verify_determinism:
            notes.append("determinism=OK")

        return f"[{spec.name}] " + ", ".join(notes)


def parse_args(argv: Optional[List[str]] = None) -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description="Deterministically capture battle showcase clips and screenshots via ct_sandbox."
    )
    sel = p.add_mutually_exclusive_group()
    sel.add_argument("--list", action="store_true", help="List available clips and exit.")
    sel.add_argument("--all", action="store_true", help="Capture all registered clips.")
    sel.add_argument("--only", nargs="+", metavar="CLIP", help="Capture specific clip name(s).")

    p.add_argument("--bin", type=Path, default=DEFAULT_BIN,
                   help=f"Path to ct_sandbox binary (default: {DEFAULT_BIN}).")
    p.add_argument("--out-dir", type=Path, default=DEFAULT_OUT,
                   help=f"Output directory for MP4/PNG files (default: {DEFAULT_OUT}).")
    p.add_argument("--scale", type=int, default=3,
                   help="Nearest-neighbor integer scale factor (default: 3 -> 768x672).")
    p.add_argument("--fps", type=int, default=60, help="Output video framerate (default: 60).")
    p.add_argument("--encoder", choices=("auto", "gstreamer", "ffmpeg"), default="auto",
                   help="MP4 encoder backend (default: auto).")
    p.add_argument("--png-only", action="store_true",
                   help="Skip MP4 encoding and export hero PNGs only.")
    p.add_argument("--hero-sheet", action="store_true",
                   help="Also emit a 6-frame candidate sheet around hero_frame.")
    p.add_argument("--verify-determinism", action="store_true",
                   help="Run each capture twice and assert byte-identical hero PPM frames.")
    p.add_argument("--jobs", type=int, default=2,
                   help="Parallel clip workers (default: 2).")
    return p.parse_args(argv)


def main(argv: Optional[List[str]] = None) -> int:
    args = parse_args(argv)

    if args.list or (not args.all and not args.only):
        print("Registered battle showcase clips:")
        for spec in CLIPS.values():
            print(f"  {spec.name:<15} -> {spec.out_stem}.{{mp4,png}}  ({spec.description})")
        if not args.list:
            print("\nPass --all or --only <clip...> to generate.")
        return 0

    if not args.bin.exists():
        sys.exit(f"error: ct_sandbox binary not found at {args.bin}\n"
                 f"Build it first with: cmake --build native/ct/build/linux --target ct_sandbox")

    if args.all:
        selected = list(CLIPS.values())
    else:
        unknown = [n for n in args.only if n not in CLIPS]
        if unknown:
            sys.exit(f"error: unknown clip(s): {', '.join(unknown)}. Use --list to see valid names.")
        selected = [CLIPS[n] for n in args.only]

    encoder = "none" if args.png_only else detect_encoder(args.encoder)
    workers = max(1, min(args.jobs, len(selected)))

    if workers == 1:
        for spec in selected:
            print(process_clip(spec, args.bin, args.out_dir, args.scale, args.fps,
                               encoder, args.png_only, args.hero_sheet,
                               args.verify_determinism), flush=True)
    else:
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
            futs = [
                ex.submit(process_clip, spec, args.bin, args.out_dir, args.scale, args.fps,
                          encoder, args.png_only, args.hero_sheet, args.verify_determinism)
                for spec in selected
            ]
            for fut in concurrent.futures.as_completed(futs):
                print(fut.result(), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
