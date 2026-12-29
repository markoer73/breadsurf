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
 * @file bs_clip.h
 * @brief In-C64 internal clipboard, mouse drag text selection, and GEOS/C64-OS
 *        style text editor (`C=+C` Copy, `C=+X` Cut, `C=+V` Paste, `C=+A` All)
 *        shared across 40-col, 80-col Hi-Res, and C128 VDC editions.
 */

#ifndef BREADSURF_BS_CLIP_H
#define BREADSURF_BS_CLIP_H

#include "breadsurf/mouse.h"
#include "breadsurf/tabs.h"
#include "breadsurf/web_client.h"

#include <stdint.h>

/** @brief Internal clipboard capacity including NUL terminator (fits in $0200-$0257). */
#define BS_CLIP_MAX 88u

/** @brief Single-line editable text field state with mouse drag selection. */
typedef struct {
  char *buf;        /**< Caller-owned NUL-terminated ASCII buffer. */
  uint8_t cap;      /**< Buffer capacity including NUL terminator. */
  uint8_t len;      /**< Current string length (< cap). */
  uint8_t cursor;   /**< Caret offset (0..len). */
  uint8_t anchor;   /**< Selection anchor (== cursor when no selection). */
  uint8_t dragging; /**< 1 while left mouse button drag is active. */
} bs_edit_t;

/** @brief Page viewport mouse drag selection range (in document line & visible col space). */
typedef struct {
  uint8_t active;      /**< 1 if a non-empty highlight range is active. */
  uint8_t dragging;    /**< 1 while mouse left button drag is active. */
  uint8_t start_line;  /**< Anchor document line index (0..BS_PAGE_MAX_LINES-1). */
  uint8_t start_col;   /**< Anchor visible column index. */
  uint8_t end_line;    /**< Current drag-end document line index. */
  uint8_t end_col;     /**< Current drag-end visible column index. */
} bs_page_sel_t;

/** @brief Global active page viewport selection (rendered by all UI backends). */
extern bs_page_sel_t g_page_sel;

#ifndef BREADSURF_HOST_TEST
/** @brief Shared address-bar edit buffer & singleton editor state on C64/C128. */
extern char g_addr_buf[BS_TAB_URL_MAX];
extern bs_edit_t g_ed;
#endif

/** @brief Clear the internal C64 clipboard. */
void bs_clip_clear(void);

/** @brief Return current internal clipboard byte length (0..BS_CLIP_MAX-1). */
uint8_t bs_clip_len(void);

/** @brief Return NUL-terminated internal clipboard ASCII string. */
const char *bs_clip_get(void);

/**
 * @brief Store sanitized printable ASCII (`0x20..0x7E`) into the internal clipboard.
 *
 * Strips BreadSurf style bytes (`0x01`, `0x02`, `0x10..0x1F`) and any control
 * bytes, clamping strictly to `BS_CLIP_MAX - 1` plus NUL.
 *
 * @return Number of bytes stored.
 */
uint8_t bs_clip_set(const char *src, uint8_t len);

/**
 * @brief Copy a visible `(start_line, start_col)..(end_line, end_col)` span from
 *        @p doc into the internal clipboard, skipping embedded style markers.
 *
 * @return Number of sanitized ASCII bytes copied.
 */
uint8_t bs_clip_copy_doc_span(const bs_page_doc_t *doc,
                              uint16_t start_line, uint8_t start_col,
                              uint16_t end_line, uint8_t end_col);

#ifdef BREADSURF_HOST_TEST
void bs_edit_init(bs_edit_t *ed, char *buf, uint8_t cap);
uint8_t bs_edit_has_sel(const bs_edit_t *ed);
void bs_edit_sel_range(const bs_edit_t *ed, uint8_t *lo, uint8_t *hi);
void bs_edit_select_all(bs_edit_t *ed);
void bs_edit_mouse_down(bs_edit_t *ed, uint8_t pos);
void bs_edit_mouse_drag(bs_edit_t *ed, uint8_t pos);
void bs_edit_mouse_up(bs_edit_t *ed);
uint8_t bs_edit_delete_sel(bs_edit_t *ed);
uint8_t bs_edit_insert_text(bs_edit_t *ed, const char *src, uint8_t src_len);
uint8_t bs_edit_handle_key(bs_edit_t *ed, uint8_t raw_key);

void bs_page_sel_clear(bs_page_sel_t *ps);
void bs_page_sel_begin(bs_page_sel_t *ps, uint16_t line, uint8_t col);
void bs_page_sel_update(bs_page_sel_t *ps, uint16_t line, uint8_t col);
uint8_t bs_page_sel_finish(bs_page_sel_t *ps);
uint8_t bs_page_sel_cell_selected(const bs_page_sel_t *ps,
                                  uint16_t line, uint8_t col);
uint8_t bs_page_sel_copy(const bs_page_sel_t *ps, const bs_page_doc_t *doc);
#else
/* Zero-pointer singleton editor & page-selection API on 6510/8502 targets. */
void bs_edit_start_addr(const char *url);
void bs_edit_sel_range_g(uint8_t *lo, uint8_t *hi);
uint8_t bs_edit_handle_key_g(uint8_t raw_key);

/**
 * @brief Shared address-bar input step for 40-col, 80-col, and C128 VDC UIs.
 *
 * @return 0 = no change, 1 = redraw needed, 2 = ENTER (commit), 3 = cancel.
 */
uint8_t bs_edit_poll_step(uint8_t raw_key, uint8_t bar_row, uint8_t start);

void bs_psel_clear(void);
void bs_psel_begin(uint8_t line, uint8_t col);
void bs_psel_update(uint8_t line, uint8_t col);
uint8_t bs_psel_finish(void);
uint8_t bs_psel_row_bounds(uint8_t line, uint8_t *c0, uint8_t *c1);
uint8_t bs_psel_copy(const bs_page_doc_t *doc);
#endif

/**
 * @brief Normalize, parse, and commit an edited address-bar URL into the active tab.
 *
 * @return 1 if URL parsed and committed, 0 if invalid.
 */
uint8_t bs_addr_commit_url(bs_tab_manager_t *mgr, char *url_buf);

#endif /* BREADSURF_BS_CLIP_H */
