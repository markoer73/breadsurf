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
 * @file web_client.h
 * @brief Streaming HTTP/1.0 + HTML renderer and hardened RFC 854 Telnet filter.
 */

#ifndef BREADSURF_WEB_CLIENT_H
#define BREADSURF_WEB_CLIENT_H

#include "breadsurf/tabs.h"

#include <stdint.h>

#if (defined(BREADSURF_80COL) || defined(BREADSURF_VDC)) && !defined(BREADSURF_HOST_TEST)
#define BS_PAGE_COLS      78u
#define BS_PAGE_MAX_LINES 23u
#define BS_PAGE_MAX_LINKS 7u
#else
#define BS_PAGE_COLS      38u
#if defined(BREADSURF_HOST_TEST)
#define BS_PAGE_MAX_LINES 64u
#else
#define BS_PAGE_MAX_LINES 40u
#endif
#define BS_PAGE_MAX_LINKS 12u
#endif

/** @brief Extracted clickable hyperlink bound to a rendered line. */
typedef struct {
  uint8_t line;
  char href[BS_TAB_URL_MAX + 1u];
} bs_page_link_t;

/* Zero-BSS in-stream style control bytes inside bs_page_doc_t::lines[][].
 * Avoids 0x00 (NUL), 0x08/0x09/0x0E (PETSCII case-lock), 0x0A/0x0D (LF/CR). */
#define BS_STY_BOLD      0x01u
#define BS_STY_ITALIC    0x02u
#define BS_STY_UNDERLINE 0x04u
#define BS_STY_STRIKE    0x08u
#define BS_STY_MASK_BASE 0x10u /* 0x10..0x1F = set 4-bit mask (0x10 = reset) */
#define BS_STY_CODE_BYTE 0x01u /* toggle <code>/<kbd>/<samp> */
#define BS_STY_MARK_BYTE 0x02u /* toggle <mark> (reverse / FG-BG swap) */
#define BS_STY_F_CODE    0x10u
#define BS_STY_F_MARK    0x20u

/** @brief Update active style bitmask from an in-stream control byte (< 0x20). */
static inline uint8_t bs_style_apply_ctrl(uint8_t sty, uint8_t ch) {
  if (ch >= BS_STY_MASK_BASE) {
    return (uint8_t)((sty & 0xF0u) | (ch & 0x0Fu));
  }
  if (ch == BS_STY_CODE_BYTE) {
    return (uint8_t)(sty ^ BS_STY_F_CODE);
  }
  if (ch == BS_STY_MARK_BYTE) {
    return (uint8_t)(sty ^ BS_STY_F_MARK);
  }
  return sty;
}

/**
 * @brief Resolve legible VIC-II foreground color (0..15) for (@p bg, @p base_fg, @p sty).
 *
 * Uses the precalculated CIELAB LUTs (style_palette.h) and guarantees fg != bg
 * even under hostile same-color markup (STRIDE BTM-002).
 */
uint8_t bs_style_resolve_fg(uint8_t bg, uint8_t base_fg, uint8_t sty);

/** @brief Rendered page or Telnet scrollback document buffer. */
typedef struct {
  uint8_t loaded;
  uint8_t is_https;
  uint8_t has_audio;
  uint8_t interrupted;
  uint8_t page_bg;
  uint16_t status_code;
  uint8_t line_count;
  uint8_t link_count;
  char title[BS_TAB_TITLE_MAX + 1u];
  char lines[BS_PAGE_MAX_LINES][BS_PAGE_COLS + 1u];
  uint8_t line_colors[BS_PAGE_MAX_LINES];
  bs_page_link_t links[BS_PAGE_MAX_LINKS];
} bs_page_doc_t;

/** @brief Streaming HTTP/1.0 + HTML parser state (zero large raw buffer). */
typedef struct {
  bs_page_doc_t *doc;
#if defined(BREADSURF_HOST_TEST)
  char base_host[64];
#else
  char base_host[48];
#endif
  uint8_t base_https;
  uint8_t in_headers;
  uint8_t hdr_line_len;
  uint8_t in_tag;
  uint8_t in_comment;
  uint8_t in_entity;
  uint8_t in_pre;
  uint8_t row_has_cell;
  uint8_t skip_depth;   /* inside <script>, <style>, <head>, <svg>, etc. */
#if !defined(BREADSURF_80COL)
  uint8_t hw_capture;   /* 0=off, 1=capturing <style>, 2=capturing <script> */
#endif
  uint8_t in_title;
  uint8_t in_heading;
  uint8_t in_link;
  uint8_t has_style_fg;
  uint8_t style_fg;
  uint8_t last_space;
  uint8_t tag_len;
  uint8_t ent_len;
  char ent_buf[8];
  uint8_t sty_d[6];     /* 6 clamped depth counters (0..15) */
  uint8_t cur_style;    /* active style bits: 0..3 mask, 4=CODE, 5=MARK */
  uint8_t emit_style;   /* style bits emitted so far on current line */
  uint8_t title_len;
  uint8_t cur_col;
  uint8_t body_seen;
  uint8_t is_psid;
  uint8_t psid_len;
  /* Mutually exclusive phase buffers (HTTP header, HTML tag, binary PSID). */
  union {
    char hdr_line[96];
    char tag_buf[128];
    uint8_t psid_hdr[118];
  } u;
} bs_http_parser_t;

/** @brief Hardened streaming Telnet IAC + ANSI CSI filter state (BTM-002). */
typedef struct {
  uint8_t petscii_mode;
  uint8_t iac_state; /* 0=normal, 1=got IAC, 2=got DO/DONT/WILL/WONT, 3=SB, 4=SB+IAC */
  uint8_t iac_cmd;
  uint8_t esc_state; /* 0=normal, 1=got ESC, 2=in CSI */
} bs_telnet_filter_t;

/** @brief Build a standard HTTP/1.0 GET request into @p out_buf (wire ASCII). */
/** @brief Configure guest X-BS-UA / X-BS-HW headers from BREADSURF.CFG. */
void bs_http_set_client_profile(uint8_t ua_mode, uint8_t hw_caps);

/** @brief Bind transient bs_hw_stage_t* for capturing <style>/<script>/id (NULL disables). */
void bs_http_set_hw_stage(void *stage_ptr);

uint16_t bs_http_build_request(const char *ascii_host, const char *ascii_path,
                               uint8_t *out_buf, uint16_t max_len);

/**
 * @brief Build an HTTP/1.0 GET request with optional proxy absolute-URI and Cookie header.
 *
 * Rejects CR/LF/control bytes in @p cookie_hdr (returns 0) to prevent header injection.
 */
uint16_t bs_http_build_proxy_request(const char *ascii_host,
                                     const char *ascii_path,
                                     uint8_t use_proxy_uri,
                                     const char *cookie_hdr,
                                     uint8_t *out_buf, uint16_t max_len);

/** @brief Initialize streaming HTTP/1.0 + HTML parser targeting @p doc. */
void bs_http_parser_init(bs_http_parser_t *p, bs_page_doc_t *doc,
                         const char *base_host, uint8_t base_https);

/** @brief Feed incoming wire ASCII bytes from TCP into the HTTP/HTML parser. */
void bs_http_parser_feed(bs_http_parser_t *p, const uint8_t *ascii_data,
                         uint16_t len);

/** @brief Finalize the rendered document once TCP EOF is reached. */
void bs_http_parser_finish(bs_http_parser_t *p);

/** @brief Flush any partial buffered text without appending "Empty response". */
void bs_http_parser_flush_partial(bs_http_parser_t *p);

/**
 * @brief Mark @p doc as user-interrupted with clear banner (partial) or card (empty).
 *
 * Shifts existing lines and links down by 2 when partial content exists,
 * clamping safely to BS_PAGE_MAX_LINES and dropping out-of-range links.
 */
void bs_doc_mark_interrupted(bs_page_doc_t *doc, const char *url,
                             uint8_t is_80col);

/** @brief Reset @p doc and append a single colored text line. */
void bs_doc_clear(bs_page_doc_t *doc);

/** @brief Append a line of text (PETSCII on C64, ASCII on host) to @p doc. */
void bs_doc_append_line(bs_page_doc_t *doc, const char *text, uint8_t color);

/** @brief Append streamed terminal characters into @p doc (rolling scrollback). */
void bs_doc_append_stream(bs_page_doc_t *doc, const uint8_t *chars,
                          uint16_t len, uint8_t color);

/** @brief Initialize streaming Telnet filter (BTM-002 hardened). */
void bs_telnet_filter_init(bs_telnet_filter_t *f, uint8_t petscii_mode);

/**
 * @brief Filter incoming Telnet wire bytes.
 *
 * Strips RFC 854 IAC sequences (generating strictly WONT/DONT replies),
 * strips ENQ (0x05), ANSI CSI queries (DSR/DA), and PETSCII case switches
 * ($08/$09/$0E/$8E).
 *
 * @return Number of safe display bytes written to @p out_text.
 */
uint16_t bs_telnet_filter_rx(bs_telnet_filter_t *f, const uint8_t *in_bytes,
                             uint16_t in_len, uint8_t *out_text,
                             uint16_t out_max, uint8_t *out_reply,
                             uint16_t reply_max, uint16_t *reply_len);

#ifndef BREADSURF_HOST_TEST
/** @brief Cooperative non-blocking fetch engine state. */
typedef enum {
  BS_FETCH_IDLE = 0,
  BS_FETCH_DNS = 1,
  BS_FETCH_TCP = 2,
  BS_FETCH_HTTP_RX = 3,
  BS_FETCH_TELNET_DNS = 4,
  BS_FETCH_TELNET_TCP = 5,
  BS_FETCH_DONE = 6,
  BS_FETCH_INTERRUPTED = 7,
  BS_FETCH_ERROR = 8
} bs_fetch_state_t;

#define BS_FETCH_F_IMAGE   0x01u
#define BS_FETCH_F_KOALA   0x02u
#define BS_FETCH_F_TELNET  0x04u
#define BS_FETCH_F_PETSCII 0x08u

/** @brief Per-session cooperative fetch descriptor (drives 1 active transfer). */
typedef struct {
  bs_fetch_state_t state;
  uint8_t tab_index;
  uint8_t flags;
  uint8_t use_proxy;
  uint8_t idle_ticks;
  uint8_t last_j;
  uint8_t target_ip[4];
  uint16_t target_port;
  uint8_t img_is_koala;
  uint8_t img_bg;
} bs_fetch_t;

/** @brief Return last fetch error message string (static storage). */
const char *bs_fetch_err(void);

/**
 * @brief Start a non-blocking HTTP/HTTPS/Image/Telnet fetch into @p f.
 *
 * @return 1 if cooperative state machine started, 0 on immediate validation/NIC error.
 */
uint8_t bs_fetch_start(bs_fetch_t *f, uint8_t tab_index, const char *url,
                       uint8_t flags);

/**
 * @brief Advance the active cooperative fetch by one VBlank frame step.
 *
 * @return Updated state (stays DNS/TCP/HTTP_RX while in flight; DONE/ERROR on end).
 */
bs_fetch_state_t bs_fetch_step(bs_fetch_t *f, bs_page_doc_t *doc);

/**
 * @brief Cancel the active fetch, close TCP, and mark @p doc interrupted.
 */
void bs_fetch_cancel(bs_fetch_t *f, bs_page_doc_t *doc, const char *url);
#endif

#endif /* BREADSURF_WEB_CLIENT_H */
