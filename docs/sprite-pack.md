# The sprite pack

A sprite pack (`.spk`) holds a sprite animation as the distinct pictures it
shows and the order it shows them in, for the Prospector Dongle to play from
flash: embedded at build time, the front view alone, or received over BLE into
the sprite room and swapped without a reboot (`src/sprite.c` plays either,
`src/ble_receiver.c` receives). `tools/sprite_pack.py` writes one from a GIF
(and a second GIF for the back view), checks one against its GIFs, and prints
one's sizes; its docstring is the byte layout and the rules by which the device
and the tool open a pack or refuse it. This page is the why.

## Why not the GIF itself

The Prospector Dongle played the GIF file as it was (LVGL's gifdec) until the
pack replaced it. Three things made the GIF the wrong unit for a sprite that
changes over the air:

- A GIF frame is a patch over the previous frame, so playback only moves
  forward: catching up after a slow render decodes every frame in between, and
  a key press cannot step to "the next different picture" without decoding
  through the same ones.
- A sprite animation repeats its pictures (a breathing cycle goes A B C B A),
  and a GIF stores every repeat again. On a collection of 649 front and back
  pairs, 105,673 frames showed only 36,015 distinct pictures.
- gifdec keeps 5 bytes a pixel plus a 16 KiB LZW cache in the LVGL pool. A
  sprite that fills the box (276x170 with the name row) would need over
  250 KB, and one of a third of that area 94,584 bytes, more than the 90,112
  byte pool gifdec had.

## What a pack stores

- One or two animations, front first (a pack with more is refused); a name of up
  to 15 bytes of UTF-8, all printable ASCII or all katakana (`sprite_pack.py`'s
  `KATAKANA_RANGES`); the total length and a CRC-32, so a receiver can tell a
  whole, intact file from a cut or corrupted one before opening it. The HP bar
  shows an ASCII name in unscii 16 and a katakana one in the pkmn font, and
  leaves its name row empty for any other name.
- Per animation: the canvas size, a palette of up to 255 RGB colours, the
  distinct pictures, and the frames as (picture, delay) pairs. The canvas is
  the GIF's cut to the box its pictures ink, all of them together, so that
  no transparent margin reaches the player, which scales a canvas to its box
  at one scale for both views (`sprite_pack.py`'s `crop`). Uncut, a back
  view padded to twice its drawing's height would set the scale, and a tightly
  cut front view as tall as that drawing would fill only the lower half of the
  box. Every picture is that whole canvas, composited as a browser would show
  it: pixel value 0 is transparent and 1..n index the palette. A pixel takes
  4 bits when the palette has 15 colours or fewer (most sprites), 8 bits
  otherwise.
- A picture is a raw deflate stream of its band of rows (the rows above and
  below are transparent); picture 0 is the whole canvas and the preset
  dictionary of every other picture. Any picture therefore decodes in one step
  from the file and the decoded picture 0, in any order, into one canvas
  buffer of stride x height bytes. The device keeps the canvas and the
  dictionary: 2 x stride x height bytes, 46,920 for a sprite that fills the
  276x170 box at 4 bits a pixel.
- A frame's delay, in 10 ms units, is the one a browser plays, 20 ms or more
  (a GIF's 0 and 10 ms play as 100 ms): the device refuses a pack with a
  shorter one, and plays at `SPRITE_CLOCK_SPEED_PCT` of that tempo
  (`src/sprite_clock.h`). While keys are typed the sprite steps with the
  presses, not by the delays.

## Why deflate with a dictionary

Measured on the 1,298 GIFs of those pairs (57.6 MB), the picture data plus
tables came to:

| encoding of a picture | of the GIFs' size |
| --- | --- |
| GIF's LZW, cropped to the picture's box | 40.9% |
| deflate, cropped, 4 or 8 bits a pixel | 39.1% |
| deflate of the row band, picture 0 as the dictionary | 27.5% |

The largest pair came to 260 KiB in the first encoding and to 204 KiB in the
last.

The dictionary pays because the pictures of one animation are mostly the same
picture shifted by a pixel or two, which LZ77 matches find. A better dictionary
than picture 0 (the best of five candidates, or of all pictures) would save
another 2-4%, not worth a rule. zlib does the encoding, so the converter is
standard library only and runs on macOS's `/usr/bin/python3` (3.9) and in the
ZMK build image.

4 bits a pixel are there for the device's memory: the canvas and the dictionary
take half of what they would at 8 bits. At 8, a sprite that fills the box would
need 93,840 bytes for the two, more than the whole LVGL pool of 64 KiB. The packs
do not gain: over the 1,298 GIFs they are 12% larger than with 8 bits for every
GIF. A match copies whole bytes, and at 4 bits a byte holds two pixels, so a
picture shifted sideways by an odd number of pixels pairs its pixels differently
from picture 0 and has other bytes. With a dictionary that also held picture 0
shifted by one pixel, the packs would be 1% larger instead of 12%.

The device's inflater (`src/inflate.c`) is an altered copy of puff, the small
one in zlib's contrib. It checks every write against the band, so a malformed
stream ends in an error or in wrong pixels, never past the canvas. That check
does not tell a pack from erased or foreign flash: the CRC-32 does, which the
receiver compares before it hands the sprite room to the player.

## Correctness

- `gifpics.py` composes frames as browsers do (disposal 0-3, transparency,
  interlace, local colour tables, clipping, cut files) and was compared frame
  by frame with Pillow 12.3 on the 1,298 GIFs: every pixel and every delay
  matched.
- `sprite_pack.py check` opens a file by the device's rules and compares every
  frame with the GIFs; the same 1,298 round-tripped with no mismatch, and the
  device's C inflater decoded all of them to the same bytes on the host.
- `scripts/harness/run.sh` compiles the device's reader for the computer it runs
  on and gives it and `sprite_pack.py` the same packs, whole ones and ones that
  break a rule each: both must read the same or both refuse. CI runs it.
- `tools/test_sprite_pack.py` covers the same rules on GIFs it writes itself
  (`python3 -m unittest discover tools`); the GIFs above are personal files
  and never enter the repository or CI.
