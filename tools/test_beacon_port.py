"""Tests of beacon_port.py with a pseudo-terminal in the port's place and a
thread that sends a dump when the rate changes to 2400, as the firmware does:
python3 -m unittest discover tools. No device is needed, and no port of the
machine is opened (the one test that looks at this machine only lists)."""
import contextlib
import io
import os
import select
import stat
import struct
import sys
import tempfile
import termios
import threading
import tty
import unittest
import zlib
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import beacon_port  # noqa: E402

WIDTH, HEIGHT = 12, 10
BANDS = ((0, 3), (4, 7), (8, 9))  # first and last row of each
VALUES = [(x * 5000 + y * 777) & 0xFFFF for y in range(HEIGHT) for x in range(WIDTH)]


def start(version=1, fmt=1, width=WIDTH, height=HEIGHT):
    return b"\xa5SCR" + struct.pack("<BBHH", version, fmt, width, height)


def band(y1, y2, order=">", x1=0, x2=WIDTH - 1):
    """The record and its pixels alone, which the CRC-32 is over."""
    pixels = b"".join(struct.pack(order + "H", VALUES[y * WIDTH + x])
                      for y in range(y1, y2 + 1) for x in range(x1, x2 + 1))
    return b"\xa5BND" + struct.pack("<4H", x1, y1, x2, y2) + pixels, pixels


def end(bands, crc):
    return b"\xa5END" + struct.pack("<HI", bands, crc)


def whole(fmt=1):
    order = {1: ">", 2: "<"}[fmt]
    records = [band(y1, y2, order) for y1, y2 in BANDS]
    crc = zlib.crc32(b"".join(pixels for _, pixels in records))
    return start(fmt=fmt) + b"".join(record for record, _ in records) + end(len(records), crc)


def rgb(value):
    """RGB565 widened to 8 bits a channel, the bits repeated from the top."""
    r, g, b = value >> 11, (value >> 5) & 0x3F, value & 0x1F
    return (r * 8 + r // 4, g * 4 + g // 16, b * 8 + b // 4)


def read_png(data):
    """(width, height, pixels) of an 8-bit RGB PNG without filters; every
    chunk's CRC is checked."""
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    at, chunks = 8, []
    while at < len(data):
        size, kind = struct.unpack_from(">I4s", data, at)
        body = data[at + 8:at + 8 + size]
        assert struct.unpack_from(">I", data, at + 8 + size)[0] == zlib.crc32(kind + body)
        chunks.append((kind, body))
        at += 12 + size
    assert [kind for kind, _ in chunks] == [b"IHDR", b"IDAT", b"IEND"]
    width, height, depth, colour = struct.unpack_from(">IIBB", chunks[0][1])
    assert (depth, colour) == (8, 2)
    raw = zlib.decompress(chunks[1][1])
    pixels = []
    for y in range(height):
        row = raw[y * (1 + 3 * width):(y + 1) * (1 + 3 * width)]
        assert row[0] == 0
        pixels += [tuple(row[1 + 3 * x:4 + 3 * x]) for x in range(width)]
    return width, height, pixels


class FakeDongle:
    """The device's side of a pseudo-terminal: it watches the rate the host
    sets and answers a change to 2400 with the dump it was given."""

    def __init__(self, dump, older=b""):
        self.master, self.slave = os.openpty()
        tty.setraw(self.slave)
        attrs = termios.tcgetattr(self.slave)
        attrs[6][termios.VMIN] = 255  # left on the port by an earlier program
        termios.tcsetattr(self.slave, termios.TCSANOW, attrs)
        os.set_blocking(self.master, False)
        self.path = os.ttyname(self.slave)
        self.dump = dump
        self.asked = 0
        self.stop = threading.Event()
        self.write(older)
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def rate(self):
        return termios.tcgetattr(self.master)[4]

    def run(self):
        rate = self.rate()
        while not self.stop.wait(0.002):
            before, rate = rate, self.rate()
            if rate == termios.B2400 and before != rate:
                self.asked += 1
                self.write(self.dump)

    def write(self, data):
        # Never a blocking write: on macOS a close of the master waits for it.
        while data and not self.stop.is_set():
            if select.select([], [self.master], [], 0.05)[1]:
                with contextlib.suppress(BlockingIOError):
                    data = data[os.write(self.master, data):]

    def close(self):
        self.stop.set()
        self.thread.join(5.0)
        os.close(self.master)
        os.close(self.slave)


def run_main(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        status = beacon_port.main(argv)
    return status, out.getvalue(), err.getvalue()


class ShotTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.out = os.path.join(directory.name, "shot.png")

    def shot(self, dump, older=b"", seconds="5"):
        """main's status, stdout and stderr, the fake, and the rates set."""
        rates = []
        real = termios.tcsetattr

        def tcsetattr(fd, when, attrs):
            rates.append((attrs[4], attrs[5]))
            real(fd, when, attrs)

        dongle = FakeDongle(dump, older)
        try:
            with mock.patch.object(beacon_port.termios, "tcsetattr", tcsetattr):
                status, out, err = run_main(["shot", "--port", dongle.path, "--seconds", seconds, "--out", self.out])
            self.assertEqual(dongle.rate(), termios.B115200, "the port is left at 115200")
        finally:
            dongle.close()
        # Every run, whatever came of it: 115200, 2400 for the dump, 115200, and never another (1200).
        self.assertEqual(rates, [(r, r) for r in (termios.B115200, termios.B2400, termios.B115200)])
        self.assertEqual(dongle.asked, 1)
        return status, out, err

    def assert_no_picture(self, result, *words):
        status, out, err = result
        self.assertEqual((status, out), (1, ""))
        for word in words:
            self.assertIn(word, err)
        self.assertFalse(os.path.exists(self.out))

    def test_a_whole_dump_becomes_a_png(self):
        status, out, err = self.shot(whole())
        self.assertEqual((status, out), (0, self.out + "\n"), err)
        self.assertIn("12x10 in 3 bands, CRC-32 ok", err)
        with open(self.out, "rb") as f:
            self.assertEqual(read_png(f.read()), (WIDTH, HEIGHT, [rgb(v) for v in VALUES]))
        self.assertEqual(stat.S_IMODE(os.stat(self.out).st_mode), 0o600)

    def test_older_output_is_read_away(self):
        # Log lines, and an abandoned dump whose start tag would pass for ours.
        status, _, err = self.shot(whole(), older=b"[00:00:01.000,000] <inf> beacon: scanning\n" + whole()[:60])
        self.assertEqual(status, 0, err)

    def test_the_end_of_a_log_line_before_the_start_record(self):
        status, _, err = self.shot(b"beacon: scanning\r\n\xa5" + whole())
        self.assertEqual(status, 0, err)

    def test_a_dump_cut_short(self):
        cut = len(start()) + len(band(*BANDS[0])[0]) + 20
        self.assert_no_picture(self.shot(whole()[:cut], seconds="0.5"), "stopped after 1 bands")

    def test_a_changed_byte_fails_the_crc(self):
        dump = bytearray(whole())
        dump[len(start()) + 12 + 5] ^= 0x01  # in the first band's pixels
        self.assert_no_picture(self.shot(bytes(dump)), "CRC-32")

    def test_lost_bytes(self):
        dump = whole()
        self.assert_no_picture(self.shot(dump[:40] + dump[44:]), "broke off after 1 bands")

    def test_the_device_gives_up(self):
        self.assert_no_picture(self.shot(b"\xa5ERR\x03"), "did not refresh", "reason 3")
        self.assert_no_picture(self.shot(start() + band(*BANDS[0])[0] + b"\xa5ERR\x04"), "draw buffer", "reason 4")

    def test_no_answer(self):
        self.assert_no_picture(self.shot(b"", seconds="0.3"), "no screen dump", "CONFIG_BEACON_SCREEN_DUMP")


class DumpTest(unittest.TestCase):
    def feed(self, data):
        dump = beacon_port.Dump()
        dump.feed(data)
        return dump

    def assert_refused(self, data, word):
        with self.assertRaises(beacon_port.Failure) as cm:
            self.feed(data)
        self.assertIn(word, str(cm.exception))

    def test_both_byte_orders(self):
        for fmt in (1, 2):
            dump = self.feed(whole(fmt))
            self.assertTrue(dump.done)
            self.assertEqual(read_png(beacon_port.png(dump))[2], [rgb(v) for v in VALUES], fmt)

    def test_byte_by_byte(self):
        dump = beacon_port.Dump()
        data = b"older\xa5S" + whole()
        for i in range(len(data)):
            self.assertFalse(dump.done, i)
            dump.feed(data[i:i + 1])
        self.assertTrue(dump.done)

    def test_every_shorter_dump_is_not_done(self):
        for size in range(len(whole())):
            self.assertFalse(self.feed(whole()[:size]).done, size)

    def test_a_start_record_it_cannot_read(self):
        self.assert_refused(start(version=2), "version 2")
        self.assert_refused(start(fmt=3), "malformed")
        self.assert_refused(start(width=0), "malformed")

    def test_a_band_outside_the_screen(self):
        self.assert_refused(start() + b"\xa5BND" + struct.pack("<4H", 0, 8, WIDTH - 1, HEIGHT), "outside")
        self.assert_refused(start() + b"\xa5BND" + struct.pack("<4H", 3, 0, 2, 0), "outside")

    def test_overlapping_bands(self):
        self.assert_refused(start() + band(0, 3)[0] + band(3, 5)[0], "overlaps an earlier one in row 3")

    def test_bands_that_leave_a_gap(self):
        record, pixels = band(0, HEIGHT - 1, x2=WIDTH - 2)
        self.assert_refused(start() + record + end(1, zlib.crc32(pixels)), "10 of the 120 pixels")

    def test_a_missing_band(self):
        record, pixels = band(0, 3)
        self.assert_refused(start() + record + end(2, zlib.crc32(pixels)), "counts 2 bands, 1 arrived")

    def test_an_unknown_reason(self):
        self.assert_refused(b"\xa5ERR\x63", "reason 99")


class OutTest(unittest.TestCase):
    """--out is judged before the port is looked at: the port named here does
    not exist, which would be exit 1."""

    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = directory.name

    def shot(self, *out):
        return run_main(["shot", "--port", os.path.join(self.root, "no-port"), "--out", os.path.join(self.root, *out)])

    def test_inside_a_work_tree(self):
        os.makedirs(os.path.join(self.root, "repo", ".git"))
        os.makedirs(os.path.join(self.root, "repo", "a", "b"))
        os.makedirs(os.path.join(self.root, "linked"))
        with open(os.path.join(self.root, "linked", ".git"), "w") as f:  # a linked worktree's
            f.write("gitdir: ../repo/.git/worktrees/linked\n")
        os.symlink(os.path.join("repo", "a"), os.path.join(self.root, "to-a"))
        os.symlink(os.path.join("repo", "new.png"), os.path.join(self.root, "to-new.png"))
        for out in (("repo", "x.png"), ("repo", "a", "b", "x.png"), ("repo", "not", "yet", "x.png"),
                    ("linked", "x.png"), ("to-a", "x.png"), ("to-new.png",)):
            status, _, err = self.shot(*out)
            self.assertEqual(status, 2, out)
            self.assertIn("git work tree", err, out)

    def test_this_repository(self):
        status, _, err = run_main(["shot", "--port", "/no/port", "--out", os.path.join(os.path.dirname(__file__), "x.png")])
        self.assertEqual(status, 2)
        self.assertIn("git work tree", err)

    def test_no_directory_to_write_in(self):
        for out in (("not", "yet.png"), ()):
            status, _, err = self.shot(*out)
            self.assertEqual(status, 2, out)
            self.assertIn("existing directory", err)

    def test_outside_it_goes_on_to_the_port(self):
        status, _, err = self.shot("x.png")
        self.assertEqual(status, 1)
        self.assertIn("cannot open", err)

    def test_out_is_required(self):
        with self.assertRaises(SystemExit) as cm:
            run_main(["shot"])
        self.assertEqual(cm.exception.code, 2)


def port(number, product, serial):
    return beacon_port.Port("/dev/cu.usbmodem%d" % number, product, serial, "ZMK Project")


class FindTest(unittest.TestCase):
    PORTS = [port(1, "Prospector Dongle", "A1"), port(2, "Two Ports", "B2"), port(3, "Two Ports", "B2"),
             port(4, "Pair", "C3"), port(5, "Pair", "C4"), port(6, "Blank", ""), port(7, "Blank", "")]

    def port(self, *argv, ports=PORTS):
        with mock.patch.object(beacon_port, "usb_serial_ports", lambda: ports):
            return run_main(["port", *argv])

    def test_the_prospector_dongle_is_the_default(self):
        self.assertEqual(self.port(), (0, "/dev/cu.usbmodem1\n", ""))

    def test_another_name(self):
        self.assertEqual(self.port("--name", "Two Ports"), (0, "/dev/cu.usbmodem2\n", ""), "a device's first port")

    def test_no_such_device(self):
        status, out, err = self.port(ports=self.PORTS[1:])
        self.assertEqual((status, out), (1, ""))
        self.assertIn('"Prospector Dongle"', err)

    def test_several_devices_of_the_name(self):
        for name, paths in (("Pair", ("usbmodem4", "usbmodem5")), ("Blank", ("usbmodem6", "usbmodem7"))):
            status, out, err = self.port("--name", name)
            self.assertEqual((status, out), (2, ""), name)
            for path in paths:
                self.assertIn(path, err)

    def test_ports_lists_them(self):
        with mock.patch.object(beacon_port, "usb_serial_ports", lambda: self.PORTS[:1]):
            self.assertEqual(run_main(["ports"]),
                             (0, '/dev/cu.usbmodem1  "Prospector Dongle"  serial=A1  by "ZMK Project"\n', ""))


class IoregTest(unittest.TestCase):
    def test_callouts_under_usb_devices(self):
        # ioreg -a -r -t -c IOSerialBSDClient -l: each client with its
        # ancestors, one child on the path (a dict), siblings as a list.
        def client(path):
            return {"IOObjectClass": "IOUSBHostInterface", "IORegistryEntryChildren": {
                "IOObjectClass": "IOSerialBSDClient", "IOCalloutDevice": path}}

        dongle = {
            "IOObjectClass": "IOUSBHostDevice",
            "kUSBProductString": "Prospector Dongle",
            "USB Product Name": "Prospector_Dongle",
            "kUSBSerialNumberString": "E496",
            "kUSBVendorString": "ZMK Project",
            "IORegistryEntryChildren": client("/dev/cu.usbmodem212301"),
        }
        two_ports = {
            "IOObjectClass": "IOUSBHostDevice",
            "kUSBProductString": "Two Ports",
            "kUSBSerialNumberString": "DF63",
            "kUSBVendorString": "ZMK Project",
            "IORegistryEntryChildren": [client("/dev/cu.usbmodem212204"), client("/dev/cu.usbmodem212201")],
        }
        bluetooth = {"IOObjectClass": "IOBluetoothSerialClientModemStreamSync", "IORegistryEntryChildren": {
            "IOObjectClass": "IOSerialBSDClient", "IOCalloutDevice": "/dev/cu.Bluetooth-Incoming-Port"}}
        roots = [{"IOObjectClass": "IORegistryEntry", "IORegistryEntryChildren": [
            {"IOObjectClass": "AppleT8132USBXHCI", "IORegistryEntryChildren": [dongle, two_ports]}, bluetooth]}]
        self.assertEqual(beacon_port.ports_ioreg(roots), [
            beacon_port.Port("/dev/cu.usbmodem212201", "Two Ports", "DF63", "ZMK Project"),
            beacon_port.Port("/dev/cu.usbmodem212204", "Two Ports", "DF63", "ZMK Project"),
            beacon_port.Port("/dev/cu.usbmodem212301", "Prospector Dongle", "E496", "ZMK Project"),
        ])

    def test_nothing(self):
        self.assertEqual(beacon_port.ports_ioreg([]), [])


class SysfsTest(unittest.TestCase):
    def test_ttys_under_usb_devices(self):
        with tempfile.TemporaryDirectory() as root:
            def mk(path, **files):
                os.makedirs(os.path.join(root, path), exist_ok=True)
                for name, text in files.items():
                    with open(os.path.join(root, path, name), "w") as f:
                        f.write(text + "\n")

            def tty_of(name, device):
                mk("class/tty/" + name)
                os.symlink("../../../" + device, os.path.join(root, "class/tty", name, "device"))

            # A CDC ACM device: the tty's device link names the interface,
            # whose parent is the USB device with the descriptor strings. The
            # hub above it carries idVendor too: the walk stops at the first.
            mk("devices/usb1/1-1", idVendor="05e3", product="Hub")
            mk("devices/usb1/1-1/1-1.3", idVendor="1d50", product="Prospector Dongle", serial="A1",
               manufacturer="ZMK Project")
            mk("devices/usb1/1-1/1-1.3/1-1.3:1.0")
            tty_of("ttyACM0", "devices/usb1/1-1/1-1.3/1-1.3:1.0")
            # A USB-serial converter: the tty's device is the port under the interface.
            mk("devices/usb1/1-2", idVendor="0403", product="FT232R", serial="FT1", manufacturer="FTDI")
            mk("devices/usb1/1-2/1-2:1.0/ttyUSB0")
            tty_of("ttyUSB0", "devices/usb1/1-2/1-2:1.0/ttyUSB0")
            # A UART on no USB device, and a virtual console with no device.
            mk("devices/platform/serial8250")
            tty_of("ttyS0", "devices/platform/serial8250")
            mk("class/tty/tty0")
            self.assertEqual(beacon_port.ports_sysfs(os.path.join(root, "class/tty"), "/dev"), [
                beacon_port.Port("/dev/ttyACM0", "Prospector Dongle", "A1", "ZMK Project"),
                beacon_port.Port("/dev/ttyUSB0", "FT232R", "FT1", "FTDI"),
            ])

    def test_no_sysfs(self):
        self.assertEqual(beacon_port.ports_sysfs("/no/such/class/tty"), [])


class ThisMachineTest(unittest.TestCase):
    def test_listing_this_machine_works(self):
        # ioreg on macOS, sysfs on Linux, whatever devices there are (CI has none).
        for p in beacon_port.usb_serial_ports():
            self.assertTrue(p.path.startswith("/dev/"), p)


if __name__ == "__main__":
    unittest.main()
