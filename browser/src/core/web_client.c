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

#include "breadsurf/web_client.h"

#include "breadsurf/bs_hw_stage.h"
#include "breadsurf/cookies.h"
#include "breadsurf/mouse.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/style_palette.h"
#include "breadsurf/url.h"
#ifndef BREADSURF_HOST_TEST
#include "breadsurf/c64_ui.h"
#endif

#include <string.h>

/* C64 VIC-II color constants (portable for both host tests and cc65). */
#define BS_COL_WHITE      1u
#define BS_COL_CYAN       3u
#define BS_COL_YELLOW     7u
#define BS_COL_LIGHTGREEN 13u
#define BS_COL_LIGHTBLUE  14u
#define BS_COL_GRAY3      15u

static char native_lower(char c) {
  if (c >= 'A' && c <= 'Z') {
    return (char)(c - 'A' + 'a');
  }
  return c;
}

static uint8_t native_starts_ci(const char *s, const char *prefix) {
  uint8_t i = 0u;
  while (prefix[i] != '\0') {
    if (native_lower(s[i]) != native_lower(prefix[i])) {
      return 0u;
    }
    ++i;
  }
  return 1u;
}

static char wire_to_native(uint8_t ascii_c) {
#ifdef __CC65__
  return (char)bs_ascii_to_petscii(ascii_c);
#else
  return (char)ascii_c;
#endif
}

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_NOINLINE __attribute__((noinline))
#else
#define BS_NOINLINE
#endif

static uint8_t *g_req_dst;
static uint16_t g_req_pos;
static uint16_t g_req_max;
#ifndef BREADSURF_80COL
static uint8_t g_client_profile; /* bits 0..1 = UA mode, bit 2 = HW CSS, bit 3 = HW JS */
#ifdef BREADSURF_HOST_TEST
static bs_hw_stage_t *g_hw_stage;
#define HW_STAGE_PTR (g_hw_stage)
#else
static uint8_t g_hw_stage_on;
#define HW_STAGE_PTR ((bs_hw_stage_t *)0xC100u)
#endif
#endif

void bs_http_set_client_profile(uint8_t ua_mode, uint8_t hw_caps) {
#ifndef BREADSURF_80COL
  g_client_profile = (uint8_t)((ua_mode & 0x03u) | ((hw_caps & 0x03u) << 2));
#else
  (void)ua_mode;
  (void)hw_caps;
#endif
}

void bs_http_set_hw_stage(void *stage_ptr) {
#ifndef BREADSURF_80COL
#ifdef BREADSURF_HOST_TEST
  g_hw_stage = (bs_hw_stage_t *)stage_ptr;
#else
  g_hw_stage_on = (stage_ptr != NULL) ? 1u : 0u;
#endif
#else
  (void)stage_ptr;
#endif
}

#ifndef BREADSURF_80COL
static BS_NOINLINE void hw_stage_append(uint8_t kind, char ch) {
  if (kind == 1u) {
    uint16_t n = HW_STAGE_PTR->css_len;
    if (n < BS_HW_STAGE_CSS_MAX) {
      HW_STAGE_PTR->css_buf[n++] = ch;
      HW_STAGE_PTR->css_buf[n] = '\0';
      HW_STAGE_PTR->css_len = n;
    }
  } else {
    uint16_t n = HW_STAGE_PTR->js_len;
    if (n < BS_HW_STAGE_JS_MAX) {
      HW_STAGE_PTR->js_buf[n++] = ch;
      HW_STAGE_PTR->js_buf[n] = '\0';
      HW_STAGE_PTR->js_len = n;
    }
  }
}
#endif

static BS_NOINLINE void append_req_str(const char *s) {
  while (*s != '\0' && (uint16_t)(g_req_pos + 1u) < g_req_max) {
    uint8_t c = (uint8_t)(*s++);
#ifdef __CC65__
    if (c != 0x0Du && c != 0x0Au) {
      c = bs_petscii_to_ascii(c);
    }
#endif
    g_req_dst[g_req_pos++] = c;
  }
  g_req_dst[g_req_pos] = 0u;
}

uint16_t bs_http_build_proxy_request(const char *ascii_host,
                                     const char *ascii_path,
                                     uint8_t use_proxy_uri,
                                     const char *cookie_hdr,
                                     uint8_t *out_buf, uint16_t max_len) {
  if (ascii_host == NULL || ascii_host[0] == '\0' || max_len < 64u) {
    return 0u;
  }
  if (cookie_hdr != NULL && cookie_hdr[0] != '\0') {
    const char *p = cookie_hdr;
    while (*p != '\0') {
      uint8_t c = (uint8_t)(*p++);
      if (c < 0x20u || c == 0x7Fu) {
        return 0u;
      }
    }
  }
  g_req_dst = out_buf;
  g_req_pos = 0u;
  g_req_max = max_len;
  append_req_str(use_proxy_uri ? "GET http://" : "GET ");
  if (use_proxy_uri) {
    append_req_str(ascii_host);
  }
  append_req_str((ascii_path != NULL && ascii_path[0] != '\0') ? ascii_path : "/");
  append_req_str(" HTTP/1.0\r\nHost: ");
  append_req_str(ascii_host);
  append_req_str("\r\nUser-Agent: BreadSurf/1.0 (C64)\r\n");
#ifndef BREADSURF_80COL
  {
    uint8_t u = (uint8_t)(g_client_profile & 0x03u);
    if (u != 0u) {
      append_req_str(u == 1u ? "X-BS-UA: mobile\r\n" : "X-BS-UA: desktop\r\n");
    }
    if (g_client_profile & 0x0Cu) {
      append_req_str((g_client_profile & 0x08u) ? "X-BS-HW: css,js\r\n"
                                                : "X-BS-HW: css\r\n");
    }
  }
#endif
  if (cookie_hdr != NULL && cookie_hdr[0] != '\0') {
    append_req_str("Cookie: ");
    append_req_str(cookie_hdr);
    append_req_str("\r\n");
  }
  append_req_str("Connection: close\r\n\r\n");
  return g_req_pos;
}

uint16_t bs_http_build_request(const char *ascii_host, const char *ascii_path,
                               uint8_t *out_buf, uint16_t max_len) {
  return bs_http_build_proxy_request(ascii_host, ascii_path, 0u, NULL,
                                     out_buf, max_len);
}

#ifndef BREADSURF_HOST_TEST
extern bs_page_doc_t g_doc;
#define D_PTR (&g_doc)
#else
#define D_PTR (doc)
#endif

void bs_doc_clear(bs_page_doc_t *doc) {
  (void)doc;
  memset(D_PTR, 0, sizeof(*D_PTR));
}

BS_NOINLINE uint8_t bs_style_resolve_fg(uint8_t bg, uint8_t base_fg, uint8_t sty) {
  uint8_t b = (uint8_t)(bg & 0x0Fu);
  uint8_t f = (uint8_t)(base_fg & 0x0Fu);
  const uint8_t *th = kBsBgThemeLut[b];
  if (f == b) {
    f = (uint8_t)(th[0] >> 4);
  }
  if (sty == 0u) {
    return f;
  }
  if (sty & BS_STY_F_MARK) {
    return (uint8_t)(th[2] & 0x0Fu);
  }
  if (sty & BS_STY_F_CODE) {
    return (uint8_t)(th[2] >> 4);
  }
  if ((sty & (BS_STY_BOLD | BS_STY_ITALIC)) == (BS_STY_BOLD | BS_STY_ITALIC)) {
    return (uint8_t)(th[3] >> 4);
  }
  if (sty & (BS_STY_BOLD | BS_STY_ITALIC)) {
    uint8_t pair = kBsStylePairLut[(uint8_t)((b << 4) | f)];
    return (sty & BS_STY_BOLD) ? (uint8_t)(pair >> 4) : (uint8_t)(pair & 0x0Fu);
  }
  if (sty & BS_STY_UNDERLINE) {
    return (uint8_t)(th[3] & 0x0Fu);
  }
  return (b == 12u) ? 11u : 12u; /* BS_STY_STRIKE */
}

BS_NOINLINE void bs_doc_append_line(bs_page_doc_t *doc, const char *text, uint8_t color) {
  uint8_t idx;
  (void)doc;
  if (D_PTR->line_count >= BS_PAGE_MAX_LINES) {
    return;
  }
  idx = D_PTR->line_count++;
  strncpy(D_PTR->lines[idx], text, BS_PAGE_COLS);
  D_PTR->lines[idx][BS_PAGE_COLS] = '\0';
  D_PTR->line_colors[idx] = color;
}

#if !defined(BREADSURF_NO_TELNET) || defined(BREADSURF_HOST_TEST)
static void doc_scroll_up_one(bs_page_doc_t *doc) {
  uint8_t i;
  for (i = 1u; i < BS_PAGE_MAX_LINES; ++i) {
    memcpy(doc->lines[i - 1u], doc->lines[i], BS_PAGE_COLS + 1u);
    doc->line_colors[i - 1u] = doc->line_colors[i];
  }
  doc->lines[BS_PAGE_MAX_LINES - 1u][0] = '\0';
  doc->line_colors[BS_PAGE_MAX_LINES - 1u] = BS_COL_LIGHTGREEN;
}

void bs_doc_append_stream(bs_page_doc_t *doc, const uint8_t *chars,
                          uint16_t len, uint8_t color) {
  uint16_t i;
  if (doc->line_count == 0u) {
    doc->line_count = 1u;
    doc->lines[0][0] = '\0';
    doc->line_colors[0] = color;
  }
  for (i = 0u; i < len; ++i) {
    uint8_t c = chars[i];
    uint8_t row = (uint8_t)(doc->line_count - 1u);
    uint8_t clen = (uint8_t)strlen(doc->lines[row]);
    if (c == 0x0Du || c == 0x0Au) {
      if (c == 0x0Au && clen == 0u && doc->line_count > 1u) {
        continue; /* collapse CR+LF */
      }
      if (doc->line_count >= BS_PAGE_MAX_LINES) {
        doc_scroll_up_one(doc);
      } else {
        ++doc->line_count;
      }
      row = (uint8_t)(doc->line_count - 1u);
      doc->lines[row][0] = '\0';
      doc->line_colors[row] = color;
    } else if (c >= 0x20u) {
      if (clen >= BS_PAGE_COLS) {
        if (doc->line_count >= BS_PAGE_MAX_LINES) {
          doc_scroll_up_one(doc);
        } else {
          ++doc->line_count;
        }
        row = (uint8_t)(doc->line_count - 1u);
        clen = 0u;
        doc->lines[row][0] = '\0';
        doc->line_colors[row] = color;
      }
      doc->lines[row][clen++] = (char)c;
      doc->lines[row][clen] = '\0';
    }
  }
}
#endif

#ifndef BREADSURF_HOST_TEST
extern bs_page_doc_t g_doc;
#if defined(BREADSURF_80COL)
typedef char bs_parser_fits_0500[(sizeof(bs_http_parser_t) <= 0xE3u) ? 1 : -1];
extern bs_http_parser_t g_fetch_parser;
#else
static bs_http_parser_t g_fetch_parser;
#endif
#define PP (&g_fetch_parser)
#define PD (&g_doc)
#define P_PARAM void
#define P_PARAM_C
#define P_ARG
#define P_ARG_C
#else
#define PP (p)
#define PD (p->doc)
#define P_PARAM bs_http_parser_t *p
#define P_PARAM_C bs_http_parser_t *p,
#define P_ARG p
#define P_ARG_C p,
#endif

static BS_NOINLINE void parser_newline(P_PARAM) {
  if (PP->cur_col == 0u) {
    return;
  }
  if (PD->line_count < BS_PAGE_MAX_LINES) {
    PD->lines[PD->line_count][PP->cur_col] = '\0';
    ++PD->line_count;
  }
  PP->cur_col = 0u;
  PP->emit_style = 0u;
  PP->last_space = 1u;
}

static BS_NOINLINE void parser_emit_native(P_PARAM_C char ch) {
  uint8_t need_sty;
  if (PD->line_count >= BS_PAGE_MAX_LINES) {
    return;
  }
  if (ch == ' ' || ch == '\t') {
    if (PP->last_space || PP->cur_col == 0u) {
      return;
    }
    ch = ' ';
    PP->last_space = 1u;
  } else {
    PP->last_space = 0u;
  }

  need_sty = (uint8_t)(PP->cur_style != PP->emit_style);
  if (PP->cur_col >= (uint8_t)(BS_PAGE_COLS - (need_sty ? 3u : 0u))) {
    parser_newline(P_ARG);
    if (ch == ' ' || PD->line_count >= BS_PAGE_MAX_LINES) {
      return;
    }
    need_sty = (uint8_t)(PP->cur_style != 0u);
  }
  if (PP->cur_col == 0u) {
    PD->line_colors[PD->line_count] =
        PP->has_style_fg ? PP->style_fg
                         : (PP->in_heading ? BS_COL_YELLOW
                                           : (PP->in_link ? BS_COL_CYAN : BS_COL_WHITE));
  }
  if (need_sty) {
    uint8_t cur = PP->cur_style;
    uint8_t em = PP->emit_style;
    char *dst = PD->lines[PD->line_count];
    if ((cur & 0x0Fu) != (em & 0x0Fu)) {
      dst[PP->cur_col++] = (char)(BS_STY_MASK_BASE | (cur & 0x0Fu));
    }
    if ((cur ^ em) & BS_STY_F_CODE) {
      dst[PP->cur_col++] = (char)BS_STY_CODE_BYTE;
    }
    if ((cur ^ em) & BS_STY_F_MARK) {
      dst[PP->cur_col++] = (char)BS_STY_MARK_BYTE;
    }
    PP->emit_style = cur;
  }
  PD->lines[PD->line_count][PP->cur_col++] = ch;
  PD->lines[PD->line_count][PP->cur_col] = '\0';
}

static void parser_process_header_line(P_PARAM) {
  const char *s = PP->u.hdr_line;
  PP->u.hdr_line[PP->hdr_line_len] = '\0';
  if (native_starts_ci(s, "http/")) {
    const char *sp = strchr(s, ' ');
    if (sp != NULL) {
      uint16_t code = 0u;
      ++sp;
      while (*sp >= '0' && *sp <= '9') {
        code = (uint16_t)(code * 10u + (uint16_t)(*sp - '0'));
        ++sp;
      }
      PD->status_code = code;
    }
  } else if (native_starts_ci(s, "x-c64ermu-upstream-scheme:")) {
    const char *v = s + 26u;
    while (*v == ' ' || *v == '\t') {
      ++v;
    }
    if (native_starts_ci(v, "https")) {
      PD->is_https = 1u;
    }
  } else if (native_starts_ci(s, "set-cookie:")) {
    const char *v = s + 11u;
    while (*v == ' ' || *v == '\t') {
      ++v;
    }
    (void)bs_cookie_ingest_header(PP->base_host, v);
  }
}

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
/* Shares $CF40-$CF9F (96 B) with g_ascii_path (mutually exclusive HTTP phases). */
extern char g_href_tmp[BS_TAB_URL_MAX + 1u];
#else
static char g_href_tmp[BS_TAB_URL_MAX + 1u];
#endif

static void copy_str_bounded(char *dst, const char *src, uint8_t max_len) {
  uint8_t k = 0u;
  while (src[k] != '\0' && k < max_len) {
    dst[k] = src[k];
    ++k;
  }
  dst[k] = '\0';
}

static BS_NOINLINE void parser_emit_str(P_PARAM_C const char *s) {
  while (*s != '\0') {
    parser_emit_native(P_ARG_C *s++);
  }
}

static BS_NOINLINE uint8_t extract_attr_val(const char *attrs, const char *key,
                                char *out, uint8_t max_len) {
  uint8_t klen = (uint8_t)strlen(key);
  const char *q = attrs;
  while (*q != '\0') {
    if (native_starts_ci(q, key) && q[klen] == '=') {
      char quote = 0;
      uint8_t len = 0u;
      q += klen + 1u;
      if (*q == '"' || *q == '\'') {
        quote = *q++;
      }
      while (*q != '\0' && (quote ? (*q != quote) : (*q != ' ' && *q != '>' && *q != '/'))) {
        if (len < max_len) {
          out[len++] = *q;
        }
        ++q;
      }
      out[len] = '\0';
      return 1u;
    }
    ++q;
  }
  out[0] = '\0';
  return 0u;
}

static BS_NOINLINE void append_url_part(char *dst, uint8_t *pos,
                                        const char *src) {
  while (*src != '\0' && *pos < BS_TAB_URL_MAX) {
    dst[(*pos)++] = *src++;
  }
  dst[*pos] = '\0';
}

static void parser_record_href(P_PARAM_C const char *href) {
  bs_page_link_t *lnk;
  uint8_t pos = 0u;
  uint8_t use_https = PD->is_https ? 1u : PP->base_https;

  if (PD->link_count >= BS_PAGE_MAX_LINKS || href[0] == '\0' ||
      href[0] == '#') {
    return;
  }
  lnk = &PD->links[PD->link_count];
  if (native_starts_ci(href, "http://") || native_starts_ci(href, "https://")) {
    copy_str_bounded(lnk->href, href, BS_TAB_URL_MAX);
  } else if (href[0] == '/' && href[1] == '/') {
    append_url_part(lnk->href, &pos, use_https ? "https:" : "http:");
    append_url_part(lnk->href, &pos, href);
  } else if (href[0] == '/') {
    append_url_part(lnk->href, &pos, use_https ? "https://" : "http://");
    append_url_part(lnk->href, &pos, PP->base_host);
    append_url_part(lnk->href, &pos, href);
  } else {
    return;
  }
  lnk->line = PD->line_count;
  ++PD->link_count;
}

static BS_NOINLINE char lookup_char_map(const char *name, const char *map) {
  const char *p = map;
  while (*p != '\0') {
    const char *a = name;
    while (*p >= 'a' && *p <= 'z' && *a == *p) {
      ++a;
      ++p;
    }
    if (*a == '\0' && (*p < 'a' || *p > 'z')) {
      return *p;
    }
    while (*p >= 'a' && *p <= 'z') {
      ++p;
    }
    if (*p != '\0') {
      ++p;
    }
  }
  return 0;
}

static BS_NOINLINE uint8_t parse_c64_color(const char *cp) {
  static const uint8_t kRgb8[8] = {0u, 6u, 5u, 3u, 2u, 4u, 7u, 1u};
  while (*cp == ' ') ++cp;
  if (cp[0] == '#') {
    uint8_t lh = (uint8_t)(cp[2] && cp[4] && cp[5]);
    uint8_t idx = (uint8_t)((((cp[1] | 0x20u) >= '8') ? 4u : 0u) |
                            ((((lh ? cp[3] : cp[2]) | 0x20u) >= '8') ? 2u : 0u) |
                            ((((lh ? cp[5] : cp[3]) | 0x20u) >= '8') ? 1u : 0u));
    return kRgb8[idx];
  }
  {
    char tok[8];
    uint8_t k = 0u;
    char m;
    while (cp[k] != '\0' && k < 7u) {
      char c = native_lower(cp[k]);
      if (c < 'a' || c > 'z') break;
      tok[k++] = c;
    }
    tok[k] = '\0';
    m = lookup_char_map(
        tok,
        "black\x10" "white\x11" "red\x12" "cyan\x13" "purple\x14"
        "green\x15" "blue\x16" "yellow\x17" "orange\x18" "brown\x19"
        "gray\x1c" "grey\x1c");
    if (m != 0) {
      return (uint8_t)((uint8_t)m & 0x0Fu);
    }
  }
  return 0xFFu;
}

static BS_NOINLINE void apply_inline_style(P_PARAM_C const char *cp,
                                           uint8_t is_body) {
  const char *s = cp;
  while (*s != '\0') {
    if (*s == ':' && s >= cp + 5 && native_starts_ci(s - 5, "color")) {
      uint8_t is_bg = (uint8_t)(s > cp + 5 && s[-6] == '-');
      uint8_t c = parse_c64_color(s + 1);
      if (c < 16u) {
        if (is_body && is_bg) {
          PD->page_bg = c;
        } else if (!is_body && !is_bg) {
          PP->style_fg = c;
          PP->has_style_fg = 1u;
        }
      }
    }
    ++s;
  }
}

static BS_NOINLINE void parser_style_tag(P_PARAM_C uint8_t bit_idx,
                                         uint8_t closing) {
  static const uint8_t kStyBit[6] = {1u, 2u, 4u, 8u, 16u, 32u};
  uint8_t d = PP->sty_d[bit_idx];
  uint8_t mask = kStyBit[bit_idx];
  if (!closing) {
    if (d < 15u) ++d;
  } else if (d > 0u) {
    --d;
  }
  PP->sty_d[bit_idx] = d;
  if (d != 0u) {
    PP->cur_style |= mask;
  } else {
    PP->cur_style &= (uint8_t)(~mask);
  }
}

static const char *g_tag_attrs;

static BS_NOINLINE uint8_t tag_attr(const char *key, uint8_t max_len) {
  return extract_attr_val(g_tag_attrs, key, g_href_tmp, max_len);
}

#ifndef BREADSURF_80COL
static BS_NOINLINE void hw_stage_record_id(uint8_t line_idx) {
#ifdef BREADSURF_HOST_TEST
  if (g_hw_stage == NULL) return;
#else
  if (!g_hw_stage_on) return;
#endif
  if (HW_STAGE_PTR->id_count < BS_HW_STAGE_MAX_IDS &&
      tag_attr("id", BS_HW_STAGE_ID_MAX) && g_href_tmp[0] != '\0') {
    bs_hw_id_map_t *m = &HW_STAGE_PTR->ids[HW_STAGE_PTR->id_count++];
    copy_str_bounded(m->id, g_href_tmp, BS_HW_STAGE_ID_MAX);
    m->line_idx = line_idx;
  }
}
#endif

static BS_NOINLINE void parser_process_tag(P_PARAM) {
  char name[12];
  uint8_t closing = 0u;
  uint8_t self_close = 0u;
  uint8_t i = 0u;
  uint8_t n = 0u;
  uint8_t end = PP->tag_len;
  char marker;

  PP->u.tag_buf[PP->tag_len] = '\0';
  while (PP->u.tag_buf[i] == ' ' || PP->u.tag_buf[i] == '\t') {
    ++i;
  }
  if (PP->u.tag_buf[i] == '\0' || PP->u.tag_buf[i] == '!' || PP->u.tag_buf[i] == '?') {
    return;
  }
  while (end > i && (PP->u.tag_buf[end - 1u] == ' ' || PP->u.tag_buf[end - 1u] == '\t')) {
    --end;
  }
  if (end > i && PP->u.tag_buf[end - 1u] == '/') {
    self_close = 1u;
  }
  if (PP->u.tag_buf[i] == '/') {
    closing = 1u;
    ++i;
  }
  while (PP->u.tag_buf[i] != '\0' && PP->u.tag_buf[i] != ' ' &&
         PP->u.tag_buf[i] != '\t' && PP->u.tag_buf[i] != '/' && n < 11u) {
    name[n++] = native_lower(PP->u.tag_buf[i++]);
  }
  name[n] = '\0';
  g_tag_attrs = PP->u.tag_buf + i;

  {
    char tok = lookup_char_map(
        name,
        "body\x21" "title\x22" "embed\x23" "head\x24"
        "script\x25" "style\x25" "noscript\x25" "iframe\x25"
        "svg\x25" "template\x25" "object\x25" "canvas\x25");
    if (tok == 0x21) { /* body */
      PP->skip_depth = 0u;
      PP->in_title = 0u;
      if (!closing) {
        if (tag_attr("bgcolor", 16u)) {
          uint8_t c = parse_c64_color(g_href_tmp);
          if (c < 16u) PD->page_bg = c;
        }
        if (tag_attr("style", 48u)) {
          apply_inline_style(P_ARG_C g_href_tmp, 1u);
        }
      }
      return;
    }
    if (tok == 0x22) { /* title */
      if (PP->skip_depth <= 1u) PP->in_title = closing ? 0u : 1u;
      return;
    }
    if (tok == 0x23) return; /* embed */
    if (tok == 0x24 || tok == 0x25) { /* head & skipped blocks */
      if (!closing) {
        if (!self_close && PP->skip_depth < 16u) {
          ++PP->skip_depth;
#ifndef BREADSURF_80COL
          if (
#ifdef BREADSURF_HOST_TEST
              g_hw_stage != NULL &&
#else
              g_hw_stage_on &&
#endif
              tok == 0x25 && PP->skip_depth == 1u) {
            if (name[0] == 's' && name[1] == 't') {
              PP->hw_capture = 1u;
            } else if (name[0] == 's' && name[1] == 'c') {
              PP->hw_capture = 2u;
            }
          }
#endif
        }
      } else {
        if (tok == 0x24) PP->in_title = 0u;
#ifndef BREADSURF_80COL
        if (tok == 0x25 && PP->skip_depth <= 1u) {
          PP->hw_capture = 0u;
        }
#endif
        if (PP->skip_depth > 0u) --PP->skip_depth;
      }
      return;
    }
  }
  if (PP->skip_depth > 0u) {
    return;
  }
  if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && name[2] == '\0') {
    parser_newline(P_ARG);
    PP->in_heading = closing ? 0u : 1u;
    if (closing) PP->has_style_fg = 0u;
  } else {
    marker = lookup_char_map(
        name,
        "b\x01" "strong\x01" "i\x02" "em\x02" "u\x03" "del\x04" "s\x04"
        "code\x05" "kbd\x05" "samp\x05" "mark\x06"
        "blink\x10" "marquee\x11" "tr\x12" "th\x13" "td\x13" "hr\x14"
        "pre\x15" "blockquote\x16" "li\x17" "q\x18" "sup\x19" "sub\x1a"
        "img\x1b" "audio\x1c" "bgsound\x1c" "video\x1d" "a\x1e" "frame\x1f"
        "p\x20" "br\x20" "div\x20" "dt\x20" "dd\x20" "dl\x20" "ul\x20"
        "ol\x20" "header\x20" "nav\x20" "main\x20" "article\x20" "section\x20"
        "footer\x20" "aside\x20" "figure\x20" "figcaption\x20" "details\x20"
        "summary\x20" "caption\x20");
    if (marker >= 1 && marker <= 6) {
      parser_style_tag(P_ARG_C (uint8_t)(marker - 1), closing);
    } else if (marker == 0x10 || marker == 0x11) {
      if (!closing && PD->line_count < BS_PAGE_MAX_LINES) {
        PD->line_colors[PD->line_count] |= (marker == 0x10) ? 0x10u : 0x20u;
      }
    } else if (marker == 0x12) { /* tr */
      parser_newline(P_ARG);
      PP->row_has_cell = 0u;
    } else if (marker == 0x13) { /* th/td */
      if (!closing) {
        if (PP->row_has_cell) parser_emit_str(P_ARG_C " | ");
        PP->row_has_cell = 1u;
      }
    } else if (marker == 0x14) { /* hr */
      uint8_t k;
      parser_newline(P_ARG);
      for (k = 0u; k < 36u; ++k) parser_emit_native(P_ARG_C '-');
      parser_newline(P_ARG);
    } else if (marker == 0x15) { /* pre */
      parser_newline(P_ARG);
      PP->in_pre = closing ? 0u : 1u;
    } else if (marker == 0x16 || marker == 0x17 || marker == 0x20) {
      parser_newline(P_ARG);
      if (!closing && marker != 0x20) {
        parser_emit_str(P_ARG_C (marker == 0x16) ? "| " : "* ");
      }
    } else if (marker == 0x18) { /* q */
      parser_emit_native(P_ARG_C '"');
    } else if (marker == 0x19 || marker == 0x1a) { /* sup/sub */
      if (!closing) parser_emit_native(P_ARG_C (marker == 0x19) ? '^' : '_');
    } else if (marker == 0x1b && !closing) { /* img */
      if (tag_attr("alt", 24u) && g_href_tmp[0] != '\0') {
        parser_emit_str(P_ARG_C "[IMG: ");
        parser_emit_str(P_ARG_C g_href_tmp);
        parser_emit_str(P_ARG_C "] ");
      } else {
        parser_emit_str(P_ARG_C "[IMG] ");
      }
    } else if ((marker == 0x1c || marker == 0x1d) && !closing) { /* audio/video */
      if (marker == 0x1c) PD->has_audio = 1u;
      parser_emit_str(P_ARG_C (marker == 0x1c) ? "[AUDIO] " : "[VIDEO] ");
    } else if (marker == 0x1e || marker == 0x1f) { /* a / frame */
      uint8_t is_frame = (uint8_t)(marker == 0x1f);
      if (closing) {
        PP->in_link = 0u;
      } else if (tag_attr(is_frame ? "src" : "href", BS_TAB_URL_MAX)) {
        uint8_t prev_count = PD->link_count;
        if (is_frame || PP->cur_col > 2u) parser_newline(P_ARG);
        parser_record_href(P_ARG_C g_href_tmp);
        if (PD->link_count > prev_count) {
          uint8_t num = PD->link_count;
          PP->in_link = 1u;
          parser_emit_native(P_ARG_C '[');
          if (num >= 10u) {
            parser_emit_native(P_ARG_C '1');
            num = (uint8_t)(num - 10u);
          }
          parser_emit_native(P_ARG_C (char)('0' + num));
          parser_emit_str(P_ARG_C is_frame ? "] Frame: " : "] ");
          if (is_frame) {
            parser_emit_str(P_ARG_C
                (tag_attr("name", 20u) && g_href_tmp[0] != '\0') ? g_href_tmp : "View");
            PP->in_link = 0u;
            parser_newline(P_ARG);
          }
        }
      }
    }
    if (closing && (name[0] == 's' || name[0] == 'f' || name[0] == 'p' || name[0] == 'd')) {
      PP->has_style_fg = 0u;
    }
  }
  if (!closing && tag_attr("style", 32u)) {
    apply_inline_style(P_ARG_C g_href_tmp, 0u);
  }
#ifndef BREADSURF_80COL
  if (!closing) {
    hw_stage_record_id(PD->line_count);
  }
#endif
}

static BS_NOINLINE char decode_entity(const char *e) {
  char mapped;
  if (e[0] == '#') {
    uint16_t val = 0u;
    uint8_t is_hex = (uint8_t)(e[1] == 'x');
    uint8_t k = is_hex ? 2u : 1u;
    while (e[k] != '\0' && val < 256u) {
      char c = e[k++];
      uint8_t d;
      if (c >= '0' && c <= '9') {
        d = (uint8_t)(c - '0');
      } else if (is_hex && c >= 'a' && c <= 'f') {
        d = (uint8_t)(c - 'a' + 10u);
      } else {
        return ' ';
      }
      val = (uint16_t)((is_hex ? (val << 4) : ((val << 3) + (val << 1))) + d);
    }
    if (val >= 0x20u && val <= 0x7Eu) {
      return wire_to_native((uint8_t)val);
    }
    return ' ';
  }
  mapped = lookup_char_map(e, "amp&lt<gt>quot\"nbsp apos'");
  return (mapped != 0) ? mapped : ' ';
}

static BS_NOINLINE void parser_flush_raw_entity(P_PARAM) {
  uint8_t k;
  PP->in_entity = 0u;
  parser_emit_native(P_ARG_C '&');
  for (k = 0u; k < PP->ent_len; ++k) {
    parser_emit_native(P_ARG_C PP->ent_buf[k]);
  }
  PP->ent_len = 0u;
}

void bs_http_parser_init(bs_http_parser_t *p, bs_page_doc_t *doc,
                         const char *base_host, uint8_t base_https) {
  (void)p;
  (void)doc;
  memset(PP, 0, sizeof(*PP));
#ifdef BREADSURF_HOST_TEST
  PP->doc = doc;
#else
  PP->doc = &g_doc;
#endif
  bs_doc_clear(PD);
  strncpy(PP->base_host, base_host, sizeof(PP->base_host) - 1u);
  PP->base_https = base_https;
  PP->in_headers = 1u;
  PP->last_space = 1u;
}

BS_NOINLINE void bs_http_parser_feed(bs_http_parser_t *p, const uint8_t *ascii_data,
                                     uint16_t len) {
  uint16_t i;
  (void)p;
  for (i = 0u; i < len; ++i) {
    uint8_t raw = ascii_data[i];
    char ch;
#ifndef BREADSURF_HOST_TEST
    if ((i & 0x3Fu) == 0u) {
      bs_mouse_hw_service();
    }
#endif

    if (PP->in_headers) {
      if (raw == 0x0Du) {
        continue;
      }
      if (raw == 0x0Au) {
        if (PP->hdr_line_len == 0u) {
          PP->in_headers = 0u;
        } else {
          parser_process_header_line(P_ARG);
          PP->hdr_line_len = 0u;
        }
      } else if (raw >= 0x20u && raw <= 0x7Eu &&
                 PP->hdr_line_len + 1u < sizeof(PP->u.hdr_line)) {
        PP->u.hdr_line[PP->hdr_line_len++] = wire_to_native(raw);
      }
      continue;
    }

    if (PP->body_seen < 4u) {
      if (raw == '<') {
        PP->body_seen = 4u; /* HTML cannot be PSID; free union u for tag_buf */
      } else {
        if (PP->psid_len < sizeof(PP->u.psid_hdr)) {
          PP->u.psid_hdr[PP->psid_len++] = raw;
        }
        ++PP->body_seen;
        if (PP->body_seen == 4u &&
            (PP->u.psid_hdr[0] == 'P' || PP->u.psid_hdr[0] == 'R') &&
            PP->u.psid_hdr[1] == 'S' && PP->u.psid_hdr[2] == 'I' &&
            PP->u.psid_hdr[3] == 'D') {
          PP->is_psid = 1u;
          PD->has_audio = 1u;
          continue;
        }
      }
    }
    if (PP->is_psid) {
      if (PP->psid_len < sizeof(PP->u.psid_hdr)) {
        PP->u.psid_hdr[PP->psid_len++] = raw;
      }
      continue;
    }

    if (PP->in_comment) {
      if (raw == '-') {
        if (PP->in_comment < 3u) {
          ++PP->in_comment;
        }
      } else if (raw == '>' && PP->in_comment == 3u) {
        PP->in_comment = 0u;
      } else {
        PP->in_comment = 1u;
      }
      continue;
    }

    if (raw == 0x0Du || raw == 0x0Au || raw == 0x09u) {
      if (PP->in_entity) {
        parser_flush_raw_entity(P_ARG);
      }
      if (!PP->in_tag && !PP->in_title && PP->skip_depth == 0u) {
        if (raw == 0x0Au && PP->in_pre) {
          parser_newline(P_ARG);
        } else {
          parser_emit_native(P_ARG_C ' ');
        }
      }
      continue;
    }
    if (raw < 0x20u || raw > 0x7Eu) {
      continue;
    }
    ch = wire_to_native(raw);

    if (PP->in_tag) {
      if (ch == '>') {
        PP->in_tag = 0u;
        parser_process_tag(P_ARG);
      } else if (PP->tag_len + 1u < sizeof(PP->u.tag_buf)) {
        PP->u.tag_buf[PP->tag_len++] = ch;
        if (PP->tag_len == 3u && PP->u.tag_buf[0] == '!' &&
            PP->u.tag_buf[1] == '-' && PP->u.tag_buf[2] == '-') {
          PP->in_tag = 0u;
          PP->in_comment = 1u;
        }
      }
      continue;
    }

    if (ch == '<') {
      if (PP->in_entity) {
        parser_flush_raw_entity(P_ARG);
      }
      PP->in_tag = 1u;
      PP->tag_len = 0u;
      continue;
    }

    if (PP->in_title) {
      if (PP->title_len < BS_TAB_TITLE_MAX) {
        PD->title[PP->title_len++] = ch;
        PD->title[PP->title_len] = '\0';
      }
      continue;
    }

    if (PP->skip_depth > 0u) {
#ifndef BREADSURF_80COL
      if (
#ifdef BREADSURF_HOST_TEST
          g_hw_stage != NULL &&
#else
          g_hw_stage_on &&
#endif
          PP->hw_capture != 0u) {
        hw_stage_append(PP->hw_capture, ch);
      }
#endif
      continue;
    }

    if (PP->in_entity) {
      if (ch == ';') {
        uint8_t k;
        for (k = 0u; k < PP->ent_len && k < (uint8_t)(sizeof(PP->ent_buf) - 1u); ++k) {
          PP->ent_buf[k] = native_lower(PP->ent_buf[k]);
        }
        PP->ent_buf[k] = '\0';
        PP->in_entity = 0u;
        PP->ent_len = 0u;
        parser_emit_native(P_ARG_C decode_entity(PP->ent_buf));
        continue;
      } else if (PP->ent_len + 1u < sizeof(PP->ent_buf) &&
                 ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '#')) {
        PP->ent_buf[PP->ent_len++] = ch;
        continue;
      } else {
        parser_flush_raw_entity(P_ARG);
        /* Fall through so current ch (e.g. space after AT&T) is emitted. */
      }
    }

    if (ch == '&') {
      PP->in_entity = 1u;
      PP->ent_len = 0u;
      continue;
    }

    parser_emit_native(P_ARG_C ch);
  }
}

#if !defined(BREADSURF_80COL) || defined(BREADSURF_HOST_TEST)
static BS_NOINLINE void append_psid_field(bs_page_doc_t *doc, const char *label,
                                          const uint8_t *src, uint8_t color) {
  char *dst;
  uint8_t pos = 0u;
  uint8_t k = 0u;
  if (doc->line_count >= BS_PAGE_MAX_LINES) {
    return;
  }
  dst = doc->lines[doc->line_count];
  while (label[k] != '\0' && pos < BS_PAGE_COLS) {
    dst[pos++] = label[k++];
  }
  for (k = 0u; k < 32u && src[k] != 0u && pos < BS_PAGE_COLS; ++k) {
    uint8_t b = src[k];
    if (b >= 0x20u && b <= 0x7Eu) {
      dst[pos++] = wire_to_native(b);
    }
  }
  dst[pos] = '\0';
  doc->line_colors[doc->line_count++] = color;
}
#endif

void bs_http_parser_finish(bs_http_parser_t *p) {
  (void)p;
  if (PP->is_psid) {
    uint8_t was_https = PD->is_https;
    uint16_t was_status = PD->status_code;
    bs_doc_clear(PD);
    PD->is_https = was_https;
    PD->status_code = was_status ? was_status : 200u;
    PD->has_audio = 1u;
#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
    bs_doc_append_line(PD, "PSID/RSID Music ([U] toggle)",
                       BS_COL_YELLOW);
#else
    bs_doc_append_line(PD, "PSID/RSID Music Track (Safe Data)",
                       BS_COL_YELLOW);
    if (PP->psid_len >= 118u) {
      append_psid_field(PD, "Title:  ", PP->u.psid_hdr + 0x16u, BS_COL_WHITE);
      append_psid_field(PD, "Author: ", PP->u.psid_hdr + 0x36u, BS_COL_CYAN);
      append_psid_field(PD, "Rel:    ", PP->u.psid_hdr + 0x56u, BS_COL_GRAY3);
      bs_doc_append_line(PD, "Safe SID preview active ([U] toggle).",
                         BS_COL_LIGHTGREEN);
    } else {
      bs_doc_append_line(PD, "Truncated PSID header (<118 bytes).",
                         BS_COL_GRAY3);
    }
#endif
    PD->loaded = 1u;
    return;
  }
  if (PP->in_entity) {
    parser_flush_raw_entity(P_ARG);
  }
  parser_newline(P_ARG);
  if (PD->line_count == 0u) {
    uint16_t vcode = PD->status_code;
    if (vcode >= 100u && vcode < 1000u) {
      char *l0 = PD->lines[0];
      strcpy(l0, "HTTP ");
#ifndef BREADSURF_HOST_TEST
      bs_ui_append_u16(l0, BS_PAGE_COLS, vcode);
      strcpy(l0 + strlen(l0), " (No body)");
#else
      l0[5] = (char)('0' + (vcode / 100u));
      l0[6] = (char)('0' + ((vcode / 10u) % 10u));
      l0[7] = (char)('0' + (vcode % 10u));
      strcpy(l0 + 8, " (No body)");
#endif
      PD->line_colors[0] = BS_COL_YELLOW;
      PD->line_count = 1u;
    } else {
      bs_doc_append_line(PD, "Empty response from server", BS_COL_YELLOW);
    }
  }
  PD->loaded = 1u;
}

void bs_http_parser_flush_partial(bs_http_parser_t *p) {
  (void)p;
  if (PP->in_entity) {
    parser_flush_raw_entity(P_ARG);
  }
  if (PP->cur_col > 0u) {
    parser_newline(P_ARG);
  }
}

void bs_doc_mark_interrupted(bs_page_doc_t *doc, const char *url,
                             uint8_t is_80col) {
  const char *banner;
  uint8_t div_len;
  (void)doc;
  (void)is_80col;

#if defined(BREADSURF_HOST_TEST)
  banner = is_80col
      ? "[!] Load interrupted (partial page) - press [R] to reload"
      : "[!] Interrupted (partial) - [R] Reload";
  div_len = is_80col ? BS_PAGE_COLS : 38u;
#else
  banner = "[!] Interrupted (partial) - [R] Reload";
  div_len = BS_PAGE_COLS;
#endif
  if (div_len > BS_PAGE_COLS) {
    div_len = BS_PAGE_COLS;
  }

  D_PTR->interrupted = 1u;
  D_PTR->loaded = 1u;

  if (D_PTR->line_count > 0u) {
    uint8_t new_cnt = (uint8_t)(D_PTR->line_count + 2u);
    uint8_t src_cnt;
    uint8_t i;
    uint8_t out_links = 0u;
    bs_page_link_t *src = D_PTR->links;
    bs_page_link_t *dst = D_PTR->links;

    if (new_cnt > BS_PAGE_MAX_LINES) {
      new_cnt = BS_PAGE_MAX_LINES;
    }
    src_cnt = (uint8_t)(new_cnt - 2u);
    {
      char *ldst = D_PTR->lines[0];
      const char *lsrc;
      for (i = 0u; i <= src_cnt; ++i) {
        ldst += (BS_PAGE_COLS + 1u);
      }
      lsrc = ldst - (uint16_t)(2u * (BS_PAGE_COLS + 1u));
      for (i = src_cnt; i > 0u; --i) {
        memcpy(ldst, lsrc, BS_PAGE_COLS + 1u);
        D_PTR->line_colors[i + 1u] = D_PTR->line_colors[i - 1u];
        ldst -= (BS_PAGE_COLS + 1u);
        lsrc -= (BS_PAGE_COLS + 1u);
      }
    }
    D_PTR->line_count = new_cnt;
    strncpy(D_PTR->lines[0], banner, BS_PAGE_COLS);
    D_PTR->lines[0][BS_PAGE_COLS] = '\0';
    D_PTR->line_colors[0] = BS_COL_YELLOW;

    for (i = 0u; i < D_PTR->link_count; ++i, ++src) {
      uint16_t nl = (uint16_t)src->line + 2u;
      if (nl < BS_PAGE_MAX_LINES) {
        if (dst != src) {
          *dst = *src;
        }
        dst->line = (uint8_t)nl;
        ++dst;
        ++out_links;
      }
    }
    D_PTR->link_count = out_links;
  } else {
    bs_doc_append_line(D_PTR, "[!] Page Load Interrupted", BS_COL_YELLOW);
    D_PTR->line_count = 2u;
    bs_doc_append_line(D_PTR, "Stopped. [R] Reload [L] URL", BS_COL_WHITE);
    if (url != NULL && url[0] != '\0') {
      bs_doc_append_line(D_PTR, url, BS_COL_CYAN);
    }
  }
  memset(D_PTR->lines[1], '-', div_len);
  D_PTR->lines[1][div_len] = '\0';
  D_PTR->line_colors[1] = BS_COL_GRAY3;
}

#if !defined(BREADSURF_NO_TELNET) || defined(BREADSURF_HOST_TEST)
void bs_telnet_filter_init(bs_telnet_filter_t *f, uint8_t petscii_mode) {
  memset(f, 0, sizeof(*f));
  f->petscii_mode = petscii_mode;
}

uint16_t bs_telnet_filter_rx(bs_telnet_filter_t *f, const uint8_t *in_bytes,
                             uint16_t in_len, uint8_t *out_text,
                             uint16_t out_max, uint8_t *out_reply,
                             uint16_t reply_max, uint16_t *reply_len) {
  uint16_t i;
  uint16_t tlen = 0u;
  uint16_t rlen = 0u;

  for (i = 0u; i < in_len; ++i) {
    uint8_t b = in_bytes[i];

    /* 1. RFC 854 IAC state machine (always reply WONT/DONT, discard SB..SE). */
    if (f->iac_state == 1u) {
      if (b == 0xFFu) {
        f->iac_state = 0u; /* escaped 0xFF */
      } else if (b == 0xFBu || b == 0xFCu || b == 0xFDu || b == 0xFEu) {
        f->iac_cmd = b;
        f->iac_state = 2u;
      } else if (b == 0xFAu) { /* SB */
        f->iac_state = 3u;
      } else {
        f->iac_state = 0u;
      }
      continue;
    }
    if (f->iac_state == 2u) {
      if (out_reply != NULL && (uint16_t)(rlen + 3u) <= reply_max) {
        if (f->iac_cmd == 0xFDu) { /* DO -> WONT */
          out_reply[rlen++] = 0xFFu;
          out_reply[rlen++] = 0xFCu;
          out_reply[rlen++] = b;
        } else if (f->iac_cmd == 0xFBu) { /* WILL -> DONT */
          out_reply[rlen++] = 0xFFu;
          out_reply[rlen++] = 0xFEu;
          out_reply[rlen++] = b;
        }
      }
      f->iac_state = 0u;
      continue;
    }
    if (f->iac_state == 3u) {
      if (b == 0xFFu) {
        f->iac_state = 4u;
      }
      continue;
    }
    if (f->iac_state == 4u) {
      f->iac_state = (b == 0xF0u) ? 0u : 3u; /* SE ends subnegotiation */
      continue;
    }
    if (b == 0xFFu) {
      f->iac_state = 1u;
      continue;
    }

    /* 2. BTM-002 Security: strip ENQ (0x05) and ANSI CSI probes (ESC [ ...). */
    if (b == 0x05u) {
      continue;
    }
    if (f->esc_state == 1u) {
      f->esc_state = (b == '[') ? 2u : 0u;
      continue;
    }
    if (f->esc_state == 2u) {
      if (b >= 0x40u && b <= 0x7Eu) {
        f->esc_state = 0u; /* final CSI byte */
      }
      continue;
    }
    if (b == 0x1Bu) {
      f->esc_state = 1u;
      continue;
    }

    /* 3. Never allow remote BBS to switch C64 character set case mode. */
    if (bs_is_case_switch_char(b)) {
      continue;
    }

    if (tlen < out_max) {
      if (b == 0x0Du || b == 0x0Au) {
        out_text[tlen++] = b;
      } else if (f->petscii_mode) {
        if (b >= 0x20u && (b <= 0x7Fu || b >= 0xA0u)) {
#ifdef __CC65__
          out_text[tlen++] = b;
#else
          uint8_t mapped = bs_petscii_to_ascii(b);
          if (mapped >= 0x20u && mapped <= 0x7Eu) {
            out_text[tlen++] = mapped;
          }
#endif
        }
      } else if (b >= 0x20u && b <= 0x7Eu) {
        out_text[tlen++] = (uint8_t)wire_to_native(b);
      }
    }
  }

  if (reply_len != NULL) {
    *reply_len = rlen;
  }
  return tlen;
}
#endif

#ifndef BREADSURF_HOST_TEST

#ifndef BREADSURF_HOST_TEST
extern bs_url_t g_shared_url;
#define g_fetch_url g_shared_url
#else
static bs_url_t g_fetch_url;
#endif
#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
/* Unused Bank 3 tail RAM ($CE80-$CFFF = 384 B, above $CE00-$CE7F trampoline). */
extern uint8_t g_http_buf[192];
extern char g_ascii_path[BS_TAB_URL_MAX];
extern char g_ascii_host[64];
extern char g_fetch_err[32];
#define BS_ASCII_HOST_SZ 64u
#define BS_ASCII_PATH_SZ BS_TAB_URL_MAX
#define BS_HTTP_BUF_SZ   192u
#define BS_FETCH_ERR_SZ  32u
#else
static char g_ascii_host[64];
static char g_ascii_path[BS_TAB_URL_MAX];
static uint8_t g_http_buf[256];
static char g_fetch_err[32];
#define BS_ASCII_HOST_SZ sizeof(g_ascii_host)
#define BS_ASCII_PATH_SZ sizeof(g_ascii_path)
#define BS_HTTP_BUF_SZ   sizeof(g_http_buf)
#define BS_FETCH_ERR_SZ  sizeof(g_fetch_err)
#endif

const char *bs_fetch_err(void) {
  return g_fetch_err;
}

#ifdef BREADSURF_VDC
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_ui.h"
#include "breadsurf/c64_vdc.h"
#endif

static uint8_t fetch_fail(const char *msg) {
  copy_str_bounded(g_fetch_err, msg, (uint8_t)(BS_FETCH_ERR_SZ - 1u));
  return 0u;
}

#ifdef BREADSURF_80COL
static uint8_t g_img_in_hdr;
static uint8_t g_img_p0;
static uint8_t g_img_p1;
static uint8_t g_img_req_koala;
static uint8_t g_img_lf;
static uint8_t g_img_kind;
static uint8_t g_img_stage; /* 0=skip2, 1=bmp, 2=scr, 3=col, 4=bg, 5=done */
static uint8_t *g_img_ptr;
static uint16_t g_img_rem;
static uint8_t g_img_bg;

static const uint16_t kImgBase[3] = {0xE000u, 0xC800u, 0xD800u};
static const uint16_t kImgSize[3] = {8000u, 1000u, 1000u};

static BS_NOINLINE uint8_t stream_img_chunk(const uint8_t *buf, uint16_t n) {
  uint16_t i;
  for (i = 0u; i < n; ++i) {
    uint8_t b = buf[i];
    if (g_img_in_hdr) {
      if (g_img_p0 == '4' && g_img_p1 == '-') {
        uint8_t c = (uint8_t)(b | 0x20u);
        if (c == 'k') g_img_kind = 1u;
        else if (c == 'h') g_img_kind = 2u;
      }
      g_img_p0 = g_img_p1;
      g_img_p1 = b;
      if (b == 0x0Au) {
        if (++g_img_lf >= 2u) {
          g_img_in_hdr = 0u;
          if (!g_img_kind) return 0u;
          g_img_stage = (g_img_kind == 1u) ? 0u : 1u;
          g_img_ptr = (uint8_t *)kImgBase[0];
          g_img_rem = (g_img_kind == 1u) ? 2u : kImgSize[0];
        }
      } else if (b != 0x0Du) {
        g_img_lf = 0u;
      }
      continue;
    }
    if (g_img_stage == 4u) {
      g_img_bg = (uint8_t)(b & 0x0Fu);
      g_img_stage = 5u;
      continue;
    }
    if (g_img_stage >= 5u) {
      continue;
    }
    if (g_img_stage != 0u) {
      *g_img_ptr++ = (g_img_stage == 3u) ? (uint8_t)(b & 0x0Fu) : b;
    }
    if (--g_img_rem == 0u) {
      if (g_img_stage == 2u && g_img_kind != 1u) {
        g_img_stage = 5u;
      } else {
        ++g_img_stage;
        if (g_img_stage <= 3u) {
          g_img_ptr = (uint8_t *)kImgBase[g_img_stage - 1u];
          g_img_rem = kImgSize[g_img_stage - 1u];
        }
      }
    }
  }
  return 1u;
}
#endif

#ifdef BREADSURF_VDC
static uint8_t g_vdc_img_in_hdr;
static uint8_t g_vdc_img_lf;
static uint8_t g_vdc_img_req_interlace;
static uint8_t g_vdc_img_hdr_buf[6];
static uint8_t g_vdc_img_hdr_pos;
static uint8_t g_vdc_img_stage; /* 0=hdr6, 1=bmp, 2=attr, 3=done */
static uint8_t g_vdc_img_flags;
static uint8_t g_vdc_img_bg;
static uint16_t g_vdc_img_rem;

static BS_NOINLINE uint8_t stream_vdc_img_chunk(const uint8_t *buf, uint16_t n) {
  uint16_t i;
  for (i = 0u; i < n; ++i) {
    uint8_t b = buf[i];
    if (g_vdc_img_in_hdr) {
      if (b == 0x0Au) {
        if (++g_vdc_img_lf >= 2u) {
          g_vdc_img_in_hdr = 0u;
          g_vdc_img_hdr_pos = 0u;
          g_vdc_img_stage = 0u;
        }
      } else if (b != 0x0Du) {
        g_vdc_img_lf = 0u;
      }
      continue;
    }
    if (g_vdc_img_stage == 0u) {
      g_vdc_img_hdr_buf[g_vdc_img_hdr_pos++] = b;
      if (g_vdc_img_hdr_pos == 6u) {
        if (!bs_vdc_image_validate_header(g_vdc_img_hdr_buf, 6u,
                                          &g_vdc_img_flags, &g_vdc_img_bg)) {
          return 0u;
        }
        g_vdc_img_stage = 1u;
        g_vdc_img_rem = (g_vdc_img_flags & 0x02u) ? 32000u : 16000u;
        bs_vdc_set_update_addr(0x0000u);
      }
      continue;
    }
    if (g_vdc_img_stage >= 3u) {
      break;
    }
    if (g_vdc_img_stage == 1u || bs_ui_vdc_vram_kb() == BS_VDC_VRAM_64K) {
      while ((*(volatile uint8_t *)0xD600u & 0x80u) == 0u) {
      }
      *(volatile uint8_t *)0xD601u = b;
    }
    if (--g_vdc_img_rem == 0u) {
      if (g_vdc_img_stage == 1u) {
        g_vdc_img_stage = 2u;
        g_vdc_img_rem = (g_vdc_img_flags & 0x02u) ? 4000u : 2000u;
        if (bs_ui_vdc_vram_kb() == BS_VDC_VRAM_64K) {
          bs_vdc_set_update_addr((g_vdc_img_flags & 0x02u) ? 0x8000u : 0x4000u);
        }
      } else {
        g_vdc_img_stage = 3u;
      }
    }
  }
  return 1u;
}
#endif

extern bs_fetch_t g_fetch;
#define PF (&g_fetch)

static bs_fetch_state_t fetch_err_state(const char *msg) {
  (void)fetch_fail(msg);
  PF->state = BS_FETCH_ERROR;
  return BS_FETCH_ERROR;
}

static bs_fetch_state_t finish_http_rx(void) {
  bs_tcp_close();
#ifdef BREADSURF_80COL
  if (PF->flags & BS_FETCH_F_IMAGE) {
    if (g_img_stage == 5u) {
      PF->img_is_koala = (g_img_kind == 1u) ? 1u : 0u;
      PF->img_bg = g_img_bg;
      PF->state = BS_FETCH_DONE;
      return BS_FETCH_DONE;
    }
    return fetch_err_state("Bad img len");
  }
#endif
#ifdef BREADSURF_VDC
  if (PF->flags & BS_FETCH_F_IMAGE) {
    if (g_vdc_img_stage == 3u) {
      PF->img_is_koala = (uint8_t)((g_vdc_img_flags & 0x02u) != 0u);
      PF->img_bg = g_vdc_img_bg;
      PF->state = BS_FETCH_DONE;
      return BS_FETCH_DONE;
    }
    return fetch_err_state("Bad VDC img");
  }
#endif
  bs_http_parser_finish(&g_fetch_parser);
  PF->state = BS_FETCH_DONE;
  return BS_FETCH_DONE;
}

uint8_t bs_fetch_start(bs_fetch_t *f, uint8_t tab_index, const char *url,
                       uint8_t flags) {
  const bs_net_cfg_t *ncfg;
#ifndef BREADSURF_NO_TELNET
  uint8_t is_telnet = (uint8_t)((flags & BS_FETCH_F_TELNET) != 0u);
#else
  const uint8_t is_telnet = 0u;
#endif
  (void)f;

  memset(PF, 0, sizeof(*PF));
  PF->tab_index = tab_index;
  PF->flags = flags;

  if (bs_net_nic_type() == BS_NIC_NONE) {
    return fetch_fail("No NIC");
  }
  if (!bs_url_parse(url, &g_fetch_url)) {
    return fetch_fail("Invalid URL");
  }
  bs_str_to_ascii(g_fetch_url.host, g_ascii_host, BS_ASCII_HOST_SZ);
  bs_str_to_ascii(g_fetch_url.path, g_ascii_path, BS_ASCII_PATH_SZ);

#ifdef BREADSURF_80COL
  g_img_req_koala = (uint8_t)((flags & BS_FETCH_F_KOALA) != 0u);
#endif
#ifdef BREADSURF_VDC
  g_vdc_img_req_interlace = (uint8_t)((flags & BS_FETCH_F_KOALA) != 0u);
#endif

  ncfg = bs_net_config_ptr();
  PF->use_proxy = (uint8_t)(!is_telnet && ncfg->proxy_port != 0u &&
                            (ncfg->proxy_ip[0] | ncfg->proxy_ip[1] |
                             ncfg->proxy_ip[2] | ncfg->proxy_ip[3]) != 0u);
  if (PF->use_proxy) {
    memcpy(PF->target_ip, ncfg->proxy_ip, 4u);
    PF->target_port = ncfg->proxy_port;
    bs_ui_status_banner("2/4 TCP...");
    bs_tcp_connect_start(PF->target_ip, PF->target_port);
    PF->state = BS_FETCH_TCP;
    return 1u;
  }

  PF->target_port = g_fetch_url.wire_port;
  bs_ui_status_banner("1/4 DNS...");
  bs_net_resolve_start(g_ascii_host);
  PF->state = is_telnet ? BS_FETCH_TELNET_DNS : BS_FETCH_DNS;
  return 1u;
}

bs_fetch_state_t bs_fetch_step(bs_fetch_t *f, bs_page_doc_t *doc) {
  bs_net_status_t ns;
#ifndef BREADSURF_NO_TELNET
  uint8_t is_telnet = (uint8_t)((PF->flags & BS_FETCH_F_TELNET) != 0u);
#else
  const uint8_t is_telnet = 0u;
#endif
  (void)f;
  (void)doc;

  if (PF->state == BS_FETCH_DNS
#ifndef BREADSURF_NO_TELNET
      || PF->state == BS_FETCH_TELNET_DNS
#endif
  ) {
    ns = bs_net_resolve_poll(PF->target_ip);
    if (ns == BS_NET_PENDING) {
      return PF->state;
    }
    if (ns == BS_NET_FAIL) {
      return fetch_err_state("DNS failed");
    }
    bs_ui_status_banner("2/4 TCP...");
    bs_tcp_connect_start(PF->target_ip, PF->target_port);
    PF->state = is_telnet ? BS_FETCH_TELNET_TCP : BS_FETCH_TCP;
    return PF->state;
  }

  if (PF->state == BS_FETCH_TCP
#ifndef BREADSURF_NO_TELNET
      || PF->state == BS_FETCH_TELNET_TCP
#endif
  ) {
    uint16_t req_len;
    ns = bs_tcp_connect_poll();
    if (ns == BS_NET_PENDING) {
      return PF->state;
    }
    if (ns == BS_NET_FAIL) {
      return fetch_err_state("TCP failed");
    }
#ifndef BREADSURF_NO_TELNET
    if (is_telnet) {
      PF->state = BS_FETCH_DONE;
      return BS_FETCH_DONE;
    }
#endif
    {
      /* g_fetch_parser is idle until bs_http_parser_init runs after send. */
      char *cookie_hdr = g_fetch_parser.u.tag_buf;
      const char *ck_ptr = NULL;
      if (!(PF->flags & BS_FETCH_F_IMAGE) &&
          bs_cookie_build_header(g_ascii_host,
                                 (g_fetch_url.scheme == BS_SCHEME_HTTPS) ? 1u : 0u,
                                 cookie_hdr, 64u) > 0u) {
        ck_ptr = cookie_hdr;
      }
      req_len = bs_http_build_proxy_request(g_ascii_host, g_ascii_path,
                                            PF->use_proxy, ck_ptr, g_http_buf,
                                            BS_HTTP_BUF_SZ);
    }
#ifdef BREADSURF_80COL
    if ((PF->flags & BS_FETCH_F_IMAGE) && req_len >= 22u &&
        (uint16_t)(req_len + 28u) < BS_HTTP_BUF_SZ) {
      g_req_pos = (uint16_t)(req_len - 2u);
      append_req_str(g_img_req_koala ? "Accept: image/x-c64-koala\r\n\r\n"
                                     : "Accept: image/x-c64-hires\r\n\r\n");
      req_len = g_req_pos;
    }
    g_img_in_hdr = 1u;
    g_img_p0 = 0u;
    g_img_p1 = 0u;
    g_img_lf = 0u;
    g_img_kind = 0u;
    g_img_stage = 0u;
    g_img_rem = 0u;
    g_img_bg = 0u;
#endif
#ifdef BREADSURF_VDC
    if ((PF->flags & BS_FETCH_F_IMAGE) && req_len >= 22u &&
        (uint16_t)(req_len + 38u) < BS_HTTP_BUF_SZ) {
      g_req_pos = (uint16_t)(req_len - 2u);
      append_req_str(g_vdc_img_req_interlace
                         ? "Accept: image/x-c128-vdc-interlace\r\n\r\n"
                         : "Accept: image/x-c128-vdc\r\n\r\n");
      req_len = g_req_pos;
    }
    g_vdc_img_in_hdr = 1u;
    g_vdc_img_lf = 0u;
    g_vdc_img_hdr_pos = 0u;
    g_vdc_img_stage = 0u;
    g_vdc_img_flags = 0u;
    g_vdc_img_bg = 0u;
#endif
    if (req_len == 0u || !bs_tcp_send(g_http_buf, req_len)) {
      bs_tcp_close();
      return fetch_err_state("Send failed");
    }
    bs_ui_status_banner("4/4 Loading...");
    if (!(PF->flags & BS_FETCH_F_IMAGE)) {
      bs_http_parser_init(&g_fetch_parser, &g_doc, g_fetch_url.host,
                          (g_fetch_url.scheme == BS_SCHEME_HTTPS) ? 1u : 0u);
    }
    PF->idle_ticks = 0u;
    PF->last_j = *(volatile uint8_t *)0x00A2u;
    PF->state = BS_FETCH_HTTP_RX;
    return PF->state;
  }

  if (PF->state == BS_FETCH_HTTP_RX) {
    const uint8_t *rx_ptr = NULL;
    int16_t n = bs_tcp_poll_rx(&rx_ptr);
    if (n > 0) {
      PF->idle_ticks = 0u;
      PF->last_j = *(volatile uint8_t *)0x00A2u;
#ifdef BREADSURF_80COL
      if (PF->flags & BS_FETCH_F_IMAGE) {
        if (!stream_img_chunk(rx_ptr, (uint16_t)n)) {
          bs_tcp_close();
          return fetch_err_state("Not C64 img");
        }
        return PF->state;
      }
#endif
#ifdef BREADSURF_VDC
      if (PF->flags & BS_FETCH_F_IMAGE) {
        if (!stream_vdc_img_chunk(rx_ptr, (uint16_t)n)) {
          bs_tcp_close();
          return fetch_err_state("Not VDC img");
        }
        return PF->state;
      }
#endif
      bs_http_parser_feed(&g_fetch_parser, rx_ptr, (uint16_t)n);
    } else if (n < 0) {
      return finish_http_rx();
    } else {
      uint8_t cur_j = *(volatile uint8_t *)0x00A2u;
      if ((uint8_t)(cur_j - PF->last_j) >= 2u) {
        PF->last_j = cur_j;
        if (++PF->idle_ticks >= 225u) {
          return finish_http_rx();
        }
      }
    }
  }
  return PF->state;
}

void bs_fetch_cancel(bs_fetch_t *f, bs_page_doc_t *doc, const char *url) {
  uint8_t was_rx = (uint8_t)(PF->state == BS_FETCH_HTTP_RX &&
                             !(PF->flags & BS_FETCH_F_IMAGE));
  (void)f;
  (void)doc;
  bs_net_op_abort();
  if (was_rx) {
    bs_http_parser_flush_partial(&g_fetch_parser);
  } else {
    bs_doc_clear(&g_doc);
  }
#ifdef BREADSURF_80COL
  bs_doc_mark_interrupted(&g_doc, url, 1u);
#else
  bs_doc_mark_interrupted(&g_doc, url, 0u);
#endif
  PF->state = BS_FETCH_INTERRUPTED;
}

#endif /* BREADSURF_HOST_TEST */
