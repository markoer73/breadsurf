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

#include "breadsurf/web_client.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define EXPECT_TRUE(cond, msg)                                                 \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "  [FAIL] test_html: %s (line %d)\n", (msg), __LINE__);  \
      ++g_failures;                                                            \
    }                                                                          \
  } while (0)

static void parse_body(bs_page_doc_t *doc, const char *body,
                       const char *base_host, uint8_t base_https) {
  static bs_http_parser_t p;
  static const char hdr[] = "HTTP/1.0 200 OK\r\n\r\n";
  bs_http_parser_init(&p, doc, base_host, base_https);
  bs_http_parser_feed(&p, (const uint8_t *)hdr, (uint16_t)(sizeof(hdr) - 1u));
  bs_http_parser_feed(&p, (const uint8_t *)body, (uint16_t)strlen(body));
  bs_http_parser_finish(&p);
}

static uint8_t doc_contains(const bs_page_doc_t *doc, const char *needle) {
  uint8_t i;
  for (i = 0u; i < doc->line_count; ++i) {
    if (strstr(doc->lines[i], needle) != NULL) {
      return 1u;
    }
  }
  return 0u;
}

static void test_comments_and_unclosed_head(void) {
  static bs_page_doc_t doc;
  parse_body(&doc,
             "<!DOCTYPE html><html><head><title>Broken"
             "<body><p>A<!-- <b>x</b> a > b -->B</p>"
             "<p>Tail<!-- unclosed",
             "example.com", 0u);
  EXPECT_TRUE(doc_contains(&doc, "AB"), "HTML comment with nested > stripped");
  EXPECT_TRUE(doc_contains(&doc, "Tail"), "Text before unclosed comment kept");
  EXPECT_TRUE(!doc_contains(&doc, "unclosed"), "Unclosed comment not leaked");
}

static void test_supported_tags_and_tables(void) {
  static bs_page_doc_t doc;
  parse_body(&doc,
             "<html><body>"
             "<h1>Title</h1>"
             "<p><b>Bold</b> <i>Ital</i> <u>Und</u> <code>Code</code> "
             "<del>Old</del> <mark>Hi</mark></p>"
             "<p>2<sup>8</sup> H<sub>2</sub>O <q>Hi</q> <blink>B</blink> "
             "<marquee>M</marquee></p>"
             "<hr>"
             "<table><tr><th>A</th><th>B</th></tr>"
             "<tr><td>1</td><td>2</td></tr></table>"
             "<blockquote>Quote</blockquote>"
             "<p><img src=\"/a.png\" alt=\"Logo\"> <img src=\"/b.png\"></p>"
             "<p><audio></audio><video></video></p>"
             "</body></html>",
             "example.com", 0u);

  EXPECT_TRUE(doc_contains(&doc, "Title"), "h1 rendered");
  EXPECT_TRUE(doc_contains(&doc, "\x11" "Bold" "\x10"), "b emits BS_STY_BOLD byte");
  EXPECT_TRUE(doc_contains(&doc, "\x12" "Ital" "\x10"), "i emits BS_STY_ITALIC byte");
  EXPECT_TRUE(doc_contains(&doc, "\x14" "Und" "\x10"), "u emits BS_STY_UNDERLINE byte");
  EXPECT_TRUE(doc_contains(&doc, "\x01" "Code" "\x01"), "code emits BS_STY_CODE_BYTE");
  EXPECT_TRUE(doc_contains(&doc, "\x18" "Old" "\x10"), "del emits BS_STY_STRIKE byte");
  EXPECT_TRUE(doc_contains(&doc, "\x02" "Hi"), "mark emits BS_STY_MARK_BYTE");
  EXPECT_TRUE(doc_contains(&doc, "2^8"), "sup rendered");
  EXPECT_TRUE(doc_contains(&doc, "H_2O"), "sub rendered");
  EXPECT_TRUE(doc_contains(&doc, "\"Hi\""), "q rendered");
  EXPECT_TRUE(doc_contains(&doc, "----"), "hr rendered");
  EXPECT_TRUE(doc_contains(&doc, "A | B"), "th cells separated by |");
  EXPECT_TRUE(doc_contains(&doc, "1 | 2"), "td cells separated by |");
  EXPECT_TRUE(doc_contains(&doc, "| Quote"), "blockquote prefixed");
  EXPECT_TRUE(doc_contains(&doc, "[IMG: Logo]"), "img alt rendered");
  EXPECT_TRUE(doc_contains(&doc, "[IMG]"), "img without alt rendered");
  EXPECT_TRUE(doc_contains(&doc, "[AUDIO]"), "audio fallback rendered");
  EXPECT_TRUE(doc_contains(&doc, "[VIDEO]"), "video fallback rendered");
}

static void test_rich_style_wrap_bgcolor_and_stride_abuse(void) {
  static bs_page_doc_t doc;
  static bs_http_parser_t p;
  static const char hdr[] = "HTTP/1.0 200 OK\r\n\r\n";
  uint8_t i;

  /* 1. <body bgcolor="blue"> sets doc.page_bg = 6 (VIC-II Blue). */
  parse_body(&doc, "<html><body bgcolor=\"blue\"><p>Blue BG</p></body></html>",
             "example.com", 0u);
  EXPECT_TRUE(doc.page_bg == 6u, "<body bgcolor=\"blue\"> sets page_bg=6");

  /* 2. <body style="background-color:#ffffff"> sets doc.page_bg = 1 (White). */
  parse_body(&doc,
             "<html><body style=\"background-color:#ffffff\"><p>Light</p></body></html>",
             "example.com", 0u);
  EXPECT_TRUE(doc.page_bg == 1u, "<body style=background-color:#ffffff> sets page_bg=1");

  /* 3. Wrap-continuation re-emits active style byte at col 0 of wrapped line. */
  parse_body(&doc,
             "<html><body><p><b><i>"
             "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789WrappedBoldItalic"
             "</i></b></p></body></html>",
             "example.com", 0u);
  EXPECT_TRUE(doc.line_count >= 2u, "Long styled line wraps across >= 2 lines");
  EXPECT_TRUE((uint8_t)doc.lines[0][0] == (BS_STY_MASK_BASE | BS_STY_BOLD | BS_STY_ITALIC),
              "Line 0 starts with BOLD|ITALIC style byte");
  EXPECT_TRUE((uint8_t)doc.lines[1][0] == (BS_STY_MASK_BASE | BS_STY_BOLD | BS_STY_ITALIC),
              "Wrapped line 1 re-emits BOLD|ITALIC at col 0 for scrolling/cache");

  /* 4. STRIDE BTM-002 Abuse: raw wire control bytes & low numeric entities
   *    cannot spoof style codes 0x01/0x02/0x10..0x1F. */
  bs_http_parser_init(&p, &doc, "evil.example", 0u);
  bs_http_parser_feed(&p, (const uint8_t *)hdr, (uint16_t)(sizeof(hdr) - 1u));
  {
    const uint8_t spoof[] = "<p>A\x11\x01\x02\x1F" "B&#17;&#x01;&#2;C</p>";
    bs_http_parser_feed(&p, spoof, (uint16_t)(sizeof(spoof) - 1u));
  }
  bs_http_parser_finish(&p);
  EXPECT_TRUE(doc.line_count >= 1u, "Spoof payload produces a line");
  for (i = 0u; doc.lines[0][i] != '\0'; ++i) {
    EXPECT_TRUE((uint8_t)doc.lines[0][i] >= 0x20u,
                "Raw wire/entity control bytes stripped before style emitter");
  }

  /* 5. STRIDE BTM-002 Abuse: 20-level deep nesting clamps safely & stray
   *    closing tags never underflow depth counters. */
  parse_body(&doc,
             "<html><body><p>"
             "</b></i></u></s></code></mark>"
             "<b><b><b><b><b><b><b><b><b><b><b><b><b><b><b><b><b><b><b><b>"
             "Deep</b></b></b></b></b></b></b></b></b></b></b></b></b></b></b>"
             "Normal</b></p></body></html>",
             "example.com", 0u);
  EXPECT_TRUE(doc_contains(&doc, "\x11" "Deep" "\x10" "Normal"),
              "Clamped depth (15) + 15 closes restores normal style cleanly");
}

static void test_entities_links_and_unsupported_tags(void) {
  static bs_page_doc_t doc;
  parse_body(&doc,
             "<html><body>"
             "<script src=\"/x.js\"/>"
             "<script>LEAK_JS</script><style>LEAK_CSS</style>"
             "<noscript>LEAK_NS</noscript><svg><text>LEAK_SVG</text></svg>"
             "<iframe>LEAK_IF</iframe><template>LEAK_TPL</template>"
             "<canvas>LEAK_CV</canvas><object>LEAK_OBJ</object>"
             "<x-custom>CustomOK</x-custom><dialog>DlgOK</dialog>"
             "<p>AT&T &#64; &#x2A; &amp;</p>"
             "<p><a href=\"//en.wikipedia.org/wiki/C64\">Wiki</a></p>"
             "<p><a href=\"javascript:alert(1)\">BadJS</a></p>"
             "<p><a href=\"data:text/html,x\">BadData</a></p>"
             "</body></html>",
             "c64ermu.com", 1u);

  EXPECT_TRUE(doc_contains(&doc, "CustomOK"), "Unknown custom tag preserves text");
  EXPECT_TRUE(doc_contains(&doc, "DlgOK"), "Unsupported HTML5 tag preserves text");
  EXPECT_TRUE(doc_contains(&doc, "AT&T @ * &"), "Bare ampersand + numeric/hex entities");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_JS"), "script suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_CSS"), "style suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_NS"), "noscript suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_SVG"), "svg suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_IF"), "iframe suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_TPL"), "template suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_CV"), "canvas suppressed");
  EXPECT_TRUE(!doc_contains(&doc, "LEAK_OBJ"), "object suppressed");
  EXPECT_TRUE(doc.link_count == 1u, "Only safe link recorded");
  EXPECT_TRUE(strcmp(doc.links[0].href, "https://en.wikipedia.org/wiki/C64") == 0,
              "Protocol-relative // URL resolved cleanly");
}

static void test_interrupted_doc_states_and_overflow_abuse(void) {
  static bs_page_doc_t doc;
  uint8_t i;

  /* 1. Empty doc interrupted -> clean card with URL & reload hint */
  bs_doc_clear(&doc);
  bs_doc_mark_interrupted(&doc, "https://example.com/slow", 0u);
  EXPECT_TRUE(doc.interrupted == 1u && doc.loaded == 1u,
              "Empty interrupted doc sets flags");
  EXPECT_TRUE(doc_contains(&doc, "Interrupted"), "Empty card mentions Interrupted");
  EXPECT_TRUE(doc_contains(&doc, "https://example.com/slow"), "Empty card shows URL");
  EXPECT_TRUE(doc_contains(&doc, "[R]") && doc_contains(&doc, "[L]"),
              "Empty card shows [R] and [L] hints");

  /* 2. Partial doc interrupted -> keeps lines & shifts links by +2 */
  bs_doc_clear(&doc);
  bs_doc_append_line(&doc, "Line 0", 1u);
  bs_doc_append_line(&doc, "[1] Link", 3u);
  bs_doc_append_line(&doc, "Line 2", 1u);
  doc.links[0].line = 1u;
  strcpy(doc.links[0].href, "https://example.com/next");
  doc.link_count = 1u;
  bs_doc_mark_interrupted(&doc, "https://example.com/part", 1u);
  EXPECT_TRUE(doc.interrupted == 1u && doc.loaded == 1u,
              "Partial interrupted doc sets flags");
  EXPECT_TRUE(doc.line_count == 5u, "Partial doc inserts 2-row banner");
  EXPECT_TRUE(strstr(doc.lines[0], "interrupted") != NULL,
              "Row 0 banner mentions interrupted");
  EXPECT_TRUE(strcmp(doc.lines[2], "Line 0") == 0, "Old line 0 shifted to 2");
  EXPECT_TRUE(strcmp(doc.lines[4], "Line 2") == 0, "Old line 2 shifted to 4");
  EXPECT_TRUE(doc.link_count == 1u && doc.links[0].line == 3u,
              "Link line index shifted from 1 to 3");

  /* 3. Abuse: full doc with link at last line clamps safely & drops overflow link */
  bs_doc_clear(&doc);
  for (i = 0u; i < BS_PAGE_MAX_LINES; ++i) {
    bs_doc_append_line(&doc, "Row", 1u);
  }
  doc.links[0].line = 0u;
  strcpy(doc.links[0].href, "https://example.com/keep");
  doc.links[1].line = (uint8_t)(BS_PAGE_MAX_LINES - 1u);
  strcpy(doc.links[1].href, "https://example.com/drop");
  doc.link_count = 2u;
  bs_doc_mark_interrupted(&doc, "https://example.com/full", 0u);
  EXPECT_TRUE(doc.line_count == BS_PAGE_MAX_LINES,
              "Full doc line_count clamped to BS_PAGE_MAX_LINES");
  EXPECT_TRUE(doc.link_count == 1u && doc.links[0].line == 2u,
              "Overflowed link dropped and surviving link shifted");
}

int run_html_tests(void) {
  g_failures = 0;
  test_comments_and_unclosed_head();
  test_supported_tags_and_tables();
  test_rich_style_wrap_bgcolor_and_stride_abuse();
  test_entities_links_and_unsupported_tags();
  test_interrupted_doc_states_and_overflow_abuse();
  if (g_failures == 0) {
    printf("  [OK] test_html\n");
  }
  return g_failures;
}
