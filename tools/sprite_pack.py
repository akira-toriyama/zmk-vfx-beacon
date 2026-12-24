#!/usr/bin/env python3
"""The sprite pack: one or two GIFs (front, back) as the pictures they show.

  sprite_pack.py pack [--name <text> | --name-stdin] -o <out.spk> <front.gif> [<back.gif>]
  sprite_pack.py check <pack.spk> <front.gif> [<back.gif>]
  sprite_pack.py info <pack.spk>

`pack` writes the file and prints one line per animation
(`animation I: WxH bpp B colours C pictures P frames F bytes N`) and the total;
no line it prints holds the GIF's path or the sprite's name, but its sizes can
point to a GIF of a public collection: keep its output out of anything public.
Each animation's canvas is the GIF's cut to the box its pictures ink, together
(crop): the player draws a canvas scaled to its box and standing on the HP bar,
at one scale for both animations, so a transparent margin in one GIF would
shrink the other's drawing (a back view padded to twice its drawing's height
would halve a front view as tall as that drawing). A GIF that inks nothing is
refused (no colours). The name is 15 bytes of UTF-8 at most, all printable
ASCII or all katakana (check_name: what the HP bar's two fonts show);
`--name-stdin` reads it from stdin, UTF-8, one line, as the
sprite sender passes it (an argument of Foundation's Process arrives
decomposed, and the font has no combining marks). `check` opens the file by the
Prospector Dongle's rules (below) and compares every frame's pixels and
delay with the GIFs; `info` opens it alike and prints the header's sizes and
the name's alphabet, never its length (name_kind). Exit 0, 1 on a
mismatch, 2 on bad input, a file that breaks a rule included, or on a file it
cannot read or write. Standard library only, Python 3.9.

The format (docs/sprite-pack.md says why), little-endian, all offsets from the
start of the file:

  file     0 "SPK1"  4 u16 animations  6 u16 0  8 u32 total length
          12 u32 CRC-32 of [16, total)  16 char name[16] (UTF-8, NUL-padded)
          32 u32 offset[animations]
  animation (at its offset, a multiple of 4)
           0 u16 width  2 u16 height  4 u8 bits per pixel (4 or 8)
           5 u8 colours (pixel values 1..colours; 0 is transparent)
           6 u16 pictures  8 u16 frames  10 u16 stride (bytes a row)  12 u32 0
          16 palette: colours x RGB, padded to a multiple of 4
             pictures x {u32 offset, u16 length, u8 first row, u8 rows}
             frames x {u16 picture, u16 delay in 10 ms}
  picture  a raw deflate stream (RFC 1951) of its rows [first row, first row +
           rows) in packed pixels (4 bpp: two a byte, high nibble first, a pad
           nibble ending an odd-width row); picture 0 is the whole canvas and
           the preset dictionary of every other picture.

A frame's delay is the one a browser plays, 20 ms or more (a GIF's 0 and 10 ms
play as 100 ms): the device refuses a pack with a shorter one, and plays at
SPRITE_CLOCK_SPEED_PCT of that tempo (src/sprite_clock.h).

The rules a pack is opened by, here and on the device (src/sprite_pack.c and
src/inflate.c; scripts/harness/sprite-pack compares the two). A pack that breaks
one is refused:

  file       The magic, the file's own length and the CRC-32 are right. It has
             one or two animations, and their offsets lie in the file.
  animation  The offset is a multiple of 4, and the header and the tables lie
             in the file. Width, height, colours, pictures and frames are not 0,
             and the height is 255 at most. A pixel has 4 bits, with 15 colours
             at most, or 8. The stride is the fewest bytes that hold a row.
  picture    The stream lies between the end of its animation's tables and the
             end of the file, the rows in the canvas; picture 0's rows are the
             whole canvas. The stream is one that zlib takes, ends within its
             length and gives exactly its rows.
  frame      The picture is one of the animation's, and the delay is 2 or more.

Nothing checks the two fields that are 0, a pixel value above `colours` (it
draws black) or the name: check_name is the writer's rule, and the HP bar
leaves its row empty for a name it has no font for. The device decodes picture 0
and the first frame's picture of the front when it opens a pack, the back's when
it first shows the back, any other only when its frame comes, and drops the pack
if a stream turns out malformed after the opening. It also refuses a canvas
larger than its screen's box or its memory (src/sprite.c), which nothing here
knows.
"""
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gifpics  # noqa: E402

MAGIC = b"SPK1"
HEADER = 32
MAX_ANIMATIONS = 2  # src/sprite_pack.h: SPRITE_PACK_MAX_ANIMATIONS
DELAY_MIN = 2  # in 10 ms; src/sprite_pack.h: SPRITE_PACK_DELAY_MIN
NAME_BYTES = 15
# The two alphabets a name is written in, each the whole set of one of the HP
# bar's fonts (src/hp_bar.c): printable ASCII, LVGL's unscii 16, or katakana,
# the pkmn font: the Katakana block as far as pkmn draws it, the gender signs,
# the fullwidth digits with the colon, and the fullwidth capitals (pkmn's other
# fullwidth forms are empty or the games' special tiles). Fixed by block, never
# cut to a name: the font is public and a name names the subject. A name mixing
# the two has no font that shows all of it.
# Two files copy the ranges and change with them: src/font_pkmn.h, which
# tools/pkmn_font.py writes with the font's glyphs (run it again), and the
# sprite sender's SpriteName.swift (test_sprite_pack.py compares it). Two texts
# name them in words: check_name's message and Kconfig's help for
# BEACON_SPRITE_NAME.
KATAKANA_RANGES = ((0x2640, 0x2640), (0x2642, 0x2642), (0x30A1, 0x30FC), (0xFF10, 0xFF1A),
                   (0xFF21, 0xFF3A))


def play_delay(delay):
    """A GIF frame's delay in 10 ms as browsers play it: 0 and 1 as 100 ms,
    everything else as the file says."""
    return delay if delay >= DELAY_MIN else 10


class PackError(ValueError):
    pass


def counted(n, noun, plural=None):
    """n and the noun, in the plural (noun + "s" unless given) when n is not 1."""
    return "%d %s" % (n, noun if n == 1 else plural or noun + "s")


def pack_rows(pic, width, height, bpp):
    """A picture's rows in packed pixels (gifpics values)."""
    if bpp == 8:
        return pic
    out = bytearray()
    for r in range(height):
        row = pic[r * width:(r + 1) * width]
        if width % 2:
            row += b"\0"
        out += bytes(row[i] << 4 | row[i + 1] for i in range(0, len(row), 2))
    return bytes(out)


def unpack_rows(packed, width, height, bpp):
    if bpp == 8:
        return packed
    stride = (width + 1) // 2
    return b"".join(
        bytes(v for b in packed[r * stride:(r + 1) * stride] for v in (b >> 4, b & 15))[:width]
        for r in range(height))


def deflate(data, zdict=None):
    if zdict is None:
        c = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    else:
        c = zlib.compressobj(9, zlib.DEFLATED, -15, 9, zlib.Z_DEFAULT_STRATEGY, zdict)
    return c.compress(data) + c.flush()


def inflate(data, size, zdict=None):
    """The size bytes a raw deflate stream holds; PackError when it is malformed,
    is cut before its end or holds another number of bytes. Bytes after its end
    are ignored, as on the device."""
    d = zlib.decompressobj(-15) if zdict is None else zlib.decompressobj(-15, zdict)
    try:
        # A byte more than size shows a longer stream, and 0 would mean no limit.
        out = d.decompress(data, size + 1)
    except zlib.error:
        raise PackError("its stream is malformed")
    if len(out) != size or not d.eof:
        raise PackError("its stream does not decode to %s" % counted(size, "byte"))
    return out


def is_katakana(c):
    return any(lo <= ord(c) <= hi for lo, hi in KATAKANA_RANGES)


def check_name(name):
    """name when the HP bar shows it: at most NAME_BYTES of UTF-8, all of it
    printable ASCII or all of it katakana (KATAKANA_RANGES); PackError otherwise.
    The message names no character of it."""
    try:
        encoded = name.encode("utf-8")
    except UnicodeEncodeError:
        raise PackError("the name is not UTF-8")
    if len(encoded) > NAME_BYTES:
        raise PackError("the name must be %d UTF-8 bytes at most" % NAME_BYTES)
    if not (all(" " <= c <= "~" for c in name) or all(is_katakana(c) for c in name)):
        raise PackError("the name must be printable ASCII, or katakana (U+30A1-30FC), the "
                        "gender signs, fullwidth digits, colon and capitals, not mixed")
    return name


def name_kind(name):
    """The name's alphabet for a message, never the name nor its length (a
    rare length, matched against the public list of names, narrows the
    subject down to a few): "no name", "an ASCII name", "a katakana name", or
    "a name the HP bar cannot show"."""
    if not name:
        return "no name"
    try:
        check_name(name)
    except PackError:
        return "a name the HP bar cannot show"
    return "an ASCII name" if all(" " <= c <= "~" for c in name) else "a katakana name"


def crop(anim):
    """anim cut to the box its pictures ink, together; anim itself when no
    picture inks a pixel (pack_animation refuses it: no colours)."""
    W, H = anim.width, anim.height
    x0, y0, x1, y1 = W, H, -1, -1
    for p in anim.pictures:
        for r in range(H):
            row = p[r * W:(r + 1) * W]
            if not any(row):
                continue
            y0, y1 = min(y0, r), max(y1, r)
            first = next(c for c, v in enumerate(row) if v)
            last = W - 1 - next(c for c, v in enumerate(reversed(row)) if v)
            x0, x1 = min(x0, first), max(x1, last)
    if y1 < 0 or (x0, y0, x1, y1) == (0, 0, W - 1, H - 1):
        return anim
    w = x1 - x0 + 1
    pictures = [b"".join(p[r * W + x0:r * W + x0 + w] for r in range(y0, y1 + 1))
                for p in anim.pictures]
    return gifpics.Animation(w, y1 - y0 + 1, anim.palette, pictures, anim.order)


def pack_animation(anim, base):
    """(the animation's bytes, its info dict) for an Animation at file offset base."""
    W, H = anim.width, anim.height
    ncol = len(anim.palette)
    if not 1 <= ncol <= 255:
        raise PackError("%d colours" % ncol)
    bpp = 4 if ncol <= 15 else 8
    stride = (W + 1) // 2 if bpp == 4 else W
    packed = [pack_rows(p, W, H, bpp) for p in anim.pictures]
    npic, nfr = len(packed), len(anim.order)
    if npic > 65535 or nfr > 65535 or H > 255 or W > 65535:
        raise PackError("too many pictures or frames, or too large a canvas")
    palette = b"".join(bytes(rgb) for rgb in anim.palette)
    palette += b"\0" * (-len(palette) % 4)
    tables = 16 + len(palette) + 8 * npic + 4 * nfr

    streams = []
    entries = []
    pos = base + tables
    for i, p in enumerate(packed):
        if i == 0:
            y0, rows = 0, H
            stream = deflate(p)
        else:
            used = [r for r in range(H) if any(p[r * stride:(r + 1) * stride])]
            y0, rows = (used[0], used[-1] - used[0] + 1) if used else (0, 0)
            stream = deflate(p[y0 * stride:(y0 + rows) * stride], packed[0])
        if len(stream) > 65535:
            raise PackError("picture %d: a %d byte stream" % (i, len(stream)))
        entries.append(struct.pack("<IHBB", pos, len(stream), y0, rows))
        streams.append(stream)
        pos += len(stream)

    head = struct.pack("<HHBBHHHI", W, H, bpp, ncol, npic, nfr, stride, 0)
    frames = b"".join(struct.pack("<HH", pic, play_delay(delay)) for pic, delay in anim.order)
    body = head + palette + b"".join(entries) + frames
    assert len(body) == tables
    info = {"width": W, "height": H, "bpp": bpp, "colours": ncol, "pictures": npic,
            "frames": nfr, "stride": stride, "bytes": tables + sum(map(len, streams))}
    return body + b"".join(streams), info


def pack(gifs, name=""):
    """(file contents, [info per animation]) for the GIF file contents in gifs."""
    if not 1 <= len(gifs) <= MAX_ANIMATIONS:
        raise PackError("one or two GIFs")
    check_name(name)
    anims = [crop(gifpics.animation(g)) for g in gifs]
    n = len(anims)
    parts = []
    infos = []
    offsets = []
    pos = HEADER + 4 * n
    for anim in anims:
        offsets.append(pos)
        part, info = pack_animation(anim, pos)
        part += b"\0" * (-len(part) % 4)
        parts.append(part)
        infos.append(info)
        pos += len(part)
    total = pos
    rest = name.encode("utf-8").ljust(16, b"\0")
    rest += b"".join(struct.pack("<I", o) for o in offsets)
    rest += b"".join(parts)
    head = MAGIC + struct.pack("<HHII", n, 0, total, zlib.crc32(rest))
    out = head + rest
    assert len(out) == total
    return out, infos


def header(data):
    """(animations, total, name) of a pack's header; PackError when the file's
    rules (the docstring) refuse it. The name is the first NAME_BYTES bytes of
    its field up to a NUL, bytes that are no UTF-8 as surrogates: name_kind
    calls such a name one that the HP bar cannot show."""
    if len(data) < HEADER or data[:4] != MAGIC:
        raise PackError("not a sprite pack")
    n, _, total, crc = struct.unpack_from("<HHII", data, 4)
    if total != len(data) or zlib.crc32(data[16:]) != crc:
        raise PackError("the length or CRC-32 does not match")
    if not 1 <= n <= MAX_ANIMATIONS or total < HEADER + 4 * n:
        raise PackError("the file does not hold one or two animations")
    name = data[16:16 + NAME_BYTES].split(b"\0", 1)[0].decode("utf-8", "surrogateescape")
    return n, total, name


def unpack_animation(data, base):
    """The animation at offset base of a file that header() takes; PackError
    when the rules of an animation, a picture or a frame (the docstring) refuse
    it."""
    total = len(data)
    if base % 4 != 0 or base > total - 16:
        raise PackError("its offset is wrong")
    W, H, bpp, ncol, npic, nfr, stride, _ = struct.unpack_from("<HHBBHHHI", data, base)
    if 0 in (W, H, ncol, npic, nfr) or H > 255:
        raise PackError("its header has a size or a count out of range")
    if not (bpp == 4 and ncol <= 15 or bpp == 8):
        raise PackError("its bits a pixel do not fit its colours")
    if stride != ((W + 1) // 2 if bpp == 4 else W):
        raise PackError("its stride does not fit its width")
    entries_at = base + 16 + 3 * ncol + -(3 * ncol) % 4
    order_at = entries_at + 8 * npic
    end = order_at + 4 * nfr
    if end > total:
        raise PackError("its tables run past the end of the file")
    palette = [tuple(data[base + 16 + 3 * i:base + 19 + 3 * i]) for i in range(ncol)]
    order = [struct.unpack_from("<HH", data, order_at + 4 * i) for i in range(nfr)]
    for i, (picture, delay) in enumerate(order):
        if picture >= npic:
            raise PackError("frame %d: its picture does not exist" % i)
        if delay < DELAY_MIN:
            raise PackError("frame %d: its delay is under %d ms" % (i, 10 * DELAY_MIN))
    zdict = None
    pictures = []
    for i in range(npic):
        off, length, y0, rows = struct.unpack_from("<IHBB", data, entries_at + 8 * i)
        if not end <= off <= total - length:
            raise PackError("picture %d: its stream is not between the tables and the file's end" % i)
        if y0 + rows > H or i == 0 and rows != H:
            raise PackError("picture %d: its rows do not fit the canvas" % i)
        try:
            band = inflate(data[off:off + length], rows * stride, zdict)
        except PackError as e:
            raise PackError("picture %d: %s" % (i, e))
        packed = b"\0" * (y0 * stride) + band + b"\0" * ((H - y0 - rows) * stride)
        if i == 0:
            zdict = packed
        pictures.append(unpack_rows(packed, W, H, bpp))
    return gifpics.Animation(W, H, palette, pictures, order)


def unpack(data):
    """The animations in a pack as gifpics.Animation objects, read by the
    device's rules (the docstring); PackError when they refuse it."""
    n, _, _ = header(data)
    anims = []
    for a in range(n):
        base, = struct.unpack_from("<I", data, HEADER + 4 * a)
        try:
            anims.append(unpack_animation(data, base))
        except PackError as e:
            raise PackError("animation %d: %s" % (a, e))
    return anims


def check(data, gifs):
    """The mismatches, as strings, between a pack and the GIFs it was packed from;
    PackError when the device's rules refuse the pack."""
    bad = []
    anims = unpack(data)
    if len(anims) != len(gifs):
        return ["%s for %s" % (counted(len(anims), "animation"), counted(len(gifs), "GIF"))]
    for a, (mine, g) in enumerate(zip(anims, gifs)):
        ref = crop(gifpics.animation(g))
        if (mine.width, mine.height) != (ref.width, ref.height):
            bad.append("animation %d: %dx%d, the GIF cropped %dx%d" % (a, mine.width, mine.height, ref.width, ref.height))
            continue
        if mine.palette != ref.palette:
            bad.append("animation %d: the palette differs" % a)
        if len(mine.order) != len(ref.order):
            bad.append("animation %d: %s, the GIF %d" % (a, counted(len(mine.order), "frame"), len(ref.order)))
            continue
        for i, ((p1, d1), (p2, d2)) in enumerate(zip(mine.order, ref.order)):
            if mine.pictures[p1] != ref.pictures[p2]:
                bad.append("animation %d frame %d: the pixels differ" % (a, i))
            if d1 != play_delay(d2):
                bad.append("animation %d frame %d: delay %d, the GIF %d" % (a, i, d1, d2))
    return bad


def _read(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError as e:
        raise PackError("cannot read a file: %s" % (e.strerror or "error"))


def _write(path, data):
    try:
        with open(path, "wb") as f:
            f.write(data)
    except OSError as e:
        raise PackError("cannot write the pack: %s" % (e.strerror or "error"))


def _name_on_stdin():
    """The name as `--name-stdin` takes it: stdin's bytes, UTF-8, with one
    line end dropped (the name itself is checked by pack)."""
    raw = sys.stdin.buffer.read()
    if raw.endswith(b"\n"):
        raw = raw[:-1]
    if raw.endswith(b"\r"):
        raw = raw[:-1]
    try:
        return raw.decode("utf-8")
    except UnicodeDecodeError:
        raise PackError("the name on stdin is not UTF-8")


def main(argv):
    if len(argv) >= 4 and argv[0] == "pack":
        args = argv[1:]
        name = ""
        name_on_stdin = False
        if args[0] == "--name":
            name, args = args[1], args[2:]
        elif args[0] == "--name-stdin":
            name_on_stdin, args = True, args[1:]
        if len(args) < 3 or args[0] != "-o":
            print(__doc__, file=sys.stderr)
            return 2
        try:
            if name_on_stdin:
                name = _name_on_stdin()
            data, infos = pack([_read(p) for p in args[2:]], name)
            _write(args[1], data)
        except (gifpics.GifError, PackError) as e:
            print("sprite_pack: %s" % e, file=sys.stderr)
            return 2
        for i, info in enumerate(infos):
            print("animation %d: %dx%d bpp %d colours %d pictures %d frames %d bytes %d" % (
                i, info["width"], info["height"], info["bpp"], info["colours"],
                info["pictures"], info["frames"], info["bytes"]))
        print("total %d bytes" % len(data))
        return 0
    if len(argv) >= 3 and argv[0] == "check":
        try:
            bad = check(_read(argv[1]), [_read(p) for p in argv[2:]])
        except (gifpics.GifError, PackError) as e:
            print("sprite_pack: %s" % e, file=sys.stderr)
            return 2
        for line in bad:
            print(line)
        print("check: %s" % (counted(len(bad), "mismatch", "mismatches") if bad else "ok"))
        return 1 if bad else 0
    if len(argv) == 2 and argv[0] == "info":
        try:
            data = _read(argv[1])
            n, total, name = header(data)
            anims = unpack(data)
        except PackError as e:
            print("sprite_pack: %s" % e, file=sys.stderr)
            return 2
        print("%s, %d bytes, %s" % (counted(n, "animation"), total, name_kind(name)))
        for i, a in enumerate(anims):
            print("animation %d: %dx%d colours %d pictures %d frames %d" % (
                i, a.width, a.height, len(a.palette), len(a.pictures), len(a.order)))
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
