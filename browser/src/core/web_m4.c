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

#include "breadsurf/web_m4.h"

#include "breadsurf/c64_hw.h"
#include "breadsurf/url.h"

#include <string.h>

static uint8_t m4_lower(uint8_t c) {
  return (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32u) : c;
}

static uint8_t m4_is_space(uint8_t c) {
  return (c == ' ' || c == '\t' || c == '\r' || c == '\n') ? 1u : 0u;
}

static uint8_t m4_streq_ci(const char *a, const char *b) {
  while (*a != '\0' && *b != '\0') {
    if (m4_lower((uint8_t)*a) != m4_lower((uint8_t)*b)) {
      return 0u;
    }
    ++a;
    ++b;
  }
  return (*a == '\0' && *b == '\0') ? 1u : 0u;
}

static uint8_t m4_hex_nibble(uint8_t c, uint8_t *ok) {
  if (c >= '0' && c <= '9') {
    return (uint8_t)(c - '0');
  }
  c = m4_lower(c);
  if (c >= 'a' && c <= 'f') {
    return (uint8_t)(c - 'a' + 10u);
  }
  *ok = 0u;
  return 0u;
}

static uint8_t m4_map_rgb_fast(uint8_t r, uint8_t g, uint8_t b) {
  static const struct { uint8_t r, g, b; } kPal[16] = {
    {0, 0, 0},       {255, 255, 255}, {136, 0, 0},     {170, 255, 238},
    {204, 68, 204},  {0, 204, 85},    {0, 0, 170},     {238, 238, 119},
    {221, 136, 85},  {102, 68, 0},    {255, 119, 119}, {51, 51, 51},
    {119, 119, 119}, {170, 255, 102}, {0, 136, 255},   {187, 187, 187}
  };
  uint8_t i;
  uint8_t best = 0u;
  uint16_t best_d = 0xFFFFu;
  for (i = 0u; i < 16u; ++i) {
    int16_t dr = ((int16_t)r - (int16_t)kPal[i].r) >> 2;
    int16_t dg = ((int16_t)g - (int16_t)kPal[i].g) >> 2;
    int16_t db = ((int16_t)b - (int16_t)kPal[i].b) >> 2;
    /* Redmean-weighted shifted distance avoids 32-bit multiply on 6510. */
    uint16_t d = (uint16_t)(dr * dr * 3 + dg * dg * 4 + db * db * 2);
    if (d < best_d) {
      best_d = d;
      best = i;
    }
  }
  return best;
}

uint8_t bs_css_parse_color(const char *val, uint8_t *out_c64_color) {
  static const struct { const char *name; uint8_t col; } kNames[] = {
    {"black", BS_COLOR_BLACK},
    {"white", BS_COLOR_WHITE},
    {"red", BS_COLOR_RED},
    {"cyan", BS_COLOR_CYAN},
    {"aqua", BS_COLOR_CYAN},
    {"purple", BS_COLOR_VIOLET},
    {"violet", BS_COLOR_VIOLET},
    {"magenta", BS_COLOR_VIOLET},
    {"green", BS_COLOR_GREEN},
    {"lime", BS_COLOR_LIGHTGREEN},
    {"blue", BS_COLOR_BLUE},
    {"navy", BS_COLOR_BLUE},
    {"yellow", BS_COLOR_YELLOW},
    {"orange", BS_COLOR_ORANGE},
    {"brown", BS_COLOR_BROWN},
    {"gray", BS_COLOR_GRAY2},
    {"grey", BS_COLOR_GRAY2},
    {"silver", BS_COLOR_GRAY3}
  };
  char tok[16];
  uint8_t tlen = 0u;
  uint8_t i;

  if (val == NULL || out_c64_color == NULL) {
    return 0u;
  }
  while (m4_is_space((uint8_t)*val)) {
    ++val;
  }
  while (*val != '\0' && !m4_is_space((uint8_t)*val) && *val != ';') {
    if (tlen + 1u < sizeof(tok)) {
      tok[tlen++] = (char)m4_lower((uint8_t)*val);
    } else {
      return 0u;
    }
    ++val;
  }
  tok[tlen] = '\0';
  if (tlen == 0u) {
    return 0u;
  }

  if (tok[0] == '#') {
    uint8_t ok = 1u;
    uint8_t r, g, b;
    if (tlen == 4u) {
      uint8_t r0 = m4_hex_nibble((uint8_t)tok[1], &ok);
      uint8_t g0 = m4_hex_nibble((uint8_t)tok[2], &ok);
      uint8_t b0 = m4_hex_nibble((uint8_t)tok[3], &ok);
      if (!ok) return 0u;
      r = (uint8_t)((r0 << 4) | r0);
      g = (uint8_t)((g0 << 4) | g0);
      b = (uint8_t)((b0 << 4) | b0);
      *out_c64_color = m4_map_rgb_fast(r, g, b);
      return 1u;
    }
    if (tlen == 7u) {
      r = (uint8_t)((m4_hex_nibble((uint8_t)tok[1], &ok) << 4) |
                    m4_hex_nibble((uint8_t)tok[2], &ok));
      g = (uint8_t)((m4_hex_nibble((uint8_t)tok[3], &ok) << 4) |
                    m4_hex_nibble((uint8_t)tok[4], &ok));
      b = (uint8_t)((m4_hex_nibble((uint8_t)tok[5], &ok) << 4) |
                    m4_hex_nibble((uint8_t)tok[6], &ok));
      if (!ok) return 0u;
      *out_c64_color = m4_map_rgb_fast(r, g, b);
      return 1u;
    }
    return 0u;
  }

  for (i = 0u; i < (uint8_t)(sizeof(kNames) / sizeof(kNames[0])); ++i) {
    if (m4_streq_ci(tok, kNames[i].name)) {
      *out_c64_color = kNames[i].col;
      return 1u;
    }
  }
  return 0u;
}

uint8_t bs_css_parse_inline_style(const char *style_attr,
                                  uint8_t *out_fg, uint8_t *has_fg,
                                  uint8_t *out_bg, uint8_t *has_bg) {
  const char *p = style_attr;
  uint8_t found_fg = 0u;
  uint8_t found_bg = 0u;
  uint8_t fg = BS_COLOR_WHITE;
  uint8_t bg = BS_COLOR_BLACK;

  if (out_fg == NULL || has_fg == NULL || out_bg == NULL || has_bg == NULL) {
    return 0u;
  }
  *has_fg = 0u;
  *has_bg = 0u;
  if (style_attr == NULL) {
    return 0u;
  }

  while (*p != '\0') {
    char key[24];
    uint8_t klen = 0u;
    while (m4_is_space((uint8_t)*p) || *p == ';') {
      ++p;
    }
    while (*p != '\0' && *p != ':' && *p != ';') {
      if (!m4_is_space((uint8_t)*p) && klen + 1u < sizeof(key)) {
        key[klen++] = (char)m4_lower((uint8_t)*p);
      }
      ++p;
    }
    key[klen] = '\0';
    if (*p != ':') {
      if (*p == ';') ++p;
      continue;
    }
    ++p; /* skip ':' */
    if (strcmp(key, "color") == 0) {
      if (bs_css_parse_color(p, &fg)) {
        found_fg = 1u;
      }
    } else if (strcmp(key, "background-color") == 0 ||
               strcmp(key, "background") == 0) {
      if (bs_css_parse_color(p, &bg)) {
        found_bg = 1u;
      }
    }
    while (*p != '\0' && *p != ';') {
      ++p;
    }
  }

  if (found_fg && found_bg && fg == bg) {
    fg = (bg == BS_COLOR_BLACK) ? BS_COLOR_WHITE : BS_COLOR_BLACK;
  }
  *has_fg = found_fg;
  *out_fg = fg;
  *has_bg = found_bg;
  *out_bg = bg;
  return (uint8_t)(found_fg || found_bg);
}

void bs_anchor_clear(bs_anchor_table_t *t) {
  if (t != NULL) {
    memset(t, 0, sizeof(*t));
  }
}

uint8_t bs_anchor_add(bs_anchor_table_t *t, const char *name, uint8_t line) {
  bs_anchor_entry_t *e;
  if (t == NULL || name == NULL || name[0] == '\0' ||
      t->count >= BS_M4_MAX_ANCHORS) {
    return 0u;
  }
  e = &t->items[t->count++];
  strncpy(e->name, name, BS_M4_ANCHOR_NAME_MAX - 1u);
  e->name[BS_M4_ANCHOR_NAME_MAX - 1u] = '\0';
  e->line = line;
  return 1u;
}

uint8_t bs_anchor_find(const bs_anchor_table_t *t, const char *fragment,
                       uint8_t *out_line) {
  uint8_t i;
  if (t == NULL || fragment == NULL || out_line == NULL) {
    return 0u;
  }
  if (fragment[0] == '#') {
    ++fragment;
  }
  if (fragment[0] == '\0') {
    return 0u;
  }
  for (i = 0u; i < t->count; ++i) {
    if (m4_streq_ci(t->items[i].name, fragment)) {
      *out_line = t->items[i].line;
      return 1u;
    }
  }
  return 0u;
}

static uint8_t m4_resolve_url(const char *raw, const char *base_host,
                              uint8_t base_https, char *out, uint8_t out_max) {
  const char *p = raw;
  bs_url_t parsed;
  uint8_t k;

  if (raw == NULL || out == NULL || out_max < 16u) {
    return 0u;
  }
  while (m4_is_space((uint8_t)*p)) {
    ++p;
  }
  if (*p == '\0') {
    return 0u;
  }
  /* Reject control chars / CRLF before constructing URL (BTM-001). */
  for (k = 0u; p[k] != '\0'; ++k) {
    if ((uint8_t)p[k] < 0x20u || (uint8_t)p[k] == 0x7Fu) {
      return 0u;
    }
  }
  if (strstr(p, "://") != NULL || strchr(p, ':') != NULL) {
    /* Absolute URI or scheme — validate strictly via bs_url_parse(). */
    if (strlen(p) >= out_max) {
      return 0u;
    }
    strcpy(out, p);
  } else {
    if (base_host == NULL || base_host[0] == '\0') {
      return 0u;
    }
    strcpy(out, base_https ? "https://" : "http://");
    if (strlen(out) + strlen(base_host) + strlen(p) + 2u >= out_max) {
      return 0u;
    }
    strcat(out, base_host);
    if (p[0] != '/') {
      strcat(out, "/");
    }
    strcat(out, p);
  }
  if (!bs_url_parse(out, &parsed)) {
    out[0] = '\0';
    return 0u;
  }
  if (parsed.scheme != BS_SCHEME_HTTP && parsed.scheme != BS_SCHEME_HTTPS) {
    out[0] = '\0';
    return 0u;
  }
  return 1u;
}

uint8_t bs_meta_refresh_parse(const char *content_attr, const char *base_host,
                              uint8_t base_https, uint8_t current_hops,
                              bs_meta_refresh_t *out) {
  const char *p = content_attr;
  uint16_t delay = 0u;
  const char *url_start;
  char raw_url[BS_TAB_URL_MAX + 1u];
  uint8_t rlen = 0u;

  if (content_attr == NULL || out == NULL ||
      current_hops >= BS_M4_META_MAX_HOPS) {
    return 0u;
  }
  memset(out, 0, sizeof(*out));
  while (m4_is_space((uint8_t)*p)) {
    ++p;
  }
  while (*p >= '0' && *p <= '9') {
    if (delay < 1000u) {
      delay = (uint16_t)(delay * 10u + (uint16_t)(*p - '0'));
    }
    ++p;
  }
  if (delay > BS_M4_META_MAX_DELAY) {
    delay = BS_M4_META_MAX_DELAY;
  }
  while (*p != '\0' && *p != ';') {
    ++p;
  }
  if (*p != ';') {
    return 0u;
  }
  ++p;
  while (m4_is_space((uint8_t)*p)) {
    ++p;
  }
  if (m4_lower((uint8_t)p[0]) != 'u' || m4_lower((uint8_t)p[1]) != 'r' ||
      m4_lower((uint8_t)p[2]) != 'l' || p[3] != '=') {
    return 0u;
  }
  url_start = p + 4;
  while (m4_is_space((uint8_t)*url_start) || *url_start == '\'' || *url_start == '"') {
    ++url_start;
  }
  while (*url_start != '\0' && *url_start != '\'' && *url_start != '"') {
    if (rlen + 1u >= sizeof(raw_url)) {
      return 0u;
    }
    raw_url[rlen++] = *url_start++;
  }
  raw_url[rlen] = '\0';

  if (!m4_resolve_url(raw_url, base_host, base_https, out->url,
                      (uint8_t)sizeof(out->url))) {
    return 0u;
  }
  out->delay_sec = (uint8_t)delay;
  out->hops = (uint8_t)(current_hops + 1u);
  return 1u;
}

void bs_frames_clear(bs_frame_list_t *fl) {
  if (fl != NULL) {
    memset(fl, 0, sizeof(*fl));
  }
}

uint8_t bs_frames_add(bs_frame_list_t *fl, const char *name, const char *src,
                      const char *base_host, uint8_t base_https) {
  bs_frame_entry_t *e;
  if (fl == NULL || src == NULL || fl->count >= BS_M4_MAX_FRAMES) {
    return 0u;
  }
  e = &fl->items[fl->count];
  if (!m4_resolve_url(src, base_host, base_https, e->url,
                      (uint8_t)sizeof(e->url))) {
    return 0u;
  }
  if (name != NULL && name[0] != '\0') {
    strncpy(e->name, name, BS_M4_FRAME_NAME_MAX - 1u);
    e->name[BS_M4_FRAME_NAME_MAX - 1u] = '\0';
  } else {
    strcpy(e->name, "Frame");
  }
  ++fl->count;
  return 1u;
}

uint8_t bs_blink_visible(uint16_t frame_tick) {
  uint16_t q = 0u;
  uint16_t rem = frame_tick;
  while (rem >= 25u) {
    rem = (uint16_t)(rem - 25u);
    ++q;
  }
  return (uint8_t)((q & 1u) == 0u ? 1u : 0u);
}

void bs_marquee_slice(const char *text, uint16_t frame_tick, uint8_t width,
                      char *out_buf, uint8_t out_max) {
  uint16_t len;
  uint16_t span;
  uint16_t offset;
  uint8_t i;

  if (out_buf == NULL || out_max == 0u) {
    return;
  }
  out_buf[0] = '\0';
  if (text == NULL || width == 0u) {
    return;
  }
  if (width >= out_max) {
    width = (uint8_t)(out_max - 1u);
  }
  len = (uint16_t)strlen(text);
  if (len <= width) {
    strncpy(out_buf, text, width);
    out_buf[width] = '\0';
    return;
  }
  span = (uint16_t)(len + 4u); /* 4-space separator loop gap */
  offset = frame_tick;
  while (offset >= span) {
    offset = (uint16_t)(offset - span);
  }
  for (i = 0u; i < width; ++i) {
    uint16_t pos = (uint16_t)(offset + i);
    if (pos >= span) {
      pos = (uint16_t)(pos - span);
    }
    out_buf[i] = (pos < len) ? text[pos] : ' ';
  }
  out_buf[width] = '\0';
}

void bs_source_clear(bs_source_buf_t *sb) {
  if (sb != NULL) {
    sb->len = 0u;
    sb->truncated = 0u;
    sb->data[0] = '\0';
  }
}

void bs_source_append(bs_source_buf_t *sb, const uint8_t *ascii_bytes,
                      uint16_t len) {
  uint16_t i;
  if (sb == NULL || ascii_bytes == NULL) {
    return;
  }
  for (i = 0u; i < len; ++i) {
    uint8_t b = ascii_bytes[i];
    if (sb->len >= BS_M4_SOURCE_CAP) {
      sb->truncated = 1u;
      break;
    }
    if (b == 0x0Du) {
      continue;
    }
    if (b == 0x0Au || (b >= 0x20u && b <= 0x7Eu)) {
      sb->data[sb->len++] = (char)b;
    }
  }
  sb->data[sb->len] = '\0';
}

uint8_t bs_source_extract_line(const bs_source_buf_t *sb, uint16_t line_idx,
                               uint8_t cols, char *out_line, uint8_t out_max) {
  uint16_t cur_line = 0u;
  uint16_t pos = 0u;
  uint8_t c;

  if (sb == NULL || out_line == NULL || out_max == 0u || cols == 0u) {
    return 0u;
  }
  out_line[0] = '\0';
  if (cols >= out_max) {
    cols = (uint8_t)(out_max - 1u);
  }
  if (sb->len == 0u) {
    return 0u;
  }
  while (pos < sb->len) {
    if (cur_line == line_idx) {
      c = 0u;
      while (pos < sb->len && sb->data[pos] != '\n' && c < cols) {
        out_line[c++] = sb->data[pos++];
      }
      out_line[c] = '\0';
      return 1u;
    }
    c = 0u;
    while (pos < sb->len && sb->data[pos] != '\n' && c < cols) {
      ++pos;
      ++c;
    }
    if (pos < sb->len && sb->data[pos] == '\n') {
      ++pos;
    }
    ++cur_line;
  }
  return 0u;
}

const char *bs_img_accept_header(bs_img_mode_t mode) {
  switch (mode) {
    case BS_IMG_MODE_KOALA:   return "image/x-c64-koala";
    case BS_IMG_MODE_HIRES:   return "image/x-c64-hires";
    case BS_IMG_MODE_PETSCII: return "text/x-petscii";
    case BS_IMG_MODE_ASCII:   return "text/plain";
    default:                  return "text/html";
  }
}

uint8_t bs_img_validate_payload(bs_img_mode_t mode, const uint8_t *data,
                                uint16_t len) {
  if (data == NULL) {
    return 0u;
  }
  if (mode == BS_IMG_MODE_KOALA) {
    return (len == BS_KOALA_IMG_BYTES) ? 1u : 0u;
  }
  if (mode == BS_IMG_MODE_HIRES) {
    return (len == BS_HIRES_IMG_BYTES) ? 1u : 0u;
  }
  return (len > 0u && len <= 12288u) ? 1u : 0u;
}

static uint8_t m4_has_ctl(const char *s) {
  if (s == NULL) {
    return 0u;
  }
  while (*s != '\0') {
    uint8_t c = (uint8_t)(*s++);
    if (c < 0x20u || c == 0x7Fu) {
      return 1u;
    }
  }
  return 0u;
}

uint16_t bs_http_build_accept_request(const char *ascii_host,
                                      const char *ascii_path,
                                      uint8_t use_proxy_uri,
                                      const char *accept_hdr,
                                      uint8_t *out_buf, uint16_t max_len) {
  uint16_t pos = 0u;
  const char *p;

  if (ascii_host == NULL || ascii_path == NULL || out_buf == NULL ||
      max_len < 64u || m4_has_ctl(ascii_host) || m4_has_ctl(ascii_path) ||
      m4_has_ctl(accept_hdr)) {
    return 0u;
  }

  /* Append helper macro bounded by max_len. */
#define M4_PUT_STR(str_)                                                       \
  do {                                                                         \
    for (p = (str_); *p != '\0'; ++p) {                                        \
      if (pos >= max_len) return 0u;                                           \
      out_buf[pos++] = (uint8_t)(*p);                                          \
    }                                                                          \
  } while (0)

  M4_PUT_STR("GET ");
  if (use_proxy_uri) {
    M4_PUT_STR("http://");
    M4_PUT_STR(ascii_host);
  }
  if (ascii_path[0] != '/') {
    if (pos >= max_len) return 0u;
    out_buf[pos++] = '/';
  }
  M4_PUT_STR(ascii_path);
  M4_PUT_STR(" HTTP/1.0\r\nHost: ");
  M4_PUT_STR(ascii_host);
  M4_PUT_STR("\r\nUser-Agent: BreadSurf/1.0\r\n");
  if (accept_hdr != NULL && accept_hdr[0] != '\0') {
    M4_PUT_STR("Accept: ");
    M4_PUT_STR(accept_hdr);
    M4_PUT_STR("\r\n");
  }
  M4_PUT_STR("Connection: close\r\n\r\n");
#undef M4_PUT_STR
  if (pos < max_len) {
    out_buf[pos] = '\0';
  }
  return pos;
}
