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

#include "breadsurf/irc_client.h"

#include <stddef.h>
#include <string.h>

static uint8_t is_alpha(uint8_t c) {
  return (uint8_t)((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'));
}

static uint8_t is_special(uint8_t c) {
  return (uint8_t)(c == '[' || c == ']' || c == '\\' || c == '^' ||
                   c == '_' || c == '{' || c == '|' || c == '}');
}

static uint8_t has_unsafe_wire_char(const char *s, uint16_t max_len) {
  uint16_t i = 0u;
  if (s == NULL || s[0] == '\0') {
    return 1u;
  }
  while (s[i] != '\0') {
    uint8_t c = (uint8_t)s[i];
    if (i >= max_len || c < 0x20u || c >= 0x7Fu) {
      return 1u;
    }
    ++i;
  }
  return 0u;
}

static uint16_t append_s(char *out, uint16_t pos, uint16_t max_len,
                         const char *src) {
  while (*src != '\0') {
    if ((uint16_t)(pos + 1u) >= max_len) {
      return 0xFFFFu;
    }
    out[pos++] = *src++;
  }
  out[pos] = '\0';
  return pos;
}

static void sanitize_text(const char *src, char *dst, uint8_t max_len) {
  uint8_t d = 0u;
  if (src == NULL || dst == NULL || max_len == 0u) {
    return;
  }
  while (*src != '\0' && d < max_len) {
    uint8_t c = (uint8_t)*src++;
    if (c == 0x1Bu) {
      /* Strip ANSI CSI sequence ESC [ ... final_byte(0x40..0x7E). */
      if (*src == '[') {
        ++src;
        while (*src != '\0') {
          uint8_t e = (uint8_t)*src++;
          if (e >= 0x40u && e <= 0x7Eu) {
            break;
          }
        }
      }
      continue;
    }
    if (c == 0x0Du || c == 0x0Au) {
      break;
    }
    if (c >= 0x20u && c <= 0x7Eu) {
      dst[d++] = (char)c;
    }
  }
  dst[d] = '\0';
}

uint8_t bs_irc_nick_valid(const char *nick) {
  uint8_t i;
  if (nick == NULL || nick[0] == '\0') {
    return 0u;
  }
  if (!is_alpha((uint8_t)nick[0]) && !is_special((uint8_t)nick[0])) {
    return 0u;
  }
  for (i = 1u; nick[i] != '\0'; ++i) {
    uint8_t c = (uint8_t)nick[i];
    if (i >= BS_IRC_NICK_MAX) {
      return 0u;
    }
    if (!is_alpha(c) && !(c >= '0' && c <= '9') && !is_special(c) &&
        c != '-') {
      return 0u;
    }
  }
  return 1u;
}

uint8_t bs_irc_channel_valid(const char *chan) {
  uint8_t i;
  if (chan == NULL || (chan[0] != '#' && chan[0] != '&') || chan[1] == '\0') {
    return 0u;
  }
  for (i = 1u; chan[i] != '\0'; ++i) {
    uint8_t c = (uint8_t)chan[i];
    if (i >= BS_IRC_CHAN_MAX) {
      return 0u;
    }
    if (c <= 0x20u || c >= 0x7Fu || c == ',' || c == ':') {
      return 0u;
    }
  }
  return 1u;
}

uint16_t bs_irc_build_nick(const char *nick, char *out, uint16_t out_max) {
  uint16_t p = 0u;
  if (!bs_irc_nick_valid(nick) || out == NULL || out_max < 8u) {
    return 0u;
  }
  p = append_s(out, p, out_max, "NICK ");
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, nick);
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, "\r\n");
  return (p == 0xFFFFu) ? 0u : p;
}

uint16_t bs_irc_build_user(const char *nick, char *out, uint16_t out_max) {
  uint16_t p = 0u;
  if (!bs_irc_nick_valid(nick) || out == NULL || out_max < 24u) {
    return 0u;
  }
  p = append_s(out, p, out_max, "USER ");
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, nick);
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, " 0 * :BreadSurf\r\n");
  return (p == 0xFFFFu) ? 0u : p;
}

uint16_t bs_irc_build_join(const char *chan, char *out, uint16_t out_max) {
  uint16_t p = 0u;
  if (!bs_irc_channel_valid(chan) || out == NULL || out_max < 10u) {
    return 0u;
  }
  p = append_s(out, p, out_max, "JOIN ");
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, chan);
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, "\r\n");
  return (p == 0xFFFFu) ? 0u : p;
}

uint16_t bs_irc_build_privmsg(const char *target, const char *text,
                              char *out, uint16_t out_max) {
  uint16_t p = 0u;
  if (out == NULL || out_max < 16u) {
    return 0u;
  }
  if (!bs_irc_channel_valid(target) && !bs_irc_nick_valid(target)) {
    return 0u;
  }
  if (has_unsafe_wire_char(text, 200u)) {
    return 0u;
  }
  p = append_s(out, p, out_max, "PRIVMSG ");
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, target);
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, " :");
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, text);
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, "\r\n");
  return (p == 0xFFFFu) ? 0u : p;
}

uint16_t bs_irc_build_pong(const char *token, char *out, uint16_t out_max) {
  uint16_t p = 0u;
  if (out == NULL || out_max < 10u || has_unsafe_wire_char(token, 64u)) {
    return 0u;
  }
  p = append_s(out, p, out_max, "PONG :");
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, token);
  if (p == 0xFFFFu) return 0u;
  p = append_s(out, p, out_max, "\r\n");
  return (p == 0xFFFFu) ? 0u : p;
}

uint8_t bs_irc_parse_line(const char *line, bs_irc_msg_t *out) {
  const char *p = line;
  char cmd[12];
  uint8_t ci = 0u;
  if (line == NULL || out == NULL || line[0] == '\0') {
    return 0u;
  }
  memset(out, 0, sizeof(*out));

  /* Optional :prefix (nick!user@host or server) */
  if (*p == ':') {
    uint8_t si = 0u;
    ++p;
    while (*p != '\0' && *p != ' ' && *p != '\r' && *p != '\n') {
      if (*p == '!' || *p == '@') {
        while (*p != '\0' && *p != ' ' && *p != '\r' && *p != '\n') {
          ++p;
        }
        break;
      }
      if (si < BS_IRC_NICK_MAX && (uint8_t)*p >= 0x20u && (uint8_t)*p <= 0x7Eu) {
        out->sender[si++] = *p;
      }
      ++p;
    }
    out->sender[si] = '\0';
    while (*p == ' ') ++p;
  }

  /* Command token */
  while (*p != '\0' && *p != ' ' && *p != '\r' && *p != '\n') {
    if (ci < 11u) {
      char c = *p;
      if (c >= 'a' && c <= 'z') c = (char)(c - 32);
      cmd[ci++] = c;
    }
    ++p;
  }
  cmd[ci] = '\0';
  if (ci == 0u) {
    return 0u;
  }
  while (*p == ' ') ++p;

  if (strcmp(cmd, "PING") == 0) {
    out->kind = BS_IRC_MSG_PING;
    if (*p == ':') ++p;
    sanitize_text(p, out->text, BS_IRC_TEXT_MAX);
    return (out->text[0] != '\0') ? 1u : 0u;
  }

  /* First parameter (target) if not starting with ':' */
  if (*p != ':' && *p != '\0' && *p != '\r' && *p != '\n') {
    uint8_t ti = 0u;
    while (*p != '\0' && *p != ' ' && *p != '\r' && *p != '\n') {
      if (ti < BS_IRC_CHAN_MAX && (uint8_t)*p >= 0x20u && (uint8_t)*p <= 0x7Eu) {
        out->target[ti++] = *p;
      }
      ++p;
    }
    out->target[ti] = '\0';
    while (*p == ' ') ++p;
  }

  /* Trailing payload after ':' */
  if (*p == ':') {
    ++p;
    /* Block inbound CTCP/DCC (\x01) payloads cleanly with zero auto-reply. */
    if ((uint8_t)*p == 0x01u) {
      out->kind = BS_IRC_MSG_CTCP_BLOCKED;
      strcpy(out->text, "[CTCP/DCC blocked]");
      return 1u;
    }
    sanitize_text(p, out->text, BS_IRC_TEXT_MAX);
  } else {
    sanitize_text(p, out->text, BS_IRC_TEXT_MAX);
  }

  if (strcmp(cmd, "PRIVMSG") == 0) {
    out->kind = BS_IRC_MSG_PRIVMSG;
  } else if (strcmp(cmd, "NOTICE") == 0) {
    out->kind = BS_IRC_MSG_NOTICE;
  } else if (strcmp(cmd, "JOIN") == 0) {
    out->kind = BS_IRC_MSG_JOIN;
  } else if (strcmp(cmd, "PART") == 0) {
    out->kind = BS_IRC_MSG_PART;
  } else if (ci == 3u && cmd[0] >= '0' && cmd[0] <= '9' &&
             cmd[1] >= '0' && cmd[1] <= '9' &&
             cmd[2] >= '0' && cmd[2] <= '9') {
    out->kind = BS_IRC_MSG_NUMERIC;
    out->numeric = (uint16_t)((cmd[0] - '0') * 100u + (cmd[1] - '0') * 10u +
                              (cmd[2] - '0'));
  } else {
    out->kind = BS_IRC_MSG_OTHER;
  }
  return 1u;
}

void bs_irc_log_init(bs_irc_log_t *log) {
  if (log != NULL) {
    memset(log, 0, sizeof(*log));
  }
}

void bs_irc_log_push(bs_irc_log_t *log, const char *sender, const char *text) {
  uint8_t slot;
  uint8_t pos = 0u;
  char *dst;
  if (log == NULL) {
    return;
  }
  slot = log->head;
  dst = log->lines[slot];
  if (sender != NULL && sender[0] != '\0') {
    while (*sender != '\0' && pos < 12u) {
      if ((uint8_t)*sender >= 0x20u && (uint8_t)*sender <= 0x7Eu) {
        dst[pos++] = *sender;
      }
      ++sender;
    }
    if (pos + 2u < BS_IRC_LOG_COLS) {
      dst[pos++] = ':';
      dst[pos++] = ' ';
    }
  }
  sanitize_text(text, dst + pos, (uint8_t)(BS_IRC_LOG_COLS - pos));
  log->head = (uint8_t)((log->head + 1u) % BS_IRC_LOG_LINES);
  if (log->count < BS_IRC_LOG_LINES) {
    ++log->count;
  }
}
