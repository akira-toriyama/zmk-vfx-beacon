"""Temporary: breaks one thing in src/ to see the simulation go red."""
import pathlib, sys

B = "src/status_broadcaster.c"
O = "src/status_observer.c"
EDITS = {
    "none": [],
    "no-position-events": [(B, "ZMK_SUBSCRIPTION(beacon_broadcaster, zmk_position_state_changed);", "")],
    "seen-before-false": [(B, "    for (unsigned int i = 0; i < SEEN_PRESSES; i++) {\n        if (seen[i]",
                           "    for (unsigned int i = 0; i < 0; i++) {\n        if (seen[i]")],
    "other-side": [(B, "return source == 0 ? 1 - OWN_BYTE : -1;", "return source == 0 ? OWN_BYTE : -1;")],
    "filter-duplicate": [(O, ".options = BT_LE_SCAN_OPT_NONE,", ".options = BT_LE_SCAN_OPT_FILTER_DUPLICATE,")],
    "does-not-compile": [(O, "static struct k_spinlock status_lock;", "static struct k_spinlock status_lock")],
    # beyond the task's four: a mod-tap's tap that shows, and a set that stops
    "tap-shows": [(B, "#define MOD_CONFIRM_MS 200", "#define MOD_CONFIRM_MS 0")],
    "set-stops": [(B, "    } else {\n        fill_payload();", "    } else {\n        if (k_uptime_get() > 35000) {\n            bt_le_ext_adv_stop(adv);\n        }\n        fill_payload();")],
}
for path, old, new in EDITS[sys.argv[1]]:
    p = pathlib.Path(path)
    s = p.read_text()
    assert s.count(old) == 1, (path, old, s.count(old))
    p.write_text(s.replace(old, new))
