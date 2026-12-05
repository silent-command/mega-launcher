#!/usr/bin/env python3
# Copyright 2026 Justin Cameron
# SPDX-License-Identifier: Apache-2.0
"""Build mega-launcher, and put it on disks.

  python3 build.py                     the menu (bin/menu.prg) and bin/LAUNCHER-DEMO.D81
  python3 build.py menu                the menu only
  python3 build.py release             the files a release carries, in bin/release:
                                       MENU.PRG, AUTOBOOT.C65 (starting MENU) and the demo disk
  python3 build.py install DISK.D81 [NAME] [--theme THEME] [--title TEXT | --title-from-disk] [--c64speed 1|40]
                                       put the menu on an existing disk image as NAME
                                       (default MENU), with an AUTOBOOT.C65 that starts it;
                                       the options go into the disk's LAUNCHER.CFG

`install` keeps everything else on the disk. If the disk boots another
program already, that AUTOBOOT.C65 is renamed AUTOBOOT.OLD, the way the
menu itself does it; turning autoboot off in the menu (F1) puts it back.

Themes: mega65 (the default), neon, amber, phosphor, ice, grayscale,
sunset, ocean. The title is FAST LAUNCHER unless set; C64 programs run
at 1 MHz unless --c64speed 40. The menu keeps these in LAUNCHER.CFG on
the disk and changes them with F3, F7 and F5 (src/settings.h).

Overrides: LLVM_MOS_DIR, LIBC_SRC, C1541, PETCAT,
MENU_DEFINES (e.g. "AUTOPICK=2" for tests that cannot press keys).
"""
import os, platform, re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
GEN = BUILD / "gen"
BIN = ROOT / "bin"
FAMILY = ROOT.parent
IS_WINDOWS = platform.system() == "Windows"
LIBC_SRC = Path(os.environ.get("LIBC_SRC", FAMILY / "mega65-libc")).resolve()
LIBC_BUILD = BUILD / "libc"
SOURCES = ["menu.c", "disk.c", "settings.c", "m65_reset.c", "platform/m65_f011.c", "platform/m65_cbmdos.c"]
MARK = b"MEGA-LAUNCHER DISPATCHER"         # the REM in src/autoboot.bas, as PETSCII
MENU_MARK = b"Autoboot: another program"   # a string only the menu holds: an older menu may be replaced
DEMO = "LAUNCHER-DEMO.D81"
THEMES = ["mega65", "neon", "amber", "phosphor", "ice", "grayscale", "sunset", "ocean"]   # menu.c themes[]
SETTINGS = "launcher.cfg"
TITLE_MAX = 30                             # src/settings.h

sys.path.insert(0, str(ROOT / "tools"))


def die(msg):
    print(f"error: {msg}", file=sys.stderr); sys.exit(1)


def run(cmd, **kw):
    print("  " + " ".join(Path(c).name if os.sep in str(c) else str(c) for c in cmd))
    if subprocess.run([str(c) for c in cmd], **kw).returncode != 0:
        die("command failed")


def find_tool(exe, roots=(), env=None):
    if env and os.environ.get(env):
        return os.environ[env]
    name = exe + (".exe" if IS_WINDOWS else "")
    for r in roots:
        cand = Path(r) / "bin" / name
        if cand.is_file():
            return str(cand)
    found = shutil.which(name)
    if found:
        return found
    for cand in ("/opt/homebrew/bin/" + name, "/usr/local/bin/" + name):
        if Path(cand).is_file():
            return cand
    die(f"{exe} not found")


def mos_clang():
    roots = [os.environ["LLVM_MOS_DIR"]] if os.environ.get("LLVM_MOS_DIR") else []
    roots += [Path.home() / "llvm-mos", "/opt/llvm-mos", "/usr/local/llvm-mos"]
    return find_tool("mos-mega65-clang", roots)


def ensure_libc():
    lib = LIBC_BUILD / "src" / "libmega65libc.a"
    if lib.is_file():
        return lib
    if not LIBC_SRC.is_dir():
        die(f"mega65-libc not found at {LIBC_SRC}; set LIBC_SRC")
    print("building mega65-libc for llvm-mos:")
    prefix = Path(mos_clang()).parent.parent
    run(["cmake", f"-DCMAKE_PREFIX_PATH={prefix}", "-B", LIBC_BUILD, "-S", LIBC_SRC], stdout=subprocess.DEVNULL)
    run(["cmake", "--build", LIBC_BUILD], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return lib


# ---- the dispatcher ------------------------------------------------------

def petcat_basic(src, version="-w65", load=None):
    """Tokenize a BASIC listing; returns the PRG's bytes."""
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "out.prg"
        cmd = [find_tool("petcat", env="PETCAT"), version] + (["-l", load] if load else []) + ["-o", out, "--", src]
        if subprocess.run([str(c) for c in cmd], capture_output=True).returncode != 0:
            die(f"petcat could not tokenize {src}")
        return out.read_bytes()


def dispatcher_template():
    """AUTOBOOT.C65 with its name field still blank: (bytes, name offset, mark offset)."""
    data = petcat_basic(ROOT / "src" / "autoboot.bas")
    field = b'"' + b"@" * 16 + b'"'
    if data.count(field) != 1 or MARK not in data:
        die("src/autoboot.bas must hold the 16-@ name field and the REM mark once each")
    return data, data.index(field) + 1, data.index(MARK)


def dispatcher_for(name, template=None):
    """AUTOBOOT.C65 starting the menu file `name` (PETSCII bytes, 1-16):
    the name, its closing quote, then spaces to the end of the field, which
    BASIC skips. The menu does the same on the machine (disk.c make_want)."""
    data, at, _ = template or dispatcher_template()
    if not 1 <= len(name) <= 16 or b'"' in name:
        die("a menu name is 1 to 16 characters, without quotes")
    field = name + b'"' + b" " * (16 - len(name))
    return data[:at] + field + data[at + 17:]


def gen_headers():
    GEN.mkdir(parents=True, exist_ok=True)
    run([sys.executable, ROOT / "tools" / "make_cart.py", GEN / "cart.h"])
    data, name_at, mark_at = dispatcher_template()
    if mark_at + len(MARK) > 254:
        die("the dispatcher's mark must be in its first block")
    with open(GEN / "dispatcher.h", "w") as f:
        f.write("/* Generated by build.py from src/autoboot.bas: do not edit. */\n")
        f.write(f"#define DISPATCHER_LEN {len(data)}\n#define DISPATCHER_NAME_AT {name_at}\n")
        f.write(f"#define DISPATCHER_MARK_AT {mark_at}\n#define DISPATCHER_MARK_LEN {len(MARK)}\n")
        f.write("static const unsigned char dispatcher[DISPATCHER_LEN] = {\n")
        for i in range(0, len(data), 12):
            f.write("  " + ", ".join(f"0x{b:02x}" for b in data[i:i + 12]) + ",\n")
        f.write("};\n")


# ---- the menu ------------------------------------------------------------

def symbol(map_text, name):
    m = re.search(r"^\s*([0-9a-f]+)\s+[0-9a-f]+\s+[0-9a-f]+\s+\d+\s+" + re.escape(name) + r" = ", map_text, re.M)
    return int(m.group(1), 16) if m else None


def check_word_ops(elf):
    """Stop if a 45GS02 word instruction (DEW, INW, ASW, ROW) works on a
    zero-page address nothing else in its function uses.

    llvm-mos (clang 23.0.0git, c798c31) miscompiled autoboot_on's write
    loop that way (2026-12-05): link-time optimisation moved the loop's
    count from __rc22 to a static zero-page slot everywhere but in the DEW
    that counted it down. The count never reached zero, and the loop wrote
    until the disk was full. The menu ran correctly by luck of register
    allocation until then, so this check runs on every build."""
    objdump = Path(mos_clang()).parent / ("llvm-objdump" + (".exe" if IS_WINDOWS else ""))
    if not objdump.is_file():
        print("  (llvm-objdump not found: the word-instruction check is skipped)")
        return
    out = subprocess.run([str(objdump), "-d", "--mcpu=mos45gs02", str(elf)], capture_output=True, text=True).stdout
    bad = []
    for func in re.split(r"\n(?=[0-9a-f]+ <[^>]+>:)", out):
        m = re.match(r"[0-9a-f]+ <([^>]+)>:", func)
        if not m:
            continue
        ops = []
        for line in func.splitlines()[1:]:
            p = line.split("\t")
            if len(p) < 3:
                continue
            a = re.match(r"\(?\[?\$([0-9a-f]{1,2})\b", p[2].split(";")[0].strip())
            ops.append((p[1].strip(), int(a.group(1), 16) if a else None, line.strip()))
        for mn, z, line in ops:
            if mn in ("dew", "inw", "asw", "row") and z is not None:
                if not any(o[1] in (z, z + 1) and o[2] != line for o in ops):
                    bad.append(f"{m.group(1)}: {line}")
    if bad:
        die("the compiler left a word instruction on an address nothing else uses "
            "(see check_word_ops):\n  " + "\n  ".join(bad))


def build_menu():
    clang = mos_clang(); lib = ensure_libc()
    gen_headers()
    BIN.mkdir(exist_ok=True)
    prg, mapfile = BIN / "menu.prg", BIN / "menu.map"
    extra = [f"-D{d}" for d in os.environ.get("MENU_DEFINES", "").split()]
    print("menu:")
    run([clang, "-Os", "-I", LIBC_SRC / "include", "-I", GEN, "-I", ROOT / "src",
         "-Wall", "-Wextra", "-Werror", *extra, *[ROOT / "src" / s for s in SOURCES], lib,
         f"-Wl,-Map={mapfile}", "-o", prg])
    check_word_ops(Path(str(prg) + ".elf"))
    text = mapfile.read_text()
    bss_end = symbol(text, "__bss_end")
    if bss_end is None:
        die("no __bss_end in the map")
    # A C64 program's starter goes to $8000 on the way out (menu.c start):
    # nothing the menu still needs then may be there.
    if bss_end > 0x8000:
        die(f"the menu reaches ${bss_end:04x}: it must stay below $8000, where the C64 starter goes")
    print(f"  {prg.name}: {prg.stat().st_size} bytes, $2001-${bss_end:04x} in use")
    return prg


# ---- disks ---------------------------------------------------------------

def c1541():
    return find_tool("c1541", env="C1541")


def disk_dir(d81):
    """[(name, type)] of a disk's files, in directory order (names as c1541 shows them)."""
    out = subprocess.run([c1541(), "-attach", str(d81), "-dir"], capture_output=True, text=True).stdout
    return [(m.group(1), m.group(2)) for m in re.finditer(r'^\d+\s+"([^"]+)"\s+(prg|seq|usr|rel|del)', out, re.M)]


def disk_read(d81, name, dest):
    r = subprocess.run([c1541(), "-attach", str(d81), "-read", name, str(dest)], capture_output=True, text=True)
    return r.returncode == 0 and Path(dest).is_file()


def settings_with(old, values):
    """LAUNCHER.CFG's text with the given NAME=VALUE lines set (a value of
    None leaves that line out), every other line kept as it was."""
    keys = {k.encode() for k in values}
    lines = [l for l in re.split(rb"[\r\n]", old) if l and l.split(b"=")[0].lower() not in keys]
    new = [f"{k}={v}".encode("ascii") for k, v in values.items() if v is not None]
    return b"".join(l + b"\r" for l in new + lines)


def check_settings(theme=None, title=None, c64speed=None, title_from_disk=False):
    """The install options, checked: {name: value} for settings_with."""
    out = {}
    if title_from_disk:
        if title is not None:
            die("--title and --title-from-disk: one or the other")
        out["usediskname"] = "1"
        out["title"] = None
    if theme is not None:
        if theme.lower() not in THEMES:
            die(f"themes: {', '.join(THEMES)}")
        out["default"] = theme.lower()
    if title is not None:
        if len(title) > TITLE_MAX or any(not (" " <= c <= "@" or c.isascii() and c.isalpha()) for c in title):
            die(f"a title is up to {TITLE_MAX} letters, digits, spaces and punctuation")
        out["title"] = title if title and title != "FAST LAUNCHER" else None
        out["usediskname"] = None
    if c64speed is not None:
        if c64speed not in ("1", "40"):
            die("--c64speed is 1 or 40 (MHz)")
        out["c64speed"] = c64speed
    return out


def install(d81, menu, name="menu", settings=None):
    """Put the menu on the disk image `d81` as `name`, with its AUTOBOOT.C65,
    and the `settings` from check_settings in its LAUNCHER.CFG."""
    d81 = Path(d81)
    if not d81.is_file():
        die(f"{d81} not found")
    name = name.lower()
    petname = name.upper().encode("ascii")
    template = dispatcher_template()
    files = dict(disk_dir(d81))
    cmds = []
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        if name in files:
            if not disk_read(d81, name, tmp / "old") or MENU_MARK not in (tmp / "old").read_bytes():
                die(f'"{name}" on {d81.name} is some other program: give the menu another name')
            cmds += ["-delete", name]
        if "autoboot.c65" in files:
            ours = disk_read(d81, "autoboot.c65", tmp / "ab") and MARK in (tmp / "ab").read_bytes()[:256]
            if ours:
                cmds += ["-delete", "autoboot.c65"]
            elif "autoboot.old" in files:
                die(f"{d81.name} boots another program, and has an AUTOBOOT.OLD already: move one of them first")
            else:
                cmds += ["-rename", "autoboot.c65", "autoboot.old"]
                print(f"  the disk's own AUTOBOOT.C65 is kept as AUTOBOOT.OLD")
        if "autoboot.off" in files:
            cmds += ["-delete", "autoboot.off"]
        if settings:
            old = b""
            if SETTINGS in files:
                old = (tmp / "cfg").read_bytes() if disk_read(d81, SETTINGS + ",s", tmp / "cfg") else b""
                cmds += ["-delete", SETTINGS]
            text = settings_with(old, settings)
            if text:
                cfg = tmp / "launcher.cfg"
                cfg.write_bytes(text)
                cmds += ["-write", cfg, SETTINGS + ",s"]
        ab = tmp / "autoboot.c65"
        ab.write_bytes(dispatcher_for(petname, template))
        cmds += ["-write", menu, name, "-write", ab, "autoboot.c65"]
        run([c1541(), "-attach", d81, *cmds], stdout=subprocess.DEVNULL)
    print(f"installed on {d81}")


def build_demo(menu):
    """A disk to try the menu on: MEGA65 and C64 programs, and files it
    should leave out of its list."""
    work = BUILD / "demo"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    progs = []                                       # (file, disk name)
    for src in sorted((ROOT / "demo").glob("*.bas")):
        c64 = src.stem.endswith("64")
        data = petcat_basic(src, "-w2" if c64 else "-w65", "0801" if c64 else None)
        out = work / (src.stem + ".prg")
        out.write_bytes(data)
        progs.append((out, src.stem.replace("_", " ")))
    for i in range(1, 15):                           # enough to scroll
        listing = work / f"filler{i}.bas"
        listing.write_text(f'10 print "this is filler program {i}."\n')
        out = work / f"filler{i}.prg"
        out.write_bytes(petcat_basic(listing))
        progs.append((out, f"filler {i:02d}"))
    data = work / "table.prg"
    data.write_bytes(bytes([0x00, 0xC0]) + bytes(range(256)))   # loads at $C000: not a program to run
    notes = work / "notes.seq"
    notes.write_bytes(b"NOT A PROGRAM\r")
    tmp = work / DEMO
    cmd = [c1541(), "-format", "launcher demo,ld", "d81", tmp]
    for path, name in progs:
        cmd += ["-write", path, name]
    cmd += ["-write", data, "table", "-write", notes, "notes,s"]
    print("demo disk:")
    run(cmd, stdout=subprocess.DEVNULL)
    install(tmp, menu)
    shutil.copy(tmp, BIN / DEMO)
    run([c1541(), "-attach", BIN / DEMO, "-dir"])


def build_release(menu):
    """bin/release: what a GitHub release carries. MENU.PRG and an
    AUTOBOOT.C65 that starts it, to copy onto any disk together (the
    menu file must be called MENU there), and the demo disk."""
    build_demo(menu)
    out = BIN / "release"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    shutil.copy(menu, out / "MENU.PRG")
    (out / "AUTOBOOT.C65").write_bytes(dispatcher_for(b"MENU"))
    shutil.copy(BIN / DEMO, out / DEMO)
    with tempfile.TemporaryDirectory() as tmp:                # the demo's own must be the same file
        if not disk_read(BIN / DEMO, "autoboot.c65", Path(tmp) / "ab") or \
                (Path(tmp) / "ab").read_bytes() != (out / "AUTOBOOT.C65").read_bytes():
            die("the demo disk's AUTOBOOT.C65 differs from the release's")
    print("release files:")
    for f in sorted(out.iterdir()):
        print(f"  {f.name}: {f.stat().st_size} bytes")


def main():
    args = sys.argv[1:]
    target = args[0] if args else "all"
    if target == "install":
        opts = {}
        if "--title-from-disk" in args:
            args.remove("--title-from-disk")
            opts["title_from_disk"] = True
        for opt in ("--theme", "--title", "--c64speed"):
            if opt in args:
                i = args.index(opt)
                if i + 1 >= len(args):
                    die(f"{opt} needs a value")
                opts[opt[2:]] = args[i + 1]
                del args[i:i + 2]
        if len(args) not in (2, 3):
            die("usage: build.py install DISK.D81 [NAME] [--theme THEME] [--title TEXT | --title-from-disk] [--c64speed 1|40]")
        settings = check_settings(**opts)
        install(args[1], build_menu(), args[2] if len(args) == 3 else "menu", settings)
    elif target == "menu":
        build_menu()
    elif target == "all":
        build_demo(build_menu())
    elif target == "release":
        build_release(build_menu())
    else:
        die("usage: build.py [all|menu|release|install DISK.D81 [NAME] [--theme THEME] [--title TEXT | --title-from-disk] [--c64speed 1|40]]")
    return 0


if __name__ == "__main__":
    sys.exit(main())
