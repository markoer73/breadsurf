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
 * @file bs_fram.h
 * @brief Clean-room 32 KiB SPI FRAM (FM25W256) driver at $DE01-$DE02 with
 *        atomic ping-pong A/B persistence for BREADSURF.CFG & COOKIES.DAT
 *        and one-way hardware WP_EN write-protect latch.
 */

#ifndef BREADSURF_BS_FRAM_H
#define BREADSURF_BS_FRAM_H

#include <stdint.h>

#define BS_FRAM_REG_DATA   0xDE01u
#define BS_FRAM_REG_CTRL   0xDE02u
#define BS_FRAM_SIG_MASK   0xF0u
#define BS_FRAM_SIG_VALUE  0xA0u
#define BS_FRAM_CTRL_CS    0x01u
#define BS_FRAM_CTRL_WP_EN 0x02u

#define BS_FRAM_SIZE_BYTES 32768u
#define BS_FRAM_ADDR_MASK  0x7FFFu

/* Atomic A/B regions matching HARDWARE_CONTRACT.md Section 2.1 */
#define BS_FRAM_REGION_CFG     0u /* $0000-$0FFF: 2 x 2 KiB slots (BREADSURF.CFG) */
#define BS_FRAM_REGION_COOKIES 1u /* $1000-$7FFF: 2 x 14 KiB slots (COOKIES.DAT) */

#define BS_FRAM_CFG_SLOT_A_ADDR     0x0000u
#define BS_FRAM_CFG_SLOT_B_ADDR     0x0800u
#define BS_FRAM_CFG_SLOT_MAX_BYTES  2038u /* 2048 - 10 B slot header */

#define BS_FRAM_CK_SLOT_A_ADDR      0x1000u
#define BS_FRAM_CK_SLOT_B_ADDR      0x4800u
#define BS_FRAM_CK_SLOT_MAX_BYTES   14326u /* 14336 - 10 B slot header */

#define BS_FRAM_SLOT_HDR_BYTES      10u

#ifdef BREADSURF_HOST_TEST
/* Host test hooks implemented by behavioral FM25W256 simulator */
uint8_t bs_fram_hw_read_reg(uint16_t addr);
void bs_fram_hw_write_reg(uint16_t addr, uint8_t val);
#endif

/** @brief Probe $DE02 signature nibble 0xA (returns 1 if FRAM present, 0 if open bus). */
uint8_t bs_fram_probe(void);

/** @brief Latch one-way hardware WP_EN (bit 1 of $DE02) until next hardware reset. */
void bs_fram_lock_wp(void);

/** @brief Read raw bytes from FRAM address (wraps cleanly modulo 32 KiB). */
void bs_fram_read_raw(uint16_t addr, uint8_t *dst, uint16_t len);

/** @brief Write raw bytes to FRAM address using WREN + WRITE (returns 1 on read-back match). */
uint8_t bs_fram_write_raw(uint16_t addr, const uint8_t *src, uint16_t len);

/** @brief Atomically commit payload to the inactive A/B half of a region with checksum verification. */
uint8_t bs_fram_save_slot(uint8_t region, const uint8_t *data, uint16_t len);

/** @brief Load the newest valid checksum-verified A/B record for a region (fails closed to older half). */
uint8_t bs_fram_load_slot(uint8_t region, uint8_t *out, uint16_t out_max, uint16_t *out_len);

#endif /* BREADSURF_BS_FRAM_H */
