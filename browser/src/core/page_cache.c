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

#include "breadsurf/page_cache.h"

#include "breadsurf/extmem.h"
#include "breadsurf/tabs.h"

#include <stddef.h>
#include <string.h>

typedef char bs_doc_fits_4k_assert[(sizeof(bs_page_doc_t) <= BS_CACHE_ENTRY_BYTES) ? 1 : -1];

typedef struct {
  uint8_t valid;
  uint16_t url_hash;
  uint16_t scroll_row;
} bs_cache_meta_t;

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
typedef char bs_cache_meta_fits_0340_assert[
    (sizeof(bs_cache_meta_t) * BS_MAX_TABS_HARD * BS_TAB_HIST_MAX <= 80u) ? 1 : -1];
/* Idle Datasette buffer ($0340-$038F, strictly below $0390 DHCP handoff). */
extern bs_cache_meta_t g_cache_meta[BS_MAX_TABS_HARD][BS_TAB_HIST_MAX];
#else
static bs_cache_meta_t g_cache_meta[BS_MAX_TABS_HARD][BS_TAB_HIST_MAX];
#endif
static uint16_t g_cache_hits = 0u;

void bs_cache_init(void) {
  memset(g_cache_meta, 0, sizeof(g_cache_meta));
  g_cache_hits = 0u;
}

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_CACHE_NOINLINE __attribute__((noinline))
extern bs_page_doc_t g_doc;
#define CACHE_DOC_PTR (&g_doc)
#else
#define BS_CACHE_NOINLINE
#define CACHE_DOC_PTR (doc)
#endif

static BS_CACHE_NOINLINE bs_cache_meta_t *cache_slot(uint8_t tab_idx,
                                                     uint8_t hist_pos) {
  uint8_t flat;
  bs_cache_meta_t *base;
  if (tab_idx >= BS_MAX_TABS_HARD || hist_pos >= BS_TAB_HIST_MAX) {
    return NULL;
  }
  flat = (uint8_t)((tab_idx << 2) | (hist_pos & 3u));
  base = &g_cache_meta[0][0];
  while (flat--) {
    ++base;
  }
  return base;
}

uint8_t bs_cache_store(uint8_t extmem_slot, uint8_t tab_idx, uint8_t hist_pos,
                       const char *url, uint16_t scroll_row,
                       const bs_page_doc_t *doc) {
  bs_cache_meta_t *m = cache_slot(tab_idx, hist_pos);
  (void)doc;
  if (m == NULL || extmem_slot == 0xFFu || url == NULL || url[0] == '\0' ||
      CACHE_DOC_PTR == NULL || !CACHE_DOC_PTR->loaded || CACHE_DOC_PTR->interrupted) {
    return 0u;
  }
  if (!bs_extmem_write((uint16_t)extmem_slot, (uint16_t)((uint16_t)hist_pos << 12),
                       (const uint8_t *)CACHE_DOC_PTR,
                       (uint16_t)sizeof(*CACHE_DOC_PTR))) {
    return 0u;
  }
  m->valid = 1u;
  m->url_hash = bs_url_hash16(url);
  m->scroll_row = scroll_row;
  return 1u;
}

uint8_t bs_cache_load(uint8_t extmem_slot, uint8_t tab_idx, uint8_t hist_pos,
                      const char *url, uint16_t *out_scroll_row,
                      bs_page_doc_t *out_doc) {
  const bs_cache_meta_t *m = cache_slot(tab_idx, hist_pos);
#ifndef BREADSURF_HOST_TEST
  (void)out_doc;
  out_doc = &g_doc;
#endif
  if (m == NULL || extmem_slot == 0xFFu || url == NULL || url[0] == '\0' ||
      out_doc == NULL || !m->valid || m->url_hash != bs_url_hash16(url)) {
    return 0u;
  }
  if (!bs_extmem_read((uint16_t)extmem_slot, (uint16_t)((uint16_t)hist_pos << 12),
                      (uint8_t *)out_doc, (uint16_t)sizeof(*out_doc)) ||
      !out_doc->loaded) {
    return 0u;
  }
  if (out_scroll_row != NULL) {
    *out_scroll_row = m->scroll_row;
  }
  ++g_cache_hits;
  return 1u;
}

void bs_cache_invalidate_tab(uint8_t tab_idx) {
  bs_cache_meta_t *m = cache_slot(tab_idx, 0u);
  if (m != NULL) {
    memset(m, 0, sizeof(g_cache_meta[0]));
  }
}

void bs_cache_invalidate_entry(uint8_t tab_idx, uint8_t hist_pos) {
  bs_cache_meta_t *m = cache_slot(tab_idx, hist_pos);
  if (m != NULL) {
    m->valid = 0u;
    m->url_hash = 0u;
  }
}

uint8_t bs_cache_entry_count(void) {
  uint8_t i, cnt = 0u;
  const bs_cache_meta_t *m = &g_cache_meta[0][0];
  for (i = 0u; i < (uint8_t)(BS_MAX_TABS_HARD * BS_TAB_HIST_MAX); ++i, ++m) {
    if (m->valid) {
      ++cnt;
    }
  }
  return cnt;
}

uint16_t bs_cache_hit_count(void) {
  return g_cache_hits;
}
