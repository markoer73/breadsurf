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
 * @file c64_ui.h
 * @brief C64 VIC-II screen renderer, charset lock, and interactive UI shell.
 */

#ifndef BREADSURF_C64_UI_H
#define BREADSURF_C64_UI_H

#include "breadsurf/mouse.h"
#include "breadsurf/tabs.h"
#include "breadsurf/web_client.h"

/** @brief Lock C64 KERNAL/SoftKernal $0291 bit 7 and VIC-II $D018 to $17. */
void bs_ui_lock_charset(void);

/** @brief Initialize VIC-II colors, clear screen, and lock lowercase/uppercase. */
void bs_ui_init(void);

/** @brief Restore default VIC-II Bank 0 text mode before exit or chain-load. */
void bs_ui_shutdown_video(void);

#ifdef BREADSURF_80COL
/** @brief Apply vertical scroll mode (Standard vs Smooth) to the 80-col UI. */
void bs_ui_set_scroll_mode(bs_scroll_mode_t mode);

/** @brief Toggle Standard (23-row) vs Smooth (20-row) vertical scroll. */
void bs_ui_toggle_scroll_mode(void);

/** @brief Toggle Horizontal Wrap vs Scroll bar mode. */
void bs_ui_toggle_horiz_scroll(void);

/** @brief Step vertical scroll by @p delta_px pixels (syncs tab->scroll_row). */
uint8_t bs_ui_scroll_step_y(int8_t delta_px, bs_tab_t *tab, uint8_t line_count);

/** @brief Step horizontal scroll by @p delta_px pixels. */
uint8_t bs_ui_scroll_step_x(int8_t delta_px);

/** @brief Return current scroll mode (BS_SCROLL_STANDARD/SMOOTH). */
uint8_t bs_ui_get_scroll_mode(void);

/** @brief Return 1 if horizontal scrolling is active, 0 for word-wrap. */
uint8_t bs_ui_get_horiz_scroll(void);

/** @brief Display streamed Koala (MCM=1) or Hi-Res image in Bank 3 full-screen. */
void bs_ui_show_fullscreen_image(uint8_t is_koala, uint8_t bg_color);
#endif

#ifdef BREADSURF_VDC
/** @brief Toggle 80x25 progressive vs 80x50 interlaced VDC text (64K only). */
uint8_t bs_ui_vdc_set_interlace(uint8_t on);
/** @brief Return active VDC text row count (25 or 50). */
uint8_t bs_ui_vdc_rows(void);
/** @brief Return detected VDC VRAM size in KiB (16 or 64). */
uint8_t bs_ui_vdc_vram_kb(void);
/** @brief Switch VDC into full-screen 640x200 / 640x400i bitmap view. */
void bs_ui_vdc_show_bitmap(uint8_t interlaced, uint8_t bg_rgbi);
/** @brief Restore active VDC text mode after viewing a bitmap image. */
void bs_ui_vdc_restore_text(void);
#endif

/** @brief Show an immediate status line on Row 2 (e.g. "Fetching..."). */
void bs_ui_status_banner(const char *msg);

/** @brief Render Tab Bar, Address Bar, Viewport (Speed Dial / Web / BBS), Status Bar. */
void bs_ui_render(const bs_tab_manager_t *mgr, const bs_page_doc_t *doc,
                  uint8_t doc_tab_index);

/** @brief Under-saved F7 / right-click context menu (252 B patch). */
uint8_t bs_ui_show_context_menu(const bs_tab_manager_t *mgr,
                                bs_mouse_state_t *mouse);

/** @brief Append unsigned 16-bit integer in decimal without 6502 division. */
void bs_ui_append_u16(char *dst, uint8_t max_len, uint16_t val);

/** @brief Update network mode / RTC / lease info displayed in about:cache. */
void bs_ui_set_net_meta(uint8_t net_mode, uint8_t has_rtc, uint32_t t1_sec);

/** @brief Interactive inline URL editor on Row 1 (Address Bar). */
uint8_t bs_ui_edit_address_bar(bs_tab_manager_t *mgr,
                               bs_mouse_state_t *mouse);

#endif /* BREADSURF_C64_UI_H */
