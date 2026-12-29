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

#include "breadsurf/c64_hw.h"
#include "breadsurf/web_m4.h"

#include <stdio.h>
#include <string.h>

static int g_m4_fail = 0;

#define M4_CHECK(cond, msg)                                                  \
  do {                                                                       \
    if (!(cond)) {                                                           \
      fprintf(stderr, "[M4 FAIL] %s (line %d)\n", (msg), __LINE__);          \
      ++g_m4_fail;                                                           \
    }                                                                        \
  } while (0)

static void test_css_colors_and_inline_style(void) {
  uint8_t c = 0xFFu;
  uint8_t fg = 0u, has_fg = 0u, bg = 0u, has_bg = 0u;

  M4_CHECK(bs_css_parse_color("#000", &c) && c == BS_COLOR_BLACK, "#000 -> black");
  M4_CHECK(bs_css_parse_color("#fff", &c) && c == BS_COLOR_WHITE, "#fff -> white");
  M4_CHECK(bs_css_parse_color("#ffff00", &c) && c == BS_COLOR_YELLOW, "#ffff00 -> yellow");
  M4_CHECK(bs_css_parse_color("#0000aa", &c) && c == BS_COLOR_BLUE, "#0000aa -> blue");
  M4_CHECK(bs_css_parse_color("CYAN", &c) && c == BS_COLOR_CYAN, "named CYAN");
  M4_CHECK(bs_css_parse_color("orange", &c) && c == BS_COLOR_ORANGE, "named orange");
  M4_CHECK(bs_css_parse_color("notacolor", &c) == 0u, "invalid color rejected");
  M4_CHECK(bs_css_parse_color("#12345", &c) == 0u, "malformed hex rejected");

  M4_CHECK(bs_css_parse_inline_style("color: yellow; background-color: blue;",
                                     &fg, &has_fg, &bg, &has_bg),
           "inline style parsed");
  M4_CHECK(has_fg && fg == BS_COLOR_YELLOW && has_bg && bg == BS_COLOR_BLUE,
           "fg=yellow bg=blue");

  /* Contrast guard: identical fg & bg bumped apart. */
  M4_CHECK(bs_css_parse_inline_style("color:#000;background-color:#000",
                                     &fg, &has_fg, &bg, &has_bg),
           "same fg/bg style parsed");
  M4_CHECK(has_fg && has_bg && fg != bg, "contrast guard enforces fg != bg");
}

static void test_anchors(void) {
  bs_anchor_table_t t;
  uint8_t line = 0xFFu;
  uint8_t i;

  bs_anchor_clear(&t);
  for (i = 0u; i < BS_M4_MAX_ANCHORS; ++i) {
    char nm[8];
    nm[0] = 's';
    nm[1] = (char)('0' + i);
    nm[2] = '\0';
    M4_CHECK(bs_anchor_add(&t, nm, (uint8_t)(i + 2u)) == 1u, "anchor added");
  }
  M4_CHECK(bs_anchor_add(&t, "overflow", 20u) == 0u, "anchor cap enforced");
  M4_CHECK(bs_anchor_find(&t, "#S3", &line) == 1u && line == 5u,
           "case-insensitive #S3 lookup");
  M4_CHECK(bs_anchor_find(&t, "s0", &line) == 1u && line == 2u,
           "lookup without leading #");
  M4_CHECK(bs_anchor_find(&t, "#missing", &line) == 0u, "missing anchor returns 0");
}

static void test_meta_refresh_and_abuse_cases(void) {
  bs_meta_refresh_t mr;

  M4_CHECK(bs_meta_refresh_parse("5; url=/next.html", "c64ermu.com", 1u, 0u, &mr),
           "relative meta refresh accepted");
  M4_CHECK(mr.delay_sec == 5u && mr.hops == 1u &&
               strcmp(mr.url, "https://c64ermu.com/next.html") == 0,
           "resolved relative https URL");

  M4_CHECK(bs_meta_refresh_parse("999; URL=http://c64ermu.com/a", "c64ermu.com", 0u, 1u, &mr),
           "excessive delay clamped");
  M4_CHECK(mr.delay_sec == BS_M4_META_MAX_DELAY, "delay clamped to 60s");

  /* BTM-001/BTM-002 abuse cases */
  M4_CHECK(bs_meta_refresh_parse("0;url=javascript:alert(1)", "c64ermu.com", 1u, 0u, &mr) == 0u,
           "javascript: blocked");
  M4_CHECK(bs_meta_refresh_parse("0;url=file:///etc/passwd", "c64ermu.com", 1u, 0u, &mr) == 0u,
           "file: blocked");
  M4_CHECK(bs_meta_refresh_parse("0;url=data:text/html,x", "c64ermu.com", 1u, 0u, &mr) == 0u,
           "data: blocked");
  M4_CHECK(bs_meta_refresh_parse("0;url=/ok\r\nEvil: 1", "c64ermu.com", 1u, 0u, &mr) == 0u,
           "CRLF blocked");
  M4_CHECK(bs_meta_refresh_parse("1;url=/loop", "c64ermu.com", 1u, BS_M4_META_MAX_HOPS, &mr) == 0u,
           "hop limit blocks infinite redirect loop");
}

static void test_frameset_and_abuse_cases(void) {
  bs_frame_list_t fl;
  uint8_t i;

  bs_frames_clear(&fl);
  M4_CHECK(bs_frames_add(&fl, "Nav", "/nav.html", "c64ermu.com", 1u) == 1u,
           "valid frame accepted");
  M4_CHECK(bs_frames_add(&fl, "Evil", "javascript:x", "c64ermu.com", 1u) == 0u,
           "javascript frame rejected");
  M4_CHECK(bs_frames_add(&fl, "Local", "file:///a", "c64ermu.com", 1u) == 0u,
           "file frame rejected");
  for (i = 1u; i < BS_M4_MAX_FRAMES; ++i) {
    M4_CHECK(bs_frames_add(&fl, "F", "/f.html", "c64ermu.com", 1u) == 1u,
             "frame slot accepted");
  }
  M4_CHECK(bs_frames_add(&fl, "Extra", "/e.html", "c64ermu.com", 1u) == 0u,
           "frame cap at 4 enforced");
}

static void test_blink_and_marquee(void) {
  char slice[32];
  char slice2[32];

  M4_CHECK(bs_blink_visible(0u) == 1u, "blink on at frame 0");
  M4_CHECK(bs_blink_visible(25u) == 0u, "blink off at frame 25");
  M4_CHECK(bs_blink_visible(50u) == 1u, "blink on at frame 50");

  bs_marquee_slice("HELLO BREADSURF 64 WORLD!", 0u, 10u, slice, sizeof(slice));
  bs_marquee_slice("HELLO BREADSURF 64 WORLD!", 20u, 10u, slice2, sizeof(slice2));
  M4_CHECK(strlen(slice) == 10u && strcmp(slice, slice2) != 0,
           "marquee scrolls window across ticks");

  bs_marquee_slice("HI", 10u, 10u, slice, sizeof(slice));
  M4_CHECK(strcmp(slice, "HI") == 0, "short marquee stays intact");
}

static void test_view_source_capture(void) {
  bs_source_buf_t sb;
  char line[48];
  const char *html = "<html>\r\n<body>\x01Hi</body>\n</html>";
  uint8_t pad[512];

  bs_source_clear(&sb);
  bs_source_append(&sb, (const uint8_t *)html, (uint16_t)strlen(html));
  M4_CHECK(bs_source_extract_line(&sb, 0u, 38u, line, sizeof(line)) == 1u &&
               strcmp(line, "<html>") == 0,
           "line 0 extracted cleanly");
  M4_CHECK(bs_source_extract_line(&sb, 1u, 38u, line, sizeof(line)) == 1u &&
               strcmp(line, "<body>Hi</body>") == 0,
           "control byte stripped on line 1");
  M4_CHECK(bs_source_extract_line(&sb, 2u, 38u, line, sizeof(line)) == 1u &&
               strcmp(line, "</html>") == 0,
           "line 2 extracted cleanly");
  M4_CHECK(bs_source_extract_line(&sb, 3u, 38u, line, sizeof(line)) == 0u,
           "past EOF returns 0");

  /* Enforce strict BS_M4_SOURCE_CAP truncation. */
  memset(pad, 'A', sizeof(pad));
  bs_source_clear(&sb);
  while (!sb.truncated) {
    bs_source_append(&sb, pad, sizeof(pad));
  }
  M4_CHECK(sb.len == BS_M4_SOURCE_CAP && sb.truncated == 1u,
           "View Source strictly capped");
}

static void test_image_accept_and_payload_validation(void) {
  uint8_t req[256];
  uint8_t dummy[16];
  uint16_t rlen;

  memset(dummy, 0, sizeof(dummy));
  M4_CHECK(strcmp(bs_img_accept_header(BS_IMG_MODE_KOALA), "image/x-c64-koala") == 0,
           "koala accept header");
  M4_CHECK(strcmp(bs_img_accept_header(BS_IMG_MODE_HIRES), "image/x-c64-hires") == 0,
           "hires accept header");

  M4_CHECK(bs_img_validate_payload(BS_IMG_MODE_KOALA, dummy, BS_KOALA_IMG_BYTES) == 1u,
           "exact koala size accepted");
  M4_CHECK(bs_img_validate_payload(BS_IMG_MODE_KOALA, dummy, BS_KOALA_IMG_BYTES - 1u) == 0u,
           "short koala rejected");
  M4_CHECK(bs_img_validate_payload(BS_IMG_MODE_HIRES, dummy, BS_HIRES_IMG_BYTES) == 1u,
           "exact hires size accepted");
  M4_CHECK(bs_img_validate_payload(BS_IMG_MODE_HIRES, dummy, BS_HIRES_IMG_BYTES + 1u) == 0u,
           "oversized hires rejected");
  M4_CHECK(bs_img_validate_payload(BS_IMG_MODE_KOALA, NULL, BS_KOALA_IMG_BYTES) == 0u,
           "NULL image rejected");

  rlen = bs_http_build_accept_request("c64ermu.com", "/__c64img/0123456789abcdef",
                                      0u, "image/x-c64-koala", req, sizeof(req));
  M4_CHECK(rlen > 0u && strstr((const char *)req, "Accept: image/x-c64-koala\r\n") != NULL,
           "Accept header emitted");

  /* BTM-001: CRLF injection in Accept header rejected. */
  rlen = bs_http_build_accept_request("c64ermu.com", "/x", 0u,
                                      "image/x-c64-koala\r\nHost: evil", req, sizeof(req));
  M4_CHECK(rlen == 0u, "CRLF inside Accept rejected");
}

int run_m4_tests(void) {
  g_m4_fail = 0;
  test_css_colors_and_inline_style();
  test_anchors();
  test_meta_refresh_and_abuse_cases();
  test_frameset_and_abuse_cases();
  test_blink_and_marquee();
  test_view_source_capture();
  test_image_accept_and_payload_validation();
  return g_m4_fail;
}
