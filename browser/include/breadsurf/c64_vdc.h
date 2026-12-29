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
 * @file c64_vdc.h
 * @brief MOS 8563/8568 VDC ($D600/$D601) register handshake, presence/VRAM
 *        probe, 2 MHz/VIC-II blanking setup, and VRAM fill/write helpers.
 */

#ifndef BREADSURF_C64_VDC_H
#define BREADSURF_C64_VDC_H

#include <stdint.h>

#ifndef BREADSURF_HOST_TEST

/**
 * @brief Probe $D600/$D601 for a VDC.
 *
 * Performs a bounded ready-wait and a register read-back sanity check so a
 * stock C64 (where $D600 mirrors SID/open bus) reports absent. Restores the
 * probed register on a present VDC.
 *
 * @return 1 if a VDC responded, 0 otherwise.
 */
uint8_t bs_vdc_detect(void);

/**
 * @brief Detect installed VDC VRAM size via a $4000 wrap probe.
 *
 * @return BS_VDC_VRAM_16K or BS_VDC_VRAM_64K.
 */
uint8_t bs_vdc_detect_vram_kb(void);

/** @brief Write one VDC internal register with ready-flag polling. */
void bs_vdc_write_reg(uint8_t reg, uint8_t val);

/** @brief Read one VDC internal register with ready-flag polling. */
uint8_t bs_vdc_read_reg(uint8_t reg);

/** @brief Program all 38 VDC registers from @p regs (R0..R37). */
void bs_vdc_apply_regs(const uint8_t *regs);

/** @brief Program R18/R19 (update address) then select R31 for data access. */
void bs_vdc_set_update_addr(uint16_t addr);

/** @brief Fill @p len VRAM bytes at @p addr with @p val via R31. */
void bs_vdc_fill_vram(uint16_t addr, uint8_t val, uint16_t len);

/** @brief Copy @p len bytes from RAM @p src into VRAM at @p addr via R31. */
void bs_vdc_write_bytes(uint16_t addr, const uint8_t *src, uint16_t len);

/** @brief Switch the 8502 to permanent 2 MHz and blank VIC-II (DEN=0). */
void bs_vdc_enable_2mhz_blank_vic(void);

/** @brief Toggle C128 8502 2 MHz fast mode (0 = 1 MHz for IEC I/O, 1 = 2 MHz). */
void bs_vdc_set_2mhz(uint8_t fast);

/** @brief Initialize 80x25 VDC text console without blanking VIC-II (dual-monitor safe). */
void bs_vdc_con_init(void);

/** @brief Clear the 80x25 VDC text console (spaces at $0000, white at $0800). */
void bs_vdc_con_clear(void);

/** @brief Print an ASCII line on row @p row of the 80x25 VDC console. */
void bs_vdc_con_print_row(uint8_t row, uint8_t c64_color, const char *s);

#endif /* !BREADSURF_HOST_TEST */

#endif /* BREADSURF_C64_VDC_H */
