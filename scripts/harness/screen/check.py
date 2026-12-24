#!/usr/bin/env python3
"""check.py PROGRAM: whether docs/screen.svg is what PROGRAM, harness.c, draws.

The drawing is painted here at one pixel a unit, and both sides are compared as
RGB565, the panel's colours, so a change of a colour that RGB565 loses passes.
Every pixel has to be the same but those in the rounded corners of a <rect rx>,
whose edge LVGL and an SVG renderer smooth differently: there a channel may be
off by CORNER_MAX of the contrast between the shape and what is under it. A
fixed limit would hide any corner of the bar's track, 32 of 255 from the box.

The outline around the screen lies outside its 280x240. The dashed frame is not
on the screen either: it has to be the edge of the sprite box that the program
reports.

It paints only the forms of SVG that the drawing uses, and stops at any other.

Exit 0 when they are the same, 1 with the places when not.
"""
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

SVG = Path(__file__).resolve().parents[3] / "docs" / "screen.svg"
W, H = 280, 240
CORNER_MAX = 1 / 8
# A pixel on a round edge is sampled at SAMPLES x SAMPLES points.
SAMPLES = 8
NUMBER = r"(-?\d+)"
INHERITED = {"fill", "stroke", "stroke-width", "stroke-dasharray", "stroke-dashoffset",
             "shape-rendering"}
OWN = {"svg": {"width", "height", "viewBox"}, "g": set(), "path": {"d"},
       "rect": {"x", "y", "width", "height", "rx"}}


def colour(text):
    if not re.fullmatch(r"#[0-9A-Fa-f]{6}", text):
        sys.exit("screen.svg: a colour that check.py does not read: %s" % text)
    return tuple(int(text[i:i + 2], 16) for i in (1, 3, 5))


def coverage(px, py, x, y, w, h, r):
    """How much of the pixel the rounded rectangle covers, 0 to 1."""
    if px + 1 <= x or px >= x + w or py + 1 <= y or py >= y + h:
        return 0
    if x + r <= px and px + 1 <= x + w - r or y + r <= py and py + 1 <= y + h - r:
        return 1
    inside = 0
    for i in range(SAMPLES * SAMPLES):
        sx = px + (i % SAMPLES + 0.5) / SAMPLES
        sy = py + (i // SAMPLES + 0.5) / SAMPLES
        dx = max(x + r - sx, sx - (x + w - r), 0)
        dy = max(y + r - sy, sy - (y + h - r), 0)
        inside += dx * dx + dy * dy <= r * r
    return inside / (SAMPLES * SAMPLES)


class Drawing:
    def __init__(self, path):
        self.pixels = [(0, 0, 0)] * (W * H)
        # The contrast at each pixel in a rounded corner, 0 to 255.
        self.corners = {}
        self.dashed = []
        root = ET.parse(path).getroot()
        if root.get("viewBox") != "-2 -2 %d %d" % (W + 4, H + 4):
            sys.exit("screen.svg: its viewBox is not the %dx%d screen and 2 around it" % (W, H))
        self.element(root, {})

    def element(self, node, style):
        tag = node.tag.replace("{http://www.w3.org/2000/svg}", "")
        unread = set(node.attrib) - INHERITED - OWN.get(tag, set())
        if tag not in OWN or unread:
            sys.exit("screen.svg: a form that check.py does not paint: <%s> %s"
                     % (tag, " ".join(sorted(unread))))
        style = dict(style, **{k: v for k, v in node.items() if k in INHERITED})
        if tag == "rect":
            self.rect(node, style)
        elif tag == "path":
            self.path(node.get("d"), style)
        for child in node:
            self.element(child, style)

    def paint(self, shape, fill, hole=None):
        x, y, w, h, r = shape
        for py in list(range(y, y + r)) + list(range(y + h - r, y + h)):
            for px in list(range(x, x + r)) + list(range(x + w - r, x + w)):
                contrast = max(abs(new - old) for old, new in zip(self.pixels[py * W + px], fill))
                self.corners[px, py] = max(contrast, self.corners.get((px, py), 0))
        for py in range(max(y, 0), min(y + h, H)):
            for px in range(max(x, 0), min(x + w, W)):
                part = coverage(px, py, *shape)
                if hole:
                    part -= coverage(px, py, *hole)
                if part > 0:
                    at = py * W + px
                    self.pixels[at] = tuple(round(old + (new - old) * part)
                                            for old, new in zip(self.pixels[at], fill))

    def rect(self, node, style):
        x, y, w, h, r = (int(node.get(k, "0")) for k in ("x", "y", "width", "height", "rx"))
        self.paint((x, y, w, h, r), colour(style.get("fill", "")))
        if "stroke" in style:
            # The stroke lies half on each side of the edge. A corner without a
            # radius stays square.
            half, odd = divmod(int(style.get("stroke-width", "1")), 2)
            if odd:
                sys.exit("screen.svg: an odd stroke-width, which check.py does not paint")
            self.paint((x - half, y - half, w + 2 * half, h + 2 * half, r + half if r else 0),
                       colour(style["stroke"]),
                       (x + half, y + half, w - 2 * half, h - 2 * half, max(r - half, 0)))

    def path(self, d, style):
        d = " ".join(d.split())
        if "stroke-dasharray" in style:
            lines = re.findall("M%s %s([hv])%s" % ((NUMBER,) * 3), d)
            if "".join("M%s %s%s%s" % line for line in lines) != d:
                sys.exit("screen.svg: a dashed path of other than lines across and down")
            half = int(style["stroke-width"]) // 2
            for x, y, way, length in lines:
                x, y, length = int(x), int(y), int(length)
                self.dashed.append((x, y - half, x + length, y + half) if way == "h"
                                   else (x - half, y, x + half, y + length))
            return
        boxes = re.findall("M%s %sh%sv%sh%sz" % ((NUMBER,) * 5), d)
        if "stroke" in style or "".join("M%s %sh%sv%sh%sz" % box for box in boxes) != d.replace("z M", "zM"):
            sys.exit("screen.svg: a path of other than filled boxes")
        for x, y, w, h, back in (map(int, box) for box in boxes):
            if back != -w:
                sys.exit("screen.svg: a box in a path does not close")
            self.paint((x, y, w, h, 0), colour(style.get("fill", "")))


def cut(rgb):
    return rgb[0] >> 3, rgb[1] >> 2, rgb[2] >> 3


def widened(value):
    r, g, b = value >> 11, value >> 5 & 63, value & 31
    return r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2


def main():
    out = subprocess.run([sys.argv[1]], stdout=subprocess.PIPE, check=True).stdout
    line, _, raw = out.partition(b"\n")
    if not line.startswith(b"sprite box ") or len(raw) != W * H * 2:
        sys.exit("the program did not write a screen of %dx%d" % (W, H))
    x, y, w, h = map(int, line.split()[2:])
    screen = [widened(raw[i] << 8 | raw[i + 1]) for i in range(0, len(raw), 2)]
    drawing = Drawing(SVG)

    failed = False
    edges = [(x, y, x + w, y + 2), (x, y + h - 2, x + w, y + h),
             (x, y, x + 2, y + h), (x + w - 2, y, x + w, y + h)]
    if sorted(drawing.dashed) != sorted(edges):
        failed = True
        print("the sprite box is x %d..%d, y %d..%d, and the dashed lines of docs/screen.svg are not its edges, 2 wide inside it: %s"
              % (x, x + w, y, y + h, drawing.dashed))
    wrong, smoothed, worst = [], 0, 0
    for at, (is_, drawn) in enumerate(zip(screen, drawing.pixels)):
        if cut(is_) == cut(drawn):
            continue
        place = (at % W, at // W)
        off = max(abs(a - b) for a, b in zip(is_, drawn))
        if off <= CORNER_MAX * drawing.corners.get(place, 0):
            smoothed, worst = smoothed + 1, max(worst, off)
        else:
            wrong.append((place, is_, drawn))
    if wrong:
        failed = True
        xs, ys = zip(*(place for place, _, _ in wrong))
        print("%d pixels differ, in x %d..%d, y %d..%d. The first:"
              % (len(wrong), min(xs), max(xs), min(ys), max(ys)))
        for place, is_, drawn in wrong[:5]:
            print("  x %d, y %d: the source draws #%02X%02X%02X, docs/screen.svg #%02X%02X%02X"
                  % (place + is_ + drawn))
    if failed:
        print("docs/screen.svg is not what src/ draws: bring the drawing up to the source, or the source back")
        return 1
    print("docs/screen.svg is what src/ draws (%d pixels of the rounded corners smoothed otherwise, by %d of 255 at most)"
          % (smoothed, worst))
    return 0


if __name__ == "__main__":
    sys.exit(main())
