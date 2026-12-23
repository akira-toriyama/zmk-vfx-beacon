"""Tests of pkmn_font.py on a TTF written here, one glyph for every character
(the pkmn TTF is not in the repository): python3 -m unittest discover tools."""
import contextlib
import io
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pkmn_font  # noqa: E402

DOT = 128
# The glyph: a square of 7 x 7 dots on the base line.
CORNERS = ((0, 0), (0, 7 * DOT), (7 * DOT, 7 * DOT), (7 * DOT, 0))


def outline(ends=(3,)):
    """The glyph's glyf entry: ends are the last points of its contours."""
    out = struct.pack(">5h", len(ends), 0, 0, 7 * DOT, 7 * DOT)
    out += struct.pack(">%dH" % len(ends), *ends) + struct.pack(">H", 0)
    out += b"\x01" * len(CORNERS)
    for axis in (0, 1):
        at = 0
        for corner in CORNERS:
            out += struct.pack(">h", corner[axis] - at)
            at = corner[axis]
    return out


def cmap(pid, eid, subtable):
    return struct.pack(">HHHHI", 0, 1, pid, eid, 12) + subtable


def cmap12(first, last):
    """A format 12 cmap of one group: first to last, from glyph 1 on."""
    return cmap(3, 10, struct.pack(">HHIII", 12, 0, 28, 0, 1) + struct.pack(">III", first, last, 1))


# Format 4, one segment: a range offset into an array of glyph 1.
ONE_GLYPH = cmap(3, 1, struct.pack(">7H", 4, 0, 0, 2, 0, 0, 0) + struct.pack(">HHHhH", 0xFFFF, 0, 0x20, 0, 2)
                 + struct.pack(">H", 1) * (0x10000 - 0x20))


def ttf(units_per_em=8 * DOT, glyf=outline(), chars=ONE_GLYPH):
    """A TTF whose cmap, chars, gives U+0020 to U+FFFF the one glyph, glyf last
    in the file."""
    tables = (
        (b"head", struct.pack(">18xH30xhh", units_per_em, 1, 0)),
        (b"maxp", struct.pack(">4xH", 2)),
        (b"hhea", struct.pack(">34xH", 1)),
        (b"hmtx", struct.pack(">Hh", 8 * DOT, 0)),
        (b"cmap", chars),
        (b"loca", struct.pack(">3I", 0, 0, len(outline()))),
        (b"glyf", glyf),
    )
    head = struct.pack(">IHHHH", 0x00010000, len(tables), 0, 0, 0)
    body = b""
    for tag, data in tables:
        head += struct.pack(">4sIII", tag, 0, 12 + 16 * len(tables) + len(body), len(data))
        body += data
    return head + body


class PkmnFontTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.font = os.path.join(self.dir.name, "font.ttf")

    def tearDown(self):
        self.dir.cleanup()

    def run_tool(self, data, *args):
        """(exit code, stdout, stderr) of the tool on a TTF of data; "TTF" in
        args stands for its path."""
        with open(self.font, "wb") as f:
            f.write(data)
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = pkmn_font.main([self.font if a == "TTF" else a for a in args])
        return code, out.getvalue(), err.getvalue()

    def test_preview_draws_a_character_of_the_ranges(self):
        code, out, err = self.run_tool(ttf(), "preview", "TTF", "ア")
        self.assertEqual((code, err), (0, ""))
        self.assertEqual(out.split(), ["#" * 15 + "."] * 15)

    def test_preview_refuses_a_character_the_font_does_not_have(self):
        for char, name in (("A", "U+0041"), ("あ", "U+3042"), ("！", "U+FF01")):
            code, out, err = self.run_tool(ttf(), "preview", "TTF", "ア" + char)
            self.assertEqual((code, out), (2, ""))
            self.assertEqual(err, "pkmn_font: %s is not in sprite_pack.KATAKANA_RANGES\n" % name)

    def test_a_malformed_ttf_exits_2_and_writes_nothing(self):
        cases = (
            ("the header alone", ttf()[:12], "the TTF is cut short or malformed"),
            ("no units", ttf(units_per_em=0), "unitsPerEm 0 is not 8 dots"),
            ("a cmap group past Unicode", ttf(chars=cmap12(0x20, 0x110000)), "a cmap group ends at U+110000"),
            ("a cut outline", ttf(glyf=outline()[:16]), "U+2640: its outline is cut short or malformed"),
            ("contour ends out of order", ttf(glyf=outline(ends=(9, 3))),
             "U+2640: its outline is cut short or malformed"),
        )
        for what, data, message in cases:
            for args in (("TTF", "-o", self.dir.name), ("preview", "TTF", "ア")):
                with self.subTest(what, args=args[0]):
                    code, out, err = self.run_tool(data, *args)
                    self.assertEqual((code, out, err), (2, "", "pkmn_font: %s\n" % message))
        self.assertEqual(os.listdir(self.dir.name), ["font.ttf"])


if __name__ == "__main__":
    unittest.main()
