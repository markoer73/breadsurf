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
 * @file web_m4.h
 * @brief Portable WEB.OVL (Milestone M4) helpers: CSS color parsing & contrast
 *        guard, #anchor jumps, hardened <meta refresh> & <frameset>, <blink> /
 *        <marquee> animation, bounded View Source capture, and Full-Screen
 *        Image Tab Accept: negotiation / BTM-002 binary payload validators.
 */

#ifndef BREADSURF_WEB_M4_H
#define BREADSURF_WEB_M4_H

#include "breadsurf/tabs.h"

#include <stdint.h>

#define BS_M4_MAX_ANCHORS     8u
#define BS_M4_ANCHOR_NAME_MAX 24u
#define BS_M4_MAX_FRAMES      4u
#define BS_M4_FRAME_NAME_MAX  16u
#define BS_M4_META_MAX_HOPS   3u
#define BS_M4_META_MAX_DELAY  60u

#if defined(BREADSURF_HOST_TEST)
#define BS_M4_SOURCE_CAP      4096u
#else
#define BS_M4_SOURCE_CAP      512u
#endif

#define BS_KOALA_IMG_BYTES    10003u
#define BS_HIRES_IMG_BYTES    9000u
#define BS_SPRITE_IMG_BYTES   64u

/* Per-line HTML animation flags stored alongside bs_page_doc_t lines. */
#define BS_LINE_FLAG_NONE     0x00u
#define BS_LINE_FLAG_BLINK    0x01u
#define BS_LINE_FLAG_MARQUEE  0x02u

/** @brief Full-screen image tab negotiation format (Accept: header). */
typedef enum {
  BS_IMG_MODE_KOALA = 0,
  BS_IMG_MODE_HIRES = 1,
  BS_IMG_MODE_PETSCII = 2,
  BS_IMG_MODE_ASCII = 3
} bs_img_mode_t;

/** @brief Named in-page #anchor entry. */
typedef struct {
  char name[BS_M4_ANCHOR_NAME_MAX];
  uint8_t line;
} bs_anchor_entry_t;

/** @brief Fixed-capacity #anchor lookup table. */
typedef struct {
  uint8_t count;
  bs_anchor_entry_t items[BS_M4_MAX_ANCHORS];
} bs_anchor_table_t;

/** @brief Validated <meta http-equiv="refresh"> target. */
typedef struct {
  uint8_t delay_sec;
  uint8_t hops;
  char url[BS_TAB_URL_MAX + 1u];
} bs_meta_refresh_t;

/** @brief Validated <frame> entry inside a <frameset>. */
typedef struct {
  char name[BS_M4_FRAME_NAME_MAX];
  char url[BS_TAB_URL_MAX + 1u];
} bs_frame_entry_t;

/** @brief Fixed-capacity <frameset> list. */
typedef struct {
  uint8_t count;
  bs_frame_entry_t items[BS_M4_MAX_FRAMES];
} bs_frame_list_t;

/** @brief Bounded, sanitized raw HTML View Source capture buffer. */
typedef struct {
  uint16_t len;
  uint8_t truncated;
  char data[BS_M4_SOURCE_CAP + 1u];
} bs_source_buf_t;

/** @brief Parse CSS color (#rgb, #rrggbb, or named color) to VIC-II 0..15. */
uint8_t bs_css_parse_color(const char *val, uint8_t *out_c64_color);

/**
 * @brief Parse inline CSS style="" for color: and background-color:.
 *
 * Automatically enforces fg != bg contrast when both colors are specified.
 */
uint8_t bs_css_parse_inline_style(const char *style_attr,
                                  uint8_t *out_fg, uint8_t *has_fg,
                                  uint8_t *out_bg, uint8_t *has_bg);

/** @brief Clear all recorded #anchor entries. */
void bs_anchor_clear(bs_anchor_table_t *t);

/** @brief Record an #anchor name mapped to rendered document @p line. */
uint8_t bs_anchor_add(bs_anchor_table_t *t, const char *name, uint8_t line);

/** @brief Case-insensitive lookup for @p fragment (optional leading '#'). */
uint8_t bs_anchor_find(const bs_anchor_table_t *t, const char *fragment,
                       uint8_t *out_line);

/**
 * @brief Parse and validate a <meta http-equiv="refresh" content="..."> value.
 *
 * BTM-001/BTM-002 hardening: clamps delay to [0..60], rejects loop when
 * @p current_hops >= BS_M4_META_MAX_HOPS (3), and rejects forbidden URI
 * schemes (javascript:, file:, data:, vbscript:) and CRLF/control chars.
 */
uint8_t bs_meta_refresh_parse(const char *content_attr, const char *base_host,
                              uint8_t base_https, uint8_t current_hops,
                              bs_meta_refresh_t *out);

/** @brief Clear all recorded <frame> entries. */
void bs_frames_clear(bs_frame_list_t *fl);

/**
 * @brief Validate and append a <frame name="..." src="..."> entry.
 *
 * Caps at BS_M4_MAX_FRAMES (4) and rejects dangerous schemes / CRLF.
 */
uint8_t bs_frames_add(bs_frame_list_t *fl, const char *name, const char *src,
                      const char *base_host, uint8_t base_https);

/** @brief Return 1 when <blink> text should be visible at @p frame_tick. */
uint8_t bs_blink_visible(uint16_t frame_tick);

/** @brief Extract a smooth scrolling <marquee> window into @p out_buf. */
void bs_marquee_slice(const char *text, uint16_t frame_tick, uint8_t width,
                      char *out_buf, uint8_t out_max);

/** @brief Reset View Source capture buffer. */
void bs_source_clear(bs_source_buf_t *sb);

/** @brief Append sanitized ASCII HTML bytes into bounded View Source buffer. */
void bs_source_append(bs_source_buf_t *sb, const uint8_t *ascii_bytes,
                      uint16_t len);

/** @brief Extract wrapped line @p line_idx (max @p cols) for View Source. */
uint8_t bs_source_extract_line(const bs_source_buf_t *sb, uint16_t line_idx,
                               uint8_t cols, char *out_line, uint8_t out_max);

/** @brief Return canonical HTTP Accept: header value for @p mode. */
const char *bs_img_accept_header(bs_img_mode_t mode);

/**
 * @brief Validate binary/text image payload bounds for @p mode (BTM-002).
 *
 * Requires exact 10,003 B for Koala and 9,000 B for Hi-Res.
 */
uint8_t bs_img_validate_payload(bs_img_mode_t mode, const uint8_t *data,
                                uint16_t len);

/**
 * @brief Build HTTP/1.0 GET request with an explicit Accept: header (BTM-001).
 *
 * Rejects CR/LF/control bytes in @p accept_hdr (returns 0).
 */
uint16_t bs_http_build_accept_request(const char *ascii_host,
                                      const char *ascii_path,
                                      uint8_t use_proxy_uri,
                                      const char *accept_hdr,
                                      uint8_t *out_buf, uint16_t max_len);

#endif /* BREADSURF_WEB_M4_H */
