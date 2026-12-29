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

#include "breadsurf/style_palette.h"
#include "breadsurf/web_client.h"

#include <stdio.h>

static int check_int(int cond, const char *msg) {
  if (!cond) {
    fprintf(stderr, "FAIL [style_palette]: %s\n", msg);
    return 1;
  }
  return 0;
}

int run_style_palette_tests(void) {
  int fails = 0;
  uint8_t bg;
  uint8_t fg;

  fails += check_int(sizeof(kBsStylePairLut) == 256u, "kBsStylePairLut is 256 B");
  fails += check_int(sizeof(kBsBgThemeLut) == 64u, "kBsBgThemeLut is 64 B");

  for (bg = 0u; bg < 16u; ++bg) {
    uint8_t body = bs_style_theme_body(bg);
    uint8_t head = bs_style_theme_heading(bg);
    uint8_t link = bs_style_theme_link(bg);
    uint8_t vis = bs_style_theme_visited(bg);
    uint8_t code = bs_style_theme_code(bg);
    uint8_t mark = bs_style_theme_mark(bg);
    uint8_t bi = bs_style_theme_bold_italic(bg);
    uint8_t ul = bs_style_theme_underline(bg);

    fails += check_int(body != bg && head != bg && link != bg && vis != bg,
                       "theme primary colors differ from bg");
    fails += check_int(code != bg && mark != bg && bi != bg && ul != bg,
                       "theme accent colors differ from bg");
    fails += check_int(link != vis, "theme link differs from visited");
    fails += check_int(body != head, "theme body differs from heading");

    for (fg = 0u; fg < 16u; ++fg) {
      uint8_t b = bs_style_bold_fg(bg, fg);
      uint8_t it = bs_style_italic_fg(bg, fg);
      fails += check_int(b < 16u && it < 16u, "nibbles in 0..15");
      fails += check_int(b != bg && it != bg, "bold/italic differ from bg");
      fails += check_int(b != fg && it != fg && b != it,
                         "bold/italic/fg are all mutually distinct");
    }
  }

  /* Verify classic C64 backgrounds stay readable and non-colliding. */
  fails += check_int(bs_style_theme_link(0u) == 3u, "black bg uses cyan links");
  fails += check_int(bs_style_bold_fg(0u, 15u) == 1u,
                     "black bg gray3 bold steps to white");
  fails += check_int(bs_style_italic_fg(0u, 15u) != 3u,
                     "black bg italic avoids cyan link collision");
  fails += check_int(bs_style_theme_body(1u) == 0u,
                     "white bg uses black body text");
  fails += check_int(bs_style_theme_link(6u) != 6u,
                     "blue bg link is never blue");

  /* STRIDE invisible-text guard & runtime style resolver across all 16 bgs. */
  for (bg = 0u; bg < 16u; ++bg) {
    uint8_t norm_same = bs_style_resolve_fg(bg, bg, 0u);
    uint8_t bold_c = bs_style_resolve_fg(bg, bs_style_theme_body(bg), BS_STY_BOLD);
    uint8_t ital_c = bs_style_resolve_fg(bg, bs_style_theme_body(bg), BS_STY_ITALIC);
    uint8_t bi_c = bs_style_resolve_fg(bg, bs_style_theme_body(bg),
                                       (uint8_t)(BS_STY_BOLD | BS_STY_ITALIC));
    uint8_t code_c = bs_style_resolve_fg(bg, bs_style_theme_body(bg), BS_STY_F_CODE);
    uint8_t mark_c = bs_style_resolve_fg(bg, bs_style_theme_body(bg), BS_STY_F_MARK);
    fails += check_int(norm_same != bg, "hostile bg==fg remapped to legible color");
    fails += check_int(bold_c != bg && ital_c != bg && bold_c != ital_c,
                       "resolved bold & italic legible and distinct");
    fails += check_int(bi_c != bg && code_c != bg && mark_c != bg,
                       "resolved bold-italic/code/mark legible");
  }

  return fails;
}
