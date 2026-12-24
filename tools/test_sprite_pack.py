"""Tests of gifpics.py and sprite_pack.py on GIFs written here (no personal
file enters the repository): python3 -m unittest discover tools."""
import contextlib
import io
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gifpics  # noqa: E402
import sprite_pack  # noqa: E402


def lzw_encode(min_size, pixels):
    """A GIF image data stream: code size byte, sub-blocks, terminator."""
    clear = 1 << min_size
    eoi = clear + 1
    next_code = clear + 2
    code_size = min_size + 1
    bits = []  # (code, width)
    table = {}
    bits.append((clear, code_size))
    if pixels:
        prefix = pixels[0]
        for px in pixels[1:]:
            key = (prefix << 8) | px
            code = table.get(key)
            if code is not None:
                prefix = code
                continue
            bits.append((prefix, code_size))
            if next_code < 4096:
                table[key] = next_code
                if next_code == (1 << code_size):
                    code_size += 1
                next_code += 1
            else:
                bits.append((clear, code_size))
                table = {}
                next_code = clear + 2
                code_size = min_size + 1
            prefix = px
        bits.append((prefix, code_size))
    bits.append((eoi, code_size))
    out = bytearray()
    acc = 0
    n = 0
    for code, width in bits:
        acc |= code << n
        n += width
        while n >= 8:
            out.append(acc & 0xFF)
            acc >>= 8
            n -= 8
    if n:
        out.append(acc & 0xFF)
    blocks = b"".join(bytes([len(out[i:i + 255])]) + bytes(out[i:i + 255]) for i in range(0, len(out), 255))
    return bytes([min_size]) + blocks + b"\0"


def gif(width, height, gct, frames, version=b"GIF89a", trailer=True):
    """A GIF: gct = [(r, g, b)...] (a power of two long), frames = dicts with
    rect, pixels (indices, row-major), and optional delay, disposal,
    transparent, interlaced, lct, control (False to omit the GCE)."""
    out = bytearray(version)
    out += struct.pack("<HHBBB", width, height, 0x80 | (len(gct).bit_length() - 2), 0, 0)
    out += b"".join(bytes(c) for c in gct)
    for fr in frames:
        if fr.get("control", True):
            flags = fr.get("disposal", 0) << 2 | (1 if fr.get("transparent") is not None else 0)
            out += b"\x21\xF9\x04" + bytes([flags]) + struct.pack("<H", fr.get("delay", 0))
            out += bytes([fr.get("transparent") or 0, 0])
        x, y, w, h = fr["rect"]
        lct = fr.get("lct")
        iflags = (0x80 | (len(lct).bit_length() - 2) if lct else 0) | (0x40 if fr.get("interlaced") else 0)
        out += b"\x2C" + struct.pack("<HHHHB", x, y, w, h, iflags)
        if lct:
            out += b"".join(bytes(c) for c in lct)
        px = fr["pixels"]
        if fr.get("interlaced"):
            rows = [px[r * w:(r + 1) * w] for r in range(h)]
            order = [r for start, step in ((0, 8), (4, 8), (2, 4), (1, 2)) for r in range(start, h, step)]
            px = b"".join(rows[r] for r in order)
        ncol = len(lct or gct)
        out += lzw_encode(max(2, (ncol - 1).bit_length()), px)
    if trailer:
        out += b"\x3B"
    return bytes(out)


PAL4 = [(0, 0, 0), (255, 0, 0), (0, 255, 0), (0, 0, 255)]


def square(w, h, value):
    return bytes([value]) * (w * h)


class GifPicsTest(unittest.TestCase):
    def test_truncated_header_is_an_error(self):
        for data in (b"", b"GIF89a", b"GIF89a\x03\x00\x01", b"GIF89a\x03\x00\x01\x00\x00\x00"):
            with self.assertRaises(gifpics.GifError):
                gifpics.animation(data)

    def test_one_frame_no_transparency(self):
        a = gifpics.animation(gif(3, 2, PAL4, [{"rect": (0, 0, 3, 2), "pixels": bytes([1, 2, 3, 3, 2, 1])}]))
        self.assertEqual((a.width, a.height), (3, 2))
        self.assertEqual(a.palette, [(255, 0, 0), (0, 255, 0), (0, 0, 255)])
        self.assertEqual(a.pictures, [bytes([1, 2, 3, 3, 2, 1])])
        self.assertEqual(a.order, [(0, 0)])

    def test_transparency_and_disposal(self):
        # Frame 1 paints the whole canvas red; frame 2 a transparent-holed
        # green square (disposal 2) over the middle; frame 3 a blue pixel
        # (disposal 3); frame 4 paints nothing new.
        frames = [
            {"rect": (0, 0, 4, 4), "pixels": square(4, 4, 1), "disposal": 1, "delay": 5},
            {"rect": (1, 1, 2, 2), "pixels": bytes([2, 0, 0, 2]), "transparent": 0, "disposal": 2, "delay": 1},
            {"rect": (0, 0, 1, 1), "pixels": bytes([3]), "disposal": 3, "delay": 0},
            {"rect": (3, 3, 1, 1), "pixels": bytes([0]), "transparent": 0, "delay": 20},
        ]
        a = gifpics.animation(gif(4, 4, PAL4, frames))
        red, green, blue = 1, 2, 3
        p1 = square(4, 4, red)
        p2 = bytearray(p1)
        p2[1 * 4 + 1] = green
        p2[2 * 4 + 2] = green
        p3 = bytearray(p1)
        p3[1 * 4 + 1] = 0
        p3[1 * 4 + 2] = 0
        p3[2 * 4 + 1] = 0
        p3[2 * 4 + 2] = 0
        p3[0] = blue
        p4 = bytearray(p3)
        p4[0] = red
        self.assertEqual(a.pictures, [p1, bytes(p2), bytes(p3), bytes(p4)])
        self.assertEqual(a.order, [(0, 5), (1, 1), (2, 0), (3, 20)])

    def test_same_picture_once(self):
        frames = [{"rect": (0, 0, 2, 1), "pixels": bytes([1, 1]), "delay": 3},
                  {"rect": (0, 0, 2, 1), "pixels": bytes([2, 2]), "delay": 3},
                  {"rect": (0, 0, 2, 1), "pixels": bytes([1, 1]), "delay": 7}]
        a = gifpics.animation(gif(2, 1, PAL4, frames))
        self.assertEqual(len(a.pictures), 2)
        self.assertEqual(a.order, [(0, 3), (1, 3), (0, 7)])

    def test_interlaced_equals_plain(self):
        px = bytes((r * 7 + c) % 3 + 1 for r in range(9) for c in range(5))
        plain = gifpics.animation(gif(5, 9, PAL4, [{"rect": (0, 0, 5, 9), "pixels": px}]))
        laced = gifpics.animation(gif(5, 9, PAL4, [{"rect": (0, 0, 5, 9), "pixels": px, "interlaced": True}]))
        self.assertEqual(plain.pictures, laced.pictures)

    def test_local_colour_table(self):
        lct = [(9, 9, 9), (8, 8, 8)]
        frames = [{"rect": (0, 0, 1, 1), "pixels": bytes([1])},
                  {"rect": (0, 0, 1, 1), "pixels": bytes([1]), "lct": lct}]
        a = gifpics.animation(gif(1, 1, PAL4, frames))
        self.assertEqual(a.palette, [(255, 0, 0), (8, 8, 8)])
        self.assertEqual(a.pictures, [bytes([1]), bytes([2])])

    def test_frame_without_control_and_clipping(self):
        frames = [{"rect": (1, 1, 3, 3), "pixels": square(3, 3, 2), "control": False}]
        a = gifpics.animation(gif(2, 2, PAL4, frames))
        self.assertEqual(a.palette, [(0, 255, 0)])
        self.assertEqual(a.pictures, [bytes([0, 0, 0, 1])])
        self.assertEqual(a.order, [(0, 0)])

    def test_short_and_long_pixel_streams(self):
        a = gifpics.animation(gif(2, 2, PAL4, [{"rect": (0, 0, 2, 2), "pixels": bytes([1, 2, 3, 1, 2, 2])}]))
        self.assertEqual(a.pictures, [bytes([1, 2, 3, 1])])
        a = gifpics.animation(gif(2, 2, PAL4, [{"rect": (0, 0, 2, 2), "pixels": bytes([3, 1]), "transparent": 0}]))
        # Values follow the frame's colour indices in ascending order.
        self.assertEqual(a.palette, [(255, 0, 0), (0, 0, 255)])
        self.assertEqual(a.pictures, [bytes([2, 1, 0, 0])])

    def test_cut_file_plays_the_complete_frames(self):
        data = gif(2, 1, PAL4, [{"rect": (0, 0, 2, 1), "pixels": bytes([1, 2])},
                                {"rect": (0, 0, 2, 1), "pixels": bytes([2, 1])}], trailer=False)
        a = gifpics.animation(data[:-3])
        self.assertEqual(len(a.order), 1)
        with self.assertRaises(gifpics.GifError):
            gifpics.animation(data[:20])

    def test_errors(self):
        with self.assertRaises(gifpics.GifError):
            gifpics.animation(b"PNG\r\n")
        with self.assertRaises(gifpics.GifError):
            gifpics.animation(gif(2, 1, PAL4, []))
        many = [(i, i, i) for i in range(256)]
        frames = [{"rect": (0, 0, 16, 16), "pixels": bytes(range(256))}]
        with self.assertRaises(gifpics.GifError):
            gifpics.animation(gif(16, 16, many, frames))
        a = gifpics.animation(gif(16, 16, many, [{"rect": (0, 0, 16, 16), "pixels": bytes(range(255)) + b"\0"}]))
        self.assertEqual(len(a.palette), 255)

    def test_gif87a(self):
        a = gifpics.animation(gif(1, 1, PAL4, [{"rect": (0, 0, 1, 1), "pixels": bytes([2]), "control": False}],
                                  version=b"GIF87a"))
        self.assertEqual(a.palette, [(0, 255, 0)])
        self.assertEqual(a.pictures, [bytes([1])])


class SpritePackTest(unittest.TestCase):
    def walking(self, width, height, colours, frames):
        gct = [(i * 9 % 256, i * 5 % 256, i * 3 % 256) for i in range(colours)]
        gct += [(0, 0, 0)] * ((1 << max(1, (len(gct) - 1).bit_length())) - len(gct))
        out = []
        for f in range(frames):
            px = bytes(((r * 5 + c * 3 + f) % (colours - 1)) + 1 if (r * 3 + c) % 7 else 0
                       for r in range(height) for c in range(width))
            out.append({"rect": (0, 0, width, height), "pixels": px, "transparent": 0, "disposal": 2,
                        "delay": f % 3})
        return gif(width, height, gct, out)

    def test_round_trip_four_and_eight_bits(self):
        for colours, bpp in ((5, 4), (16, 4), (17, 8), (40, 8)):
            front = self.walking(21, 10, colours, 6)
            back = self.walking(8, 9, 4, 3)
            data, infos = sprite_pack.pack([front, back], "Walker")
            self.assertEqual(infos[0]["bpp"], bpp)
            self.assertEqual(infos[0]["colours"], colours - 1)
            self.assertEqual(sprite_pack.check(data, [front, back]), [])
            n, total, name = sprite_pack.header(data)
            self.assertEqual((n, total, name), (2, len(data), "Walker"))
            anims = sprite_pack.unpack(data)
            self.assertEqual([a.order[0][1] for a in anims], [10, 10])
            # Delays 0 and 1 play as 10 (100 ms); 2 stays.
            self.assertEqual([d for _, d in anims[0].order], [10, 10, 2, 10, 10, 2])

    def test_one_animation_and_empty_name(self):
        front = self.walking(3, 3, 3, 2)
        data, infos = sprite_pack.pack([front])
        self.assertEqual(sprite_pack.header(data), (1, len(data), ""))
        self.assertEqual(sprite_pack.check(data, [front]), [])

    def test_each_animation_is_cropped_to_its_ink(self):
        # A 9x8 back view inking 4x3 at (2, 3) over its frames, a 3x3 front
        # view inking every edge: each is cut on its own, to the box all its
        # pictures ink together, and check() reads the GIFs the same way.
        back = gif(9, 8, PAL4, [
            {"rect": (2, 3, 2, 2), "pixels": square(2, 2, 1), "transparent": 0, "disposal": 2},
            {"rect": (4, 4, 2, 2), "pixels": square(2, 2, 2), "transparent": 0, "disposal": 2},
        ])
        front = self.walking(3, 3, 3, 2)
        data, infos = sprite_pack.pack([front, back])
        self.assertEqual([(i["width"], i["height"]) for i in infos], [(3, 3), (4, 3)])
        anims = sprite_pack.unpack(data)
        self.assertEqual(anims[1].pictures, [
            bytes([1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0]),
            bytes([0, 0, 0, 0, 0, 0, 2, 2, 0, 0, 2, 2]),
        ])
        self.assertEqual(sprite_pack.check(data, [front, back]), [])
        self.assertTrue(sprite_pack.check(data, [back, front]))

    def test_a_blank_animation_is_refused_not_cropped_away(self):
        blank = gif(5, 4, PAL4, [{"rect": (0, 0, 5, 4), "pixels": square(5, 4, 0), "transparent": 0}])
        anim = sprite_pack.crop(gifpics.animation(blank))
        self.assertEqual((anim.width, anim.height), (5, 4))
        with self.assertRaises(sprite_pack.PackError):
            sprite_pack.pack([blank])

    def test_picture_zero_is_the_whole_canvas(self):
        walking = self.walking(7, 5, 6, 4)
        data, _ = sprite_pack.pack([walking])
        base, = struct.unpack_from("<I", data, sprite_pack.HEADER)
        W, H, bpp, ncol, npic, nfr, stride = struct.unpack_from("<HHBBHHH", data, base)
        entries = base + 16 + 3 * ncol + -(3 * ncol) % 4
        off, length, y0, rows = struct.unpack_from("<IHBB", data, entries)
        self.assertEqual((y0, rows), (0, H))
        # Its stream lies between the tables and the end of the file, and
        # inflates without a dictionary.
        self.assertGreaterEqual(off, entries + 8 * npic + 4 * nfr)
        self.assertLessEqual(off + length, len(data))
        packed = sprite_pack.inflate(data[off:off + length], H * stride)
        self.assertEqual(sprite_pack.unpack_rows(packed, W, H, bpp),
                         sprite_pack.crop(gifpics.animation(walking)).pictures[0])

    def test_corruption_is_seen(self):
        data, _ = sprite_pack.pack([self.walking(9, 9, 7, 5)], "X")
        for pos in (0, 9, 13, len(data) - 1):
            bad = bytearray(data)
            bad[pos] ^= 1
            with self.assertRaises(sprite_pack.PackError):
                sprite_pack.unpack(bytes(bad))
        for length in range(len(data)):
            with self.assertRaises(sprite_pack.PackError):
                sprite_pack.unpack(data[:length])

    @staticmethod
    def poke(data, at, fmt, *values):
        """data with the fields at offset `at` replaced and the CRC-32 made right."""
        new = struct.pack("<" + fmt, *values)
        data = data[:at] + new + data[at + len(new):]
        return data[:12] + struct.pack("<I", zlib.crc32(data[16:])) + data[16:]

    def test_a_pack_that_breaks_a_rule_is_refused(self):
        # The device's rules too: scripts/harness/sprite-pack compares the two.
        data, (info,) = sprite_pack.pack([self.walking(9, 8, 6, 4)], "X")
        base = sprite_pack.HEADER + 4
        W, H, npic, nfr = info["width"], info["height"], info["pictures"], info["frames"]
        entry = base + 16 + 3 * info["colours"] + -3 * info["colours"] % 4
        last = entry + 8 * (npic - 1)
        frame = entry + 8 * npic
        tables_end = frame + 4 * nfr
        self.assertEqual(struct.unpack_from("<I", data, entry), (tables_end,))
        for name, at, fmt, values in (
                ("no animation", 4, "H", [0]),
                ("three animations", 4, "H", [3]),
                ("an offset that is no multiple of 4", 32, "I", [base + 2]),
                ("an offset past the end", 32, "I", [len(data) - 12]),
                ("no width", base, "H", [0]),
                ("a width beyond the stride", base, "H", [W + 2]),
                ("no height", base + 2, "H", [0]),
                ("256 rows", base + 2, "H", [256]),
                ("2 bits a pixel", base + 4, "B", [2]),
                ("no colour", base + 5, "B", [0]),
                ("16 colours in 4 bits", base + 5, "B", [16]),
                ("no picture", base + 6, "H", [0]),
                ("pictures past the end", base + 6, "H", [65535]),
                ("no frame", base + 8, "H", [0]),
                ("frames past the end", base + 8, "H", [65535]),
                ("a stride of a byte more", base + 10, "H", [info["stride"] + 1]),
                ("a stream in the tables", entry, "I", [tables_end - 1]),
                ("a stream past the end", last, "I", [len(data) + 1]),
                ("a stream that runs past the end", last + 4, "H", [65535]),
                ("a stream cut short", last + 4, "H", [1]),
                ("picture 0 without its last row", entry + 7, "B", [H - 1]),
                ("rows past the canvas", last + 6, "B", [H]),
                ("a stream that is no deflate", tables_end, "B", [0xFF]),
                ("a frame of no picture", frame, "H", [npic]),
                ("a delay of 0", frame + 2, "H", [0]),
                ("a delay of 1", frame + 2, "H", [1])):
            with self.subTest(name), self.assertRaises(sprite_pack.PackError):
                sprite_pack.unpack(self.poke(data, at, fmt, *values))
        two = self.poke(data, frame + 2, "H", 2)
        self.assertEqual(sprite_pack.unpack(two)[0].order[0], (0, 2))

    def test_any_changed_byte_is_read_or_refused(self):
        data, _ = sprite_pack.pack([self.walking(9, 8, 6, 4), self.walking(5, 4, 20, 2)], "X")
        for at in range(16, len(data)):
            for bits in (0x01, 0x80, 0xFF):
                try:
                    sprite_pack.unpack(self.poke(data, at, "B", data[at] ^ bits))
                except sprite_pack.PackError:
                    pass

    def test_inflate_takes_a_whole_stream_of_its_size(self):
        stream = sprite_pack.deflate(b"abcdef")
        self.assertEqual(sprite_pack.inflate(stream, 6), b"abcdef")
        self.assertEqual(sprite_pack.inflate(stream + b"\0", 6), b"abcdef")
        self.assertEqual(sprite_pack.inflate(sprite_pack.deflate(b""), 0), b"")
        open_end = zlib.compressobj(9, zlib.DEFLATED, -15)
        open_end = open_end.compress(b"abcdef") + open_end.flush(zlib.Z_SYNC_FLUSH)
        for bad, size in ((stream, 5), (stream, 7), (stream, 0), (stream[:-1], 6), (b"", 0),
                          (open_end, 6), (b"\xff", 6)):
            with self.subTest(stream=bad, size=size), self.assertRaises(sprite_pack.PackError):
                sprite_pack.inflate(bad, size)

    def test_check_and_info_refuse_a_broken_pack(self):
        # Exit 2 with one line, where a traceback would be exit 1, a mismatch's.
        gif = self.walking(6, 6, 5, 3)
        data, _ = sprite_pack.pack([gif])
        with tempfile.TemporaryDirectory() as d:
            gif_path, path = os.path.join(d, "w.gif"), os.path.join(d, "w.spk")
            with open(gif_path, "wb") as f:
                f.write(gif)
            for bad in (b"", data[:20], self.poke(data, 36, "H", 0), self.poke(data, 42, "H", 65535)):
                with open(path, "wb") as f:
                    f.write(bad)
                for args in (["check", path, gif_path], ["info", path]):
                    out, err = io.StringIO(), io.StringIO()
                    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                        code = sprite_pack.main(args)
                    self.assertEqual((code, out.getvalue()), (2, ""), err.getvalue())
                    self.assertRegex(err.getvalue(), r"\Asprite_pack: [^\n]+\n\Z")

    def test_check_reports_a_different_gif(self):
        a = self.walking(6, 6, 5, 3)
        b = self.walking(6, 6, 5, 4)
        data, _ = sprite_pack.pack([a])
        self.assertEqual(sprite_pack.check(data, [b]), ["animation 0: 3 frames, the GIF 4"])
        self.assertEqual(sprite_pack.check(data, [a, a]), ["1 animation for 2 GIFs"])
        both, _ = sprite_pack.pack([a, b])
        self.assertEqual(sprite_pack.check(both, [a]), ["2 animations for 1 GIF"])
        one, _ = sprite_pack.pack([self.walking(6, 6, 5, 1)])
        self.assertEqual(sprite_pack.check(one, [a]), ["animation 0: 1 frame, the GIF 3"])

    def test_check_prints_the_mismatches_and_their_count(self):
        gifs = [self.walking(6, 6, 5, frames) for frames in (3, 4, 2)]
        with tempfile.TemporaryDirectory() as d:
            paths = [os.path.join(d, "%d.gif" % i) for i in range(len(gifs))]
            for path, gif in zip(paths, gifs):
                with open(path, "wb") as f:
                    f.write(gif)
            pack = os.path.join(d, "w.spk")
            with open(pack, "wb") as f:
                f.write(sprite_pack.pack(gifs[:2])[0])
            for args, code, printed in (
                    (paths[:2], 0, "check: ok\n"),
                    ([paths[0], paths[2]], 1, "animation 1: 4 frames, the GIF 2\ncheck: 1 mismatch\n"),
                    ([paths[1], paths[0]], 1, "animation 0: 3 frames, the GIF 4\n"
                                              "animation 1: 4 frames, the GIF 3\ncheck: 2 mismatches\n")):
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    self.assertEqual(sprite_pack.main(["check", pack] + args), code)
                self.assertEqual(out.getvalue(), printed)

    def test_name_rules(self):
        walking = self.walking(2, 2, 3, 1)
        # 16 bytes; a letter of neither alphabet; a control character; 18
        # bytes of katakana; the alphabets mixed; hiragana; a dakuten as a
        # combining mark (NFD); halfwidth katakana; a fullwidth small letter
        # (pkmn draws none).
        for name in ("A" * 16, "café", "tab\t", "テストテスト", "Aテ", "ぴ", "カ\u3099", "ｱ", "ａ"):
            with self.assertRaises(sprite_pack.PackError):
                sprite_pack.pack([walking], name)
        for name in ("A" * 15, "テストテス", "ガギグ♀", "テスト２", "ア♂Ｚ：", "ー"):
            data, _ = sprite_pack.pack([walking], name)
            self.assertEqual(sprite_pack.header(data)[2], name)
            self.assertEqual(data[16:32], name.encode("utf-8").ljust(16, b"\0"))

    def test_a_name_no_rule_allows_is_read_as_the_device_reads_it(self):
        # The device plays such a pack and leaves its name row empty.
        data, _ = sprite_pack.pack([self.walking(2, 2, 3, 1)], "A")
        for field, name in ((b"A" * 16, b"A" * 15), (b"\xffA", b"\xffA"),
                            ("テストテスト".encode("utf-8")[:16], "テストテス".encode("utf-8"))):
            bad = self.poke(data, 16, "16s", field)
            read = sprite_pack.header(bad)[2]
            self.assertEqual(read.encode("utf-8", "surrogateescape"), name)
            self.assertEqual(len(sprite_pack.unpack(bad)), 1)
        self.assertEqual(sprite_pack.name_kind(b"\xffA".decode("utf-8", "surrogateescape")),
                         "a name the HP bar cannot show")

    def test_the_sprite_sender_has_the_same_katakana_ranges(self):
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sprite-sender", "Sources",
                            "SpriteSenderCore", "SpriteName.swift")
        with open(path, encoding="utf-8") as f:
            literal = re.search(r"katakanaRanges: \[ClosedRange<UInt32>\] = \[(.*?)\]", f.read(), re.S).group(1)
        ranges = [tuple(int(end, 16) for end in item.split("..."))
                  for item in re.split(r"[,\s]+", literal) if item]
        self.assertEqual(ranges, list(sprite_pack.KATAKANA_RANGES))

    def test_name_kind_says_the_alphabet_only(self):
        self.assertEqual(sprite_pack.name_kind(""), "no name")
        self.assertEqual(sprite_pack.name_kind("A" * 15), "an ASCII name")
        self.assertEqual(sprite_pack.name_kind("ア♂Ｚ："), "a katakana name")
        for name in ("A" * 16, "テストテスト", "Aテ", "ぴ"):
            self.assertEqual(sprite_pack.name_kind(name), "a name the HP bar cannot show", name)

    def test_info_says_the_alphabet_never_the_length(self):
        # The whole output: a length on any line fails.
        gif = self.walking(2, 2, 3, 1)
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sprite_pack.py")
        with tempfile.TemporaryDirectory() as d:
            for name, kind in (("Test one", "an ASCII name"), ("テストテス", "a katakana name"), ("", "no name")):
                data, _ = sprite_pack.pack([gif], name)
                path = os.path.join(d, "w.spk")
                with open(path, "wb") as f:
                    f.write(data)
                r = subprocess.run([sys.executable, script, "info", path], capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout, "1 animation, %d bytes, %s\n"
                                 "animation 0: 2x2 colours 2 pictures 1 frames 1\n" % (len(data), kind))

    def test_name_on_stdin(self):
        # `--name-stdin`: the bytes as they are (a decomposed argument is what
        # it avoids), one line end dropped, a wrong name refused like an
        # argument's; `--name -` stays the name "-".
        gif = self.walking(2, 2, 3, 1)
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sprite_pack.py")
        with tempfile.TemporaryDirectory() as d:
            gif_path = os.path.join(d, "w.gif")
            with open(gif_path, "wb") as f:
                f.write(gif)
            out = os.path.join(d, "w.spk")
            for stdin, name in ((b"\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88\n", "テスト"), (b"Ab\r\n", "Ab"), (b"", "")):
                r = subprocess.run([sys.executable, script, "pack", "--name-stdin", "-o", out, gif_path],
                                   input=stdin, capture_output=True)
                self.assertEqual(r.returncode, 0, r.stderr)
                with open(out, "rb") as f:
                    self.assertEqual(sprite_pack.header(f.read())[2], name)
            for stdin in (b"\xe3\x82\xab\xe3\x82\x99", b"\xff", b"A" * 16):
                r = subprocess.run([sys.executable, script, "pack", "--name-stdin", "-o", out, gif_path],
                                   input=stdin, capture_output=True)
                self.assertEqual(r.returncode, 2, stdin)
                self.assertTrue(r.stderr.startswith(b"sprite_pack: "), r.stderr)
            for args in (["pack", "--name", "X", "-o", out, os.path.join(d, "none.gif")],
                         ["pack", "--name", "X", "-o", out, d],
                         ["pack", "--name", "X", "-o", d, gif_path],
                         ["pack", "--name", "X", "-o", os.path.join(d, "none", "w.spk"), gif_path],
                         ["check", os.path.join(d, "none.spk"), gif_path],
                         ["info", os.path.join(d, "none.spk")]):
                r = subprocess.run([sys.executable, script] + args, capture_output=True)
                self.assertEqual(r.returncode, 2, args)
                self.assertTrue(r.stderr.startswith(b"sprite_pack: "), r.stderr)
                self.assertNotIn(d.encode(), r.stderr, "no path: a GIF's names its subject")
            r = subprocess.run([sys.executable, script, "pack", "--name-stdin", "-o", out, gif_path],
                               input=b"Plain", capture_output=True)
            self.assertEqual(r.returncode, 0)
            self.assertNotIn(b"Plain", r.stdout + r.stderr, "nothing printed names the sprite")
            r = subprocess.run([sys.executable, script, "pack", "--name", "-", "-o", out, gif_path],
                               input=b"not read", capture_output=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(out, "rb") as f:
                self.assertEqual(sprite_pack.header(f.read())[2], "-")

    def test_pack_rows(self):
        pic = bytes([1, 2, 3, 4, 5, 6])
        packed = sprite_pack.pack_rows(pic, 3, 2, 4)
        self.assertEqual(packed, bytes([0x12, 0x30, 0x45, 0x60]))
        self.assertEqual(sprite_pack.unpack_rows(packed, 3, 2, 4), pic)
        self.assertEqual(sprite_pack.pack_rows(pic, 3, 2, 8), pic)


if __name__ == "__main__":
    unittest.main()
