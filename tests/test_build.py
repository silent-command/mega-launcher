# Copyright 2026 Justin Cameron
# SPDX-License-Identifier: Apache-2.0
"""The host side: the C64 starter, the dispatcher, and installing on a disk.

    python3 -m unittest discover -s tests

The menu itself is tested on the machine and in Xemu (README.md, Tested).
The install tests need petcat and c1541 (VICE) and are skipped without them.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools"))
import build      # noqa: E402
import make_cart  # noqa: E402

HAVE_VICE = all(shutil.which(t) or Path("/opt/homebrew/bin", t).is_file() for t in ("petcat", "c1541"))


class Cart(unittest.TestCase):
    def setUp(self):
        self.cart, self.len_at, self.name_at, self.speed_at = make_cart.build()

    def test_signature_and_vectors(self):
        self.assertEqual(self.cart[4:9], bytes([0xC3, 0xC2, 0xCD, 0x38, 0x30]))      # CBM80 at $8004
        start = self.cart[0] | self.cart[1] << 8
        self.assertEqual(start, self.cart[2] | self.cart[3] << 8)
        self.assertEqual(self.cart[start - 0x8000], 0x78)                             # SEI
        self.assertEqual(self.cart[9], 0)                                             # the stage byte starts clear

    def test_first_entry_goes_to_the_mega65_start(self):
        # LDA stage / BNE second / INC stage / JMP $E4C0
        body = self.cart[0x0A:]
        self.assertIn(bytes([0xAD, 0x09, 0x80, 0xD0]), body)
        self.assertIn(bytes([0xEE, 0x09, 0x80, 0x4C, 0xC0, 0xE4]), body)

    def test_disarms_before_anything_else(self):
        sta = bytes([0x8D, 0x04, 0x80])                                               # STA $8004
        self.assertLess(self.cart.index(sta), self.cart.index(bytes([0x20, 0xA8, 0xF7])))   # before JSR IOINIT

    def test_name_slot(self):
        self.assertEqual(self.cart[self.len_at - 1], 0xA9)                            # LDA #len
        self.assertEqual(self.cart[self.name_at:self.name_at + 16], bytes(16))
        self.assertEqual(self.name_at + 16, len(self.cart))
        self.assertLessEqual(len(self.cart), 0x100, "the starter stays within a page, far below the list at $9000")

    def test_speed_slot(self):
        # LDA #speed / BEQ over / STA $00, after the LOAD and before LNKPRG
        self.assertEqual(self.cart[self.speed_at - 1:self.speed_at + 5], bytes([0xA9, 0, 0xF0, 2, 0x85, 0x00]))
        self.assertLess(self.cart.index(bytes([0x20, 0xD5, 0xFF])), self.speed_at)
        self.assertLess(self.speed_at, self.cart.index(bytes([0x20, 0x33, 0xA5])))

    def test_loader_points_at_its_name(self):
        # LDX #<name / LDY #>name follow LDA #len, and name sits in the cassette buffer copy
        lo, hi = self.cart[self.len_at + 2], self.cart[self.len_at + 4]
        loader_at = self.cart.index(bytes([0xA9, 0x80, 0x85, 0x9D]))
        self.assertEqual(lo | hi << 8, 0x033C + self.name_at - loader_at)
        self.assertLessEqual(0x033C + len(self.cart) - loader_at, 0x03FC)


@unittest.skipUnless(HAVE_VICE, "petcat and c1541 (VICE)")
class Dispatcher(unittest.TestCase):
    def test_template(self):
        data, at, mark = build.dispatcher_template()
        self.assertEqual(data[:2], b"\x01\x20")                                       # loads at $2001
        self.assertEqual(data[at - 1:at + 17], b'"' + b"@" * 16 + b'"')
        self.assertLess(mark + len(build.MARK), 254)

    def test_name_patched_in_place(self):
        data, at, _ = build.dispatcher_template()
        out = build.dispatcher_for(b"MENU")
        self.assertEqual(len(out), len(data))
        self.assertEqual(out[at - 1:at + 17], b'"MENU"' + b" " * 12)
        self.assertEqual(out[:at], data[:at])
        self.assertEqual(out[at + 17:], data[at + 17:])
        full = build.dispatcher_for(b"A" * 16)
        self.assertEqual(full[at - 1:at + 17], b'"' + b"A" * 16 + b'"')

    def test_bad_names(self):
        for bad in (b"", b"A" * 17, b'A"B'):
            with self.assertRaises(SystemExit):
                build.dispatcher_for(bad)


class Settings(unittest.TestCase):
    def test_theme_names_match_the_menu(self):
        import re
        src = (ROOT / "src" / "menu.c").read_text()
        table = src[src.index("static const theme themes[]"):]
        names = re.findall(r'^\s*\{ "([^"]+)",', table[:table.index("};")], re.M)
        self.assertEqual([n.lower() for n in names], build.THEMES)

    def test_lines_replaced_others_kept(self):
        old = b"theme=dark\rDEFAULT=MEGA65\rsomething=else\rtitle=OLD\r"
        self.assertEqual(build.settings_with(old, {"default": "light"}),
                         b"default=light\rtheme=dark\rsomething=else\rtitle=OLD\r")
        self.assertEqual(build.settings_with(old, {"title": None, "c64speed": "40"}),
                         b"c64speed=40\rtheme=dark\rDEFAULT=MEGA65\rsomething=else\r")
        self.assertEqual(build.settings_with(b"", {"default": "mega65"}), b"default=mega65\r")

    def test_checked_options(self):
        self.assertEqual(build.check_settings(theme="Light", title="My Games", c64speed="40"),
                         {"default": "light", "title": "My Games", "usediskname": None, "c64speed": "40"})
        self.assertEqual(build.check_settings(title="FAST LAUNCHER"), {"title": None, "usediskname": None})   # the default: no line
        self.assertEqual(build.check_settings(title_from_disk=True), {"usediskname": "1", "title": None})
        with self.assertRaises(SystemExit):
            build.check_settings(title="X", title_from_disk=True)
        for bad in ({"theme": "plaid"}, {"title": "x" * 31}, {"title": "caf\u00e9"}, {"c64speed": "2"}):
            with self.assertRaises(SystemExit):
                build.check_settings(**bad)


@unittest.skipUnless(HAVE_VICE, "petcat and c1541 (VICE)")
class Install(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.menu = ROOT / "bin" / "menu.prg"
        if not self.menu.is_file():
            self.skipTest("build the menu first: python3 build.py menu")

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def disk(self, files):
        d81 = self.tmp / "t.d81"
        cmd = [build.c1541(), "-format", "test,tt", "d81", str(d81)]
        for name, data in files:
            p = self.tmp / (name.replace(".", "_") + ".prg")
            p.write_bytes(data)
            cmd += ["-write", str(p), name]
        subprocess.run(cmd, capture_output=True, check=True)
        return d81

    def read(self, d81, name):
        out = self.tmp / "read.prg"
        self.assertTrue(build.disk_read(d81, name, out), name)
        return out.read_bytes()

    def quiet_install(self, *args):
        with open(os.devnull, "w") as null:
            old, sys.stdout = sys.stdout, null
            try:
                build.install(*args)
            finally:
                sys.stdout = old

    def test_fresh_disk(self):
        d81 = self.disk([("game", b"\x01\x08\x00\x00")])
        self.quiet_install(d81, self.menu)
        names = [n for n, _ in build.disk_dir(d81)]
        self.assertEqual(names, ["game", "menu", "autoboot.c65"])
        self.assertEqual(self.read(d81, "autoboot.c65"), build.dispatcher_for(b"MENU"))
        self.assertEqual(self.read(d81, "menu"), self.menu.read_bytes())

    def test_another_programs_autoboot_is_kept(self):
        theirs = b"\x01\x20" + b"their boot"
        d81 = self.disk([("autoboot.c65", theirs)])
        self.quiet_install(d81, self.menu, "launcher")
        self.assertEqual(self.read(d81, "autoboot.old"), theirs)
        self.assertEqual(self.read(d81, "autoboot.c65"), build.dispatcher_for(b"LAUNCHER"))
        self.quiet_install(d81, self.menu, "launcher")                                # again: replaces only its own
        self.assertEqual(self.read(d81, "autoboot.old"), theirs)
        self.assertEqual([n for n, _ in build.disk_dir(d81)].count("autoboot.c65"), 1)

    def test_theme_written_and_choice_kept(self):
        d81 = self.disk([("game", b"\x01\x08\x00\x00")])
        self.quiet_install(d81, self.menu, "menu", build.check_settings(theme="Dark"))
        self.assertEqual(self.read(d81, "launcher.cfg,s"), b"default=dark\r")
        # the menu has since saved an F3 choice; a reinstall keeps it
        cfg = self.tmp / "cfg.seq"
        cfg.write_bytes(b"default=dark\rtheme=mega65\r")
        subprocess.run([build.c1541(), "-attach", str(d81), "-delete", "launcher.cfg",
                        "-write", str(cfg), "launcher.cfg,s"], capture_output=True, check=True)
        self.quiet_install(d81, self.menu, "menu", build.check_settings(theme="light", title="Games"))
        self.assertEqual(self.read(d81, "launcher.cfg,s"), b"default=light\rtitle=Games\rtheme=mega65\r")
        self.quiet_install(d81, self.menu, "menu", build.check_settings(title_from_disk=True))
        self.assertEqual(self.read(d81, "launcher.cfg,s"), b"usediskname=1\rdefault=light\rtheme=mega65\r")

    def test_will_not_overwrite_another_menu(self):
        d81 = self.disk([("menu", b"\x01\x08someone else's menu")])
        with self.assertRaises(SystemExit):
            self.quiet_install(d81, self.menu)


if __name__ == "__main__":
    unittest.main()
