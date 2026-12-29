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

#include "breadsurf/c128_vdc.h"

#include <string.h>

uint8_t bs_vdc_mode_valid(uint8_t mode) {
  return (mode == BS_VDC_MODE_AUTO || mode == BS_VDC_MODE_640X200 ||
          mode == BS_VDC_MODE_640X400I)
             ? 1u
             : 0u;
}

uint8_t bs_vdc_mode_cycle(uint8_t mode) {
  switch (mode) {
    case BS_VDC_MODE_AUTO:
      return BS_VDC_MODE_640X200;
    case BS_VDC_MODE_640X200:
      return BS_VDC_MODE_640X400I;
    case BS_VDC_MODE_640X400I:
      return BS_VDC_MODE_AUTO;
    default:
      return BS_VDC_MODE_AUTO;
  }
}

const char *bs_vdc_mode_name(uint8_t mode) {
  switch (mode) {
    case BS_VDC_MODE_640X200:
      return "640x200";
    case BS_VDC_MODE_640X400I:
      return "640x400i";
    default:
      return "Auto";
  }
}

uint8_t bs_vdc_vram_kb_from_r28(uint8_t r28) {
  return ((r28 & 0x10u) != 0u) ? BS_VDC_VRAM_64K : BS_VDC_VRAM_16K;
}

uint8_t bs_vdc_vram_kb_from_probe(uint8_t aliased_at_16k) {
  return (aliased_at_16k != 0u) ? BS_VDC_VRAM_16K : BS_VDC_VRAM_64K;
}

uint8_t bs_vdc_probe_is_vdc(uint8_t r18, uint8_t r19) {
  return (r18 == 0x5Au && r19 == 0xA5u) ? 1u : 0u;
}

void bs_vdc_text_init_regs(uint8_t regs[BS_VDC_REG_COUNT]) {
  bs_vdc_text_init_regs_mode(regs, 0u);
}

void bs_vdc_text_init_regs_mode(uint8_t regs[BS_VDC_REG_COUNT],
                                uint8_t interlaced_80x50) {
  memset(regs, 0, BS_VDC_REG_COUNT);
  regs[0] = 126u;  /* horizontal total - 1 */
  regs[1] = 80u;   /* horizontal displayed characters (80 columns) */
  regs[2] = 102u;  /* horizontal sync position */
  regs[4] = interlaced_80x50 ? 79u : 39u; /* vertical total rows - 1 */
  regs[6] = interlaced_80x50 ? 50u : 25u; /* vertical displayed rows */
  regs[8] = interlaced_80x50 ? 0x03u : 0x00u; /* R8=$03 interlace sync+video */
  regs[9] = 7u;    /* character cell height - 1 (8 lines) */
  regs[10] = 0x20u; /* cursor mode 1: disabled */
  regs[12] = 0x00u; /* update/screen base $0000 */
  regs[13] = 0x00u;
  regs[20] = interlaced_80x50 ? 0x10u : 0x08u; /* attrs $1000 (80x50) / $0800 (80x25) */
  regs[21] = 0x00u;
  regs[22] = 0x78u; /* 80-column horizontal timing */
  regs[25] = 0x40u; /* attribute mode enabled, text mode */
  regs[26] = 0x00u; /* black global background */
  regs[28] = interlaced_80x50 ? 0x30u : 0x20u; /* 64K+chargen $2000 / 16K+chargen $2000 */
}

uint8_t bs_vdc_image_validate_header(const uint8_t *hdr, uint16_t len,
                                     uint8_t *out_flags, uint8_t *out_bg) {
  if (hdr == NULL || len < 6u) {
    return 0u;
  }
  if (hdr[0] != 'V' || hdr[1] != 'D' || hdr[2] != 'C' || hdr[3] != '1') {
    return 0u;
  }
  if (hdr[4] != 0x01u && hdr[4] != 0x03u) {
    return 0u;
  }
  if (hdr[5] >= 16u) {
    return 0u;
  }
  if (out_flags != NULL) {
    *out_flags = hdr[4];
  }
  if (out_bg != NULL) {
    *out_bg = hdr[5];
  }
  return 1u;
}

uint8_t bs_c128_boot_sector_validate(const uint8_t sec[256],
                                     char *out_name, uint8_t name_max) {
  uint16_t pos = 7u;
  uint8_t nlen = 0u;
  if (sec == NULL) {
    return 0u;
  }
  if (sec[0] != 'C' || sec[1] != 'B' || sec[2] != 'M') {
    return 0u;
  }
  if (sec[5] > 1u || sec[6] > 64u) {
    return 0u;
  }
  while (pos < 256u && sec[pos] != 0x00u) {
    ++pos;
  }
  if (pos >= 256u) {
    return 0u;
  }
  ++pos;
  while (pos < 256u && sec[pos] != 0x00u) {
    if (out_name != NULL && name_max > 0u && (uint8_t)(nlen + 1u) < name_max) {
      out_name[nlen++] = (char)sec[pos];
    }
    ++pos;
  }
  if (pos >= 256u) {
    return 0u;
  }
  if (out_name != NULL && name_max > 0u) {
    out_name[nlen] = '\0';
  }
  ++pos;
  return (pos < 256u) ? 1u : 0u;
}

void bs_vdc_bitmap_init_regs(uint8_t regs[BS_VDC_REG_COUNT],
                             uint8_t resolved_mode, uint8_t vram_kb) {
  memset(regs, 0, BS_VDC_REG_COUNT);
  regs[0] = 126u;
  regs[1] = 80u;
  regs[2] = 102u;
  regs[4] = (resolved_mode == BS_VDC_MODE_640X400I) ? 79u : 39u;
  regs[6] = (resolved_mode == BS_VDC_MODE_640X400I) ? 50u : 25u;
  regs[8] = bs_vdc_r8_for_mode(resolved_mode);
  regs[9] = 7u;
  regs[10] = 0x20u; /* cursor disabled */
  regs[12] = 0x00u; /* bitmap base $0000 */
  regs[13] = 0x00u;
  regs[22] = 0x78u;
  if (vram_kb == BS_VDC_VRAM_64K) {
    /* 640x200 needs 16,000 B and 640x400i needs 32,000 B of bitmap RAM;
     * place the attribute map above the active bitmap to avoid overlap. */
    regs[20] = (resolved_mode == BS_VDC_MODE_640X400I) ? 0x80u : 0x40u;
    regs[21] = 0x00u;
    regs[25] = 0xC0u; /* bitmap + attribute mode (16-color RGBI) */
    regs[28] = 0x10u; /* 64K addressing */
  } else {
    regs[20] = 0x00u; /* attributes unused in mono 16K mode */
    regs[21] = 0x00u;
    regs[25] = 0x80u; /* bitmap mode, mono R26 palette */
    regs[28] = 0x00u; /* 16K addressing */
  }
  regs[26] = 0xF0u; /* mono foreground white (15), background black (0) */
}

uint8_t bs_vdc_resolve_mode(uint8_t cfg_mode, uint8_t vram_kb) {
  if (cfg_mode == BS_VDC_MODE_640X200) {
    return BS_VDC_MODE_640X200;
  }
  if (cfg_mode == BS_VDC_MODE_640X400I) {
    return (vram_kb == BS_VDC_VRAM_64K) ? BS_VDC_MODE_640X400I
                                        : BS_VDC_MODE_640X200;
  }
  /* AUTO or out-of-range fails safe like AUTO. */
  return (vram_kb == BS_VDC_VRAM_64K) ? BS_VDC_MODE_640X400I
                                      : BS_VDC_MODE_640X200;
}

uint8_t bs_vdc_r8_for_mode(uint8_t mode) {
  /* R8 bits 1:0 = 11b enables interlace sync + video. */
  return (mode == BS_VDC_MODE_640X400I) ? 0x03u : 0x00u;
}

uint8_t bs_vdc_color_to_rgbi(uint8_t c64_color) {
  static const uint8_t kColorMap[16] = {
      0u,   /* 0  black       -> RGBI 0  black */
      15u,  /* 1  white       -> RGBI 15 white */
      8u,   /* 2  red         -> RGBI 8  dark red */
      6u,   /* 3  cyan        -> RGBI 6  dark cyan */
      10u,  /* 4  violet      -> RGBI 10 dark magenta */
      4u,   /* 5  green       -> RGBI 4  dark green */
      2u,   /* 6  blue        -> RGBI 2  dark blue */
      13u,  /* 7  yellow      -> RGBI 13 yellow */
      12u,  /* 8  orange      -> RGBI 12 brown/dark yellow */
      12u,  /* 9  brown       -> RGBI 12 brown/dark yellow */
      9u,   /* 10 light red   -> RGBI 9  light red */
      1u,   /* 11 gray1       -> RGBI 1  dark gray */
      1u,   /* 12 gray2       -> RGBI 1  dark gray (disabled state) */
      5u,   /* 13 light green -> RGBI 5  light green */
      3u,   /* 14 light blue  -> RGBI 3  light blue */
      14u   /* 15 gray3       -> RGBI 14 light gray */
  };
  return kColorMap[c64_color & 0x0Fu];
}

uint8_t bs_vdc_attr_byte(uint8_t c64_color, uint8_t flags) {
  return (uint8_t)(bs_vdc_color_to_rgbi(c64_color) | (flags & 0xF0u));
}

uint8_t bs_vdc_encode_text_cell(uint8_t ascii_ch, uint8_t c64_color,
                                uint8_t flags, uint8_t *out_attr) {
  uint8_t code;
  uint8_t alt = (uint8_t)((flags & BS_VDC_ATTR_ALT_CHARSET) != 0u);

  if (ascii_ch >= 'a' && ascii_ch <= 'z') {
    /* Charset 1 ($3000) stores lowercase at codes 1..26. */
    code = (uint8_t)(ascii_ch - 'a' + 1u);
    alt = 1u;
  } else if (ascii_ch >= 'A' && ascii_ch <= 'Z') {
    if (alt != 0u) {
      /* Charset 1 also carries uppercase at ASCII screen codes $41..$5A. */
      code = ascii_ch;
    } else {
      /* Charset 0 ($2000) stores uppercase at codes 1..26. */
      code = (uint8_t)(ascii_ch - 'A' + 1u);
    }
  } else if (ascii_ch == '@') {
    code = 0x00u;
  } else if (ascii_ch >= 0x20u && ascii_ch <= 0x3Fu) {
    code = ascii_ch;
  } else {
    switch (ascii_ch) {
      case '[':
        code = 0x1Bu;
        break;
      case ']':
        code = 0x1Du;
        break;
      case '^':
        code = 0x1Eu;
        break;
      case '\\':
        code = 0x2Fu;
        break;
      case '_':
        code = 0x2Du;
        break;
      case '`':
        code = 0x27u;
        break;
      case '{':
        code = 0x28u;
        break;
      case '|':
        code = 0x5Du; /* charset 0 vertical bar graphic */
        alt = 0u;
        break;
      case '}':
        code = 0x29u;
        break;
      case '~':
        code = 0x2Du;
        break;
      default:
        code = 0x20u;
        break;
    }
  }

  if (out_attr != NULL) {
    uint8_t attr = bs_vdc_attr_byte(c64_color, flags);
    attr = (uint8_t)(attr & ~BS_VDC_ATTR_ALT_CHARSET);
    if (alt != 0u) {
      attr = (uint8_t)(attr | BS_VDC_ATTR_ALT_CHARSET);
    }
    *out_attr = attr;
  }
  return code;
}

uint8_t bs_display_cols_supported(uint8_t cols, uint8_t vdc_available) {
  if (cols == BS_COLS_40 || cols == BS_COLS_80) {
    return 1u;
  }
  if (cols == BS_COLS_VDC && vdc_available != 0u) {
    return 1u;
  }
  return 0u;
}

uint8_t bs_display_cols_cycle(uint8_t cols, uint8_t vdc_available) {
  if (cols == BS_COLS_40) {
    return BS_COLS_80;
  }
  if (cols == BS_COLS_80) {
    return (vdc_available != 0u) ? BS_COLS_VDC : BS_COLS_40;
  }
  if (cols == BS_COLS_VDC) {
    return (vdc_available != 0u) ? BS_COLS_40 : BS_COLS_80;
  }
  return BS_COLS_40;
}

bs_boot_target_t bs_boot_target_for_cols(uint8_t cols, uint8_t vdc_available) {
  if (cols == BS_COLS_VDC) {
    return (vdc_available != 0u) ? BS_BOOT_TARGET_128 : BS_BOOT_TARGET_80;
  }
  if (cols == BS_COLS_80) {
    return BS_BOOT_TARGET_80;
  }
  return BS_BOOT_TARGET_40;
}

const char *bs_boot_target_name(bs_boot_target_t target) {
  switch (target) {
    case BS_BOOT_TARGET_128:
      return "BREADSURF128";
    case BS_BOOT_TARGET_80:
      return "BREADSURF80";
    default:
      return "BREADSURF";
  }
}

uint16_t bs_vdc_cursor_cell(uint16_t mouse_x, uint16_t mouse_y,
                            uint8_t vdc_rows) {
  uint8_t col = (uint8_t)(mouse_x >> 2);
  uint8_t max_row = (vdc_rows >= 50u) ? 49u : 24u;
  uint8_t row = (vdc_rows >= 50u) ? (uint8_t)(mouse_y >> 2)
                                  : (uint8_t)(mouse_y >> 3);
  if (col >= 80u) {
    col = 79u;
  }
  if (row > max_row) {
    row = max_row;
  }
  return (uint16_t)((uint16_t)row * 80u + (uint16_t)col);
}

uint8_t bs_vdc_cursor_r10(uint8_t cursor_mode) {
  /* MOS 8563/8568 R10 bits 6..5: 00=solid, 01=off, 10=fast blink, 11=slow blink. */
  if (cursor_mode == 1u) {
    return 0x40u; /* BS_CURSOR_LOADING: fast-blinking full block (scanlines 0..7) */
  }
  if (cursor_mode == 2u) {
    return 0x64u; /* BS_CURSOR_BUSY: slow-blinking half block (scanlines 4..7) */
  }
  return 0x00u;   /* BS_CURSOR_ARROW: solid full block (scanlines 0..7) */
}
