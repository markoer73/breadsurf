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
 * @file tabs.h
 * @brief Hardware-aware multi-tab and Back/Forward history budget manager.
 */

#ifndef BREADSURF_TABS_H
#define BREADSURF_TABS_H

#include <stdint.h>

/** @brief Hard architectural cap on active tabs (4 on C64 saves 2 KiB BSS). */
#if defined(BREADSURF_HOST_TEST)
#define BS_MAX_TABS_HARD 8u
#else
#define BS_MAX_TABS_HARD 4u
#endif
/** @brief Hard architectural cap on 40-column tab bar width. */
#define BS_MAX_TABS_40COL 4u
/** @brief Hard cap on shared Back/Forward history slots (keeps index O(1)). */
#define BS_MAX_HISTORY_SLOTS 64u
/** @brief Maximum tab title length shown in the tab bar. */
#define BS_TAB_TITLE_MAX 12u
/** @brief Maximum stored URL length per tab. */
#define BS_TAB_URL_MAX 95u
/** @brief Per-tab in-RAM Back/Forward navigation history depth (power of 2). */
#define BS_TAB_HIST_MAX 4u

/** @brief Protocol/view kind hosted inside a tab. */
typedef enum {
  BS_TAB_WEB = 0,
  BS_TAB_BBS,
  BS_TAB_GOPHER,
  BS_TAB_FTP,
  BS_TAB_IMAGE,
  BS_TAB_ABOUT
} bs_tab_kind_t;

/** @brief Display-width scrolling mode (Standard 23-row vs. Smooth 20-row). */
typedef enum {
  BS_SCROLL_STANDARD = 0,
  BS_SCROLL_SMOOTH
} bs_scroll_mode_t;

/** @brief Per-tab metadata record. */
typedef struct {
  uint8_t in_use;
  bs_tab_kind_t kind;
  uint8_t unread;           /**< Background activity badge ('*'). */
  uint8_t upstream_https;   /**< Visual HTTPS badge from X-C64ermu-Upstream-Scheme. */
  uint8_t reader_mode;      /**< 1 = clean text reader mode. */
  uint8_t horiz_scroll;     /**< 0 = word-wrap, 1 = horizontal scrollbar enabled. */
  uint8_t extmem_slot;      /**< Assigned 32 KiB extmem slot (0xFF when none). */
  uint16_t scroll_row;      /**< Current vertical scroll offset in rows. */
  uint8_t hist_count;       /**< Valid entries in history[0..hist_count-1]. */
  uint8_t hist_pos;         /**< Current index inside history[]. */
  char title[BS_TAB_TITLE_MAX + 1u];
  char url[BS_TAB_URL_MAX + 1u];
  uint8_t interrupted;      /**< 1 if last load on this tab was stopped by user. */
  uint8_t pad_128[6];       /**< Pads bs_tab_t to 128 bytes (<<7 indexing on 6502). */
} bs_tab_t;

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
/* Store hist_urls[4][4][96] (1,536 B) in RAM under $D000-$DFFF I/O ($01=$34).
 * $D600-$DFFF (2,560 B) remains reserved for cookies & client storage. */
#define BS_HIST_IN_IORAM 1
#define BS_IORAM_HIST_BASE 0xD000u
#endif

/** @brief Computed runtime resource budget and active tab table. */
typedef struct {
  uint8_t display_cols;     /**< 40 or 80. */
  uint8_t max_tabs;         /**< Effective min(display_width_cap, ram_tab_cap). */
  uint8_t overlay_slots;    /**< 32 KiB slots reserved for cached overlays. */
  uint8_t history_slots;    /**< 32 KiB slots available for Back/Forward cache. */
  uint8_t tab_count;        /**< Currently open tabs. */
  uint8_t active_index;     /**< Index in tabs[] of the active tab (0..BS_MAX_TABS_HARD-1). */
  bs_scroll_mode_t scroll_mode;
  uint8_t loading;          /**< 1 while a cooperative fetch is in flight. */
  uint8_t loading_tab;      /**< Slot index of the loading tab (0xFF when none). */
  bs_tab_t tabs[BS_MAX_TABS_HARD];
#ifndef BS_HIST_IN_IORAM
  char hist_urls[BS_MAX_TABS_HARD][BS_TAB_HIST_MAX][BS_TAB_URL_MAX + 1u];
#endif
} bs_tab_manager_t;

/** @brief Read one Back/Forward URL entry from RAM or $D000 I/O-RAM vault. */
void bs_tabs_hist_get(const bs_tab_manager_t *mgr, uint8_t index, uint8_t pos,
                      char out_url[BS_TAB_URL_MAX + 1u]);

/** @brief Write one Back/Forward URL entry to RAM or $D000 I/O-RAM vault. */
void bs_tabs_hist_set(bs_tab_manager_t *mgr, uint8_t index, uint8_t pos,
                      const char *url);

/**
 * @brief Initialize the tab manager and compute hardware-scaled budgets.
 *
 * @param mgr Tab manager instance to initialize.
 * @param display_cols Display width (40 or 80).
 * @param extmem_kb Detected extended RAM in KiB (0, 128, 256, 512, 2048, ...).
 */
void bs_tabs_init(bs_tab_manager_t *mgr, uint8_t display_cols,
                  uint16_t extmem_kb);

/**
 * @brief Open a new tab if within mgr->max_tabs and make it active.
 *
 * @param mgr Tab manager.
 * @param kind Tab protocol kind.
 * @param title Short tab title (truncated safely to BS_TAB_TITLE_MAX).
 * @param url Initial URL string (truncated safely to BS_TAB_URL_MAX).
 * @return New tab slot index (0..BS_MAX_TABS_HARD-1), or 0xFF if full.
 */
uint8_t bs_tabs_open(bs_tab_manager_t *mgr, bs_tab_kind_t kind,
                     const char *title, const char *url);

/**
 * @brief Close the tab at @p index (refuses to close the last open tab).
 *
 * @param mgr Tab manager.
 * @param index Tab slot index.
 * @return 1 if closed, 0 if invalid or last remaining tab.
 */
uint8_t bs_tabs_close(bs_tab_manager_t *mgr, uint8_t index);

/**
 * @brief Switch active focus to @p index and clear its unread badge.
 *
 * @param mgr Tab manager.
 * @param index Target tab slot index.
 * @return 1 on success, 0 if slot is not in use.
 */
uint8_t bs_tabs_activate(bs_tab_manager_t *mgr, uint8_t index);

/**
 * @brief Mark a background tab as having unread activity (no-op if active).
 *
 * @param mgr Tab manager.
 * @param index Target tab slot index.
 */
void bs_tabs_mark_unread(bs_tab_manager_t *mgr, uint8_t index);

/**
 * @brief Return pointer to the currently active tab (or NULL if none).
 *
 * @param mgr Tab manager.
 * @return Active tab pointer.
 */
bs_tab_t *bs_tabs_active(bs_tab_manager_t *mgr);

/** @brief Return pointer to tab slot @p idx without struct-size multiplication. */
bs_tab_t *bs_tabs_at(const bs_tab_manager_t *mgr, uint8_t idx);

/** @brief Push a navigated URL onto a tab's Back/Forward history stack. */
void bs_tabs_nav_push(bs_tab_manager_t *mgr, uint8_t index, const char *url);

/** @brief Return 1 if tab @p index can navigate Back. */
uint8_t bs_tabs_can_back(const bs_tab_manager_t *mgr, uint8_t index);

/** @brief Return 1 if tab @p index can navigate Forward. */
uint8_t bs_tabs_can_forward(const bs_tab_manager_t *mgr, uint8_t index);

/** @brief Move tab @p index one step Back and update tab->url. */
uint8_t bs_tabs_go_back(bs_tab_manager_t *mgr, uint8_t index);

/** @brief Move tab @p index one step Forward and update tab->url. */
uint8_t bs_tabs_go_forward(bs_tab_manager_t *mgr, uint8_t index);

/** @brief Compute 16-bit case-insensitive DJB2 hash for URL cache/visited tags. */
uint16_t bs_url_hash16(const char *url);

/** @brief Clear the visited-link hash ring. */
void bs_visited_clear(void);

/** @brief Record @p url as visited (case-insensitive ASCII FNV-1a ring). */
void bs_visited_mark(const char *url);

/** @brief Return 1 if @p url is present in the visited-link ring. */
uint8_t bs_visited_check(const char *url);

#endif /* BREADSURF_TABS_H */
