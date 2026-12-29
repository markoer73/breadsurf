/*
 * BreadSurf 64/128 - M6b Companion IRC.OVL, FEED.OVL & GEOS CVT Tests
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
#include "breadsurf/irc_client.h"

#include <stdio.h>
#include <string.h>

#define M6E_EXPECT(cond, msg)                                               \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_m6_extras_tests(void) {
  int failures = 0;
  char wire[256];
  bs_irc_msg_t msg;
  bs_irc_log_t log;
  bs_feed_doc_t feed;

  /* 1. IRC STRIDE abuse cases: CRLF smuggling, bad nick/channel, CTCP/DCC. */
  M6E_EXPECT(bs_irc_nick_valid("c64user") == 1u, "Valid IRC nick accepted");
  M6E_EXPECT(bs_irc_nick_valid("123bad") == 0u, "Digit-leading nick rejected");
  M6E_EXPECT(bs_irc_nick_valid("bad\r\nOPER") == 0u, "CRLF nick rejected");
  M6E_EXPECT(bs_irc_nick_valid("bad nick") == 0u, "Space in nick rejected");
  M6E_EXPECT(bs_irc_nick_valid("abcdefghijklmnopq") == 0u,
             ">16-char nick rejected");

  M6E_EXPECT(bs_irc_channel_valid("#c64") == 1u, "Valid #channel accepted");
  M6E_EXPECT(bs_irc_channel_valid("&local") == 1u, "Valid &channel accepted");
  M6E_EXPECT(bs_irc_channel_valid("noprefix") == 0u, "Missing prefix rejected");
  M6E_EXPECT(bs_irc_channel_valid("#a,b") == 0u, "Comma channel injection rejected");
  M6E_EXPECT(bs_irc_channel_valid("#a\r\nJOIN #b") == 0u, "CRLF channel rejected");

  M6E_EXPECT(bs_irc_build_privmsg("#c64", "hi\r\nQUIT :pwn", wire, sizeof(wire)) == 0u,
             "PRIVMSG CRLF smuggling rejected");
  M6E_EXPECT(bs_irc_build_privmsg("#c64", "\x01" "DCC SEND evil\x01", wire, sizeof(wire)) == 0u,
             "PRIVMSG CTCP/DCC rejected");
  M6E_EXPECT(bs_irc_build_nick("c64user", wire, sizeof(wire)) > 0u &&
                 strcmp(wire, "NICK c64user\r\n") == 0,
             "Valid NICK wire command");
  M6E_EXPECT(bs_irc_build_join("#commodore", wire, sizeof(wire)) > 0u &&
                 strcmp(wire, "JOIN #commodore\r\n") == 0,
             "Valid JOIN wire command");
  M6E_EXPECT(bs_irc_build_privmsg("#commodore", "Hello from C128!", wire,
                                  sizeof(wire)) > 0u &&
                 strcmp(wire, "PRIVMSG #commodore :Hello from C128!\r\n") == 0,
             "Valid PRIVMSG wire command");

  /* 2. IRC incoming parser: PING -> PONG, PRIVMSG sanitize, CTCP/DCC blocked. */
  M6E_EXPECT(bs_irc_parse_line("PING :irc.retro.net", &msg) == 1u &&
                 msg.kind == BS_IRC_MSG_PING &&
                 strcmp(msg.text, "irc.retro.net") == 0,
             "PING parsed cleanly");
  M6E_EXPECT(bs_irc_build_pong(msg.text, wire, sizeof(wire)) > 0u &&
                 strcmp(wire, "PONG :irc.retro.net\r\n") == 0,
             "PONG reply formatted cleanly");

  M6E_EXPECT(bs_irc_parse_line(":alice!u@h PRIVMSG #c64 :Hi \x1B[31mWorld\x0E!", &msg) == 1u &&
                 msg.kind == BS_IRC_MSG_PRIVMSG &&
                 strcmp(msg.sender, "alice") == 0 &&
                 strcmp(msg.target, "#c64") == 0 &&
                 strstr(msg.text, "\x1B") == NULL &&
                 strstr(msg.text, "Hi") != NULL &&
                 strstr(msg.text, "World") != NULL,
             "PRIVMSG strips ANSI CSI and PETSCII case-switch control bytes");

  M6E_EXPECT(bs_irc_parse_line(":eve!u@h PRIVMSG #c64 :\x01" "DCC SEND trojan.prg 1 2 3\x01", &msg) == 1u &&
                 msg.kind == BS_IRC_MSG_CTCP_BLOCKED,
             "Inbound CTCP/DCC blocked cleanly");

  /* Ring scrollback bounds */
  bs_irc_log_init(&log);
  {
    uint8_t i;
    for (i = 0u; i < 24u; ++i) {
      bs_irc_log_push(&log, "alice", "Test line");
    }
    M6E_EXPECT(log.count == BS_IRC_LOG_LINES,
               "IRC scrollback caps cleanly at BS_IRC_LOG_LINES");
  }

  /* 3. FEED.OVL STRIDE abuse cases & RSS/Atom/Bluesky/Mastodon parsing. */
  bs_feed_init(&feed);
  /* Abuse: javascript:/file:/data: links MUST fail closed (item skipped or link cleared). */
  M6E_EXPECT(bs_feed_parse_line(&feed, "ITEM|RSS|bad|XSS|javascript:alert(1)") == 0u,
             "FEED rejects javascript: link");
  M6E_EXPECT(bs_feed_parse_line(&feed, "ITEM|ATOM|bad|Local|file:///etc/passwd") == 0u,
             "FEED rejects file: link");
  M6E_EXPECT(bs_feed_parse_line(&feed, "ITEM|BSKY|bad|Data|data:text/html,hi") == 0u,
             "FEED rejects data: link");
  M6E_EXPECT(bs_feed_parse_line(&feed, "ITEM|MAST|bad|CRLF|https://ok.test/\r\nX:1") == 0u,
             "FEED rejects CRLF in URL");
  M6E_EXPECT(feed.count == 0u, "Zero hostile feed items admitted");

  /* Valid items across RSS, Atom, Bluesky, Mastodon */
  M6E_EXPECT(bs_feed_parse_line(&feed,
                                "ITEM|RSS|c64news|BreadSurf 128 Released|https://c64ermu.com/breadsurf") == 1u,
             "RSS feed line parsed");
  M6E_EXPECT(bs_feed_parse_line(&feed,
                                "ITEM|BSKY|@retro.bsky.social|C128 VDC 640x400i!|https://bsky.app/profile/retro") == 1u,
             "Bluesky feed line parsed");
  M6E_EXPECT(bs_feed_parse_line(&feed,
                                "ITEM|MAST|@c64@mastodon.social|Hi \x1B[31mSID\x0E Tune|https://mastodon.social/@c64/1") == 1u,
             "Mastodon feed line parsed and sanitized");
  M6E_EXPECT(feed.count == 3u &&
                 feed.items[0].source_kind == BS_FEED_SRC_RSS &&
                 feed.items[1].source_kind == BS_FEED_SRC_BLUESKY &&
                 feed.items[2].source_kind == BS_FEED_SRC_MASTODON &&
                 strstr(feed.items[2].title, "\x1B") == NULL,
             "Feed items store source kinds and sanitized titles");

  /* Compact XML <item> parser also rejects unsafe links */
  M6E_EXPECT(bs_feed_parse_xml_item(
                 &feed,
                 "<item><title>XML Item</title><link>https://c64ermu.com/retro</link></item>") == 1u &&
                 feed.count == 4u,
             "Compact RSS XML <item> parsed");
  M6E_EXPECT(bs_feed_parse_xml_item(
                 &feed,
                 "<item><title>Bad XML</title><link>javascript:x()</link></item>") == 0u &&
                 feed.count == 4u,
             "Compact RSS XML with javascript: link rejected");

  return failures;
}
