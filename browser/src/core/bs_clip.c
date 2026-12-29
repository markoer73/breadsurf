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

#include "breadsurf/bs_clip.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/url.h"

#include <string.h>

#if defined(__clang__) || defined(__GNUC__)
#define BS_CLIP_NOINLINE __attribute__((noinline))
#else
#define BS_CLIP_NOINLINE
#endif

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
extern char g_clip_buf[BS_CLIP_MAX];
#else
static char g_clip_buf[BS_CLIP_MAX];
#endif
static uint8_t g_clip_len = 0u;

#ifndef BREADSURF_HOST_TEST
#ifndef BREADSURF_80COL
char g_addr_buf[BS_TAB_URL_MAX];
#endif
bs_edit_t g_ed;
extern bs_url_t g_shared_url;
#define BS_CLIP_URL_TMP g_shared_url
#else
static bs_url_t g_clip_url_tmp;
#define BS_CLIP_URL_TMP g_clip_url_tmp
#endif

bs_page_sel_t g_page_sel;
static uint8_t g_sel_l0, g_sel_c0, g_sel_l1, g_sel_c1;

static BS_CLIP_NOINLINE void norm_coords(uint8_t sl, uint8_t sc,
                                         uint8_t el, uint8_t ec) {
  if (el < sl || (el == sl && ec < sc)) {
    g_sel_l0 = el; g_sel_c0 = ec; g_sel_l1 = sl; g_sel_c1 = sc;
  } else {
    g_sel_l0 = sl; g_sel_c0 = sc; g_sel_l1 = el; g_sel_c1 = ec;
  }
}

void bs_clip_clear(void) {
  g_clip_len = 0u;
  g_clip_buf[0] = '\0';
}

uint8_t bs_clip_len(void) { return g_clip_len; }

const char *bs_clip_get(void) { return g_clip_buf; }

BS_CLIP_NOINLINE uint8_t bs_clip_set(const char *src, uint8_t len) {
  uint8_t i = 0u;
  uint8_t out = 0u;
  if (src != NULL) {
    while (i < len && out + 1u < BS_CLIP_MAX) {
      uint8_t b = (uint8_t)src[i++];
      if (b == 0u) break;
      if (b >= 0x20u && b <= 0x7Eu) {
        g_clip_buf[out++] = (char)b;
      }
    }
  }
  g_clip_buf[out] = '\0';
  g_clip_len = out;
  return out;
}

#ifdef BREADSURF_HOST_TEST
BS_CLIP_NOINLINE uint8_t bs_clip_copy_doc_span(const bs_page_doc_t *doc,
                                               uint16_t start_line,
                                               uint8_t start_col,
                                               uint16_t end_line,
                                               uint8_t end_col) {
  if (doc == NULL || doc->line_count == 0u) {
    bs_clip_clear();
    return 0u;
  }
  norm_coords((uint8_t)start_line, start_col, (uint8_t)end_line, end_col);
#else
static BS_CLIP_NOINLINE uint8_t clip_copy_norm_doc(void) {
  extern bs_page_doc_t g_doc;
  const bs_page_doc_t *doc = &g_doc;
  if (doc->line_count == 0u) {
    bs_clip_clear();
    return 0u;
  }
#endif
  {
    const char *row;
    uint8_t line;
    uint8_t out = 0u;

    bs_clip_clear();
    if (g_sel_l0 >= (uint8_t)doc->line_count) {
      return 0u;
    }
    if (g_sel_l1 >= (uint8_t)doc->line_count) {
      g_sel_l1 = (uint8_t)(doc->line_count - 1u);
    }

    row = doc->lines[0];
    for (line = 0u; line <= g_sel_l1 && out < (BS_CLIP_MAX - 1u);
         ++line, row += (BS_PAGE_COLS + 1u)) {
      const char *s;
      uint8_t vis = 0u;
      uint8_t lo_col, hi_col, line_start;
      if (line < g_sel_l0) {
        continue;
      }
      lo_col = (line == g_sel_l0) ? g_sel_c0 : 0u;
      hi_col = (line == g_sel_l1) ? g_sel_c1 : 255u;
      if (line > g_sel_l0 && out > 0u && g_clip_buf[out - 1u] != ' ') {
        g_clip_buf[out++] = ' ';
      }
      line_start = out;
      s = row;
      while (*s != '\0' && out < (BS_CLIP_MAX - 1u)) {
        uint8_t b = (uint8_t)*s++;
        if (b < 0x20u) continue;
        if (vis >= lo_col && vis <= hi_col && b <= 0x7Eu) {
          g_clip_buf[out++] = (char)b;
        }
        if (vis < 255u) ++vis;
        if (vis > hi_col) break;
      }
      while (out > line_start && g_clip_buf[out - 1u] == ' ') --out;
    }
    while (out > 0u && g_clip_buf[out - 1u] == ' ') --out;
    g_clip_buf[out] = '\0';
    g_clip_len = out;
    return out;
  }
}

#ifdef BREADSURF_HOST_TEST
#define ED_DECL        bs_edit_t *ed
#define ED_DECL_C      bs_edit_t *ed,
#define ED_CDECL       const bs_edit_t *ed
#define ED_CDECL_C     const bs_edit_t *ed,
#define ED_ARG         ed
#define ED_ARG_C       ed,
#define ED_F(field)    (ed->field)
#define ED_BUF         (ed->buf)
#define ED_CAP         (ed->cap)
#else
#define ED_DECL        void
#define ED_DECL_C
#define ED_CDECL       void
#define ED_CDECL_C
#define ED_ARG
#define ED_ARG_C
#define ED_F(field)    (g_ed.field)
#define ED_BUF         (g_addr_buf)
#define ED_CAP         ((uint8_t)BS_TAB_URL_MAX)
#endif

static BS_CLIP_NOINLINE void edit_sel_range_impl(ED_CDECL_C uint8_t *lo,
                                                 uint8_t *hi) {
  uint8_t a = ED_F(anchor);
  uint8_t c = ED_F(cursor);
  if (a <= c) { *lo = a; *hi = c; } else { *lo = c; *hi = a; }
}

static BS_CLIP_NOINLINE uint8_t edit_delete_sel_impl(ED_DECL) {
  uint8_t lo, hi, gap, nlen, i;
  char *b;
  if (ED_F(anchor) == ED_F(cursor)) return 0u;
  edit_sel_range_impl(ED_ARG_C &lo, &hi);
  b = ED_BUF;
  gap = (uint8_t)(hi - lo);
  nlen = (uint8_t)(ED_F(len) - gap);
  for (i = lo; i < nlen; ++i) {
    b[i] = b[i + gap];
  }
  b[nlen] = '\0';
  ED_F(len) = nlen;
  ED_F(cursor) = lo;
  ED_F(anchor) = lo;
  return 1u;
}

static BS_CLIP_NOINLINE uint8_t edit_insert_text_impl(ED_DECL_C const char *src,
                                                      uint8_t src_len) {
  uint8_t changed = edit_delete_sel_impl(ED_ARG);
  uint8_t i;
  char *b = ED_BUF;
  uint8_t len = ED_F(len);
  uint8_t cur = ED_F(cursor);
  uint8_t lim = (ED_CAP > 0u) ? (uint8_t)(ED_CAP - 1u) : 0u;
  if (src == NULL) return changed;
  for (i = 0u; i < src_len && len < lim; ++i) {
    uint8_t ch = (uint8_t)src[i];
    uint8_t j;
    if (ch == 0u) break;
    if (ch < 0x20u || ch > 0x7Eu) continue;
    for (j = len; j > cur; --j) {
      b[j] = b[j - 1u];
    }
    b[cur++] = (char)ch;
    ++len;
    changed = 1u;
  }
  if (changed) {
    b[len] = '\0';
    ED_F(len) = len;
    ED_F(cursor) = cur;
    ED_F(anchor) = cur;
  }
  return changed;
}

static BS_CLIP_NOINLINE uint8_t edit_handle_key_impl(ED_DECL_C uint8_t raw_key) {
  uint8_t lo, hi;
  if (raw_key == BS_KEY_CBM_A) {
    ED_F(anchor) = 0u;
    ED_F(cursor) = ED_F(len);
    ED_F(dragging) = 0u;
    return 1u;
  }
  if (raw_key == BS_KEY_CBM_C || raw_key == BS_KEY_CBM_X) {
    if (ED_F(anchor) == ED_F(cursor)) {
      lo = 0u;
      hi = ED_F(len);
    } else {
      edit_sel_range_impl(ED_ARG_C &lo, &hi);
    }
    (void)bs_clip_set(ED_BUF + lo, (uint8_t)(hi - lo));
    if (raw_key == BS_KEY_CBM_X) {
      ED_F(anchor) = lo;
      ED_F(cursor) = hi;
      return edit_delete_sel_impl(ED_ARG);
    }
    return 0u;
  }
  if (raw_key == BS_KEY_CBM_V) {
    return edit_insert_text_impl(ED_ARG_C g_clip_buf, g_clip_len);
  }
  if (raw_key == BS_KEY_DEL) {
    if (ED_F(anchor) == ED_F(cursor)) {
      if (ED_F(cursor) == 0u) return 0u;
      ED_F(anchor) = (uint8_t)(ED_F(cursor) - 1u);
    }
    return edit_delete_sel_impl(ED_ARG);
  }
  if (raw_key == BS_KEY_CLR || raw_key == BS_KEY_HOME) {
    ED_F(anchor) = 0u;
    ED_F(cursor) = ED_F(len);
    (void)edit_delete_sel_impl(ED_ARG);
    return 1u;
  }
  if (raw_key == BS_KEY_CURS_LEFT || raw_key == BS_KEY_CURS_RIGHT) {
    uint8_t right = (uint8_t)(raw_key == BS_KEY_CURS_RIGHT);
    if (ED_F(anchor) != ED_F(cursor)) {
      edit_sel_range_impl(ED_ARG_C &lo, &hi);
      ED_F(cursor) = right ? hi : lo;
    } else if (right) {
      if (ED_F(cursor) >= ED_F(len)) return 0u;
      ++ED_F(cursor);
    } else {
      if (ED_F(cursor) == 0u) return 0u;
      --ED_F(cursor);
    }
    ED_F(anchor) = ED_F(cursor);
    return 1u;
  }
  {
    char ak = (char)bs_petscii_to_ascii(raw_key);
    return ((uint8_t)ak >= 0x20u && (uint8_t)ak <= 0x7Eu)
               ? edit_insert_text_impl(ED_ARG_C &ak, 1u)
               : 0u;
  }
}

#ifdef BREADSURF_HOST_TEST
void bs_edit_init(bs_edit_t *ed, char *buf, uint8_t cap) {
  uint8_t l = 0u;
  ed->buf = buf;
  ed->cap = cap;
  while (buf != NULL && l + 1u < cap && buf[l] != '\0') {
    ++l;
  }
  if (buf != NULL && cap > 0u) {
    buf[l] = '\0';
  }
  ed->len = l;
  ed->cursor = l;
  ed->anchor = l;
  ed->dragging = 0u;
}
uint8_t bs_edit_has_sel(const bs_edit_t *ed) {
  return (uint8_t)(ed->anchor != ed->cursor);
}
void bs_edit_sel_range(const bs_edit_t *ed, uint8_t *lo, uint8_t *hi) {
  edit_sel_range_impl(ed, lo, hi);
}
void bs_edit_select_all(bs_edit_t *ed) {
  ed->anchor = 0u; ed->cursor = ed->len; ed->dragging = 0u;
}
void bs_edit_mouse_down(bs_edit_t *ed, uint8_t pos) {
  if (pos > ed->len) pos = ed->len;
  ed->anchor = pos; ed->cursor = pos; ed->dragging = 1u;
}
void bs_edit_mouse_drag(bs_edit_t *ed, uint8_t pos) {
  if (!ed->dragging) return;
  if (pos > ed->len) pos = ed->len;
  ed->cursor = pos;
}
void bs_edit_mouse_up(bs_edit_t *ed) { ed->dragging = 0u; }
uint8_t bs_edit_delete_sel(bs_edit_t *ed) { return edit_delete_sel_impl(ed); }
uint8_t bs_edit_insert_text(bs_edit_t *ed, const char *src, uint8_t src_len) {
  return edit_insert_text_impl(ed, src, src_len);
}
uint8_t bs_edit_handle_key(bs_edit_t *ed, uint8_t raw_key) {
  return edit_handle_key_impl(ed, raw_key);
}

void bs_page_sel_clear(bs_page_sel_t *ps) { ps->active = 0u; ps->dragging = 0u; }
void bs_page_sel_begin(bs_page_sel_t *ps, uint16_t line, uint8_t col) {
  ps->start_line = (uint8_t)line; ps->start_col = col;
  ps->end_line = (uint8_t)line; ps->end_col = col;
  ps->dragging = 1u; ps->active = 0u;
}
void bs_page_sel_update(bs_page_sel_t *ps, uint16_t line, uint8_t col) {
  if (!ps->dragging) return;
  ps->end_line = (uint8_t)line; ps->end_col = col;
  ps->active = (uint8_t)(ps->end_line != ps->start_line || col != ps->start_col);
  norm_coords(ps->start_line, ps->start_col, ps->end_line, ps->end_col);
}
uint8_t bs_page_sel_finish(bs_page_sel_t *ps) {
  ps->dragging = 0u;
  ps->active = (uint8_t)(ps->end_line != ps->start_line || ps->end_col != ps->start_col);
  if (ps->active) norm_coords(ps->start_line, ps->start_col, ps->end_line, ps->end_col);
  return ps->active;
}
uint8_t bs_page_sel_cell_selected(const bs_page_sel_t *ps, uint16_t line, uint8_t col) {
  uint8_t l;
  if (!ps->active) return 0u;
  norm_coords(ps->start_line, ps->start_col, ps->end_line, ps->end_col);
  l = (uint8_t)line;
  if (l < g_sel_l0 || l > g_sel_l1) return 0u;
  if (l == g_sel_l0 && col < g_sel_c0) return 0u;
  if (l == g_sel_l1 && col > g_sel_c1) return 0u;
  return 1u;
}
uint8_t bs_page_sel_copy(const bs_page_sel_t *ps, const bs_page_doc_t *doc) {
  return ps->active ? bs_clip_copy_doc_span(doc, ps->start_line, ps->start_col,
                                            ps->end_line, ps->end_col)
                    : 0u;
}
#else
BS_CLIP_NOINLINE void bs_edit_start_addr(const char *url) {
  uint8_t l;
  strncpy(g_addr_buf, url, BS_TAB_URL_MAX - 1u);
  g_addr_buf[BS_TAB_URL_MAX - 1u] = '\0';
  l = (uint8_t)strlen(g_addr_buf);
  g_ed.buf = g_addr_buf;
  g_ed.cap = BS_TAB_URL_MAX;
  g_ed.len = l;
  g_ed.cursor = l;
  g_ed.anchor = l;
  g_ed.dragging = 0u;
  *(volatile uint8_t *)0xC6u = 0u;
}

void bs_edit_sel_range_g(uint8_t *lo, uint8_t *hi) {
  edit_sel_range_impl(lo, hi);
}

uint8_t bs_edit_handle_key_g(uint8_t raw_key) {
  return edit_handle_key_impl(raw_key);
}

BS_CLIP_NOINLINE uint8_t bs_edit_poll_step(uint8_t raw_key,
                                           uint8_t bar_row,
                                           uint8_t start) {
  extern bs_mouse_state_t g_mouse;
  uint8_t mrow, mcol, pos;
#if defined(BREADSURF_80COL)
  const uint8_t x_shift = 2u;
  const uint8_t x_off = 7u;
#elif defined(BREADSURF_VDC)
  const uint8_t x_shift = 2u;
  const uint8_t x_off = 6u;
#else
  const uint8_t x_shift = 3u;
  const uint8_t x_off = 6u;
#endif
  bs_mouse_hw_poll(&g_mouse);
  mrow = (uint8_t)(g_mouse.y >> 3);
  mcol = (uint8_t)(g_mouse.x >> x_shift);
  pos = (mcol > x_off) ? (uint8_t)(start + (mcol - x_off)) : start;
  if (pos > g_ed.len) pos = g_ed.len;
  if (g_mouse.left_clicked) {
    g_mouse.left_clicked = 0u;
    if (mrow != bar_row) return 3u;
    g_ed.anchor = pos;
    g_ed.cursor = pos;
    g_ed.dragging = 1u;
    return 1u;
  }
  if (g_mouse.right_clicked) {
    g_mouse.right_clicked = 0u;
    return 3u;
  }
  if (g_ed.dragging) {
    if (g_mouse.left_down) {
      if (pos != g_ed.cursor) {
        g_ed.cursor = pos;
        return 1u;
      }
    } else {
      g_ed.dragging = 0u;
    }
  }
  if (raw_key != 0u) {
    if (raw_key == BS_KEY_ENTER) return (g_ed.len == 0u) ? 3u : 2u;
    if (raw_key == BS_KEY_STOP || raw_key == BS_KEY_ESC) return 3u;
    if (edit_handle_key_impl(raw_key)) return 1u;
  }
  return 0u;
}

void bs_psel_clear(void) {
  g_page_sel.active = 0u;
  g_page_sel.dragging = 0u;
}

BS_CLIP_NOINLINE void bs_psel_begin(uint8_t line, uint8_t col) {
  g_page_sel.start_line = line;
  g_page_sel.start_col = col;
  g_page_sel.end_line = line;
  g_page_sel.end_col = col;
  g_page_sel.dragging = 1u;
  g_page_sel.active = 0u;
}

BS_CLIP_NOINLINE void bs_psel_update(uint8_t line, uint8_t col) {
  if (!g_page_sel.dragging) return;
  g_page_sel.end_line = line;
  g_page_sel.end_col = col;
  g_page_sel.active =
      (uint8_t)(line != g_page_sel.start_line || col != g_page_sel.start_col);
  norm_coords(g_page_sel.start_line, g_page_sel.start_col, line, col);
}

BS_CLIP_NOINLINE uint8_t bs_psel_finish(void) {
  g_page_sel.dragging = 0u;
  g_page_sel.active = (uint8_t)(g_page_sel.end_line != g_page_sel.start_line ||
                                g_page_sel.end_col != g_page_sel.start_col);
  if (g_page_sel.active) {
    norm_coords(g_page_sel.start_line, g_page_sel.start_col,
                g_page_sel.end_line, g_page_sel.end_col);
  }
  return g_page_sel.active;
}

BS_CLIP_NOINLINE uint8_t bs_psel_row_bounds(uint8_t line, uint8_t *c0, uint8_t *c1) {
  if (!g_page_sel.active || line < g_sel_l0 || line > g_sel_l1) {
    return 0u;
  }
  *c0 = (line == g_sel_l0) ? g_sel_c0 : 0u;
  *c1 = (line == g_sel_l1) ? g_sel_c1 : 255u;
  return 1u;
}

uint8_t bs_psel_copy(const bs_page_doc_t *doc) {
  (void)doc;
  return g_page_sel.active ? clip_copy_norm_doc() : 0u;
}
#endif

static BS_CLIP_NOINLINE void clip_copy_str(char *dst, const char *src,
                                           uint8_t max_len) {
  uint8_t k = 0u;
  while (k < max_len && src[k] != '\0') {
    dst[k] = src[k];
    ++k;
  }
  dst[k] = '\0';
}

BS_CLIP_NOINLINE uint8_t bs_addr_commit_url(bs_tab_manager_t *mgr,
                                            char *url_buf) {
  bs_tab_t *t;
  uint8_t sch;
  const char *title;
#ifndef BREADSURF_HOST_TEST
  extern bs_tab_manager_t g_tabs;
  (void)mgr;
  (void)url_buf;
  mgr = &g_tabs;
  url_buf = g_addr_buf;
#endif
  if (mgr == NULL || url_buf == NULL || url_buf[0] == '\0') return 0u;
  (void)bs_url_ensure_https(url_buf, BS_TAB_URL_MAX);
  if (!bs_url_parse(url_buf, &BS_CLIP_URL_TMP)) return 0u;
  t = bs_tabs_at(mgr, mgr->active_index);
  sch = (uint8_t)BS_CLIP_URL_TMP.scheme;
  clip_copy_str(t->url, url_buf, BS_TAB_URL_MAX - 1u);
  t->upstream_https = (uint8_t)(sch == BS_SCHEME_HTTPS);
  t->scroll_row = 0u;
  if (sch == BS_SCHEME_ABOUT) {
    uint8_t is_bbs = (uint8_t)(strcmp(BS_CLIP_URL_TMP.path, "bbs") == 0);
    t->kind = is_bbs ? BS_TAB_BBS : BS_TAB_ABOUT;
    title = is_bbs ? "BBS" : "About";
  } else {
#ifdef BREADSURF_NO_TELNET
    t->kind = BS_TAB_WEB;
#else
    t->kind = (sch == BS_SCHEME_TELNET) ? BS_TAB_BBS :
              (sch == BS_SCHEME_GOPHER) ? BS_TAB_GOPHER :
              (sch == BS_SCHEME_FTP) ? BS_TAB_FTP : BS_TAB_WEB;
#endif
    title = BS_CLIP_URL_TMP.host;
  }
  clip_copy_str(t->title, title, BS_TAB_TITLE_MAX - 1u);
  return 1u;
}
