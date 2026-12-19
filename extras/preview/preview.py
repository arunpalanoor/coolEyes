#!/usr/bin/env python3
"""Draw the eyes on a PC and save them as a gif.

    python extras/preview/preview.py

Compiles the library in src/ together with preview_host.cpp, runs it and turns
the frames into extras/preview/preview.gif (preview_<style>.gif for other styles). Uses g++ or clang++ if there is
one, otherwise Docker (which must be running; the first run downloads a small
Linux image with g++). Needs Pillow 10.1 or newer (pip install pillow).
"""
import argparse
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
BUILD = HERE / "build"
IMAGE = "cooleyes-preview"
FPS = 30


def run(cmd, **kwargs):
    code = subprocess.run([str(c) for c in cmd], **kwargs).returncode
    if code:
        sys.exit(f"failed (exit code {code}): {' '.join(map(str, cmd))}")


def compile_and_run(style, w, h):
    sources = sorted(p.relative_to(ROOT).as_posix() for p in (ROOT / "src").rglob("*.cpp"))
    out = "extras/preview/build"
    flags = ["-std=c++11", "-O2", "-Wall", "-Wextra", "-Wdouble-promotion", "-Isrc",
             *sources, "extras/preview/preview_host.cpp", "-o"]
    args = [f"{out}/frames.raw", f"{out}/labels.txt", style, str(w), str(h)]

    compiler = shutil.which("g++") or shutil.which("clang++")
    if compiler:
        program = BUILD / ("preview_host.exe" if sys.platform == "win32" else "preview_host")
        run([compiler, *flags, program], cwd=ROOT)
        run([program, *args], cwd=ROOT)
        return
    if not shutil.which("docker"):
        sys.exit("No g++ or clang++ found, and no Docker either. Install one of them.")
    if subprocess.run(["docker", "info"], capture_output=True).returncode:
        sys.exit("No g++ or clang++ found, and Docker is not running. Start Docker Desktop and try again.")
    run(["docker", "build", "-q", "--load", "-t", IMAGE, HERE])
    # The program goes in the container's /tmp so no Linux binary is left behind.
    script = f"g++ {shlex.join(flags)} /tmp/preview_host && /tmp/preview_host {shlex.join(args)}"
    run(["docker", "run", "--rm", "-v", f"{ROOT}:/work", "-w", "/work", IMAGE, "sh", "-c", script])


def load_frames(w, h):
    raw = (BUILD / "frames.raw").read_bytes()
    size = w * h * 2
    frames = [Image.frombytes("RGB", (w, h), raw[i:i + size], "raw", "BGR;16")
              for i in range(0, len(raw), size)]
    return frames, (BUILD / "labels.txt").read_text().split()


def captioned(frame, text, scale):
    """The frame enlarged, with the mood's name in a strip below the 'screen'."""
    w, h = frame.width * scale, frame.height * scale
    img = Image.new("RGB", (w, h + 26), (44, 46, 54))
    img.paste(frame.resize((w, h), Image.NEAREST), (0, 0))
    ImageDraw.Draw(img).text((w // 2, h + 13), text, fill=(200, 204, 214), anchor="mm",
                             font=ImageFont.load_default(16))
    return img


def save_gif(frames, labels, scale, path):
    images = [captioned(f, t, scale) for f, t in zip(frames, labels)]
    # One palette for the whole gif, made from a sample of the frames, so that
    # still areas do not flicker.
    sample = images[::15]
    sheet = Image.new("RGB", (images[0].width, images[0].height * len(sample)))
    for i, img in enumerate(sample):
        sheet.paste(img, (0, i * images[0].height))
    palette = sheet.quantize(colors=128, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    images = [img.quantize(palette=palette, dither=Image.Dither.NONE) for img in images]
    # Gif times are in 1/100 s, so mix 30 and 40 ms to average 30 fps.
    ends = [round(100 * (i + 1) / FPS) * 10 for i in range(len(images))]
    durations = [b - a for a, b in zip([0] + ends, ends)]
    images[0].save(path, save_all=True, append_images=images[1:], duration=durations, loop=0)


def save_sheet(frames, first, last, every, path):
    picked = list(range(first, min(last, len(frames)), every))
    cols, (w, h) = 5, frames[0].size
    rows = (len(picked) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + 4), rows * (h + 4)), (90, 40, 40))
    for k, i in enumerate(picked):
        cell = frames[i].copy()
        ImageDraw.Draw(cell).text((3, 2), str(i), fill=(120, 200, 120))
        sheet.paste(cell, ((k % cols) * (w + 4), (k // cols) * (h + 4)))
    sheet.save(path)


def main():
    p = argparse.ArgumentParser(description="Draw the eyes on a PC and save them as a gif.")
    p.add_argument("--style", default="cat",
                   choices=["cat", "manga", "dots"] + [f"{s}{c}" for s in ("bot", "visor") for c in ("", "-cyan", "-green", "-orange")],
                   help="dots is the style in examples/CustomStyle; bot and visor take a colour, e.g. visor-cyan")
    p.add_argument("--size", default="320x170", help="screen size, default 320x170")
    p.add_argument("--scale", type=int, default=2, help="enlarge the gif, default 2")
    p.add_argument("--out", type=Path, help="default: extras/preview/preview.gif, or preview_<style>.gif")
    p.add_argument("--sheet", metavar="FIRST:LAST:EVERY",
                   help="also save these frames side by side as extras/preview/build/sheet.png")
    a = p.parse_args()
    w, h = map(int, a.size.split("x"))
    if a.out is None:
        a.out = HERE / ("preview.gif" if a.style == "cat" else f"preview_{a.style}.gif")

    BUILD.mkdir(exist_ok=True)
    compile_and_run(a.style, w, h)
    frames, labels = load_frames(w, h)
    save_gif(frames, labels, a.scale, a.out)
    print(f"{a.out}: {len(frames)} frames, {len(frames) / FPS:.1f} s, {a.out.stat().st_size / 1e6:.1f} MB")
    if a.sheet:
        save_sheet(frames, *map(int, a.sheet.split(":")), BUILD / "sheet.png")
        print(BUILD / "sheet.png")


if __name__ == "__main__":
    main()
