"""Draws the AYLO logo, an A painted in three brush strokes: the SVG files, then the PNG, ICO and ICNS made from them.

Three drawings of the same A, because bristles turn to noise when they are small:

    large   128 px and up: bristles, split ends, drops
    medium  32 to 96 px: a few bristles, wide split ends
    small   up to 24 px: three plain strokes with a cut end

It needs macOS (iconutil makes the ICNS), rsvg-convert (librsvg) and Pillow. From the repository root:

    uv run --no-project --with pillow python docs/brand/make_logo.py
    uv run --no-project --with pillow python docs/brand/make_logo.py --launcher <aylo-launcher folder>
"""

import argparse
import io
import math
import random
import struct
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

RED = ("#d8402f", "#b32a1d", "#ee6a55")
BLUE = ("#1f86cc", "#14639f", "#55aee6")
AMBER = ("#f2b63c", "#cf8f1c", "#fbd57c")  # the accent of the launcher


@dataclass
class Detail:
    fingers: int      # split ends of a leg
    streaks: int      # bristle marks on a leg
    wobble: float     # how uneven the sides are, in units
    tail: float       # where the paint starts to split, from 0 to 1
    leg: float        # width of a leg
    bar: float        # width of the crossbar
    drops: bool


DETAILS = {
    "large": Detail(12, 32, 2.2, 0.77, 92, 58, True),
    "medium": Detail(4, 6, 0.8, 0.84, 94, 58, False),
    "small": Detail(0, 0, 0.0, 1.0, 94, 56, False),
}


def fmt(v):
    return f"{v:.1f}".rstrip("0").rstrip(".")


class Stroke:
    """One brush stroke: t goes along it from 0 to 1, s across it from -1 to 1."""

    def __init__(self, start, end, bend, width, seed, wobble):
        self.a, self.b, self.width, self.wobble = start, end, width, wobble
        mx, my = (start[0] + end[0]) / 2, (start[1] + end[1]) / 2
        dx, dy = end[0] - start[0], end[1] - start[1]
        self.length = math.hypot(dx, dy)
        self.c = (mx - dy / self.length * bend, my + dx / self.length * bend)
        r = random.Random(seed)
        self.r = r
        self.waves = [[(r.uniform(5, 9), r.uniform(0, 6.3), .6), (r.uniform(14, 22), r.uniform(0, 6.3), .4)]
                      for _ in range(2)]

    def at(self, t, s):
        (ax, ay), (bx, by), (cx, cy) = self.a, self.b, self.c
        u = 1 - t
        x = u * u * ax + 2 * u * t * cx + t * t * bx
        y = u * u * ay + 2 * u * t * cy + t * t * by
        dx = 2 * u * (cx - ax) + 2 * t * (bx - cx)
        dy = 2 * u * (cy - ay) + 2 * t * (by - cy)
        n = math.hypot(dx, dy)
        half = self.width / 2 * (0.95 + 0.1 * math.sin(math.pi * min(t, 1)))
        side = self.waves[0 if s < 0 else 1]
        half += abs(s) * self.wobble * sum(a * math.sin(f * t + p) for f, p, a in side)
        return x - dy / n * half * s, y + dx / n * half * s

    def path(self, points):
        return "M" + "L".join(f"{fmt(x)} {fmt(y)}" for x, y in (self.at(t, s) for t, s in points)) + "Z"

    def head(self, rough):
        if not rough:
            return [(0.0, 1.0), (0.0, -1.0)]
        n = 7
        return [(self.r.uniform(-.004, .004), 1 - 2 * i / (n - 1)) for i in range(n)]

    def body(self, fingers, tail, reach=1.0):
        """The outline: a square start, two uneven sides, an end split in fingers."""
        rough = self.wobble > 0
        steps = 26 if rough else 10
        if not fingers:
            side = [i / steps for i in range(steps + 1)]
            return self.path(self.head(rough) + [(t, -1) for t in side] + [(t, 1) for t in reversed(side)])
        r = self.r
        cuts = [-1.0]
        for _ in range(fingers):
            cuts.append(cuts[-1] + r.uniform(.65, 1.35))
        span = cuts[-1] + 1
        cuts = [-1 + 2 * (c + 1) / span for c in cuts]
        points = self.head(rough) + [(tail * i / steps, -1) for i in range(steps + 1)]
        for i in range(fingers):
            lo, hi = cuts[i], cuts[i + 1]
            mid = (lo + hi) / 2
            bulge = 1 - abs(mid) ** 2.2 * .45              # the middle bristles hold more paint
            tip = tail + (reach - tail) * bulge * r.uniform(.62, 1.0)
            w = hi - lo
            points += [(tail + (tip - tail) * .45, lo + w * .10), (tip - .012, mid - w * .20), (tip, mid),
                       (tip - .016, mid + w * .22), (tail + (tip - tail) * .4, hi - w * .10)]
            if i < fingers - 1:
                points.append((tail - r.uniform(-.05, .13) * (1 - tail) * 2.4, hi))
        points += [(tail * i / steps, 1) for i in range(steps, -1, -1)]
        return self.path(points)

    def lens(self, t0, t1, s, thick):
        """A bristle mark: a thin shape, pointed at both ends."""
        k = 6
        up = [(t0 + (t1 - t0) * i / k, s - thick * math.sin(math.pi * i / k) ** .6) for i in range(k + 1)]
        down = [(t, 2 * s - v) for t, v in reversed(up[1:-1])]
        return self.path(up + down)

    def streaks(self, count, tail):
        """Dark and light bristle marks, spread evenly across the stroke."""
        dark, light = [], []
        for i in range(count):
            s = -.90 + 1.80 * (i + self.r.uniform(.2, .8)) / count
            t0 = self.r.uniform(.015, .45)
            t1 = min(t0 + self.r.uniform(.25, .7), tail + .02)
            thick = self.r.uniform(.35, .8) / count
            (dark if self.r.random() < .56 else light).append(self.lens(t0, t1, s, thick))
        return "".join(dark), "".join(light)

    def loose(self, count, start, end):
        """Paint left by single bristles past the end of the stroke."""
        out = []
        for _ in range(count):
            t = self.r.uniform(start, end)
            out.append(self.lens(t, min(t + self.r.uniform(.025, .07), 1.02), self.r.uniform(-.85, .85), self.r.uniform(.016, .035)))
        return "".join(out)


def stroke_svg(stroke, tones, fingers, tail, streaks, loose):
    base, dark, light = tones
    d = stroke.body(fingers, tail)
    if loose:
        d += stroke.loose(loose, .93, .985)
    out = [f'<path fill="{base}" d="{d}"/>']
    if streaks:
        a, b = stroke.streaks(streaks, tail)
        out.append(f'<path fill="{dark}" opacity=".6" d="{a}"/>')
        out.append(f'<path fill="{light}" opacity=".6" d="{b}"/>')
    return "\n  ".join(out), d


def shade(d, under, dx, dy):
    return f'<g clip-path="url(#{under})"><path d="{d}" transform="translate({dx} {dy})" opacity=".32"/></g>'


def letter(detail, bar_tones=RED):
    """The A in a 512 x 512 square."""
    k = DETAILS[detail]
    small = detail == "small"
    left = Stroke((302, 36), (80, 486), -10, k.leg, 3, k.wobble)
    right = Stroke((212, 30), (432, 486), 10, k.leg, 5, k.wobble)
    bar = Stroke((104, 356), (412 if small else 452, 350 if small else 340), 5, k.bar, 9, k.wobble)
    loose = 7 if detail == "large" else 0
    red, red_d = stroke_svg(left, RED, k.fingers, k.tail, k.streaks, loose)
    blue, blue_d = stroke_svg(right, BLUE, k.fingers, k.tail + .02 if k.fingers else 1, k.streaks, loose)
    cross, cross_d = stroke_svg(bar, bar_tones, max(k.fingers - 4, 3) if k.fingers else 0, .74 if k.fingers else 1,
                                int(k.streaks * .55), loose // 2)
    parts = [red, blue, cross]
    if not small:
        # thick paint: each stroke darkens the one it covers, and nothing outside it
        parts = [f'<defs><clipPath id="red"><path d="{red_d}"/></clipPath>'
                 f'<clipPath id="legs"><path d="{red_d}"/><path d="{blue_d}"/></clipPath></defs>',
                 red, shade(blue_d, "red", -5, 3), blue, shade(cross_d, "legs", 0, 7), cross]
    if k.drops:
        parts.append(f'<g fill="{RED[0]}"><circle cx="58" cy="462" r="8"/><circle cx="472" cy="318" r="4.5"/></g>'
                     f'<g fill="{BLUE[0]}"><circle cx="466" cy="470" r="9.5"/><circle cx="446" cy="496" r="5"/></g>')
    return "\n  ".join(parts)


def document(body, title):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" role="img" aria-label="{title}">\n'
            f'  <title>{title}</title>\n  {body}\n</svg>\n')


def logo(detail):
    return document(letter(detail), "AYLO Engine")


def tile(detail, margin):
    """The launcher's icon: the A on a dark tile, crossed with the launcher's amber."""
    side = 512 - 2 * margin
    scale = side / 512 * (.84 if detail == "small" else .78)
    offset = 256 - 256 * scale
    rim = "" if detail == "small" else (
        f'<rect x="{fmt(margin + 1.5)}" y="{fmt(margin + 1.5)}" width="{fmt(side - 3)}" height="{fmt(side - 3)}" '
        f'rx="{fmt(side * .225 - 1.5)}" fill="none" stroke="#fff" stroke-opacity=".10" stroke-width="3"/>\n  ')
    return document(
        '<defs><linearGradient id="tile" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#2b303b"/>'
        '<stop offset="1" stop-color="#14161b"/></linearGradient></defs>\n  '
        f'<rect x="{fmt(margin)}" y="{fmt(margin)}" width="{fmt(side)}" height="{fmt(side)}" rx="{fmt(side * .225)}" '
        f'fill="url(#tile)"/>\n  {rim}'
        f'<g transform="translate({fmt(offset)} {fmt(offset)}) scale({scale:.4f})">\n  {letter(detail, AMBER)}\n  </g>',
        "AYLO Launcher")


def detail_for(size):
    return "small" if size < 32 else "medium" if size < 128 else "large"


def render(svg, size):
    done = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size)], input=svg.encode(), capture_output=True,
                          check=True)
    return Image.open(io.BytesIO(done.stdout)).convert("RGBA")


def write_ico(path, draw):
    """The 32 px image comes first (Tauri shows it in development); only the 256 px one is a PNG, as the format asks."""
    images = []
    for size in (32, 16, 20, 24, 40, 48, 64, 256):
        data = io.BytesIO()
        if size == 256:
            draw(size).save(data, "PNG", optimize=True)
            images.append((size, data.getvalue()))
        else:
            draw(size).save(data, "ICO", sizes=[(size, size)], bitmap_format="bmp")
            images.append((size, data.getvalue()[22:]))      # without the header of a file of one image
    offset = 6 + 16 * len(images)
    head = struct.pack("<3H", 0, 1, len(images))
    for size, data in images:
        head += struct.pack("<4B2H2I", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    path.write_bytes(head + b"".join(data for _, data in images))


def write_icns(path, draw):
    with tempfile.TemporaryDirectory() as folder:
        iconset = Path(folder) / "icon.iconset"
        iconset.mkdir()
        for size in (16, 32, 128, 256, 512):
            draw(size).save(iconset / f"icon_{size}x{size}.png")
            draw(size * 2).save(iconset / f"icon_{size}x{size}@2x.png")
        subprocess.run(["iconutil", "-c", "icns", "-o", str(path), str(iconset)], check=True)


def write_engine(out):
    (out / "png").mkdir(parents=True, exist_ok=True)

    def draw(size):
        return render(logo(detail_for(size)), size)

    for detail in DETAILS:
        name = "aylo.svg" if detail == "large" else f"aylo-{detail}.svg"
        (out / name).write_text(logo(detail))
    for size in (16, 20, 24, 32, 40, 48, 64, 96, 128, 180, 192, 256, 512, 1024):
        draw(size).save(out / "png" / f"aylo-{size}.png", optimize=True)
    write_ico(out / "aylo.ico", draw)
    write_icns(out / "aylo.icns", draw)


def write_launcher(repository):
    brand, icons = repository / "docs" / "brand", repository / "src-tauri" / "icons"
    brand.mkdir(parents=True, exist_ok=True)

    def draw(size):
        detail = detail_for(size)
        return render(tile(detail, 0 if detail == "small" else 16), size)

    for detail in DETAILS:
        name = "launcher.svg" if detail == "large" else f"launcher-{detail}.svg"
        (brand / name).write_text(tile(detail, 0 if detail == "small" else 16))
    for name, size in (("32x32", 32), ("128x128", 128), ("128x128@2x", 256), ("icon", 512)):
        draw(size).save(icons / f"{name}.png", optimize=True)
    write_ico(icons / "icon.ico", draw)
    # macOS leaves a margin around the tile, so that it is as large as its neighbours in the Dock
    write_icns(icons / "icon.icns", lambda size: render(tile(detail_for(size), 50), size))


def main():
    parser = argparse.ArgumentParser(description="Draw the AYLO logo and its icons.")
    parser.add_argument("--launcher", type=Path, help="write the launcher's icon into this aylo-launcher folder instead")
    launcher = parser.parse_args().launcher
    if launcher:
        write_launcher(launcher)
    else:
        write_engine(Path(__file__).parent)


if __name__ == "__main__":
    main()
