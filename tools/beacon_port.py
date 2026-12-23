#!/usr/bin/env python3
"""A host for the Prospector Dongle's serial port: which port it is, and a PNG
of the device's screen.

  beacon_port.py ports
  beacon_port.py port [--name <product string>]
  beacon_port.py shot [--name <product string> | --port <device>] [--seconds S] --out <file.png>

`ports` lists this machine's USB serial ports with their product string,
serial and manufacturer; `port` prints the path of the one port, for a command
line; `shot` asks the device for its screen, writes it as a PNG and prints the
PNG's path. Exit 0; 1 when there is no such device, or no whole dump; 2 for bad
usage, a name that several devices carry, or an --out inside a git work tree.

The device is found by its USB product string, `Prospector Dongle` unless
--name says another, among macOS's I/O Registry (ioreg) or Linux's sysfs,
never by a /dev name, which follows the USB socket, nor by the USB IDs, which
most ZMK devices share. Looking opens no port.

The rate of the port is a command to the device, which acts when it changes:

- `shot` opens the port at 115200, reads away older output, changes to 2400 and
  reads the dump, whose format is src/screen_dump.c's header; whatever happens
  then, it sets 115200 again. Opening at 115200 makes the 2400 a change on a
  port that a killed reader left there.
- 1200 reboots the device into its bootloader. Nothing here sets it.
- One reader of the port at a time: another program that reads it takes part
  of the dump, which then fails its checks.

The picture shows the sprite that plays, a personal picture, so `shot` refuses
to write into any git work tree, and creates the file readable by its owner
alone.

Standard library only, Python 3.9 (macOS's /usr/bin/python3): termios, so macOS
and Linux, where opening the port needs the permission (the dialout group, or a
udev rule). Tests: python3 -m unittest discover tools, on a pseudo-terminal in
the port's place.
"""
import argparse
import collections
import errno
import fcntl
import math
import os
import plistlib
import select
import struct
import subprocess
import sys
import termios
import time
import zlib

PRODUCT = "Prospector Dongle"  # CONFIG_USB_DEVICE_PRODUCT, boards/shields/prospector/prospector.conf
IDLE_BAUD = termios.B115200
DUMP_BAUD = termios.B2400  # BEACON_SCREEN_DUMP_BAUD, src/screen_dump.h
QUIET_S = 0.2  # older output is read away until this long without a byte...
DRAIN_LIMIT_S = 3.0  # ...or this long in all (a logging image never falls silent)

# The dump's records: src/screen_dump.c's header is the contract, and its
# DUMP_VERSION moves with this one.
DUMP_VERSION = 1
TAG_START, TAG_BAND, TAG_END, TAG_ERROR = b"\xa5SCR", b"\xa5BND", b"\xa5END", b"\xa5ERR"
TAG_LEN = 4
START, BAND, END, ERROR = struct.Struct("<BBHH"), struct.Struct("<4H"), struct.Struct("<HI"), struct.Struct("<B")
BYTE_ORDERS = {1: ">", 2: "<"}  # the start record's format: RGB565 high byte first, low byte first
ERRORS = {  # enum dump_error
    1: "it has no display",
    2: "its display's color format is not RGB565",
    3: "its display did not refresh within 2 s",
    4: "LVGL's draw buffer did not match the band it flushed",
}

Port = collections.namedtuple("Port", "path product serial manufacturer")


class Failure(Exception):
    """A message for stderr and an exit status."""

    def __init__(self, message, status=1):
        super().__init__(message)
        self.status = status


def ioreg_serial():
    """ioreg's IOSerialBSDClient entries with their ancestors (-r -t), as
    plists."""
    try:
        raw = subprocess.run(["ioreg", "-a", "-r", "-t", "-c", "IOSerialBSDClient", "-l"],
                             capture_output=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        raise Failure("ioreg failed: %s" % e)
    try:
        roots = plistlib.loads(raw) if raw.strip() else []
    except Exception as e:  # plistlib raises expat's and its own errors on malformed output
        raise Failure("ioreg's output is no plist: %s" % e)
    return roots if isinstance(roots, list) else [roots]


def ports_ioreg(roots):
    """The USB serial ports in ioreg's output: each IOCalloutDevice (/dev/cu.*)
    under an IOUSBHostDevice, with that device's descriptor strings
    (kUSBProductString, not "USB Product Name", which macOS may have
    sanitised). A port under no USB device (Bluetooth, the debug console) is
    left out."""
    found = []

    def walk(node, usb):
        if node.get("IOObjectClass") == "IOUSBHostDevice":
            usb = node
        if "IOCalloutDevice" in node and usb is not None:
            found.append(Port(str(node["IOCalloutDevice"]), str(usb.get("kUSBProductString", "")),
                              str(usb.get("kUSBSerialNumberString", "")), str(usb.get("kUSBVendorString", ""))))
        kids = node.get("IORegistryEntryChildren", [])
        for kid in [kids] if isinstance(kids, dict) else kids:  # -t: an ancestor's one child on the path is a dict
            walk(kid, usb)

    for root in roots:
        walk(root, None)
    return sorted(found)


def attribute(directory, name):
    try:
        with open(os.path.join(directory, name), encoding="utf-8", errors="replace") as f:
            return f.read().strip()
    except OSError:
        return ""


def ports_sysfs(tty_class="/sys/class/tty", dev="/dev"):
    """The USB serial ports in Linux's sysfs: each tty whose device sits under
    a USB device (the directory with idVendor, walking up from the tty's
    `device` link, an interface's directory), with that device's product,
    serial and manufacturer attributes. A tty with no device (a virtual
    console) or with none on USB (a UART) is left out."""
    found = []
    try:
        names = sorted(os.listdir(tty_class))
    except OSError:
        return found
    for name in names:
        d = os.path.realpath(os.path.join(tty_class, name, "device"))
        if not os.path.isdir(d):
            continue
        while d != os.path.dirname(d):
            if os.path.exists(os.path.join(d, "idVendor")):
                found.append(Port(os.path.join(dev, name), attribute(d, "product"), attribute(d, "serial"),
                                  attribute(d, "manufacturer")))
                break
            d = os.path.dirname(d)
    return found


def usb_serial_ports():
    return ports_ioreg(ioreg_serial()) if sys.platform == "darwin" else ports_sysfs()


def the_port(name, ports):
    """The path of the port of the device whose product string is name: its
    first when it has several, as the firmware takes the rate on every CDC ACM
    port. Two devices of one name are told apart by their serial numbers."""
    hits = [p for p in ports if p.product == name]
    if not hits:
        raise Failure('no USB serial port of a device named "%s" (ports lists what there is)' % name)
    serials = set(p.serial for p in hits)
    if len(hits) > 1 and (len(serials) > 1 or "" in serials):
        raise Failure('%d ports carry the name "%s": %s (shot takes one of them as --port)'
                      % (len(hits), name, ", ".join("%s serial=%s" % (p.path, p.serial) for p in hits)), 2)
    return hits[0].path


def set_rate(fd, rate):
    attrs = termios.tcgetattr(fd)
    attrs[4] = attrs[5] = rate
    termios.tcsetattr(fd, termios.TCSANOW, attrs)


def open_port(path):
    """The port opened raw, 8N1 at 115200, DTR and RTS raised, without HUPCL
    (closing leaves DTR up) and without TIOCEXCL (a flash may start while a
    dump runs)."""
    try:
        fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    except OSError as e:
        raise Failure("cannot open %s: %s" % (path, e.strerror or e))
    try:
        attrs = termios.tcgetattr(fd)
        attrs[0] = 0  # iflag
        attrs[1] = 0  # oflag
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL  # cflag
        attrs[3] = 0  # lflag
        attrs[4] = attrs[5] = IDLE_BAUD
        # select() waits for VMIN bytes, and the port may still have an earlier program's count.
        attrs[6][termios.VMIN], attrs[6][termios.VTIME] = 1, 0
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        try:
            fcntl.ioctl(fd, termios.TIOCMBIS, struct.pack("I", termios.TIOCM_DTR | termios.TIOCM_RTS))
        except OSError as e:
            if e.errno not in (errno.ENOTTY, errno.EINVAL):  # a pseudo-terminal (the tests) has no modem lines
                raise
    except (OSError, termios.error) as e:  # termios.error is no OSError
        os.close(fd)
        raise Failure("cannot set up %s: %s" % (path, e.args[-1]))
    return fd


def read_some(fd, path, timeout):
    """The bytes that arrive within timeout seconds (b"" for none)."""
    if not select.select([fd], [], [], max(timeout, 0.0))[0]:
        return b""
    try:
        chunk = os.read(fd, 65536)
    except (BlockingIOError, InterruptedError):
        return b""
    except OSError as e:
        raise Failure("lost %s: %s" % (path, e.strerror or e))
    if not chunk:
        raise Failure("lost %s: end of file" % path)
    return chunk


def drain(fd, path):
    """Reads away older output (log lines, the tail of an abandoned dump), so
    that a start tag in it cannot pass for the new dump's."""
    limit = time.monotonic() + DRAIN_LIMIT_S
    while True:
        wait = min(QUIET_S, limit - time.monotonic())
        if wait <= 0 or not read_some(fd, path, wait):
            return


class Dump:
    """A screen dump, parsed from the port's bytes as they arrive. feed()
    raises Failure at the first record that breaks the format; done is set by
    an end record whose counts and CRC-32 match."""

    def __init__(self):
        self.buf = bytearray()
        self.width = self.height = self.order = None
        self.pixels = self.covered = None
        self.bands = 0
        self.crc = 0
        self.done = False

    def feed(self, data):
        self.buf += data
        while not self.done and self.step():
            pass

    def step(self):
        """Takes one record off buf; False when more bytes must come first."""
        if self.width is None and not self.skip_to_a_tag():
            return False
        if len(self.buf) < TAG_LEN:
            return False
        tag = bytes(self.buf[:TAG_LEN])
        if tag == TAG_ERROR:
            return self.error()
        if self.width is None:
            return self.start()
        if tag == TAG_BAND:
            return self.band()
        if tag == TAG_END:
            return self.end()
        raise Failure("the dump broke off after %d bands: %r is no record (bytes were lost, or another program "
                      "reads the port too)" % (self.bands, tag))

    def skip_to_a_tag(self):
        """Drops what precedes the start or error record: older output. Keeps
        the bytes at the end that may be a tag's first."""
        hits = [i for i in (self.buf.find(TAG_START), self.buf.find(TAG_ERROR)) if i >= 0]
        del self.buf[:min(hits) if hits else max(0, len(self.buf) - (TAG_LEN - 1))]
        return bool(hits)

    def fields(self, record):
        """The record's fields after its tag, or None until they are here."""
        if len(self.buf) < TAG_LEN + record.size:
            return None
        return record.unpack_from(self.buf, TAG_LEN)

    def start(self):
        fields = self.fields(START)
        if fields is None:
            return False
        version, fmt, width, height = fields
        if version != DUMP_VERSION:
            raise Failure("the device sends version %d of the screen dump, and this beacon_port.py reads version %d: "
                          "take the one of the module revision the image was built from" % (version, DUMP_VERSION))
        if fmt not in BYTE_ORDERS or width == 0 or height == 0:
            raise Failure("a malformed start record: format %d, %dx%d" % (fmt, width, height))
        del self.buf[:TAG_LEN + START.size]
        self.width, self.height, self.order = width, height, BYTE_ORDERS[fmt]
        self.pixels = bytearray(width * height * 2)
        self.covered = bytearray(width * height)
        return True

    def band(self):
        fields = self.fields(BAND)
        if fields is None:
            return False
        x1, y1, x2, y2 = fields
        if not (x1 <= x2 < self.width and y1 <= y2 < self.height):
            raise Failure("band %d, (%d,%d)-(%d,%d), lies outside the %dx%d screen"
                          % (self.bands + 1, x1, y1, x2, y2, self.width, self.height))
        w, h = x2 - x1 + 1, y2 - y1 + 1
        head = TAG_LEN + BAND.size
        if len(self.buf) < head + w * h * 2:
            return False
        data = bytes(self.buf[head:head + w * h * 2])
        del self.buf[:head + w * h * 2]
        self.crc = zlib.crc32(data, self.crc)
        for row in range(h):
            at = (y1 + row) * self.width + x1
            if any(self.covered[at:at + w]):
                raise Failure("band %d overlaps an earlier one in row %d" % (self.bands + 1, y1 + row))
            self.covered[at:at + w] = b"\x01" * w
            self.pixels[2 * at:2 * (at + w)] = data[2 * w * row:2 * w * (row + 1)]
        self.bands += 1
        return True

    def end(self):
        fields = self.fields(END)
        if fields is None:
            return False
        bands, crc = fields
        if bands != self.bands:
            raise Failure("the end record counts %d bands, %d arrived" % (bands, self.bands))
        if crc != self.crc:
            raise Failure("CRC-32 %08x from the device, %08x over the bands read: bytes were lost or altered"
                          % (crc, self.crc))
        missing = self.covered.count(0)
        if missing:
            raise Failure("the bands left %d of the %d pixels uncovered" % (missing, self.width * self.height))
        self.done = True
        return True

    def error(self):
        fields = self.fields(ERROR)
        if fields is None:
            return False
        raise Failure("the device gave up the dump: %s (reason %d)"
                      % (ERRORS.get(fields[0], "a reason this beacon_port.py does not know"), fields[0]))


def png(dump):
    """The dump as an 8-bit RGB PNG, RGB565 widened by bit replication."""
    values = struct.unpack("%s%dH" % (dump.order, dump.width * dump.height), dump.pixels)
    five = [(v << 3) | (v >> 2) for v in range(32)]
    six = [(v << 2) | (v >> 4) for v in range(64)]
    raw = bytearray()
    for y in range(dump.height):
        raw.append(0)  # the row's filter: none
        for v in values[y * dump.width:(y + 1) * dump.width]:
            raw += bytes((five[v >> 11], six[(v >> 5) & 0x3F], five[v & 0x1F]))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", dump.width, dump.height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
            + chunk(b"IEND", b""))


def read_dump(fd, path, seconds):
    dump = Dump()
    deadline = time.monotonic() + seconds
    while not dump.done:
        left = deadline - time.monotonic()
        if left <= 0:
            if dump.width is None:
                raise Failure("no screen dump from %s within %g s: an image without CONFIG_BEACON_SCREEN_DUMP ignores "
                              "2400 baud, and another program reading the port takes the dump" % (path, seconds))
            raise Failure("the dump stopped after %d bands (%g s)" % (dump.bands, seconds))
        dump.feed(read_some(fd, path, left))
    return dump


def take_dump(path, seconds):
    fd = open_port(path)
    try:
        drain(fd, path)
        set_rate(fd, DUMP_BAUD)
        return read_dump(fd, path, seconds)
    except termios.error as e:
        raise Failure("cannot set %s to 2400 baud: %s" % (path, e.args[-1]))
    finally:
        try:
            set_rate(fd, IDLE_BAUD)
        except (OSError, termios.error):
            pass  # the device left USB
        os.close(fd)


def work_tree(path):
    """The top of the git work tree that path lies in, its symlinks resolved,
    or None: the nearest directory above it with a .git (a file in a linked
    worktree). git itself is not asked: it answers nothing for a work tree of
    another owner, which would pass for no work tree."""
    d = os.path.dirname(os.path.realpath(path))
    while not os.path.lexists(os.path.join(d, ".git")):
        if d == os.path.dirname(d):
            return None
        d = os.path.dirname(d)
    return d


def cmd_ports(_args):
    ports = usb_serial_ports()
    if not ports:
        print("beacon_port: no USB serial port on this machine", file=sys.stderr)
    for p in ports:
        print('%s  "%s"  serial=%s  by "%s"' % (p.path, p.product, p.serial, p.manufacturer))
    return 0


def cmd_port(args):
    print(the_port(args.name, usb_serial_ports()))
    return 0


def cmd_shot(args):
    out = os.path.abspath(args.out)
    top = work_tree(out)
    if top is not None:
        raise Failure("--out %s lies in the git work tree %s: the picture shows the sprite that plays, which stays "
                      "out of repositories" % (args.out, top), 2)
    # Before the device is asked, not after: a dump is not kept anywhere else.
    if os.path.isdir(out) or not os.path.isdir(os.path.dirname(out)):
        raise Failure("--out %s names no file in an existing directory" % args.out, 2)
    path = args.port or the_port(args.name, usb_serial_ports())
    started = time.monotonic()
    dump = take_dump(path, args.seconds)
    try:
        with os.fdopen(os.open(out, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "wb") as f:
            f.write(png(dump))
    except OSError as e:
        raise Failure("cannot write %s: %s" % (args.out, e.strerror or e))
    print("beacon_port: %dx%d in %d bands, CRC-32 ok, %.1f s"
          % (dump.width, dump.height, dump.bands, time.monotonic() - started), file=sys.stderr)
    print(out)
    return 0


def seconds(text):
    try:
        value = float(text)
    except ValueError:
        value = math.nan
    if not math.isfinite(value) or value <= 0:
        raise argparse.ArgumentTypeError("seconds, more than 0, not %r" % text)
    return value


def parser():
    p = argparse.ArgumentParser(
        prog="beacon_port.py",
        description="Find the Prospector Dongle's USB serial port, and take a picture of its screen. Never sets the "
                    "port to 1200 baud, which reboots the device into its bootloader.",
        epilog="Exit status: 0 done, 1 no such device or no whole dump, 2 bad usage, a name that several devices "
               "carry, or an --out inside a git work tree.")
    sub = p.add_subparsers(dest="command", metavar="COMMAND", required=True)
    name = {"metavar": "PRODUCT", "default": PRODUCT,
            "help": 'the device\'s USB product string, as ports shows it (default "%s")' % PRODUCT}

    s = sub.add_parser("ports", help="list this machine's USB serial ports",
                       description="List this machine's USB serial ports, each with the product string, serial number "
                                   "and manufacturer of its device. Opens none of them.")
    s.set_defaults(func=cmd_ports)

    s = sub.add_parser("port", help="print the path of the device's port",
                       description="Print the path of the device's port, found by its USB product string. Opens "
                                   "nothing.")
    s.add_argument("--name", **name)
    s.set_defaults(func=cmd_port)

    s = sub.add_parser("shot", help="write a PNG of the device's screen and print its path",
                       description="Set the port to 2400 baud, on which the firmware (CONFIG_BEACON_SCREEN_DUMP) sends "
                                   "its screen, check what arrives against its CRC-32, set 115200 again and write a "
                                   "PNG. Stop any other program that reads the port first: it would take part of the "
                                   "dump.")
    which = s.add_mutually_exclusive_group()
    which.add_argument("--name", **name)
    which.add_argument("--port", metavar="DEVICE",
                       help="the port itself (/dev/cu.usbmodem..., /dev/ttyACM0): when several devices carry the name")
    s.add_argument("--seconds", type=seconds, default=10.0, metavar="S",
                   help="give up on the dump after S seconds (default 10)")
    s.add_argument("--out", required=True, metavar="FILE",
                   help="the PNG to write, outside any git work tree: it shows the sprite that plays")
    s.set_defaults(func=cmd_shot)
    return p


def main(argv=None):
    args = parser().parse_args(argv)
    try:
        return args.func(args)
    except Failure as e:
        print("beacon_port: %s" % e, file=sys.stderr)
        return e.status
    except KeyboardInterrupt:
        print("beacon_port: interrupted", file=sys.stderr)
        return 130


if __name__ == "__main__":
    sys.exit(main())
