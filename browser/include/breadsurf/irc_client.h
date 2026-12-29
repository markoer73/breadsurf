/*
 * BreadSurf 64/128 - Hardened RFC 1459 Retro IRC Client Overlay (IRC.OVL)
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
 * @file irc_client.h
 * @brief Clean-room RFC 1459 IRC parser, command formatter, and bounded
 *        scrollback ring for IRC.OVL (BTM-001/BTM-002 hardened: blocks CRLF
 *        smuggling, CTCP/DCC payloads, ANSI CSI, and PETSCII case switches).
 */

#ifndef BREADSURF_IRC_CLIENT_H
#define BREADSURF_IRC_CLIENT_H

#include <stdint.h>

#define BS_IRC_NICK_MAX    16u
#define BS_IRC_CHAN_MAX    32u
#define BS_IRC_TEXT_MAX    80u
#define BS_IRC_LOG_LINES   16u
#define BS_IRC_LOG_COLS    40u

typedef enum {
  BS_IRC_MSG_OTHER = 0,
  BS_IRC_MSG_PING,
  BS_IRC_MSG_PRIVMSG,
  BS_IRC_MSG_NOTICE,
  BS_IRC_MSG_JOIN,
  BS_IRC_MSG_PART,
  BS_IRC_MSG_NUMERIC,
  BS_IRC_MSG_CTCP_BLOCKED
} bs_irc_msg_kind_t;

typedef struct {
  bs_irc_msg_kind_t kind;
  uint16_t numeric;
  char sender[BS_IRC_NICK_MAX + 1u];
  char target[BS_IRC_CHAN_MAX + 1u];
  char text[BS_IRC_TEXT_MAX + 1u];
} bs_irc_msg_t;

typedef struct {
  uint8_t count;
  uint8_t head;
  char lines[BS_IRC_LOG_LINES][BS_IRC_LOG_COLS + 1u];
} bs_irc_log_t;

/** @brief Validate an RFC 1459 nickname (1..16 chars, no CRLF/controls/spaces). */
uint8_t bs_irc_nick_valid(const char *nick);

/** @brief Validate an IRC channel name (# or & prefix, 2..32 chars, no commas/CRLF). */
uint8_t bs_irc_channel_valid(const char *chan);

/** @brief Build "NICK <nick>\r\n". Returns length or 0 on invalid input. */
uint16_t bs_irc_build_nick(const char *nick, char *out, uint16_t out_max);

/** @brief Build "USER <nick> 0 * :BreadSurf\r\n". Returns length or 0. */
uint16_t bs_irc_build_user(const char *nick, char *out, uint16_t out_max);

/** @brief Build "JOIN <chan>\r\n". Returns length or 0 on invalid channel. */
uint16_t bs_irc_build_join(const char *chan, char *out, uint16_t out_max);

/** @brief Build "PRIVMSG <target> :<text>\r\n", rejecting CRLF & CTCP (\x01). */
uint16_t bs_irc_build_privmsg(const char *target, const char *text,
                              char *out, uint16_t out_max);

/** @brief Build "PONG :<token>\r\n" with strict control-char rejection. */
uint16_t bs_irc_build_pong(const char *token, char *out, uint16_t out_max);

/**
 * @brief Parse one incoming RFC 1459 line into @p out.
 *
 * Strips ANSI CSI escapes, control bytes, and PETSCII case switches; marks
 * CTCP/DCC (\x01) PRIVMSGs as BS_IRC_MSG_CTCP_BLOCKED (zero auto-reply).
 */
uint8_t bs_irc_parse_line(const char *line, bs_irc_msg_t *out);

/** @brief Initialize bounded 16-line IRC scrollback ring. */
void bs_irc_log_init(bs_irc_log_t *log);

/** @brief Append "<sender>: <text>" (sanitized & clamped) to scrollback ring. */
void bs_irc_log_push(bs_irc_log_t *log, const char *sender, const char *text);

#endif /* BREADSURF_IRC_CLIENT_H */
