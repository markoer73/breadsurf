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

/**
 * @file feed_reader.h
 * @brief Compact RSS 2.0, Atom, Bluesky, and Mastodon feed reader for FEED.OVL.
 *        Every item link is strictly validated via bs_url_parse() (http/https
 *        only; rejects javascript:/file:/data:/CRLF).
 */

#ifndef BREADSURF_FEED_READER_H
#define BREADSURF_FEED_READER_H

#include <stdint.h>

#define BS_FEED_MAX_ITEMS  16u
#define BS_FEED_TITLE_MAX  48u
#define BS_FEED_AUTHOR_MAX 20u
#define BS_FEED_URL_MAX    80u

typedef enum {
  BS_FEED_SRC_RSS = 0,
  BS_FEED_SRC_ATOM,
  BS_FEED_SRC_BLUESKY,
  BS_FEED_SRC_MASTODON
} bs_feed_src_t;

typedef struct {
  uint8_t source_kind;
  char author[BS_FEED_AUTHOR_MAX + 1u];
  char title[BS_FEED_TITLE_MAX + 1u];
  char url[BS_FEED_URL_MAX + 1u];
} bs_feed_item_t;

typedef struct {
  uint8_t count;
  bs_feed_item_t items[BS_FEED_MAX_ITEMS];
} bs_feed_doc_t;

/** @brief Clear @p doc before parsing a feed stream. */
void bs_feed_init(bs_feed_doc_t *doc);

/**
 * @brief Parse a normalized feed line "ITEM|<SRC>|<author>|<title>|<url>".
 *
 * Fails closed (returns 0) if the URL is not a valid http:// or https:// URL
 * via bs_url_parse(), or if @p doc is full.
 */
uint8_t bs_feed_parse_line(bs_feed_doc_t *doc, const char *line);

/**
 * @brief Parse a compact RSS <item>...</item> or Atom <entry>...</entry> block.
 *
 * Strips HTML/ANSI/control bytes and rejects any unsafe item URL scheme.
 */
uint8_t bs_feed_parse_xml_item(bs_feed_doc_t *doc, const char *xml);

#endif /* BREADSURF_FEED_READER_H */
