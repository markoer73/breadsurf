/*
 * BreadSurf 64/128 - FEED.OVL BSOV Entry Table ($6800-$87FF, <= 8 KiB)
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

typedef struct {
  uint8_t magic[4];
  uint8_t version;
  uint8_t ovl_id;
  void (*feed_init)(bs_feed_doc_t *);
  uint8_t (*feed_parse_line)(bs_feed_doc_t *, const char *);
  uint8_t (*feed_parse_xml_item)(bs_feed_doc_t *, const char *);
} bs_feed_ovl_table_t;

__attribute__((section(".ovl_header"), used))
const bs_feed_ovl_table_t g_feed_ovl_table = {
    {'F', 'E', 'E', 'D'},
    1u,
    4u, /* BS_OVL_FEED */
    bs_feed_init,
    bs_feed_parse_line,
    bs_feed_parse_xml_item
};
