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

#include "breadsurf/tabs.h"

#ifdef BS_HIST_IN_IORAM
#include "breadsurf/c64_hw.h"
#include "breadsurf/extmem.h"
#endif

#include <stddef.h>
#include <string.h>

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_TAB_NOINLINE __attribute__((noinline))
#else
#define BS_TAB_NOINLINE
#endif

#ifndef BREADSURF_HOST_TEST
bs_tab_manager_t g_tabs;
#define M_PTR (&g_tabs)
#else
#define M_PTR (mgr)
#endif

BS_TAB_NOINLINE bs_tab_t *bs_tabs_at(const bs_tab_manager_t *mgr, uint8_t idx) {
  bs_tab_t *t = (bs_tab_t *)M_PTR->tabs;
  (void)mgr;
  while (idx--) {
    ++t;
  }
  return t;
}

static BS_TAB_NOINLINE bs_tab_t *tab_if_used(const bs_tab_manager_t *mgr, uint8_t idx) {
  bs_tab_t *t;
  if (M_PTR == NULL || idx >= BS_MAX_TABS_HARD) {
    return NULL;
  }
  t = bs_tabs_at(mgr, idx);
  return t->in_use ? t : NULL;
}

static BS_TAB_NOINLINE void copy_bounded(char *dst, const char *src, uint8_t max_len) {
  uint8_t i = 0u;
  if (src == NULL) {
    dst[0] = '\0';
    return;
  }
  while (i < max_len && src[i] != '\0') {
    dst[i] = src[i];
    ++i;
  }
  dst[i] = '\0';
}

void bs_tabs_init(bs_tab_manager_t *mgr, uint8_t display_cols,
                  uint16_t extmem_kb) {
  uint16_t total_slots;
  uint8_t width_cap;
  uint8_t ram_cap;
  uint16_t rem;

  if (M_PTR == NULL) {
    return;
  }
  (void)mgr;
  memset(M_PTR, 0, sizeof(*M_PTR));
  M_PTR->display_cols = (display_cols >= 80u) ? 80u : 40u;
  width_cap = (M_PTR->display_cols >= 80u) ? BS_MAX_TABS_HARD : BS_MAX_TABS_40COL;
  total_slots = extmem_kb / 32u;
  /* Reserve the last extmem slot for the tiered cookie spill on machines
   * with >= 256 KB (bs_cookie spill tier); smaller REUs keep the old split. */
  if (total_slots >= 8u) {
    --total_slots;
  }

  if (total_slots == 0u) {
    M_PTR->overlay_slots = 0u;
    M_PTR->max_tabs = 1u;
    M_PTR->history_slots = 0u;
    return;
  }

  /* Match docs/DESIGN.md hardware-aware scaling matrix. */
  if (total_slots <= 4u) {
    /* 128 KB REU */
    M_PTR->overlay_slots = 1u;
    ram_cap = 2u;
  } else if (total_slots <= 8u) {
    /* 256 KB REU */
    M_PTR->overlay_slots = 1u;
    ram_cap = 4u;
  } else if (total_slots <= 16u) {
    /* 512 KB REU / GeoRAM */
    M_PTR->overlay_slots = 1u;
    ram_cap = 6u;
  } else {
    /* >= 1 MB REU / GeoRAM */
    M_PTR->overlay_slots = 2u;
    ram_cap = BS_MAX_TABS_HARD;
  }

  if (ram_cap < width_cap) {
    M_PTR->max_tabs = ram_cap;
  } else {
    M_PTR->max_tabs = width_cap;
  }
  if (M_PTR->max_tabs == 0u) {
    M_PTR->max_tabs = 1u;
  }

  if (total_slots > (uint16_t)(M_PTR->overlay_slots + M_PTR->max_tabs)) {
    rem = (uint16_t)(total_slots - M_PTR->overlay_slots - M_PTR->max_tabs);
    M_PTR->history_slots =
        (rem > BS_MAX_HISTORY_SLOTS) ? BS_MAX_HISTORY_SLOTS : (uint8_t)rem;
  } else {
    M_PTR->history_slots = 0u;
  }
}

uint8_t bs_tabs_open(bs_tab_manager_t *mgr, bs_tab_kind_t kind,
                     const char *title, const char *url) {
  uint8_t i;
  bs_tab_t *t;

  if (M_PTR == NULL || M_PTR->tab_count >= M_PTR->max_tabs) {
    return 0xFFu;
  }

  t = M_PTR->tabs;
  for (i = 0u; i < M_PTR->max_tabs && i < BS_MAX_TABS_HARD; ++i, ++t) {
    if (!t->in_use) {
      memset(t, 0, sizeof(*t));
      t->in_use = 1u;
      t->kind = kind;
      t->extmem_slot = (M_PTR->overlay_slots > 0u)
                           ? (uint8_t)(M_PTR->overlay_slots + i)
                           : 0xFFu;
      copy_bounded(t->title, title, BS_TAB_TITLE_MAX);
      copy_bounded(t->url, url, BS_TAB_URL_MAX);
      if (t->url[0] != '\0') {
        bs_tabs_hist_set(mgr, i, 0u, t->url);
        t->hist_count = 1u;
        t->hist_pos = 0u;
      }
      ++M_PTR->tab_count;
      M_PTR->active_index = i;
      return i;
    }
  }
  return 0xFFu;
}

uint8_t bs_tabs_close(bs_tab_manager_t *mgr, uint8_t index) {
  uint8_t i;
  bs_tab_t *t = tab_if_used(mgr, index);

  if (t == NULL || M_PTR->tab_count <= 1u) {
    return 0u;
  }

  t->in_use = 0u;
  --M_PTR->tab_count;

  if (M_PTR->active_index == index) {
    t = M_PTR->tabs;
    for (i = 0u; i < BS_MAX_TABS_HARD; ++i, ++t) {
      if (t->in_use) {
        M_PTR->active_index = i;
        t->unread = 0u;
        break;
      }
    }
  }
  return 1u;
}

uint8_t bs_tabs_activate(bs_tab_manager_t *mgr, uint8_t index) {
  bs_tab_t *t = tab_if_used(mgr, index);
  if (t == NULL) {
    return 0u;
  }
  M_PTR->active_index = index;
  t->unread = 0u;
  return 1u;
}

void bs_tabs_mark_unread(bs_tab_manager_t *mgr, uint8_t index) {
  bs_tab_t *t = tab_if_used(mgr, index);
  if (t != NULL && index != M_PTR->active_index) {
    t->unread = 1u;
  }
}

bs_tab_t *bs_tabs_active(bs_tab_manager_t *mgr) {
  bs_tab_t *t;
  if (M_PTR == NULL || M_PTR->active_index >= BS_MAX_TABS_HARD) {
    return NULL;
  }
  t = bs_tabs_at(mgr, M_PTR->active_index);
  return t->in_use ? t : NULL;
}

#ifdef BS_HIST_IN_IORAM
static uint16_t hist_ioram_addr(uint8_t index, uint8_t pos) {
  uint8_t slot = (uint8_t)((index << 2) | (pos & 3u));
  /* slot * 96 = (slot << 6) + (slot << 5), zero software multiply. */
  return (uint16_t)(BS_IORAM_HIST_BASE + ((uint16_t)slot << 6) +
                    ((uint16_t)slot << 5));
}

static uint16_t hist_extmem_off(uint8_t pos) {
  uint8_t p = (uint8_t)(pos & 3u);
  /* Upper 16 KiB of each tab's 32 KiB slot avoids $D000 COOKIES.OVL collision. */
  return (uint16_t)(0x4000u + ((uint16_t)p << 6) + ((uint16_t)p << 5));
}
#endif

#ifndef BS_HIST_IN_IORAM
static char *hist_slot_ptr(const bs_tab_manager_t *mgr, uint8_t index, uint8_t pos) {
  uint8_t slot = (uint8_t)((index << 2) | (pos & 3u));
  (void)mgr;
  return (char *)&M_PTR->hist_urls[0][0][0] +
         (uint16_t)(((uint16_t)slot << 6) + ((uint16_t)slot << 5));
}
#endif

void bs_tabs_hist_get(const bs_tab_manager_t *mgr, uint8_t index, uint8_t pos,
                      char out_url[BS_TAB_URL_MAX + 1u]) {
#ifdef BS_HIST_IN_IORAM
  bs_tab_t *t = (M_PTR != NULL) ? bs_tabs_at(mgr, index) : NULL;
  if (t != NULL && t->extmem_slot != 0xFFu) {
    (void)bs_extmem_read(t->extmem_slot, hist_extmem_off(pos),
                         (uint8_t *)out_url, (uint16_t)(BS_TAB_URL_MAX + 1u));
  } else {
    bs_asm_ioram_read((uint8_t *)out_url, (uint16_t)(BS_TAB_URL_MAX + 1u),
                      hist_ioram_addr(index, pos));
  }
  out_url[BS_TAB_URL_MAX] = '\0';
#else
  copy_bounded(out_url, hist_slot_ptr(mgr, index, pos), BS_TAB_URL_MAX);
#endif
}

void bs_tabs_hist_set(bs_tab_manager_t *mgr, uint8_t index, uint8_t pos,
                      const char *url) {
#ifdef BS_HIST_IN_IORAM
  char tmp[BS_TAB_URL_MAX + 1u];
  bs_tab_t *t = (M_PTR != NULL) ? bs_tabs_at(mgr, index) : NULL;
  copy_bounded(tmp, url, BS_TAB_URL_MAX);
  if (t != NULL && t->extmem_slot != 0xFFu) {
    (void)bs_extmem_write(t->extmem_slot, hist_extmem_off(pos),
                          (const uint8_t *)tmp, (uint16_t)(BS_TAB_URL_MAX + 1u));
  } else {
    bs_asm_ioram_write((const uint8_t *)tmp, (uint16_t)(BS_TAB_URL_MAX + 1u),
                       hist_ioram_addr(index, pos));
  }
#else
  copy_bounded(hist_slot_ptr(mgr, index, pos), url, BS_TAB_URL_MAX);
#endif
}

void bs_tabs_nav_push(bs_tab_manager_t *mgr, uint8_t index, const char *url) {
  bs_tab_t *t = tab_if_used(mgr, index);
  uint8_t i;
  char tmp[BS_TAB_URL_MAX + 1u];
  if (t == NULL || url == NULL || url[0] == '\0') {
    return;
  }
  copy_bounded(t->url, url, BS_TAB_URL_MAX);
  if (t->hist_count > 0u) {
    bs_tabs_hist_get(mgr, index, t->hist_pos, tmp);
    if (strcmp(tmp, t->url) == 0) {
      return; /* Reload / identical URL: do not duplicate history entry. */
    }
  }
  if (t->hist_count == 0u) {
    bs_tabs_hist_set(mgr, index, 0u, t->url);
    t->hist_count = 1u;
    t->hist_pos = 0u;
    return;
  }
  if (t->hist_pos + 1u < BS_TAB_HIST_MAX) {
    ++t->hist_pos;
  } else {
    for (i = 1u; i < BS_TAB_HIST_MAX; ++i) {
      bs_tabs_hist_get(mgr, index, i, tmp);
      bs_tabs_hist_set(mgr, index, (uint8_t)(i - 1u), tmp);
    }
    t->hist_pos = (uint8_t)(BS_TAB_HIST_MAX - 1u);
  }
  bs_tabs_hist_set(mgr, index, t->hist_pos, t->url);
  t->hist_count = (uint8_t)(t->hist_pos + 1u);
}

uint8_t bs_tabs_can_back(const bs_tab_manager_t *mgr, uint8_t index) {
  bs_tab_t *t = tab_if_used(mgr, index);
  return (t != NULL && t->hist_count > 1u && t->hist_pos > 0u) ? 1u : 0u;
}

uint8_t bs_tabs_can_forward(const bs_tab_manager_t *mgr, uint8_t index) {
  bs_tab_t *t = tab_if_used(mgr, index);
  return (t != NULL && t->hist_pos + 1u < t->hist_count) ? 1u : 0u;
}

static uint8_t bs_tabs_step_hist(bs_tab_manager_t *mgr, uint8_t index,
                                 int8_t delta) {
  bs_tab_t *t;
  if (!(delta < 0 ? bs_tabs_can_back(mgr, index)
                  : bs_tabs_can_forward(mgr, index))) {
    return 0u;
  }
  t = bs_tabs_at(mgr, index);
  t->hist_pos = (uint8_t)((int8_t)t->hist_pos + delta);
  bs_tabs_hist_get(mgr, index, t->hist_pos, t->url);
  t->scroll_row = 0u;
  return 1u;
}

uint8_t bs_tabs_go_back(bs_tab_manager_t *mgr, uint8_t index) {
  return bs_tabs_step_hist(mgr, index, -1);
}

uint8_t bs_tabs_go_forward(bs_tab_manager_t *mgr, uint8_t index) {
  return bs_tabs_step_hist(mgr, index, 1);
}

#if defined(BREADSURF_HOST_TEST)
#define BS_VISITED_MAX 32u
#else
#define BS_VISITED_MAX 8u
#endif
static uint16_t g_visited_hashes[BS_VISITED_MAX];
static uint8_t g_visited_head = 0u;
static uint8_t g_visited_count = 0u;

BS_TAB_NOINLINE uint16_t bs_url_hash16(const char *url) {
  uint16_t h = 5381u;
  while (*url != '\0') {
    uint8_t c = (uint8_t)*url++;
    if (c >= 'A' && c <= 'Z') {
      c = (uint8_t)(c - 'A' + 'a');
    }
    h = (uint16_t)(((h << 5) + h) ^ c);
  }
  return (h == 0u) ? 1u : h;
}

void bs_visited_clear(void) {
  memset(g_visited_hashes, 0, sizeof(g_visited_hashes));
  g_visited_head = 0u;
  g_visited_count = 0u;
}

static uint8_t visited_find(uint16_t h) {
  uint8_t i;
  for (i = 0u; i < g_visited_count; ++i) {
    if (g_visited_hashes[i] == h) {
      return 1u;
    }
  }
  return 0u;
}

uint8_t bs_visited_check(const char *url) {
  if (url == NULL || url[0] == '\0') {
    return 0u;
  }
  return visited_find(bs_url_hash16(url));
}

void bs_visited_mark(const char *url) {
  uint16_t h;
  if (url == NULL || url[0] == '\0') {
    return;
  }
  h = bs_url_hash16(url);
  if (visited_find(h)) {
    return;
  }
  g_visited_hashes[g_visited_head] = h;
  g_visited_head = (uint8_t)((g_visited_head + 1u) & (BS_VISITED_MAX - 1u));
  if (g_visited_count < BS_VISITED_MAX) {
    ++g_visited_count;
  }
}
