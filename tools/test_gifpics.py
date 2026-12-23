"""Tests of gifpics.py on GIFs that are broken or draw past their canvas, all
written here (no personal file enters the repository): python3 -m unittest
discover tools."""
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gifpics  # noqa: E402
import sprite_pack  # noqa: E402
from test_sprite_pack import PAL4, gif, lzw_encode, square  # noqa: E402

_, RED, GREEN, _ = PAL4
TOOLS = os.path.dirname(os.path.abspath(__file__))
HEAD = gif(2, 1, PAL4, [], trailer=False)
TRAILER = b"\x3B"


def block(value):
    """One frame's blocks, control and image: a 2x1 frame of one index."""
    return gif(2, 1, PAL4, [{"rect": (0, 0, 2, 1), "pixels": square(2, 1, value)}], trailer=False)[len(HEAD):]


FIRST, SECOND = block(1), block(2)


def with_code_size(size):
    """FIRST with its pixels written at a minimum code size, 0 as a bare byte."""
    image = FIRST[:8 + 10]  # the control extension, the image descriptor
    return image + (lzw_encode(size, square(2, 1, 1)) if size else b"\0\x01\0\0")


class StrayByteTest(unittest.TestCase):
    def pictures(self, *parts):
        a = gifpics.animation(b"".join(parts))
        return [[a.palette[v - 1] for v in a.pictures[p]] for p, _ in a.order]

    def test_a_byte_that_starts_no_block_ends_the_file(self):
        red, green = [RED] * 2, [GREEN] * 2
        self.assertEqual(self.pictures(HEAD, FIRST, SECOND, TRAILER), [red, green])
        for stray in (b"\0", b"\xff"):
            self.assertEqual(self.pictures(HEAD, FIRST, SECOND, stray), [red, green], "in the trailer's place")
            self.assertEqual(self.pictures(HEAD, FIRST, SECOND, stray, TRAILER), [red, green], "before the trailer")
            self.assertEqual(self.pictures(HEAD, FIRST, stray, SECOND, TRAILER), [red], "between two frames")
            self.assertEqual(self.pictures(HEAD, FIRST, SECOND[:8], stray, SECOND[8:], TRAILER), [red],
                             "between a frame's control extension and its image")

    def test_a_byte_before_the_first_frame_leaves_none(self):
        with self.assertRaisesRegex(gifpics.GifError, "no frame"):
            self.pictures(HEAD, b"\0", FIRST, SECOND, TRAILER)


class CodeSizeTest(unittest.TestCase):
    def test_1_to_8_and_no_other(self):
        for size in range(1, 9):
            a = gifpics.animation(HEAD + with_code_size(size) + TRAILER)
            self.assertEqual((a.palette, a.pictures), ([RED], [bytes([1, 1])]), size)
        for size in (0, 9, 10, 11, 12, 255):
            data = HEAD + (with_code_size(size) if size < 255 else FIRST[:18] + b"\xff\x01\0\0") + TRAILER
            with self.assertRaisesRegex(gifpics.GifError, "LZW minimum code size %d$" % size):
                gifpics.animation(data)

    def test_the_tools_exit_2_with_their_own_line(self):
        with tempfile.TemporaryDirectory() as d:
            path, pack = os.path.join(d, "a.gif"), os.path.join(d, "a.spk")
            with open(path, "wb") as f:
                f.write(HEAD + FIRST + TRAILER)
            with open(pack, "wb") as f:
                f.write(sprite_pack.pack([HEAD + FIRST + TRAILER], "X")[0])
            with open(path, "wb") as f:
                f.write(HEAD + with_code_size(9) + TRAILER)
            for tool, args in (("sprite_pack", ["pack", "--name", "X", "-o", os.path.join(d, "b.spk"), path]),
                               ("sprite_pack", ["check", pack, path]),
                               ("sprite_colours", [path])):
                r = subprocess.run([sys.executable, os.path.join(TOOLS, tool + ".py")] + args,
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
                self.assertEqual((r.returncode, r.stdout, r.stderr),
                                 (2, "", tool + ": LZW minimum code size 9\n"), args[0])


class OffCanvasTest(unittest.TestCase):
    def test_a_colour_only_off_the_canvas_is_not_in_the_palette(self):
        # The one pixel of the 3x3 frame that lands on the 2x2 canvas is its
        # first, green; red and blue are off it.
        px = bytes([2, 1, 1, 3, 3, 3, 1, 1, 1])
        for interlaced in (False, True):
            a = gifpics.animation(gif(2, 2, PAL4, [{"rect": (1, 1, 3, 3), "pixels": px, "interlaced": interlaced}]))
            self.assertEqual((a.palette, a.pictures), ([GREEN], [bytes([0, 0, 0, 1])]), interlaced)

    def test_the_colours_off_the_canvas_count_toward_no_limit(self):
        grey = [(i, i, i) for i in range(256)]
        a = gifpics.animation(gif(255, 1, grey, [{"rect": (0, 0, 256, 1), "pixels": bytes(range(256))}]))
        self.assertEqual(len(a.palette), 255)
        data = gif(15, 1, grey, [{"rect": (0, 0, 16, 1), "pixels": bytes(range(16))}])
        _, infos = sprite_pack.pack([data], "X")
        self.assertEqual([(i["colours"], i["bpp"]) for i in infos], [(15, 4)])

    def test_disposal_past_the_canvas(self):
        # Each frame lies half off a 2x1 canvas; the last one shows what the
        # disposal left under it.
        for disposal, left in ((1, [RED, RED]), (2, [RED, None]), (3, [RED, RED])):
            a = gifpics.animation(gif(2, 1, PAL4, [
                {"rect": (0, 0, 2, 1), "pixels": bytes([1, 1])},
                {"rect": (1, 0, 2, 2), "pixels": bytes([1, 3, 3, 3]), "disposal": disposal},
                {"rect": (0, 0, 1, 1), "pixels": bytes([0]), "transparent": 0},
            ]))
            self.assertEqual(a.palette, [RED], disposal)
            self.assertEqual([a.palette[v - 1] if v else None for v in a.pictures[a.order[-1][0]]], left, disposal)

    def test_a_gif_that_draws_only_off_the_canvas_has_no_colour(self):
        for rect in ((2, 0, 1, 1), (0, 2, 1, 1), (5, 5, 1, 1)):
            data = gif(2, 2, PAL4, [{"rect": rect, "pixels": bytes([1])}])
            a = gifpics.animation(data)
            self.assertEqual((a.palette, a.pictures), ([], [bytes(4)]), rect)
            with self.assertRaises(sprite_pack.PackError):
                sprite_pack.pack([data], "X")


if __name__ == "__main__":
    unittest.main()
