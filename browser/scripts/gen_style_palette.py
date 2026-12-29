#!/usr/bin/env python3
# BreadSurf 64 - Standalone C64/C128/GEOS Tabbed Network Browser
#
# Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Generate BreadSurf 64's precalculated CIELAB (bg, fg) style color-harmony LUTs.

Emits:
  - include/breadsurf/style_palette.h
  - src/core/style_palette.c

Total resident table size: 256 B (kBsStylePairLut) + 64 B (kBsBgThemeLut) = 320 B .rodata.
"""

import argparse
import math
import pathlib
import sys

# Pepto/Colodore-aligned VIC-II 16-color RGB palette (matches web_m4.c).
VIC_PALETTE = [
    ("BLACK",       (  0,   0,   0)),  # 0
    ("WHITE",       (255, 255, 255)),  # 1
    ("RED",         (136,   0,   0)),  # 2
    ("CYAN",        (170, 255, 238)),  # 3
    ("VIOLET",      (204,  68, 204)),  # 4
    ("GREEN",       (  0, 204,  85)),  # 5
    ("BLUE",        (  0,   0, 170)),  # 6
    ("YELLOW",      (238, 238, 119)),  # 7
    ("ORANGE",      (221, 136,  85)),  # 8
    ("BROWN",       (102,  68,   0)),  # 9
    ("LIGHTRED",    (255, 119, 119)),  # 10
    ("GRAY1",       ( 51,  51,  51)),  # 11
    ("GRAY2",       (119, 119, 119)),  # 12
    ("LIGHTGREEN",  (170, 255, 102)),  # 13
    ("LIGHTBLUE",   (  0, 136, 255)),  # 14
    ("GRAY3",       (187, 187, 187)),  # 15
]

MIN_DELTA_E = 35.0
MIN_DELTA_L = 25.0


def _srgb_to_linear(c):
    v = c / 255.0
    if v <= 0.04045:
        return v / 12.92
    return ((v + 0.055) / 1.055) ** 2.4


def _rgb_to_lab(rgb):
    r, g, b = (_srgb_to_linear(c) for c in rgb)
    x = r * 0.4124564 + g * 0.3575761 + b * 0.1804375
    y = r * 0.2126729 + g * 0.7151522 + b * 0.0721750
    z = r * 0.0193339 + g * 0.1191920 + b * 0.9503041

    # D65 reference white.
    x /= 0.95047
    y /= 1.00000
    z /= 1.08883

    def f(t):
        if t > 0.008856:
            return t ** (1.0 / 3.0)
        return (7.787 * t) + (16.0 / 116.0)

    fx, fy, fz = f(x), f(y), f(z)
    L = 116.0 * fy - 16.0
    a = 500.0 * (fx - fy)
    b_val = 200.0 * (fy - fz)
    return (L, a, b_val)


LAB = [_rgb_to_lab(rgb) for _, rgb in VIC_PALETTE]
CHROMA = [math.hypot(lab[1], lab[2]) for lab in LAB]


def delta_e76(c1, c2):
    l1, a1, b1 = LAB[c1]
    l2, a2, b2 = LAB[c2]
    return math.sqrt((l1 - l2) ** 2 + (a1 - a2) ** 2 + (b1 - b2) ** 2)


def delta_l(c1, c2):
    return abs(LAB[c1][0] - LAB[c2][0])


def hue_dist_deg(c1, c2):
    if CHROMA[c1] < 8.0 or CHROMA[c2] < 8.0:
        return 90.0
    h1 = math.degrees(math.atan2(LAB[c1][2], LAB[c1][1]))
    h2 = math.degrees(math.atan2(LAB[c2][2], LAB[c2][1]))
    d = abs(h1 - h2) % 360.0
    return min(d, 360.0 - d)


def is_legible(c, bg):
    return c != bg and delta_e76(c, bg) >= MIN_DELTA_E and delta_l(c, bg) >= MIN_DELTA_L


def legible_candidates(bg):
    return [c for c in range(16) if is_legible(c, bg)]


def pick_best(bg, pool, score_fn, exclude=()):
    ex = set(exclude)
    filtered = [c for c in pool if c not in ex]
    if not filtered:
        filtered = [c for c in legible_candidates(bg) if c not in ex]
    if not filtered:
        # Extreme fallback: maximize Delta-E against bg excluding only bg.
        filtered = [c for c in range(16) if c != bg]
    return max(filtered, key=score_fn)


def compute_bg_theme(bg):
    """Compute (body, heading, link, visited, code, mark, bold_italic, underline)."""
    leg = legible_candidates(bg)
    dark_bg = LAB[bg][0] < 50.0

    # Preferred neutral body text (readable on dark or light backgrounds).
    body_prefs = [15, 1, 12, 13, 7] if dark_bg else [0, 11, 6, 9, 2]
    body = next((c for c in body_prefs if c in leg), None)
    if body is None:
        body = pick_best(bg, leg, lambda c: delta_l(c, bg))

    heading_prefs = [7, 1, 13, 10, 8] if dark_bg else [2, 6, 9, 0, 4]
    heading = next((c for c in heading_prefs if c in leg and c != body), None)
    if heading is None:
        heading = pick_best(bg, leg, lambda c: delta_e76(c, bg) + 0.5 * delta_e76(c, body), (body,))

    link_prefs = [3, 14, 13, 7, 1] if dark_bg else [6, 14, 2, 4, 0]
    link = next((c for c in link_prefs if c in leg and c != body and c != heading), None)
    if link is None:
        link = pick_best(bg, leg, lambda c: CHROMA[c] + 0.5 * delta_e76(c, bg), (body, heading))

    visited_prefs = [4, 10, 8, 12, 14] if dark_bg else [4, 9, 2, 12, 11]
    visited = next((c for c in visited_prefs if c in leg and c not in (link, body)), None)
    if visited is None:
        visited = pick_best(bg, leg, lambda c: delta_e76(c, link) + 0.4 * CHROMA[c], (link, body))

    code_prefs = [13, 5, 15, 7, 3] if dark_bg else [5, 9, 11, 2, 6]
    code = next((c for c in code_prefs if c in leg and c not in (body, link)), None)
    if code is None:
        code = pick_best(bg, leg, lambda c: delta_e76(c, bg) + 0.5 * delta_e76(c, body), (body, link))

    # Reverse-video highlight block color (<mark>): glyph ink is bg, block is mark.
    mark_prefs = [7, 10, 13, 1, 15] if dark_bg else [7, 10, 3, 13, 15]
    mark = next((c for c in mark_prefs if c in leg), None)
    if mark is None:
        mark = pick_best(bg, leg, lambda c: delta_e76(c, bg))

    bold_italic_prefs = [10, 7, 8, 1, 4] if dark_bg else [4, 2, 6, 9, 0]
    bold_italic = next(
        (c for c in bold_italic_prefs if c in leg and c not in (body, link)),
        None,
    )
    if bold_italic is None:
        bold_italic = pick_best(bg, leg, lambda c: CHROMA[c] + 0.5 * delta_e76(c, body), (body, link))

    underline_prefs = [14, 10, 15, 7, 1] if dark_bg else [6, 2, 9, 4, 0]
    underline = next((c for c in underline_prefs if c in leg and c not in (link,)), None)
    if underline is None:
        underline = pick_best(bg, leg, lambda c: delta_e76(c, bg), (link,))

    return (body, heading, link, visited, code, mark, bold_italic, underline)


def compute_bold_italic_pair(bg, fg, theme):
    """Compute (bold_fg, italic_fg) for background bg and base foreground fg."""
    _, _, link_fg, visited_fg, code_fg, _, _, _ = theme
    leg = legible_candidates(bg)
    dark_bg = LAB[bg][0] < 50.0
    fg_l = LAB[fg][0]
    fg_neutral = CHROMA[fg] < 15.0

    # Bold: luminance-stepped emphasis in same contrast direction.
    # For neutral text (Gray/White/Black), prefer crisp White/Yellow (dark bg)
    # or Black/Blue/Red (light bg). For chromatic text, prefer same-hue step.
    def bold_score(c):
        cl = LAB[c][0]
        if dark_bg:
            step = (cl - fg_l) if cl > fg_l else (cl - fg_l) * 0.4 - 20.0
            if fg_neutral:
                pref = 38.0 if c == 1 else (30.0 if c == 7 else (10.0 if c in (15, 13) else 0.0))
            else:
                pref = 20.0 if c in (1, 7, 13, 3, 10, 14) else 0.0
        else:
            step = (fg_l - cl) if cl < fg_l else (fg_l - cl) * 0.4 - 20.0
            if fg_neutral:
                pref = 38.0 if c == 0 else (28.0 if c == 6 else (18.0 if c == 2 else 0.0))
            else:
                pref = 20.0 if c in (0, 6, 2, 9, 11, 4) else 0.0
        hue_bonus = (
            max(0.0, 42.0 - 0.55 * hue_dist_deg(c, fg))
            if (not fg_neutral and CHROMA[c] >= 12.0)
            else (12.0 if (fg_neutral and CHROMA[c] < 15.0) else 0.0)
        )
        role_penalty = -18.0 if c in (link_fg, visited_fg, code_fg) else 0.0
        contrast_bonus = 0.10 * delta_e76(c, fg) + 0.10 * delta_e76(c, bg)
        return step * 1.4 + pref + hue_bonus + role_penalty + contrast_bonus

    bold = pick_best(bg, leg, bold_score, exclude=(bg, fg))

    # Italic: warm/cool chromatic accent distinct from fg, bold, bg, and link/visited/code.
    def italic_score(c):
        role_penalty = 0.0
        if c == link_fg:
            role_penalty = -45.0
        elif c == visited_fg:
            role_penalty = -30.0
        elif c == code_fg:
            role_penalty = -25.0
        if dark_bg:
            italic_pref = 24.0 if c in (14, 10, 8) else (10.0 if c in (7, 13) else 0.0)
        else:
            italic_pref = 24.0 if c in (9, 2, 6, 4) else (10.0 if c == 5 else 0.0)
        chroma_bonus = min(CHROMA[c], 80.0) * 0.45
        distinct = 0.25 * delta_e76(c, fg) + 0.20 * delta_e76(c, bold)
        return chroma_bonus + italic_pref + distinct + role_penalty + 0.1 * delta_e76(c, bg)

    italic = pick_best(bg, leg, italic_score, exclude=(bg, fg, bold))
    return (bold, italic)


def generate_tables():
    themes = [compute_bg_theme(bg) for bg in range(16)]
    pairs = [0] * 256
    for bg in range(16):
        for fg in range(16):
            bold, italic = compute_bold_italic_pair(bg, fg, themes[bg])
            pairs[(bg << 4) | fg] = ((bold & 0x0F) << 4) | (italic & 0x0F)
    return pairs, themes


def verify_tables(pairs, themes):
    for bg in range(16):
        theme = themes[bg]
        names = ("body", "heading", "link", "visited", "code", "mark", "bold_italic", "underline")
        for nm, c in zip(names, theme):
            if not is_legible(c, bg):
                raise AssertionError(
                    f"Theme bg={bg} ({VIC_PALETTE[bg][0]}) {nm}={c} ({VIC_PALETTE[c][0]}) "
                    f"fails contrast: dE={delta_e76(c, bg):.1f}, dL={delta_l(c, bg):.1f}"
                )
        if theme[2] == theme[3]:
            raise AssertionError(f"Theme bg={bg}: link == visited ({theme[2]})")
        if theme[0] == theme[1]:
            raise AssertionError(f"Theme bg={bg}: body == heading ({theme[0]})")

        for fg in range(16):
            v = pairs[(bg << 4) | fg]
            bold = (v >> 4) & 0x0F
            italic = v & 0x0F
            if not is_legible(bold, bg):
                raise AssertionError(f"bg={bg} fg={fg} bold={bold} fails contrast")
            if not is_legible(italic, bg):
                raise AssertionError(f"bg={bg} fg={fg} italic={italic} fails contrast")
            if bold == fg or italic == fg or bold == italic:
                raise AssertionError(
                    f"bg={bg} fg={fg} collision: bold={bold} italic={italic}"
                )


def format_header():
    return """/*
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
 * @file style_palette.h
 * @brief Precalculated CIELAB (bg, fg) style color-harmony LUTs (320 B .rodata).
 *
 * Generated by scripts/gen_style_palette.py — do not hand-edit.
 */

#ifndef BREADSURF_STYLE_PALETTE_H
#define BREADSURF_STYLE_PALETTE_H

#include <stdint.h>

/** @brief Indexed by (bg << 4) | fg: high nibble=bold_fg, low nibble=italic_fg. */
extern const uint8_t kBsStylePairLut[256];

/**
 * @brief Per-background theme nibble pairs (16 x 4 = 64 B):
 *   [0] hi=body_fg        lo=heading_fg
 *   [1] hi=link_fg        lo=visited_fg
 *   [2] hi=code_fg        lo=mark_rev_col
 *   [3] hi=bold_italic_fg lo=underline_fg
 */
extern const uint8_t kBsBgThemeLut[16][4];

/** @brief Lookup legible bold foreground color for (@p bg, @p fg). */
static inline uint8_t bs_style_bold_fg(uint8_t bg, uint8_t fg) {
  return (uint8_t)(kBsStylePairLut[((bg & 0x0Fu) << 4) | (fg & 0x0Fu)] >> 4);
}

/** @brief Lookup legible italic foreground color for (@p bg, @p fg). */
static inline uint8_t bs_style_italic_fg(uint8_t bg, uint8_t fg) {
  return (uint8_t)(kBsStylePairLut[((bg & 0x0Fu) << 4) | (fg & 0x0Fu)] & 0x0Fu);
}

/** @brief Lookup legible body text color for @p bg. */
static inline uint8_t bs_style_theme_body(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][0] >> 4);
}

/** @brief Lookup legible heading text color for @p bg. */
static inline uint8_t bs_style_theme_heading(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][0] & 0x0Fu);
}

/** @brief Lookup legible unvisited link color for @p bg. */
static inline uint8_t bs_style_theme_link(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][1] >> 4);
}

/** @brief Lookup legible visited link color for @p bg. */
static inline uint8_t bs_style_theme_visited(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][1] & 0x0Fu);
}

/** @brief Lookup legible inline code color for @p bg. */
static inline uint8_t bs_style_theme_code(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][2] >> 4);
}

/** @brief Lookup legible reverse-video highlight block color for @p bg. */
static inline uint8_t bs_style_theme_mark(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][2] & 0x0Fu);
}

/** @brief Lookup legible bold+italic color for @p bg. */
static inline uint8_t bs_style_theme_bold_italic(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][3] >> 4);
}

/** @brief Lookup legible underline color for @p bg. */
static inline uint8_t bs_style_theme_underline(uint8_t bg) {
  return (uint8_t)(kBsBgThemeLut[bg & 0x0Fu][3] & 0x0Fu);
}

#endif /* BREADSURF_STYLE_PALETTE_H */
"""


def format_source(pairs, themes):
    lines = [
        "/*",
        " * BreadSurf 64 - Standalone C64/C128/GEOS Tabbed Network Browser",
        " *",
        " * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>",
        " *",
        " * Licensed under the Apache License, Version 2.0 (the \"License\");",
        " * you may not use this file except in compliance with the License.",
        " * You may obtain a copy of the License at",
        " *",
        " * http://www.apache.org/licenses/LICENSE-2.0",
        " *",
        " * Unless required by applicable law or agreed to in writing, software",
        " * distributed under the License is distributed on an \"AS IS\" BASIS,",
        " * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.",
        " * See the License for the specific language governing permissions and",
        " * limitations under the License.",
        " */",
        "",
        "/* Generated by scripts/gen_style_palette.py — do not hand-edit. */",
        "",
        "#include \"breadsurf/style_palette.h\"",
        "",
        "const uint8_t kBsStylePairLut[256] = {",
    ]
    for bg in range(16):
        row_hex = ", ".join(f"0x{pairs[(bg << 4) | fg]:02X}u" for fg in range(16))
        comma = "," if bg < 15 else ""
        lines.append(f"  {row_hex}{comma} /* bg={bg:2d} {VIC_PALETTE[bg][0]} */")
    lines.append("};")
    lines.append("")
    lines.append("const uint8_t kBsBgThemeLut[16][4] = {")
    for bg in range(16):
        t = themes[bg]
        b0 = (t[0] << 4) | t[1]
        b1 = (t[2] << 4) | t[3]
        b2 = (t[4] << 4) | t[5]
        b3 = (t[6] << 4) | t[7]
        comma = "," if bg < 15 else ""
        lines.append(
            f"  {{0x{b0:02X}u, 0x{b1:02X}u, 0x{b2:02X}u, 0x{b3:02X}u}}{comma} "
            f"/* bg={bg:2d} {VIC_PALETTE[bg][0]} */"
        )
    lines.append("};")
    lines.append("")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true", help="Verify all CIELAB invariants")
    parser.add_argument("--check", action="store_true", help="Check generated files match without writing")
    args = parser.parse_args()

    pairs, themes = generate_tables()
    if args.verify or args.check:
        verify_tables(pairs, themes)

    root = pathlib.Path(__file__).resolve().parent.parent
    h_path = root / "include" / "breadsurf" / "style_palette.h"
    c_path = root / "src" / "core" / "style_palette.c"
    h_text = format_header()
    c_text = format_source(pairs, themes)

    if args.check:
        if h_path.read_text() != h_text or c_path.read_text() != c_text:
            print("ERROR: style_palette.{h,c} out of date", file=sys.stderr)
            return 1
        print("OK: style_palette.{h,c} up to date and verified (320 B).")
        return 0

    h_path.write_text(h_text)
    c_path.write_text(c_text)
    print(f"Generated {h_path.name} and {c_path.name} (256 + 64 = 320 B .rodata).")
    if args.verify:
        print("Verified all 256 (bg, fg) pairs and 16 background theme rows.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
