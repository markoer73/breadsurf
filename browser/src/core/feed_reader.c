/*
 * BreadSurf 64/128 - Hardened RSS / Atom / Bluesky / Mastodon Feed Overlay (FEED.OVL)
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

#include "breadsurf/feed_reader.h"
#include "breadsurf/url.h"

#include <stddef.h>
#include <string.h>

static void sanitize_field(const char *src, uint16_t src_len,
                           char *dst, uint8_t max_len) {
  uint16_t i = 0u;
  uint8_t d = 0u;
  uint8_t in_tag = 0u;
  while (i < src_len && src[i] != '\0' && d < max_len) {
    uint8_t c = (uint8_t)src[i++];
    if (c == 0x1Bu) {
      if (i < src_len && src[i] == '[') {
        ++i;
        while (i < src_len && src[i] != '\0') {
          uint8_t e = (uint8_t)src[i++];
          if (e >= 0x40u && e <= 0x7Eu) {
            break;
          }
        }
      }
      continue;
    }
    if (c == '<') {
      in_tag = 1u;
      continue;
    }
    if (c == '>') {
      in_tag = 0u;
      continue;
    }
    if (!in_tag && c >= 0x20u && c <= 0x7Eu) {
      dst[d++] = (char)c;
    }
  }
  dst[d] = '\0';
}

static uint8_t validate_http_url(const char *url, uint16_t len,
                                 char *out, uint8_t out_max) {
  bs_url_t parsed;
  uint8_t i;
  if (url == NULL || len == 0u || len > out_max) {
    return 0u;
  }
  for (i = 0u; i < (uint8_t)len; ++i) {
    uint8_t c = (uint8_t)url[i];
    if (c <= 0x20u || c >= 0x7Fu) {
      return 0u;
    }
    out[i] = (char)c;
  }
  out[len] = '\0';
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

static uint8_t parse_src_tag(const char *tag, uint16_t len) {
  if (len == 4u && strncmp(tag, "ATOM", 4u) == 0) return BS_FEED_SRC_ATOM;
  if (len == 4u && strncmp(tag, "BSKY", 4u) == 0) return BS_FEED_SRC_BLUESKY;
  if (len == 4u && strncmp(tag, "MAST", 4u) == 0) return BS_FEED_SRC_MASTODON;
  return BS_FEED_SRC_RSS;
}

void bs_feed_init(bs_feed_doc_t *doc) {
  if (doc != NULL) {
    memset(doc, 0, sizeof(*doc));
  }
}

uint8_t bs_feed_parse_line(bs_feed_doc_t *doc, const char *line) {
  const char *p1;
  const char *p2;
  const char *p3;
  const char *p4;
  bs_feed_item_t item;
  uint16_t ulen;

  if (doc == NULL || line == NULL || doc->count >= BS_FEED_MAX_ITEMS) {
    return 0u;
  }
  if (strncmp(line, "ITEM|", 5u) != 0) {
    return 0u;
  }
  p1 = line + 5u;
  p2 = strchr(p1, '|');
  if (p2 == NULL) return 0u;
  p3 = strchr(p2 + 1, '|');
  if (p3 == NULL) return 0u;
  p4 = strchr(p3 + 1, '|');
  if (p4 == NULL) return 0u;

  memset(&item, 0, sizeof(item));
  item.source_kind = parse_src_tag(p1, (uint16_t)(p2 - p1));
  sanitize_field(p2 + 1, (uint16_t)(p3 - (p2 + 1)), item.author, BS_FEED_AUTHOR_MAX);
  sanitize_field(p3 + 1, (uint16_t)(p4 - (p3 + 1)), item.title, BS_FEED_TITLE_MAX);
  ulen = (uint16_t)strlen(p4 + 1);
  if (!validate_http_url(p4 + 1, ulen, item.url, BS_FEED_URL_MAX)) {
    return 0u;
  }
  if (item.title[0] == '\0') {
    return 0u;
  }
  doc->items[doc->count++] = item;
  return 1u;
}

static uint8_t find_tag_value(const char *xml, const char *open_tag,
                              const char *close_tag,
                              const char **out_start, uint16_t *out_len) {
  const char *s = strstr(xml, open_tag);
  const char *e;
  uint16_t olen;
  if (s == NULL) {
    return 0u;
  }
  olen = (uint16_t)strlen(open_tag);
  s += olen;
  e = strstr(s, close_tag);
  if (e == NULL || e < s) {
    return 0u;
  }
  *out_start = s;
  *out_len = (uint16_t)(e - s);
  return 1u;
}

uint8_t bs_feed_parse_xml_item(bs_feed_doc_t *doc, const char *xml) {
  const char *ts = NULL;
  const char *ls = NULL;
  uint16_t tlen = 0u;
  uint16_t llen = 0u;
  bs_feed_item_t item;

  if (doc == NULL || xml == NULL || doc->count >= BS_FEED_MAX_ITEMS) {
    return 0u;
  }
  if (!find_tag_value(xml, "<title>", "</title>", &ts, &tlen)) {
    return 0u;
  }
  if (!find_tag_value(xml, "<link>", "</link>", &ls, &llen)) {
    return 0u;
  }
  memset(&item, 0, sizeof(item));
  item.source_kind = (strstr(xml, "<entry") != NULL) ? BS_FEED_SRC_ATOM
                                                     : BS_FEED_SRC_RSS;
  sanitize_field(ts, tlen, item.title, BS_FEED_TITLE_MAX);
  if (item.title[0] == '\0') {
    return 0u;
  }
  if (!validate_http_url(ls, llen, item.url, BS_FEED_URL_MAX)) {
    return 0u;
  }
  doc->items[doc->count++] = item;
  return 1u;
}
