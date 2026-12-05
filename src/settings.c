/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* LAUNCHER.CFG: see settings.h. */
#include <string.h>
#include "settings.h"
#include "disk.h"
#include "platform/m65_cbmdos.h"

unsigned char cfg_default = NO_THEME, cfg_theme = NO_THEME;
char cfg_title[TITLE_MAX + 1];
unsigned char cfg_speed;
unsigned char cfg_diskname;

#define CFG_MAX 255
static char cfg[CFG_MAX + 1];
static unsigned char cfg_len;

static char lower(char c)
{
  unsigned char u = (unsigned char)c;
  if (u >= 0xc1 && u <= 0xda) u = (unsigned char)(u - 0x60);      /* shifted PETSCII letters */
  if (u >= 'A' && u <= 'Z') u = (unsigned char)(u + 0x20);
  return (char)u;
}

/* Does the text at s, `n` long, name the same thing as the C string w? */
static unsigned char same(const char *s, unsigned char n, const char *w)
{
  unsigned char i;
  for (i = 0; i < n; i++)
    if (!w[i] || lower(s[i]) != lower(w[i])) return 0;
  return !w[n];
}

static unsigned char theme_number(const char *s, unsigned char n)
{
  unsigned char i;
  for (i = 0; i < n_themes; i++)
    if (same(s, n, theme_name(i))) return i;
  return NO_THEME;
}

/* The keys the menu writes itself; every other line is kept as it was. */
static unsigned char owned(const char *k, unsigned char kn)
{
  return same(k, kn, "theme") || same(k, kn, "title") || same(k, kn, "c64speed") || same(k, kn, "usediskname");
}

/* Calls fn for each line: its key, the key's length, its value and the
 * value's length, and the line's start and end in cfg. */
static void each_line(void (*fn)(const char *k, unsigned char kn, const char *v, unsigned char vn,
                                 unsigned char from, unsigned char to))
{
  unsigned char at = 0, start, eq;
  while (at < cfg_len) {
    start = at; eq = 0;
    while (at < cfg_len && cfg[at] != '\r' && cfg[at] != '\n') {
      if (cfg[at] == '=' && !eq) eq = at;
      at++;
    }
    if (eq) fn(cfg + start, (unsigned char)(eq - start), cfg + eq + 1, (unsigned char)(at - eq - 1), start, at);
    if (at < cfg_len) at++;               /* the line's end */
  }
}

static void read_line(const char *k, unsigned char kn, const char *v, unsigned char vn,
                      unsigned char from, unsigned char to)
{
  (void)from; (void)to;
  if (same(k, kn, "default")) cfg_default = theme_number(v, vn);
  else if (same(k, kn, "theme")) cfg_theme = theme_number(v, vn);
  else if (same(k, kn, "title")) {
    if (vn > TITLE_MAX) vn = TITLE_MAX;
    memcpy(cfg_title, v, vn);
    cfg_title[vn] = 0;
  }
  else if (same(k, kn, "c64speed")) cfg_speed = same(v, vn, "40") ? 40 : same(v, vn, "1") ? 1 : 0;
  else if (same(k, kn, "usediskname")) cfg_diskname = same(v, vn, "1");
}

void settings_load(void)
{
  cfg_default = cfg_theme = NO_THEME;
  cfg_title[0] = 0;
  cfg_speed = 0;
  cfg_diskname = 0;
  cfg_len = (unsigned char)cbmdos_load(SETTINGS_FILE, DRIVE, (unsigned long)(unsigned int)cfg, CFG_MAX);
  each_line(read_line);
}

/* The new file: the lines kept, then the menu's own. */
static char out[CFG_MAX + 1];
static unsigned char out_len;

static void keep_line(const char *k, unsigned char kn, const char *v, unsigned char vn,
                      unsigned char from, unsigned char to)
{
  (void)v; (void)vn;
  if (owned(k, kn) || out_len + (to - from) + 1 > CFG_MAX - 70) return;   /* room left for the menu's own lines */
  memcpy(out + out_len, cfg + from, to - from);
  out_len = (unsigned char)(out_len + (to - from));
  out[out_len++] = '\r';
}

static void put_line(const char *key, const char *value, unsigned char fold)
{
  for (; *key; key++) out[out_len++] = *key;
  out[out_len++] = '=';
  for (; *value; value++) out[out_len++] = fold ? lower(*value) : *value;
  out[out_len++] = '\r';
}

unsigned char settings_save(void)
{
  unsigned char i, err;
  out_len = 0;
  each_line(keep_line);
  if (cfg_theme != NO_THEME) put_line("theme", theme_name(cfg_theme), 1);
  if (cfg_title[0]) put_line("title", cfg_title, 0);
  if (cfg_speed) put_line("c64speed", cfg_speed == 40 ? "40" : "1", 0);
  if (cfg_diskname) put_line("usediskname", "1", 0);
  cbmdos_delete(SETTINGS_FILE, DRIVE);                  /* there or not */
  if (!out_len) return CBMDOS_OK;                        /* nothing to keep: no file */
  if ((err = cbmdos_create(SETTINGS_FILE, DRIVE))) return err;
  for (i = 0; i < out_len; i++)
    if ((err = cbmdos_put((unsigned char)out[i]))) return err;
  if ((err = cbmdos_close())) return err;
  memcpy(cfg, out, out_len);                             /* what is on the disk now */
  cfg_len = out_len;
  return CBMDOS_OK;
}
