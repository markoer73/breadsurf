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

#include "breadsurf/bs_clip.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/web_client.h"

#include <stdio.h>
#include <string.h>

static int s_fail = 0;

#define EXPECT_EQ(a, b, msg)                                                   \
  do {                                                                         \
    if ((a) != (b)) {                                                          \
      fprintf(stderr, "FAIL [clip]: %s (got %ld, expected %ld)\n", (msg),      \
              (long)(a), (long)(b));                                           \
      ++s_fail;                                                                \
    }                                                                          \
  } while (0)

#define EXPECT_STREQ(a, b, msg)                                                \
  do {                                                                         \
    if (strcmp((a), (b)) != 0) {                                               \
      fprintf(stderr, "FAIL [clip]: %s (got '%s', expected '%s')\n", (msg),    \
              (a), (b));                                                       \
      ++s_fail;                                                                \
    }                                                                          \
  } while (0)

/* STRIDE abuse case: style control bytes (0x01, 0x02, 0x10..0x1F) and
 * oversized payloads must be stripped and bounded strictly to BS_CLIP_MAX-1. */
static void test_clip_sanitization_and_bounds(void) {
  char hostile[160];
  uint8_t i;
  bs_clip_clear();
  EXPECT_EQ(bs_clip_len(), 0u, "clip starts empty");

  hostile[0] = (char)0x11;  /* style byte */
  hostile[1] = 'h';
  hostile[2] = (char)0x01;  /* style reset */
  hostile[3] = 'i';
  hostile[4] = (char)0x07;  /* BEL */
  hostile[5] = '!';
  hostile[6] = (char)0x93;  /* CLR PETSCII */
  hostile[7] = '\0';
  EXPECT_EQ(bs_clip_set(hostile, 7u), 3u, "control & style bytes stripped");
  EXPECT_STREQ(bs_clip_get(), "hi!", "sanitized clip text");

  for (i = 0u; i < 150u; ++i) {
    hostile[i] = 'X';
  }
  hostile[150] = '\0';
  EXPECT_EQ(bs_clip_set(hostile, 150u), (uint8_t)(BS_CLIP_MAX - 1u),
            "oversized clip capped strictly at BS_CLIP_MAX-1");
  EXPECT_EQ(strlen(bs_clip_get()), BS_CLIP_MAX - 1u, "clip NUL-terminated");
}

/* Address bar mouse drag selection: delete, type-over, C=+C/X/V/A. */
static void test_edit_selection_delete_typeover_and_geos_hotkeys(void) {
  char buf[32];
  bs_edit_t ed;

  bs_clip_clear();
  strcpy(buf, "https://example.org/test");
  bs_edit_init(&ed, buf, sizeof(buf));
  EXPECT_EQ(ed.len, 24u, "init len");
  EXPECT_EQ(ed.cursor, 24u, "init cursor at end");
  EXPECT_EQ(bs_edit_has_sel(&ed), 0u, "init no sel");

  /* Drag-select "example" (indices 8..15), reverse drag 15 -> 8. */
  bs_edit_mouse_down(&ed, 15u);
  bs_edit_mouse_drag(&ed, 8u);
  bs_edit_mouse_up(&ed);
  EXPECT_EQ(bs_edit_has_sel(&ed), 1u, "has selection after reverse drag");

  /* GEOS/C64-OS C=+C copies "example" into internal clipboard. */
  bs_edit_handle_key(&ed, BS_KEY_CBM_C);
  EXPECT_STREQ(bs_clip_get(), "example", "C=+C copied selected span");

  /* Type-over: typing 'c' replaces entire "example" selection with 'c'. */
  bs_edit_handle_key(&ed, 'C'); /* PETSCII 'C' -> ascii 'c' */
  EXPECT_STREQ(buf, "https://c.org/test", "type-over replaced selection");
  EXPECT_EQ(bs_edit_has_sel(&ed), 0u, "selection cleared after type-over");

  /* Drag-select ".org" (indices 9..13) and delete via INST/DEL. */
  bs_edit_mouse_down(&ed, 9u);
  bs_edit_mouse_drag(&ed, 13u);
  bs_edit_mouse_up(&ed);
  bs_edit_handle_key(&ed, BS_KEY_DEL);
  EXPECT_STREQ(buf, "https://c/test", "DEL removed selected span");

  /* Paste "example" at cursor via C=+V. */
  bs_edit_handle_key(&ed, BS_KEY_CBM_V);
  EXPECT_STREQ(buf, "https://cexample/test", "C=+V pasted clipboard at cursor");

  /* C=+A Select All + C=+X Cut clears buffer and fills clipboard. */
  bs_edit_handle_key(&ed, BS_KEY_CBM_A);
  EXPECT_EQ(bs_edit_has_sel(&ed), 1u, "C=+A selects all");
  bs_edit_handle_key(&ed, BS_KEY_CBM_X);
  EXPECT_STREQ(buf, "", "C=+X cut entire selected field");
  EXPECT_STREQ(bs_clip_get(), "https://cexample/test", "C=+X stored cut text");

  /* Abuse: pasting into tiny buffer must never overflow cap. */
  {
    char tiny[8];
    bs_edit_t ted;
    strcpy(tiny, "ab");
    bs_edit_init(&ted, tiny, sizeof(tiny));
    bs_edit_handle_key(&ted, BS_KEY_CBM_V);
    EXPECT_EQ(strlen(tiny), 7u, "paste clamped to tiny buffer cap-1");
    EXPECT_STREQ(tiny, "abhttps", "tiny buffer truncated cleanly");
  }
}

/* Page viewport mouse drag selection over styled lines + cross-tab paste. */
static void test_page_viewport_selection_skips_style_bytes(void) {
  static bs_page_doc_t doc;
  bs_page_sel_t ps;
  char styled_line[40];

  bs_doc_clear(&doc);
  /* Line 0: "Visit " + style(0x11 bold) + "c64ermu.com" + reset(0x01) + " now" */
  styled_line[0] = 'V';
  styled_line[1] = 'i';
  styled_line[2] = 's';
  styled_line[3] = 'i';
  styled_line[4] = 't';
  styled_line[5] = ' ';
  styled_line[6] = (char)0x11;
  memcpy(styled_line + 7, "c64ermu.com", 11u);
  styled_line[18] = (char)0x01;
  memcpy(styled_line + 19, " now", 5u);
  bs_doc_append_line(&doc, styled_line, BS_COLOR_WHITE);
  bs_doc_append_line(&doc, "Second line text", BS_COLOR_CYAN);

  /* Click without drag (start == end) must NOT create selection (keeps links clickable). */
  bs_page_sel_clear(&ps);
  bs_page_sel_begin(&ps, 0u, 6u);
  EXPECT_EQ(bs_page_sel_finish(&ps), 0u, "zero-drag click does not activate selection");
  EXPECT_EQ(ps.active, 0u, "active cleared on zero-drag click");

  /* Drag across visible columns 6..16 ("c64ermu.com") skipping style byte at raw offset 6! */
  bs_page_sel_begin(&ps, 0u, 6u);
  bs_page_sel_update(&ps, 0u, 16u);
  EXPECT_EQ(bs_page_sel_finish(&ps), 1u, "drag activates viewport selection");
  EXPECT_EQ(bs_page_sel_cell_selected(&ps, 0u, 5u), 0u, "col 5 unselected");
  EXPECT_EQ(bs_page_sel_cell_selected(&ps, 0u, 6u), 1u, "col 6 selected");
  EXPECT_EQ(bs_page_sel_cell_selected(&ps, 0u, 16u), 1u, "col 16 selected");
  EXPECT_EQ(bs_page_sel_cell_selected(&ps, 0u, 17u), 0u, "col 17 unselected");

  bs_clip_clear();
  EXPECT_EQ(bs_page_sel_copy(&ps, &doc), 11u, "copied visible styled span");
  EXPECT_STREQ(bs_clip_get(), "c64ermu.com", "style bytes excluded from visible column copy");

  /* Multi-line inverted drag (line 1 col 5 -> line 0 col 18) joins cleanly with space. */
  bs_page_sel_begin(&ps, 1u, 5u);
  bs_page_sel_update(&ps, 0u, 18u);
  EXPECT_EQ(bs_page_sel_finish(&ps), 1u, "inverted multiline drag active");
  (void)bs_page_sel_copy(&ps, &doc);
  EXPECT_STREQ(bs_clip_get(), "now Second", "multiline copy normalized and space-joined");
}

int run_clip_tests(void) {
  s_fail = 0;
  test_clip_sanitization_and_bounds();
  test_edit_selection_delete_typeover_and_geos_hotkeys();
  test_page_viewport_selection_skips_style_bytes();
  return s_fail;
}
