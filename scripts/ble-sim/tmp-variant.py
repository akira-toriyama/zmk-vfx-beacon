"""Temporary: turn the checkout into one leg of the experiment."""
import sys

code, scenario = sys.argv[1:]


def rep(path, a, b):
    s = open(path).read()
    assert s.count(a) == 1, (path, a, s.count(a))
    open(path, "w").write(s.replace(a, b))


conf = "scripts/ble-sim/test/nrf52_bsim.conf"
keymap = "scripts/ble-sim/test/nrf52_bsim.keymap"
if code == "unfixed":
    rep("src/status_broadcaster.c",
        "        k_work_reschedule(&zmk_adv_work, K_MSEC(ZMK_ADV_RESTART_MS));\n", "")
elif code == "off":
    rep(conf, "CONFIG_BEACON_STATUS_BROADCAST=y\nCONFIG_BT_EXT_ADV_MAX_ADV_SET=2\n", "")
if scenario == "bonded":
    # The first host pairs with profile 0. The keyboard then selects profile 1
    # (4 s) and drops the first host (5 s), which connects again. The second
    # host looks for the keyboard from 8 s on.
    rep(keymap, "#include <dt-bindings/zmk/keys.h>\n",
        "#include <dt-bindings/zmk/keys.h>\n#include <dt-bindings/zmk/bt.h>\n")
    rep(keymap, "columns = <3>;", "columns = <3>;\n    rows = <3>;")
    rep(keymap, "        ZMK_MOCK_RELEASE(1,0,15000)\n",
        "        ZMK_MOCK_RELEASE(1,0,2000)\n"
        "        ZMK_MOCK_PRESS(2,0,100)\n        ZMK_MOCK_RELEASE(2,0,900)\n"
        "        ZMK_MOCK_PRESS(2,1,100)\n        ZMK_MOCK_RELEASE(2,1,24900)\n")
    rep(keymap, "&mt LCTRL F\n",
        "&mt LCTRL F\n                &bt BT_SEL 1 &bt BT_DISC 0 &none\n")
    open("scripts/ble-sim/test/siblings.txt", "w").write(
        "./ble_test_central.exe -d=2\n"
        "./tests_ble_beacon_peripheral.exe -d=3\n"
        "./beacon_observer.exe -d=4\n"
        "./ble_test_central.exe -d=5 -wait_on_start=8000\n")
