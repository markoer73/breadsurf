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
 * @file gopher_ovl.c
 * @brief M5 BSOV swappable overlay entry table ($6800-$87FF, <= 8 KiB) housing
 *        hardened RFC 1436 Gopher, read-only FTP, Download Manager, IEC Print
 *        sanitizer, Tier-3 Disk Swap container, and live BBS directory refresh.
 */

#include "breadsurf/m5_protocols.h"

typedef struct {
  uint8_t magic[4];
  uint16_t (*gopher_build_request)(const char *, uint8_t *, uint16_t);
  uint8_t (*gopher_parse_line)(const char *, bs_gopher_item_t *);
  uint16_t (*ftp_build_cmd)(const char *, const char *, uint8_t *, uint16_t);
  uint8_t (*ftp_parse_pasv)(const char *, const uint8_t[4], uint8_t,
                            uint8_t[4], uint16_t *);
  uint8_t (*ftp_parse_list_line)(const char *, bs_ftp_entry_t *);
  uint8_t (*xfer_begin)(bs_xfer_state_t *, const char *, uint32_t);
  uint8_t (*xfer_feed)(bs_xfer_state_t *, const uint8_t *, uint16_t);
  uint8_t (*print_sanitize_line)(const char *, char *, uint8_t);
  uint16_t (*swap_encode)(uint8_t, const uint8_t *, uint16_t, uint8_t *,
                          uint16_t);
  uint8_t (*swap_decode)(const uint8_t *, uint16_t, uint8_t *, uint8_t *,
                         uint16_t, uint16_t *);
  uint8_t (*bbs_parse_refresh_line)(const char *, bs_bbs_refresh_entry_t *);
} bs_gopher_ovl_table_t;

__attribute__((section(".ovl_entry"), used))
const bs_gopher_ovl_table_t g_gopher_ovl_table = {
    {'M', '5', 'P', 'R'},
    bs_gopher_build_request,
    bs_gopher_parse_line,
    bs_ftp_build_cmd,
    bs_ftp_parse_pasv,
    bs_ftp_parse_list_line,
    bs_xfer_begin,
    bs_xfer_feed,
    bs_print_sanitize_line,
    bs_swap_encode,
    bs_swap_decode,
    bs_bbs_parse_refresh_line
};
