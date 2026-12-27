# CLAUDE.md

Claude Code notes: what breaks, where the reasoning lives (source headers), how to
build, flash and read the devices. Usage: [README.md](README.md). English only.

## What this repository is

- A ZMK module for both ends of the status advertisement: the **Prospector
  Dongle** (shield `prospector`: a BLE observer showing the keyboard's battery as
  an HP bar under a sprite, which a Mac swaps over BLE into the sprite room,
  `CONFIG_BEACON_SPRITE_RECEIVE`) and the broadcaster for a keyboard's
  central, a split's or the keyboard itself when it is not a split
  (`CONFIG_BEACON_STATUS_BROADCAST`; canon's **Imprint Dongle** is the one on
  hardware). Device names follow canon's
  [docs/glossary.md](https://github.com/akira-toriyama/canon/blob/main/docs/glossary.md):
  Cyboard Imprint (the halves), Imprint Dongle (the split central), Prospector
  Dongle; never "XIAO dongle" or "scanner".
- Two roles in one tree ([config/west.yml](config/west.yml)): a Zephyr module
  (`zephyr/module.yml`, `boards/`, `src/`, `Kconfig`, `CMakeLists.txt`) and the
  zmk-config (`config/`, `build.yaml`) that CI and [scripts/build.sh](scripts/build.sh)
  build. Its images:
  - `prospector`: the Prospector Dongle's.
  - `corne_left`: ZMK's Corne on the nice!nano, its left half the central.
    `config/corne_left.conf` has the broadcaster's line and the fetching of the
    halves' batteries (canon t-4hw7, 2026-11-08).
  - `reviung41`: ZMK's Reviung41 on the nice!nano, a keyboard that is not a
    split. `config/reviung41.conf` has the broadcaster's line alone (canon
    t-r9dt, 2026-11-09).

  The last two are check builds: CI compiles the broadcaster on a stock split
  central and on a stock keyboard that is not a split, against unpatched ZMK
  `main`, so that a change that breaks it there fails here first. They are
  never attached to a release (release.yml's asset guard names them) and never
  run on hardware: canon's Imprint Dongle stays the one broadcaster on
  hardware, built with canon's ZMK patches and two peripherals.
- Three repositories pin this one by commit SHA:
  - [canon](https://github.com/akira-toriyama/canon), the one keyboard on
    hardware, for both dongles and the halves. Its `config/imprint_dongle.conf`
    has `CONFIG_BEACON_STATUS_BROADCAST=y`,
    `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y` and
    `CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD=y`. Its halves take the 1200 baud
    entry alone (`config/imprint_left.conf`, `config/imprint_right.conf`,
    `config/cdc_acm_port.dtsi`). A merge here reaches the devices with canon's
    pin bump and a flash.
  - zmk-config-lantern-check, README's recipe under ZMK's own workflow (Build).
  - prospector-sprite-template, which calls the reusable
    `prospector-sprite.yml` (Build).
- **A new payload version moves all three pins in one sitting** (Invariants, the
  payload). The observer takes its own version alone, so canon's keyboard and
  its Prospector Dongle need images of one version, and a pin left behind
  builds the old layout for whoever follows it.
- **A merge to `tools/` reaches the user's daily run without a pin.** The
  `sprite-sender` wrapper in the user's dotfiles (`home/modules/packages.nix`)
  archives `tools/` from this clone's `origin/main`, as last fetched, and
  rebuilds the app when that commit has changed. The 06:00 LaunchAgent
  (`system/modules/sprite-sender.nix`) then runs `daily`, `colours` and canon's
  `dongle.py palette` and `dongle.py effect --daily`, each only after the one
  before it succeeded. So before a merge that changes what the first two run,
  run `daily --dry-run` and `colours` with the pull request's own build.
- README is written for a consumer, in the order a consumer reads it: whether
  it fits their keyboard, the least, the options, the sprites, what it does, the
  sprite in detail.
  - No history: no task ids, dates or records of canon's. They live here.
    [history.yml](.github/workflows/history.yml) fails a pull request that puts
    them anywhere else in the tree, but for the files in its `skip`. Source
    comments, Kconfig help, docs/sprite-pack.md and the release notes are under
    the same rule. `glyph.toml`'s subject patterns drop a trailing task id from
    the notes.
  - canon is named only in the section The one consumer, the one before Credits
    and license, and is "the one consumer" elsewhere. CI does not check that.
  - The list "It fits a keyboard when all of these hold" sums up The least,
    steps 1 to 3, and The status advertisement. A pull request that changes a
    fact there (ZMK's version, which central has run on hardware, the dongle's
    role) changes the list too.
  - README's step 1 sends its reader to the line of `zmk-build.yml`'s job
    summary that names the ZMK and module commits: keep that line.
  - README sends its reader to "the hardware record in CLAUDE.md", the last part
    of Invariants: keep that name.
- "Pokémon sprites" is the one place in README with the rights lines (the
  template repository's README, "The pictures and the names", says the same in
  its own words: change the two together), the three routes by what the reader
  has, and the Mac route (canon t-tw7z, 2026-11-08).
  - The Mac route's plain LaunchAgent plist ends with the swap; zmk-vfx-lantern's
    README, The host: every morning, adds the key LEDs' step as a script that
    the agent runs in the sender's place (canon t-t63a).
  - Its first run goes through launchd (`launchctl kickstart`) because macOS
    gives the Bluetooth permission to the process it holds responsible for the
    run. The header of [package.sh](tools/sprite-sender/package.sh) has the
    rule and README the table: the app when launchd runs the app's executable,
    the script's shell when launchd runs a script, the terminal or the editor
    otherwise. Seen in the TCC log (`subsystem == "com.apple.TCC"`): the
    responsible process under a LaunchAgent (its `Resp:`), whose answer survives
    a rebuild under the same identity (canon t-3cf6, 2026-10-05), and the
    wrapper's bash (`/nix/store/…-bash-5.3p9/bin/bash`) in the 06:00 run and VS
    Code for a run from its terminal, the app only the requesting process
    (2026-11-09). `/bin/sh` is not tried.
  - Its numbers were measured on 2026-11-08 against `DEFAULTS`' commits: the
    sparse clone took 2 s and its sparse-checkout 13 s, `.git` 100 MB, 1,025
    front and 928 back GIFs, every number 1 to 649 with both and a species row
    and 649 the largest such prefix (the 157 fronts without a row are all form
    ids from 10001 up). When `DEFAULTS` moves, re-count them.
  - The way it gives to make the `sprite-sender` signing identity is Keychain
    Access. chord's `setup-signing-cert.sh`, which made the user's `chord-dev`,
    stops without a message under macOS's LibreSSL (`openssl pkcs12 -legacy` is
    unknown to it, 2026-11-08).
  - The colour paragraphs of "The sprite pack" and "The sprite sender" name
    zmk-vfx-lantern's `tools/lantern_port.py` and its README's The host for the
    keyboard's side (canon t-t63a, 2026-11-08).
- `tools/`, each tool described by its docstring or header. Standard library
  only, Python 3.9: macOS's `/usr/bin/python3` runs them for the sender and the
  ZMK build image for a sprite build (the tests are green on 3.9.6 and on the
  image's 3.12.3, 2026-12-23).
  - `gifpics.py`: GIF composition as browsers do it. Broken GIFs were measured
    against Chromium 161, Firefox 162.0.1, WebKit 27.2 and Pillow 12.3.0
    (2026-12-23; the table is in the body of #119).
  - `sprite_pack.py`: the sprite pack
    ([docs/sprite-pack.md](docs/sprite-pack.md)). That page's numbers are the
    user's collection's, its 649 pairs and 1,298 GIFs, measured and compared
    with Pillow on 2026-10-06; its comparison of 4 with 8 bits a pixel is of
    2026-12-24 (a dictionary that also holds picture 0 shifted by one pixel was
    measured, not adopted).
  - `sprite_colours.py`: the colours a sprite's GIFs show most, for the key
    LEDs' palette of canon's keyboard. The user's calls: the colours of both
    views (2026-10-20, #41, canon t-0967), dark left out (2026-10-20, #42), the
    back at half the front (2026-10-21, #44, canon t-skdt). `MERGE_DISTANCE`
    was checked on ten sprites of the collection (2026-10-19, #39).
  - `name_dictionary.py`: one sprite's name by National Pokédex number, from
    PokeAPI's species names CSV, for the sender at each run and for
    `sprite_fetch.py`: the one rule of which name a sprite gets (Invariants).
    Its output names a species, so it goes down a pipe only.
  - `sprite_fetch.py`: fetches one GIF and the CSV from their repositories at
    fixed commits and writes the build's Kconfig fragment, for
    `prospector-sprite.yml` (Build) and for `build.sh --sprite-conf`.
  - `beacon_port.py`: the Prospector Dongle's port by its USB product string,
    and its screen as a PNG (Debugging).
  - `pkmn_font.py`: renders the name row's katakana font, `src/font_pkmn.{c,h}`,
    from the pkmn TTF, which is not in the repository (clone nue-of-k/pkmn). Run
    it again rather than edit them. Its `preview` prints a katakana text's
    glyphs as pixels. The fullwidth characters that
    `sprite_pack.KATAKANA_RANGES` leaves out are empty in pkmn or special tiles
    of the games (2026-10-26).
  - Tests: `python3 -m unittest discover tools`, and the same with
    `/usr/bin/python3` (CI: `tools-test.yml`). They write their own GIFs, CSV
    and TTF. `test_sprite_fetch.py` serves its files from an HTTP server of its
    own, and `test_beacon_port.py` runs on a pseudo-terminal, never a device's
    port. Run them outside Claude Code's Bash sandbox, which refuses the server,
    the pseudo-terminal and `ioreg`: inside it 9 tests of the second fail with an
    error and none of the first runs (2026-12-27). The 1,298-GIF checks against
    Pillow and the round trips are local only: the GIFs are personal files.
- `tools/sprite-sender/` (Swift, no dependencies; README "The sprite sender"
  has the config, the choice of the device and the exit codes).
  - `SpriteSenderCore` is pure: the arguments (`Command`), the config, which
    refuses any key it does not know, the rotation, the choice of the device
    (`Discovery`), the name's last resort, report v1 and the page plan. `swift
    test` runs on CI's macOS runner (`tools-test.yml`) and on this Mac, outside
    the sandbox; a Mac with only CommandLineTools has no XCTest.
  - `SpriteSender` does files, the Python tools as child processes
    (`Tools.swift`: the pack converter, the colours, the name) and CoreBluetooth
    (Swift 5 language mode: CoreBluetooth's delegate types are not Sendable).
  - `package.sh` makes `SpriteSender.app` with the Python tools in its
    Resources. It signs with the `sprite-sender` identity, or with the one that
    `SIGN_IDENTITY` names; the dotfiles wrapper passes `chord-dev`. `--version`
    prints the checkout's commit, or `unpackaged` for a bare `swift build` and
    for an app built from an unpacked `git archive`, which the daily run's is.
  - The user's calls: the state moves before the transfer, so a GIF that the
    device refuses costs one day (canon t-mxb7, 2026-10-13); a range is
    `first ~ last` or `first ~`, never a list (canon t-m7nh, 2026-10-14). A
    state file written before 6c9bbe5 (2026-11-05) names the GIF's file, which
    the rotation reads as no state.
  - The device asks for the 15 ms interval about a second after connecting, and
    a Mac applies it within another (hardware, 2026-10-12). One Mac took up to
    29.8 s to hear a device in range (82 scans, 2026-12-24), so a run listens 30
    s for a second one, and only `device` in the config or `--device` makes the
    choice sure.
  - Nothing it logs names a GIF or the sprite, nor the GIF's number, which
    names the subject, nor the name's length, which a rare one does against the
    public list of names, nor the rotation's count, which for an open range
    over a public collection gives its first number, the pick of a run without a
    state. Of the name it logs the alphabet, which still says whether the
    katakana name fit (with a complete CSV, `ASCII` is a name of six katakana or
    more). That, whether the GIF has a back view (the `no back view` line, the
    `pack:` line's animations) and the pack's size it logs can point to the GIF
    (`Log.swift`), and so can the `colours` line on stdout, which
    `sprite_colours.py` gives anyone who runs it over the same public
    collection: every line it logs or prints falls under Privacy's first item.
  - **The test rule: a test never runs `daily` without `--dry-run`, nor
    `send`.** Any build on this Mac, a bare `swift build` in a scratch copy too,
    reaches the real Prospector Dongle over BLE (TCC attributes it to the
    terminal or editor that started it), and the sprite room keeps no copy of
    what it overwrites (2026-11-05, canon e-ehzy: a review's scripts overwrote
    it four times, one assuming its runs stopped before the send, one with a
    stub patch that failed without stopping the script). For the path past
    `--dry-run`, work in a copy and check that the stub took: replace `Sender`,
    or replace `import CoreBluetooth` in `Sender.swift` with a module that has
    the same types, which runs everything from the scan to END without a device
    (#141; `otool -L` then shows no CoreBluetooth). `report` only reads, and
    `list` only listens.
- The name is ZMK's module rule `zmk-<type>-<description>` (ZMK docs, Module
  Creation) with type `vfx`, visual effects: `zephyr/module.yml`'s name, the
  repository and a consumer's west project and path are all `zmk-vfx-beacon`,
  never the old `zmk-beacon` (canon t-g1p7, 2026-11-09; a rename moves all
  four together, canon's `build-zmk.sh --module` matches the module.yml name
  against its west project). The sprite sender's bundle id is
  `com.zmk-vfx-beacon.sprite-sender`.
- Tasks: on the board of
  [projects](https://github.com/akira-toriyama/projects) (`.furrow/`). A bare
  `t-xxxx` or `e-xxxx` here is a task or an epic of canon's board or of that one.

## Build

- `./scripts/build.sh [shield | board:shield] [--logging] [--reset]
  [--sprite <gif> [--sprite-name <text>] | --sprite-conf <file>]
  [--kconfig CONFIG_X=V]... [--tag <name>] [--update]`, or `--clean` alone
  (its header has every flag). Docker, images
  `firmware/<shield>[-sprite][-logging][-kconfig][_RESET][-<tag>].uf2`, then a
  summary (sha256 prefix, FLASH, RAM, revisions). `--update` moves zmk@main.
  With no target it builds every build.yaml image, `prospector.uf2`,
  `corne_left.uf2` and `reviung41.uf2` (`--kconfig`, `--tag` and `--update`
  keep them all). `--logging`, `--reset`, `--sprite` and `--sprite-conf` build
  the `prospector` shield only: without a target the run takes build.yaml's
  `prospector`, and a named other target stops it with exit 2. On the nice!nano
  `CONFIG_ZMK_USB_LOGGING`'s select of `USB_CDC_ACM` would abort Kconfig for
  want of a CDC ACM node (read, not built), and the sprite and its room are the
  status screen's, which only the `prospector` shield turns on.
- The workspace is `$ZMK_WS` (default `~/.cache/zmk-vfx-beacon`), an absolute
  path outside the repository. **One run at a time**: a second one on the same
  workspace exits 1 (`$ZMK_WS/.lock`), so a parallel session gives its own
  `ZMK_WS`. The module is built from a copy without the names that `.gitignore`
  holds.
- The west topdir is never the module root: `$RUNNER_TEMP/ws` in CI, `$ZMK_WS/ws`
  locally, the repository passed as `-DZMK_EXTRA_MODULES` (as ZMK's
  `build-user-config.yml` does). Never `west init` inside the repository.
- Kconfig merge order, later wins (build logs here and in canon, 2026-09-29;
  the two shared conf files 2026-12-23): board defconfig
  (`xiao_ble_zmk_defconfig`) → ZMK `app/prj.conf` → the shield's
  `prospector.conf` → the consumer's `config/prospector.conf` → its
  `config/xiao_ble.conf` → its `config/default.conf` → the `EXTRA_CONF_FILE`
  fragments (build.sh: sprite, logging, reset, `--kconfig`) → `-DCONFIG_*`.
  Shield facts go in the shield conf and the LVGL pool in the shield's
  `Kconfig.defconfig`; the receiver's link (buffers, MTU, interval) has its
  defaults in the module's `Kconfig`, under `if BEACON_SPRITE_RECEIVE`.
  canon-only lines (e.g. `CONFIG_ZMK_RGB_UNDERGLOW=n`, forced on by the Cyboard
  module) stay in canon.
- ZMK tracks `main`, never a tag: the module needs its Zephyr 4.1 and LVGL 9,
  and canon's Cyboard board needs zmk@main too. The weekly run of `build.yml`
  warns of a break only while this repository is active: GitHub stops a public
  repository's schedules after 60 days without activity (`gh workflow enable
  build.yml` starts them again), and canon's weekly build runs at the same hour.
- Sizes (local Docker builds of every build.yaml target, unpatched ZMK main
  603bc3c7, 2026-12-24): `prospector.uf2` FLASH 284,748 B of the 356 KB code
  partition (the sprite room cut from it), RAM 177,416 B of 256 KB;
  `corne_left.uf2` FLASH 268,100 B of 792 KB, RAM 65,320 B; `reviung41.uf2`
  FLASH 220,748 B of 792 KB, RAM 54,076 B.
  - Without the receiver `prospector` takes FLASH 204,236 B and RAM 137,884 B
    (ZMK 4dd95d78, 2026-12-23). The receiver's cost that
    `CONFIG_BEACON_SPRITE_RECEIVE`'s help gives, about 80 KB of flash and 40 KB
    of RAM, agrees.
  - An embedded pack has what the code leaves: about 80 KB with the receiver,
    about 150 KB without, and about 540 KB when the consumer's overlay also
    gives the room back to the code partition (Invariants, the sprite room). A
    sprite build adds the pack's bytes to FLASH.
  - LVGL has one draw buffer: a second one (`LV_Z_DOUBLE_VDB`) takes 40,320 B
    of RAM.
  - `CONFIG_FPU_SHARING` is a guard, not a known need: in `zmk.elf` the VFP
    instructions were only on libc's `%f` and `%e` paths (`llvm-objdump`,
    2026-09-26).
- `build.yml` builds on a pull request, by hand and weekly, never on a push. Its
  jobs:
  - `build`: every build.yaml target through the local reusable `zmk-build.yml`
    (it says why not ZMK's). A ruleset requires
    `build / Build (xiao_ble/nrf52840/zmk, prospector)`; the check builds' jobs
    are `build / Build (nice_nano/nrf52840/zmk, corne_left)` and
    `build / Build (nice_nano/nrf52840/zmk, reviung41)`, required only once the
    ruleset names them (the ruleset edit is the user's; neither is named,
    2026-12-27).
  - `sprite`: `Build (xiao_ble/nrf52840/zmk, prospector, made-up sprite)`, the
    Actions route's settings with a GIF and a name that the job makes up. It
    uploads nothing and is not required.
  - `consumer`: `Build (akira-toriyama/canon, imprint_dongle)`, canon main's
    Imprint Dongle with this checkout as the module, not in the weekly run. Not
    required: a change that canon has to follow keeps it red until canon's main
    does.
- `scripts/build-scope.sh` decides whether a pull request builds. Only a pull
  request to main whose every changed file is on the list in its `unread()`
  answers `build=false`; every build job then still runs and passes with its
  build steps skipped, so the required check reports. Everything else builds
  (the script's header). zmk-build.yml's matrix job asks it, and build.yml's
  `sprite` and `consumer` jobs ask it again, since waiting for the matrix job's
  answer would delay every build job. **A new file that a build job reads goes
  into the first group of `unread()`; a new entry in the list takes the list's
  measurement** (the script's header).
  `tests/build-scope.test.sh` is the rule's table, which `build-scope-test.yml`
  runs.
  - Measured on 2026-12-24: 81 of 146 tracked files were on the list, and with
    them deleted the four images kept their sha256
    ([run](https://github.com/akira-toriyama/zmk-vfx-beacon/actions/runs/51545083644)).
    A job took 83 to 100 s when it built and 22 to 33 s when it skipped.
  - Why not the workflow's `paths` or the job's `if`: with `paths` a required
    check stays pending, and a job's `if` is evaluated before its matrix, so the
    check names never appear. Why pull requests to main alone: a pull request
    whose base moves to main later does not run again and would keep the green
    check of a change that nothing built (canon#370).
- In a pull request the jobs of `build` also build the base branch's image and
  compare the two (`scripts/image_diff.py`), in the job summary and the log:
  byte-identical, or the change in FLASH and RAM. Do not build twice on this
  Mac to show that a comment or a refactoring leaves the image as it was. The
  API does not give a summary: `gh run view <run> --log | grep '\*\*'`.
- `scripts/zmk-west.sh build` fails a build when a `CONFIG_` line of
  `config/<shield>.conf` or of a fragment did not take in its `.config`, and in a
  build without fragments also when a line of the shield's conf or a default of
  its `Kconfig.defconfig` did not. Zephyr only warns about a value that does not
  take, so a broadcaster whose dependency stopped being met would leave the
  check green and checking nothing (canon t-4hw7, 2026-11-08). CI, build.sh and
  `prospector-sprite.yml` all build through it.
- `release.yml` keeps a rolling draft release of `prospector.uf2`, tagged when
  published by hand. It builds every build.yaml target on every push to main,
  which no other workflow does (`ble-sim.yml` builds its simulation there); the
  first leg on main saves main's west cache.
  - Its Collect step is an allowlist that lets `corne_left.uf2` and
    `reviung41.uf2` be built and never attached; a fourth build.yaml target
    fails it until named there.
  - The version job detaches the draft's older `prospector.uf2` as soon as the
    notes are rewritten, so the draft never has an image older than its notes.
    The draft job runs after a partial build (`!cancelled()`, with a version
    job that succeeded), and a missing `prospector.uf2` stops it (the `cp`
    under `set -e`); the draft then has no image until the next push that
    builds.
  - Its `concurrency` keeps one run and one waiting run, so a push between two
    others may never be built.
  - **Publish the draft after a change of `BEACON_PAYLOAD_VERSION`** (the user's
    step): until then the latest release has an image that does not hear a
    keyboard built from main.
- The other checks, none of them required. `harness.yml` runs
  `scripts/harness/run.sh` and `ble-sim.yml` the radio simulation (Debugging),
  each on changes to the files it reads. `history.yml` runs on every pull
  request. `tools-test.yml` runs `tools/`' tests (Python on Ubuntu and
  `/usr/bin/python3` on macOS, then the sprite sender's `swift build` and `swift
  test`). Every job of this repository's own has a `timeout-minutes`.
- The consumer's shape under ZMK's own CI is
  [zmk-config-lantern-check](https://github.com/akira-toriyama/zmk-config-lantern-check),
  zmk-vfx-lantern's check repository, a fork of ZMK's `unified-zmk-config-template`
  (zmk-vfx-lantern's CLAUDE.md says why a fork), which carries this module too
  (canon t-4hw7, 2026-11-08): README's manifest with both modules pinned by
  commit, the Corne on the nice!nano, and the template's `build.yml` pointed at
  `build-user-config.yml@main`. The left half is the central, with
  `CONFIG_BEACON_STATUS_BROADCAST=y`,
  `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y` and
  `CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD=y` on the CDC ACM port that its overlay
  adds for zmk-vfx-lantern. Its pins are zmk-vfx-beacon d410c98 and
  zmk-vfx-lantern c1d65a2 (2026-12-24).
  - The run of its commit 6ae1064
    (https://github.com/akira-toriyama/zmk-config-lantern-check/actions/runs/51534915000,
    green in about five minutes, nothing patched): corne_left's Kconfig step
    also lists `CONFIG_BT_EXT_ADV_MAX_ADV_SET=2`, `CONFIG_BT_CTLR_ADV_SET=2`,
    `CONFIG_SERIAL=y` and `CONFIG_USB_CDC_ACM=y`, from the module's defaults and
    selects alone. GitHub deletes a run's log after its retention time; the
    pinned commit stays. corne_right, a peripheral, has no broadcaster line. So
    the nice!nano central half takes the 1200 baud entry once it has a port
    (built, not tried on hardware).
  - Its pin moves with a new payload version (What this repository is) and when
    README's least changes the lines it has for a split central, never on each
    merge here: its build is the proof that the recipe builds, not a gate.
- README's zmk#3522 caveat says that the fix zmk#3556 is open (true on
  2026-12-24). When it merges, the caveat goes from README (Then, as you want
  them: the halves' batteries, and The one consumer's clause on canon's
  patches), the `BEACON_STATUS_BROADCAST` help, the header of
  `src/status_broadcaster.c` and the item on `CONFIG_BT_EXT_ADV_MAX_ADV_SET` in
  Invariants, and from zmk-vfx-lantern's README, and canon's patch with it
  (canon's `patches/zmk/README.md`).
- `prospector-sprite.yml` is a reusable for other people's runs (README "A
  sprite image from GitHub Actions"): it checks this repository out at
  `job.workflow_repository` / `job.workflow_sha` (waived in
  `.github/actionlint.yaml`), builds the shield from this `config/west.yml` with
  `.github/prospector-sprite.conf` as its `prospector.conf` (no receiver, the
  screen always on) and, when the caller gives `extra_overlay`, a
  `prospector.overlay`, and embeds the GIF that `sprite_fetch.py` fetched.
  **Never call it from this repository's CI**: its artifact holds a picture, and
  this repository's runs are public. The `sprite` job of `build.yml` covers its
  settings. Its first live run: canon t-hkc6 (2026-11-08).
- The template repository `akira-toriyama/prospector-sprite-template` calls it
  by full SHA, d410c98 since 2026-12-24. A live run at that pin was green in
  about three and a half minutes (2026-12-24, canon t-fw96; its image was not
  flashed). The hub's fleet-sync excludes that repository. **What the
  template's README names here changes together with it**: the sections The
  least (steps 2 and 4), The serial port and The sprite; the messages
  `sprite_fetch:`, `did not take the value` and `static assertion failed`; the
  screen for another payload version (a grey `HP` and `--/100`); and which
  device sends the advertisement (the keyboard's central).

## Debugging and device operations

The device tools are canon's `scripts/` (their headers document every flag) and,
for the Prospector Dongle's port and screen alone,
[tools/beacon_port.py](tools/beacon_port.py). A dongle's serial port is silent
unless it runs a `--logging` image.

| Goal | Command | Healthy result |
| --- | --- | --- |
| Prospector image from this tree | `./scripts/build.sh --logging` (the `prospector` shield alone: `--logging`, `--reset` and `--sprite` never take corne_left or reviung41) | `images:` line with FLASH/RAM, `revisions: ... zmk-vfx-beacon <describe>` |
| The broadcaster's check build from this tree: a stock split central, unpatched ZMK main, never flashed | `./scripts/build.sh corne_left` | `firmware/corne_left.uf2`; `build/corne_left/zephyr/.config` has what the conf's lines bring with them: `CONFIG_BEACON_OWN_BATTERY_LEFT=y`, `CONFIG_BT_EXT_ADV=y`, `CONFIG_BT_EXT_ADV_MAX_ADV_SET=2`, `CONFIG_BT_CTLR_ADV_SET=2`, `CONFIG_ZMK_BATTERY_REPORTING=y`, `CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=1` (the build checks the lines themselves); `status_broadcaster.c.obj` linked, first in `.event_subscription` of its zmk.map, which lists `zmk_event_sub_beacon_broadcasterzmk_battery_state_changed` among its four; no warning beyond `Deprecated symbol KSCAN is enabled` (below; 2026-11-08, the own battery 2026-11-09) |
| The broadcaster's check build on a keyboard that is not a split: unpatched ZMK main, never flashed | `./scripts/build.sh reviung41` | `firmware/reviung41.uf2`; `build/reviung41/zephyr/.config` has `# CONFIG_ZMK_SPLIT is not set`, `CONFIG_BEACON_OWN_BATTERY_LEFT=y`, `CONFIG_BT_EXT_ADV=y`, `CONFIG_BT_EXT_ADV_MAX_ADV_SET=2`, `CONFIG_BT_CTLR_ADV_SET=2`, `CONFIG_ZMK_BATTERY_REPORTING=y`; `status_broadcaster.c.obj` first in `.event_subscription`, with the same four subscriptions; no warning beyond KSCAN's (2026-11-09) |
| Both dongles' images against canon's exact tree (ZMK main at canon's cached commit, its patches, two peripherals): the broadcaster as it runs on hardware, and the only build of `BEACON_OWN_BATTERY_NONE`, a dongle's default. CI's `consumer` job builds the Imprint Dongle's; by hand only for a `--logging` image or one to flash | canon: `./scripts/build-zmk.sh prospector imprint_dongle --module <this checkout> --logging` | `revisions:` has `zmk-vfx-beacon <dir> @ <describe> (--module)`; the images carry `-beacon` |
| The device's plain C on this Mac, sanitizers on: the key state, the payload's filter, the sprite's clock, the pack reader against `sprite_pack.py`, the screen | `./scripts/harness/run.sh [name]...` (the directories of `scripts/harness/`) | exit 0 |
| The status screen after a change of its look | `./scripts/harness/run.sh screen` | the drawing equals `docs/screen.svg`; else it fails and says where |
| The advertisement on a simulated radio: a split central, its peripheral, two hosts and the observer | CI's `ble-sim.yml`; `scripts/ble-sim/run.sh <west workspace>` in its container (its header has the setup and how to take a new snapshot) | the output equals `scripts/ble-sim/test/snapshot.log` |
| Flash either dongle, no double-tap | canon: `./scripts/flash-dongle.sh <image.uf2>` (any directory; named `<device>.uf2` or `<device>-*.uf2`; `--reset` for a `*_RESET*` image; `--dry-run` checks only) | last line `DONE <device> ... sha256=<the build summary's 12 hex>`, exit 0 |
| Empty the sprite room | `./scripts/build.sh --reset`, flash it, let it boot once, flash the usual image again | `sprite room: N pages erased at boot in N ms` on a logging image; the port is back about 11 s after the flash (2026-12-24) |
| Find the dongles | canon: `python3 scripts/dongle.py list`; the Prospector Dongle's port alone: `python3 tools/beacon_port.py port` | each dongle with its `/dev/cu.*` port and `port free` |
| Which image a device runs | canon: `python3 scripts/dongle.py check` | `current` for each device on USB |
| Read the logs | canon: `python3 scripts/dongle.py log prospector imprint_dongle --seconds 130 [--grep RE] [--out FILE]` | the lines below, each after a timestamp and the device |
| See the Prospector's screen | canon: `python3 scripts/dongle.py shot --out <scratch>/shot.png`, or `python3 tools/beacon_port.py shot --out <scratch>/shot.png`, then Read the PNG | stdout the PNG's path, stderr `280x240 in N bands, CRC-32 ok` |

- **A flash that ends with `no bootloader volume` or `went away before the copy`:
  stop, and follow canon's rule** (its CLAUDE.md, Debugging; the header of
  `flash-dongle.sh`). The script writes a latch,
  `~/.cache/zmk-canon/flash-dongle.latch`, and refuses the Imprint Dongle and
  the halves until a run ends in `DONE` or the Mac reboots. Never remove the
  latch by hand. It never refuses the Prospector Dongle, which is no keyboard.
- `dongle.py log` uses 115200 only, follows a dongle through a reboot (started
  before a flash, it catches the boot log) and drops key-event lines unless `--raw`.
  Both `shot` commands set 2400, then 115200 (the dump:
  [src/screen_dump.c](src/screen_dump.c)), and refuse a path in any git work
  tree: a picture shows the sprite playing, the sprite room's included.
  `dongle.py shot` also refuses a port another process holds (stop the log
  reader); `beacon_port.py` does not look, and its dump then fails its checks.
- `docs/screen.svg` is the screen without a sprite, drawn from the numbers in
  `src/hp_bar.h`, `src/hp_bar.c` and `src/prospector_screen.c`: change the
  drawing with them. When the shield's LVGL settings or the panel's size change,
  change the harness's copies too (`scripts/harness/screen/autoconf.h`,
  `scripts/harness/screen/zephyr/devicetree.h`).
- `--logging` keeps the boot log in a 4 KiB CDC ring until the port opens (70 s
  after boot it still held the whole boot log; ZMK's 1 KiB cut it, hardware
  2026-09-29). A late opener gets the oldest 4 KiB first: check the uptime stamps.
- Per build directory (`$ZMK_WS/ws/build/<image name>/`; canon:
  `~/.cache/zmk-canon/cfgrepo/build/<image name>/`; a sprite build's holds the
  sprite: Privacy says what never to print from it): `build.log` (west's output,
  FLASH/RAM at its end), `zephyr/.config`, `zephyr/zephyr.dts`, `zephyr/zmk.map`
  (what was linked, in which order), `zephyr/zmk.elf`.
- Harmless warnings: `Deprecated symbol KSCAN is enabled` in every build, and in
  the `prospector`'s also `The choice symbol SETTINGS_NVS ... no symbol ended up
  as the choice selection` (the board defconfig selects it, settings are off
  there; a shield `=n` does not silence it; corne_left has settings on and no
  such line, 2026-11-08).

The log lines of the status, with their healthy values, are the table in README,
The serial port. What README does not say:

- The minute lines start a minute after boot. `CONFIG_BEACON_LOG_LEVEL_WRN=y`
  takes them and every other INFO line out of the image.
- Observer: 264-280 payloads a minute with the passive scan (hardware
  2026-09-29; 239-269 with the active scan before it), 285 on 2026-11-16 and
  272-282 on 2026-12-24, 300 at most (one per `BEACON_PAYLOAD_INTERVAL_MS`). `0`
  is a keyboard out of range or off, or the two ends' builds that differ in the
  payload's version or in `CONFIG_BEACON_CHANNEL`: compare the two `.config`. A
  restart counts only between payloads at most `KEYS_GAP_MS` (1 s) apart, more
  than `KEYS_DELTA_MAX` presses apart: a quick reboot or a second keyboard on
  the channel. After a longer gap (a transfer's scan pause, a reflash) the
  counter only starts from a new reference, and the presses of the gap are not
  counted. The jump of 182 from a reflashed Imprint Dongle (2026-09-29) is from
  before that rule.
- Broadcaster: an update is a payload that changed, so 0 a minute is healthy at
  rest. Its keystrokes and the observer's grow alike, except while the observer's
  scan is paused. Modifiers confirmed counts the holds that reached the payload
  (a thumb's tap is not one). `zmk: Advertising failed to start` comes once each
  time a host that is not the selected profile's connects; `restart_zmk_adv()`
  then has ZMK advertise again (the header of
  [src/status_broadcaster.c](src/status_broadcaster.c)), and it can go when ZMK
  updates its advertising outside `connected()`. The first try was enough at
  every connection simulated (2026-12-23).
- Screen: `stale` (grey) after 60 s. To watch the screen turn off and on without
  waiting five minutes, build with
  `./scripts/build.sh prospector --kconfig CONFIG_BEACON_SCREEN_OFF_AFTER_S=20`
  (off at 00:00:21.0, after a second of fade, and on at the next press, log and
  eye, hardware 2026-10-04; seen again 2026-12-24).

The lines about the sprite, its transfer and the start:

- Sprite, every 60 s while a pack plays: `sprite N decoded (N us avg, N us max),
  N presses for N key steps and N frames dropped, N invalidated, N renders of N
  ms in 60 s, speed 75%, side N after N switches, lvgl pool N allocated, N max,
  of N`.
  - Decoded counts pictures inflated (a frame whose picture is on the canvas
    decodes nothing). Side 1 is the back view (a modifier held on the keyboard),
    switches the side changes in the minute. Presses × 8 = key steps + frames
    dropped, up to the queue carried across the minute's edge. Renders is what
    the panel showed (LVGL merges invalidations).
  - A render took 27-51 ms and inflating a picture 0.4-0.6 ms per 1,000 pixels
    (hardware 2026-10-06).
  - The pool peaked 3,824 B above the sprite's block, 3,852 B after three
    `shot`s (2026-12-24; 4.9 KB on 2026-09-27 and 2026-10-06). At 5 HP and less
    LVGL draws the bar through a layer, at most 0.9 KB more (measured on a
    64-bit host, not on hardware). Both stay under the 8 KiB reserve.
  - While the screen is dark the tempo and the key presses decode nothing. A
    switch to the other side and a received pack still decode.
- Receiver, per transfer: `connected`, `scan paused (0)`, `parameters: interval
  12 latency 0 timeout 400` (about a second later: the central took 15 ms),
  `begin: N bytes expected, N pages erased in N ms (0)` (about 220 ms a page),
  `end: N of N bytes, flash N ms (0), result 1`, `disconnected: reason 0x13, N of
  N bytes`, `scanning`, `advertising, connectable, every 1022 ms`. The sprite's
  `sprite WxH ...` and `sprite as ...` lines come before `end`.
  - `result`: 1 shown, 2 short, 3 not a pack, 4 not shown (refused by the player,
    or the display queue did not start the show in time), 5 flash error, 6
    disconnected.
  - The data moves at 24 kB/s, and a pack takes about a tenth of a second a KB in
    all (hardware 2026-10-12).
  - Refusals and failures: `begin refused: 8 erases in 24 hours`; `flash error N
    after N bytes, the transfer ends`; `the central stayed too long,
    disconnecting it (0)`, then `disconnected: reason 0x16`; `the display work
    queue refused the item (N)`, a BEGIN before the display started; `the
    display work queue did not answer in 1000 ms`.
- Once: `scanning`, `advertising, connectable, every 1022 ms`, `sprite room: a
  whole pack` or `no pack`, `sprite WxH, N bpp, N colours, N pictures, N frames,
  side N of N, N bytes of the lvgl pool for canvas and dictionary` and `sprite as
  WxH (N.NNx) from a N byte pack` (also after each received pack; `sprite: none`
  when nothing plays), `<uart>: 1200 baud touch, rebooting into the bootloader`,
  `screen dump: N bands, N bytes in N ms` (after each `shot`).
  - `sprite: pack refused, <why> (N bytes readable)`: a pack that did not open.
    `sprite: pack dropped, <why>`: one whose picture broke while it played; its
    transfer keeps `result` 1, and the room's pack, whole by its CRC-32, plays up
    to that picture again at every boot. The embedded pack follows either, or
    none.

## Invariants

### The serial port and the bootloader

- **Never set a dongle's serial port to 1200 baud unless you mean to flash it.**
  Any program that sets the rate (a serial monitor, `stty`) reboots the
  Prospector Dongle, and canon's Imprint Dongle and halves, into the UF2
  bootloader ([src/bootloader_on_1200_baud.c](src/bootloader_on_1200_baud.c):
  why a warm reboot after `bootmode_set()`); 2400 starts a screen dump, through
  the one rate callback per device that the class driver keeps and that file
  owns. The option depends on nothing and selects `SERIAL`, `USB_CDC_ACM` and
  `RETENTION_BOOT_MODE`, so a build without a CDC ACM port or without the
  board's retention stops at Kconfig instead of leaving the entry out.
- **Never have both dongles in the bootloader at once, nor enter it while
  canon's `flash-watch.sh` / `flash-reset.sh` run.** Those two take the first
  volume whose `INFO_UF2.TXT` names XIAO, which either dongle's bootloader is,
  for the Imprint Dongle's, and copy `imprint_dongle.uf2` or
  `imprint_dongle_RESET.uf2` onto it. The settings reset of
  `flash-reset.sh` is not the Prospector Dongle's: only this repository's
  `--reset` image empties the sprite room.
- Keep `CONFIG_USB_DEVICE_PRODUCT="Prospector Dongle"` (shield conf).
  `tools/beacon_port.py` finds the device by it (`PRODUCT`), and so do canon's
  `dongle.py` and `flash-dongle.sh` on an image without canon's firmware stamp,
  this repository's own builds included (VID/PID are ZMK's defaults, the Imprint
  Dongle's too; a `/dev/cu.usbmodem*` name follows the USB location). Change
  `PRODUCT` and canon's `DEVICES` table (`scripts/usb_devices.py`) with it.
- Keep exactly one CDC ACM port: each okay `zephyr,cdc-acm-uart` node adds a USB
  serial function; the host tools open a device's first port, and two ports
  broke canon's earlier flash script (canon #219, hardware 2026-09-26). The
  shield uses the board's node ([prospector.overlay](boards/shields/prospector/prospector.overlay)).
  ZMK's `zmk-usb-logging` snippet adds a second port and moves the log there
  (read from the sources, not built).
- The screen dump has a format of its own with a version, and the header of
  [src/screen_dump.c](src/screen_dump.c) defines it. A change of the format
  raises `DUMP_VERSION` there and changes `DUMP_VERSION`, `BYTE_ORDERS` and
  `ERRORS` of `tools/beacon_port.py` in the same commit; canon's `dongle.py
  shot`, the other reader, changes with canon's pin bump.
- The dump needs its CDC ACM port to itself. The file asserts that no serial
  shell, mcumgr, console input, Bluetooth monitor or minimal logging is on it.
  Another Zephyr feature that uses a UART gets an assert there too.
- Name the USB queue you mean; there are two. `USB_WORK_Q` (thread usbworkq) is
  the USB stack's: the CDC ACM driver's sending and the UART callbacks. The nRF
  USBD driver's (thread usbd_workq) runs the rate callback.

### The payload and the broadcaster

- **The payload is this module's own layout, version 3: 10 bytes under the
  magic `VB`, every byte with a writer and a reader**
  ([src/status_payload.h](src/status_payload.h); version 2, canon t-xe2q,
  2026-11-16; version 3 adds the channel, 2026-12-24). Change a byte's place or
  meaning, or the length, only with a new version byte, both ends and the byte
  order of `scripts/harness/status-payload/harness.c` in one commit. The observer
  takes its own version at its own length on its own channel and shows no data
  for any other, instead of wrong numbers. The three pins then move in one
  sitting (What this repository is), and the draft release is published (Build).
  Add a field only with its reader in the same commit: a byte nothing reads
  cannot be checked on hardware.
  - The channel (`CONFIG_BEACON_CHANNEL`, 0 to 255, 0 by default) keeps two
    keyboards in range apart. Never give 0 the meaning "every channel", as
    t-ogura/prospector-zmk-module does: two keyboards on the default would mix
    (the decision of 2026-12-23).
  - Up to t-xe2q the layout was t-ogura/prospector-zmk-module v2.2.3's 26 bytes
    under its magic `AB CD` and version byte `0x22`, of which this module wrote
    the batteries, the active layer's index and the first four bytes of its name,
    the key press counter (in that layout's `wpm_value`) and the modifiers, and
    read all but the layer; the keystrokes, the modifiers and the central's own
    battery had each taken a byte over without a new version.
  - Never that magic again: the scanner of t-ogura/prospector-zmk-module takes
    any manufacturer data of 26 bytes or more under `FF FF AB CD` as its own
    layout and checks no version, which it only shows (its
    `src/status_scanner.c` and `src/scanner_core.c`, v2.2.3, read 2026-11-16;
    its channel filter, off by default, aside), so another layout under it
    shows as wrong values on a stranger's Prospector in range.
  - Left out on purpose: the active layer and its name (no screen of this
    module shows a layer; canon's keymap kept its `display-name`s within four
    characters for a field nothing read), and a charging state (ZMK
    4dd95d78 raises a peripheral's battery level on the central and nothing
    of its power source; the central knows only its own `zmk_usb_is_powered()`).
  - The advertisement's AD is the manufacturer data alone. Up to t-xe2q it
    led with Flags `0x06` (general discoverable, no BR/EDR), as
    t-ogura/prospector-zmk-module sent; a non-connectable broadcaster needs none
    (Core Specification Supplement, Part A, 1.3).
- Before a merge that changes the broadcaster, the payload or their Kconfig,
  canon's `imprint_dongle` has to build against it. The check builds compile
  `src/status_broadcaster.c` on a stock central and on a stock keyboard that is
  not a split, and both put the central's own battery in the left byte; canon's
  dongle has canon's patches, two peripherals and `BEACON_OWN_BATTERY_NONE`. CI's
  `consumer` job builds it on every pull request that can change an image. Build
  it by hand (the table in Debugging) for a `--logging` image or one to flash.
- `CONFIG_BT_EXT_ADV_MAX_ADV_SET` is 2 by the module's default, one set for ZMK's
  advertising and one for the broadcaster's; a consumer that sets less stops at
  a `BUILD_ASSERT`. Without
  `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING` nothing fails and the
  peripherals' battery bytes stay 0 (the byte `BEACON_OWN_BATTERY` names still
  carries the central's own level), on purpose (the file's header: the key
  presses and the modifiers work without it, and a central that takes Bluetooth
  hosts may leave it off for zmk#3522), where zmk-vfx-lantern asserts it.
- Keep the broadcaster's listener ahead of ZMK's: it counts a press before a
  hold-tap or a combo captures it because ZMK calls listeners in link order and
  the module's objects link first (re-raised presses:
  [src/status_broadcaster.c](src/status_broadcaster.c)). After a ZMK bump check
  two things:
  - In a broadcaster's build directory (canon's `imprint_dongle`, or
    `corne_left` and `reviung41` here), `grep -A1 '^ \.event_subscription$'
    zephyr/zmk.map | grep -o '([a-z_]*\.c\.obj)' | head -1` prints
    `(status_broadcaster.c.obj)` (2026-09-29; corne_left 2026-11-08; reviung41
    2026-11-09).
  - `app/src/physical_layouts.c` and `app/src/split/central.c` stamp a press with
    `k_uptime_get()` as they raise it, on the system work queue (read at
    4dd95d78, 2026-12-23): the broadcaster takes a press older than the newest
    one counted for one raised again (`key_state_press()`, src/key_state.c).
- Keep `MOD_CONFIRM_MS` (src/key_state.c, 200) no shorter than the tapping term
  of canon's thumb keys. They are ZMK's `&mt` with its default 200 ms and
  `hold-while-undecided` (canon's `config/imprint.keymap` and
  `config/behavior_macros.h`), which presses the modifier at key down. With a
  shorter time, a thumb's tap that lasts longer than it would reach the payload
  and turn the sprite.
- **The battery bytes: the central's own level in the byte
  `BEACON_OWN_BATTERY` names, its peripherals in the others in slot order**
  (canon t-r9dt, 2026-11-09; up to then slot 0 and slot 1, never the
  central's own). The choice's NONE default for a split central with more
  than one peripheral keeps canon's Imprint Dongle (two) as it was: its
  `.config` has `CONFIG_BEACON_OWN_BATTERY_NONE=y` and the subscription to
  ZMK's own battery event is not built (canon `--module` build, 2026-11-09).
  ZMK defines both battery events only with
  `CONFIG_ZMK_BATTERY_REPORTING`, hence the broadcaster's `#if`: without it the
  broadcaster failed to link (`undefined reference to
  zmk_event_zmk_peripheral_battery_state_changed`, corne_left, 891cf17,
  2026-11-09), and the Reviung41 builds without it, with the key and
  modifier subscriptions alone.

### Kconfig and the shield

- **Gate a screen source or option on `BEACON_SCREEN`**, never on
  `SHIELD_PROSPECTOR` (up to canon t-r9dt, 2026-11-09, the shield symbol gated
  the sources and three options) nor on ZMK's `ZMK_DISPLAY_STATUS_SCREEN_CUSTOM`
  alone: a keyboard that pins this module for the broadcaster may run another
  module's custom status screen (a nice!view's), where a gate on ZMK's choice
  would link a second `zmk_display_status_screen()` (read from the code). It
  selects `BT_OBSERVER`, the label, the bar and unscii 16.
- The shield's `Kconfig.defconfig` gives a default to a symbol of Zephyr, LVGL
  or the module by `configdefault`, never `config`: a second definition ORs its
  `if SHIELD_PROSPECTOR` into the option's dependencies, which then never fail
  on the prospector (the review of canon t-r9dt found it). A choice is the
  exception. So a display-off prospector (`--kconfig CONFIG_ZMK_DISPLAY=n`)
  builds with the screen, the dump, the receiver, the observer role, LVGL and
  the display's drivers all off (FLASH 86,896 B, RAM 27,804 B, 2026-12-23).
- The backlight is the LED that the devicetree's chosen `beacon,backlight` names.
  `BEACON_BACKLIGHT`, set by that chosen, gates `src/backlight.c`, the brightness
  and the screen-off time; a display without the chosen builds the screen
  without them (built 2026-12-24; no other display has run it). Never take an
  LED by its number: the board has a `pwmleds` node too, the shield's merges into
  it, and up to #149 LED 0 was the board's inverted 50 Hz one, so that a
  brightness of 80 lit the panel 20 % of the time.
- Remove or rename a Kconfig symbol together with the canon change that stops
  setting it: Kconfig aborts on an assignment to an undefined symbol (canon's
  `config/prospector.conf` and `BEACON_SPRITE_FILL`, 2026-09-29).
- Keep `CONFIG_ZMK_BLE=n` (shield conf, asserted by
  [src/status_observer.c](src/status_observer.c)): it removes ZMK's `bt_enable()`
  callers and its connectable advertisement, and Zephyr runs one scan at a time,
  so on a split central the observer's or the one for the halves would hear
  nothing. The observer brings Bluetooth up and scans passively, and the sprite
  receiver advertises on its own ([src/ble_receiver.c](src/ble_receiver.c)).
  Never scan with a `BT_LE_SCAN_*` helper: they set `FILTER_DUPLICATE` and each
  address is reported once.

### The sprite receiver and the sprite room

- The receiver erases and writes flash only from its control callbacks, while
  the central waits for a response, and ignores a control write without one: a
  page written from the data callback, with more data arriving, hung the device
  (2026-10-05, twice, not diagnosed). An erase or a write that fails refuses
  that BEGIN or COMMIT with 0x0e and ends the transfer. The erase at boot
  (`CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START`) runs before Bluetooth comes up.
- Keep `SOC_FLASH_NRF_PARTIAL_ERASE` (the option selects it,
  [src/sprite_room.c](src/sprite_room.c) asserts it): a blocking erase takes
  about 86 ms a page, so one of more than about 46 pages outlasts the 4 s
  supervision timeout (2026-10-06); sliced, it takes about 0.22 s a page and the
  link holds. The defaults in `Kconfig` for the link's buffers and interval were
  measured on 2026-10-05 (canon t-fvqx): 251-byte PDUs, 10 buffers and 15 ms
  took data into RAM at about 75 kB/s, Zephyr's defaults at about 4 kB/s.
- **Keep the ration of 8 BEGINs in 24 hours** (`ERASES_A_DAY`, refused with 0x11;
  in RAM, a reboot clears it). Every BEGIN erases the room's first page, and
  without pairing anyone in range may send one, so the ration bounds that page's
  wear. Skipping the erase of a blank page is no substitute: four bytes and an
  END make it one to erase again. No pairing and an advertisement a second are
  the user's choice (canon t-ky5n: a toy, swapped once a day).
- Keep the two limits of a connection in their places: `LINK_IDLE_S` (30, up to
  an accepted BEGIN) above the sender's `connectSeconds` (20) and under the 60 s
  after which the screen greys (`STALE_AFTER_MS`), `LINK_TRANSFER_S` (150, BEGIN
  to END) above the sender's `transferSeconds` (120). `drop_link()` runs on the
  system work queue, as `disconnected()` does, so that the two never use
  `current` at once: do not move it to another queue.
- The scan stops while a central is connected: with it on, a new 30 ms link
  dropped at its start about once in 30 connections (hardware, 2026-10-06).
- The sprite room is `sprite_partition` in the shield overlay, 0x80000-0xdffff
  (384 KiB, above it the UF2 bootloader's staging), cut from `code_partition`,
  which ends at 0x80000 (356 KiB): the linker stops an image that would reach
  the room. An embedded pack has what the code leaves (Sizes, in Build: about
  80 KB with the receiver); if a ZMK bump overflows, a logging build can drop
  the embedded sprite before the room shrinks; every pack of the user's
  collection fits the room, the largest 319 KB, the floor for any shrink. The
  player reads the room in place, so the partition has to lie in the SoC's own
  flash (`src/sprite_room.c` asserts it) and BEGIN freezes the sprite before the
  erase ([src/sprite.c](src/sprite.c)); a refused BEGIN leaves it playing.
  `--reset` empties the room. A build without the receiver may give the room back
  to the code in its own overlay (README, Then, as you want them); an image that
  then reaches past 0x80000 overwrites the pack in the room.
- Change the receiver's protocol or report only with a new `REPORT_VERSION`
  ([src/ble_receiver.c](src/ble_receiver.c)) and the sender's `Report` and
  `Transfer` (tools/sprite-sender's `SpriteSenderCore`) in the same change:
  the sender rejects a report of another version. A new reason to refuse leaves
  the version as it is while the commands' and the report's bytes stay the same.

### The screen and the sprite

- Touch LVGL only on ZMK's display work queue (`LV_USE_OS=0`): the scan callback
  runs on the BT RX queue and only copies under a spinlock; the screen reads the
  state from an `lv_timer` ([src/prospector_screen.c](src/prospector_screen.c)).
  Display driver calls too: a flush is several SPI transfers, and the blanking
  command of [src/screen_off.c](src/screen_off.c) must not land between them.
- Keep `CONFIG_ZMK_DISPLAY_BLANK_ON_IDLE` off (ZMK's default for this panel):
  ZMK's activity returns to active only on the device's own key, sensor and
  pointing events, so a device without keys would blank 30 s after boot for
  good, and the stopped display tick would stop every `lv_timer` with it.
  [src/screen_off.c](src/screen_off.c) turns the screen off instead, on the
  keyboard's key presses; [src/prospector_screen.c](src/prospector_screen.c)
  asserts the option off.
- Keep `CONFIG_ZMK_DISPLAY_WORK_QUEUE_DEDICATED=y` (shield conf, asserted by
  `src/prospector_screen.c` and `src/screen_dump.c`). The screen has run only on
  that queue's 16 KiB stack, never on the system work queue's 3 KiB, where a
  dump would also stop the key scan.
- Opt every LVGL widget and font in: ZMK implies `LV_CONF_MINIMAL`, and a widget
  used without its `CONFIG_LV_USE_*` fails at link time, not in Kconfig
  (`BEACON_SCREEN` selects the HP bar's). The katakana font is the module's own
  (`src/font_pkmn.c`, built with `BEACON_HP_BAR_NAME_ROW`); its line is taller
  than unscii 16's, and `BEACON_HP_BAR_BOX_H` follows its header (hp_bar.h).
- **The user chose the screen's look on the panel: change it only on request.**
  - The layout: one of twelve drafts (canon t-er81). The name above the bar and
    centred, with space under it (canon t-rq9h, 2026-10-26; up to then it was
    under the bar), and a long name cut, accepted on 2026-09-28.
  - The katakana's strokes 1 px bolder than pkmn's dots (`BOLD_PX`): 2 px looked
    thin beside unscii 16 (#45).
  - The sprite's idle tempo (`SPRITE_CLOCK_SPEED_PCT`, 75 %,
    src/sprite_clock.h), `FRAMES_PER_PRESS` (8) and `KEY_GRACE_MS` (0.2 s, both
    src/sprite_clock.c): canon t-7c05, 2026-09-29, after 100 and 50 %, 1, 2 and 4
    frames, and 1 s.
  - The brightness, 20 (`CONFIG_BEACON_BACKLIGHT_BRIGHTNESS`, 2026-12-24): 80
    looked a little too bright.
- A pack's name is at most 15 bytes of UTF-8 in one of two alphabets, printable
  ASCII or `sprite_pack.KATAKANA_RANGES`, never both. `check_name` is the
  writer's rule (the converter runs in the build and in the sender), and canon's
  `sprite-name.py` and the sender's `SpriteName` must stay within it. No reader
  refuses a pack for its name: the device applies the rule again (`name_font()`,
  src/hp_bar.c) and leaves the row empty for any other name.
  - `KATAKANA_RANGES` has two copies: `BEACON_FONT_PKMN_RANGES` in
    `src/font_pkmn.h`, which `tools/pkmn_font.py` writes with the font, so run it
    again after a change of the ranges (U+0800 to U+FFFF alone, three bytes
    each), and `SpriteName.katakanaRanges`, which `tools/test_sprite_pack.py`
    compares.
  - The 15 bytes have four: `SPRITE_PACK_NAME_LEN` (src/sprite_pack.h),
    `NAME_BYTES` (tools/sprite_pack.py), `SpriteName.maxBytes` and
    `scripts/build.sh`'s check of `--sprite-name`.
  - Which name a GIF gets is `tools/name_dictionary.py`'s rule (canon t-rq9h, the
    user's: katakana when it can be shown, else the English name, whole, keyed
    by the GIF's number and folded first by its `fold_english`, the three rules
    of the user's former table of ASCII names, canon t-c03v); the sender and
    `sprite_fetch.py` only fall back to the number.
  - canon's `assets/sprite-name.py` imports `read_names`, `sprite_name` and
    `DictionaryError` from that file and `NAME_BYTES` from `sprite_pack.py`:
    renaming one breaks canon's sprite build.
- Change the sprite pack's format only with a new magic (`SPK1`,
  tools/sprite_pack.py and src/sprite_pack.h together): the player rejects a
  file it does not know instead of drawing it wrong. The docstring of
  `tools/sprite_pack.py` holds the layout and the rules by which a pack is
  opened. The device (`src/sprite_pack.c`, `src/inflate.c`), the tool's reader
  and the cases of `scripts/harness/sprite-pack/check.py`, which compares the
  two, follow it together. A rule that refuses only what the converter never
  writes needs no new magic.
- `src/inflate.c` is an altered version of zlib's puff, under `MIT AND Zlib`:
  keep puff's notice as it is.
- Keep the sprite the screen's first child and never render the screen through a
  layer (`opa_layered`, a transform, a blend mode, a bitmap mask): `blit()`
  writes into the display buffer and relies on the screen's fill having landed
  ([src/sprite.c](src/sprite.c)). It draws RGB565 alone, so a sprite build needs
  `LV_COLOR_DEPTH_16`, and `LV_Z_MEM_POOL_SYS_HEAP` for the pool's size (both
  asserted there).
- Size the LVGL pool in the shield's
  [Kconfig.defconfig](boards/shields/prospector/Kconfig.defconfig) (64 KiB with a
  sprite, the receiver included, 48 KiB without), never in a `.conf`: a conf
  line, the consumer's too, fixes one size for both. The player keeps two bytes
  a pixel at most (its canvas and dictionary). LVGL's gifdec, which played the
  GIF itself before the pack, needed a pool of 88 KiB and took a logging sprite
  build to 89.71 % of RAM (2026-10-04).
  [CMakeLists.txt](CMakeLists.txt) refuses an embedded GIF whose player would
  leave the pool less than 8 KiB (`BEACON_SPRITE_POOL_RESERVE`),
  [src/prospector_screen.c](src/prospector_screen.c) one larger than the box;
  a received pack beyond either is refused when opened, and the embedded
  sprite, or none, comes back.
- The panel's SPI runs at 32 MHz on SPIM3 with high drive on its pins (overlay),
  within the 62.5 MHz (16 ns) that the data sheet of its controller, the
  ST7789V2, allows (V1.0, page 44; the 15 MHz in the ST7789V's is another
  chip's). A render takes about 43 ms against 63 at 16 MHz (hardware
  2026-09-28). If the panel shows noise, README's The panel's clock lowers
  `mipi-max-frequency` to 16 or 8 MHz in a consumer's
  `config/prospector.overlay`, or in `extra_overlay` on the Actions route
  (neither tried).

### The hardware record

Hardware claims here and in task bodies carry a date; README carries none (it is
the consumer's). Repeat a check only when the first result failed or was
ambiguous. This record says what has worked since when, and where the numbers are.

- The Prospector Dongle is the beekeeb pre-soldered unit (no APDS9960, the touch
  panel unwired; Seeed XIAO nRF52840 Sense, Adafruit UF2 bootloader 0.6.1), the
  only unit the shield has run on. The shield's display and USB values are those
  that canon had on hardware with t-ogura/prospector-zmk-module v2.2.3 (canon's
  `config/prospector_scanner.conf` of 2026-09-26, a file it no longer has).
- The observer has shown the keyboard's battery on it since 2026-09-26. The
  broadcaster has sent the advertisement from canon's Imprint Dongle, a
  USB-powered split central with two peripherals and no Bluetooth host, since
  2026-09-27, where it replaced t-ogura/prospector-zmk-module's; no other central
  has run it.
- The payload: version 2 on 2026-11-16 (canon's `--module --logging` images of
  e1edfe0 on both dongles), and version 3 on 2026-12-24. With the ends on two
  versions, or on two channels, `0 status payloads in 60 s` and a grey `--/100`
  (2026-11-16; 2026-12-24). With both alike the batteries, the key presses and
  the modifiers agreed at both ends, with 0 failed, 0 start failures and 0
  counter restarts (the counts: Debugging, Observer). On 2026-12-27 a Prospector
  Dongle still on version 2 beside an Imprint Dongle on version 3 showed
  `--/100`, and the flash of canon's pinned image brought the battery back.
- The 1200 baud entry: on the Prospector Dongle since 2026-09-26 (canon's patch
  of t-ogura/prospector-zmk-module, canon #219, from which
  `src/bootloader_on_1200_baud.c` came), and on canon's halves since 2026-10-19
  (canon t-y6dz; again on 2026-12-24, back within 17 s).
- The screen: a dump of the device, on a test image that draws the figure's
  values, equals `docs/screen.svg` but for the smoothing of the rounded corners,
  122 pixels by 28 of 255 at most (2026-12-24). Two margins come from the
  panel: a box 2 px from its edge lost its corners to the panel's round ones, and
  8 px between `HP` and the bar looked joined (69211b5, with an 8x16 unscii; both
  2026-09-28).
- The backlight on the chosen LED (#149), 2026-12-24: the fade is smooth and the
  dark screen dark. Before it, the panel brightened once before it went dark, and
  the dark screen glowed.
- The embedded sprite has stepped with the key presses since 2026-09-29. LVGL's
  own transform took about 70 of a render's 105 ms (2026-09-27), the reason for
  `blit()`.
- A sprite over BLE into the sprite room: since 2026-10-12 (the transfer's
  figures: Debugging, Receiver); a pack showed about a tenth of a second a KB
  after BEGIN (2026-10-13). The daily swap runs from a LaunchAgent in the user's
  dotfiles repository (not canon) since 2026-10-13, and since 2026-10-21 it hands
  the sender's `colours` to the keyboard's palette after each swap that succeeded
  (canon's CLAUDE.md); the 06:00 runs of 2026-12-25 to 12-27 showed their pack.
- The `--reset` image emptied the room on 2026-12-24: the port came back 10.7 s
  after the write, where other images take 2 to 3 s, and the room stayed empty
  under the usual image.
- An image with `CONFIG_ZMK_BLE` on advertised to a Mac as "Prospect"
  (2026-09-26).
- The Actions route's first live run took about four minutes (2026-11-08, canon
  t-hkc6).
- Not on hardware: a central half (the check build and the check repository
  build it), a keyboard that is not a split (the check build builds it), the
  central's own battery byte (both check builds build it; canon's dongle
  sends none of its own), a central next to a Bluetooth host (the radio
  simulation runs two), the broadcaster on battery (its drain unmeasured), the
  nice!nano's 1200 baud entry (the check repository builds it), the status screen
  on any display but the prospector shield's, the panel-clock fallback, any
  Prospector but beekeeb's, an image from the Actions route at the template's
  pin, and an image without the fetching line (README's `--/100` for it is read
  from the code).
- Not seen yet, though the code has run: a battery level that changes while
  somebody watches, a write that the receiver refuses, the disconnect after 30 s,
  the pool at 5 HP and less, and whether the old backlight's 50 Hz flicker was
  visible.

## Privacy: the sprite

- **The sprite GIF is a personal file, and its name names the subject.** Never
  commit a GIF, a sprite pack, an `.inc`, frames, previews or anything made from
  one. Never write the following into a commit message, a PR's title, body or
  comments, an issue, a release note, a doc, a code comment, a test or a
  workflow here (the user's collection is the user's; this repository is
  public):
  - the user's GIF's path or file name, its number, its place in the rotation,
    the rotation's range or count, its subject, the sprite name or any of its
    characters;
  - anything seen or measured of a sprite the user showed, built or sent: its
    canvas, ink or margin size, its scale, delays or bits a pixel; the bytes,
    FLASH, RAM or pool share of its GIF, its pack or its image; its animations,
    pictures or frames; its colours, the `colours` line, the slot a colour
    took or the keys it lit; its pack's page count or its erase, transfer or
    decode time; its image's hash; its name's alphabet, length, marks or
    rendered width; its rank in the collection;
  - a line of the sender or of a sprite build, or a device log's line about a
    sprite or its transfer (`sprite ...`, `begin: ...`, `end: ...`).

  Each of these, matched against the public collection, can narrow which GIF it
  is. The rotation takes the next number each morning (`Rotation.swift`), so one
  dated fact also tests guesses at the sprites of the days after it. A hardware
  note says what the device did (the sprite showed, stepped, fell back). A
  figure written here is a rate or a range the log is read against (24 kB/s,
  about 220 ms a page), a figure of the sprite box or of the whole collection
  (its counts, totals and ratios, its largest pack), or of a GIF a test wrote
  itself.
- The public sources the Actions route fetches from by default (PokeAPI's two
  repositories, pinned in `tools/sprite_fetch.py`) are named in the workflow
  and the README (canon t-4555, 2026-11-08): what stays out is which of their
  files the user shows.
- `.gitignore` has `*.[gG][iI][fF]` and `*.[sS][pP][kK]` (`core.ignorecase` is
  false on this case-sensitive volume), and `sprite.conf` and `names.csv`, which
  `tools/sprite_fetch.py` writes beside its GIF wherever `--out` puts them.
  Tests use GIFs they write themselves. The picture ban
  enforces it (canon t-gm39, 2026-11-08): the hub's `picture-ban` reusable
  (caller `.github/workflows/picture-ban.yml`) fails a PR on a tracked picture by
  name or first bytes (GIF, PNG, JPEG, WebP, BMP), a sprite pack (`.spk`,
  `beacon_sprite_pack.inc`), a path naming the sprites' source or a `sprites/`
  directory, or a binary of 16 KiB or more (the repository tracks no binary),
  and the same script is every clone's pre-commit hook: once per clone,
  `bash ../.github/scripts/picture-ban-check.sh --install-hook` from the hub's
  clone beside this one (the hook fails a commit when that clone has moved, and
  says how to reinstall), so a picture never reaches history, where a red PR
  would still leave it.
- Text of the first item that already reached GitHub is removed where GitHub
  lets it be. Edit a PR body or a comment, then delete each older revision that
  holds the text from the edit history on the PR page: a revision stays public
  until someone with write access deletes it. Fix a tracked file with a commit;
  the file's history keeps the old text. Leave commit messages as they are, on
  main and on the PR's own commits under `refs/pull/<n>/head`: main is never
  rewritten (`commit-lint.yml`), a rewrite would leave those refs, and it would
  move the commits that canon, the check repository and the template pin. Asking
  GitHub Support to purge a PR's refs and cached views is the user's call.
- `CONFIG_BEACON_SPRITE_GIF` takes an absolute path. `build.sh --sprite` copies
  the GIF to `$ZMK_WS/sprite/sprite.gif`, and the build embeds it as
  `build/<image name>/modules/zmk-vfx-beacon/beacon_sprite_pack.inc` (build tree only).
- The name (`CONFIG_BEACON_SPRITE_NAME`, `--sprite-name`) goes with the GIF's
  path into the fragment `$ZMK_WS/sprite/sprite.conf`, never into `-DCONFIG_...`:
  west prints the whole cmake command line when the configure step fails
  (reproduced 2026-09-29). Of the sprite, the script prints only the GIF's size
  and whether the name is ASCII or katakana, never its length, and CMake its
  `Sprite:` line of sizes and frames. Those lines, `build.log`'s copy of them
  and a sprite image's FLASH in `images:`, which grows by the pack's size, fall
  under the first item. `--sprite-conf` prints neither value it reads,
  `--kconfig` refuses `CONFIG_BEACON_SPRITE_GIF` and `CONFIG_BEACON_SPRITE_NAME`,
  and no message echoes a path or a value. The two options have no Kconfig
  dependency, so that kconfig.py never prints their values in a warning (their
  help says why): the default of `BEACON_SPRITE_EMBEDDED` holds the condition.
- `$ZMK_WS/sprite/` holds the GIF and the name, and a sprite build's directory
  (`$ZMK_WS/ws/build/<image name>/`; canon's:
  `~/.cache/zmk-canon/cfgrepo/build/<image name>/`) the pack and the name:
  `zephyr/.config` and `zephyr/include/generated/zephyr/autoconf.h` carry
  `CONFIG_BEACON_SPRITE_NAME`'s value, `modules/zmk-vfx-beacon/` holds
  `beacon_sprite.spk` and `beacon_sprite_pack.inc`, and the image
  (`zephyr/zmk.{elf,hex,bin,uf2}`, `firmware/prospector-sprite*.uf2`) embeds
  the pack. Never print these files or paste from them; grep a sprite build's
  `.config` for named symbols only, as `prospector-sprite.yml` does.
- CI builds one image with a sprite, a GIF and a name that the job makes up, and
  uploads nothing of it; `release.yml` builds without either, so no release
  carries one. `docs/screen.svg` shows the screen without a sprite, under the
  made-up name `SPRITE`; a picture that `shot` took never enters the repository.
  canon builds from a GIF off its repository and derives the name from
  the sender's name dictionary or the file name (`assets/sprite-name.py` there).
- The katakana font's glyphs are whole blocks (`sprite_pack.KATAKANA_RANGES`),
  never a subset cut to the names in use: a font made of a name's characters
  would tell the subject. Tests, docs and hardware notes use made-up katakana:
  a hardware check of a name sends a made-up one.

## Commits, pull requests, fleet files

- glyph: `<:code:>[(scope)]<sigil> <subject>`, English
  ([CONTRIBUTING.md](https://github.com/akira-toriyama/.github/blob/main/CONTRIBUTING.md),
  codes: `glyph emoji`); `glyph lint --range origin/main..HEAD` before pushing,
  `glyph hook install` and the picture ban's hook (Privacy) once per clone.
- A PR body follows `.github/pull_request_template.md`, its checklist included
  (`gh pr create --body` skips the template), and ends with the
  `SetLane-task:` line.
- Public repository on free Actions minutes: PR gates are deterministic checks
  only (`picture-ban` among them, Privacy); never add a workflow that calls a
  paid API.
- LICENSE is the bare MIT text under the three copyright lines, no prose
  between them and the grant: the "Portions derived from..." paragraph made
  GitHub's licensee read NOASSERTION (canon t-4hw7, 2026-11-08: the old file
  71 % MIT, the new 100 %); which parts derive from where is README's Credits.
- Fleet-managed, never edited here (fleet-sync in akira-toriyama/.github
  overwrites them from its `fleet/`):
  `.github/workflows/{actionlint,commit-lint,repo-policy,review-gate,taplo,task-lane,textlint,version-preview,zizmor}.yml`,
  `.github/zizmor.yml`, `.github/dependabot.yml`, `.github/textlint.yml`,
  `docs/commit-convention.md`. All but the last two say so in their first lines.
- `glyph.toml` came from `glyph init --gemoji` and has edits by hand: the subject
  patterns drop a trailing task id (their `tail` group keeps the `(#NN)`), and
  the templates of unused features are gone. Edit it, never regenerate it.
- `review-gate.yml` asks for a review by a second session of a pull request
  above its size limit (the hub's docs/review-gate.md).
