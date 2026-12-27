# CLAUDE.md

Claude Code のための覚え書き: 何が壊れるか、理由がどこに書いてあるか（source の header）、装置の
build・flash・読み取りの仕方。使い方は [README.md](README.md) にある。このファイルのほかは、英語だけで書く。

## この repo は何か

- status advertisement の両端を担う ZMK module。片方は **Prospector Dongle**（shield `prospector`:
  キーボードの電池を sprite の下の HP バーで見せる BLE の observer。sprite は、Mac が BLE で sprite
  room に入れ替える、`CONFIG_BEACON_SPRITE_RECEIVE`）。もう片方は、キーボードの central のための
  broadcaster（`CONFIG_BEACON_STATUS_BROADCAST`）。central は、split ならその central、
  split でなければキーボードそのもので、実機で動いているのは canon の **Imprint Dongle** である。装置の名前は
  canon の [docs/glossary.md](https://github.com/akira-toriyama/canon/blob/main/docs/glossary.md) に従う:
  Cyboard Imprint（左右の half）、Imprint Dongle（split の central）、Prospector Dongle。「XIAO
  dongle」や「scanner」とは決して呼ばない。
- 1 つの tree に 2 つの役割がある（[config/west.yml](config/west.yml)）: Zephyr module（`zephyr/module.yml`、
  `boards/`、`src/`、`Kconfig`、`CMakeLists.txt`）と、CI と [scripts/build.sh](scripts/build.sh) が build する
  zmk-config（`config/`、`build.yaml`）。その image は次の 3 つ:
  - `prospector`: Prospector Dongle のもの。
  - `corne_left`: nice!nano に載せた ZMK の Corne で、左の half が central。`config/corne_left.conf` には、
    broadcaster の行と、half の電池の取得がある（canon t-4hw7、2026-11-08）。
  - `reviung41`: nice!nano に載せた ZMK の Reviung41 で、split でないキーボード。
    `config/reviung41.conf` には、broadcaster の行だけがある（canon t-r9dt、2026-11-09）。

  後の 2 つは check build である: CI が、標準の split の central と、split でない標準のキーボードで、
  patch の無い ZMK `main` に対して broadcaster を compile する。そこで broadcaster を壊す変更が、
  まずここで失敗するようにするため。release には決して付けず（release.yml の asset guard がこの 2 つを
  名指ししている）、実機でも決して動かさない: 実機の broadcaster は、canon の ZMK の patch と 2 つの
  peripheral で build した、canon の Imprint Dongle だけのままにする。
- 3 つの repo が、この repo を commit SHA で pin している:
  - [canon](https://github.com/akira-toriyama/canon): 実機にあるただ 1 つのキーボード。両方の dongle と
    half のために pin している。`config/imprint_dongle.conf` には、`CONFIG_BEACON_STATUS_BROADCAST=y`、
    `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y`、
    `CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD=y` がある。half が使うのは
    1200 baud の入口だけ（`config/imprint_left.conf`、`config/imprint_right.conf`、
    `config/cdc_acm_port.dtsi`）。ここでの merge は、canon の pin bump と flash で装置に届く。
  - zmk-config-lantern-check: README の手順を、ZMK 自身の workflow で build する（「Build」）。
  - prospector-sprite-template: 再利用できる workflow の `prospector-sprite.yml` を呼ぶ（「Build」）。
- **新しい payload version は、3 つの pin をすべて一度に動かす**（「不変条件」の payload）。observer は自分の
  version だけを受け取るので、canon のキーボードとその Prospector Dongle には、同じ version の image が要る。
  置き去りにした pin は、それに従う人に古い layout を build させる。
- **`tools/` への merge は、pin なしでユーザーの毎日の run に届く。** ユーザーの dotfiles にある
  `sprite-sender` の wrapper（`home/modules/packages.nix`）は、この clone の、最後に fetch した
  `origin/main` から `tools/` を archive し、その commit が変わっていればアプリを build し直す。その後、
  06:00 の LaunchAgent（`system/modules/sprite-sender.nix`）が、`daily`、`colours`、canon の
  `dongle.py palette` と `dongle.py effect --daily` を、それぞれ前のものが成功したときだけ動かす。だから、
  初めの 2 つが動かすものを変える merge の前に、その pull request 自身の build で `daily --dry-run` と
  `colours` を動かす。
- README は、利用者のために、利用者が読む順に書いてある: 自分のキーボードに合うか、最小限のもの、選択肢、
  sprite、何をするか、sprite の詳細。
  - 経緯は書かない: task の id も、日付も、canon の記録も書かない。それらはここに置く。
    [history.yml](.github/workflows/history.yml) は、tree のほかのどこかにそれらを入れた pull
    request を落とす（`skip` にあるファイルは除く）。source のコメント、Kconfig の help、docs/sprite-pack.md、
    release notes も同じ規則に従う。`glyph.toml` の subject の pattern は、末尾の task id を
    notes から落とす。
  - canon を名指しするのは、「The one consumer」の節（「Credits and license」の前の節）だけで、ほかでは「the
    one consumer」と書く。CI はこれを確かめない。
  - 一覧「It fits a keyboard when all of these hold」は、「The least」の手順 1 から 3 と、「The status
    advertisement」を要約している。そこにある事実（ZMK の version、どの central が実機で動いたか、
    dongle の役割）を変える pull request は、この一覧も変える。
  - README の手順 1 は、`zmk-build.yml` の job summary のうち、ZMK と module の
    commit を示す行に読み手を送る: その行を残す。
  - README は、「the hardware record in CLAUDE.md」に読み手を送る。「不変条件」の最後の部分のことである:
    見出しの「hardware record」という名前を残す。
- README の「Pokémon sprites」は、次の 3 つを書くただ 1 つの場所である: 権利についての行（template の repo の
  README の「The pictures and the names」が、同じことを自分の言葉で述べている: 2 つを一緒に変える）、
  読み手が持っているもので分けた 3 つの経路、Mac の経路（canon t-tw7z、2026-11-08）。
  - Mac の経路の素の LaunchAgent の plist は、入れ替えで終わる。zmk-vfx-lantern の README の「The host: every
    morning」が、キーの LED の手順を、agent が sender の代わりに動かす script として足す（canon t-t63a）。
  - 最初の run は launchd を通す（`launchctl kickstart`）。macOS は、その run の責任を持つとみなした
    process に Bluetooth の許可を与えるためである。規則は [package.sh](tools/sprite-sender/package.sh) の
    header に、表は README にある: launchd がアプリの実行ファイルを動かすならアプリ、launchd が
    script を動かすなら script の shell、それ以外なら terminal か editor。TCC の
    log（`subsystem == "com.apple.TCC"`）で見たのは次のこと。LaunchAgent の下で責任を持つ process は log の
    `Resp:` に出て、それに対する許可の答えは、同じ identity で build し直しても残る（canon t-3cf6、
    2026-10-05）。責任を持つ process は、06:00 の run では wrapper の
    bash（`/nix/store/…-bash-5.3p9/bin/bash`）、VS Code の terminal からの run では VS Code で、
    アプリは要求した process でしかない（2026-11-09）。`/bin/sh` は試していない。
  - この経路の数値は、2026-11-08 に `DEFAULTS` の commit に対して測った: sparse clone は 2 s、その
    sparse-checkout は 13 s、`.git` は 100 MB、GIF は正面が 1,025 個、背面が 928 個。1 から 649 までは、
    どの番号にも正面と背面と種の行があり、1 から続くそうした範囲は 649 までが最大である（行の無い正面
    157 個は、どれも 10001 以上の form の id）。`DEFAULTS` が動いたら、数え直す。
  - 署名の identity `sprite-sender` を作る方法として示しているのは、Keychain Access である。ユーザーの
    `chord-dev` を作った chord の `setup-signing-cert.sh` は、macOS の
    LibreSSL ではメッセージを出さずに止まる（LibreSSL は `openssl pkcs12 -legacy` を知らない、2026-11-08）。
  - 「The sprite pack」と「The sprite sender」の色の段落は、キーボードの側のものとして、zmk-vfx-lantern の
    `tools/lantern_port.py` と、その README の「The host」を名指しする（canon t-t63a、2026-11-08）。
- `tools/`: どの道具も、自分の docstring か header に説明がある。標準ライブラリだけを使い、Python は 3.9:
  sender のためには macOS の `/usr/bin/python3` が、sprite build のためには ZMK の build
  image が動かす（test は 3.9.6 と、image の 3.12.3 で緑、2026-12-23）。
  - `gifpics.py`: ブラウザと同じやり方での GIF の合成。壊れた GIF は、Chromium 161、Firefox 162.0.1、WebKit
    27.2、Pillow 12.3.0 と照らして測った（2026-12-23。表は #119 の本文にある）。
  - `sprite_pack.py`: sprite pack（[docs/sprite-pack.md](docs/sprite-pack.md)）。そのページの数値は、
    ユーザーの collection の 649 組、GIF 1,298 個のもので、2026-10-06 に測り、Pillow と比べた。1 pixel を
    4 bit にするか 8 bit にするかの比較は、2026-12-24 のもの（1 pixel ずらした picture 0 も持つ
    dictionary は、測ったが採らなかった）。
  - `sprite_colours.py`: sprite の GIF に最も多く出る色を、canon のキーボードのキーの LED の
    palette のために選ぶ。ユーザーが決めたこと: 両方の view の色を使う（2026-10-20、#41、canon t-0967）、
    暗い色は除く（2026-10-20、#42）、背面は正面の半分で数える（2026-10-21、#44、canon t-skdt）。
    `MERGE_DISTANCE` は、collection の sprite 10 個で確かめた（2026-10-19、#39）。
  - `name_dictionary.py`: 全国図鑑の番号から、sprite 1 つの名前を引く。もとは PokeAPI の種の名前の CSV で、
    sender が run のたびに、また `sprite_fetch.py` が使う: どの sprite がどの名前になるかの、ただ
    1 つの規則である（「不変条件」）。出力は種の名前なので、pipe にだけ流す。
  - `sprite_fetch.py`: GIF 1 つと CSV を、それぞれの repo の固定した commit から取り、build の Kconfig
    fragment を書く。`prospector-sprite.yml`（「Build」）と `build.sh --sprite-conf` のためのもの。
  - `beacon_port.py`: Prospector Dongle の port を USB の product string で見つけ、画面を
    PNG にする（「デバッグと装置の操作」）。
  - `pkmn_font.py`: 名前の行のカタカナの font `src/font_pkmn.{c,h}` を、pkmn の TTF から作る。TTF はこの
    repo に無い（nue-of-k/pkmn を clone する）。font のファイルは、手で直さず、
    この道具をもう一度動かして作る。`preview` は、カタカナの文字列の glyph を pixel で表示する。
    `sprite_pack.KATAKANA_RANGES` が除いている全角の文字は、pkmn では空か、ゲームの特別な
    tile である（2026-10-26）。
  - test: `python3 -m unittest discover tools` と、同じものを `/usr/bin/python3` で（CI: `tools-test.yml`）。
    test は、GIF、CSV、TTF を自分で書く。`test_sprite_fetch.py` は、自分で立てた HTTP
    server からファイルを渡す。`test_beacon_port.py` は pseudo-terminal で動き、装置の port は決して使わない。
    test は Claude Code の Bash のサンドボックスの外で動かす。サンドボックスは、その server、pseudo-terminal、
    `ioreg` を拒む: 中では、後者の test 9 個が error で落ち、前者の test は 1 つも動かない（2026-12-27）。GIF
    1,298 個を Pillow と照らす確認と、往復の確認は、手元だけで行う: その GIF は個人のファイルである。
- `tools/sprite-sender/`（Swift、依存なし。config、装置の選び方、exit code は、README の「The sprite
  sender」にある）。
  - `SpriteSenderCore` は純粋である: 引数（`Command`）、知らない key をすべて拒む config、rotation、
    装置の選択（`Discovery`）、名前の最後の手段、report v1、page plan を持つ。`swift test` は、CI の macOS
    runner（`tools-test.yml`）と、この Mac のサンドボックスの外で動く。CommandLineTools しか無い Mac には、
    XCTest が無い。
  - `SpriteSender` は、ファイル、子 process としての Python の道具（`Tools.swift`: pack の変換、色、名前）、
    CoreBluetooth を扱う（Swift 5 language mode: CoreBluetooth の delegate の型は Sendable でない）。
  - `package.sh` は、Python の道具を Resources に入れた `SpriteSender.app` を作る。署名には、identity
    `sprite-sender` か、`SIGN_IDENTITY` が名指しするものを使う。dotfiles の wrapper は `chord-dev` を渡す。
    `--version` は checkout の commit を表示する。素の `swift build` と、展開した `git archive` から
    build したアプリでは、`unpackaged` と表示する。毎日の run のアプリは後者である。
  - ユーザーが決めたこと: state は転送の前に進める。だから、装置が拒む GIF で失うのは 1 日で済む（canon
    t-mxb7、2026-10-13）。範囲は `first ~ last` か `first ~` で、列挙には決してしない（canon t-m7nh、
    2026-10-14）。6c9bbe5（2026-11-05）より前に書かれた state のファイルは GIF のファイルを名指ししていて、
    rotation はそれを state が無いものとして読む。
  - 装置は、接続の約 1 秒後に 15 ms の interval を求め、Mac はそこから 1 秒以内に適用する（実機、
    2026-10-12）。範囲内の装置が聞こえるまで、ある Mac では最大 29.8 s かかった（82 回の scan、2026-12-24）。
    だから run は、2 台目がいないか 30 s 聞く。選択を確実にするのは、config の `device` か
    `--device` だけである。
  - log に書くものは、どれも GIF や sprite を名指ししない。GIF の番号は、対象の名前が分かるので書かない。
    名前の長さは、珍しい長さなら、公開されている名前の一覧から対象の名前が分かるので書かない。
    rotation の数は、公開の collection に対する終わりの無い範囲なら、最初の番号、つまり state の無い
    run が選ぶものが分かるので書かない。名前については、どの alphabet かを書く。そこからは、
    カタカナの名前が収まったかどうかがなお分かる（CSV が完全なら、`ASCII` はカタカナ
    6 文字以上の名前である）。この alphabet と、GIF に背面の view があるかどうか（`no back view` の行、
    `pack:` の行の animation の数）と、log に書く pack の大きさは、GIF を指し示しうる（`Log.swift`）。
    stdout の `colours` の行も同じである。`sprite_colours.py` は、同じ公開の
    collection に対して動かした誰にでも、その行を渡す。だから、log に書く行も表示する行も、
    すべて「Privacy」の最初の項目に当たる。
  - **test の規則: test は、`--dry-run` の無い `daily` も、`send` も、決して動かさない。** この Mac の
    build は、scratch の写しでの素の `swift build` も含めて、どれも BLE で本物の Prospector
    Dongle に届く（TCC は、それを起動した terminal か editor のものとみなす）。sprite room は、
    上書きしたものの写しを残さない（2026-11-05、canon e-ehzy: ある review の script が 4 回上書きした。その
    1 つは、自分の run が send の前に止まると思い込んでいた。別の 1 つは、stub の
    patch が失敗しても止まらなかった）。`--dry-run` より先の経路を試すときは、写しの中で作業し、
    stub が効いたことを確かめる。stub では、`Sender` を置き換えるか、`Sender.swift` の
    `import CoreBluetooth` を、同じ型を持つ module に置き換える。後者は、scan から
    END までのすべてを装置なしで動かす（#141。そのとき `otool -L` は CoreBluetooth を示さない）。
    `report` は読むだけ、`list` は聞くだけである。
- 名前は、ZMK の module の規則 `zmk-<type>-<description>`（ZMK の docs の「Module Creation」）に従い、type は
  `vfx`（visual effects）である: `zephyr/module.yml` の name、repo、利用者の west の project と path は、
  すべて `zmk-vfx-beacon` で、古い `zmk-beacon` は決して使わない（canon t-g1p7、2026-11-09。改名するときは
  4 つを一緒に変える。canon の `build-zmk.sh --module` は、module.yml の name を自分の west の
  project と照らす）。sprite sender の bundle id は `com.zmk-vfx-beacon.sprite-sender`。
- task は、[projects](https://github.com/akira-toriyama/projects) の board（`.furrow/`）にある。ここに
  `t-xxxx` や `e-xxxx` とだけ書いたものは、canon の board かこの board の、task か epic である。

## Build

- `./scripts/build.sh [shield | board:shield] [--logging] [--reset] [--sprite <gif> [--sprite-name <text>] |
  --sprite-conf <file>] [--kconfig CONFIG_X=V]... [--tag <name>] [--update]`。または
  `--clean` だけを付ける（どの flag も header に書いてある）。Docker で build し、image を
  `firmware/<shield>[-sprite][-logging][-kconfig][_RESET][-<tag>].uf2` に置き、最後に summary（sha256 の先頭、
  FLASH、RAM、revision）を出す。`--update` は zmk@main を動かす。target が無ければ、build.yaml の image の
  `prospector.uf2`、`corne_left.uf2`、`reviung41.uf2` をすべて build する（`--kconfig`、`--tag`、
  `--update` を付けても、すべてのまま）。`--logging`、`--reset`、`--sprite`、`--sprite-conf` は `prospector`
  shield だけを build する: target が無ければ build.yaml の `prospector` を使い、ほかの target を名指しすると
  exit 2 で止まる。nice!nano では、`CONFIG_ZMK_USB_LOGGING` が `USB_CDC_ACM` を select し、CDC ACM の
  node が無いので Kconfig が止まるはずである（コードを読んだだけで、build していない）。sprite とその room は
  status screen のもので、status screen を有効にするのは `prospector` shield だけである。
- workspace は `$ZMK_WS`（既定は `~/.cache/zmk-vfx-beacon`）で、repo の外の絶対 path にする。**手元の
  build は、この Mac で同時に 1 本。** zmk-vfx-lantern の `build.sh` と canon の
  `build-zmk.sh` も同じ順番に並び、`ZMK_WS` を分けても並ぶ（`~/.cache/zmk-docker-build.lock`）。後の run は、
  待っている相手を stderr に出し、空いたら入力を読み直して進むので、始める前に `docker ps` を見なくてよい。
  module は、`.gitignore` にある名前を除いた写しから build する。
- west の topdir は、決して module の root にしない: CI では `$RUNNER_TEMP/ws`、手元では `$ZMK_WS/ws` で、
  repo は `-DZMK_EXTRA_MODULES` として渡す（ZMK の `build-user-config.yml` と同じ）。repo の中で
  `west init` を決してしない。
- Kconfig を merge する順。後のものが勝つ（この repo と canon の build log、2026-09-29。共有の conf 2 つは
  2026-12-23）: board の defconfig（`xiao_ble_zmk_defconfig`）→ ZMK の `app/prj.conf` → shield の
  `prospector.conf` → 利用者の `config/prospector.conf` → 利用者の `config/xiao_ble.conf` → 利用者の
  `config/default.conf` → `EXTRA_CONF_FILE` の fragment（build.sh: sprite、logging、reset、`--kconfig`）→
  `-DCONFIG_*`。shield の事実は shield の conf に、LVGL の pool は shield の `Kconfig.defconfig` に置く。
  receiver の link（buffer、MTU、interval）の既定は、module の `Kconfig` の
  `if BEACON_SPRITE_RECEIVE` の下にある。canon だけの行（例: `CONFIG_ZMK_RGB_UNDERGLOW=n`。
  Cyboard の module が、この option を強制的に有効にする）は、canon に置いたままにする。
- ZMK は `main` を追い、tag は決して使わない: module は ZMK の Zephyr 4.1 と LVGL 9 を必要とし、canon の
  Cyboard の board も zmk@main を必要とする。`build.yml` の週 1 回の run が破損を知らせるのは、この
  repo が活動している間だけである: GitHub は、60 日間活動の無い公開 repo の
  schedule を止める（`gh workflow enable build.yml` でまた動く）。canon の週 1 回の build も、同じ時刻に動く。
- 大きさ（build.yaml の全 target の、手元の Docker の build、patch の無い ZMK main 603bc3c7、2026-12-24）:
  `prospector.uf2` は、FLASH が 356 KB の code partition（sprite room を切り取った残り）のうち 284,748 B、
  RAM が 256 KB のうち 177,416 B。`corne_left.uf2` は、FLASH が 792 KB のうち 268,100 B、RAM が 65,320 B。
  `reviung41.uf2` は、FLASH が 792 KB のうち 220,748 B、RAM が 54,076 B。
  - receiver が無い `prospector` は、FLASH 204,236 B、RAM 137,884 B（ZMK 4dd95d78、2026-12-23）。
    `CONFIG_BEACON_SPRITE_RECEIVE` の help が示す receiver の費用、flash 約 80 KB と RAM 約 40 KB は、
    これと合う。
  - 埋め込む pack が使えるのは、code の残りである: receiver があれば約 80 KB、無ければ約 150 KB、利用者の
    overlay が room も code partition に返せば約 540 KB（「不変条件」の sprite room）。sprite build では、
    pack の byte 数が FLASH に加わる。
  - LVGL の draw buffer は 1 つ: 2 つ目（`LV_Z_DOUBLE_VDB`）は RAM を 40,320 B 使う。
  - `CONFIG_FPU_SHARING` は備えで、必要だと分かっているものではない: `zmk.elf` の VFP の命令は、libc の
    `%f` と `%e` の経路にしか無かった（`llvm-objdump`、2026-09-26）。
- `build.yml` は、pull request、手動、週 1 回で build し、push では決して build しない。job は次のとおり:
  - `build`: build.yaml のすべての target を、この repo の reusable `zmk-build.yml` で
    build する（ZMK のものを使わない理由は、その中にある）。check は target ごとに 1 つあり、3 つとも
    必須である: `build / Build (xiao_ble/nrf52840/zmk, prospector)` と、check build の
    `build / Build (nice_nano/nrf52840/zmk, corne_left)`、
    `build / Build (nice_nano/nrf52840/zmk, reviung41)`。build.yaml に足した target の check は、ruleset が
    名指しして初めて必須になる。
  - `sprite`: `Build (xiao_ble/nrf52840/zmk, prospector, made-up sprite)`。Actions の経路の設定に、job が作る
    GIF と名前を使う。何も upload しない。必須である。
  - `consumer`: `Build (akira-toriyama/canon, imprint_dongle)`。canon の main の Imprint Dongle を、この
    checkout を module にして build する。週 1 回の run には入らない。必須ではない:
    canon が追随しなければならない変更では、canon の main が追随するまで赤いままになる。
- `scripts/build-scope.sh` は、pull request で build するかどうかを決める。`build=false` と答えるのは、
  main に向けた pull request で、変わったファイルがすべて `unread()` の一覧にあるときだけである。そのときも、
  build の job はすべて動き、build の step を飛ばして通るので、必須の check は結果を出す。ほかは、すべて
  build する（script の header）。zmk-build.yml の matrix の job がこの script に聞き、build.yml の
  `sprite` と `consumer` の job はもう一度聞く。matrix の job の答えを待つと、どの build の
  job も遅れるからである。**build の job が読む新しいファイルは、`unread()` の最初の group に入れる。
  一覧に新しく足すものには、一覧の測定を行う**（script の header）。規則の表は
  `tests/build-scope.test.sh` で、`build-scope-test.yml` が動かす。
  - 2026-12-24 の測定: 追跡している 146 ファイルのうち 81 が一覧にあり、それらを消しても、4 つの image の
    sha256 は変わらなかった（[run](https://github.com/akira-toriyama/zmk-vfx-beacon/actions/runs/51545083644)）。
    1 つの job は、build したとき 83 から 100 s、飛ばしたとき 22 から 33 s かかった。
  - workflow の `paths` や job の `if` を使わない理由: `paths` では、必須の check が pending のままになる。
    job の `if` は matrix より前に評価されるので、check の名前が現れない。main に向けた pull
    request だけにする理由: 後から base を main に変えた pull request は、もう一度動かないので、何も
    build していない変更に緑の check が残る（canon#370）。
- pull request では、`build` の job が base branch の image も build して、
  2 つを比べる（`scripts/image_diff.py`）。job summary と log に、byte まで同じか、FLASH と RAM の差が出る。
  comment や refactoring で image が変わらないことを示すために、この Mac で 2 回 build しない。API は
  summary を渡さない: `gh run view <run> --log | grep '\*\*'`。
- `scripts/zmk-west.sh build` は、`config/<shield>.conf` か fragment の `CONFIG_` の行が
  `.config` で効かなかったとき、build を失敗させる。fragment の無い build では、shield の conf の行か、その
  `Kconfig.defconfig` の既定が効かなかったときも失敗させる。Zephyr は、効かない値について警告するだけである。
  だから、依存が満たされなくなった broadcaster があると、check は緑のまま、何も確かめなくなる（canon t-4hw7、
  2026-11-08）。CI、build.sh、`prospector-sprite.yml` は、どれもこの script で build する。
- `release.yml` は、`prospector.uf2` の rolling の draft release を持ち、手で publish したときに tag が付く。
  main への push のたびに、build.yaml のすべての target を build する。これをする workflow は、
  ほかに無い（`ble-sim.yml` は、そこで simulation を build する）。main での最初の leg が、main の west の
  cache を保存する。
  - Collect の step は allowlist で、`corne_left.uf2` と `reviung41.uf2` を build しても、決して添付しない。
    build.yaml に 4 つ目の target を足すと、ここで名指しするまで失敗する。
  - version の job は、notes を書き直すとすぐに、draft の古い `prospector.uf2` を外す。だから draft が、
    notes より古い image を持つことは決して無い。draft の job は、一部の
    build が失敗しても動く（`!cancelled()`。version の job は成功していること）。
    `prospector.uf2` が無ければ止まり（`set -e` の下の `cp`）、draft は、次に build する push まで
    image を持たない。
  - `concurrency` は、動いている run 1 つと待っている run 1 つだけを残すので、ほかの 2 つの間の push は、
    一度も build されないことがある。
  - **`BEACON_PAYLOAD_VERSION` を変えたら、draft を publish する**（ユーザーの手順）: それまで最新の
    release の image は、main から build したキーボードを聞けない。
- main の ruleset が必須にしている check は、`build` の 3 つ、`sprite` の 1 つ、`history`（`history.yml`）、
  `lint / lint`、`picture-ban / picture-ban`、`repo-policy / repo-policy`、`review-gate / gate` である
  （`gh api repos/akira-toriyama/zmk-vfx-beacon/rules/branches/main`、2026-12-27）。ruleset は check を名前で
  指すので、名前を変えた pull request は、前の名前の check を待ったまま merge できない（job `history` の名前を
  変えた [#166](https://github.com/akira-toriyama/zmk-vfx-beacon/pull/166) は、すべての run が緑でも `BLOCKED`
  だった、2026-12-27）。ruleset を編集するのは、ユーザーの承認の後だけ（手順は `.github` の
  [docs/repo-settings.md](https://github.com/akira-toriyama/.github/blob/main/docs/repo-settings.md)）。
- ほかの check は、どれも必須ではない。`harness.yml` は `scripts/harness/run.sh` を、`ble-sim.yml` は無線の
  simulation を動かす（「デバッグと装置の操作」）。どちらも、自分が読むファイルが変わったときに動く。
  `tools-test.yml` は `tools/` の test を動かす（Python を Ubuntu と macOS の `/usr/bin/python3` で、その後に
  sprite sender の `swift build` と `swift test`）。この repo 自身の job には、どれも `timeout-minutes` がある。
- 利用者の形を ZMK 自身の CI で build するのは、
  [zmk-config-lantern-check](https://github.com/akira-toriyama/zmk-config-lantern-check) である。これは
  zmk-vfx-lantern の確認用の repo で、ZMK の `unified-zmk-config-template` の fork（fork にした理由は
  zmk-vfx-lantern の CLAUDE.md にある）で、この module も載せている（canon t-4hw7、2026-11-08）。中身は、
  両方の module を commit で pin した README の manifest、nice!nano の Corne、
  `build-user-config.yml@main` に向けた template の `build.yml`。左の half が central で、
  `CONFIG_BEACON_STATUS_BROADCAST=y`、`CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y`、
  `CONFIG_BEACON_BOOTLOADER_ON_1200_BAUD=y` を持つ。最後のものは、その overlay が zmk-vfx-lantern のために足す
  CDC ACM の port に付く。pin は、zmk-vfx-beacon が d410c98、zmk-vfx-lantern が c1d65a2（2026-12-24）。
  - commit 6ae1064 の
    run（<https://github.com/akira-toriyama/zmk-config-lantern-check/actions/runs/51534915000>、約 5 分で緑、
    patch は無し）: corne_left の Kconfig の step には、`CONFIG_BT_EXT_ADV_MAX_ADV_SET=2`、
    `CONFIG_BT_CTLR_ADV_SET=2`、`CONFIG_SERIAL=y`、`CONFIG_USB_CDC_ACM=y` も並ぶ。どれも、module の既定と
    select だけから来る。GitHub は、run の log を保存期間の後に消す。pin した commit は残る。peripheral の
    corne_right には、broadcaster の行が無い。だから nice!nano の central の half は、port を持てば
    1200 baud の入口を使える（build しただけで、実機では試していない）。
  - pin を動かすのは、新しい payload version のとき（「この repo は何か」）と、README の「The least」が
    split の central のための行を変えるときで、ここでの merge のたびには決して動かさない: この build は手順が
    build できることの証明で、gate ではない。
- README の zmk#3522 についての注意は、直す側の zmk#3556 がまだ
  open だと書いている（2026-12-24 の時点で正しい）。それが merge されたら、その注意を次のところから消す:
  README（「Then, as you want them」の half の電池と、「The one consumer」の canon の patch についての部分）、
  `BEACON_STATUS_BROADCAST` の help、`src/status_broadcaster.c` の header、「不変条件」の
  `CONFIG_BT_EXT_ADV_MAX_ADV_SET` の項目、zmk-vfx-lantern の README。canon の patch も一緒に消す（canon の
  `patches/zmk/README.md`）。
- `prospector-sprite.yml` は、ほかの人の run のための reusable（README の「A sprite image from GitHub
  Actions」）。この repo を `job.workflow_repository` / `job.workflow_sha` で checkout する（これへの
  actionlint の指摘は `.github/actionlint.yaml` で除外している）。shield は、この `config/west.yml` から
  build し、`prospector.conf` には `.github/prospector-sprite.conf` を使う（receiver は無く、
  画面は常に点いている）。呼ぶ側が `extra_overlay` を渡せば、それを `prospector.overlay` にする。そして、
  `sprite_fetch.py` が取った GIF を埋め込む。**この repo の CI からは決して呼ばない**: その
  artifact は絵を持ち、この repo の run は公開される。設定は `build.yml` の `sprite` の job が確かめる。
  最初の実際の run: canon t-hkc6（2026-11-08）。
- template の repo `akira-toriyama/prospector-sprite-template` は、それを完全な SHA で呼ぶ。2026-12-24 からは
  d410c98。その pin での実際の run は、約 3 分半で緑になった（2026-12-24、canon t-fw96。image は
  flash していない）。hub の fleet-sync は、template の repo を除いている。**template の
  README がここの何かを名指ししていれば、両方を一緒に変える**: 「The least」（手順 2 と 4）、「The serial
  port」、「The sprite」の節、メッセージの `sprite_fetch:`、`did not take the value`、
  `static assertion failed`、別の payload version のときの画面（灰色の `HP` と `--/100`）、
  advertisement を送る装置（キーボードの central）。

## デバッグと装置の操作

装置の道具は canon の `scripts/` にあり（どの flag も、それぞれの header に書いてある）、Prospector Dongle の
port と画面だけなら [tools/beacon_port.py](tools/beacon_port.py) もある。dongle の serial port は、
`--logging` の image を動かしていなければ、何も出さない。

| 目的 | コマンド | 正常な結果 |
| --- | --- | --- |
| この tree からの Prospector の image | `./scripts/build.sh --logging`（`prospector` shield だけ: `--logging`、`--reset`、`--sprite` は corne_left と reviung41 を決して対象にしない） | FLASH/RAM の付いた `images:` の行、`revisions: ... zmk-vfx-beacon <describe>` |
| この tree からの broadcaster の check build: 標準の split の central、patch の無い ZMK main、決して flash しない | `./scripts/build.sh corne_left` | `firmware/corne_left.uf2`。`build/corne_left/zephyr/.config` に、conf の行が連れてくるものがある: `CONFIG_BEACON_OWN_BATTERY_LEFT=y`、`CONFIG_BT_EXT_ADV=y`、`CONFIG_BT_EXT_ADV_MAX_ADV_SET=2`、`CONFIG_BT_CTLR_ADV_SET=2`、`CONFIG_ZMK_BATTERY_REPORTING=y`、`CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=1`（行そのものは build が確かめる）。`status_broadcaster.c.obj` が link され、zmk.map の `.event_subscription` の先頭にあり、その 4 つの中に `zmk_event_sub_beacon_broadcasterzmk_battery_state_changed` がある。警告は `Deprecated symbol KSCAN is enabled`（下）だけ（2026-11-08、自分の電池は 2026-11-09） |
| split でないキーボードでの broadcaster の check build: patch の無い ZMK main、決して flash しない | `./scripts/build.sh reviung41` | `firmware/reviung41.uf2`。`build/reviung41/zephyr/.config` に `# CONFIG_ZMK_SPLIT is not set`、`CONFIG_BEACON_OWN_BATTERY_LEFT=y`、`CONFIG_BT_EXT_ADV=y`、`CONFIG_BT_EXT_ADV_MAX_ADV_SET=2`、`CONFIG_BT_CTLR_ADV_SET=2`、`CONFIG_ZMK_BATTERY_REPORTING=y` がある。`status_broadcaster.c.obj` が `.event_subscription` の先頭にあり、subscription は同じ 4 つ。警告は KSCAN のものだけ（2026-11-09） |
| canon の tree そのまま（canon が cache している commit の ZMK main、その patch、2 つの peripheral）での両方の dongle の image: 実機で動くとおりの broadcaster で、dongle の既定の `BEACON_OWN_BATTERY_NONE` を build するのはこれだけ。Imprint Dongle のものは CI の `consumer` の job が build する。手で build するのは、`--logging` の image か flash する image のときだけ | canon: `./scripts/build-zmk.sh prospector imprint_dongle --module <this checkout> --logging` | `revisions:` に `zmk-vfx-beacon <dir> @ <describe> (--module)` があり、image の名前に `-beacon` が付く |
| 装置の素の C を、この Mac で sanitizer を有効にして動かす: キーの状態、payload の filter、sprite の clock、`sprite_pack.py` と照らした pack の reader、画面 | `./scripts/harness/run.sh [name]...`（`scripts/harness/` の directory） | exit 0 |
| 見た目を変えた後の status screen | `./scripts/harness/run.sh screen` | 描画が `docs/screen.svg` と等しい。違えば失敗し、どこが違うかを出す |
| simulation の無線での advertisement: split の central、その peripheral、host 2 つ、observer | CI の `ble-sim.yml`。その container の中で `scripts/ble-sim/run.sh <west workspace>`（準備と、新しい snapshot の取り方は header にある） | 出力が `scripts/ble-sim/test/snapshot.log` と等しい |
| どちらかの dongle を、double-tap 無しで flash する | canon: `./scripts/flash-dongle.sh <image.uf2>`（どの directory からでもよい。名前は `<device>.uf2` か `<device>-*.uf2`。`*_RESET*` の image には `--reset`。`--dry-run` は確かめるだけ） | 最後の行が `DONE <device> ... sha256=<the build summary's 12 hex>`、exit 0 |
| sprite room を空にする | `./scripts/build.sh --reset`、それを flash し、1 回起動させてから、いつもの image をもう一度 flash する | logging の image では `sprite room: N pages erased at boot in N ms`。port は、flash の約 11 s 後に戻る（2026-12-24） |
| dongle を見つける | canon: `python3 scripts/dongle.py list`。Prospector Dongle の port だけなら `python3 tools/beacon_port.py port` | それぞれの dongle が `/dev/cu.*` の port と `port free` とともに出る |
| 装置がどの image を動かしているか | canon: `python3 scripts/dongle.py check` | USB につながった装置のそれぞれに `current` |
| log を読む | canon: `python3 scripts/dongle.py log prospector imprint_dongle --seconds 130 [--grep RE] [--out FILE]` | 下に挙げる行が、それぞれ時刻と装置の後に出る |
| Prospector の画面を見る | canon: `python3 scripts/dongle.py shot --out <scratch>/shot.png`、または `python3 tools/beacon_port.py shot --out <scratch>/shot.png`。その後 PNG を Read する | stdout に PNG の path、stderr に `280x240 in N bands, CRC-32 ok` |

- **flash が `no bootloader volume` か `went away before the copy` で終わったら、止まって
  canon の規則に従う**（canon の CLAUDE.md の Debugging の節、`flash-dongle.sh` の header）。script は
  latch の `~/.cache/zmk-canon/flash-dongle.latch` を書き、run が `DONE` で終わるか Mac を再起動するまで、
  Imprint Dongle と half を拒む。latch を手で消すことは決してしない。Prospector
  Dongle はキーボードではないので、決して拒まれない。
- `dongle.py log` は 115200 だけを使い、dongle が再起動しても追い続ける（flash の前に始めれば、boot
  log が取れる）。キーの event の行は、`--raw` が無ければ落とす。`shot` のコマンドは、どちらも 2400、次に
  115200 を設定し（dump: [src/screen_dump.c](src/screen_dump.c)）、git の work tree の中の path をすべて拒む:
  絵には再生中の sprite が写り、sprite room のものも例外ではない。`dongle.py shot` は、ほかの
  process が持っている port も拒む（log を読むものを止める）。`beacon_port.py` はそれを見ないので、
  dump が確認で落ちる。
- `docs/screen.svg` は、sprite の無い画面を、`src/hp_bar.h`、`src/hp_bar.c`、
  `src/prospector_screen.c` の数値から描いたもの: それらを変えたら、図も一緒に変える。shield の LVGL の設定か
  panel の大きさを変えたら、harness の写し（`scripts/harness/screen/autoconf.h`、
  `scripts/harness/screen/zephyr/devicetree.h`）も変える。
- `--logging` は、port が開くまで、boot log を 4 KiB の CDC の ring に持つ（起動の 70 s 後にも boot
  log の全体が残っていた。ZMK の 1 KiB では途中で切れた、実機 2026-09-29）。遅れて開くと、最も古い
  4 KiB が先に出る: uptime の時刻を確かめる。
- build の directory（`$ZMK_WS/ws/build/<image name>/`。canon では
  `~/.cache/zmk-canon/cfgrepo/build/<image name>/`）ごとに、次のものがある: `build.log`（west の出力。末尾に
  FLASH/RAM）、`zephyr/.config`、`zephyr/zephyr.dts`、`zephyr/zmk.map`（何が、どの順で link されたか）、
  `zephyr/zmk.elf`。sprite build のものには sprite が入っている。そこから決して表示してはならないものは、
  「Privacy」にある。
- 害の無い警告: `Deprecated symbol KSCAN is enabled` は、どの build にも出る。`prospector` の build には、`The
  choice symbol SETTINGS_NVS ... no symbol ended up as the choice selection` も出る。board の
  defconfig がそれを選ぶが、そこでは settings が無効だからである。shield の `=n` では消えない。corne_left は
  settings が有効で、この行は出ない（2026-11-08）。

status の log の行と、その正常な値は、README の「The serial port」の表にある。
README が述べていないことは次のとおり:

- 1 分ごとの行は、起動の 1 分後から出る。`CONFIG_BEACON_LOG_LEVEL_WRN=y` は、それとほかのすべての INFO の行を
  image から外す。
- observer: passive scan で 1 分に 264-280 個の payload（実機 2026-09-29。その前の active scan では
  239-269）、2026-11-16 には 285、2026-12-24 には 272-282、上限は 300（`BEACON_PAYLOAD_INTERVAL_MS` ごとに
  1 個）。`0` は、キーボードが範囲の外にいるか電源が切れているか、両端の build の payload の version か
  `CONFIG_BEACON_CHANNEL` が違うことを示す: 2 つの `.config` を比べる。restart として数えるのは、間が
  `KEYS_GAP_MS`（1 s）以下の payload どうしで、押下の数が
  `KEYS_DELTA_MAX` より大きく離れたときだけ: すばやい再起動か、同じ channel の 2 台目のキーボードである。
  それより長い間（転送のための scan の停止、flash のし直し）の後では、counter は新しい基準から始まるだけで、
  その間の押下は数えない。flash し直した Imprint Dongle による 182 の跳び（2026-09-29）は、
  この規則の前のもの。
- broadcaster: update は変わった payload のことなので、触っていなければ 1 分に 0 が正常である。その
  keystrokes と observer の keystrokes は、observer の scan が止まっている間を除いて、同じように増える。
  modifiers confirmed は、payload に届いた hold を数える（親指の tap は入らない）。
  `zmk: Advertising failed to start` は、選択中の profile でない host が接続するたびに 1 回出る。そのとき
  `restart_zmk_adv()` が、ZMK にもう一度
  advertise させる（[src/status_broadcaster.c](src/status_broadcaster.c) の header）。ZMK が
  `connected()` の外で advertising を更新するようになれば、この関数は消してよい。simulation では、どの接続でも
  1 回目の試みで足りた（2026-12-23）。
- 画面: 60 s の後に `stale`（灰色）。5 分待たずに、画面が消えてまた点くのを見るには、`./scripts/build.sh
  prospector --kconfig CONFIG_BEACON_SCREEN_OFF_AFTER_S=20` で build する（1 秒の fade の後、
  00:00:21.0 に消え、次の押下で点いた。log と目で確認、実機 2026-10-04。2026-12-24 にも見た）。

sprite、その転送、起動についての行:

- sprite。pack を再生している間、60 s ごとに次の行が出る。`sprite N decoded (N us avg, N us max), N presses
  for N key steps and N frames dropped, N invalidated, N renders of N ms in 60 s, speed 75%, side N after N
  switches, lvgl pool N allocated, N max, of N`。
  - decoded は、inflate した picture の数（picture がもう canvas にある frame は、何も decode しない）。side
    1 は背面の view（キーボードで modifier を hold している）、switches はその 1 分に side が変わった回数。
    押下 × 8 = key steps + frames dropped で、分の境目をまたいで queue に残った分だけずれる。renders は、
    panel が見せたもの（LVGL は invalidation をまとめる）。
  - 1 回の render は 27-51 ms、picture の inflate は 1,000 pixel あたり 0.4-0.6 ms かかった（実機
    2026-10-06）。
  - pool の最大は、sprite の block より 3,824 B 上、`shot` 3 回の後では 3,852 B 上だった（2026-12-24。
    2026-09-27 と 2026-10-06 には 4.9 KB）。HP が 5 以下になると、LVGL はバーを layer を通して描き、最大で
    0.9 KB 増える（64-bit の host で測ったもので、実機ではない）。どちらも、8 KiB の予備に収まる。
  - 画面が暗い間、tempo とキーの押下は何も decode しない。もう一方の side への切り替えと、受け取った pack は、
    暗い間も decode する。
- receiver。転送ごとに出る: `connected`、`scan paused (0)`、
  `parameters: interval 12 latency 0 timeout 400`（約 1 秒後: central が 15 ms を受け入れた）、
  `begin: N bytes expected, N pages erased in N ms (0)`（1 page 約 220 ms）、
  `end: N of N bytes, flash N ms (0), result 1`、`disconnected: reason 0x13, N of N bytes`、`scanning`、
  `advertising, connectable, every 1022 ms`。sprite の `sprite WxH ...` と `sprite as ...` の行は、
  `end` より前に出る。
  - `result`: 1 は表示した、2 は短い、3 は pack でない、4 は表示していない（player が拒んだか、display
    queue が時間内に表示を始めなかった）、5 は flash の error、6 は切断。
  - データは 24 kB/s で動き、pack は全体で 1 KB あたり約 0.1 秒かかる（実機 2026-10-12）。
  - 拒否と失敗: `begin refused: 8 erases in 24 hours`。`flash error N after N bytes, the transfer ends`。
    `the central stayed too long, disconnecting it (0)`、続いて `disconnected: reason 0x16`。
    `the display work queue refused the item (N)`（display が始まる前の BEGIN）。
    `the display work queue did not answer in 1000 ms`。
- 1 回だけ出る: `scanning`、`advertising, connectable, every 1022 ms`、`sprite room: a whole pack` か
  `no pack`、`sprite WxH, N bpp, N colours, N pictures, N frames, side N of N, N bytes of the lvgl pool for
  canvas and dictionary` と `sprite as WxH (N.NNx) from a N byte pack`（pack を受け取るたびにも出る。
  何も再生していなければ `sprite: none`）、`<uart>: 1200 baud touch, rebooting into the bootloader`、
  `screen dump: N bands, N bytes in N ms`（`shot` のたびに出る）。
  - `sprite: pack refused, <why> (N bytes readable)`: 開けなかった pack。`sprite: pack dropped, <why>`:
    再生中に picture が壊れた pack。その転送の `result` は 1 のままで、room の pack は CRC-32 では完全なので、
    起動のたびに、その picture までまた再生する。どちらの後にも、埋め込んだ pack が再生されるか、
    何も再生されない。

## 不変条件

### serial port と bootloader

- **flash するつもりが無ければ、dongle の serial port を決して
  1200 baud に設定しない。** その速度を設定するプログラム（serial monitor、`stty`）は、どれでも、Prospector
  Dongle と、canon の Imprint Dongle と half を、
  UF2 bootloader に再起動させる（[src/bootloader_on_1200_baud.c](src/bootloader_on_1200_baud.c):
  `bootmode_set()` の後に warm reboot をする理由）。2400 は screen dump を始める。どちらも、class
  driver が装置ごとに 1 つだけ持つ速度の callback を通り、それを持つのはそのファイルである。この
  option は何にも依存せず、`SERIAL`、`USB_CDC_ACM`、`RETENTION_BOOT_MODE` を select する。だから、CDC ACM の
  port が無い build や、board の retention が無い build は、入口を黙って外す代わりに、Kconfig で止まる。
- **両方の dongle を同時に bootloader に入れることも、canon の `flash-watch.sh` /
  `flash-reset.sh` が動いている間に bootloader に入れることも、決してしない。** この 2 つの script は、
  `INFO_UF2.TXT` が XIAO を名指しする最初の volume を Imprint Dongle のものとみなし、そこに
  `imprint_dongle.uf2` か `imprint_dongle_RESET.uf2` を写す。どちらの dongle の bootloader も、そういう
  volume である。`flash-reset.sh` の settings reset は、Prospector Dongle のためのものではない: sprite
  room を空にするのは、この repo の `--reset` の image だけである。
- `CONFIG_USB_DEVICE_PRODUCT="Prospector Dongle"`（shield の conf）を保つ。`tools/beacon_port.py` は、
  これで装置を見つける（`PRODUCT`）。canon の `dongle.py` と `flash-dongle.sh` も、canon の firmware
  stamp が無い image では同じで、この repo 自身の build もそれに入る（VID/PID は ZMK の既定で、Imprint
  Dongle のものとも同じ。`/dev/cu.usbmodem*` の名前は USB の位置で決まる）。変えるときは、`PRODUCT` と
  canon の `DEVICES` の表（`scripts/usb_devices.py`）も一緒に変える。
- CDC ACM の port は、ちょうど 1 つに保つ: okay の `zephyr,cdc-acm-uart` の node は、1 つごとに USB の
  serial の機能を足す。host の道具は装置の最初の port を開き、port が 2 つあったときは、canon の以前の
  flash の script が壊れた（canon #219、実機 2026-09-26）。shield は board の
  node を使う（[prospector.overlay](boards/shields/prospector/prospector.overlay)）。ZMK の `zmk-usb-logging`
  snippet は、2 つ目の port を足して log をそこに移す（source を読んだだけで、build していない）。
- screen dump には、version を持つ独自の形式があり、[src/screen_dump.c](src/screen_dump.c) の
  header が定義している。形式を変えるときは、そこの `DUMP_VERSION` を上げ、同じ commit で
  `tools/beacon_port.py` の `DUMP_VERSION`、`BYTE_ORDERS`、`ERRORS` を変える。もう 1 つの読み手である canon の
  `dongle.py shot` は、canon の pin bump と一緒に変える。
- dump は、CDC ACM の port を独占する必要がある。`src/screen_dump.c` は、serial の shell、mcumgr、console の
  入力、Bluetooth monitor、minimal logging がそこに載っていないことを assert する。UART を使う
  Zephyr の機能がほかにあれば、それにもそこで assert を足す。
- どちらの USB の queue のことかを書く。queue は 2 つある。`USB_WORK_Q`（thread usbworkq）は USB
  stack のもので、CDC ACM driver の送信と UART の callback を動かす。nRF USBD driver のもの（thread
  usbd_workq）は、速度の callback を動かす。

### payload と broadcaster

- **payload はこの module 独自の layout で、version 3 である: magic `VB` の下の 10 byte で、どの
  byte にも書き手と読み手がある**（[src/status_payload.h](src/status_payload.h)。version 2 は canon t-xe2q、
  2026-11-16。version 3 は channel を足した、2026-12-24）。byte の位置や意味、または長さを変えるのは、新しい
  version byte と一緒にだけ行い、両端と、`scripts/harness/status-payload/harness.c` の byte の順を、1 つの
  commit で変える。observer が受け取るのは、自分の channel の、自分の version と長さの payload だけで、
  ほかには誤った数値を出さず、データ無しと表示する。そのとき 3 つの pin も一度に動かし（「この
  repo は何か」）、draft の release を publish する（「Build」）。field を足すのは、その読み手と同じ
  commit でだけにする: 何も読まない byte は、実機で確かめられない。
  - channel（`CONFIG_BEACON_CHANNEL`、0 から 255、既定は 0）は、互いに範囲内にある 2 台のキーボードを分ける。
    t-ogura/prospector-zmk-module のように、0 に「すべての channel」という意味を決して持たせない: 既定のままの
    2 台のキーボードが混ざってしまう（2026-12-23 の決定）。
  - t-xe2q までの layout は、t-ogura/prospector-zmk-module v2.2.3 の、magic `AB CD` と version byte
    `0x22` の下の 26 byte だった。この module は、そのうち電池、active な layer の番号と名前の最初の 4 byte、
    キーの押下の counter（その layout の `wpm_value` に入れる）、modifier を書き、layer のほかはすべて読んだ。
    keystrokes、modifier、central 自身の電池は、新しい version なしに、それぞれ別の 1 byte を転用していた。
  - あの magic は二度と使わない: t-ogura/prospector-zmk-module の scanner は、`FF FF AB CD` の下の 26 byte
    以上の manufacturer data を、何でも自分の layout として受け取る。version は表示するだけで、
    確かめない（その `src/status_scanner.c` と `src/scanner_core.c`、v2.2.3、2026-11-16 に読んだ。既定で無効の
    channel filter は別）。だから、その下に別の layout を置くと、範囲内のほかの人の
    Prospector に誤った値が出る。
  - わざと入れていないものは 2 つ。1 つは、active な layer とその名前: この module のどの画面も
    layer を出さず、canon の keymap は、何も読まない field のために `display-name` を 4 文字以内にしていた。
    もう 1 つは、充電の状態: ZMK 4dd95d78 が central に伝えるのは peripheral の電池の水準だけで、
    電源のことは伝えない。central が知っているのは、自分の `zmk_usb_is_powered()` だけである。
  - advertisement の AD は manufacturer data だけである。t-xe2q までは、
    t-ogura/prospector-zmk-module が送っていたとおり、Flags `0x06`（general discoverable、BR/EDR
    無し）が先頭にあった。接続できない broadcaster には、Flags は要らない（Core Specification Supplement、Part
    A、1.3）。
- broadcaster、payload、それらの Kconfig を変える merge の前に、canon の `imprint_dongle` がそれに対して
  build できなければならない。check build は、標準の central と、split でない標準のキーボードで
  `src/status_broadcaster.c` を compile し、どちらも central 自身の電池を左の byte に入れる。canon の
  dongle には、canon の patch、2 つの peripheral、`BEACON_OWN_BATTERY_NONE` がある。CI の `consumer` の
  job は、image を変えうるすべての pull request でこれを build する。手で
  build するのは（「デバッグと装置の操作」の表）、`--logging` の image か flash する image のときである。
- `CONFIG_BT_EXT_ADV_MAX_ADV_SET` は、module の既定で 2 になる。set の 1 つは ZMK の advertising に、1 つは
  broadcaster に使う。それより少なく設定した利用者は、`BUILD_ASSERT` で止まる。
  `CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING` が無くても、失敗するものは無く、peripheral の電池の
  byte が 0 のままになる（`BEACON_OWN_BATTERY` が名指しする byte には、それでも central 自身の水準が入る）。
  これは意図したものである（ファイルの header: キーの押下と modifier はこの option が無くても動き、
  Bluetooth の host を受ける central は、zmk#3522 のために外したままにすることがある）。
  zmk-vfx-lantern のほうは、この option を assert する。
- broadcaster の listener を、ZMK の listener より前に保つ: hold-tap や
  combo が捕まえる前に押下を数えられるのは、ZMK が listener を link の順に呼び、module の object が先に
  link されるからである（もう一度 raise された押下: [src/status_broadcaster.c](src/status_broadcaster.c)）。
  ZMK を bump した後は、次の 2 つを確かめる:
  - broadcaster の build の directory（canon の `imprint_dongle`、またはここの `corne_left` と
    `reviung41`）で、`grep -A1 '^ \.event_subscription$' zephyr/zmk.map | grep -o '([a-z_]*\.c\.obj)' | head
    -1` が `(status_broadcaster.c.obj)` を表示する（2026-09-29。corne_left は 2026-11-08、reviung41 は
    2026-11-09）。
  - `app/src/physical_layouts.c` と `app/src/split/central.c` は、system work queue の上で押下を
    raise するときに、`k_uptime_get()` で時刻を付ける（4dd95d78 で読んだ、2026-12-23）。broadcaster は、
    数えた最も新しい押下より古いものを、もう一度 raise されたものとみなす（`key_state_press()`、
    src/key_state.c）。
- `MOD_CONFIRM_MS`（src/key_state.c、200）を、canon の親指のキーの tapping term より短くしない。親指のキーは
  ZMK の `&mt` で、既定の 200 ms と `hold-while-undecided` を使い（canon の `config/imprint.keymap` と
  `config/behavior_macros.h`）、キーを押した時点で modifier を押す。これより短くすると、
  それより長く続いた親指の tap が payload に届き、sprite の向きを変えてしまう。
- **電池の byte: `BEACON_OWN_BATTERY` が名指しする byte には central 自身の水準、残りの byte には
  peripheral の水準が slot の順に入る**（canon t-r9dt、2026-11-09。それまでは slot 0 と slot 1 で、central
  自身のものは決して入らなかった）。peripheral が 2 つ以上ある split の central では、この choice の既定は
  NONE になり、canon の Imprint Dongle（2 つ）は前のままになる: その `.config` には
  `CONFIG_BEACON_OWN_BATTERY_NONE=y` があり、ZMK 自身の電池の event への subscription は
  build されない（canon の `--module` の build、2026-11-09）。ZMK は、どちらの電池の event も
  `CONFIG_ZMK_BATTERY_REPORTING` があるときだけ定義する。broadcaster の `#if` はそのためにある: `#if` が
  無かったとき、この option の無い broadcaster は link に失敗した（`undefined reference to
  zmk_event_zmk_peripheral_battery_state_changed`、corne_left、891cf17、2026-11-09）。`#if` があるので、
  Reviung41 はこの option が無くても build でき、subscription はキーと modifier のものだけになる。

### Kconfig と shield

- **画面の source や option は `BEACON_SCREEN` で gate する。** `SHIELD_PROSPECTOR` では決して
  gate しない（canon t-r9dt、2026-11-09 までは、shield の symbol が source と 3 つの option を
  gate していた）。ZMK の `ZMK_DISPLAY_STATUS_SCREEN_CUSTOM` だけでも、決して gate しない。
  broadcaster のためにこの module を pin したキーボードは、ほかの module の custom な status
  screen（nice!view のもの）を動かすことがある。そこで ZMK の choice で gate すると、2 つ目の
  `zmk_display_status_screen()` が link される（コードを読んだだけ）。`BEACON_SCREEN` は、`BT_OBSERVER`、
  label、bar、unscii 16 を select する。
- shield の `Kconfig.defconfig` は、Zephyr、LVGL、この module の symbol に、`configdefault` で既定を与え、
  `config` では決して与えない: 2 つ目の定義は、その `if SHIELD_PROSPECTOR` を option の依存に OR するので、
  prospector では依存が決して失敗しなくなる（canon t-r9dt の review が見つけた）。choice は例外である。だから
  display を無効にした prospector（`--kconfig CONFIG_ZMK_DISPLAY=n`）は、画面、dump、receiver、
  observer の役割、LVGL、display の driver がすべて無効の状態で build できる（FLASH 86,896 B、RAM 27,804 B、
  2026-12-23）。
- backlight は、devicetree の chosen `beacon,backlight` が名指しする LED である。その chosen が設定する
  `BEACON_BACKLIGHT` が、`src/backlight.c`、明るさ、画面を消すまでの時間を gate する。chosen の無い
  display では、それらの無い画面を build する（build したのは 2026-12-24。ほかの
  display で動いたことは無い）。LED を番号で決して選ばない: board にも `pwmleds` の node があり、
  shield のものはそこに merge される。#149 までは LED 0 が board の反転した 50 Hz のもので、明るさ 80 が、
  panel を時間の 20 % だけ点けていた。
- Kconfig の symbol を消すか改名するときは、それを設定しなくなる canon の変更と一緒に行う: Kconfig は、
  定義の無い symbol への代入で止まる（canon の `config/prospector.conf` と `BEACON_SPRITE_FILL`、
  2026-09-29）。
- `CONFIG_ZMK_BLE=n`（shield の conf、[src/status_observer.c](src/status_observer.c) が
  assert する）を保つ: これは、`bt_enable()` を呼ぶ ZMK のコードと、ZMK の接続できる
  advertisement を取り除く。Zephyr は scan を 1 度に 1 つしか動かさないので、split の central では、
  observer の scan か half のための scan のどちらかが何も聞けなくなる。observer が Bluetooth を起動して
  passive に scan し、sprite receiver は自分で advertise する（[src/ble_receiver.c](src/ble_receiver.c)）。
  `BT_LE_SCAN_*` の helper では決して scan しない: helper は `FILTER_DUPLICATE` を設定し、どの address も
  1 回しか報告されない。

### sprite receiver と sprite room

- receiver が flash を消去し書き込むのは、control の callback の中、つまり central が
  response を待っている間だけである。response を求めない control への書き込みは無視する: data の callback から
  page を書くと、その間にもデータが届き、装置が固まった（2026-10-05 に 2 回、原因は調べていない）。
  消去か書き込みに失敗すると、その BEGIN か COMMIT を 0x0e で拒み、転送を終える。
  起動時の消去（`CONFIG_BEACON_SPRITE_ROOM_RESET_ON_START`）は、Bluetooth が起動する前に走る。
- `SOC_FLASH_NRF_PARTIAL_ERASE` を保つ（option が select し、[src/sprite_room.c](src/sprite_room.c) が
  assert する）: 分割しない消去は 1 page 約 86 ms かかるので、約 46 page を超える消去は、4 s の supervision
  timeout より長くなる（2026-10-06）。分割すると 1 page 約 0.22 s かかるが、link は保たれる。link の buffer と
  interval の `Kconfig` の既定は、2026-10-05 に測った（canon t-fvqx）: 251 byte の PDU、buffer 10 個、
  15 ms では、データを約 75 kB/s で RAM に受け、Zephyr の既定では約 4 kB/s だった。
- **24 時間に BEGIN 8 回という割り当てを保つ**（`ERASES_A_DAY`、0x11 で拒む。RAM にあり、再起動で消える）。
  BEGIN のたびに room の最初の page を消去し、pairing が無いので範囲内の誰でも BEGIN を送れる。だから、
  この割り当てが、その page の摩耗に上限を付ける。空の page の消去を飛ばすことは、代わりにならない: 4 byte と
  END だけで、また消去が要る page になる。pairing をしないことと、1 秒に 1 回の advertisement は、
  ユーザーの選択である（canon t-ky5n: おもちゃで、1 日に 1 回入れ替える）。
- 接続の 2 つの上限の大小を保つ: `LINK_IDLE_S`（30、受け入れた BEGIN まで）は、sender の
  `connectSeconds`（20）より大きく、画面が灰色になる 60 s（`STALE_AFTER_MS`）より小さくする。
  `LINK_TRANSFER_S`（150、BEGIN から END まで）は、sender の `transferSeconds`（120）より大きくする。
  `drop_link()` は、`disconnected()` と同じ system work queue の上で動くので、2 つが同時に
  `current` を使うことは無い: 別の queue に移さない。
- central が接続している間は scan を止める: 止めないと、新しい 30 ms の link が、約 30 回の接続に 1 回、
  始まりで切れた（実機、2026-10-06）。
- sprite room は、shield の overlay の `sprite_partition` で、0x80000-0xdffff（384 KiB。その上に
  UF2 bootloader の staging がある）。`code_partition` から切り取ったもので、`code_partition` は
  0x80000 で終わる（356 KiB）: room に届く image は linker が止める。埋め込む pack が使えるのは、
  code の残りである（「Build」の「大きさ」: receiver があれば約 80 KB）。ZMK の bump であふれたら、
  room を縮める前に、logging の build で埋め込みの sprite を外せる。ユーザーの collection の pack は、どれも
  room に収まる。最大は 319 KB で、縮めるときの下限になる。player は room をその場で読むので、partition は SoC
  自身の flash になければならず（`src/sprite_room.c` が assert する）、BEGIN は消去の前に
  sprite を止める（[src/sprite.c](src/sprite.c)）。拒まれた BEGIN では、sprite は再生を続ける。`--reset` は
  room を空にする。receiver の無い build は、自分の overlay で room を code に返してよい（README の「Then, as
  you want them」）。そのとき 0x80000 を越える image は、room の pack を上書きする。
- receiver の protocol か report を変えるのは、新しい
  `REPORT_VERSION`（[src/ble_receiver.c](src/ble_receiver.c)）と一緒にだけ行い、sender の `Report` と
  `Transfer`（tools/sprite-sender の `SpriteSenderCore`）も同じ変更で変える: sender は、別の version の
  report を拒む。拒む理由を新しく足しても、command と report の byte が同じなら、version はそのままにする。

### 画面と sprite

- LVGL に触るのは、ZMK の display work queue の上でだけにする（`LV_USE_OS=0`）: scan の callback は BT RX
  queue で動き、spinlock の下で写すだけである。画面は
  `lv_timer` から状態を読む（[src/prospector_screen.c](src/prospector_screen.c)）。display
  driver の呼び出しも同じ: 1 回の flush は複数の SPI の転送で、[src/screen_off.c](src/screen_off.c) の
  blanking の command が、その間に入ってはならない。
- `CONFIG_ZMK_DISPLAY_BLANK_ON_IDLE` を無効に保つ（この panel では、ZMK の既定も無効）: ZMK の activity が
  active に戻るのは、装置自身のキー、sensor、pointing の event のときだけである。だから、有効にすると、
  キーの無い装置は起動の 30 s 後に blank したまま戻らず、display の tick も止まって、すべての
  `lv_timer` が一緒に止まる。代わりに [src/screen_off.c](src/screen_off.c) が、
  キーボードのキーの押下を基準にして画面を消す。[src/prospector_screen.c](src/prospector_screen.c) は、この
  option が無効であることを assert する。
- `CONFIG_ZMK_DISPLAY_WORK_QUEUE_DEDICATED=y`（shield の conf、`src/prospector_screen.c` と
  `src/screen_dump.c` が assert する）を保つ。画面が動いたことがあるのは、その queue の 16 KiB の
  stack の上だけで、system work queue の 3 KiB の上では無い。後者では、dump がキーの scan も止める。
- LVGL の widget と font は、使うものをすべて明示的に有効にする: ZMK は `LV_CONF_MINIMAL` を imply し、
  `CONFIG_LV_USE_*` の無い widget を使うと、Kconfig ではなく link で失敗する（HP バーのものは
  `BEACON_SCREEN` が select する）。カタカナの font はこの module のもの（`src/font_pkmn.c`、
  `BEACON_HP_BAR_NAME_ROW` のときに build される）で、その行は unscii 16 の行より高く、
  `BEACON_HP_BAR_BOX_H` がその header に従う（hp_bar.h）。
- **画面の見た目は、ユーザーが panel の上で選んだ: 頼まれたときだけ変える。**
  - layout: 12 の案のうちの 1 つ（canon t-er81）。名前はバーの上の中央で、下に空きがある（canon t-rq9h、
    2026-10-26。それまではバーの下だった）。長い名前は切れ、それは 2026-09-28 に受け入れた。
  - カタカナの線は、pkmn の dot より 1 px 太くする（`BOLD_PX`）: 2 px は、unscii
    16 の横では細く見えた（#45）。
  - sprite の idle の tempo（`SPRITE_CLOCK_SPEED_PCT`、75 %、src/sprite_clock.h）、`FRAMES_PER_PRESS`（8）、
    `KEY_GRACE_MS`（0.2 s。どちらも src/sprite_clock.c）: 100 と 50 %、1・2・4 frame、
    1 s を試した後に決めた（canon t-7c05、2026-09-29）。
  - 明るさは 20（`CONFIG_BEACON_BACKLIGHT_BRIGHTNESS`、2026-12-24）: 80 は少し明るすぎて見えた。
- pack の名前は、UTF-8 で最大 15 byte で、printable ASCII か
  `sprite_pack.KATAKANA_RANGES` のどちらか一方の文字だけで書く。混ぜることは決してしない。
  `check_name` は書き手の規則（変換は build の中と sender の中で動く）で、canon の `sprite-name.py` と
  sender の `SpriteName` は、その範囲に収まらなければならない。名前を理由に pack を拒む読み手はいない:
  装置は規則をもう一度当て（`name_font()`、src/hp_bar.c）、ほかの名前なら行を空のままにする。
  - `KATAKANA_RANGES` の写しは 2 つある: `src/font_pkmn.h` の `BEACON_FONT_PKMN_RANGES` は、
    `tools/pkmn_font.py` が font と一緒に書くので、範囲を変えたら（それぞれ 3 byte になる U+0800 から
    U+FFFF だけ）、もう一度動かす。`SpriteName.katakanaRanges` は、`tools/test_sprite_pack.py` が比べる。
  - 15 byte は 4 か所にある: `SPRITE_PACK_NAME_LEN`（src/sprite_pack.h）、
    `NAME_BYTES`（tools/sprite_pack.py）、`SpriteName.maxBytes`、`scripts/build.sh` の
    `--sprite-name` の確認。
  - どの GIF がどの名前になるかは、`tools/name_dictionary.py` の規則が決める（canon t-rq9h）。ユーザーが
    決めた規則で、表示できるならカタカナ、できなければ英語名を、切らずに使う。GIF の番号で引き、英語名は先に
    `fold_english` で畳む（ユーザーの以前の ASCII の名前の表にあった 3 つの規則、canon t-c03v）。sender と
    `sprite_fetch.py` は、番号に fallback するだけである。
  - canon の `assets/sprite-name.py` は、そのファイルから `read_names`、`sprite_name`、`DictionaryError` を、
    `sprite_pack.py` から `NAME_BYTES` を import する: どれを改名しても、canon の sprite build が壊れる。
- sprite pack の形式を変えるのは、新しい magic（`SPK1`、tools/sprite_pack.py と
  src/sprite_pack.h を一緒に）と一緒にだけ行う: player は、知らないファイルを誤って描く代わりに拒む。
  layout と、pack を開くときの規則は、`tools/sprite_pack.py` の docstring にある。装置（`src/sprite_pack.c`、
  `src/inflate.c`）、道具の読み手、その 2 つを比べる `scripts/harness/sprite-pack/check.py` の case は、
  一緒にそれに従う。変換が決して書かないものだけを拒む規則には、新しい magic は要らない。
- `src/inflate.c` は、zlib の puff を変えたもので、`MIT AND Zlib` の下にある: puff の notice はそのまま残す。
- sprite を画面の最初の子に保ち、画面を layer を通して render することは決してしない（`opa_layered`、
  transform、blend mode、bitmap mask）: `blit()` は display buffer に書き込み、
  画面の塗りがその前に終わっていることに頼っている（[src/sprite.c](src/sprite.c)）。描くのは
  RGB565 だけなので、sprite build には `LV_COLOR_DEPTH_16` が要り、pool の大きさのために
  `LV_Z_MEM_POOL_SYS_HEAP` が要る（どちらもそこで assert する）。
- LVGL の pool の大きさは、shield の
  [Kconfig.defconfig](boards/shields/prospector/Kconfig.defconfig) で決め（sprite があれば、receiver も含めて
  64 KiB、無ければ 48 KiB）、`.conf` では決して決めない: conf の行は、利用者のものも、両方を
  1 つの大きさに固定してしまう。player が持つのは、1 pixel あたり最大 2 byte（canvas と dictionary）。
  pack の前に GIF をそのまま再生していた LVGL の gifdec は、88 KiB の pool を必要とし、logging の sprite
  build は RAM の 89.71 % を使った（2026-10-04）。player が pool に
  8 KiB（`BEACON_SPRITE_POOL_RESERVE`）を残せない埋め込みの GIF は [CMakeLists.txt](CMakeLists.txt) が拒み、
  枠より大きいものは [src/prospector_screen.c](src/prospector_screen.c) が拒む。どちらかを超える受け取った
  pack は、開くときに拒み、埋め込みの sprite に戻すか、何も表示しない。
- panel の SPI は、SPIM3 の 32 MHz で、pin は high drive（overlay）。controller の ST7789V2 の data
  sheet が許す 62.5 MHz（16 ns）に収まる（V1.0、44 ページ。ST7789V の 15 MHz は別の chip のもの）。1 回の
  render は約 43 ms で、16 MHz では 63 ms だった（実機 2026-09-28）。panel に noise が出たら、README の「The
  panel's clock」のとおり、利用者の `config/prospector.overlay` で、Actions の経路では `extra_overlay` で、
  `mipi-max-frequency` を 16 か 8 MHz に下げる（どちらも試していない）。

### 実機の記録（hardware record）

ここと task の本文にある、実機についての主張には日付を付ける。README には付けない（利用者のものである）。
確認をやり直すのは、最初の結果が失敗かあいまいだったときだけにする。この記録は、何がいつから動いているかと、
数値がどこにあるかを述べる。

- Prospector Dongle は、beekeeb のはんだ付け済みの製品（APDS9960 は無く、touch panel は配線されていない。Seeed
  XIAO nRF52840 Sense、Adafruit UF2 bootloader 0.6.1）で、この shield が動いたただ 1 台である。shield の
  display と USB の値は、canon が t-ogura/prospector-zmk-module v2.2.3 で実機で使っていたもの（canon の
  2026-09-26 の `config/prospector_scanner.conf`。このファイルはもう無い）。
- observer は、2026-09-26 からキーボードの電池をその装置に表示している。broadcaster は、2026-09-27 から
  canon の Imprint Dongle で advertisement を送り、t-ogura/prospector-zmk-module のものを置き換えた。Imprint
  Dongle は、USB 給電の split の central で、peripheral が 2 つあり、Bluetooth の host は無い。ほかの
  central では動いたことが無い。
- payload: version 2 は 2026-11-16（両方の dongle に、e1edfe0 の canon の `--module --logging` の image）、
  version 3 は 2026-12-24。両端の version か channel が違うと、`0 status payloads in 60 s` と灰色の
  `--/100` になった（2026-11-16、2026-12-24）。両方が同じなら、電池、キーの押下、modifier は両端で一致し、
  failed は 0、start failures は 0、counter の restart は 0 だった（数は「デバッグと装置の操作」の
  observer）。2026-12-27 には、version 2 のままの Prospector Dongle が、version 3 の Imprint Dongle の横で
  `--/100` を表示し、canon が pin した image を flash すると、電池の表示が戻った。
- 1200 baud の入口: Prospector Dongle では 2026-09-26 から。canon が t-ogura/prospector-zmk-module に当てた
  patch（canon #219）で、`src/bootloader_on_1200_baud.c` はそこから来た。canon の half では
  2026-10-19 から（canon t-y6dz。2026-12-24 にも確かめ、17 s 以内に戻った）。
- 画面: 図の値を描く test の image での装置の dump は、`docs/screen.svg` と等しい。違いは丸い角の
  smoothing だけで、122 pixel、最大で 255 のうち 28（2026-12-24）。余白のうち 2 つは、panel を見て決めた:
  端から 2 px の枠は、panel の丸い角で隅が欠けた。`HP` とバーの間の 8 px は、つながって見えた（69211b5、
  8x16 の unscii で。どちらも 2026-09-28）。
- chosen の LED での backlight（#149）、2026-12-24: fade はなめらかで、暗い画面は暗い。それまでは、
  panel は暗くなる前に 1 度明るくなり、暗い画面が光っていた。
- 埋め込みの sprite は、2026-09-29 からキーの押下で step している。LVGL 自身の transform は、1 回の render
  105 ms のうち約 70 ms を使った（2026-09-27）。`blit()` があるのはそのためである。
- BLE で sprite room に入れる sprite: 2026-10-12 から（転送の数値は「デバッグと装置の操作」の receiver）。
  pack は、BEGIN の後、1 KB あたり約 0.1 秒で表示された（2026-10-13）。毎日の入れ替えは、ユーザーの
  dotfiles の repo（canon ではない）の LaunchAgent から、2026-10-13 から動いている。2026-10-21 からは、
  入れ替えが成功するたびに、sender の `colours` をキーボードの palette に渡す（canon の CLAUDE.md）。
  2026-12-25 から 12-27 の 06:00 の run は、それぞれの pack を表示した。
- `--reset` の image は、2026-12-24 に room を空にした: port は書き込みの 10.7 s 後に戻り（ほかの image は
  2 から 3 s）、room は、いつもの image の下でも空のままだった。
- `CONFIG_ZMK_BLE` を有効にした image は、Mac に「Prospect」として advertise した（2026-09-26）。
- Actions の経路の最初の実際の run は、約 4 分かかった（2026-11-08、canon t-hkc6）。
- 実機で動かしていないものは、次のとおり。central の half（check build と確認用の repo が build する）。
  split でないキーボード（check build が build する）。central 自身の電池の byte（両方の check build が
  build する。canon の dongle は自分のものを送らない）。Bluetooth の host と並ぶ central（無線の simulation は
  host を 2 つ動かす）。電池で動く broadcaster（消費は測っていない）。nice!nano の 1200 baud の入口（確認用の
  repo が build する）。prospector shield の display のほかの display での status screen。panel の
  clock を下げる設定。beekeeb のもののほかの Prospector。template の pin での、Actions の経路の image。
  電池の取得の行が無い image（README がそれに書く `--/100` は、コードを読んだもの）。
- コードは動いたが、まだ見ていないもの: 誰かが見ている間に変わる電池の水準、receiver が拒む書き込み、30 s
  後の切断、HP が 5 以下のときの pool、以前の backlight の 50 Hz のちらつきが見えていたかどうか。

## Privacy: sprite

- **sprite の GIF は個人のファイルで、その名前は対象の名前を示す。** GIF、sprite pack、`.inc`、frame、
  preview、それらから作ったものは、どれも決してコミットしない。次のものを、この repo の commit メッセージ、
  pull request のタイトル・本文・コメント、issue、release note、文書、コードのコメント、test、workflow に、
  決して書かない（ユーザーの collection はユーザーのもので、この repo は公開である）:
  - ユーザーの GIF の path やファイル名、番号、rotation での位置、rotation の範囲や数、対象、
    sprite の名前とそのどの文字も。
  - ユーザーが表示、build、送信した sprite について見たもの、測ったもののすべて:
    canvas・ink・margin の大きさ、scale、delay、1 pixel の bit 数。GIF、pack、image の byte 数、FLASH、RAM、
    pool に占める割合。animation、picture、frame。色、`colours` の行、色が入った slot、光らせたキー。pack の
    page 数、消去・転送・decode の時間。image の hash。名前の alphabet、長さ、記号、描いた幅。
    collection の中の順位。
  - sender や sprite build の行、sprite やその転送についての装置の log の行（`sprite ...`、`begin: ...`、
    `end: ...`）。

  これらはどれも、公開の collection と照らすと、どの GIF かを絞り込める。
  rotation は毎朝次の番号に進むので（`Rotation.swift`）、日付のある事実が 1 つあれば、その後の日の
  sprite の推測も確かめられる。実機のメモには、装置がしたこと（sprite を表示した、step した、fall
  back した）を書く。ここに書いてよい数値は、log を読むときの基準になる速度や範囲（24 kB/s、1 page 約
  220 ms）、sprite の枠の数値、collection 全体の数値（数、合計、比、最大の pack）、test が自分で書いた
  GIF の数値である。
- Actions の経路が既定で取りに行く公開の元（PokeAPI の 2 つの repo、`tools/sprite_fetch.py` で
  pin してある）は、workflow と README で名指ししている（canon t-4555、2026-11-08）: 書かずにおくのは、
  ユーザーがそのどのファイルを表示しているか。
- `.gitignore` には、`*.[gG][iI][fF]` と `*.[sS][pP][kK]`（大文字と小文字を区別するこの volume では、
  `core.ignorecase` は false）と、`sprite.conf` と `names.csv` がある。後の 2 つは、
  `tools/sprite_fetch.py` が、`--out` で指定した場所の GIF の横に書く。test は自分で書いた GIF を使う。
  これを守らせるのは picture ban である（canon t-gm39、2026-11-08）: hub の reusable の
  `picture-ban`（呼び出しは `.github/workflows/picture-ban.yml`）が、名前か先頭の byte で見つけた、
  追跡された絵（GIF、PNG、JPEG、WebP、BMP）、sprite pack（`.spk`、`beacon_sprite_pack.inc`）、sprite の元か
  `sprites/` の directory を名指しする path、16 KiB 以上の binary（この repo は binary を追跡しない）のある
  pull request を落とす。同じ script は、どの clone の pre-commit hook でもある: clone ごとに 1 回、この
  clone の横にある hub の clone から、
  `bash ../.github/scripts/picture-ban-check.sh --install-hook` を動かす（hook は、その
  clone の場所が変わっていれば commit を失敗させ、入れ直し方を示す）。だから、絵は決して履歴に届かない。赤い
  pull request だけでは、絵が履歴に残ってしまう。
- 最初の項目の文章がすでに GitHub に届いていたら、GitHub が許すところでは消す。pull
  request の本文やコメントを編集し、その後、その文章を持つ古い revision を、1 つずつ pull
  request のページの編集履歴から消す: revision は、書き込みの権限を持つ誰かが消すまで公開されたままである。
  追跡しているファイルは commit で直す。ファイルの履歴には古い文章が残る。commit メッセージは、main のものも、
  `refs/pull/<n>/head` の下の pull request 自身の commit のものも、そのままにする:
  main は決して書き換えず（`commit-lint.yml`）、書き換えてもその ref は残り、canon、確認用の repo、template が
  pin している commit を動かしてしまう。pull request の ref と cache された表示の削除を GitHub
  Support に頼むかどうかは、ユーザーが決める。
- `CONFIG_BEACON_SPRITE_GIF` には、絶対 path を渡す。`build.sh --sprite` は GIF を
  `$ZMK_WS/sprite/sprite.gif` に写し、build はそれを
  `build/<image name>/modules/zmk-vfx-beacon/beacon_sprite_pack.inc` として埋め込む（build の tree だけ）。
- 名前（`CONFIG_BEACON_SPRITE_NAME`、`--sprite-name`）は、GIF の path と一緒に fragment の
  `$ZMK_WS/sprite/sprite.conf` に入れ、`-DCONFIG_...` には決して入れない: configure の step が失敗すると、
  west は cmake の command line の全体を表示する（2026-09-29 に再現した）。script が
  sprite について表示するのは、GIF の大きさと、名前が ASCII かカタカナかだけで、長さは決して表示しない。
  CMake は、大きさと frame の `Sprite:` の行を表示する。これらの行、`build.log` にあるその写し、
  `images:` にある sprite image の FLASH（pack の大きさだけ増える）は、最初の項目に当たる。
  `--sprite-conf` は、読んだ値をどちらも表示しない。`--kconfig` は `CONFIG_BEACON_SPRITE_GIF` と
  `CONFIG_BEACON_SPRITE_NAME` を拒む。どのメッセージも、path や値をそのまま返さない。この 2 つの option には
  Kconfig の依存が無いので、kconfig.py が警告でその値を表示することは決して無い（理由は help にある）: 条件は
  `BEACON_SPRITE_EMBEDDED` の既定が持つ。
- `$ZMK_WS/sprite/` には GIF と名前が、sprite build の directory（`$ZMK_WS/ws/build/<image name>/`。
  canon のものは `~/.cache/zmk-canon/cfgrepo/build/<image name>/`）には pack と名前がある: `zephyr/.config` と
  `zephyr/include/generated/zephyr/autoconf.h` には `CONFIG_BEACON_SPRITE_NAME` の値が、
  `modules/zmk-vfx-beacon/` には `beacon_sprite.spk` と `beacon_sprite_pack.inc` があり、
  image（`zephyr/zmk.{elf,hex,bin,uf2}`、`firmware/prospector-sprite*.uf2`）には pack が埋め込まれている。
  これらのファイルを表示したり、そこから貼り付けたりすることは、決してしない。sprite build の `.config` は、
  `prospector-sprite.yml` と同じように、名指しした symbol だけを grep する。
- CI が sprite を入れて build するのは、job が作る GIF と名前を使う image 1 つだけで、そこからは何も
  upload しない。`release.yml` はどちらも入れずに build するので、release が sprite を持つことは無い。
  `docs/screen.svg` は、sprite の無い画面を、作り物の名前 `SPRITE` とともに示す。`shot` が撮った絵は、決して
  repo に入れない。canon は、自分の repo の外の GIF から build し、名前は
  sender の名前の辞書かファイル名から決める（canon の `assets/sprite-name.py`）。
- カタカナの font の glyph は、block の全体（`sprite_pack.KATAKANA_RANGES`）で、
  使っている名前に合わせて切った一部には決してしない: 名前の文字から作った font は、対象を教えてしまう。test、
  文書、実機のメモには、作り物のカタカナを使う: 実機での名前の確認には、作り物の名前を送る。

## commit、pull request、fleet のファイル

- glyph: `<:code:>[(scope)]<sigil> <subject>`、
  英語（[CONTRIBUTING.md](https://github.com/akira-toriyama/.github/blob/main/CONTRIBUTING.md)、code の一覧:
  `glyph emoji`）。push の前に `glyph lint --range origin/main..HEAD` を、clone ごとに 1 回、
  `glyph hook install` と picture ban の hook（「Privacy」）を動かす。
- pull request の本文は、checklist も含めて
  `.github/pull_request_template.md` に従い（`gh pr create --body` は template を飛ばす）、最後の行を
  `SetLane-task:` の行にする。
- 無料の Actions の時間で動く公開 repo なので、pull request の gate は、決定的な
  check だけにする（`picture-ban` もその 1 つ、「Privacy」）。有料の API を呼ぶ workflow は、決して足さない。
- LICENSE は、3 つの copyright の行の下に MIT の本文だけを置き、その間に文章を入れない: 「Portions derived
  from...」の段落があると、GitHub の licensee は NOASSERTION と読んだ（canon t-4hw7、2026-11-08:
  前のファイルは 71 %、今のものは 100 % MIT）。どの部分が何から来たかは、README の「Credits and
  license」にある。
- fleet が管理していて、ここでは決して編集しないもの（akira-toriyama/.github の fleet-sync が、自分の
  `fleet/` から上書きする）:
  `.github/workflows/{actionlint,commit-lint,repo-policy,review-gate,taplo,task-lane,textlint,version-preview,zizmor}.yml`、
  `.github/zizmor.yml`、`.github/dependabot.yml`、`.github/textlint.yml`、`docs/commit-convention.md`。最後の
  2 つを除いて、どれも最初の行にそう書いてある。
- `glyph.toml` は `glyph init --gemoji` から作り、手で直してある: subject の pattern は末尾の task
  id を落とし（`tail` の group が `(#NN)` を残す）、使わない機能の template は消した。編集はするが、
  決して作り直さない。
- `review-gate.yml` は、大きさの上限（hub の docs/review-gate.md）を超える pull request に、
  2 つ目のセッションの review を求める。
