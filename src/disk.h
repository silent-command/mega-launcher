/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* The disk the menu runs from: its programs, and its AUTOBOOT.C65.
 *
 * Everything goes through the F011 controller and the family's CBM DOS
 * code (platform/), not the KERNAL, so the menu needs no interrupts and
 * no ROM mapped. It works on drive 0, device 8: the drive the ROM boots
 * AUTOBOOT.C65 from and the one RUN and LOAD use. */
#ifndef DISK_H
#define DISK_H

#define DRIVE 0
#define MAX_PROGS 296                    /* a 1581 directory holds 296 files */

typedef struct {
  unsigned char name[16];                /* as on disk (PETSCII), not padded */
  unsigned char len;
  unsigned char kind;                    /* KIND_MEGA65 or KIND_C64 (handoff.h) */
  unsigned int blocks;
} prog;

/* The list, 296 x 20 bytes: at a fixed place in bank 0 between the
 * starter a C64 program needs at $8000-$8077 (menu.c start) and the soft
 * stack, which grows down from $D000. In .bss it would reach past $8000. */
#define PROGS_AT 0x9000U
#define progs ((prog *)PROGS_AT)

/* The menu's font, 2 KB, after the list ($A720) and far below the stack:
 * in .bss it pushed the menu past $8000. The VIC reads it from anywhere. */
#define FONT_AT 0xa800U
extern unsigned int nprogs;
extern unsigned char disk_name[16], disk_name_len;   /* the header's name, as on disk (PETSCII) */
extern unsigned char own_name[17], own_len;      /* this menu's file, if it is on the disk */

/* What AUTOBOOT.C65 is. */
#define AB_NONE   0                      /* there is none */
#define AB_ON     1                      /* this menu's, as it should be */
#define AB_STALE  2                      /* this menu's, but an older one or naming another file */
#define AB_OFF    3                      /* none, and AUTOBOOT.OFF says the user turned it off */
#define AB_OTHER  4                      /* another program's */
extern unsigned char autoboot;
extern unsigned char have_old;           /* AUTOBOOT.OLD is there */
extern unsigned char dir_blocks;         /* the directory's blocks: 37 at most, 8 entries each */

/* A copy of this menu's AUTOBOOT.C65 that disk_scan found under another
 * name (some tools drop ".C65") and renamed back: that name, else 0. */
extern unsigned char renamed_name[17], renamed_len;

/* Reads the directory: the programs, the title, the menu's own name, the
 * autoboot state. Renames a stray AUTOBOOT.C65 back (renamed_name).
 * Returns 0 if the disk could not be read. */
unsigned char disk_scan(void);

/* Writes this menu's AUTOBOOT.C65, moving another program's aside to
 * AUTOBOOT.OLD first and removing AUTOBOOT.OFF. */
unsigned char autoboot_on(void);

/* Renames this menu's AUTOBOOT.C65 to AUTOBOOT.OFF, and puts AUTOBOOT.OLD
 * back as AUTOBOOT.C65 if there is one. */
unsigned char autoboot_off(void);

/* Errors from the two above, besides CBMDOS_* (platform/m65_cbmdos.h). */
#define AB_ERR_NO_MENU   20              /* the menu's own file is not on this disk */
#define AB_ERR_OLD_THERE 21              /* AUTOBOOT.OLD is in the way */
#define DIR_BLOCKS_MAX 37                /* track 40, sectors 3-39 */

#endif
