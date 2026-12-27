# zmk-vfx-beacon

A [ZMK](https://zmk.dev) module for a Prospector that shows a keyboard's
battery as an HP bar under a sprite without connecting to the keyboard, and
for the keyboard's side that broadcasts it.

The **Prospector Dongle** is a Seeed XIAO nRF52840 with a Waveshare 1.69"
240x280 LCD (the
[beekeeb pre-soldered Prospector](https://shop.beekeeb.com/products/pre-soldered-prospector-zmk-dongle)).
It sits next to the keyboard and listens passively for its status
advertisement. The module's broadcaster sends that advertisement from the
keyboard's central, the device that runs the keymap: a split's central (a
half or a dongle), or the keyboard itself when it is not a split. The
Prospector Dongle also advertises connectably for the sprite, which a Mac can
swap over BLE; it never pairs. Its USB-C carries power and one serial port,
used to reflash it, to take a picture of its screen and, in a logging build,
for its log. The reflash starts when a host sets that port to 1200 baud. A
keyboard can take the same entry into its UF2 bootloader, without the screen
or the broadcaster (`CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD`; Then, as you want
them, below).

It fits a keyboard when all of these hold:

- The keyboard's config builds against ZMK `main` (Zephyr 4.1, LVGL 9), not
  the `v0.3` release that ZMK's config template pins. The whole config moves
  to `main`, so every other module in it builds against `main` too (The least,
  step 1).
- The keyboard's central has Bluetooth (step 2).
- The Prospector Dongle is a device of its own beside the keyboard. A
  Prospector that is a keyboard's dongle today, as other Prospector modules
  make it, hands that role to another central first (step 3).

The broadcaster has run on hardware only on a USB-powered dongle with no
Bluetooth host. On a central half, on a keyboard that is not a split, next to
a host over Bluetooth and on battery it is built, not tried (The status
advertisement, below).

The name: a beacon shows others where you are; a lantern lights what is at
hand. The sibling module
[zmk-vfx-lantern](https://github.com/akira-toriyama/zmk-vfx-lantern), the keyboard's
per-key LEDs, is the lantern.

## Using it in a ZMK config

### The least

1. `config/west.yml`: ZMK at `main`, and the module as a project, pinned by
   commit:

   ```yaml
   manifest:
     remotes:
       - name: zmkfirmware
         url-base: https://github.com/zmkfirmware
       - name: akira-toriyama
         url-base: https://github.com/akira-toriyama
     projects:
       - name: zmk
         remote: zmkfirmware
         revision: main
         import: app/west.yml
       - name: zmk-vfx-beacon
         remote: akira-toriyama
         revision: <commit sha>
         path: modules/zmk-vfx-beacon
     self:
       path: config
   ```

   The module is built against ZMK `main` (Zephyr 4.1, LVGL 9) only: its
   sources use Zephyr 4.1 and LVGL 9 APIs, and the Prospector Dongle's board
   name exists on `main` only.
   [ZMK's config template](https://github.com/zmkfirmware/unified-zmk-config-template)
   pins the `v0.3` release (Zephyr 3.5, LVGL 8), where the module is untried,
   so a config made from the template takes three edits:

   - `config/west.yml`: `revision: main` on the `zmk` project, as above, in
     place of the template's `defaults:`, whose `revision: v0.3` holds for
     every project that names none. Give each other project a `revision` of
     its own.
   - `.github/workflows/build.yml`: ZMK's workflow at `main` too (Building it
     with ZMK's CI, below).
   - `build.yaml`: each board by its name on `main`, with its `zmk` variant:
     `nice_nano_v2` is `nice_nano//zmk` there and `seeeduino_xiao_ble` is
     `xiao_ble//zmk`
     ([ZMK's Zephyr 4.1 post](https://zmk.dev/blog/2025/12/09/zephyr-4-1)).
     The `//` leaves out the board's only SoC. This page writes it out,
     `nice_nano/nrf52840/zmk` and `xiao_ble/nrf52840/zmk`, for the same
     targets, because ZMK's workflow names each image after the board as
     `build.yaml` spells it (step 4, below). `main` has no `nice_nano_v2`, and
     its workflow stops a board built without its `zmk` variant (`Missing ZMK
     Compat`), the template's own `nice_nano` included.

   The module's `revision` is a commit of this repository's `main`, which this
   page describes, and not the release v0.1.0. That release sends and reads
   another layout of the status payload, so neither of its ends works with one
   built from `main`. Its broadcaster builds on a split's central only, and it
   has no `CONFIG_BEACON_OWN_BATTERY_*`, `CONFIG_BEACON_SPRITE_RECEIVE` or
   `CONFIG_BEACON_SCREEN_OFF_AFTER_S`, so a conf that sets one of them fails
   the build. Build both ends from one commit: they share the payload's layout
   (The status advertisement, below), and the Prospector Dongle shows no data
   for a broadcaster of another version.

   ZMK `main` moves under a config, and a change there can break a build that
   passed. ZMK's workflow then suggests pinning a release, which this module
   cannot take: the newest, `v0.3`, has Zephyr 3.5. Pin a pair of commits that
   built instead. In the last green run of this repository's
   [Release workflow on `main`](https://github.com/akira-toriyama/zmk-vfx-beacon/actions/workflows/release.yml?query=branch%3Amain+is%3Asuccess),
   the summary of each build job names the ZMK commit and the
   `zmk-vfx-beacon` commit that it built. Set the `zmk` project's `revision`
   and the workflow's `@main` to the first, and this module's `revision` to
   the second. To follow ZMK again, set the first two back to `main`.

2. The keyboard: one line, in the conf of its central, the device that runs the
   keymap:

   ```
   CONFIG_BEACON_STATUS_BROADCAST=y
   ```

   | The keyboard | Its central's conf |
   | --- | --- |
   | A split, a half the central | The central half's: `config/corne_left.conf` for ZMK's Corne, whose left half is the central by its shield's default. |
   | A split with a dongle | The dongle's: `config/<shield>_dongle.conf`. A Prospector that is the dongle today first hands that role to another central (step 3). |
   | Not a split | The keyboard's: `config/reviung41.conf` for ZMK's Reviung41. |

   The line needs ZMK's own Bluetooth (`CONFIG_ZMK_BLE`), the default on a
   wireless board. ZMK merges every conf whose name prefixes the shield's,
   `corne.conf` and `corne_left.conf` for `corne_left`, so a line in a conf that
   the halves share reaches the peripheral too. The broadcaster exists on a
   central alone: on the peripheral the line drops out with a Kconfig warning,
   and the build goes on.

   With this line the Prospector Dongle shows the central's own battery, and its
   sprite follows the key presses. A dongle sends no battery of its own, so
   behind one the bar stays empty, with `--/100` (read from the code, not
   tried). The batteries of the halves that the central connects to take a
   second line (Then, as you want them: the halves' batteries).

   The advertisement goes out in plaintext to anyone in range. The status
   advertisement, below, says what it tells and on which keyboards it is
   untried.

3. The Prospector Dongle: a device of its own, with its own target in
   `build.yaml` next to the keyboard's:

   ```yaml
   include:
     - board: xiao_ble/nrf52840/zmk
       shield: prospector
   ```

   The hardware is the Prospector's: a Seeed XIAO nRF52840 driving the
   Waveshare 1.69" ST7789V2 panel over SPI, with the backlight on D6 (P1.11).
   The pin mapping and the panel parameters are those of
   [t-ogura's prospector-zmk-module](https://github.com/t-ogura/prospector-zmk-module)
   v2.2.3 (the shield's `prospector.overlay`), and the beekeeb pre-soldered
   unit is the one it has run on. The shield is a display and nothing else:
   its conf turns ZMK's split, Bluetooth HID and USB HID off, so the device is
   never a split central, a split peripheral or a keyboard (its one BLE
   peripheral role is the sprite receiver's), and `prospector` is never a
   second shield of a keyboard's build (its conf would turn the keyboard's
   split off, and its scan and its advertising would take what a central
   needs; read from the code).

   A Prospector that is a keyboard's dongle today, as
   [carrefinho's prospector-zmk-module](https://github.com/carrefinho/prospector-zmk-module)
   makes it, runs that keyboard's keymap. Give the keyboard another central
   before you flash the Prospector with `prospector`, in one of two ways:

   - Undongle the keyboard: remove the cmake-args that made its parts
     peripherals (`-DCONFIG_ZMK_SPLIT=y -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=n` on
     [ZMK's dongle page](https://zmk.dev/docs/hardware-integration/dongle)).
     A split's central half is then the central again, and a keyboard that is
     not a split is its own.
   - Build the keyboard's dongle shield for another board, without
     `prospector_adapter`.

   Step 2's line goes into the new central's conf. Before the new firmware,
   flash ZMK's `settings_reset` image onto every part of the keyboard, the new
   central included; after it, have every host forget the keyboard and pair it
   again
   ([ZMK's reset procedure](https://zmk.dev/docs/troubleshooting/connection-issues#reset-split-keyboard-procedure)).
   A part that keeps its bond with the Prospector advertises to the Prospector
   alone, and the new central never finds it. When the new central is a
   dongle, switch the left half on first: the first half that a dongle hears
   fills the left battery byte (Then, as you want them: the halves' batteries).
   The Prospector needs no reset, since its image keeps no Bluetooth settings.
   These steps are ZMK's; they are not tried with this module.

   The shield needs no conf in the config repository. A
   `config/prospector.conf` there overrides any line of the shield's own
   `prospector.conf` (Then, as you want them, below). ZMK chooses the files of
   `config/` by the names of the shield and the board, which has two effects:

   - Files named for the board, or `default`, reach this build too.
     `config/xiao_ble.conf` and then `config/default.conf` merge after
     `config/prospector.conf` and win over it, so a `CONFIG_ZMK_BLE=y` in one
     of them turns ZMK's keyboard Bluetooth back on. Of
     `config/prospector_xiao_ble.overlay`, `config/prospector.overlay`,
     `config/xiao_ble.overlay` and `config/default.overlay`, the first that
     exists is applied over the shield's overlay. A `config/xiao_ble.keymap`
     replaces the shield's keymap. So name the files of a keyboard or a dongle
     on a XIAO BLE for its shield, never for the board or `default`.
   - `config/prospector.conf` and `config/prospector.overlay` also reach every
     shield whose name starts with `prospector_`, such as the
     `prospector_adapter` and `prospector_scanner` of other Prospector
     modules. In a repository that builds one of those too, give this target
     its Kconfig lines as `cmake-args: -DCONFIG_...` in its `build.yaml` entry,
     and leave out the overlays below: a `prospector_adapter` build stops at
     `&st7789v`, a label it does not have.

   The screen itself is `CONFIG_BEACON_SCREEN`, which the shield turns on.
   Another display device that is not a keyboard can take it in its own conf.
   The option's help lists what such a device sets, and the build stops when
   ZMK's Bluetooth is left on, or the screen has no thread of its own, or ZMK
   blanks it when idle. The shield is the only display it has run on.

4. Flashing. Both devices take a UF2 image, copied onto the drive that the
   device's bootloader mounts:

   - **The Prospector Dongle, the first time**: double-tap its reset button. The
     drive is `XIAO-SENSE` with the factory bootloader, and `XIAO-BOOT` with
     Adafruit's upstream build for the plain XIAO nRF52840. The image is
     `prospector-xiao_ble_nrf52840_zmk-zmk.uf2` in the `firmware` artifact of
     ZMK's workflow, and `prospector.uf2` in this repository's own build. On
     macOS, `cp -X <image>.uf2 /Volumes/XIAO-SENSE/` copies it and ends with an
     I/O error: that is the device rebooting into the new firmware.
   - **The Prospector Dongle, once this module's image runs**: a host mounts the
     same drive with no hands on the device, by setting its serial port to 1200
     baud (The serial port, below, has the commands). The copy is the same.
   - **The keyboard's central**: as its board says, or from the host too, with
     the 1200 baud entry (Then, as you want them, below).

   Put one XIAO in its bootloader at a time: their drives have the same name.

   Until it hears the keyboard, the Prospector Dongle shows a grey `HP` and
   `--/100`, with an empty name row and nothing above it (this image has no
   sprite until one is sent or embedded: Then, as you want them, a sprite). Five
   minutes after boot with no key press it goes dark
   (`CONFIG_BEACON_SCREEN_OFF_AFTER_S`, default 300; `=0` in
   `config/prospector.conf` keeps it lit), and the first key press that the
   keyboard reports lights it. Once the keyboard is heard, `HP` is gold, and the
   bar fills in colour as soon as a battery reading arrives: the central's own
   comes with its first battery sample. For an `HP` that stays grey, The screen,
   below, lists the causes.

### Then, as you want them

- **The halves' batteries:
  `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y`** in the conf of a
  split's central. ZMK's central then reads the battery of each half that it
  connects to, and the bar shows the mean of two batteries. Without the line it
  shows a central half's own alone, and nothing behind a dongle.

  **Leave it off on a central that a host connects to over Bluetooth** until the
  ZMK that you build has the fix,
  [zmk#3556](https://github.com/zmkfirmware/zmk/pull/3556), which is open. With
  this line ZMK `main` writes out of bounds when a Bluetooth connection ends
  that is not a half's, a host's
  ([zmk#3522](https://github.com/zmkfirmware/zmk/issues/3522)): the central
  writes a 0 to index 234 of an array of one byte per peripheral. On the issue's
  keyboard that zeroed a variable of the Bluetooth controller: late radio
  events, then a fatal controller assert. A config repository that patches ZMK
  can carry the fix (The one consumer, below, does). ZMK's reusable workflow
  applies no patch.

  The payload carries two batteries, the left half's and the right half's. The
  choice `BEACON_OWN_BATTERY` says which of them is the central's own, and its
  peripherals fill the others in the order in which the central first heard them:

  | The keyboard | The two batteries | Its line |
  | --- | --- | --- |
  | Not a split | The keyboard's own, as the left. | None |
  | The left half is the central | Its own and the right half's. | None |
  | The right half is the central | The left half's and its own. | `CONFIG_BEACON_OWN_BATTERY_RIGHT=y` |
  | A dongle with two halves or more | Those of the first two that it heard. | None |
  | A dongle with one peripheral | The peripheral's, as the left. | `CONFIG_BEACON_OWN_BATTERY_NONE=y` |
  | A central half with two peripherals or more | Its own and that of the first peripheral that it heard. | `CONFIG_BEACON_OWN_BATTERY_LEFT=y` or `CONFIG_BEACON_OWN_BATTERY_RIGHT=y` |

  Every battery comes from ZMK's battery reporting
  (`CONFIG_ZMK_BATTERY_REPORTING`, on by default with Bluetooth). Without it the
  broadcaster sends none, and with the fetching line ZMK's own split code does
  not link.
- **A second keyboard near: `CONFIG_BEACON_CHANNEL`** (0 to 255, default 0), the
  same number in the central's conf and in `config/prospector.conf`. The
  Prospector Dongle shows only what is sent on its own channel, and two keyboards
  on one channel mix on its screen. So when a second keyboard with this
  broadcaster is in range, a neighbour's for example, give each keyboard and its
  Prospector Dongle a number of their own. No number is special, and none hides
  anything: the payload is plaintext on every channel.
- **A sprite.** A GIF the screen plays above the HP bar, stepped by the key
  presses (The sprite, below). Three routes, none of which puts the GIF into
  a repository: a local build with the GIF embedded,
  `./scripts/build.sh --sprite <gif>` (Building this repository, below); a
  GitHub Actions run that embeds it, with neither a Mac nor Docker (A sprite
  image from GitHub Actions, below); or the sprite room, a flash partition that
  the Mac sprite sender writes over BLE and a reflash leaves alone, whose pack
  the default image plays (Swapping the sprite over BLE and The sprite sender,
  below). Only a pack in the sprite room can have a back view (The sprite,
  below).
- **No receiver: `CONFIG_BEACON_SPRITE_RECEIVE=n`** in
  `config/prospector.conf`. With the receiver on (the default), anyone in
  range can connect, replace the sprite and read the name of the sprite
  playing (no pairing, no encryption), and the status pauses while they stay
  connected. The device bounds both: it accepts at most 8 transfers in 24 hours,
  failed ones included and counted anew after a reboot, and it disconnects a
  central that starts no transfer within 30 seconds, or whose transfer has not
  ended 150 seconds after its start.

  With the receiver off the device only listens and never transmits over BLE, and
  the sprite sender cannot reach it. The sprite room is not read either: a
  pack in it stays in flash, unplayed, until an image with the receiver runs
  again. Only an embedded pack plays, so an image built without
  `CONFIG_BEACON_SPRITE_GIF`, your config's CI image among them, shows the HP
  bar alone, with no sprite and no name row.

  The embedded pack may take the flash that the receiver would: about 150 KB
  in place of about 80 KB. The shield's overlay still keeps the sprite room's
  384 KiB out of the code partition. A `config/prospector.overlay` gives them
  back to the code, and the pack may then be about 540 KB (built, not tried on
  hardware):

  ```dts
  &code_partition {
      reg = <0x00027000 0x000b9000>;
  };

  /delete-node/ &sprite_partition;
  ```

  The receiver needs that partition, so such an image cannot turn it on. A pack
  above about 150 KB reaches into the room and overwrites the pack there: back
  on the default image, no sprite plays until the sender writes one.
- **The screen-off time: `CONFIG_BEACON_SCREEN_OFF_AFTER_S`** (default 300,
  seconds without a key press; 0 keeps the screen lit).
- **The brightness: `CONFIG_BEACON_BACKLIGHT_BRIGHTNESS`** (default 20, the
  percentage of the time that the 1 kHz PWM lights the backlight). A lit
  screen has that one brightness: the shield reads no ambient light sensor
  and no touch panel (the beekeeb unit has no sensor and its panel is not
  wired; on a unit that has them, both go unused).
- **The panel's clock.** The panel's SPI runs at 32 MHz. Waveshare names the
  panel's controller
  [ST7789V2](https://www.waveshare.com/wiki/1.69inch_Touch_LCD_Module), whose
  data sheet allows a write clock of 62.5 MHz (a cycle of at least 16 ns); the
  data sheet of the ST7789V allows 15 MHz (66 ns). Should the panel show
  noise, a `config/prospector.overlay`, which ZMK applies over the shield's,
  lowers the clock. The SPI runs at the highest of 32, 16, 8, 4, 2 and 1 MHz
  that is not above `mipi-max-frequency`, so 16 MHz is the first step down,
  and 8 MHz the first within the ST7789V's limit, each with slower redraws
  (read from the code, not tried):

  ```dts
  &st7789v {
      mipi-max-frequency = <16000000>;  /* or <8000000> */
  };
  ```

- **The keyboard's reflash from the host:
  `CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD=y`** in the conf of any device of the
  keyboard that has a USB socket: a half, the central or not, a dongle, or a
  keyboard that is not a split. The device then reboots into its UF2 bootloader
  when a host sets its USB serial port to 1200 baud, as the Prospector Dongle
  does by default (The serial port, below). Any program that sets that rate
  reboots it, a serial monitor included.

  The board needs a retained boot mode and a USB CDC ACM port; without either
  the build stops at its Kconfig step. The XIAO BLE's devicetree has both. The
  nice!nano's has the boot mode and no port, so the device's overlay adds one
  (built on the nice!nano, not tried on hardware):

  ```dts
  &zephyr_udc0 {
      cdc_acm_uart: cdc_acm_uart {
          compatible = "zephyr,cdc-acm-uart";
      };
  };
  ```

  Every such node is one more serial port on the host, so add it only on a board
  that has none. ZMK reads one overlay of `config/` a build and tries the
  shield's shared name first, `corne.overlay` before `corne_left.overlay`. In a
  config with a shared overlay, the node in it gives both halves a port. For one
  half alone, move the shared part into a `.dtsi` that an overlay of each half
  includes.

### Building it with ZMK's CI

A config repository made from
[ZMK's template](https://github.com/zmkfirmware/unified-zmk-config-template)
builds with ZMK's reusable workflow, the module included, once it has the
three edits of step 1 of The least. Its `.github/workflows/build.yml` calls the
workflow at the ZMK revision that the manifest names, `main` or the commit of a
pinned pair:

```yaml
jobs:
  build:
    uses: zmkfirmware/zmk/.github/workflows/build-user-config.yml@main
```

`build.yaml` lists the keyboard's targets (`board: nice_nano/nrf52840/zmk`
with `shield: corne_left` and `corne_right`, say) and the Prospector
Dongle's (`xiao_ble/nrf52840/zmk` with `prospector`). West fetches the
module as a project of the manifest and Zephyr finds it by its
`zephyr/module.yml`; nothing of ZMK is patched.
[zmk-config-lantern-check](https://github.com/akira-toriyama/zmk-config-lantern-check)
is such a repository for the keyboard's side: the Corne on the nice!nano, whose
left half, the central, has the broadcaster, the halves' batteries, the 1200 baud
entry and zmk-vfx-lantern.

The run shows whether a line took. In the build job of the central, the step
`corne_left - nice_nano/nrf52840/zmk Kconfig file` lists the options that its
image has set, and `CONFIG_BEACON_STATUS_BROADCAST=y` must be among them. A line
whose needs are not met is missing there: it dropped out with a warning, and the
job stayed green.

## Pokémon sprites

A Pokémon above the HP bar takes a picture that you fetch yourself, for your
own device, from the public sources below. The pictures are not in this
repository, its CI, its releases or the Actions route's template repository,
[prospector-sprite-template](https://github.com/akira-toriyama/prospector-sprite-template),
and never will be. Nothing made from them (a sprite pack, an image with a
sprite embedded, a run's artifact, a picture of the screen) is for publishing.
A check on every pull request here, the picture ban, keeps a picture out of
this repository by its first bytes, its name and its path.

The pictures are [PokeAPI/sprites](https://github.com/PokeAPI/sprites)'
Black/White animated sprites, `<number>.gif` under
`sprites/pokemon/versions/generation-v/black-white/animated/`, the back views
in its `back/`, the number a species' National Pokédex number (from 10001
up, a form's id); the names are
[PokeAPI/pokeapi](https://github.com/PokeAPI/pokeapi)'s
`data/v2/csv/pokemon_species_names.csv`. The commits this module was tried
with are `DEFAULTS` in `tools/sprite_fetch.py`. The sprites are © The Pokémon
Company (PokeAPI/sprites' `LICENCE.txt`); the names come from a BSD-3-Clause
data set; Pokémon and the Pokémon character names are trademarks of
Nintendo. This module is not affiliated with, endorsed or sponsored by
Nintendo, Creatures Inc., GAME FREAK inc. or The Pokémon Company. Build the
image, or send the sprite, for your own device and your own use; do not publish
the artifact, the firmware or anything made from the pictures, and keep a
repository that builds with them private.

Three routes, by what you have (Then, as you want them: a sprite, above):

- **Neither a Mac nor Docker: a GitHub Actions run.** The template repository
  builds an image with the sprite of one number embedded, named in English or
  katakana (A sprite image from GitHub Actions, below). One sprite an image:
  another sprite is another run and another flash. The sprite is the front view
  alone and does not turn while a modifier is held (The sprite, below).
- **Docker: a local build.** Two commands in a clone of this repository:

  ```sh
  python3 tools/sprite_fetch.py --number <n> --lang en --out <dir>
  ./scripts/build.sh --sprite-conf <dir>/sprite.conf   # firmware/prospector-sprite.uf2
  ```

  The first fetches the number's GIF as `<dir>/sprite.gif` and writes the GIF's
  path and the sprite's name into `<dir>/sprite.conf`, which the second embeds.
  `--lang ja` gives the katakana name, as the sender does; the Actions route's
  repository inputs are flags too, written `--sprites-repo` for `sprites_repo` and
  so on. Keep `<dir>` outside every
  repository (a clone of this one ignores the files the tool writes there), and
  keep both commands' output out of anything public: it can point to the GIF
  (Limits, below).

  Check the clone out at the commit that your keyboard's config pins, the
  module's `revision` (The least, step 1): `git checkout <revision>`. The build
  takes the clone as it is, and an image whose payload has another version than
  the keyboard's shows a grey `HP`.

  The build does not read your config repository either. Copy its
  `config/prospector.conf` and `config/prospector.overlay`, where you have them,
  into the clone's `config/`, or give single lines of the conf as
  `--kconfig CONFIG_NAME=VALUE`.

  The image keeps the receiver, so the embedded pack, the front view alone, is
  bounded at about 80 KB (Limits, below), and a pack in the sprite room plays
  in its place (Swapping the sprite over BLE, below, says how to empty the
  room). With `--kconfig CONFIG_BEACON_SPRITE_RECEIVE=n` the image,
  `firmware/prospector-sprite-kconfig.uf2`, has no receiver: the embedded sprite
  always plays, its pack may take about 150 KB, and the sprite sender cannot
  reach the device (built, not tried on hardware).
- **A Mac: the sprite sender.** The image stays as it is and the sprite
  changes over BLE, a different one every morning from a LaunchAgent, below.
  This is the one route with the back view.

### The Mac route

What it takes, beyond The sprite sender, below:

- **A device with the receiver**: the default image, the one your config's CI
  builds (The least, steps 3 and 4) or `./scripts/build.sh prospector` in a
  clone at your keyboard's commit (the Docker route, above), and not the image
  of the release v0.1.0, which has no receiver. The Actions route's image has no
  receiver, so a device that runs it is flashed with the default image first,
  and the room, which that image left alone, plays again.
- **A Mac on macOS 26 or later** (the app's minimum, below which it does not
  run) with that macOS's Swift 6 toolchain (Xcode or the Command Line Tools)
  and `/usr/bin/python3`, which runs the tools. There is no prebuilt app:
  `cd tools/sprite-sender && ./package.sh` builds and signs
  `SpriteSender.app`.
- **A signing identity**, so that the app's own Bluetooth permission survives a
  rebuild. `package.sh` signs with the self-signed identity `sprite-sender` of
  the login keychain, or with the one that `SIGN_IDENTITY=<name>` names. When
  the keychain has none of that name, it signs ad hoc, and macOS asks for the
  app again after every build. Keychain Access makes one: Certificate Assistant,
  Create a Certificate, with the name `sprite-sender` and the type Code Signing
  (not tried here).
- **The Bluetooth permission.** macOS gives it to the process that it holds
  responsible for the run, and the signing identity counts only when that is the
  app itself:

  | What starts the app | Who needs the permission |
  | --- | --- |
  | launchd runs the app's executable, as the LaunchAgent below does | The app. |
  | launchd runs a script that starts the app | The script's shell (seen with bash, not tried with `/bin/sh`). |
  | You, from a terminal or an editor (`list`, for one) | The terminal or the editor. |

  macOS asks the first time. So make the first run through the LaunchAgent while
  you are at the Mac (`launchctl kickstart`, below): a run from a terminal gets
  the permission for the terminal, and a morning run finds nobody to answer. The
  app waits ten minutes for the answer and exits 1 without one, as it does when
  refused (System Settings, Privacy & Security, Bluetooth).
- **The collection**: a sparse, blobless clone of the sprites' directory
  (the whole repository is about 27 GB; this clone's `.git` is about 100 MB
  and takes about 15 s on a fast line):

  ```sh
  git clone --filter=blob:none --sparse https://github.com/PokeAPI/sprites.git <dir>
  git -C <dir> sparse-checkout set --no-cone '/sprites/pokemon/versions/generation-v/black-white/animated/'
  git -C <dir> checkout <commit>   # DEFAULTS' sprites_ref: the Actions route's pictures; or stay at HEAD
  ```

  `front` is then
  `<dir>/sprites/pokemon/versions/generation-v/black-white/animated` and
  `back` its `back/`. The names CSV is one file:

  ```sh
  curl -fo <names.csv> https://raw.githubusercontent.com/PokeAPI/pokeapi/<commit>/data/v2/csv/pokemon_species_names.csv   # DEFAULTS' names_ref
  ```
- **`sender.json`** (The sprite sender, below): `front`, `back`, `names`, a
  `state` file of your own (its directory is made) and `range`. `"1 ~ 649"`
  is the longest run from 1 in which every number has a front view, a back
  view and a species row; above 649 some numbers have no back view, and the
  forms numbered from 10001 up have no row in the CSV, so the sender names
  them by their number. The name is the katakana one when it fits the bar,
  else the English one: the sender has no language setting (the Actions
  route defaults to English).
- **Your Prospector Dongle named, when another is near**, someone else's or a
  spare: put its identifier, from `sprite-sender list`, into `sender.json` as
  `device`. Without that key the sender stops when it hears two, but it can miss
  one of them and send your sprite to the wrong device, whose room keeps nothing
  of the pack it had (The sprite sender, below).

Then a dry run from a terminal,
`SpriteSender.app/Contents/MacOS/sprite-sender daily --config <sender.json> --dry-run`,
which reads the config and the collection, packs the next GIF and sends
nothing, Bluetooth untouched; and the LaunchAgent,
`~/Library/LaunchAgents/local.sprite-sender.plist`, with your paths (launchd
runs no shell: absolute paths, no `~`):

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key>
  <string>local.sprite-sender</string>
  <key>ProgramArguments</key>
  <array>
    <string>/Users/you/zmk-vfx-beacon/tools/sprite-sender/SpriteSender.app/Contents/MacOS/sprite-sender</string>
    <string>daily</string>
    <string>--config</string>
    <string>/Users/you/sprite-sender/sender.json</string>
  </array>
  <key>StartCalendarInterval</key>
  <dict>
    <key>Hour</key>
    <integer>6</integer>
    <key>Minute</key>
    <integer>0</integer>
  </dict>
  <key>RunAtLoad</key>
  <false/>
  <key>StandardOutPath</key>
  <string>/Users/you/Library/Logs/sprite-sender.log</string>
  <key>StandardErrorPath</key>
  <string>/Users/you/Library/Logs/sprite-sender.log</string>
</dict>
</plist>
```

`launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/local.sprite-sender.plist`
loads it, `launchctl kickstart gui/$(id -u)/local.sprite-sender` runs it
now (the first run, which asks for Bluetooth, above), and
`launchctl bootout gui/$(id -u)/local.sprite-sender` unloads it until the
next login (remove the file to be rid of it).
`StartCalendarInterval` runs it at six every morning, and a run the Mac
slept through happens at the next wake; `RunAtLoad` is false so that loading
the agent sends nothing. A morning that fails (no device heard within 60 s,
say, or a GIF that the device refuses) is skipped, and its GIF usually with it
(The sprite sender, below, has the exit codes). The log's lines tell things
about the sprite, and `~/Library/Logs` is read by you alone: keep the log out
of anything public. The agent ends with the swap; for the keys of
a keyboard running zmk-vfx-lantern to take the sprite's colours, the agent runs
a script in the sender's place, the swap first (zmk-vfx-lantern's README, The
host: every morning).

Other pictures go the same ways: any directory of `<number>.gif` files runs
through the sender, their back views in a directory of the same names;
without `names` the name is the number. The Actions route and `sprite_fetch.py`
take another repository of such files at a full commit SHA of it (`sprites_repo`,
`sprites_ref`, `sprites_dir`) and name the number from the default CSV
unless `name` is given.

The keyboard is the same for every route: the bar shows its battery once
the central broadcasts (The least, the keyboard); until then the
screen shows a grey `HP` and `--/100`, and the default image, a local
build's too, goes dark five minutes after boot without a key press (The
least, step 4), where the Actions route's stays lit (A sprite image from
GitHub Actions, below).

## What it does

### The screen

![The screen: a dashed frame where the sprite goes and, under it, a dark box with the name SPRITE on its first row and HP on its second, beside a bar that is green for 70 % of its length and has 70/100 on it](docs/screen.svg)

The figure is the screen with the left battery at 80 %, the right one at 60 %
and a sprite named `SPRITE`. The dashed frame is not on the screen: it marks the
sprite box, the space that a sprite is scaled to (The sprite, below).

One battle-screen HP bar in a dark box along the bottom: `HP` and a bar with
its value on it (`65/100`). Its length is the keyboard's battery: the mean
of the payload's two batteries, or the one that has a reading (Then, as you want
them: the halves' batteries). The bar is green, yellow under 50 % and red
under 20 %. A build that plays a named sprite (a received pack's name, or
`CONFIG_BEACON_SPRITE_NAME`, `--sprite-name`, for the embedded one) shows
its name on the box's first row, centred, above `HP` and the bar: an ASCII
name in unscii 16, like
`HP`, a katakana one in the letters of the first Game Boy games (PKMN Strict
from [pkmn](https://github.com/nue-of-k/pkmn), two pixels a dot and a pixel
bolder, the dakuten above the cell; Credits below). A name is at most 15
bytes of UTF-8, all printable ASCII or all katakana: 15 ASCII characters, or
5 katakana (`tools/sprite_pack.py` says which characters). The screen shows no
name for a pack whose name is neither.

| Shows | Meaning |
| --- | --- |
| A coloured bar and `65/100` | The keyboard's battery (above), from a status advertisement received in the last minute. |
| An empty bar and `--/100` | The keyboard is heard, but neither battery has a reading. A dongle sends none of its own, and another central none before its first battery sample. A half has none when it is off or out of range, when it has not reported since it connected, and when the central does not fetch it (Then, as you want them: the halves' batteries). |
| Grey `HP` and `--/100` | No status advertisement in the last minute, or none since the Prospector Dongle started. |
| Nothing: the screen is dark | No key press on the keyboard for five minutes. |

An `HP` that stays grey has one of these causes:

- The broadcaster is not in the central's image: its line did not take (Building
  it with ZMK's CI, above, shows where to look), or that image is not flashed.
- The two images send and read different versions of the payload. Build both from
  one commit (The least, step 1).
- The two images have different channels (`CONFIG_BEACON_CHANNEL`).
- The keyboard is off, out of range or in ZMK's deep sleep.
- A central, such as the sprite sender, is connected to the Prospector Dongle,
  which does not hear the keyboard meanwhile.

The screen turns off when the keyboard has not been typed on for five minutes
(`CONFIG_BEACON_SCREEN_OFF_AFTER_S`, default 300; 0 keeps it lit): the
backlight fades out within a second, and the next key press, any key, either
half's on a split, lights it at once. Only the keyboard's key presses count, so the screen
also goes dark while only a pointing device is in use, and five minutes after
the Prospector Dongle started when no key press has reached it by then.

The name row shows the name of the sprite playing: the one a received pack
carries, or the embedded sprite's (`CONFIG_BEACON_SPRITE_NAME`). The row
exists in every build that can receive a sprite, empty until a named sprite
plays (an embedded sprite built without a name leaves it empty), and in a
build with a named embedded sprite.

### The status advertisement

What the keyboard's central sends and the Prospector Dongle reads: 10 bytes
of manufacturer data, the advertisement's only content, in a legacy,
non-connectable, non-scannable advertisement on a second advertising set
next to ZMK's own, every 200 ms for as long as the central runs. A key press and
a change of the modifiers refresh the payload, which goes on air at the next
advertising event (at most about 210 ms later) and adds no advertisement. The
layout is this module's own ([src/status_payload.h](src/status_payload.h)):

| Byte | What |
| --- | --- |
| 0-1 | The company id `FF FF`, no company's. |
| 2-3 | The magic `56 42` (`VB`). |
| 4 | The layout's version, 3. |
| 5 | The channel, `CONFIG_BEACON_CHANNEL`. |
| 6 | The left half's battery in percent, 0 for no reading (Then, as you want them: the halves' batteries). |
| 7 | The right half's battery, the same way. |
| 8 | A count of key presses, every key, either half's on a split, modulo 256. |
| 9 | The modifiers held, as the HID modifier byte (bit 0 left Ctrl to bit 7 right GUI). |

The Prospector Dongle adds up the differences between one count of key presses
and the next, so a lost payload loses no press. After more than a second without
a payload it starts again from the next one, and the presses of that time are not
counted.

A modifier is in the payload once it is a hold: its keycode held for 0.2 s, or a
non-modifier key pressed while it is down. A layer key or another modifier
confirms nothing. The modifier of a lazy sticky key (`lazy` on a
`zmk,behavior-sticky-key`) is there at once, with the key that it is for. A
modifier stays until the last key that holds it is released, and for 0.45 s after
its confirmation at least, so that a quick Shift+letter goes out in two
advertisements.

Nothing pauses the advertisement for idle. ZMK's deep sleep (`CONFIG_ZMK_SLEEP`,
off by default) powers the central off and stops it with the rest, and the wake
is a boot, which starts the count over.

Any change to the layout is a new version, and the Prospector Dongle takes
only its own: both ends are built from one commit, and across a change the
screen shows no data rather than wrong numbers. The payload carries neither
the active layer nor a charging state: no screen here shows a layer, and ZMK
knows no charging state (a peripheral's battery event carries its level
alone, and a device knows only whether USB powers it).

It goes out in plaintext, with no pairing: anyone with a Bluetooth scanner in
range reads the batteries, how many keys were pressed in each 200 ms and
which modifiers are held, never which keys; and the keyboard's address stays
the same for a whole boot, so a session can be followed.

The Prospector Dongle takes the payloads of its own version and channel, from any
keyboard in range. Two keyboards on one channel mix on its screen: the battery
follows whichever it heard last, and the presses are miscounted. A keyboard
running t-ogura's prospector-zmk-module does not show, nor does this module's
keyboard show on that module's scanner: the two share the company id and
differ in the magic and the length (read from the code, not tried).

The cost on the central: `CONFIG_BT_EXT_ADV`, about 34 KB of flash and 11 KB
of RAM on an nRF52840, and the host on the extended HCI commands; no
Bluetooth connection, and no set of ZMK's. With it a split central's scan
for its halves is an extended scan that follows nearby AuxPtr fields, and
ZMK's Zephyr fork lacks upstream 5ce9d0c621, so an invalid AuxPtr channel
index can trip a controller assert while a half is away (read from the
code, never seen). The one central it has run on is a USB-powered dongle
with no Bluetooth host: on a central half, on a keyboard that is not a
split, next to a host connected over Bluetooth, and on battery, it is built
and untried, and its draw on a battery is unmeasured.

### The serial port

On USB the Prospector Dongle is one CDC ACM serial port, product string
`Prospector Dongle`, and no keyboard: no HID device at all, under ZMK's
default USB IDs, which most ZMK devices keep. Find its port by that product
string, never by a `/dev/cu.usbmodem*` name, which follows the USB socket it
is plugged into, nor by its USB IDs. [tools/beacon_port.py](tools/beacon_port.py)
does so on macOS and Linux. It is one file and needs only Python 3.9 or later:

```sh
curl -O https://raw.githubusercontent.com/akira-toriyama/zmk-vfx-beacon/<commit sha>/tools/beacon_port.py
python3 beacon_port.py ports                  # this machine's USB serial ports, each with its product string
python3 beacon_port.py port                   # the Prospector Dongle's; --name <product string> for another device's
python3 beacon_port.py shot --out <file.png>  # a picture of the screen, by the 2400 baud below
```

The port's rate is a command:

- **1200 baud** reboots the device into its UF2 bootloader
  (`CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD`, on by default for the shield), so a
  host flashes it with no hands on the device: it sets the rate, waits for the
  drive, copies the image onto it (The least, step 4) and waits for the device
  to come back. On macOS `stty -f "$(python3 beacon_port.py port)" 1200` sets
  the rate; on Linux it is `stty -F`, not tried. A device of the keyboard with
  the option takes the same touch.
- **2400 baud** makes the device render its screen once more and send it over the
  port, band by band and closed by a CRC-32 (`CONFIG_BEACON_SCREEN_DUMP`, on by
  default for the shield; the header of [src/screen_dump.c](src/screen_dump.c)
  is the format). `beacon_port.py shot` writes it as a PNG and sets 115200 again.
  The dump is a part of the 1200 baud entry: a build without that option has no
  dump either. The screen stands still while the picture goes out, and a logging
  build leaves out the log lines of that moment. The picture is what the device
  draws, not what the backlight shows: a dark screen gives the picture it would
  show when lit. It shows whatever sprite plays, the sprite room's included (the
  default image plays the room's pack), and its name: keep any picture of a
  device that plays a sprite out of repositories, like the GIF.

The device acts when the rate changes. A port that is at 1200 or 2400 already
takes another rate first, and a USB reset sets it to 115200. Never set either
rate by accident: any program that does, a serial monitor or `stty` included,
gives the command.

Only the log may share the dump's port. A build that puts Zephyr's serial shell,
mcumgr's UART transport, the console's input, the Bluetooth monitor or the lines
of `CONFIG_LOG_MODE_MINIMAL` on it stops, and the message says what to change.
`CONFIG_BEACON_SCREEN_DUMP=n` takes the dump out instead.

**The log.** The shield's default image writes nothing to the port. Three lines
in `config/prospector.conf` make an image that logs to it at 115200
(`./scripts/build.sh --logging`, Building this repository, adds the same three):

```
CONFIG_ZMK_USB_LOGGING=y
CONFIG_USB_CDC_ACM_RINGBUF_SIZE=4096
CONFIG_ZMK_LOGGING_MINIMAL=y
```

The second keeps the boot log until a host opens the port, and the third leaves
out ZMK's debug lines. ZMK's `zmk-usb-logging` snippet is not for this device: it
adds a second port and moves the log there (read from the code, not tried). For
the log of the keyboard's central, follow
[ZMK's USB logging page](https://zmk.dev/docs/development/usb-logging).

The module's own lines have a level of their own, INFO by default.
`CONFIG_BEACON_LOG_LEVEL_WRN=y` leaves only its warnings and errors, without any
line of this table (`N` is a number):

| Line | From | What it says |
| --- | --- | --- |
| `N status payloads in 60 s; so far N keystrokes, N counter restarts (last jump N)` | The Prospector Dongle, every minute | How well it hears the keyboard, which sends 300 payloads a minute; 264 to 285 arrived from the one keyboard it has run with. 0 is the grey `HP` (The screen, above). A counter restart is a keyboard that rebooted and sent again within a second, or another keyboard on the channel. |
| `battery left N right N` | The Prospector Dongle, at each change | The two batteries, 0 for no reading. |
| `screen left N right N (fresh, payload N ms ago, N keystrokes)` | The Prospector Dongle, every minute and at each change of the bar | What the bar shows; `stale` in place of `fresh` is the grey `HP`. |
| `screen off: no key press for N s`, `screen on: key press` | The Prospector Dongle | `CONFIG_BEACON_SCREEN_OFF_AFTER_S` at work. |
| `advertising every 200 ms` | The keyboard's central, once | The broadcaster runs. |
| `advertising, N updates ok, N failed in 60 s; so far N start failures, N keystrokes, N modifiers confirmed; battery N/N` | The keyboard's central, every minute | Healthy with `advertising`, 0 failed and 0 start failures. An update is a payload that changed, so a keyboard at rest has none. Its keystrokes and the Prospector Dongle's grow alike. |

On the central, ZMK's own `Advertising failed to start` comes once each time a
Bluetooth host connects that is not the selected profile's. It is harmless: the
broadcaster has ZMK start its advertising again 100 ms later.

The lines about a sprite and its transfer (`sprite ...`, `begin: ...`,
`end: ...`) hold sizes and counts that can point to the GIF: keep a log that has
them out of anything public.

## The sprite

The screen plays a sprite pack (The sprite pack, below) above the HP bar:
centred, standing on the bar, and scaled to the largest size of its own
proportions that fits the space above it, 2 px in from the panel's top and
sides. The size that counts is the drawing's, the box that the GIF's pictures
ink together: the converter cuts the transparent margin around it off. So a
drawing of 100x100 px shows at 198x198, or 170x170 above a bar with a name row,
however large the GIF around it is.

The pack comes from one of two places: the sprite room in flash, where a
Mac put it over BLE (Swapping the sprite over BLE, below), or the image, when
`CONFIG_BEACON_SPRITE_GIF="<absolute path>"` made the build convert that one
GIF, the front view, and embed the pack. At boot an image with the receiver
plays the room's pack when it is whole, else the embedded one, else nothing
until a pack arrives. An image without the receiver plays the embedded one or
nothing.

While nobody types it plays at three quarters of the GIF's own tempo. It stands
still while the screen is off, during a transfer over BLE (Swapping the sprite
over BLE, below) and during a screen dump (The serial port, above). While the
keyboard is typed on it runs on the key presses instead: every press, any key,
either half's on a split, queues eight visibly different frames. A render
steps one of them while the queue holds one press's worth or less, and several
at a time (skipping frames, so the sprite runs faster) as presses pile up.
0.2 s after the last press arrived, the frames still queued are dropped and
the tempo resumes from the frame shown; the sprite never steps back. As that
0.2 s equals the advertising interval, a lone press shows three or four of its
frames before the tempo takes over. Every physical press counts once, at the
press, whether or not a hold-tap or a combo later holds it back or consumes it.

A pack with a back view shows it while a modifier is held on the keyboard and
the front view otherwise. Only a pack received over BLE has one: the sprite
sender packs a GIF with its back view when the collection has it (The sprite
sender, below), while a build embeds the front view alone, so an embedded
sprite never turns.

The keyboard reports a modifier once it is a hold (The status advertisement,
above), so a lone modifier key flips the sprite 0.2 s late, whatever the keymap's
tapping term. A mod-tap held alone sends its keycode at ZMK's hold decision and
flips it 0.2 s after that (0.4 s after the press with ZMK's default `&mt`), and
one whose hold another key decides flips it at once. With `hold-while-undecided`
a mod-tap flips it 0.2 s after the press, on a tap held that long too, and with
`hold-while-undecided-linger` on every tap (read from the code, not tried). A
quick Shift+letter flips the sprite for about half a second. After a longer hold,
the release flips it back within an advertising interval or two.

Each switch starts the other view from its first frame. Both views are drawn at
one scale, the largest at which both fit the space, so the switch changes the
drawing's size but not its pixels'. A keyboard that falls silent for a second
leaves the front view.

The sprite draws itself: the player inflates the frame's picture into a packed
canvas and scales it straight into the display buffer by nearest neighbour
(`src/sprite.c`), and the panel's SPI runs at 32 MHz. Redrawing a sprite takes
27-51 ms, flush included, and inflating a picture 0.4-0.6 ms per 1,000 pixels;
a frame whose picture is already on the canvas costs nothing, and catching up
after a slow render moves the frame index without decoding. Should the panel
show noise, a config can lower that clock (Then, as you want them: the panel's
clock).

Limits:

- The GIF is GIF87a or GIF89a, with at least one frame and at most 255 colours
  in all. Its frames are composed as browsers do it (disposal 0-3, transparency,
  interlace, local colour tables), with two differences: a frame whose data does
  not decode makes the converter refuse the GIF, where browsers play on, and a
  frame is cut at the GIF's own canvas, which Chromium and Firefox enlarge for a
  first frame that does not fit it.
- The drawing is no larger than the sprite box: 276x198, or 276x170 with the name
  row (a sprite name, or the receiver, which every build has unless its conf
  turns it off). A larger one stops the build with `static assertion failed:
  "CONFIG_BEACON_SPRITE_GIF is wider than the sprite box: ..."` or `"... is
  taller than the sprite box: ..."`.
- The sprite's canvas and dictionary (together two bytes a pixel of the drawing
  with more than 15 colours, one otherwise) and 8 KiB for the screen fit the LVGL
  pool, `CONFIG_LV_Z_MEM_POOL_SIZE`. A GIF that needs more stops the build in
  CMake, and the message names the size that would fit. The shield's pool is
  64 KiB, room for any drawing of the box at 15 colours, or about 200x140 px with
  more. It is 48 KiB only in a build with neither the receiver nor an embedded
  GIF.
- A frame's delay is the one a browser plays, 20 ms or more (a GIF's 0 and 10 ms
  play as 100 ms): the device refuses a pack with a shorter one, and plays at
  three quarters of that tempo.
- An embedded pack must fit the image's flash next to the code: about 150 KB
  with the receiver off (`CONFIG_BEACON_SPRITE_RECEIVE=n`), about 80 KB with
  it (the code partition is 356 KiB, the sprite room cut from it;
  `sprite_pack.py pack` prints a pack's bytes). With the receiver off, an
  overlay that gives the room back to the code raises it to about 540 KB
  (Then, as you want them: no receiver). One too large fails at the
  link, with ``region `FLASH' overflowed by N bytes``, not in CMake. This limit
  is the embedded pack's alone: a received one goes into the sprite room, which
  holds 384 KiB.
- The GIF is a personal file and never enters a repository: build locally with
  `./scripts/build.sh --sprite <gif>` (`firmware/prospector-sprite.uf2`), or in
  your own GitHub Actions run (A sprite image from GitHub Actions, below).
  `--sprite-name <text>` adds the name (15 bytes of UTF-8 at most, printable
  ASCII or katakana, without a double quote, a backslash or `??`); it names the
  GIF's subject, so it stays out of repositories like the GIF, and the script
  prints neither. Its output still tells something of the GIF: the GIF's size,
  CMake's `Sprite:` line and the image's FLASH use can name a GIF of a public
  collection to someone who has it, and the name's alphabet says whether its
  katakana name fit. So keep the build's output out of anything public, like the
  sender's lines (The sprite sender, below). The default image has no embedded
  sprite and no name: it shows the sprite received last, or none.
- A received pack is held to the box and the pool too, when the device opens it.
  It refuses one that exceeds either or breaks a rule of the format (The sprite
  pack, below), says so in its report, and plays the embedded sprite, or none.
  The device decodes a picture after the first only when its frame comes, so a
  pack with a broken one plays up to it. Then the embedded sprite, or none, takes
  its place, and the same happens at every boot until another transfer.
  `sprite_pack.py` makes no such pack.

### Swapping the sprite over BLE

With `CONFIG_BEACON_SPRITE_RECEIVE` (on by default for the shield; `=n` in a
consumer's `prospector.conf` turns it off) the device advertises connectably as
`Prospector Dongle` about once a second and offers one GATT service through
which a central writes a sprite pack into the sprite room, a 384 KiB flash
partition the shield overlay cuts from the code partition; any pack up to that
size goes in. The new sprite plays as soon as the transfer ends, named as the
pack says, and plays again after a reboot or a reflash (the UF2 bootloader
leaves the room alone). During the transfer the last picture stays on the
screen; a transfer that fails, or a pack that the device refuses (Limits,
above), brings the embedded sprite back, or no sprite. The keyboard's status is
not received while a central is connected: the screen greys only after a minute
without it, and a dark screen lights at the first key press after the connection
ends.

**Emptying the room.** Flashing an image, the Actions route's included, leaves
the pack in the room. Only an image that an overlay lets grow into the room
overwrites it (Then, as you want them: no receiver).

`./scripts/build.sh --reset` builds `firmware/prospector_RESET.uf2`, the default
image with `CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START=y`, which erases the room
at every boot. Flash it, let the device boot once, and flash your usual image again.
Without Docker, put that line into `config/prospector.conf` for one build of
your config's CI. There are three reasons to do it:

- The device goes to somebody else: the room keeps the last sprite and its name.
- The embedded sprite is to play again: a pack in the room plays in its place.
- The device does not start with the pack that is in the room.

During the erase, about eight seconds, the screen is dark and the device has no
USB port. The port is back about eleven seconds after the flash, against two or
three with the usual image (measured).

There is no pairing and no encryption: anyone in range can connect, write the
room and read the report (below). The report gives the name of the sprite
playing, where it came from, the last transfer since boot with the pack's size,
and the reading connection's interval and supervision timeout; nothing else.
Every transfer erases the room's first page, and flash wears with each erase, so
the device refuses a ninth transfer within 24 hours (Then, as you want them: no
receiver, has this limit and those on a connection's time).

A pack takes about a tenth of a second a KB from the first command to the
picture, about half of it erasing flash and the rest transferring at 24 kB/s; a
small pack shows within a second.

The protocol, for a sender (the sprite sender below is one), is the header
of `src/ble_receiver.c`. The control characteristic takes three commands, each
written with a response (a write without one is ignored):

- BEGIN with the pack's length: the device erases the room and answers.
- COMMIT after every 4 KiB written to the data characteristic: the device writes
  the page to flash and answers.
- END: the device checks the pack and shows it, and its report says how it went.

It refuses a BEGIN or a COMMIT whose erase or write to flash fails, and the
transfer ends there. Reading the control characteristic gives the report.

The device asks the central for a 15 ms connection interval itself, a second
into the connection, and a Mac applies it within another second. A sender waits
for it a few seconds at most (the report shows the interval). A central may
decline it, and the device takes BEGIN at any interval: the transfer is only
slower.

### The sprite pack

`tools/sprite_pack.py` turns a GIF, and optionally a second one for the back
view, into a sprite pack (`.spk`): the distinct pictures the GIF shows, packed
and deflated against the first, with the order and delays, the name, a length
and a CRC-32. It is what the player plays, embedded by the build from
`CONFIG_BEACON_SPRITE_GIF` with no back view, and the unit a sender writes
over BLE. The docstring of `tools/sprite_pack.py` has the byte layout and the
rules by which the tool and the device refuse a pack;
[docs/sprite-pack.md](docs/sprite-pack.md) has the reasons for the format and
what was measured. Standard library Python 3.9 or later:

```sh
python3 tools/sprite_pack.py pack [--name <text> | --name-stdin] -o <out.spk> <front.gif> [<back.gif>]
python3 tools/sprite_pack.py check <pack.spk> <front.gif> [<back.gif>]   # every frame against the GIFs
python3 tools/sprite_pack.py info <pack.spk>
```

The GIF, the pack and the name are personal and stay out of repositories,
as above. The tool prints sizes and the name's alphabet only, which can still
point to a GIF of a public collection: keep its output out of anything public.

`tools/sprite_colours.py [--count N] <front.gif> [<back.gif>]` prints the
colours a sprite shows most, one line of five (or N) `RRGGBB` words. It picks
them in four steps:

1. In each GIF it sums the pixels of each colour over the frames, each frame
   weighted by its delay. Transparent pixels are left out, and so are dark ones
   (value under a fifth: the outline, which the LEDs would light white) unless
   the sprite shows nothing else.
2. It scales the GIFs (the sprite's views, the front first) to one total, counts
   the front twice, because the screen shows the back only while a modifier is
   held, and adds them.
3. It merges each shade within a distance of a heavier colour into that colour.
4. It puts the heaviest lively colour (saturation and value at least a quarter)
   first and the rest after it, heaviest first. When the sprite shows fewer
   colours than the line has words, the line cycles through them.

The key LEDs of a keyboard running
[zmk-vfx-lantern](https://github.com/akira-toriyama/zmk-vfx-lantern) take the line
as their palette, slot 0 first: its `tools/lantern_port.py palette` writes it
on the keyboard's port (zmk-vfx-lantern's README, The host). The docstring of
`tools/sprite_colours.py` has the constants and why. The line can point to the
GIF, because the same tool over the same public collection gives anyone the same
line: keep it out of anything public, like the pack and the name.

### The sprite sender

`tools/sprite-sender/` is the Mac side of the swap: a Swift app that picks the
next GIF of a collection, packs it (with its back view when the collection has
one) through `sprite_pack.py`, and writes the pack into the sprite room over
BLE. The collection is a directory of `<number>.gif` files; it goes through
them in number order, or through a range of the numbers only, one GIF a run,
around and around, once a day from a LaunchAgent, say.
The collection stays off every repository, and so does the state file, whose
number names the GIF:

```sh
cd tools/sprite-sender && ./package.sh          # SpriteSender.app, signed (its header)
SpriteSender.app/Contents/MacOS/sprite-sender daily --config <sender.json> [--device <identifier>] [--dry-run]
SpriteSender.app/Contents/MacOS/sprite-sender send <pack.spk> [--device <identifier>]   # one pack as it is
SpriteSender.app/Contents/MacOS/sprite-sender report [--device <identifier>]            # the device's report, one line on stdout
SpriteSender.app/Contents/MacOS/sprite-sender list                                      # the Prospector Dongles in range
SpriteSender.app/Contents/MacOS/sprite-sender colours --config <sender.json> [--count N]
```

`sender.json` holds absolute paths, or paths relative to itself:
`{"front": "<dir>", "back": "<dir>", "state": "<file>", "range": "<first> ~ <last>", "names": "<csv>", "device": "<identifier>"}`.
`front` and `state` are required. Any other key, a misspelled one of these
included, is a config error (exit 2).

A GIF of the collection is a file of `front` named a positive integer as plain
digits and `.gif`, exactly: `<number>-<form>.gif`, any other name and the
subdirectories stay out. A number with a leading zero stays out too, without a
message: of a collection padded to three digits, `001.gif` to `099.gif` are
never sent. A GIF's back view is the file of the same name in `back`; without
one the pack holds the front only. `range` keeps only those numbers: `"1 ~ 649"`
goes from the first to the 649th and back to the first, and `"100 ~"` runs from
100 to the last number there is. Give a range when `front` holds more than the
set you want: without one every number is in the rotation, and in a directory of
National Pokédex GIFs not every number is a species. A state outside the range
continues at the next number in it, wrapping to the first.

The sprite name comes from `names`, PokeAPI's
`pokemon_species_names.csv`, with the GIF's number as the species' National
Pokédex number. Each run, `tools/name_dictionary.py <csv> --number <n>` prints
the first of these two that the screen can show whole, or nothing:

1. The katakana name, composed (NFC), when it is 15 bytes of UTF-8 at most and
   every character is in the katakana font (`sprite_pack.py`'s
   `KATAKANA_RANGES`).
2. The English name, when it is 15 bytes of printable ASCII at most. It is first
   folded where the collection's names need it and nowhere else: a gender sign
   at its end becomes a space and `F` or `M`, a typographic apostrophe becomes
   `'`.

`--lang en` tries the English name alone (the Actions route's default, below).
When the tool prints nothing, or without the `names` key, the name is the GIF's
number. The log says which alphabet (`name: katakana from the name dictionary`
or `name: ASCII`), never the name, its length or whether an ASCII name is the
number.

The device that a run connects to is the one that `--device` names, else the
`device` of `sender.json`, which `daily` alone reads, else the only one in range:

- **Named**, the run connects as soon as it hears that device, and to no other.
- **Not named**, it goes on listening for 30 seconds after the first Prospector
  Dongle, and connects to that one unless it hears a second. When it does, it
  exits 1 and writes to neither. This stop is not certain: a Mac hears only some
  of the advertisements, and can miss the second one for all of the 30 seconds.
  Only a named device is sure.

Either way a run that hears no such device for 60 seconds exits 1.

`list` prints the identifiers. It listens for 60 seconds, connects to none, and
prints `<identifier> rssi=<dBm>` for each Prospector Dongle as it first hears it;
it exits 1 when it hears none. An identifier is this Mac's own for the device,
and another Mac has another. It was the same after the device was unplugged and
plugged in again; a restart of the Mac, a new image on the device and a run with
two devices in range are not tried.

The state file holds the number of the GIF tried last; its directory is made
when missing, and a state that is no number starts the rotation over. `daily`
writes it before it packs and sends the GIF, so that a GIF the device refuses
costs one day. The exit code of `daily` says how it ended:

| Exit | What happened | The next `daily` |
| --- | --- | --- |
| 0 | The device shows the pack. | The next GIF. |
| 1, before the state is written | The config, the collection or the names CSV cannot be read, no GIF is in the range, Bluetooth is not allowed, or the state cannot be written. | The same GIF. |
| 1, after it | The GIF does not convert, the Bluetooth dialog of a first run is refused or not answered, Bluetooth is off, no device was heard, or not the named one, two were heard and none is named, the connection failed, or the device refused the transfer (the ninth in 24 hours, for one) or the pack. | The next GIF. |
| 2 | Bad usage, a config error, or a names CSV that is not PokeAPI's. | The same GIF. |

A run that fails before the transfer begins leaves the sprite that was playing.
One that fails during it leaves the embedded sprite, or none.

`colours` prints the colours of the GIF the state names, the sprite on
the device after a `daily` that succeeded, and of its back view when the
collection has one, weighed as `sprite_colours.py` (above) says, and sends
nothing; it exits 1 with no state, no readable front GIF, a config it cannot
read or the colour tool failing, 2 for bad usage or config. Its line can
point to the GIF (The sprite pack, above). A LaunchAgent
that runs it after each successful swap and hands the line to the keyboard
is in zmk-vfx-lantern's README (The host: every morning).

No line the sender logs or prints names a GIF, the sprite, the name's length, a
GIF's number or how many GIFs the rotation holds. A number, or a rare length
matched against the public list of names, names the subject, and the count of
an open range over a public collection gives the range's first number, the GIF
of a run without a state. Lines still tell something of the GIF:

- The name's alphabet (the `name:` line, the device's report's `name=`) says
  whether the katakana name fit the HP bar, which holds five katakana. So with
  a complete CSV `ASCII` is a name of six or more, a length, and a run of such
  days can place the GIF.
- With `back` in the config, whether the GIF has a back view (the `no back
  view for this GIF` line, the `pack:` line's animations) puts it among the
  numbers that have one or among the rest (above 649, some: The Mac route,
  above).
- The pack's size (the `pack:`, `start` and `end answered:` lines, the erase
  time of `begin answered`, the report's `expected`, `received`, `erase_ms` and
  `store_ms`) can name the GIF to someone who makes packs from the same
  collection.

So keep the sender's lines, the `colours` line among them, out of anything
public.

The Mac route, above, has the app's signing identity and its Bluetooth
permission.

### A sprite image from GitHub Actions

Without a Mac or Docker, a sprite image comes out of a GitHub Actions run: the
reusable workflow `.github/workflows/prospector-sprite.yml` of this repository
fetches one GIF, the front view, and its name and builds
`prospector-sprite.uf2` with them embedded, in the caller's run, where alone
the picture exists (this repository's CI and release never fetch one, and
never call it). Three steps, from the template repository
[prospector-sprite-template](https://github.com/akira-toriyama/prospector-sprite-template):

1. Make a repository from the template ("Use this template"), **private**: the
   artifact of a public repository's run can be downloaded by anyone, and it
   holds the picture.
2. Run its `prospector-sprite` workflow (Actions, "Run workflow") with the
   sprite's number, and `en` or `ja` for the name. About four minutes.
3. Download the run's artifact `prospector-sprite` and flash the
   `prospector-sprite.uf2` in it (The least, above, step 4). Another sprite
   is another run; the artifact stays for GitHub's 90 days.

The image is built from the commit of this repository that the workflow's `uses:`
line names, the template's own pin included. Make it the commit that your
keyboard's config pins, the module's `revision` (The least, step 1): with another
version of the payload the `HP` stays grey.

The workflow file's `inputs:` and `secrets:` describe every input. The
number is the file `<number>.gif` of a directory of the sprites repository at a
fixed commit, and the species row of PokeAPI's `pokemon_species_names.csv` at
another, each fetched from raw.githubusercontent.com in one request. The
defaults are PokeAPI's two repositories at the commits this module was tried
with (`DEFAULTS` in `tools/sprite_fetch.py`). Another repository (a mirror, a
fork, a private copy with the `sprites_token` secret) needs its commit given too,
as a full SHA: a branch, a tag or a short SHA fails the run, and so does a
redirect, which could take the token to another host.

The name is the CSV's for the number: with `en`, the default, the English name,
with `ja` the katakana name when the HP bar shows it, else the English one (The
sprite sender, above, for the fold and the limits). When neither fits, it is the
number. The `name` input replaces all of that: 15 bytes of UTF-8 at most, all
printable ASCII or all katakana, without a double quote, a backslash or `??`; any
other fails the run. The pictures are yours to fetch for your own device: nothing
of them enters this repository, the template or any release.

The image is for a device that gets its sprites this way. It has no receiver
(`CONFIG_BEACON_SPRITE_RECEIVE=n`): it neither advertises nor connects, so the
sprite sender cannot reach it, the sprite room's pack is left alone (Swapping
the sprite over BLE, above, says how to empty the room) and the embedded one
plays, without a back view, and the pack may take the flash the receiver would
(Limits, above: about 150 KB). Its screen never turns off
(`CONFIG_BEACON_SCREEN_OFF_AFTER_S=0`), keyboard heard or not, so the sprite
shows before the broadcaster is set up on the keyboard (The least, above). The
`extra_conf` input appends Kconfig lines to its `prospector.conf`
(`CONFIG_BEACON_SCREEN_OFF_AFTER_S=300` for the five minutes, say); a line that
does not take fails the run, which names its symbol. `extra_overlay` is its
`prospector.overlay` (the panel's clock, or the sprite room's flash for a larger
pack: Then, as you want them). The firmware is built from ZMK `main` and
`zmkfirmware/zmk-build-arm:stable` as they are at the time of the run: the
picture and its name are pinned by the inputs' commits, the rest moves with ZMK.

A private config repository of your own calls the same workflow from a job
of its own, the workflow pinned by a commit of this repository (in a public
one anyone can download the run's artifact, which holds the picture: step
1 above). The commented lines are for GIFs from a private repository, with a
token from the calling repository's secrets, and for an overlay:

```yaml
on:
  workflow_dispatch:
    inputs:
      number:
        description: "The sprite's number"
        required: true
jobs:
  sprite:
    uses: akira-toriyama/zmk-vfx-beacon/.github/workflows/prospector-sprite.yml@<commit sha>
    with:
      number: ${{ inputs.number }}
      # sprites_repo: <owner>/<repo>
      # sprites_ref: <full commit sha>
      # sprites_dir: <path in it>
      # extra_overlay: "&st7789v { mipi-max-frequency = <16000000>; };"
    # secrets:
    #   sprites_token: ${{ secrets.SPRITES_TOKEN }}
```

It builds with this repository's own manifest, never the caller's: the
caller's `build.yaml`, ZMK pin and `config/` stay out of it. A repository
whose settings require every action to be pinned by SHA may refuse the tag
references inside the reusable (`actions/checkout@v7`); untried.

A GIF that does not fit fails the run in one of three places, the log naming
sizes and never the picture: CMake (`do not convert to a sprite pack`, or
`needs about N bytes of the LVGL pool`), the compiler (`static
assertion failed: "CONFIG_BEACON_SPRITE_GIF is wider than the sprite box`, or
taller) or the linker (``region `FLASH' overflowed``; Limits, above).

## What the module provides

| Path | What |
| --- | --- |
| `boards/shields/prospector/` | The shield: ST7789V2 panel over SPI3, PWM backlight on D6 (P1.11), a dummy kscan (ZMK needs one), one USB CDC ACM port and no HID device, with the status screen on (`CONFIG_BEACON_SCREEN`). `prospector.conf` holds the defaults a consumer can override. |
| `src/status_observer.c` | The BLE observer. It brings Bluetooth up itself (`CONFIG_ZMK_BLE=n` in the shield, so ZMK never advertises), scans passively without a duplicate filter, and reads each half's battery, the key press count and the modifiers held from the status payloads of its channel. The scan pauses while the sprite receiver has a central connected. |
| `src/ble_receiver.c` | `CONFIG_BEACON_SPRITE_RECEIVE`: advertises connectably, takes a sprite pack over one GATT service into the sprite room and shows it. The protocol is its header. |
| `src/sprite_room.c` | The sprite room (the shield overlay's `sprite_partition`, 384 KiB): its flash work, and its erase at boot with `CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START`. |
| `src/status_broadcaster.c` | `CONFIG_BEACON_STATUS_BROADCAST`: on the keyboard's central, sends the status payload as manufacturer data on an advertising set of its own next to ZMK's (The status advertisement, above). |
| `src/key_state.c` | Which key presses the broadcaster counts, and when a modifier is a hold. |
| `src/status_payload.h` | The payload both sides share: 10 bytes, the prefix, the version, the channel, the two battery bytes, the key press counter and the modifier byte. |
| `src/prospector_screen.c` | `CONFIG_BEACON_SCREEN`: ZMK custom status screen (LVGL 9), the HP bar along the bottom, which it updates from the observer's state every 500 ms, and the sprite above it; checks at compile time that an embedded GIF fits. |
| `src/hp_bar.c`, `src/hp_bar.h` | The HP bar: `HP`, the bar with its value and, with the name row, the playing sprite's name on the row above; and the mapping of the payload's two batteries to its one level. |
| `src/font_pkmn.c`, `src/font_pkmn.h` | The katakana font of the name row, generated by `tools/pkmn_font.py`. |
| `src/sprite.c` | `CONFIG_BEACON_SPRITE_GIF` and `CONFIG_BEACON_SPRITE_RECEIVE`, either or both: the sprite pack player, with one invalidation per changed picture and its own nearest-neighbour draw into the display buffer. It plays the embedded pack and, with the receiver, the room's or a received one, and names the HP bar. |
| `src/sprite_clock.c` | Which frame of the sprite is due: its tempo, the eight frames of a key press, the endless loop, and the back view of a pack that has one (a received pack) while a modifier is held. |
| `src/sprite_pack.c`, `src/inflate.c` | The reader of a sprite pack and its inflater. |
| `src/bootloader_on_1200_baud.c` | `CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD`: setting the serial port to 1200 baud reboots the device into its UF2 bootloader. On by default for the shield; a device of the keyboard turns it on in its conf (Then, as you want them). |
| `src/screen_dump.c` | `CONFIG_BEACON_SCREEN_DUMP`: setting the serial port to 2400 baud makes the device render its screen once more and send it over the port, band by band, with a CRC-32. It takes the rate from the 1200 baud entry and is on by default for the shield. |
| `src/screen_off.c` | `CONFIG_BEACON_SCREEN_OFF_AFTER_S`: fades the backlight out and blanks the panel once no key press has arrived for that long, and lights both at the next key press. The screen keeps being drawn while it is dark; only the sprite's tempo stands still. |
| `src/backlight.c` | Lights the backlight, the LED that the devicetree's chosen `beacon,backlight` names, at boot, before LVGL and ZMK's display start, and sets it for `src/screen_off.c`. The brightness is `CONFIG_BEACON_BACKLIGHT_BRIGHTNESS`. |
| `Kconfig` | Every `BEACON_*` option, with its help, and the Bluetooth defaults that the broadcaster and the receiver need. |
| `tools/` | The host's side: `beacon_port.py` (The serial port), `sprite_pack.py` and `sprite_colours.py` (The sprite pack), `name_dictionary.py` and `sprite-sender/` (The sprite sender), `sprite_fetch.py` (Pokémon sprites) and `pkmn_font.py`. |
| `.github/workflows/prospector-sprite.yml` | The reusable workflow that builds an image with a sprite embedded (A sprite image from GitHub Actions). |

`src/key_state.c`, `src/sprite_clock.c`, `src/sprite_pack.c` and `src/inflate.c`
are plain C that also compiles on the host, where `scripts/harness/` tests them.
The harness also draws the status screen with LVGL, from `src/prospector_screen.c` and
`src/hp_bar.c`, and compares it with `docs/screen.svg`.

## Building this repository

```sh
./scripts/build.sh              # every target in build.yaml: firmware/prospector.uf2, corne_left.uf2 and reviung41.uf2
./scripts/build.sh prospector   # one
./scripts/build.sh --logging    # firmware/prospector-logging.uf2: the log on the serial port
./scripts/build.sh --sprite ~/a.gif --sprite-name "A"  # firmware/prospector-sprite.uf2 (local only)
./scripts/build.sh --sprite-conf <dir>/sprite.conf     # the same, from what tools/sprite_fetch.py wrote
./scripts/build.sh --reset      # firmware/prospector_RESET.uf2: empties the sprite room (Swapping the sprite over BLE)
./scripts/build.sh prospector --kconfig CONFIG_LV_USE_SYSMON=y --kconfig CONFIG_LV_USE_PERF_MONITOR=y --tag perf  # firmware/prospector-kconfig-perf.uf2
./scripts/build.sh --update     # refresh zmk@main and its modules first
./scripts/build.sh --help       # every option
```

The compile runs in Docker (`zmkfirmware/zmk-build-arm:stable`). The script runs
on the host and needs bash, rsync, shasum and flock there (on macOS, the
system's lockf in flock's place). Each run ends with the images' sha256, flash and RAM use, and the revisions
they were built from. `--logging`, `--reset`, `--sprite` and `--sprite-conf`
build the `prospector` shield only: without a target the run takes build.yaml's
`prospector`, and a run that names another target stops.

The west workspace lives in `~/.cache/zmk-vfx-beacon`. The first run downloads
ZMK and its modules into it, and a later one updates them by itself only when
`config/west.yml` has changed or the last update did not finish. Every clone
shares the workspace; `ZMK_WS=<dir>`, an absolute path outside the repository,
names another. `--clean` deletes what the script made in it.

One build runs at a time on a machine, whatever its workspace: a second one says
which run it waits for and starts when that one ends. The `build.sh` of
zmk-vfx-lantern and the `build-zmk.sh` of
[akira-toriyama/canon](https://github.com/akira-toriyama/canon) wait in the same
line.

The images are build checks as much as firmware: `prospector.uf2`, the
Prospector Dongle's image and the one the release attaches; `corne_left.uf2`,
the broadcaster on ZMK's stock split central, the Corne's left half on the
nice!nano, with the halves' batteries
([config/corne_left.conf](config/corne_left.conf)); and `reviung41.uf2`, the
broadcaster on ZMK's stock Reviung41 on the nice!nano, a keyboard that is
not a split ([config/reviung41.conf](config/reviung41.conf)). The last two are
built so that a change which breaks the broadcaster on stock ZMK fails here,
never attached to a release, never run on hardware.

Every build, a local one too, stops when a `CONFIG_` line of
`config/<shield>.conf` or of `--kconfig` did not take: Zephyr only warns about
such a line, and the image would be without it. A build with no option that adds
Kconfig lines checks the shield's own conf and defaults the same way.

CI builds every `build.yaml` target against ZMK `main` as it is at the time of
the run, nothing patched: on pull requests that change a file the build reads
([scripts/build-scope.sh](scripts/build-scope.sh)), on pushes to `main`, and once a
week, so that a ZMK change that breaks a target shows here without a push. The
summary of each build job names the ZMK commit and the `zmk-vfx-beacon` commit
that it built (The least, step 1). On a pull request it also says how the image
compares with the base branch's: byte-identical, or the change in FLASH and RAM.
On those pull requests and once a week, CI also builds the Actions route's image,
with a made-up GIF, and does not upload it.

While a commit since the last release tag moves the version, every push to
`main` refreshes one rolling draft release with `prospector.uf2` attached, and
it alone. Until there is such a commit, there is no draft. After a push whose
`prospector` build failed, the draft has no image until a later push builds one.
Publishing the draft by hand creates the tag. A release's `prospector.uf2` pairs
with a keyboard built from that release's tag (The least, step 1).

## The one consumer

The one keyboard this module has run on is the Cyboard Imprint of
[akira-toriyama/canon](https://github.com/akira-toriyama/canon), through its
Imprint Dongle, the split central whose config carries the real conf and pins
this module by commit; what was seen on its hardware, and when, is the hardware
record in [CLAUDE.md](CLAUDE.md). Its repository has worked examples of what this
README leaves to you:

- [config/imprint_dongle.conf](https://github.com/akira-toriyama/canon/blob/main/config/imprint_dongle.conf)
  has the broadcaster and the halves' batteries on a dongle, beside lines that
  only its ZMK and Zephyr patches define and its own choices: take the lines from
  this README, not the file. Its patches carry the fix of zmk#3522 (Then, as you
  want them: the halves' batteries).
- [config/imprint_left.conf](https://github.com/akira-toriyama/canon/blob/main/config/imprint_left.conf)
  and `imprint_right.conf` have the 1200 baud entry on both halves, neither of
  which is the central, and
  [config/cdc_acm_port.dtsi](https://github.com/akira-toriyama/canon/blob/main/config/cdc_acm_port.dtsi)
  the port that their board lacks.
- `./scripts/flash-dongle.sh <image.uf2>` flashes a device through the 1200
  baud touch and checks that the volume belongs to that device (The serial
  port).

## Credits and license

MIT ([LICENSE](LICENSE)). The overlay, the panel parameters and the backlight
initialization derive from
[t-ogura/prospector-zmk-module](https://github.com/t-ogura/prospector-zmk-module)
(MIT), itself derived from
[carrefinho's Prospector](https://github.com/carrefinho/prospector-zmk-module).
The katakana font (`src/font_pkmn.c`, generated by `tools/pkmn_font.py`) is
PKMN Strict from [nue-of-k/pkmn](https://github.com/nue-of-k/pkmn) (MIT,
Copyright (c) 2009-2015 Nue); the file carries its notice. The inflater
(`src/inflate.c`) is an altered version of puff 2.3 from
[zlib](https://github.com/madler/zlib)'s `contrib/puff` (zlib license,
Copyright (C) 2002-2013 Mark Adler); the file carries its notice and says what
is altered.
