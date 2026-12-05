/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* The handoff block: how the menu, the dispatcher (AUTOBOOT.C65) and a
 * reset talk to each other.
 *
 * It is the one mega-menu (Net-Tools) uses, at the end of the 32 KB
 * colour RAM, so the two menus and the Net-Tools programs understand each
 * other: a Net-Tools program started from here keeps its network up and
 * its screen black between programs, as it does from its own menu. The
 * ROM's reset clears only the cells of the screen, and nothing in the
 * ROM uses the rest.
 *
 *   $FF87FF0  'M' 'N' 'C'   the magic
 *   $FF87FF3  state         below
 *   $FF87FF4  kind          what LAUNCH starts: KIND_MEGA65 or KIND_C64
 *   $FF87FF5  sel, high byte
 *   $FF87FF6  top, 2 bytes  the first item on screen
 *   $FF87FFE  (mega-menu's theme; this menu keeps its own on the disk)
 *   $FF87FFF  sel, low byte where its pointer was
 *   $FF87FE0  the program's name as it is on disk, 16 bytes, zero padded
 *
 * (mega-menu keeps a 10-letter name at $FF87FF4; this menu's names are up
 * to 16 letters, so they have the 16 bytes below the block.)
 *
 * The programs know nothing of it. When the machine is reset by the
 * KERNAL's reset entry, the ROM boots AUTOBOOT.C65 from the mounted disk,
 * and the dispatcher reads the state here to decide what the reset meant:
 *
 *   no magic   a cold start                     -> the menu
 *   IDLE       BASIC is in charge               -> nothing: READY.
 *   LAUNCH     the menu asked for NAME          -> RETURN, then RUN NAME
 *                                                  (a C64 program: GO64)
 *   RETURN     a program the menu started left  -> the menu
 *   MENU       the menu itself was reset        -> the menu
 *
 * The same numbers are written out again in src/autoboot.bas. */
#ifndef HANDOFF_H
#define HANDOFF_H

#define HANDOFF      0xff87ff0UL
#define HO_MAGIC0    77                  /* 'M' */
#define HO_MAGIC1    78                  /* 'N' */
#define HO_MAGIC2    67                  /* 'C' */
#define HO_STATE     3
#define HO_KIND      4
#define HO_SEL_HI    5
#define HO_TOP       6
#define HO_SEL       15
#define HO_NAME_AT   0xff87fe0UL
#define HO_NAME_LEN  16

#define HO_IDLE      1
#define HO_LAUNCH    2
#define HO_RETURN    3
#define HO_MENU      4

#define KIND_MEGA65  0                   /* loads at $2001: RUN "NAME" */
#define KIND_C64     1                   /* loads at $0801: GO64, and the starter in cart.h */

#endif
