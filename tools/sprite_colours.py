#!/usr/bin/env python3
"""The colours a sprite shows most, for a keyboard's key LED palette.

  sprite_colours.py [--count N] <front.gif> [<back.gif>]

Prints one line of COUNT (or N) words, RRGGBB each, the colour to light the
keys with first: zmk-vfx-lantern's `tools/lantern_port.py palette` takes the
line's words as slots 0.. The line does not name the GIF but is made from it:
over the same public collection the tool gives anyone the same line, so it can
point to the GIF. Keep it out of anything public. Standard library only,
Python 3.9. Exit 0; 2 for bad usage (--count without a whole number from 1,
another option, no GIF or more than two), a file that is no GIF, or GIFs that
show nothing. No message repeats a word of the command line, which can name
the GIF.

The GIFs are one sprite's views (a sprite pack has at most the two,
sprite_pack.py): its front and, when given, its back, which the Prospector
Dongle shows only while a modifier is held. The colours are picked so:

- A colour's weight in a view is the pixels that show it, summed over the
  frames, each frame counted for its delay as browsers play it
  (sprite_pack.play_delay; the device's SPRITE_CLOCK_SPEED_PCT,
  src/sprite_clock.h, scales every frame alike): what the eye sees most.
- Transparent pixels count for nothing, and neither do dark ones, value (HSV)
  under DARK (a fifth). The key LEDs scale each slot so that its brightest
  channel is their level (zmk-vfx-lantern's rule), so a dark slot would light
  its keys white, and the outline of a pixel-art sprite would put one among
  the colours of nearly every sprite. A sprite whose colours are all dark
  keeps them, scaled bright by the LEDs.
- The views' weights are scaled to one total, the front's counted
  FRONT_WEIGHT times, and added: a longer loop or a bigger figure does not
  outweigh the other view, and the view on the screen nearly all the time
  leads. Counted the same, a back's main colour can take slot 0 on a sprite
  whose screen shows another colour most. A view that shows nothing adds
  nothing.
- A colour within MERGE_DISTANCE of a heavier one joins it, heaviest first (80
  in RGB: the shades of one hue merge and two hues stay apart; 40 keeps shades
  apart).
- The first word is the heaviest lively colour, saturation and value both at
  least LIVELY (a quarter): slot 0 is the colour a solid keyboard shows, and a
  grey one paints white. The rest follow heaviest first, and the line cycles
  through them when the sprite shows fewer than COUNT, so that every slot is
  one of its colours.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gifpics  # noqa: E402
from sprite_pack import play_delay  # noqa: E402

COUNT = 5
FRONT_WEIGHT = 2
MERGE_DISTANCE = 80
LIVELY = 0.25
DARK = 0.2


def weights(anim):
    """{(r, g, b): the pixels showing it, each frame weighted by its delay}."""
    counts = []
    for pic in anim.pictures:
        c = [0] * 256
        for v in pic:
            c[v] += 1
        counts.append(c)
    w = {}
    for pic, delay in anim.order:
        d = play_delay(delay)
        c = counts[pic]
        for v in range(1, len(anim.palette) + 1):
            if c[v]:
                rgb = anim.palette[v - 1]
                w[rgb] = w.get(rgb, 0) + c[v] * d
    return w


def combined(anims, keep_dark=False):
    """The weights of the animations added, each scaled so that every
    animation totals the same (the product of their totals: exact), the
    first, the front, then counted FRONT_WEIGHT times; the dark colours of
    each left out first unless keep_dark; one that shows nothing adds
    nothing, and a back alone is no front."""
    per = []
    for i, a in enumerate(anims):
        w = weights(a)
        if not keep_dark:
            w = {rgb: weight for rgb, weight in w.items() if not dark(rgb)}
        if w:
            per.append((FRONT_WEIGHT if i == 0 else 1, w))
    totals = [sum(w.values()) for _, w in per]
    out = {}
    for i, (view, w) in enumerate(per):
        scale = view
        for j, total in enumerate(totals):
            if j != i:
                scale *= total
        for rgb, weight in w.items():
            out[rgb] = out.get(rgb, 0) + weight * scale
    return out


def distance(a, b):
    return ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2) ** 0.5


def merge(w, max_distance=MERGE_DISTANCE):
    """[(colour, weight)] heaviest first: a colour within max_distance of a
    heavier survivor adds its weight to that one and goes."""
    survivors = []
    for rgb, weight in sorted(w.items(), key=lambda kv: (-kv[1], kv[0])):
        for s in survivors:
            if distance(rgb, s[0]) <= max_distance:
                s[1] += weight
                break
        else:
            survivors.append([rgb, weight])
    survivors.sort(key=lambda s: (-s[1], s[0]))
    return [(rgb, weight) for rgb, weight in survivors]


def lively(rgb, least=LIVELY):
    """Saturation and value (HSV) both at least `least`."""
    mx, mn = max(rgb), min(rgb)
    return mx >= 255 * least and mx > 0 and (mx - mn) >= mx * least


def dark(rgb, below=DARK):
    """Value (HSV) under `below`."""
    return max(rgb) < 255 * below


def shown(datas):
    """The merged colours of one sprite's GIFs (their file contents),
    heaviest first, the heaviest lively one moved to the front, the dark
    ones left out unless no other is visible; [] when nothing is."""
    anims = [gifpics.animation(d) for d in datas]
    top = [rgb for rgb, _ in merge(combined(anims) or combined(anims, keep_dark=True))]
    for i, rgb in enumerate(top):
        if lively(rgb):
            return [rgb] + top[:i] + top[i + 1:]
    return top


def colours(datas, count=COUNT):
    """count colours for slots 0.., cycling through shown(datas); [] when
    nothing is visible."""
    if count < 1:
        raise ValueError("count")
    top = shown(datas)
    return [top[i % len(top)] for i in range(count)] if top else []


def main(argv):
    count = COUNT
    args = []
    words = iter(argv)
    # Not argparse: its messages repeat the word they refuse.
    for word in words:
        if word == "--count":
            value = next(words, "")
            if not re.fullmatch("[0-9]+", value) or int(value) < 1:
                print("sprite_colours: --count takes a whole number from 1", file=sys.stderr)
                return 2
            count = int(value)
        elif word.startswith("-"):
            print(__doc__, file=sys.stderr)
            return 2
        else:
            args.append(word)
    if not args:
        print(__doc__, file=sys.stderr)
        return 2
    if len(args) > 2:
        print("sprite_colours: one front GIF and at most one back", file=sys.stderr)
        return 2
    try:
        datas = []
        for path in args:
            with open(path, "rb") as f:
                datas.append(f.read())
        found = colours(datas, count)
    except OSError as e:
        print("sprite_colours: cannot read a GIF: %s" % (e.strerror or "error"), file=sys.stderr)
        return 2
    except gifpics.GifError as e:
        print("sprite_colours: %s" % e, file=sys.stderr)
        return 2
    if not found:
        print("sprite_colours: the GIFs show no colour", file=sys.stderr)
        return 2
    print(" ".join("%02X%02X%02X" % rgb for rgb in found))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
