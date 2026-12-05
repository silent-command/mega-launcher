/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* LAUNCHER.CFG: what the menu keeps on its disk.
 *
 * A SEQ file of lines NAME=VALUE, each ended by RETURN ($0D; a line feed
 * is taken too), in plain ASCII:
 *
 *   default=mega65       the disk's own theme (build.py install --theme)
 *   theme=neon           the theme chosen on the machine with F3
 *   title=FAST LAUNCHER  the large title, 30 characters at most (F7)
 *   usediskname=1        the title is the disk's own name instead (F7 F7)
 *   c64speed=1           C64 programs at 1 MHz, or 40 for full speed (F5)
 *
 * Themes go by name, upper or lower case. Any line may be missing, and
 * lines the menu does not know are kept as they are when it writes the
 * file again. A disk without the file shows the MEGA65 theme, the title
 * FAST LAUNCHER, and runs C64 programs at 1 MHz. */
#ifndef SETTINGS_H
#define SETTINGS_H

#define SETTINGS_FILE "LAUNCHER.CFG"
#define NO_THEME 0xff
#define TITLE_MAX 30

extern unsigned char cfg_default, cfg_theme;     /* theme numbers, or NO_THEME */
extern char cfg_title[TITLE_MAX + 1];            /* "" when not set */
extern unsigned char cfg_speed;                  /* 1 or 40, 0 when not set */
extern unsigned char cfg_diskname;               /* 1: the title is the disk's name */

/* The menu's themes, by number (menu.c). */
extern unsigned char n_themes;
const char *theme_name(unsigned char i);

void settings_load(void);

/* Writes the file with cfg_theme, cfg_title and cfg_speed in it. Returns
 * a CBMDOS_* code; the menu goes on without it if the disk cannot be
 * written. */
unsigned char settings_save(void);

#endif
