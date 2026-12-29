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

#include "breadsurf/bs_hw_css.h"

#include <string.h>

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_CSS_NOINLINE __attribute__((noinline))
#else
#define BS_CSS_NOINLINE
#endif

static BS_CSS_NOINLINE char css_lower(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static BS_CSS_NOINLINE uint8_t css_is_space(char c) {
  return (c == ' ' || c == '\t' || c == '\r' || c == '\n') ? 1u : 0u;
}

static BS_CSS_NOINLINE uint8_t css_eq_ci(const char *a, const char *b) {
  uint8_t i = 0u;
  while (a[i] != '\0' && b[i] != '\0') {
    if (css_lower(a[i]) != css_lower(b[i])) return 0u;
    ++i;
  }
  return (a[i] == '\0' && b[i] == '\0') ? 1u : 0u;
}

static BS_CSS_NOINLINE uint8_t css_has_ci(const char *hay, const char *needle) {
  uint8_t i, j;
  for (i = 0u; hay[i] != '\0'; ++i) {
    j = 0u;
    while (needle[j] != '\0' && hay[i + j] != '\0' &&
           css_lower(hay[i + j]) == css_lower(needle[j])) {
      ++j;
    }
    if (needle[j] == '\0') return 1u;
  }
  return 0u;
}

static BS_CSS_NOINLINE uint16_t css_parse_u16(const char *s) {
  uint16_t v = 0u;
  while (css_is_space(*s)) ++s;
  while (*s >= '0' && *s <= '9') {
    if (v < 6000u) v = (uint16_t)((v << 3) + (v << 1) + (uint16_t)(*s - '0'));
    ++s;
  }
  return v;
}

static BS_CSS_NOINLINE uint8_t hex_nib(char c) {
  if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
  c = css_lower(c);
  if (c >= 'a' && c <= 'f') return (uint8_t)(10u + (c - 'a'));
  return 0xFFu;
}

typedef struct {
  const char *name;
  uint8_t col;
} css_col_entry_t;

static const css_col_entry_t kCssColors[] = {
    {"black", 0u},  {"white", 1u},   {"red", 2u},     {"cyan", 3u},
    {"aqua", 3u},   {"purple", 4u},  {"magenta", 4u}, {"green", 5u},
    {"lime", 5u},   {"blue", 6u},    {"navy", 6u},    {"yellow", 7u},
    {"gold", 7u},   {"orange", 8u},  {"brown", 9u},   {"gray", 12u},
    {"grey", 12u},  {"silver", 15u}, {NULL, 0xFFu}
};

uint8_t bs_hw_css_parse_color(const char *val) {
  uint8_t i;
  if (val == NULL || val[0] == '\0') return 0xFFu;
  while (css_is_space(*val)) ++val;
  if (val[0] == '#') {
    uint8_t r = hex_nib(val[1]);
    uint8_t g = hex_nib(val[2]);
    uint8_t b = hex_nib(val[3]);
    if (r == 0xFFu || g == 0xFFu || b == 0xFFu) return 0xFFu;
    if (hex_nib(val[4]) != 0xFFu && hex_nib(val[5]) != 0xFFu &&
        hex_nib(val[6]) != 0xFFu) {
      g = hex_nib(val[3]);
      b = hex_nib(val[5]);
    }
    if (r < 3u && g < 3u && b < 3u) return 0u;
    if (r > 13u && g > 13u && b > 13u) return 1u;
    if (r > 11u && g > 11u && b < 8u) return 7u;
    if (r < 8u && g > 11u && b > 11u) return 3u;
    if (r > 9u && g < 7u && b > 9u) return 4u;
    if (r > 9u && g < 6u && b < 6u) return 2u;
    if (r < 7u && g > 8u && b < 7u) return 5u;
    if (r < 6u && g < 6u && b > 8u) return 6u;
    return (uint8_t)((uint8_t)(r + g + b) > 24u ? 15u : 12u);
  }
  for (i = 0u; kCssColors[i].name != NULL; ++i) {
    if (css_eq_ci(val, kCssColors[i].name)) return kCssColors[i].col;
  }
  return 0xFFu;
}

static char g_prop[20];
static char g_val[20];
static char g_mhdr[64];

static BS_CSS_NOINLINE void parse_decls(const char *s, uint16_t len,
                                        bs_hw_css_props_t *out) {
  uint16_t pos = 0u;
  memset(out, 0, sizeof(*out));
  while (pos < len) {
    uint8_t pn = 0u;
    uint8_t vn = 0u;
    while (pos < len && (css_is_space(s[pos]) || s[pos] == ';')) ++pos;
    while (pos < len && s[pos] != ':' && s[pos] != ';') {
      if (pn + 1u < sizeof(g_prop) && !css_is_space(s[pos])) {
        g_prop[pn++] = css_lower(s[pos]);
      }
      ++pos;
    }
    g_prop[pn] = '\0';
    if (pos >= len || s[pos] != ':') {
      while (pos < len && s[pos] != ';') ++pos;
      continue;
    }
    ++pos;
    while (pos < len && css_is_space(s[pos])) ++pos;
    while (pos < len && s[pos] != ';' && s[pos] != '!') {
      if (vn + 1u < sizeof(g_val)) g_val[vn++] = css_lower(s[pos]);
      ++pos;
    }
    while (vn > 0u && css_is_space(g_val[vn - 1u])) --vn;
    g_val[vn] = '\0';
    while (pos < len && s[pos] != ';') ++pos;

    if (css_eq_ci(g_prop, "display")) {
      if (css_eq_ci(g_val, "none")) { out->hidden = 1u; out->unhide = 0u; }
      else if (vn > 0u) { out->hidden = 0u; out->unhide = 1u; }
    } else if (css_eq_ci(g_prop, "visibility")) {
      if (css_eq_ci(g_val, "hidden")) { out->hidden = 1u; out->unhide = 0u; }
      else if (css_eq_ci(g_val, "visible")) { out->hidden = 0u; out->unhide = 1u; }
    } else if (css_eq_ci(g_prop, "font-weight")) {
      if (css_eq_ci(g_val, "bold") || css_parse_u16(g_val) >= 600u) out->bold = 1u;
    } else if (css_eq_ci(g_prop, "font-style")) {
      if (css_eq_ci(g_val, "italic") || css_eq_ci(g_val, "oblique")) out->italic = 1u;
    } else if (css_eq_ci(g_prop, "text-decoration")) {
      if (css_has_ci(g_val, "underline")) out->underline = 1u;
      if (css_has_ci(g_val, "line-through")) out->strike = 1u;
    } else if (css_eq_ci(g_prop, "color")) {
      uint8_t c = bs_hw_css_parse_color(g_val);
      if (c != 0xFFu) { out->has_fg = 1u; out->fg_color = c; }
    } else if (css_eq_ci(g_prop, "background-color")) {
      uint8_t c = bs_hw_css_parse_color(g_val);
      if (c != 0xFFu) { out->has_bg = 1u; out->bg_color = c; }
    }
  }
}

static BS_CSS_NOINLINE uint8_t eval_media(const char *hdr, uint16_t len,
                                          uint16_t vp_px) {
  uint8_t n = (len < (uint16_t)(sizeof(g_mhdr) - 1u)) ? (uint8_t)len
                                                      : (uint8_t)(sizeof(g_mhdr) - 1u);
  uint8_t i;
  for (i = 0u; i < n; ++i) g_mhdr[i] = css_lower(hdr[i]);
  g_mhdr[n] = '\0';
  if (css_has_ci(g_mhdr, "print") && !css_has_ci(g_mhdr, "screen")) return 0u;
  for (i = 0u; g_mhdr[i] != '\0'; ++i) {
    uint8_t is_max = (strncmp(&g_mhdr[i], "max-width", 9u) == 0) ? 1u : 0u;
    uint8_t is_min = (!is_max && strncmp(&g_mhdr[i], "min-width", 9u) == 0) ? 1u : 0u;
    if (is_max || is_min) {
      uint8_t k = (uint8_t)(i + 9u);
      while (g_mhdr[k] != '\0' && g_mhdr[k] != ':') ++k;
      if (g_mhdr[k] == ':') {
        uint16_t w = css_parse_u16(&g_mhdr[k + 1u]);
        if (is_max && w > 0u && vp_px > w) return 0u;
        if (is_min && w > 0u && vp_px < w) return 0u;
      }
    }
  }
  return 1u;
}

static BS_CSS_NOINLINE void parse_block(bs_hw_css_sheet_t *sheet,
                                        const char *css, uint16_t len,
                                        uint8_t depth) {
  uint16_t pos = 0u;
  bs_hw_css_props_t props;
  if (depth > 3u) return;

  while (pos < len && sheet->rule_count < sheet->max_rules) {
    while (pos < len) {
      if (css_is_space(css[pos])) {
        ++pos;
      } else if ((uint16_t)(pos + 1u) < len && css[pos] == '/' &&
                 css[pos + 1u] == '*') {
        pos = (uint16_t)(pos + 2u);
        while ((uint16_t)(pos + 1u) < len &&
               !(css[pos] == '*' && css[pos + 1u] == '/')) {
          ++pos;
        }
        if ((uint16_t)(pos + 1u) < len) pos = (uint16_t)(pos + 2u);
        else return;
      } else {
        break;
      }
    }
    if (pos >= len) break;

    if (css[pos] == '@') {
      uint16_t hs = pos;
      uint16_t br, bs, be;
      uint8_t bd = 1u;
      while (pos < len && css[pos] != '{' && css[pos] != ';') ++pos;
      if (pos >= len) break;
      if (css[pos] == ';') { ++pos; continue; }
      br = pos;
      bs = (uint16_t)(pos + 1u);
      pos = bs;
      while (pos < len && bd > 0u) {
        if (css[pos] == '{') ++bd;
        else if (css[pos] == '}') --bd;
        ++pos;
      }
      be = (bd == 0u && pos > bs) ? (uint16_t)(pos - 1u) : pos;
      if (css_lower(css[hs + 1u]) == 'm' &&
          eval_media(&css[hs], (uint16_t)(br - hs), sheet->viewport_px)) {
        parse_block(sheet, &css[bs], (uint16_t)(be - bs), (uint8_t)(depth + 1u));
      }
      continue;
    }

    {
      uint16_t ss = pos, ob, cb, sp;
      while (pos < len && css[pos] != '{') ++pos;
      if (pos >= len) break;
      ob = pos++;
      while (pos < len && css[pos] != '}') ++pos;
      if (pos >= len) break;
      cb = pos++;
      parse_decls(&css[ob + 1u], (uint16_t)(cb - ob - 1u), &props);
      sp = ss;
      while (sp < ob && sheet->rule_count < sheet->max_rules) {
        uint8_t kind = 0u, nn = 0u;
        bs_hw_css_rule_t *r;
        while (sp < ob && (css_is_space(css[sp]) || css[sp] == ',')) ++sp;
        if (sp >= ob) break;
        if (css[sp] == '.') { kind = 1u; ++sp; }
        else if (css[sp] == '#') { kind = 2u; ++sp; }
        r = &sheet->rules[sheet->rule_count];
        r->sel_kind = kind;
        while (sp < ob && css[sp] != ',' && !css_is_space(css[sp])) {
          if (nn + 1u < BS_HW_CSS_NAME_MAX) r->name[nn++] = css_lower(css[sp]);
          ++sp;
        }
        r->name[nn] = '\0';
        while (sp < ob && css[sp] != ',') ++sp;
        if (nn > 0u) {
          r->props = props;
          ++sheet->rule_count;
        }
      }
    }
  }
}

void bs_hw_css_init(bs_hw_css_sheet_t *sheet, uint16_t viewport_px,
                    uint8_t max_rules) {
  memset(sheet, 0, sizeof(*sheet));
  sheet->viewport_px = (viewport_px == 0u) ? 390u : viewport_px;
  sheet->max_rules = (max_rules == 0u || max_rules > BS_HW_CSS_MAX_RULES)
                         ? BS_HW_CSS_MAX_RULES
                         : max_rules;
}

void bs_hw_css_parse(bs_hw_css_sheet_t *sheet, const char *css, uint16_t len) {
  if (sheet == NULL || css == NULL || len == 0u) return;
  parse_block(sheet, css, len, 0u);
}

static BS_CSS_NOINLINE uint8_t cls_has(const char *attr, const char *want) {
  const char *p = attr;
  uint8_t wl;
  if (attr == NULL || want == NULL || want[0] == '\0') return 0u;
  wl = (uint8_t)strlen(want);
  while (*p != '\0') {
    const char *st;
    uint8_t tl = 0u;
    while (*p != '\0' && css_is_space(*p)) ++p;
    st = p;
    while (*p != '\0' && !css_is_space(*p)) { ++p; ++tl; }
    if (tl == wl) {
      uint8_t i, ok = 1u;
      for (i = 0u; i < wl; ++i) {
        if (css_lower(st[i]) != css_lower(want[i])) { ok = 0u; break; }
      }
      if (ok) return 1u;
    }
  }
  return 0u;
}

void bs_hw_css_match(const bs_hw_css_sheet_t *sheet, const char *tag,
                     const char *id, const char *class_attr,
                     bs_hw_css_props_t *out) {
  uint8_t i;
  memset(out, 0, sizeof(*out));
  if (sheet == NULL) return;
  for (i = 0u; i < sheet->rule_count; ++i) {
    const bs_hw_css_rule_t *r = &sheet->rules[i];
    uint8_t hit = 0u;
    if (r->sel_kind == 0u && tag != NULL && css_eq_ci(r->name, tag)) hit = 1u;
    else if (r->sel_kind == 1u && cls_has(class_attr, r->name)) hit = 1u;
    else if (r->sel_kind == 2u && id != NULL && css_eq_ci(r->name, id)) hit = 1u;
    if (hit) {
      if (r->props.hidden) { out->hidden = 1u; out->unhide = 0u; }
      else if (r->props.unhide) { out->hidden = 0u; out->unhide = 1u; }
      out->bold |= r->props.bold;
      out->italic |= r->props.italic;
      out->underline |= r->props.underline;
      out->strike |= r->props.strike;
      if (r->props.has_fg) { out->has_fg = 1u; out->fg_color = r->props.fg_color; }
      if (r->props.has_bg) { out->has_bg = 1u; out->bg_color = r->props.bg_color; }
    }
  }
}
