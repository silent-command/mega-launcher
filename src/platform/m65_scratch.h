/* Copyright 2026 Justin Cameron
 * SPDX-License-Identifier: Apache-2.0 */
/* The one scratch buffer platform/m65_cbmdos.c takes from the clients' own
 * m65_scratch.h: the name it is working on. It is defined in disk.c. */
#ifndef M65_SCRATCH_H
#define M65_SCRATCH_H
extern char scr_dos_name[17];
#define SCR_DOS_NAME scr_dos_name
#endif
