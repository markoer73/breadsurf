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
 * @file page_cache.h
 * @brief REU / GeoRAM per-tab rendered document & history snapshot cache.
 *
 * Packs up to BS_TAB_HIST_MAX (4) rendered bs_page_doc_t snapshots (4 KiB each)
 * inside each tab's 32 KiB extmem_slot so switching tabs and pressing
 * Back/Forward restore pages in <1 ms via REU DMA without network re-fetches.
 * Degrades cleanly to cache-miss (0) on Stock 64 KB systems.
 */

#ifndef BREADSURF_PAGE_CACHE_H
#define BREADSURF_PAGE_CACHE_H

#include "breadsurf/web_client.h"

#include <stdint.h>

/** @brief Stride in bytes reserved per cached document snapshot (4 KiB). */
#define BS_CACHE_ENTRY_BYTES 4096u

/** @brief Reset all in-RAM cache tags and counters. */
void bs_cache_init(void);

/**
 * @brief Store rendered @p doc and @p scroll_row into extmem for (tab, hist_pos).
 *
 * @return 1 on success, 0 when extmem is unavailable or parameters are invalid.
 */
uint8_t bs_cache_store(uint8_t extmem_slot, uint8_t tab_idx, uint8_t hist_pos,
                       const char *url, uint16_t scroll_row,
                       const bs_page_doc_t *doc);

/**
 * @brief Restore cached @p out_doc and @p out_scroll_row if URL matches tag.
 *
 * @return 1 on verified cache hit, 0 on miss or unavailable extmem.
 */
uint8_t bs_cache_load(uint8_t extmem_slot, uint8_t tab_idx, uint8_t hist_pos,
                      const char *url, uint16_t *out_scroll_row,
                      bs_page_doc_t *out_doc);

/** @brief Invalidate all cached history entries owned by @p tab_idx. */
void bs_cache_invalidate_tab(uint8_t tab_idx);

/** @brief Invalidate a single cached entry (e.g. on explicit Reload). */
void bs_cache_invalidate_entry(uint8_t tab_idx, uint8_t hist_pos);

/** @brief Return count of currently valid cached page snapshots. */
uint8_t bs_cache_entry_count(void);

/** @brief Return total successful cache hits since init. */
uint16_t bs_cache_hit_count(void);

#endif /* BREADSURF_PAGE_CACHE_H */
