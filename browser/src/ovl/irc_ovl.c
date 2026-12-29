/*
 * BreadSurf 64/128 - IRC.OVL BSOV Entry Table ($6800-$87FF, <= 8 KiB)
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

#include "breadsurf/irc_client.h"

typedef struct {
  uint8_t magic[4];
  uint8_t version;
  uint8_t ovl_id;
  uint8_t (*nick_valid)(const char *);
  uint8_t (*channel_valid)(const char *);
  uint16_t (*build_nick)(const char *, char *, uint16_t);
  uint16_t (*build_user)(const char *, char *, uint16_t);
  uint16_t (*build_join)(const char *, char *, uint16_t);
  uint16_t (*build_privmsg)(const char *, const char *, char *, uint16_t);
  uint16_t (*build_pong)(const char *, char *, uint16_t);
  uint8_t (*parse_line)(const char *, bs_irc_msg_t *);
  void (*log_init)(bs_irc_log_t *);
  void (*log_push)(bs_irc_log_t *, const char *, const char *);
} bs_irc_ovl_table_t;

__attribute__((section(".ovl_header"), used))
const bs_irc_ovl_table_t g_irc_ovl_table = {
    {'I', 'R', 'C', 'O'},
    1u,
    3u, /* BS_OVL_IRC */
    bs_irc_nick_valid,
    bs_irc_channel_valid,
    bs_irc_build_nick,
    bs_irc_build_user,
    bs_irc_build_join,
    bs_irc_build_privmsg,
    bs_irc_build_pong,
    bs_irc_parse_line,
    bs_irc_log_init,
    bs_irc_log_push
};
