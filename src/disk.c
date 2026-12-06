/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* The disk the menu runs from: see disk.h.
 *
 * A 1581 directory starts at track 40 sector 3, eight 32-byte entries a
 * block: type, first track and sector, 16 name bytes padded with $A0, and
 * the size in blocks at 30-31. A program's load address is the first two
 * bytes of its first block's data. */
#include <string.h>
#include "mega65/memory.h"
#include "disk.h"
#include "handoff.h"
#include "platform/m65_f011.h"
#include "platform/m65_cbmdos.h"
#include "dispatcher.h"

unsigned int nprogs;
unsigned char disk_name[16], disk_name_len;
unsigned char own_name[17], own_len;
unsigned char autoboot, have_old;
unsigned char dir_blocks;
unsigned char renamed_name[17], renamed_len;

static unsigned char rename_file(const unsigned char *from, const unsigned char *to);

char scr_dos_name[17];                   /* platform/m65_cbmdos.c's name buffer */

static unsigned char dirbuf[256], blk[256];
static unsigned char want[DISPATCHER_LEN];           /* the AUTOBOOT.C65 this menu would write */

static const unsigned char AB_NAME[] = "AUTOBOOT.C65";
static const unsigned char OFF_NAME[] = "AUTOBOOT.OFF";
static const unsigned char OLD_NAME[] = "AUTOBOOT.OLD";

/* The program's own extent, from the linker: it loads at $2001 and ends
 * at __data_end, so its file is that plus the two-byte load address. */
extern char __data_start[], __data_end[];

static unsigned char name_is(const unsigned char *e, const unsigned char *s)
{
  unsigned char i;
  for (i = 0; i < 16; i++) {
    unsigned char c = *s ? *s++ : 0xa0;
    if (e[i] != c) return 0;
  }
  return 1;
}

/* Does the file whose chain starts at (t, s) hold exactly `len` bytes of
 * `data`? Reads at most a few blocks: the files compared are small. */
static unsigned char file_is(unsigned char t, unsigned char s, const unsigned char *data, unsigned int len)
{
  unsigned int at = 0, n;
  unsigned char guard = 0;
  while (t && guard++ < 8) {
    if (f011_read_block(t, s, blk) != F011_OK) return 0;
    n = blk[0] ? 254 : (unsigned int)(blk[1] > 1 ? blk[1] - 1 : 0);
    if (at + n > len || memcmp(blk + 2, data + at, n)) return 0;
    at += n;
    t = blk[0]; s = blk[1];
  }
  return at == len && !t;
}

/* Is the program `blocks` long whose first block is in blk this menu?
 * Its size must match, and its second and third blocks (code, which
 * nothing changes at run time) must be what is in memory. */
static unsigned char file_is_me(unsigned int blocks)
{
  unsigned int len = (unsigned int)__data_end - 0x2001U + 2, at;
  unsigned char k;
  if (blocks != (len + 253) / 254 || blocks < 4) return 0;
  for (k = 1; k <= 2; k++) {
    at = 0x1fffU + 254U * k;             /* where block k's bytes are in memory */
    if (at + 254 > (unsigned int)__data_start) break;
    if (!blk[0] || f011_read_block(blk[0], blk[1], blk) != F011_OK) return 0;
    if (memcmp(blk + 2, (const void *)at, 254)) return 0;
  }
  return 1;
}

static void make_want(void)
{
  unsigned char i;
  memcpy(want, dispatcher, DISPATCHER_LEN);
  for (i = 0; i <= 16; i++)               /* the name, its closing quote, spaces to the end of the field */
    want[DISPATCHER_NAME_AT + i] = i < own_len ? own_name[i] : i == own_len ? '"' : ' ';
}

static unsigned char is_dispatcher(void)          /* the first block, in blk */
{
  return !memcmp(blk + 2 + DISPATCHER_MARK_AT, dispatcher + DISPATCHER_MARK_AT, DISPATCHER_MARK_LEN);
}

unsigned char disk_scan(void)
{
  unsigned char t = 40, s = 3, e, i, guard = 0;
  unsigned char ab_t = 0, ab_s = 0, ab_ours = 0, off_ours = 0;
  unsigned char stray[17], stray_len = 0;
  unsigned char *d;
  unsigned int load, blocks;

  nprogs = 0; own_len = 0; autoboot = AB_NONE; have_old = 0; dir_blocks = 0;
  f011_start(DRIVE);
  if (f011_read_block(40, 0, dirbuf) != F011_OK) { f011_stop(); return 0; }
  /* The disk's name, from the header: the title when the disk says so
   * (usediskname=1 in LAUNCHER.CFG). Padded with $A0 and often spaces. */
  for (i = 0; i < 16 && dirbuf[4 + i] != 0xa0; i++) disk_name[i] = dirbuf[4 + i];
  while (i && disk_name[i - 1] == ' ') i--;
  disk_name_len = i;

  /* First pass: everything, and this menu's own file among them. */
  while (t && guard++ < 40) {
    if (f011_read_block(t, s, dirbuf) != F011_OK) { f011_stop(); return 0; }
    dir_blocks++;
    for (e = 0; e < 8; e++) {
      d = dirbuf + e * 32;
      if ((d[2] & 0x8f) != 0x82) continue;          /* closed PRG files only */
      blocks = d[30] | ((unsigned int)d[31] << 8);
      if (f011_read_block(d[3], d[4], blk) != F011_OK) continue;
      load = blk[2] | ((unsigned int)blk[3] << 8);
      if (name_is(d + 5, AB_NAME)) {
        ab_t = d[3]; ab_s = d[4];
        if ((ab_ours = is_dispatcher())) continue;
      }
      if (name_is(d + 5, OFF_NAME) && is_dispatcher()) { off_ours = 1; continue; }
      if (name_is(d + 5, OLD_NAME)) have_old = 1;
      else if (is_dispatcher()) {
        /* This menu's AUTOBOOT.C65 under another name: some tools drop
         * the ".C65" when they copy it. Not a program to list; below it
         * gets its name back if the disk has no AUTOBOOT.C65. */
        if (!stray_len) {
          for (i = 0; i < 16 && d[5 + i] != 0xa0; i++) stray[i] = d[5 + i];
          stray[i] = 0; stray_len = i;
        }
        continue;
      }
      if (load == 0x2001 && !own_len && file_is_me(blocks)) {
        for (i = 0; i < 16 && d[5 + i] != 0xa0; i++) own_name[i] = d[5 + i];
        own_len = i; own_name[i] = 0;
        continue;
      }
      if ((load != 0x2001 && load != 0x0801) || nprogs >= MAX_PROGS) continue;
      {
        prog *p = &progs[nprogs++];
        for (i = 0; i < 16 && d[5 + i] != 0xa0; i++) p->name[i] = d[5 + i];
        p->len = i;
        p->kind = load == 0x0801 ? KIND_C64 : KIND_MEGA65;
        p->blocks = blocks;
      }
    }
    t = dirbuf[0]; s = dirbuf[1];
  }

  /* Then AUTOBOOT.C65: this menu's as it would write it now, an older or
   * other one of its own, or another program's. */
  if (ab_t) {
    if (!ab_ours) autoboot = AB_OTHER;
    else {
      make_want();
      autoboot = own_len && file_is(ab_t, ab_s, want, DISPATCHER_LEN) ? AB_ON : AB_STALE;
    }
  } else if (off_ours) autoboot = AB_OFF;
  f011_stop();

  /* A stray one, and no AUTOBOOT.C65 nor AUTOBOOT.OFF: renamed, so the
   * ROM finds it again. The same directory entry, so a disk whose
   * directory cannot grow takes it too. Then the directory once more. */
  if (stray_len && !ab_t && !off_ours && !renamed_len && !rename_file(stray, AB_NAME)) {
    memcpy(renamed_name, stray, 17); renamed_len = stray_len;
    return disk_scan();
  }
  return 1;
}

/* Renames a file: its directory entry gets the new name. The caller has
 * made sure the new name is not taken. */
static unsigned char rename_file(const unsigned char *from, const unsigned char *to)
{
  unsigned char t = 40, s = 3, e, i, guard = 0, err;
  f011_start(DRIVE);
  while (t && guard++ < 40) {
    if (f011_read_block(t, s, dirbuf) != F011_OK) break;
    for (e = 0; e < 8; e++) {
      unsigned char *d = dirbuf + e * 32;
      if ((d[2] & 0x0f) == 0 || !name_is(d + 5, from)) continue;
      for (i = 0; i < 16; i++) d[5 + i] = *to ? *to++ : 0xa0;
      err = f011_write_block(t, s, dirbuf);
      f011_stop();
      return err == F011_OK ? CBMDOS_OK : err == F011_ERR_PROT ? CBMDOS_ERR_PROT : CBMDOS_ERR_IO;
    }
    t = dirbuf[0]; s = dirbuf[1];
  }
  f011_stop();
  return CBMDOS_ERR_NOTFOUND;
}

unsigned char autoboot_on(void)
{
  volatile unsigned int i;
  unsigned char err;
  if (!own_len) return AB_ERR_NO_MENU;
  if (autoboot == AB_OTHER) {
    if (have_old) return AB_ERR_OLD_THERE;
    if ((err = rename_file(AB_NAME, OLD_NAME))) return err;
  } else if (autoboot == AB_ON || autoboot == AB_STALE) {
    if ((err = cbmdos_delete((const char *)AB_NAME, DRIVE))) return err;
  }
  cbmdos_delete((const char *)OFF_NAME, DRIVE);       /* there or not */
  make_want();
  if ((err = cbmdos_create_as((const char *)AB_NAME, DRIVE, CBMDOS_TYPE_PRG))) return err;
  /* The index is volatile: kept in a register, its count down was
   * miscompiled (build.py check_word_ops), and the loop wrote until the
   * disk was full. */
  for (i = 0; i < DISPATCHER_LEN; i++)
    if ((err = cbmdos_put(want[i]))) return err;
  return cbmdos_close();
}

unsigned char autoboot_off(void)
{
  unsigned char err;
  cbmdos_delete((const char *)OFF_NAME, DRIVE);       /* an older one */
  if ((err = rename_file(AB_NAME, OFF_NAME))) return err;
  if (have_old) return rename_file(OLD_NAME, AB_NAME);
  return CBMDOS_OK;
}
