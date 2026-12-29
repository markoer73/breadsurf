/*
 * BreadSurf 64 - Standalone C64/C128/GEOS Tabbed Network Browser
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @file c64_hw.h
 * @brief C64 VIC-II color constants, PETSCII key constants, and hand-written
 *        6510 assembly hot-path primitives (src/asm/c64_hot.S).
 */

#ifndef BREADSURF_C64_HW_H
#define BREADSURF_C64_HW_H

#include <stdint.h>

/* Standard VIC-II 16-color palette indices. */
#define BS_COLOR_BLACK      0u
#define BS_COLOR_WHITE      1u
#define BS_COLOR_RED        2u
#define BS_COLOR_CYAN       3u
#define BS_COLOR_VIOLET     4u
#define BS_COLOR_GREEN      5u
#define BS_COLOR_BLUE       6u
#define BS_COLOR_YELLOW     7u
#define BS_COLOR_ORANGE     8u
#define BS_COLOR_BROWN      9u
#define BS_COLOR_LIGHTRED   10u
#define BS_COLOR_GRAY1      11u
#define BS_COLOR_GRAY2      12u
#define BS_COLOR_LIGHTGREEN 13u
#define BS_COLOR_LIGHTBLUE  14u
#define BS_COLOR_GRAY3      15u

/* Raw C64 KERNAL GETIN ($FFE4) PETSCII special key codes. */
#define BS_KEY_STOP      0x03u
#define BS_KEY_ENTER     0x0Du
#define BS_KEY_CURS_DOWN 0x11u
#define BS_KEY_HOME      0x13u
#define BS_KEY_DEL       0x14u
#define BS_KEY_ESC       0x1Bu
#define BS_KEY_CURS_RIGHT 0x1Du
#define BS_KEY_F7        0x88u
#define BS_KEY_CURS_UP   0x91u
#define BS_KEY_CLR       0x93u
#define BS_KEY_CURS_LEFT 0x9Du
/* Authentic C64/C128 GEOS & C64 OS Commodore-key clipboard hotkeys (KERNAL $EB48). */
#define BS_KEY_CBM_A     0xB0u  /* C=+A: Select All */
#define BS_KEY_CBM_C     0xBCu  /* C=+C: Copy */
#define BS_KEY_CBM_X     0xBDu  /* C=+X: Cut */
#define BS_KEY_CBM_V     0xBEu  /* C=+V: Paste */

#ifndef BREADSURF_HOST_TEST
/** @brief Install RAM IRQ/NMI trampolines at $FFFA-$FFFF and bank out KERNAL ($01=$35). */
void bs_asm_kernal_bank_on(void);

/** @brief Restore KERNAL ROM mapping ($01=$36) before exit or chain-load. */
void bs_asm_kernal_bank_off(void);

/** @brief Copy @p len bytes from RAM underneath I/O ($D000-$DFFF, $01=$34) into @p dst. */
void bs_asm_ioram_read(uint8_t *dst, uint16_t len, uint16_t ioram_addr);

/** @brief Copy @p len bytes from @p src into RAM underneath I/O ($D000-$DFFF, $01=$34). */
void bs_asm_ioram_write(const uint8_t *src, uint16_t len, uint16_t ioram_addr);

/** @brief Poll C64 KERNAL GETIN ($FFE4); returns 0 when queue empty. */
uint8_t bs_asm_kernal_getin(void);

/** @brief Wait for clean transition into VIC-II raster line $FF. */
void bs_asm_wait_vblank(void);

/** @brief Fill one 40-column Screen + Color RAM row in 6510 assembly. */
void bs_asm_fill_row(uint8_t *scr, uint8_t *col, uint8_t scode, uint8_t color);

/** @brief Clear entire 40x25 Screen RAM ($0400) and Color RAM ($D800). */
void bs_asm_clear_screen(void);

/**
 * @brief Fast 6510 burst read from CS8900A RxTxData at @p io_data_addr.
 *
 * @param dst Destination RAM buffer.
 * @param len Byte count to read (low-byte-first word pairs).
 * @param io_data_addr CS8900A data port (e.g. $DE08/$DE00/$DE18/$DF08/$DF88).
 */
void bs_asm_cs8900a_read(uint8_t *dst, uint16_t len, uint16_t io_data_addr);

/**
 * @brief Fast 6510 burst write to CS8900A RxTxData at @p io_data_addr.
 *
 * @param src Source RAM buffer.
 * @param len Frame bytes in @p src (caller pads to >= 60 bytes).
 * @param io_data_addr CS8900A data port (e.g. $DE08/$DE00/$DE18/$DF08/$DF88).
 */
void bs_asm_cs8900a_write(const uint8_t *src, uint16_t len,
                          uint16_t io_data_addr);

/** @brief Atomically read the 24-bit KERNAL jiffy clock ($00A0-$00A2). */
uint32_t bs_asm_read_jiffy24(void);

/**
 * @brief Load a PRG file from IEC device @p dev directly to @p dst.
 *
 * Reads via KERNAL OPEN/CHKIN/CHRIN, skips the 2-byte PRG load-address header,
 * and rejects any file whose data payload exceeds @p max_len (BTM-002 bounded
 * disk loader).
 *
 * @return Loaded data byte count, or 0 on missing/oversized/error.
 */
uint16_t bs_asm_kernal_load_file(const char *name, uint8_t name_len,
                                 uint8_t dev, uint8_t *dst, uint16_t max_len);

/**
 * @brief Save @p len bytes at @p src as a PRG file on IEC device @p dev.
 *
 * Scratches any existing file via command channel 15 ("S0:<name>") before
 * calling KERNAL SAVE ($FFD8). Returns 1 on success, 0 on error/write-protect.
 */
uint8_t bs_asm_kernal_save_file(const char *name, uint8_t name_len,
                                uint8_t dev, const uint8_t *src, uint16_t len);

/**
 * @brief Chain-load and execute a C64 PRG from @p dev via $033C trampoline.
 *
 * Preserves $0390-$03B3 handoff block. Returns 0 cleanly if file is missing.
 */
uint8_t bs_asm_chain_load(const char *name, uint8_t name_len, uint8_t dev);

/**
 * @brief Display a KERNAL disk-swap prompt for the filename at $03BC.. and
 *        wait for [RETURN]/[SPACE] (returns 1 = retry) or [RUN/STOP]/[ESC]
 *        (returns 0 = cancel).
 */
uint8_t bs_asm_chain_swap_prompt(uint8_t name_len);

/**
 * @brief Render 64-byte C64 Sprite 0 cursor bitmap (arrow or 8-frame hourglass).
 */
void bs_asm_render_cursor(uint8_t *dst64, uint8_t mode, uint8_t frame);

/**
 * @brief Stream a verified "BSOV" overlay from IEC device @p dev into REU bank 2.
 */
uint8_t bs_asm_load_bsov_reu(const char *name, uint8_t dev, uint8_t reu_hi);

/**
 * @brief Execute a REU-resident $6800 overlay via the $CE80 swap trampoline.
 */
void bs_asm_run_reu_ovl(uint8_t reu_hi, void *stage_ptr);
#endif

/** @brief Copy @p len (1..128) bytes from C128 MMU Bank 1 into Common RAM. */
void bs_asm_c128_b1_read(uint8_t *common_dst, uint16_t len, uint16_t bank1_addr);

/** @brief Copy @p len (1..128) bytes from Common RAM into C128 MMU Bank 1. */
void bs_asm_c128_b1_write(const uint8_t *common_src, uint16_t len, uint16_t bank1_addr);

#endif /* BREADSURF_C64_HW_H */
