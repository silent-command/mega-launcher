#!/usr/bin/env python3
# Copyright 2026 Justin Cameron
# SPDX-License-Identifier: Apache-2.0
"""Assemble the C64 starter: a RAM "cartridge" that loads and runs one
C64 program after GO64.

The C64 KERNAL's reset looks for the bytes C3 C2 CD 38 30 ("CBM80") at
$8004 and, if they are there, jumps through ($8000) instead of starting
BASIC. On the MEGA65 (ROM 920413) GO64 ends in that reset, and $8000 is
ordinary RAM, so a block left there by the menu takes over once the
machine is in C64 mode. It then:

  - clears the signature, so any later reset is an ordinary one;
  - does what the KERNAL would have done: IOINIT ($F7A8 on the MEGA65),
    RAMTAS, RESTOR, CINT, then BASIC's own start (vectors, RAM, banner);
  - copies its second half to the cassette buffer ($033C), out of the
    way of a program that loads over $8000, and runs it there:
    LOAD "NAME",8 to $0801, the CPU speed the menu asked for (POKE 0,64
    for 1 MHz, 65 for 40), then the same steps as RUN.

If the LOAD fails it leaves the machine at C64 BASIC's READY.

The addresses were read from ROM 920413's C64 KERNAL and BASIC, which
match the stock C64 ROMs apart from IOINIT.

usage: make_cart.py OUT.h      (a C header: the bytes, and where the name goes)
"""
import sys

CART_AT = 0x8000
LOADER_AT = 0x033C
NAME_MAX = 16

# A few opcodes are all this needs: (mnemonic, mode) -> opcode.
OPS = {
    ("lda", "imm"): 0xA9, ("lda", "absx"): 0xBD, ("sta", "abs"): 0x8D, ("sta", "absx"): 0x9D,
    ("sta", "zp"): 0x85, ("stx", "zp"): 0x86, ("sty", "zp"): 0x84,
    ("ldx", "imm"): 0xA2, ("ldy", "imm"): 0xA0, ("jsr", "abs"): 0x20, ("jmp", "abs"): 0x4C,
    ("jmp", "ind"): 0x6C, ("bcs", "rel"): 0xB0, ("bpl", "rel"): 0x10, ("bne", "rel"): 0xD0, ("beq", "rel"): 0xF0, ("dex", ""): 0xCA,
    ("lda", "abs"): 0xAD, ("inc", "abs"): 0xEE,
    ("sei", ""): 0x78, ("cli", ""): 0x58, ("cld", ""): 0xD8, ("txs", ""): 0x9A,
}
SIZE = {"": 1, "imm": 2, "zp": 2, "rel": 2, "abs": 3, "absx": 3, "ind": 3}


def assemble(prog, origin):
    """prog: a list of labels (str ending in ':'), ('.byte', [..]) and
    (mnemonic, mode, operand) where operand is a number, a label, or
    ('<', label) / ('>', label). Returns (bytes, {label: address})."""
    labels, pc = {}, origin
    for item in prog:                                   # pass 1: addresses
        if isinstance(item, str):
            labels[item[:-1]] = pc
        elif item[0] == ".byte":
            pc += len(item[1])
        else:
            pc += SIZE[item[1]]
    out = bytearray()

    def value(v):
        if isinstance(v, tuple):
            a = labels[v[1]]
            return a & 0xFF if v[0] == "<" else a >> 8
        return labels[v] if isinstance(v, str) else v

    for item in prog:                                   # pass 2: bytes
        if isinstance(item, str):
            continue
        if item[0] == ".byte":
            out += bytes(item[1])
            continue
        mnem, mode = item[0], item[1]
        out.append(OPS[(mnem, mode)])
        if mode == "":
            continue
        v = value(item[2])
        if mode == "rel":
            d = v - (origin + len(out) + 1)
            assert -128 <= d <= 127, f"branch out of range: {item}"
            out.append(d & 0xFF)
        elif SIZE[mode] == 2:
            assert 0 <= v <= 0xFF, item
            out.append(v)
        else:
            out += bytes((v & 0xFF, v >> 8))
    return bytes(out), labels


LOADER = [
    "loader:",
    ("lda", "imm", 0x80), ("sta", "zp", 0x9D),          # MSGFLG: SEARCHING FOR / LOADING
    "namelen:",
    ("lda", "imm", 0),                                  # the name's length: patched with the name
    ("ldx", "imm", ("<", "name")), ("ldy", "imm", (">", "name")),
    ("jsr", "abs", 0xFFBD),                             # SETNAM
    ("lda", "imm", 1), ("ldx", "imm", 8), ("ldy", "imm", 0),
    ("jsr", "abs", 0xFFBA),                             # SETLFS 1,8,0: to the address in X/Y
    ("lda", "imm", 0), ("ldx", "imm", 0x01), ("ldy", "imm", 0x08),
    ("jsr", "abs", 0xFFD5),                             # LOAD to $0801
    ("bcs", "rel", "failed"),
    ("stx", "zp", 0x2D), ("sty", "zp", 0x2E),           # VARTAB: the program's end
    "speed:",
    ("lda", "imm", 0),                                  # the speed: patched by the menu
    ("beq", "rel", "run"),                              # 0: as GO64 left it
    ("sta", "zp", 0x00),                                # 64: 1 MHz, 65: 40 MHz (the MEGA65's POKE 0)
    "run:",
    ("jsr", "abs", 0xA533),                             # LNKPRG
    ("jsr", "abs", 0xA659),                             # TXTPTR to the start, CLR
    ("jmp", "abs", 0xA7AE),                             # NEWSTT: run it
    "failed:",
    ("jmp", "ind", 0xA002),                             # BASIC's warm start: READY.
    "name:",
    (".byte", [0] * NAME_MAX),
]


def build():
    loader, ll = assemble(LOADER, LOADER_AT)
    head = [
        (".byte", [0x0A, 0x80, 0x0A, 0x80]),            # cold and warm (RESTORE) vectors: start
        (".byte", [0xC3, 0xC2, 0xCD, 0x38, 0x30]),      # CBM80
        "stage:",
        (".byte", [0]),
        "start:",
        ("sei", ""), ("ldx", "imm", 0xFF), ("txs", ""), ("cld", ""),
        # First time here, straight from the reset vector: let the MEGA65's
        # own C64 start run (VIC, speed, ROMs), which ends in the stock reset
        # and so brings us back here a second time.
        ("lda", "abs", "stage"), ("bne", "rel", "second"),
        ("inc", "abs", "stage"),
        ("jmp", "abs", 0xE4C0),
        "second:",
        ("lda", "imm", 0), ("sta", "abs", 0x8004),      # disarm
        ("jsr", "abs", 0xF7A8),                         # IOINIT (the MEGA65's)
        ("jsr", "abs", 0xFD50),                         # RAMTAS
        ("jsr", "abs", 0xFD15),                         # RESTOR
        ("jsr", "abs", 0xFF5B),                         # CINT
        ("cli", ""),
        ("jsr", "abs", 0xE453),                         # BASIC: vectors
        ("jsr", "abs", 0xE3BF),                         # BASIC: RAM
        ("jsr", "abs", 0xE422),                         # BASIC: banner, NEW
        ("ldx", "imm", len(loader) - 1),
        "copy:",
        ("lda", "absx", "payload"), ("sta", "absx", LOADER_AT),
        ("dex", ""), ("bpl", "rel", "copy"),
        ("jmp", "abs", LOADER_AT),
        "payload:",
        (".byte", list(loader)),
    ]
    cart, cl = assemble(head, CART_AT)
    assert cl["start"] == 0x800A, "the vectors point at $800A"
    assert len(loader) <= 0x3FC - LOADER_AT, "the loader must fit the cassette buffer"
    base = cl["payload"] - CART_AT
    return cart, base + ll["namelen"] - LOADER_AT + 1, base + ll["name"] - LOADER_AT, base + ll["speed"] - LOADER_AT + 1


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    cart, len_at, name_at, speed_at = build()
    with open(sys.argv[1], "w") as f:
        f.write("/* Generated by tools/make_cart.py: do not edit. */\n")
        f.write(f"#define CART_AT 0x{CART_AT:04x}U\n#define CART_LEN {len(cart)}\n")
        f.write(f"#define CART_NAMELEN_AT {len_at}   /* the name's length */\n")
        f.write(f"#define CART_NAME_AT {name_at}     /* the name, {NAME_MAX} bytes at most */\n")
        f.write(f"#define CART_SPEED_AT {speed_at}    /* 0 as GO64 left it, 64 1 MHz, 65 40 MHz */\n")
        f.write("static const unsigned char cart[CART_LEN] = {\n")
        for i in range(0, len(cart), 12):
            f.write("  " + ", ".join(f"0x{b:02x}" for b in cart[i:i + 12]) + ",\n")
        f.write("};\n")


if __name__ == "__main__":
    main()
