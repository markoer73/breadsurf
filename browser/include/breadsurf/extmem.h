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
 * @file extmem.h
 * @brief Unified extended memory driver (Commodore REU, GeoRAM/NeoRAM, Stock 64 KB).
 */

#ifndef BREADSURF_EXTMEM_H
#define BREADSURF_EXTMEM_H

#include <stddef.h>
#include <stdint.h>

/** @brief Logical extended-memory slot size in bytes (32 KiB). */
#define BS_EXTMEM_SLOT_BYTES 32768u

/** @brief Detected extended memory backend type. */
typedef enum {
  BS_EXTMEM_NONE = 0,
  BS_EXTMEM_REU,
  BS_EXTMEM_GEORAM,
  BS_EXTMEM_C128_BANK1
} bs_extmem_type_t;

/** @brief Probe result describing detected extended RAM & CPU clock tier. */
typedef struct {
  bs_extmem_type_t type;
  uint16_t size_kb;         /**< Legacy/Segment-0 KiB (0..16384; 24-bit REU safe). */
  uint16_t slot_count;      /**< Total 32 KiB logical slots (up to 2048 for 64 MB). */
  uint8_t ext_reu_segments; /**< 0 = std <=16 MB REU, 2 = 32 MB, 4 = 64 MB ($DF0B). */
  uint8_t turbo_mhz;        /**< Detected clock tier: 1, 2 (C128), 20 (SCPU), 64 (Cart). */
} bs_extmem_info_t;

/** @brief Return total detected extended RAM in KiB (up to 65536 = 64 MB). */
static inline uint32_t bs_extmem_total_kb(const bs_extmem_info_t *info) {
  if (info == NULL || info->type == BS_EXTMEM_NONE) return 0u;
  if (info->ext_reu_segments > 1u) {
    return (uint32_t)info->slot_count * 32u;
  }
  return (uint32_t)info->size_kb;
}

/** @brief Probe detected CPU speed tier (1 / 2 / 20 / 64 MHz). */
uint8_t bs_hw_detect_turbo_mhz(void);

/**
 * @brief Probe Commodore REU ($DF00) then GeoRAM/NeoRAM ($DE00/$DFFE/$DFFF).
 *
 * Falls back cleanly to BS_EXTMEM_NONE on stock 64 KiB machines.
 *
 * @param out Optional output info struct.
 * @return Active extended memory backend type.
 */
bs_extmem_type_t bs_extmem_detect(bs_extmem_info_t *out);

/** @brief Return the currently detected extended memory metadata. */
const bs_extmem_info_t *bs_extmem_info(void);

/**
 * @brief Write bytes from C64 main RAM into a 32 KiB extended-memory slot.
 *
 * Fails closed (returns 0) when no extmem is present, slot >= slot_count,
 * or offset + len exceeds BS_EXTMEM_SLOT_BYTES (overflow-safe).
 *
 * @param slot Target 32 KiB slot index.
 * @param offset Byte offset within the slot (0..32767).
 * @param src Source buffer in main RAM.
 * @param len Byte length to write.
 * @return 1 on success, 0 on bounds error or unavailable extmem.
 */
uint8_t bs_extmem_write(uint16_t slot, uint16_t offset,
                        const uint8_t *src, uint16_t len);

/**
 * @brief Read bytes from a 32 KiB extended-memory slot into C64 main RAM.
 *
 * @param slot Source 32 KiB slot index.
 * @param offset Byte offset within the slot (0..32767).
 * @param dst Destination buffer in main RAM.
 * @param len Byte length to read.
 * @return 1 on success, 0 on bounds error or unavailable extmem.
 */
uint8_t bs_extmem_read(uint16_t slot, uint16_t offset,
                       uint8_t *dst, uint16_t len);

#ifdef BREADSURF_HOST_TEST
/** @brief Configure an in-memory fake extmem backend for hermetic host tests. */
void bs_extmem_host_configure(bs_extmem_type_t type, uint16_t size_kb);
/** @brief Configure extended host test profile (supports 64 MB REU & 64 MHz). */
void bs_extmem_host_configure_ex(bs_extmem_type_t type, uint32_t total_kb,
                                 uint8_t turbo_mhz);
#endif

#endif /* BREADSURF_EXTMEM_H */
