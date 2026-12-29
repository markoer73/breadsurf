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
 * @file overlay_mgr.h
 * @brief Hardened 8 KiB swappable protocol overlay manager backed by extmem
 *        (REU DMA / GeoRAM) with BTM-002 magic, length, and checksum checks.
 */

#ifndef BREADSURF_OVERLAY_MGR_H
#define BREADSURF_OVERLAY_MGR_H

#include <stdint.h>

/** @brief Maximum overlay window size in bytes (8 KiB at $6800-$87FF). */
#define BS_OVL_MAX_BYTES   8192u
/** @brief Header size ("BSOV" + id + flags + len + csum + load_addr). */
#define BS_OVL_HEADER_BYTES 12u
/** @brief Maximum executable payload size inside an overlay container. */
#define BS_OVL_MAX_PAYLOAD (BS_OVL_MAX_BYTES - BS_OVL_HEADER_BYTES)
/** @brief Maximum number of protocol overlay slots supported. */
#define BS_OVL_MAX_COUNT   4u

/** @brief Canonical BreadSurf 64 protocol overlay IDs. */
typedef enum {
  BS_OVL_WEB = 0,
  BS_OVL_TELNET = 1,
  BS_OVL_GOPHER = 2,
  BS_OVL_XFER = 3,
  BS_OVL_NONE = 0xFF
} bs_ovl_id_t;

/** @brief Compute 16-bit integrity checksum over an overlay payload. */
uint16_t bs_ovl_checksum(const uint8_t *data, uint16_t len);

/** @brief Initialize overlay manager with @p overlay_slots 32 KiB extmem slots. */
void bs_ovl_init(uint8_t overlay_slots);

/**
 * @brief Validate a "BSOV" overlay image and cache its payload into extmem.
 *
 * Rejects bad magic, ID mismatch, oversized/truncated lengths, and checksum
 * mismatches fail-closed (returns 0 without modifying extmem).
 */
uint8_t bs_ovl_register(uint8_t id, const uint8_t *image, uint16_t image_len);

/**
 * @brief Swap overlay @p id from extmem into @p target_window (O(1) no-op if active).
 *
 * Re-verifies payload checksum after readback from extmem.
 */
uint8_t bs_ovl_load(uint8_t id, uint8_t *target_window, uint16_t window_max);

/** @brief Return the currently active overlay ID (or BS_OVL_NONE). */
uint8_t bs_ovl_active_id(void);

/** @brief Return number of actual extmem->RAM overlay swaps performed. */
uint16_t bs_ovl_swap_count(void);

#endif /* BREADSURF_OVERLAY_MGR_H */
