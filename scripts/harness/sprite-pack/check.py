#!/usr/bin/env python3
"""Compare how the Prospector Dongle and tools/sprite_pack.py read a sprite pack.

  check.py <program>     the program scripts/harness/run.sh builds from harness.c

A case is one pack, written here: as sprite_pack.py packs a GIF, or with one
thing changed and the CRC-32 made right again, so that the readers get as far
as the change. The program reads it as the device does, sprite_pack.unpack() as
the tool does.
Each accepts it, refuses it (in Python: PackError, exit 2 with a message) or
crashes (in Python: any other exception, a traceback and exit 1). When both
accept, the name, sizes, colours, pixels and frames they read must be the same.

same() is a case the two read alike. differs() is one they read differently
today, with the reason: it fails once they read it alike, so that whoever
fixes a reader turns the case into same().

Then each byte of one pack after the file's header is changed in turn. Which
rule that breaks depends on the zlib that packed the file, so the number of
packs read differently is printed and not judged. Two things are: the program
runs through (its sanitizers stop it at a bad read or write), and a pack both
accept reads the same.

Exit 0 when all of it holds, 1 otherwise. Standard library only, Python 3.9.
"""
import collections
import os
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "tools"))
import gifpics  # noqa: E402
import sprite_pack  # noqa: E402
from test_sprite_pack import gif  # noqa: E402

ACCEPT, REFUSE, CRASH = "accept", "refuse", "crash"

Difference = collections.namedtuple("Difference", "device python why")

UNCHECKED = Difference(REFUSE, ACCEPT, "sprite_pack.py does not check it")
NO_END = Difference(REFUSE, ACCEPT, "sprite_pack.py does not check that the stream ends with its rows")
STRUCT_ERROR = Difference(REFUSE, CRASH, "sprite_pack.py does not catch struct.error")
ZLIB_ERROR = Difference(REFUSE, CRASH, "sprite_pack.py does not catch zlib.error")
ONE_CODE = Difference(ACCEPT, CRASH, "the device takes a lone code of any length, zlib of one bit only")
NAME_BYTES = Difference(ACCEPT, REFUSE, "the device does not check the name's bytes")
NAME_LENGTH = Difference(ACCEPT, ACCEPT, "the device reads 15 bytes of the name, sprite_pack.py 16")

Case = collections.namedtuple("Case", "name data device python why")
cases = []


def same(verdict, name, data):
    cases.append(Case(name, data, verdict, verdict, None))


def differs(difference, name, data):
    cases.append(Case(name, data, *difference))


# Packs.

def drawing(width, height, colours, frames):
    """A GIF with a frame per (first row, rows, delay) in frames, which inks
    those rows with a pattern of `colours` colours that has holes."""
    gct = [(i * 5 % 256, i * 11 % 256, i * 3 % 256) for i in range(colours + 1)]
    gct += [(0, 0, 0)] * ((1 << colours.bit_length()) - len(gct))
    return gif(width, height, gct, [
        {"rect": (0, 0, width, height), "transparent": 0, "disposal": 2, "delay": delay,
         "pixels": bytes((y * width + x + n) % colours + 1
                         if top <= y < top + rows and (y * 3 + x + n) % 11 else 0
                         for y in range(height) for x in range(width))}
        for n, (top, rows, delay) in enumerate(frames)])


def whole(name, gifs, text=""):
    """The pack sprite_pack.py writes for gifs, as a case; it reads back as they are."""
    data, _ = sprite_pack.pack(gifs, text)
    bad = sprite_pack.check(data, gifs)
    if bad:
        sys.exit("FAIL %s: sprite_pack.py check: %s" % (name, bad[0]))
    same(ACCEPT, name, data)
    return data


def seal(data):
    """data with its own length and CRC-32 in the header."""
    return data[:8] + struct.pack("<II", len(data), zlib.crc32(data[16:])) + data[16:]


def poke(data, at, fmt, *values):
    """data with the fields at offset `at` replaced, sealed."""
    new = struct.pack("<" + fmt, *values)
    return seal(data[:at] + new + data[at + len(new):])


def assemble(anims, first, pack_animation=sprite_pack.pack_animation):
    """A pack of gifpics.Animation objects, the first at offset `first`."""
    offsets, parts = [], b""
    for anim in anims:
        offsets.append(first + len(parts))
        part, _ = pack_animation(anim, offsets[-1])
        parts += part + b"\0" * (-len(part) % 4)
    head = sprite_pack.MAGIC + struct.pack("<HH8x16x", len(anims), 0)
    head += struct.pack("<%dI" % len(anims), *offsets)
    return seal(head.ljust(first, b"\0") + parts)


def without_colours(anim, base):
    """pack_animation() of an animation of one colour, that colour left out."""
    part, info = sprite_pack.pack_animation(anim, base - 4)
    return part[:5] + b"\0" + part[6:16] + part[20:], info


class Fields:
    """The first animation's header, and the offsets of its fields in the file."""

    def __init__(self, data):
        self.base, = struct.unpack_from("<I", data, sprite_pack.HEADER)
        (self.width, self.height, _, colours, self.pictures, _,
         self.stride) = struct.unpack_from("<HHBBHHH", data, self.base)
        self.table = self.base + 16 + 3 * colours + -3 * colours % 4

    def picture(self, i):
        """Of picture i: +0 its stream's offset, +4 its length, +6 the first row, +7 the rows."""
        return self.table + 8 * i

    def frame(self, i):
        """Of frame i: +0 its picture, +2 its delay."""
        return self.picture(self.pictures) + 4 * i


def with_last_picture(data, rows, stream):
    """data with its last picture the last `rows` rows, inflated from stream: a
    byte more than they hold is past the canvas, where AddressSanitizer sees it."""
    at = Fields(data)
    entry = at.picture(at.pictures - 1)
    offset, = struct.unpack_from("<I", data, entry)
    data = data[:offset] + stream + b"\0" * (-(offset + len(stream)) % 4)
    return poke(data, entry + 4, "HBB", len(stream), at.height - rows, rows)


# Deflate streams that zlib would not write, or not when asked.

def bits(*fields):
    """The (value, count) fields as deflate packs them: from the lowest bit, or
    from the highest when count is negative, as Huffman codes go."""
    acc = n = 0
    for value, count in fields:
        for i in range(count) if count > 0 else reversed(range(-count)):
            acc |= (value >> i & 1) << n
            n += 1
    return acc.to_bytes((n + 7) // 8, "little")


def stored(data, last=1, check=0xFFFF):
    """A block of data as it is."""
    return bytes([last]) + struct.pack("<HH", len(data), len(data) ^ check) + data


def fixed(*fields):
    """A last block in the fixed codes."""
    return bits((1, 1), (1, 2), *fields)


FIXED_END = (0, -7)


def fixed_literals(data):
    """Bytes below 144, which have codes of 8 bits."""
    return [(0x30 + b, -8) for b in data]


def fixed_copy(distance_code, extra=0, extra_bits=0):
    """A copy of 3 bytes."""
    return [(1, -7), (distance_code, -5), (extra, extra_bits)]


def own_codes(lengths, distances, length_code, *fields):
    """A last block with its own codes: how many of each, and the bits that
    length_code gives a length (0 to 15) or a repeat (16 to 18) in their list."""
    order = (16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15)
    return bits((1, 1), (2, 2), (lengths - 257, 5), (distances - 1, 5), (len(order) - 4, 4),
                *[(length_code(symbol), 3) for symbol in order], *fields)


def dynamic(lengths, distances, *fields):
    """A last block with its own codes, given by the length of every symbol's:
    each length is written in 4 bits, none as a repeat."""
    return own_codes(len(lengths), len(distances), lambda symbol: 4 if symbol < 16 else 0,
                     *[(length, -4) for length in lengths + distances], *fields)


# The codes of zeros(): a byte 0, the end of the block, a copy of 3 bytes.
ZERO, END, COPY = (0, -1), (2, -2), (3, -2)


def zeros(distances, *fields):
    return dynamic([1] + [0] * 255 + [2, 2], distances, *fields)


def repeated(distances, count):
    """A row of the byte 0. Two codes of `count` bits write the list of lengths:
    a length of 1, and a repeat of zeros, the last of which ends the list when
    it has 11 distances."""
    length, repeat = (0, -count), (1, -count)
    return own_codes(257, distances, lambda symbol: count if symbol in (1, 18) else 0,
                     length, repeat, (127, 7), repeat, (106, 7), length, repeat, (0, 7),
                     *[ZERO] * 11, (1, -1))


def write_cases():
    """Fills cases; returns the pack whose bytes main() changes in turn."""
    # Picture 0 is the dictionary, picture 1 is empty, the last is a band of rows.
    front = drawing(21, 16, 15, [(0, 16, 10), (0, 0, 0), (0, 16, 1), (0, 16, 65535), (4, 7, 2)])
    back = drawing(12, 9, 40, [(0, 9, 5), (2, 3, 6)])
    one = whole("one animation, 4 bits, an odd width, an empty picture", [front], "Test")
    whole("two animations, 4 and 8 bits", [front, back], "テスト")
    whole("two animations, 8 and 4 bits", [back, front])
    whole("4 bits, an even width", [drawing(8, 5, 3, [(0, 5, 3), (1, 2, 4)])])
    whole("8 bits, an odd width, an empty picture", [drawing(9, 6, 16, [(0, 6, 3), (0, 0, 3), (3, 3, 4)])])
    whole("255 colours", [drawing(20, 20, 255, [(0, 20, 7)])])
    whole("255 rows", [drawing(3, 255, 4, [(0, 255, 7), (254, 1, 7)])])
    whole("one pixel", [gif(1, 1, [(0, 0, 0), (9, 8, 7)], [{"rect": (0, 0, 1, 1), "pixels": b"\1"}])])
    anim = gifpics.animation(front)
    at = Fields(one)
    empty, last = at.picture(1), at.picture(at.pictures - 1)
    band_rows = one[last + 7]
    assert one[empty + 7] == 0 and 0 < band_rows < at.height

    # The file's header.
    same(REFUSE, "an empty file", b"")
    same(REFUSE, "a file cut inside its header", one[:20])
    same(REFUSE, "a file cut by a byte", one[:-1])
    same(REFUSE, "bytes after the total length", one + b"\0" * 4)
    same(REFUSE, "another magic", b"SPK2" + one[4:])
    same(REFUSE, "a wrong CRC-32", one[:12] + b"\0" * 4 + one[16:])
    same(REFUSE, "no animation", poke(one, 4, "H", 0))
    same(ACCEPT, "three animations", assemble([anim] * 3, 44))
    differs(STRUCT_ERROR, "more animations than the file holds", poke(one, 4, "H", 0xFFFF))
    same(ACCEPT, "the header's zero field set", poke(one, 6, "H", 1))
    same(ACCEPT, "a name in both alphabets", poke(one, 16, "16s", "Aテ".encode("utf-8")))
    differs(NAME_BYTES, "a name that is not UTF-8", poke(one, 16, "B", 0xFF))
    differs(NAME_LENGTH, "a name without its closing NUL", poke(one, 16, "16s", b"A" * 16))

    # An animation's offset and header.
    differs(UNCHECKED, "an animation at an offset that is no multiple of 4", assemble([anim], 38))
    differs(STRUCT_ERROR, "an animation past the end", poke(one, 32, "I", len(one)))
    differs(STRUCT_ERROR, "an animation whose header the end cuts", poke(one, 32, "I", len(one) - 12))
    differs(UNCHECKED, "a width of 0", poke(one, at.base, "H", 0))
    same(ACCEPT, "a width that takes in the pad nibble", poke(one, at.base, "H", at.width + 1))
    differs(UNCHECKED, "a width beyond the stride", poke(one, at.base, "H", at.width + 2))
    differs(UNCHECKED, "a height of 0", poke(one, at.base + 2, "H", 0))
    differs(UNCHECKED, "a height below picture 0's rows", poke(one, at.base + 2, "H", at.height - 1))
    differs(UNCHECKED, "a height above picture 0's rows", poke(one, at.base + 2, "H", at.height + 1))
    differs(UNCHECKED, "a height of 256", poke(one, at.base + 2, "H", 256))
    differs(UNCHECKED, "2 bits a pixel", poke(one, at.base + 4, "B", 2))
    differs(UNCHECKED, "8 bits a pixel with the stride of 4", poke(one, at.base + 4, "B", 8))
    differs(UNCHECKED, "no colour", assemble(
        [gifpics.Animation(4, 3, [(1, 2, 3)], [b"\0" * 12], [(0, 5)])], 36, without_colours))
    differs(UNCHECKED, "16 colours at 4 bits a pixel", poke(one, at.base + 5, "B", 16))
    differs(UNCHECKED, "no picture", poke(one, at.base + 6, "H", 0))
    differs(STRUCT_ERROR, "more pictures than the file holds", poke(one, at.base + 6, "H", 0xFFFF))
    differs(UNCHECKED, "no frame", poke(one, at.base + 8, "H", 0))
    differs(STRUCT_ERROR, "more frames than the file holds", poke(one, at.base + 8, "H", 0xFFFF))
    same(REFUSE, "a stride of a byte more", poke(one, at.base + 10, "H", at.stride + 1))
    same(ACCEPT, "the animation's zero field set", poke(one, at.base + 12, "I", 1))

    # The table of pictures.
    differs(UNCHECKED, "picture 0 from row 1", poke(one, at.picture(0) + 6, "B", 1))
    same(ACCEPT, "a band on other rows", poke(one, last + 6, "B", 0))
    differs(UNCHECKED, "a band past the last row", poke(one, last + 6, "B", at.height - 1))
    same(REFUSE, "a band of a row more than its stream", poke(one, last + 7, "B", band_rows + 1))
    same(REFUSE, "a band of a row fewer than its stream", poke(one, last + 7, "B", band_rows - 1))
    same(ACCEPT, "an empty picture after the last row", poke(one, empty + 6, "B", at.height))
    differs(UNCHECKED, "an empty picture past that", poke(one, empty + 6, "B", at.height + 1))
    same(REFUSE, "a stream that starts past the end", poke(one, last, "I", len(one) + 4))
    differs(UNCHECKED, "a stream that runs past the end", poke(one, last + 4, "H", 0xFFFF))
    # 03 00 is the empty picture's stream, here in the header's zero field.
    differs(UNCHECKED, "a stream before the tables' end",
            poke(poke(one, at.base + 12, "H", 3), empty, "IH", at.base + 12, 2))

    # The table of frames.
    differs(UNCHECKED, "a frame of a picture that is not there", poke(one, at.frame(1), "H", at.pictures))
    same(ACCEPT, "a delay of 0", poke(one, at.frame(1) + 2, "H", 0))
    same(ACCEPT, "a delay of 1", poke(one, at.frame(1) + 2, "H", 1))

    # Streams: the last picture's, one row unless the case says otherwise.
    row = bytes(range(0x11, 0x11 + at.stride))
    dictionary = at.stride * at.height
    assert 129 <= dictionary < 193, "distance code 14 holds 129 to 192"

    def picture(stream, rows=1):
        return with_last_picture(one, rows, stream)

    same(ACCEPT, "a stored block", picture(stored(row)))
    same(ACCEPT, "two stored blocks", picture(stored(row[:4], last=0) + stored(row[4:])))
    same(ACCEPT, "a block in the fixed codes", picture(fixed(*fixed_literals(row), FIXED_END)))
    same(ACCEPT, "a block in its own codes", picture(zeros([1, 1], *[ZERO] * 8, COPY, (0, -1), END)))
    same(ACCEPT, "a block without distance codes", picture(zeros([0], *[ZERO] * 11, END)))
    same(ACCEPT, "bytes after the stream's end", picture(stored(row) + b"\0\1\2"))
    same(ACCEPT, "a copy from the dictionary's first byte", picture(
        fixed(*fixed_copy(14, dictionary - 129, 6), *fixed_literals(row[3:]), FIXED_END)))
    differs(ZLIB_ERROR, "a copy from before the dictionary", picture(
        fixed(*fixed_copy(14, dictionary - 129 + 1, 6), *fixed_literals(row[3:]), FIXED_END)))
    same(REFUSE, "no stream", picture(b""))
    same(REFUSE, "a stream of a byte fewer than its row", picture(stored(row[:-1])))
    same(REFUSE, "a stored block of a byte more than its row", picture(stored(row + b"\0")))
    same(REFUSE, "a copy past the row's end", picture(
        fixed(*fixed_literals(row[:-2]), *fixed_copy(0), FIXED_END)))
    differs(NO_END, "a literal more than the row", picture(zeros([0], *[ZERO] * 12, END)))
    same(REFUSE, "a stored block cut in its lengths", picture(stored(row)[:3]))
    same(REFUSE, "a stored block cut in its data", picture(stored(row)[:-1]))
    differs(NO_END, "no last block", picture(stored(row, last=0)))
    differs(NO_END, "a block without its end", picture(fixed(*fixed_literals(row))))
    differs(ZLIB_ERROR, "a stored block with a wrong length check", picture(stored(row, check=0)))
    # Its bits after the type are a whole block in its own codes.
    own = zeros([0], *[ZERO] * 11, END)
    differs(ZLIB_ERROR, "a block of type 3", picture(bytes([own[0] | 3 << 1]) + own[1:]))
    differs(ZLIB_ERROR, "length code 286", picture(fixed((0xC6, -8), (0, -5), FIXED_END)))
    differs(ZLIB_ERROR, "distance code 30", picture(
        fixed(*fixed_copy(30), *fixed_literals(row[3:]), FIXED_END)))
    # From here a stream breaks one rule and is whole otherwise, wherever that
    # can be, so that a reader without the rule accepts it.
    differs(ZLIB_ERROR, "287 length codes", picture(
        dynamic([1] + [0] * 255 + [1] + [0] * 30, [0], *[ZERO] * 11, (1, -1))))
    differs(ZLIB_ERROR, "31 distance codes", picture(zeros([0] * 31, *[ZERO] * 11, END)))
    same(REFUSE, "a block cut in its codes", picture(bits((1, 1), (2, 2), (0, 5))))
    # Its codes, once three lengths of 0 are read for the repeat: the byte 3 and the end.
    differs(ZLIB_ERROR, "a repeat with no length before it", picture(
        own_codes(257, 11, lambda symbol: {1: 1, 16: 2, 18: 2}.get(symbol, 0),
                  (2, -2), (0, 2), (0, -1), (3, -2), (127, 7), (3, -2), (103, 7), (0, -1), (3, -2), (0, 7),
                  *[(0, -1)] * 11, (1, -1))))
    same(ACCEPT, "a repeat up to the last code", picture(repeated(11, 1)))
    differs(ZLIB_ERROR, "a repeat past the last code", picture(repeated(1, 1)))
    differs(ZLIB_ERROR, "two codes of two bits for the lengths", picture(repeated(11, 2)))
    differs(ZLIB_ERROR, "a lone code of one bit for the lengths", picture(
        own_codes(257, 1, lambda symbol: symbol == 0, *[(0, -1)] * 258)))
    differs(ZLIB_ERROR, "no code for the end", picture(dynamic([1] + [0] * 256 + [1], [0])))
    differs(ZLIB_ERROR, "more length codes than their bits allow", picture(
        dynamic([1] + [0] * 255 + [1, 1], [0], *[ZERO] * 11, (1, -1))))
    differs(ZLIB_ERROR, "more distance codes than their bits allow", picture(
        zeros([1, 1, 1], *[ZERO] * 11, END)))
    differs(ZLIB_ERROR, "two length codes of two bits", picture(
        dynamic([2] + [0] * 255 + [2], [0], *[(0, -2)] * 11, (1, -2))))
    differs(ZLIB_ERROR, "two distance codes of two bits", picture(zeros([2, 2], *[ZERO] * 11, END)))
    same(ACCEPT, "a lone distance code of one bit", picture(zeros([1], *[ZERO] * 8, COPY, (0, -1), END)))
    differs(ONE_CODE, "a lone distance code of two bits",
            picture(zeros([2], *[ZERO] * 8, COPY, (0, -2), END)))
    # Only the end of the block has a code: an empty picture.
    same(ACCEPT, "a lone length code of one bit", picture(dynamic([0] * 256 + [1], [0], (0, -1)), 0))
    differs(ONE_CODE, "a lone length code of two bits",
            picture(dynamic([0] * 256 + [2], [0], (0, -2)), 0))
    return one


# The two readers. Each gives (verdict, what it read as harness.c prints it, or why not).

def read_by_device(program, packs):
    with tempfile.TemporaryDirectory() as d:
        for i, data in enumerate(packs):
            with open(os.path.join(d, str(i)), "wb") as f:
                f.write(data)
        r = subprocess.run([program] + [str(i) for i in range(len(packs))], cwd=d,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    out = []
    for block in r.stdout.split("pack ")[1:]:
        lines = block.splitlines()[1:]
        verdict, _, why = lines.pop().partition(": ") if lines else ("nothing", "", "")
        out.append((verdict, why if verdict == REFUSE else "\n".join(lines)))
    if r.returncode != 0 or len(out) != len(packs):
        sys.exit("%sFAIL the program ended with exit code %d in pack %d of %d (from 0)"
                 % (r.stderr, r.returncode, len(out) - 1, len(packs)))
    return out


def read_by_python(data):
    try:
        _, _, name = sprite_pack.header(data)
        anims = sprite_pack.unpack(data)
    except sprite_pack.PackError as e:
        return REFUSE, str(e)
    except Exception as e:  # what sprite_pack.py would end with a traceback on
        return CRASH, "%s: %s" % (type(e).__name__, e)
    lines = ["name " + name.encode("utf-8").hex()]
    for a in anims:
        lines.append("animation %d %d" % (a.width, a.height))
        lines.append("palette " + b"".join(bytes(rgb) for rgb in a.palette).hex())
        lines += ["picture " + p.hex() for p in a.pictures]
        lines += ["frame %d %d" % frame for frame in a.order]
    return ACCEPT, "\n".join(lines)


def judge(case, device, python):
    """What is wrong with how the case was read, None when nothing is."""
    for reader, expected, (verdict, detail) in (("the device", case.device, device),
                                                ("sprite_pack.py", case.python, python)):
        if verdict != expected:
            return "%s: %s, not %s%s" % (reader, verdict, expected,
                                         "" if verdict == ACCEPT else " (%s)" % detail)
    if device[0] == python[0] == ACCEPT and (device[1] == python[1]) != (case.why is None):
        return "both read the same: no longer a difference" if case.why else "they read it differently"
    return None


def main(argv):
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    program = os.path.abspath(argv[0])
    one = write_cases()
    failures = 0
    for case, device in zip(cases, read_by_device(program, [c.data for c in cases])):
        wrong = judge(case, device, read_by_python(case.data))
        if wrong:
            failures += 1
            print("FAIL %s: %s" % (case.name, wrong))
        elif case.why:
            print("differs: %s: the device: %s, sprite_pack.py: %s; %s"
                  % (case.name, case.device, case.python, case.why))
    different = sum(1 for c in cases if c.why)

    changed = [(i, x, poke(one, i, "B", one[i] ^ x))
               for i in range(sprite_pack.HEADER, len(one)) for x in (0x01, 0x80, 0xFF)]
    apart = 0
    for (i, x, data), device in zip(changed, read_by_device(program, [c[2] for c in changed])):
        python = read_by_python(data)
        apart += device[0] != python[0]
        if device[0] == python[0] == ACCEPT and device[1] != python[1]:
            failures += 1
            print("FAIL byte %d ^ 0x%02x: they read it differently" % (i, x))
    print("sprite-pack: %d cases: %d read alike, %d differently; of %d packs with a byte changed, "
          "%d differently; %d failures" % (len(cases), len(cases) - different, different,
                                           len(changed), apart, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
