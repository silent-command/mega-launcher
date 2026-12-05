/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* mega-launcher: a menu of the programs on the disk it is on.
 *
 * It reads the disk's directory itself (disk.c) and lists every PRG file
 * that loads at $2001 (a MEGA65 program, BASIC 65 or machine code with a
 * BASIC line) or at $0801 (a C64 program). Choosing one does not load it
 * from here: the menu leaves the name in the handoff block (handoff.h)
 * and resets the machine. The ROM then boots AUTOBOOT.C65, the
 * dispatcher, which runs the program from a clean BASIC as RUN "NAME"
 * typed by hand would, or for a C64 program goes to C64 mode, where the
 * starter the menu left at $8000 (cart.h) loads and runs it. When the
 * program resets in turn, the dispatcher brings the menu back.
 *
 * The menu looks after AUTOBOOT.C65 too (disk.c): it writes one naming
 * itself the first time it runs on a disk, keeps it up to date, and F1
 * turns it off and on.
 *
 * Eight themes. The first, the default, is the MEGA65's own look: BASIC's
 * white on blue, the selection a reversed bar, nothing moving. The other
 * seven are mega-menu's (Net-Tools): black, the disk's name large at the
 * top in a moving gradient. The disk keeps the choice (settings.c). The
 * 16 colours are redefined here and put back before leaving.
 *
 *   0       paper            border, background (black; blue in MEGA65)
 *   1       text
 *   2       dim text
 *   3       accent           key names, the C64 tag
 *   4       highlight        the selected row; it breathes
 *   6..15   the header's gradient, rotated a step a frame
 */
#include <string.h>
#include "mega65/memory.h"
#include "handoff.h"
#include "disk.h"
#include "m65_reset.h"
#include "platform/m65_cbmdos.h"
#include "settings.h"
#include "cart.h"

#define SCREEN      0x0800U
#define COLOUR_RAM  0xff80000UL
#define ROM_FONT    0x2d800UL            /* the ROM's lowercase set (ROM 920413) */
#define COLS 80
#define ROWS 25

#define C_TEXT 1
#define C_DIM 2
#define C_ACCENT 3
#define C_HILITE 4
#define C_GRAD0 6
#define N_GRAD 10

#define ROW_TITLE 1                      /* two rows of large letters */
#define ROW_RULE 4
#define ROW_SUB 5
#define ROW_LIST 7
#define LIST_ROWS 13
#define ROW_POS (ROW_LIST + LIST_ROWS)
#define ROW_RULE2 22
#define ROW_KEYS 23
#define COL_ARROW 15
#define COL_HOTKEY 17
#define COL_NAME 20
#define COL_KIND 40
#define COL_BLOCKS 48
#define RULE_FROM 8
#define RULE_TO 72

#define TILE_RULE 128
#define TILE_ARROW 129
#define TILE_BIG 130                     /* the title's tiles from here: 30 letters x 4, up to 249 */
#define ATTR_REV 0x20                    /* colour RAM: the cell reversed (VIC-III attributes, $D031 bit 5) */
#define BAR_FROM (COL_HOTKEY - 1)        /* the still theme's selection bar */
#define BAR_TO (COL_BLOCKS + 11)

/* The hotkeys, one an item down the list: 1-9, 0, then A-Z. */
static const char hotkeys[] = "1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ";
#define N_HOTKEYS 36

/* ---- themes --------------------------------------------------------- */

typedef struct { unsigned char r, g, b; } rgb;

typedef struct {
  const char *name;
  rgb text, dim, accent, hilite;
  unsigned char nkeys;                   /* 0: still, in the machine's own colours (apply_theme) */
  rgb keys[6];                           /* the gradient, a closed loop through these */
} theme;

/* The first is the MEGA65's own look and the default; then mega-menu's
 * colourings. The disk keeps the choice by name (settings.c), so the
 * order can change. */
static const theme themes[] = {
  { "MEGA65", {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, 0, { {0,0,0} } },
  { "Neon",   {0xd8,0xe8,0xff}, {0x60,0x70,0xa8}, {0x00,0xe5,0xff}, {0xff,0x60,0xd0}, 4,
    { {0x00,0xe5,0xff}, {0x30,0x60,0xff}, {0xa0,0x40,0xff}, {0xff,0x40,0xc0} } },
  { "Amber",   {0xff,0xd8,0x90}, {0xa0,0x68,0x20}, {0xff,0xb0,0x00}, {0xff,0xff,0xff}, 4,
    { {0xff,0x38,0x00}, {0xff,0x90,0x00}, {0xff,0xe0,0x40}, {0xff,0x90,0x00} } },
  { "Phosphor",{0x70,0xff,0x98}, {0x20,0x88,0x48}, {0xb8,0xff,0x40}, {0xff,0xff,0xff}, 3,
    { {0x00,0xff,0x60}, {0xa0,0xff,0x00}, {0x00,0xc8,0xa8} } },
  { "Ice",     {0xff,0xff,0xff}, {0x78,0x88,0x98}, {0x80,0xd0,0xff}, {0xff,0xff,0xff}, 3,
    { {0xff,0xff,0xff}, {0x60,0xb0,0xff}, {0x20,0x50,0xc0} } },
  { "Grayscale",{0xe0,0xe0,0xe0}, {0x70,0x70,0x70}, {0xb0,0xb0,0xb0}, {0xff,0xff,0xff}, 4,
    { {0xff,0xff,0xff}, {0x98,0x98,0x98}, {0x38,0x38,0x38}, {0x98,0x98,0x98} } },
  { "Sunset",  {0xff,0xe0,0xc8}, {0x98,0x60,0x80}, {0xff,0x90,0x50}, {0xff,0xf0,0x80}, 5,
    { {0xff,0xd0,0x40}, {0xff,0x70,0x30}, {0xf0,0x30,0x70}, {0x90,0x30,0xb0}, {0x40,0x30,0x90} } },
  { "Ocean",   {0xc8,0xf0,0xf0}, {0x40,0x80,0x90}, {0x30,0xe0,0xc0}, {0xff,0xff,0xff}, 4,
    { {0x00,0xf0,0xc0}, {0x00,0xa0,0xe0}, {0x10,0x40,0xb0}, {0x00,0xa0,0xe0} } },
};
#define N_THEMES (sizeof themes / sizeof themes[0])
#define STILL (!themes[cur_theme].nkeys)

static const unsigned char rule_tile[8] = { 0, 0, 0, 0xff, 0xff, 0, 0, 0 };
static const unsigned char arrow_tile[8] = { 0x00, 0x60, 0x78, 0x7e, 0x7e, 0x78, 0x60, 0x00 };

/* ---- state ---------------------------------------------------------- */

unsigned char n_themes = N_THEMES;
const char *theme_name(unsigned char i) { return themes[i].name; }

#define font ((unsigned char *)FONT_AT)     /* the ROM font, its upper half the menu's tiles (disk.h) */
static unsigned char saved_pal[3][16];
static unsigned char cur_theme, start_theme, phase, pulse;
static unsigned int sel, top;
static unsigned char title_sc[TITLE_MAX], title_len;
static unsigned char settings_changed;   /* F3, F5 or F7 since the menu started: saved on the way out */
#define DEFAULT_TITLE "FAST LAUNCHER"
#define C64_SPEED (cfg_speed ? cfg_speed : 1)    /* MHz: 1 unless the disk says 40 */
static char line[81];

/* ---- hardware ------------------------------------------------------- */

static unsigned char swap(unsigned char v) { return (unsigned char)((v << 4) | (v >> 4)); }

static void pal_set(unsigned char i, unsigned char r, unsigned char g, unsigned char b)
{
  POKE(0xd100 + i, swap(r & 0xfe));      /* red keeps its register's bit 4 clear */
  POKE(0xd200 + i, swap(g));
  POKE(0xd300 + i, swap(b));
}

static void pal_rgb(unsigned char i, const rgb *c) { pal_set(i, c->r, c->g, c->b); }

static void wait_frame(void)
{
  unsigned char f = PEEK(0xd7fa);
  while (PEEK(0xd7fa) == f) ;
}

static void screen_init(void)
{
  unsigned char i;
  POKE(0xd02f, 0x47); POKE(0xd02f, 0x53);                  /* the VIC-IV personality */
  POKE(0xd05d, PEEK(0xd05d) & 0x7f);                       /* hot registers off: what is set below stays */
  while (PEEK(0xd610)) POKE(0xd610, 0);
  POKE(0xd031, (PEEK(0xd031) | 0xa0) & 0xf7); POKE(0xd04c, 0x50);   /* 80 columns, 25 rows, attributes */
  POKE(0xd07b, 24);
  POKE(0xd060, 0x00); POKE(0xd061, 0x08); POKE(0xd062, 0x00);       /* the screen at $0800 */
  POKE(0xd063, PEEK(0xd063) & 0xf0);
  POKE(0xd058, 80); POKE(0xd059, 0); POKE(0xd05e, 80);
  POKE(0xd068, (unsigned int)font & 0xff); POKE(0xd069, (unsigned int)font >> 8); POKE(0xd06a, 0);
  for (i = 0; i < 16; i++) {
    saved_pal[0][i] = PEEK(0xd100 + i); saved_pal[1][i] = PEEK(0xd200 + i); saved_pal[2][i] = PEEK(0xd300 + i);
  }
}

static void screen_restore(void)
{
  unsigned char i;
  lfill(SCREEN, 0x20, COLS * ROWS);
  for (i = 0; i < 16; i++) {
    POKE(0xd100 + i, saved_pal[0][i]); POKE(0xd200 + i, saved_pal[1][i]); POKE(0xd300 + i, saved_pal[2][i]);
  }
}

/* ---- text ----------------------------------------------------------- */

static unsigned char screencode(char c)
{
  if (c >= 'a' && c <= 'z') return (unsigned char)(c - 'a' + 1);
  if (c == '@') return 0;
  return (unsigned char)c;               /* capitals, digits and punctuation sit at their ASCII codes */
}

/* A file name's byte as the screen shows it: letters as capitals, the way
 * a directory lists them, shifted letters small, the rest by the usual
 * PETSCII to screen code table. */
static unsigned char petscii_sc(unsigned char c)
{
  if (c >= 0x41 && c <= 0x5a) return c;
  if (c >= 0xc1 && c <= 0xda) return (unsigned char)(c - 0xc0);
  if (c >= 0x20 && c <= 0x3f) return c;
  if (c == 0x40) return 0;
  if (c >= 0x5b && c <= 0x5f) return (unsigned char)(c - 0x40);
  if (c >= 0x60 && c <= 0x7f) return (unsigned char)(c - 0x20);
  if (c >= 0xa0 && c <= 0xbf) return (unsigned char)(c - 0x40);
  if (c >= 0xe0 && c <= 0xfe) return (unsigned char)(c - 0x80);
  return '?';
}

static void put(unsigned char x, unsigned char y, unsigned char colour, const char *s)
{
  unsigned int at = (unsigned int)y * COLS + x;
  unsigned char n = (unsigned char)strlen(s), i;
  if (!n) return;
  for (i = 0; i < n; i++) POKE(SCREEN + at + i, screencode(s[i]));
  lfill(COLOUR_RAM + at, colour, n);
}

static void put_name(unsigned char x, unsigned char y, unsigned char colour, const unsigned char *s, unsigned char n)
{
  unsigned int at = (unsigned int)y * COLS + x;
  unsigned char i;
  if (!n) return;
  for (i = 0; i < n; i++) POKE(SCREEN + at + i, petscii_sc(s[i]));
  lfill(COLOUR_RAM + at, colour, n);
}

static void put_centred(unsigned char y, unsigned char colour, const char *s)
{
  put((unsigned char)((COLS - strlen(s)) / 2), y, colour, s);
}

static void clear_row(unsigned char y)
{
  lfill(SCREEN + (unsigned int)y * COLS, 0x20, COLS);
  lfill(COLOUR_RAM + (unsigned int)y * COLS, C_TEXT, COLS);   /* and the MEGA65 theme's reversed bar */
}

static char *add(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

static char *add_num(char *p, unsigned int n)
{
  char d[6];
  unsigned char i = 0;
  do { d[i++] = (char)('0' + n % 10); n /= 10; } while (n);
  while (i) *p++ = d[--i];
  *p = 0;
  return p;
}

/* A file name in plain text for a message: capitals, as on screen. */
static char *add_name(char *p, const unsigned char *s, unsigned char n)
{
  while (n--) {
    unsigned char c = *s++;
    if (c >= 0xc1 && c <= 0xda) c = (unsigned char)(c - 0x80 + 0x20);   /* shifted: small */
    else if (!(c >= 0x20 && c <= 0x5a)) c = '?';
    *p++ = (char)c;
  }
  *p = 0;
  return p;
}

/* ---- the header ----------------------------------------------------- */

/* Each source pixel doubled: 4 bits to 8. */
static const unsigned char twice[16] = {
  0x00, 0x03, 0x0c, 0x0f, 0x30, 0x33, 0x3c, 0x3f, 0xc0, 0xc3, 0xcc, 0xcf, 0xf0, 0xf3, 0xfc, 0xff
};

/* The font: the ROM's, then the menu's tiles in its upper half, and the
 * disk's name drawn twice the size, four tiles a letter. */
static void build_font(void)
{
  unsigned char i, j, q;
  lcopy(ROM_FONT, (unsigned long)(unsigned int)font, 2048);
  memcpy(font + TILE_RULE * 8, rule_tile, 8);
  memcpy(font + TILE_ARROW * 8, arrow_tile, 8);
  for (i = 0; i < title_len; i++) {
    const unsigned char *g = font + title_sc[i] * 8;
    for (q = 0; q < 4; q++) {            /* top left, top right, bottom left, bottom right */
      unsigned char *t = font + (TILE_BIG + i * 4 + q) * 8;
      for (j = 0; j < 8; j++) {
        unsigned char row = g[(q >> 1) * 4 + (j >> 1)];
        t[j] = twice[(q & 1) ? row & 0x0f : row >> 4];
      }
    }
  }
}

static unsigned char band(unsigned char x, unsigned char y)
{
  return (unsigned char)(C_GRAD0 + ((unsigned char)(x + y * 2) / 3) % N_GRAD);
}

static void draw_rule(unsigned char y)
{
  unsigned char x;
  unsigned int at = (unsigned int)y * COLS;
  for (x = RULE_FROM; x < RULE_TO; x++) {
    POKE(SCREEN + at + x, TILE_RULE);
    lpoke(COLOUR_RAM + at + x, band(x, y));
  }
}

static void draw_title(void)
{
  unsigned char i, q, x0 = (unsigned char)((COLS - title_len * 2) / 2), x, y;
  for (i = 0; i < title_len; i++)
    for (q = 0; q < 4; q++) {
      x = (unsigned char)(x0 + i * 2 + (q & 1));
      y = (unsigned char)(ROW_TITLE + (q >> 1));
      POKE(SCREEN + (unsigned int)y * COLS + x, title_sc[i] == ' ' ? ' ' : TILE_BIG + i * 4 + q);
      lpoke(COLOUR_RAM + (unsigned int)y * COLS + x, band(x, y));
    }
}

/* The title from plain text: the one set on this disk (F7, title= in
 * LAUNCHER.CFG), or FAST LAUNCHER. */
static void set_title_from(const char *t)
{
  unsigned char i;
  if (!*t) t = DEFAULT_TITLE;
  for (i = 0; i < TITLE_MAX && t[i]; i++) title_sc[i] = screencode(t[i]);
  title_len = i;
}

/* The disk's own name, as the directory shows it. */
static void set_title_from_disk(void)
{
  unsigned char i;
  for (i = 0; i < disk_name_len; i++) title_sc[i] = petscii_sc(disk_name[i]);
  title_len = disk_name_len;
}

/* The title the disk asks for: its own name (usediskname=1), the one
 * typed with F7, or FAST LAUNCHER. A disk with a blank name gets the
 * default. */
static void set_title(void)
{
  if (cfg_diskname && disk_name_len) set_title_from_disk();
  else set_title_from(cfg_title);
}

/* ---- the list ------------------------------------------------------- */

static void draw_item(unsigned int i)
{
  unsigned char y, on, hi = C_HILITE;
  const prog *p;
  char *e;
  if (i < top || i >= top + LIST_ROWS) return;
  y = (unsigned char)(ROW_LIST + (i - top));
  clear_row(y);
  if (i >= nprogs) return;
  p = &progs[i];
  on = (i == sel);
  if (on && STILL) {
    /* The MEGA65's own look: a reversed bar, everything on it in the paper's colour */
    lfill(COLOUR_RAM + (unsigned int)y * COLS + BAR_FROM, C_TEXT | ATTR_REV, BAR_TO - BAR_FROM);
    hi = C_TEXT | ATTR_REV;
  } else if (on) {
    POKE(SCREEN + (unsigned int)y * COLS + COL_ARROW, TILE_ARROW);
    lpoke(COLOUR_RAM + (unsigned int)y * COLS + COL_ARROW, C_HILITE);
    hi = C_HILITE;
  }
  if (i < N_HOTKEYS) {
    line[0] = hotkeys[i]; line[1] = 0;
    put(COL_HOTKEY, y, on ? hi : C_ACCENT, line);
  }
  put_name(COL_NAME, y, on ? hi : C_TEXT, p->name, p->len);
  put(COL_KIND, y, on ? hi : p->kind == KIND_C64 ? C_ACCENT : C_DIM, p->kind == KIND_C64 ? "C64" : "MEGA65");
  e = add_num(line, p->blocks);
  add(e, p->blocks == 1 ? " block" : " blocks");
  put((unsigned char)(COL_BLOCKS + 3 - (e - line)), y, on ? hi : C_DIM, line);
}

static void draw_position(void)
{
  char *e;
  clear_row(ROW_POS);
  if (nprogs <= LIST_ROWS) return;       /* all of them in view */
  e = add_num(line, sel + 1);
  e = add(e, " of ");
  add_num(e, nprogs);
  put((unsigned char)(COL_BLOCKS + 10 - strlen(line)), ROW_POS, C_DIM, line);
  if (top + LIST_ROWS < nprogs) put(COL_NAME, ROW_POS, C_DIM, "more below");
}

static void draw_list(void)
{
  unsigned int i;
  for (i = top; i < top + LIST_ROWS; i++) draw_item(i);
  if (!nprogs) put_centred(ROW_LIST + 2, C_DIM, "No programs on this disk.");
  draw_position();
}

/* ---- the lines below the header and at the bottom ------------------- */

static const char *autoboot_text(void)
{
  if (!own_len) return "Autoboot: menu not on disk";
  switch (autoboot) {
  case AB_ON: return "Autoboot on";
  case AB_STALE: return "Autoboot on (an old one)";
  case AB_OTHER: return "Autoboot: another program";
  default: return "Autoboot off";
  }
}

static void draw_sub(void)
{
  char *e = add_num(line, nprogs);
  e = add(e, nprogs == 1 ? " program   " : " programs   ");
  e = add(e, autoboot_text());
  e = add(e, C64_SPEED == 40 ? "   C64 at 40 MHz   Theme: " : "   C64 at 1 MHz   Theme: ");
  add(e, themes[cur_theme].name);
  clear_row(ROW_SUB);
  put_centred(ROW_SUB, C_DIM, line);
}

static void draw_keys(void)
{
  /* key, what it does. RETURN goes without saying. */
  static const char *const k[] = { "CRSR", "move", "1-Z", "start", "F1", "autoboot", "F3", "theme",
                                   "F5", "C64 speed", "F7", "title", "STOP", "quit" };
  unsigned char i, x, w = 0;
  for (i = 0; i < 14; i++) w = (unsigned char)(w + strlen(k[i]) + (i & 1 ? 2 : 1));
  x = (unsigned char)((COLS - w + 2) / 2);
  clear_row(ROW_KEYS);
  for (i = 0; i < 14; i += 2) {
    put(x, ROW_KEYS, C_ACCENT, k[i]);
    x = (unsigned char)(x + strlen(k[i]) + 1);
    put(x, ROW_KEYS, C_DIM, k[i + 1]);
    x = (unsigned char)(x + strlen(k[i + 1]) + 2);
  }
}

/* A line in place of the keys until the next key. */
static void message(const char *a, const char *b)
{
  unsigned char la = (unsigned char)strlen(a), lb = (unsigned char)strlen(b);
  unsigned char x = (unsigned char)((COLS - la - (lb ? lb + 1 : 0)) / 2);
  clear_row(ROW_KEYS);
  put(x, ROW_KEYS, C_DIM, a);
  if (lb) put((unsigned char)(x + la + 1), ROW_KEYS, C_TEXT, b);
}

/* ---- colour --------------------------------------------------------- */

static void gradient(unsigned char p, rgb *out)
{
  const theme *t = &themes[cur_theme];
  unsigned int pos = (unsigned int)p * t->nkeys;          /* key index in the high byte, fraction in the low */
  unsigned char k = (unsigned char)(pos >> 8), f = (unsigned char)pos;
  const rgb *a = &t->keys[k], *b = &t->keys[(unsigned char)(k + 1) % t->nkeys];
  out->r = (unsigned char)(a->r + (((int)b->r - a->r) * f) / 256);
  out->g = (unsigned char)(a->g + (((int)b->g - a->g) * f) / 256);
  out->b = (unsigned char)(a->b + (((int)b->b - a->b) * f) / 256);
}

/* One of the colours BASIC had when the menu started, as the palette
 * registers hold it. */
static void sys_rgb(unsigned char i, rgb *c)
{
  c->r = swap(saved_pal[0][i]); c->g = swap(saved_pal[1][i]); c->b = swap(saved_pal[2][i]);
}

static void apply_theme(void)
{
  const theme *t = &themes[cur_theme];
  unsigned char i;
  if (!t->nkeys) {
    /* The MEGA65's own: BASIC's white on its blue, borders and all, and
     * nothing moves. Taken from the palette the machine has, not written
     * down here. */
    rgb c;
    sys_rgb(6, &c); pal_rgb(0, &c);                  /* blue: the paper and the border */
    sys_rgb(1, &c); pal_rgb(C_TEXT, &c);             /* white */
    for (i = 0; i < N_GRAD; i++) pal_rgb((unsigned char)(C_GRAD0 + i), &c);   /* the title and rules: white */
    pal_rgb(C_HILITE, &c);
    sys_rgb(14, &c); pal_rgb(C_DIM, &c);             /* light blue */
    sys_rgb(3, &c); pal_rgb(C_ACCENT, &c);           /* cyan */
    return;
  }
  pal_set(0, 0, 0, 0);
  pal_rgb(C_TEXT, &t->text);
  pal_rgb(C_DIM, &t->dim);
  pal_rgb(C_ACCENT, &t->accent);
  pal_rgb(C_HILITE, &t->hilite);
}

static void animate(void)
{
  unsigned char i, lvl;
  rgb c;
  const rgb *h = &themes[cur_theme].hilite;
  if (STILL) return;
  phase = (unsigned char)(phase - 2);
  for (i = 0; i < N_GRAD; i++) {
    gradient((unsigned char)(phase + i * (256 / N_GRAD)), &c);
    pal_rgb((unsigned char)(C_GRAD0 + i), &c);
  }
  pulse = (unsigned char)(pulse + 4);
  lvl = (pulse & 0x80) ? (unsigned char)(255 - pulse) : pulse;       /* a triangle, 0..127 */
  lvl = (unsigned char)(160 + (lvl * 3) / 4);                        /* 63% to 100% */
  pal_set(C_HILITE, (unsigned char)(((unsigned int)h->r * lvl) >> 8), (unsigned char)(((unsigned int)h->g * lvl) >> 8),
          (unsigned char)(((unsigned int)h->b * lvl) >> 8));
}

static void draw_all(void)
{
  lfill(SCREEN, 0x20, COLS * ROWS);
  lfill(COLOUR_RAM, C_TEXT, COLS * ROWS);
  draw_title();
  draw_rule(ROW_RULE);
  draw_sub();
  draw_list();
  draw_rule(ROW_RULE2);
  draw_keys();
}

static void show(void)
{
  set_title();
  build_font();
  POKE(0xd020, 0); POKE(0xd021, 0);
  apply_theme();
  animate();
  draw_all();
}

/* ---- moving ---------------------------------------------------------- */

static void select(unsigned int n)
{
  unsigned int old = sel, was = top;
  if (!nprogs) return;
  sel = n;
  if (sel < top) top = sel;
  else if (sel >= top + LIST_ROWS) top = sel - (LIST_ROWS - 1);
  if (top != was) draw_list();
  else { draw_item(old); draw_item(sel); draw_position(); }
}

/* ---- the autoboot file ---------------------------------------------- */

static const char *disk_error(unsigned char err)
{
  switch (err) {
  case CBMDOS_ERR_PROT: return "The disk is write-protected.";
  case CBMDOS_ERR_FULL: return "The disk is full.";
  case CBMDOS_ERR_DIRFULL: return "The disk's directory is full.";
  case AB_ERR_NO_MENU: return "This menu's own file is not on the disk.";
  case AB_ERR_OLD_THERE: return "AUTOBOOT.OLD is in the way: remove it first.";
  default: return "The disk could not be written.";
  }
}

static unsigned char ask_yes(void)
{
  unsigned char k;
  for (;;) {
    wait_frame();
    animate();
    if (!(k = PEEK(0xd610))) continue;
    POKE(0xd610, 0);
    if (k == 'y' || k == 'Y') return 1;
    if (k == 'n' || k == 'N' || k == 0x03) return 0;
  }
}

/* After a write: the directory again, and the pointer kept in range. */
static void rescan(void)
{
  disk_scan();
  if (sel >= nprogs) sel = nprogs ? nprogs - 1 : 0;
  if (top > sel) top = sel;
  draw_sub();
  draw_list();
}

static void toggle_autoboot(void)
{
  unsigned char err;
  if (!own_len) { message(disk_error(AB_ERR_NO_MENU), ""); return; }
  if (autoboot == AB_ON || autoboot == AB_STALE) {
    unsigned char old = have_old;        /* before the rescan, which finds it gone */
    err = autoboot_off();
    rescan();
    if (err) message(disk_error(err), "");
    else message("Autoboot off:", old ? "the disk's own AUTOBOOT.C65 is back." : "renamed AUTOBOOT.OFF.");
    return;
  }
  if (autoboot == AB_OTHER) {
    if (have_old) { message(disk_error(AB_ERR_OLD_THERE), ""); return; }
    message("This disk boots another program. Replace it? It is kept as AUTOBOOT.OLD.", "Y/N");
    if (!ask_yes()) { draw_keys(); return; }
  }
  err = autoboot_on();
  rescan();
  if (err) message(disk_error(err), "");
  else message("Autoboot on:", "a reset comes back to this menu.");
}

/* ---- the title and the C64 speed -------------------------------------- */

static void redraw_title(void)
{
  build_font();
  clear_row(ROW_TITLE); clear_row(ROW_TITLE + 1);
  draw_title();
}

/* The disk's name as plain text, for the editor's line: letters as
 * capitals, anything without an ASCII form as a space. */
static unsigned char disk_name_text(char *out)
{
  unsigned char i;
  for (i = 0; i < disk_name_len; i++) {
    unsigned char c = disk_name[i];
    if (c >= 0xc1 && c <= 0xda) c = (unsigned char)(c - 0x80 + 0x20);   /* shifted: small */
    else if (!(c >= 0x20 && c <= 0x5a)) c = ' ';
    out[i] = (char)c;
  }
  out[i] = 0;
  return i;
}

/* F7: a new title, typed on the bottom line and shown large as it is
 * typed. F7 again puts in the disk's own name, and keeps the title tied
 * to it (usediskname=1) unless it is then typed over. RETURN keeps it,
 * RUN/STOP puts the old one back. An empty title, or FAST LAUNCHER
 * itself, is the default and leaves no title= line. */
static void edit_title(void)
{
  static char buf[TITLE_MAX + 1];
  unsigned char n, k, from_disk = cfg_diskname && disk_name_len;
  if (from_disk) n = disk_name_text(buf);
  else { strcpy(buf, cfg_title[0] ? cfg_title : DEFAULT_TITLE); n = (unsigned char)strlen(buf); }
  for (;;) {
    clear_row(ROW_KEYS);
    put(2, ROW_KEYS, C_ACCENT, "Title:");
    put(9, ROW_KEYS, from_disk ? C_DIM : C_TEXT, buf);
    lfill(COLOUR_RAM + (unsigned int)ROW_KEYS * COLS + 9 + n, C_TEXT | ATTR_REV, 1);   /* the cursor */
    put(40, ROW_KEYS, C_DIM, "RETURN keeps, F7 disk name, STOP cancels");   /* to column 79 */
    do { wait_frame(); animate(); } while (!(k = PEEK(0xd610)));
    POKE(0xd610, 0);
    if (k == 0x0d) break;
    if (k == 0x03) { set_title(); redraw_title(); draw_keys(); return; }
    if (k == 0xf7) {                                                           /* the disk's name */
      if (!disk_name_len) continue;
      n = disk_name_text(buf);
      from_disk = 1;
      set_title_from_disk();
      redraw_title();
      continue;
    }
    if (k == 0x14) { if (n) buf[--n] = 0; }                                    /* DEL */
    else if (n < TITLE_MAX && ((k >= 0x20 && k <= 0x40) || (k >= 'A' && k <= 'Z') || (k >= 'a' && k <= 'z'))) {
      buf[n++] = (char)k; buf[n] = 0;
    } else continue;
    from_disk = 0;                                                             /* typed over: a title of its own */
    set_title_from(buf);
    redraw_title();
  }
  cfg_diskname = from_disk;
  if (from_disk) cfg_title[0] = 0;
  else {
    while (n && buf[n - 1] == ' ') buf[--n] = 0;                               /* no trailing spaces */
    strcpy(cfg_title, strcmp(buf, DEFAULT_TITLE) ? buf : "");
  }
  settings_changed = 1;
  set_title(); redraw_title(); draw_keys();
}

/* F5: C64 programs at 1 MHz, as a C64 runs them, or at the full 40. */
static void toggle_speed(void)
{
  cfg_speed = C64_SPEED == 1 ? 40 : 1;
  settings_changed = 1;
  draw_sub();
  message(cfg_speed == 1 ? "C64 programs now run at 1 MHz," : "C64 programs now run at 40 MHz,",
          cfg_speed == 1 ? "as on a C64." : "the MEGA65's full speed.");
}

/* ---- leaving -------------------------------------------------------- */

static void leave(unsigned char state)
{
  lpoke(HANDOFF + 0, HO_MAGIC0); lpoke(HANDOFF + 1, HO_MAGIC1); lpoke(HANDOFF + 2, HO_MAGIC2);
  if (settings_changed) {                 /* F3, F5 or F7: the disk keeps them */
    if (cur_theme != start_theme) cfg_theme = cur_theme;
    settings_save();
  }
  lpoke(HANDOFF + HO_SEL, (unsigned char)sel);
  lpoke(HANDOFF + HO_SEL_HI, (unsigned char)(sel >> 8));
  lpoke(HANDOFF + HO_TOP, (unsigned char)top);
  lpoke(HANDOFF + HO_TOP + 1, (unsigned char)(top >> 8));
  lpoke(HANDOFF + HO_STATE, state);
  screen_restore();
  m65_reset();
}

static void start(unsigned int i)
{
  const prog *p = &progs[i];
  unsigned char j;
  char *e;
  e = add(line, "Starting ");
  add_name(e, p->name, p->len);
  message(line, p->kind == KIND_C64 ? "in C64 mode" : "");
  for (j = 0; j < HO_NAME_LEN; j++) lpoke(HO_NAME_AT + j, j < p->len ? p->name[j] : 0);
  lpoke(HANDOFF + HO_KIND, p->kind);
  if (p->kind == KIND_C64) {
    /* The starter, with the name in it, where the C64 KERNAL will find
     * it after GO64. Nothing of the menu is needed above $8000 now. */
    static unsigned char c[CART_LEN];
    memcpy(c, cart, CART_LEN);
    c[CART_NAMELEN_AT] = p->len;
    memcpy(c + CART_NAME_AT, p->name, p->len);
    c[CART_SPEED_AT] = C64_SPEED == 40 ? 65 : 64;   /* the MEGA65's POKE 0: 64 is 1 MHz, 65 is 40 */
    lcopy((unsigned long)(unsigned int)c, CART_AT, CART_LEN);
  }
  leave(HO_LAUNCH);
}

/* ---- main ----------------------------------------------------------- */

int main(void)
{
  unsigned char k, err = 0, wrote = 0;
  char *e;

  /* No interrupts while the menu runs: it needs none (keys come from
   * $D610, time from the frame counter, and it leaves by a reset), and the
   * KERNAL's IRQ runs the ROM DOS's floppy housekeeping, which turned the
   * drive's motor off under the menu's own F011 reads. With a real disk in
   * the drive every read then failed and was retried (2026-12-05); a disk
   * image has no motor and never showed it. */
  __asm__ volatile("sei");
  mega65_io_enable();
  if (lpeek(HANDOFF + 0) == HO_MAGIC0 && lpeek(HANDOFF + 1) == HO_MAGIC1 && lpeek(HANDOFF + 2) == HO_MAGIC2) {
    sel = lpeek(HANDOFF + HO_SEL) | ((unsigned int)lpeek(HANDOFF + HO_SEL_HI) << 8);
    top = lpeek(HANDOFF + HO_TOP) | ((unsigned int)lpeek(HANDOFF + HO_TOP + 1) << 8);
  }
  lpoke(HANDOFF + HO_STATE, HO_MENU);

  disk_scan();
  /* The theme: the one chosen on this disk with F3, else the disk's
   * default, else the MEGA65's own. */
  settings_load();
  cur_theme = cfg_theme < N_THEMES ? cfg_theme : cfg_default < N_THEMES ? cfg_default : 0;
  start_theme = cur_theme;
  /* The disk boots this menu unless the user said otherwise: a disk with
   * no AUTOBOOT.C65 gets one, and an old one of this menu's is renewed.
   * Another program's is left alone, and so is AUTOBOOT.OFF. */
  if (own_len && (autoboot == AB_NONE || autoboot == AB_STALE)) {
    wrote = autoboot == AB_NONE ? 1 : 2;
    err = autoboot_on();
    disk_scan();
  }
  if (sel >= nprogs) sel = 0;
  if (top > sel || sel >= top + LIST_ROWS)               /* the page as it was, if it still shows the pointer */
    top = sel >= LIST_ROWS ? sel - (LIST_ROWS - 1) : 0;
#ifdef AUTOSEL
  sel = AUTOSEL; top = 0;                /* for the emulator tests */
#endif

  screen_init();
  show();
  if (err) message(disk_error(err), "Autoboot was not written.");
  else if (wrote == 1) message("Autoboot on: a reset now comes back to this menu.", "F1 turns it off.");

#ifdef AUTOPICK
  { unsigned char f; for (f = 0; f < 150; f++) { wait_frame(); animate(); } start(AUTOPICK); }
#endif
#ifdef AUTOQUIT
  { unsigned char f; for (f = 0; f < 150; f++) { wait_frame(); animate(); } leave(HO_IDLE); }
#endif

  for (;;) {
    wait_frame();
    animate();
    k = PEEK(0xd610);
    if (!k) continue;
    POKE(0xd610, 0);
    draw_keys();                          /* a message lasts until the next key */
    if (k == 0x11) select(nprogs ? (sel + 1) % nprogs : 0);                      /* cursor down */
    else if (k == 0x91) select(nprogs ? (sel + nprogs - 1) % nprogs : 0);        /* cursor up */
    else if (k == 0x1d) select(sel + LIST_ROWS < nprogs ? sel + LIST_ROWS : nprogs - 1);   /* right: a page on */
    else if (k == 0x9d) select(sel > LIST_ROWS ? sel - LIST_ROWS : 0);           /* left: a page back */
    else if (k == 0x13) select(0);                                               /* HOME */
    else if (k == 0x93) select(nprogs - 1);                                      /* CLR: the last */
    else if (k == 0x0d) { if (nprogs) start(sel); }
    else if (k == 0xf1) toggle_autoboot();
    else if (k == 0xf3) {                 /* the list too: the MEGA65 theme marks the pointer with a bar, the others with an arrow */
      cur_theme = (unsigned char)((cur_theme + 1) % N_THEMES);
      apply_theme(); draw_list(); draw_sub();
      settings_changed = 1;
    }
    else if (k == 0xf5) toggle_speed();
    else if (k == 0xf7) edit_title();
    else if (k == 0x03) {                                                         /* RUN/STOP */
      e = add(line, "Exiting to BASIC.");
      if (own_len) { e = add(e, " RUN \""); e = add_name(e, own_name, own_len); add(e, "\" brings this back."); }
      message(line, "");
      leave(HO_IDLE);
    }
    else {                                                                        /* a hotkey: 1-9, 0, A-Z */
      const char *h;
      if (k >= 'a' && k <= 'z') k = (unsigned char)(k - 0x20);
      for (h = hotkeys; *h && *h != (char)k; h++) ;
      if (*h && (unsigned int)(h - hotkeys) < nprogs) { select((unsigned int)(h - hotkeys)); start(sel); }
    }
  }
}
