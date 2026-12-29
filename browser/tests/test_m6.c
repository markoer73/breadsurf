/*
 * BreadSurf 64 - M6 C128 VDC Edition & Boot Target Selection Tests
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

#include "breadsurf/bs_cfg.h"
#include "breadsurf/bs_setup.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_hw.h"

#include <stdio.h>
#include <string.h>

#define M6_EXPECT(cond, msg)                                                \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

static void m6_reseal(uint8_t *blob, uint16_t payload_len) {
  uint16_t c = bs_cfg_checksum16(blob + BS_CFG_HDR_BYTES, payload_len);
  blob[8] = (uint8_t)(c & 0xFFu);
  blob[9] = (uint8_t)(c >> 8);
}

int run_m6_tests(void) {
  int failures = 0;
  static bs_cfg_t cfg;
  static bs_cfg_t dec;
  static uint8_t blob[4096];
  uint16_t len;
  const uint16_t payload_len = (uint16_t)sizeof(bs_cfg_t);

  /* 1. BREADSURF.CFG defaults include VDC mode AUTO. */
  bs_cfg_defaults(&cfg);
  M6_EXPECT(cfg.vdc_mode == BS_VDC_MODE_AUTO,
            "default vdc_mode is AUTO");
  M6_EXPECT(cfg.cols == 40u, "default cols remains 40");

  /* 2. Round-trip C128 VDC preference (cols=128, 640x400i). */
  cfg.cols = BS_COLS_VDC;
  cfg.vdc_mode = BS_VDC_MODE_640X400I;
  len = bs_cfg_encode(&cfg, blob, sizeof(blob));
  M6_EXPECT(len == (uint16_t)(BS_CFG_HDR_BYTES + payload_len),
            "encode C128 VDC CFG");
  M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 1u,
            "decode C128 VDC CFG");
  M6_EXPECT(dec.cols == BS_COLS_VDC,
            "round-trip cols=128");
  M6_EXPECT(dec.vdc_mode == BS_VDC_MODE_640X400I,
            "round-trip vdc_mode=640x400i");

  /* 3. Abuse: tampered/out-of-range VDC mode and cols fail closed. */
  cfg.cols = BS_COLS_80;
  cfg.vdc_mode = BS_VDC_MODE_640X200;
  len = bs_cfg_encode(&cfg, blob, sizeof(blob));
  M6_EXPECT(len > 0u && bs_cfg_decode(blob, len, &dec) == 1u,
            "baseline valid CFG");

  /* Read field offset inside the payload and tamper it, then reseal. */
  {
    uint16_t off = (uint16_t)(BS_CFG_HDR_BYTES +
                              (uint16_t)((uint8_t *)&cfg.vdc_mode -
                                         (uint8_t *)&cfg));
    uint8_t saved = blob[off];
    blob[off] = 3u;
    m6_reseal(blob, payload_len);
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 0u,
              "reject tampered vdc_mode=3 even with valid checksum");
    M6_EXPECT(dec.vdc_mode == BS_VDC_MODE_AUTO && dec.cols == 40u,
              "invalid vdc_mode resets to defaults");
    blob[off] = 0xFFu;
    m6_reseal(blob, payload_len);
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 0u,
              "reject tampered vdc_mode=0xFF");
    blob[off] = saved;
    m6_reseal(blob, payload_len);
  }

  {
    uint16_t off = (uint16_t)(BS_CFG_HDR_BYTES +
                              (uint16_t)((uint8_t *)&cfg.cols -
                                         (uint8_t *)&cfg));
    uint8_t saved = blob[off];
    blob[off] = 128u;
    m6_reseal(blob, payload_len);
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 1u &&
                  dec.cols == BS_COLS_VDC,
              "accept cols=128");
    blob[off] = 127u;
    m6_reseal(blob, payload_len);
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 0u,
              "reject cols=127 even with valid checksum");
    blob[off] = saved;
    m6_reseal(blob, payload_len);
  }

  /* 4. VDC mode validation, cycling, and names. */
  M6_EXPECT(bs_vdc_mode_valid(BS_VDC_MODE_AUTO) == 1u &&
                bs_vdc_mode_valid(BS_VDC_MODE_640X200) == 1u &&
                bs_vdc_mode_valid(BS_VDC_MODE_640X400I) == 1u,
            "valid VDC modes 0..2");
  M6_EXPECT(bs_vdc_mode_valid(3u) == 0u && bs_vdc_mode_valid(255u) == 0u,
            "invalid VDC modes rejected");
  M6_EXPECT(bs_vdc_mode_cycle(BS_VDC_MODE_AUTO) == BS_VDC_MODE_640X200,
            "cycle AUTO -> 640x200");
  M6_EXPECT(bs_vdc_mode_cycle(BS_VDC_MODE_640X200) == BS_VDC_MODE_640X400I,
            "cycle 640x200 -> 640x400i");
  M6_EXPECT(bs_vdc_mode_cycle(BS_VDC_MODE_640X400I) == BS_VDC_MODE_AUTO,
            "cycle 640x400i -> AUTO");
  M6_EXPECT(bs_vdc_mode_cycle(99u) == BS_VDC_MODE_AUTO,
            "cycle invalid -> AUTO");
  M6_EXPECT(strcmp(bs_vdc_mode_name(BS_VDC_MODE_AUTO), "Auto") == 0,
            "AUTO display name");
  M6_EXPECT(strcmp(bs_vdc_mode_name(BS_VDC_MODE_640X200), "640x200") == 0,
            "640x200 display name");
  M6_EXPECT(strcmp(bs_vdc_mode_name(BS_VDC_MODE_640X400I), "640x400i") == 0,
            "640x400i display name");

  /* 5. Hardware VRAM probe + fail-safe resolution. */
  M6_EXPECT(bs_vdc_vram_kb_from_r28(0x00u) == BS_VDC_VRAM_16K,
            "R28 bit4=0 -> 16K VRAM");
  M6_EXPECT(bs_vdc_vram_kb_from_r28(0x10u) == BS_VDC_VRAM_64K,
            "R28 bit4=1 -> 64K VRAM");
  M6_EXPECT(bs_vdc_vram_kb_from_r28(0xEFu) == BS_VDC_VRAM_16K,
            "R28 unrelated bits ignored");
  M6_EXPECT(bs_vdc_vram_kb_from_probe(1u) == BS_VDC_VRAM_16K,
            "aliased 16K probe -> 16K VRAM");
  M6_EXPECT(bs_vdc_vram_kb_from_probe(0u) == BS_VDC_VRAM_64K,
            "non-aliased 64K probe -> 64K VRAM");
  M6_EXPECT(bs_vdc_probe_is_vdc(0x5Au, 0xA5u) == 1u,
            "distinct R18/R19 read-back proves VDC");
  M6_EXPECT(bs_vdc_probe_is_vdc(0xA5u, 0xA5u) == 0u,
            "open-bus/SID echo on both registers is not a VDC");
  M6_EXPECT(bs_vdc_probe_is_vdc(0x00u, 0xA5u) == 0u,
            "partially latched probe is not a VDC");
  M6_EXPECT(bs_vdc_probe_is_vdc(0x00u, 0x00u) == 0u,
            "dead bus is not a VDC");
  M6_EXPECT(bs_vdc_resolve_mode(BS_VDC_MODE_AUTO, BS_VDC_VRAM_16K) ==
                BS_VDC_MODE_640X200,
            "AUTO on 16K -> 640x200");
  M6_EXPECT(bs_vdc_resolve_mode(BS_VDC_MODE_AUTO, BS_VDC_VRAM_64K) ==
                BS_VDC_MODE_640X400I,
            "AUTO on 64K -> 640x400i");
  M6_EXPECT(bs_vdc_resolve_mode(BS_VDC_MODE_640X400I, BS_VDC_VRAM_16K) ==
                BS_VDC_MODE_640X200,
            "640x400i on 16K falls back to 640x200");
  M6_EXPECT(bs_vdc_resolve_mode(BS_VDC_MODE_640X200, BS_VDC_VRAM_64K) ==
                BS_VDC_MODE_640X200,
            "640x200 on 64K stays 640x200");
  M6_EXPECT(bs_vdc_resolve_mode(77u, BS_VDC_VRAM_64K) ==
                BS_VDC_MODE_640X400I,
            "invalid cfg mode behaves as AUTO");
  M6_EXPECT(bs_vdc_r8_for_mode(BS_VDC_MODE_640X200) == 0x00u,
            "R8 non-interlaced for 640x200");
  M6_EXPECT(bs_vdc_r8_for_mode(BS_VDC_MODE_640X400I) == 0x03u,
            "R8 interlace sync+video for 640x400i");

  /* 5b. VDC register init tables (R1 = 80 displayed cols, R2 = 102 HSYNC). */
  {
    uint8_t regs[BS_VDC_REG_COUNT];
    bs_vdc_text_init_regs(regs);
    M6_EXPECT(regs[0] == 126u && regs[1] == 80u && regs[2] == 102u &&
                  regs[6] == 25u && regs[9] == 7u && regs[10] == 0x20u,
              "text init 80x25 PAL timing with R1=80, R2=102, cursor off");
    M6_EXPECT(regs[20] == 0x08u && regs[25] == 0x40u &&
                  regs[28] == 0x20u,
              "text init attrs at $0800, attr mode, chargen $2000");
    bs_vdc_bitmap_init_regs(regs, BS_VDC_MODE_640X200, BS_VDC_VRAM_16K);
    M6_EXPECT(regs[1] == 80u && regs[2] == 102u && regs[8] == 0x00u &&
                  regs[6] == 25u && regs[25] == 0x80u && regs[28] == 0x00u &&
                  regs[20] == 0x00u,
              "640x200 mono init on 16K VRAM with R1=80");
    bs_vdc_bitmap_init_regs(regs, BS_VDC_MODE_640X200, BS_VDC_VRAM_64K);
    M6_EXPECT(regs[1] == 80u && regs[8] == 0x00u && regs[20] == 0x40u &&
                  regs[25] == 0xC0u,
              "640x200 16-color attrs at $4000");
    bs_vdc_bitmap_init_regs(regs, BS_VDC_MODE_640X400I, BS_VDC_VRAM_64K);
    M6_EXPECT(regs[1] == 80u && regs[8] == 0x03u && regs[6] == 50u &&
                  regs[4] == 79u && regs[25] == 0xC0u && regs[28] == 0x10u &&
                  regs[20] == 0x80u,
              "640x400i 16-color init: attrs at $8000 above 32K bitmap");
  }

  /* 5c. VDC text/attribute mapping helpers. */
  M6_EXPECT(BS_VDC_ATTR_BLINK == 0x10u && BS_VDC_ATTR_UNDERLINE == 0x20u &&
                BS_VDC_ATTR_REVERSE == 0x40u &&
                BS_VDC_ATTR_ALT_CHARSET == 0x80u,
            "VDC attribute bit layout");
  M6_EXPECT(bs_vdc_color_to_rgbi(BS_COLOR_BLACK) == 0u &&
                bs_vdc_color_to_rgbi(BS_COLOR_WHITE) == 15u &&
                bs_vdc_color_to_rgbi(BS_COLOR_RED) == 8u &&
                bs_vdc_color_to_rgbi(BS_COLOR_CYAN) == 6u &&
                bs_vdc_color_to_rgbi(BS_COLOR_VIOLET) == 10u &&
                bs_vdc_color_to_rgbi(BS_COLOR_GREEN) == 4u &&
                bs_vdc_color_to_rgbi(BS_COLOR_BLUE) == 2u &&
                bs_vdc_color_to_rgbi(BS_COLOR_YELLOW) == 13u &&
                bs_vdc_color_to_rgbi(BS_COLOR_LIGHTRED) == 9u &&
                bs_vdc_color_to_rgbi(BS_COLOR_GRAY1) == 1u &&
                bs_vdc_color_to_rgbi(BS_COLOR_LIGHTGREEN) == 5u &&
                bs_vdc_color_to_rgbi(BS_COLOR_LIGHTBLUE) == 3u &&
                bs_vdc_color_to_rgbi(BS_COLOR_GRAY3) == 14u,
            "C64 color nibble -> VDC RGBI index");
  M6_EXPECT(bs_vdc_color_to_rgbi(0x16u) == 2u,
            "color mapping masks to low nibble");
  M6_EXPECT(bs_vdc_attr_byte(BS_COLOR_WHITE,
                             BS_VDC_ATTR_UNDERLINE | BS_VDC_ATTR_REVERSE) ==
                0x6Fu,
            "attr byte combines RGBI fg and styling flags");
  M6_EXPECT(bs_vdc_attr_byte(BS_COLOR_YELLOW, 0x0Fu) == 13u,
            "attr byte masks non-attribute low bits");
  {
    uint8_t attr = 0u;
    uint8_t code;
    code = bs_vdc_encode_text_cell('A', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 1u && attr == 15u,
              "uppercase A uses charset 0 code 1");
    code = bs_vdc_encode_text_cell('a', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 1u && attr == 0x8Fu,
              "lowercase a sets alternate charset bit");
    code = bs_vdc_encode_text_cell('A', BS_COLOR_WHITE,
                                   BS_VDC_ATTR_ALT_CHARSET |
                                       BS_VDC_ATTR_REVERSE,
                                   &attr);
    M6_EXPECT(code == 0x41u && attr == 0xCFu,
              "uppercase with ALT uses charset 1 code $41");
    code = bs_vdc_encode_text_cell('z', BS_COLOR_YELLOW,
                                   BS_VDC_ATTR_UNDERLINE, &attr);
    M6_EXPECT(code == 26u && attr == 0xADu,
              "lowercase z combines alt, underline, yellow");
    code = bs_vdc_encode_text_cell('0', BS_COLOR_YELLOW, 0u, &attr);
    M6_EXPECT(code == 0x30u && attr == 13u, "digit screen code");
    code = bs_vdc_encode_text_cell(' ', BS_COLOR_BLUE, 0u, &attr);
    M6_EXPECT(code == 0x20u && attr == 2u, "space screen code");
    code = bs_vdc_encode_text_cell('@', BS_COLOR_GREEN, 0u, &attr);
    M6_EXPECT(code == 0x00u && attr == 4u, "at-sign screen code 0");
    code = bs_vdc_encode_text_cell('[', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 0x1Bu, "left bracket screen code $1B");
    code = bs_vdc_encode_text_cell(']', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 0x1Du, "right bracket screen code $1D");
    code = bs_vdc_encode_text_cell('|', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 0x5Du && attr == 15u,
              "vertical bar uses charset 0 bar glyph");
    code = bs_vdc_encode_text_cell('_', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 0x2Du, "underscore maps to hyphen");
    code = bs_vdc_encode_text_cell('~', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 0x2Du, "tilde maps to hyphen");
    code = bs_vdc_encode_text_cell('\\', BS_COLOR_WHITE, 0u, &attr);
    M6_EXPECT(code == 0x2Fu, "backslash maps to slash");
    code = bs_vdc_encode_text_cell(0x01u, BS_COLOR_CYAN,
                                   BS_VDC_ATTR_BLINK, &attr);
    M6_EXPECT(code == 0x20u && attr == 0x16u,
              "non-printable maps to attr-colored space");
    code = bs_vdc_encode_text_cell(0x7Fu, BS_COLOR_CYAN, 0u, &attr);
    M6_EXPECT(code == 0x20u && attr == 6u,
              "DEL maps to space");
  }

  /* 6. Display edition cycle and chain-load target matrix. */
  M6_EXPECT(bs_display_cols_cycle(BS_COLS_40, 1u) == BS_COLS_80,
            "cycle 40 -> 80 with VDC");
  M6_EXPECT(bs_display_cols_cycle(BS_COLS_80, 1u) == BS_COLS_VDC,
            "cycle 80 -> 128 with VDC");
  M6_EXPECT(bs_display_cols_cycle(BS_COLS_VDC, 1u) == BS_COLS_40,
            "cycle 128 -> 40 with VDC");
  M6_EXPECT(bs_display_cols_cycle(BS_COLS_80, 0u) == BS_COLS_40,
            "cycle 80 -> 40 without VDC");
  M6_EXPECT(bs_display_cols_cycle(BS_COLS_40, 0u) == BS_COLS_80,
            "cycle 40 -> 80 without VDC");
  M6_EXPECT(bs_display_cols_cycle(BS_COLS_VDC, 0u) == BS_COLS_80,
            "invalid 128 selection without VDC falls back to 80");
  M6_EXPECT(bs_display_cols_supported(BS_COLS_VDC, 1u) == 1u,
            "128 supported with VDC");
  M6_EXPECT(bs_display_cols_supported(BS_COLS_VDC, 0u) == 0u,
            "128 unsupported without VDC");
  M6_EXPECT(bs_display_cols_supported(42u, 1u) == 0u,
            "invalid cols unsupported");

  M6_EXPECT(bs_boot_target_for_cols(BS_COLS_40, 1u) ==
                BS_BOOT_TARGET_40,
            "target 40");
  M6_EXPECT(bs_boot_target_for_cols(BS_COLS_80, 1u) ==
                BS_BOOT_TARGET_80,
            "target 80");
  M6_EXPECT(bs_boot_target_for_cols(BS_COLS_VDC, 1u) ==
                BS_BOOT_TARGET_128,
            "target 128 with VDC");
  M6_EXPECT(bs_boot_target_for_cols(BS_COLS_VDC, 0u) ==
                BS_BOOT_TARGET_80,
            "target 128 without VDC falls back to 80");
  M6_EXPECT(bs_boot_target_for_cols(7u, 1u) == BS_BOOT_TARGET_40,
            "invalid cols falls back to 40");
  M6_EXPECT(strcmp(bs_boot_target_name(BS_BOOT_TARGET_40), "BREADSURF") == 0 &&
                strcmp(bs_boot_target_name(BS_BOOT_TARGET_80),
                       "BREADSURF80") == 0 &&
                strcmp(bs_boot_target_name(BS_BOOT_TARGET_128),
                       "BREADSURF128") == 0,
            "chain target file names");

  /* 7. Granular web_flags & tab_limit round-trip + tampered fail-closed. */
  {
    uint16_t off_wf;
    uint16_t off_tl;
    bs_cfg_defaults(&cfg);
    M6_EXPECT(cfg.web_flags == BS_WEB_DEFAULT, "default web_flags all on");
    M6_EXPECT(cfg.tab_limit == 0u, "default tab_limit is 0 (auto)");
    cfg.web_flags = BS_WEB_RICHTEXT | BS_WEB_FRAMES;
    cfg.tab_limit = 4u;
    len = bs_cfg_encode(&cfg, blob, sizeof(blob));
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 1u &&
                  dec.web_flags == (BS_WEB_RICHTEXT | BS_WEB_FRAMES) &&
                  dec.tab_limit == 4u,
              "round-trip web_flags and tab_limit");

    off_wf = (uint16_t)(BS_CFG_HDR_BYTES +
                        (uint16_t)((uint8_t *)&cfg.web_flags -
                                   (uint8_t *)&cfg));
    blob[off_wf] = 0xE0u; /* reserved bits set */
    m6_reseal(blob, payload_len);
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 0u,
              "reject reserved web_flags bits even with valid checksum");
    blob[off_wf] = BS_WEB_DEFAULT;

    off_tl = (uint16_t)(BS_CFG_HDR_BYTES +
                        (uint16_t)((uint8_t *)&cfg.tab_limit -
                                   (uint8_t *)&cfg));
    blob[off_tl] = 9u; /* exceeds max 8 tabs */
    m6_reseal(blob, payload_len);
    M6_EXPECT(bs_cfg_decode(blob, len, &dec) == 0u,
              "reject tab_limit=9 even with valid checksum");
  }

  /* 8. Hardware-aware SETUP auto-recommendation & live budget enforcement. */
  {
    bs_hw_profile_t hw;
    bs_budget_report_t rep;

    /* 8a. Barebone C64 64K: auto-recommends 40c, 1 tab, in-budget;
     *     forcing every optional feature ON overflows and blocks save. */
    memset(&hw, 0, sizeof(hw));
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(cfg.cols == BS_COLS_40 && cfg.tab_limit == 1u &&
                  rep.fits == 1u && rep.max_tabs == 2u,
              "Stock C64 64K recommends 40c, 1 tab, fits budget");

    /* Abuse: enable all heavy features + 2 tabs on stock 64K -> over budget. */
    cfg.cols = BS_COLS_80;
    cfg.tab_limit = 2u;
    cfg.module_flags = 0x7Fu;
    cfg.web_flags = BS_WEB_DEFAULT;
    cfg.sid_sfx = 1u;
    cfg.sid_music = 1u;
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(rep.fits == 0u && rep.overrun_bytes > 0u,
              "Over-budget stock 64K 80c config blocked with exact overrun");

    /* 8b. C64 + 128 KB REU -> 40c, 2 tabs, fits. */
    memset(&hw, 0, sizeof(hw));
    hw.extmem_type = BS_EXTMEM_REU;
    hw.extmem_kb = 128u;
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(cfg.cols == BS_COLS_40 && cfg.tab_limit == 2u &&
                  rep.fits == 1u && rep.max_tabs == 2u,
              "C64 + 128K REU recommends 40c, 2 tabs, fits");

    /* 8c. C64 + 2 MB REU -> 80c, 4+ tabs, full web+cookies+audio, fits. */
    memset(&hw, 0, sizeof(hw));
    hw.extmem_type = BS_EXTMEM_REU;
    hw.extmem_kb = 2048u;
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(cfg.cols == BS_COLS_80 && cfg.tab_limit >= 4u &&
                  (cfg.module_flags & BS_MOD_COOKIES) != 0u &&
                  (cfg.module_flags & BS_MOD_WEB_CSS) != 0u &&
                  rep.fits == 1u,
              "C64 + 2MB REU recommends 80c, 4+ tabs, rich web, fits");

    /* 8d. C64 + 512 KB GeoRAM -> 40c, 4 tabs, fits. */
    memset(&hw, 0, sizeof(hw));
    hw.extmem_type = BS_EXTMEM_GEORAM;
    hw.extmem_kb = 512u;
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(cfg.cols == BS_COLS_40 && cfg.tab_limit == 4u && rep.fits == 1u,
              "C64 + 512K GeoRAM recommends 40c, 4 tabs, fits");

    /* 8e. C128 VDC 16K No-REU -> cols=128, 4 tabs, all features fit. */
    memset(&hw, 0, sizeof(hw));
    hw.vdc_available = 1u;
    hw.vdc_vram_kb = BS_VDC_VRAM_16K;
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(cfg.cols == BS_COLS_VDC && cfg.tab_limit == 4u &&
                  bs_vdc_resolve_mode(cfg.vdc_mode, hw.vdc_vram_kb) ==
                      BS_VDC_MODE_640X200 &&
                  rep.fits == 1u,
              "C128 16K VDC No-REU recommends BREADSURF128, 4 tabs, fits");

    /* 8f. C128 VDC 64K + 2 MB REU -> cols=128, 8 tabs, everything ON fits. */
    memset(&hw, 0, sizeof(hw));
    hw.vdc_available = 1u;
    hw.vdc_vram_kb = BS_VDC_VRAM_64K;
    hw.extmem_type = BS_EXTMEM_REU;
    hw.extmem_kb = 2048u;
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    bs_setup_eval_budget(&hw, &cfg, &rep);
    M6_EXPECT(cfg.cols == BS_COLS_VDC && cfg.tab_limit == 8u &&
                  bs_vdc_resolve_mode(cfg.vdc_mode, hw.vdc_vram_kb) ==
                      BS_VDC_MODE_640X400I &&
                  cfg.web_flags == BS_WEB_DEFAULT &&
                  cfg.sid_sfx == 1u && cfg.sid_music == 1u &&
                  rep.fits == 1u,
              "C128 64K VDC + 2MB REU recommends 8 tabs, all features, fits");
  }

  /* 9. M6b VDC 80x50 interlaced text init & VDC1 image header abuse guards. */
  {
    uint8_t regs[BS_VDC_REG_COUNT];
    uint8_t flags = 0xFFu;
    uint8_t bg = 0xFFu;
    const uint8_t ok200[6] = {'V', 'D', 'C', '1', 0x01u, 0x02u};
    const uint8_t ok400[6] = {'V', 'D', 'C', '1', 0x03u, 0x00u};
    const uint8_t bad_magic[6] = {'B', 'A', 'D', '1', 0x01u, 0x00u};
    const uint8_t bad_flags[6] = {'V', 'D', 'C', '1', 0x04u, 0x00u};
    const uint8_t bad_bg[6] = {'V', 'D', 'C', '1', 0x01u, 0x10u};

    bs_vdc_text_init_regs_mode(regs, 0u);
    M6_EXPECT(regs[1] == 80u && regs[6] == 25u && regs[8] == 0x00u &&
                  regs[20] == 0x08u && regs[28] == 0x20u,
              "80x25 progressive text init registers");

    bs_vdc_text_init_regs_mode(regs, 1u);
    M6_EXPECT(regs[1] == 80u && regs[6] == 50u && regs[8] == 0x03u &&
                  regs[4] == 79u && regs[20] == 0x10u && regs[28] == 0x30u,
              "80x50 interlaced text init registers (64K VDC)");

    /* Abuse cases fail closed */
    M6_EXPECT(bs_vdc_image_validate_header(NULL, 6u, &flags, &bg) == 0u,
              "NULL VDC1 header rejected");
    M6_EXPECT(bs_vdc_image_validate_header(ok200, 5u, &flags, &bg) == 0u,
              "Truncated VDC1 header rejected");
    M6_EXPECT(bs_vdc_image_validate_header(bad_magic, 6u, &flags, &bg) == 0u,
              "Bad magic VDC1 header rejected");
    M6_EXPECT(bs_vdc_image_validate_header(bad_flags, 6u, &flags, &bg) == 0u,
              "Invalid flags VDC1 header rejected");
    M6_EXPECT(bs_vdc_image_validate_header(bad_bg, 6u, &flags, &bg) == 0u,
              "Out-of-range bg_rgbi VDC1 header rejected");

    /* Valid 640x200 & 640x400i headers accepted */
    M6_EXPECT(bs_vdc_image_validate_header(ok200, 6u, &flags, &bg) == 1u &&
                  flags == 0x01u && bg == 0x02u,
              "Valid 640x200 VDC1 header accepted");
    M6_EXPECT(bs_vdc_image_validate_header(ok400, 6u, &flags, &bg) == 1u &&
                  flags == 0x03u && bg == 0x00u,
              "Valid 640x400i VDC1 header accepted");
  }

  /* 10. M6b C128 MMU Bank 1 extmem backend (No-REU 56 KiB -> 1 logical slot)
   *     and Track 1 Sector 0 "CBM" boot sector validator + abuse guards. */
  {
    bs_extmem_info_t einfo;
    uint8_t wr[16];
    uint8_t rd[16];
    uint8_t sec[256];
    char fname[24];
    uint8_t i;

    for (i = 0u; i < 16u; ++i) {
      wr[i] = (uint8_t)(0xA0u + i);
    }
    bs_extmem_host_configure(BS_EXTMEM_C128_BANK1, 56u);
    M6_EXPECT(bs_extmem_detect(&einfo) == BS_EXTMEM_C128_BANK1 &&
                  einfo.size_kb == 56u && einfo.slot_count == 1u,
              "C128 MMU Bank 1 reports 56 KiB / 1 logical 32 KiB slot");
    M6_EXPECT(bs_extmem_write(0u, 0u, wr, 16u) == 1u,
              "Bank 1 write at offset 0 succeeds");
    memset(rd, 0, sizeof(rd));
    M6_EXPECT(bs_extmem_read(0u, 0u, rd, 16u) == 1u &&
                  memcmp(wr, rd, 16u) == 0,
              "Bank 1 readback matches");
    /* Abuse: out-of-bounds slot or offset fails closed. */
    M6_EXPECT(bs_extmem_write(1u, 0u, wr, 16u) == 0u,
              "Bank 1 rejects slot >= 1");
    M6_EXPECT(bs_extmem_write(0u, 32760u, wr, 16u) == 0u,
              "Bank 1 rejects offset+len > 32768");

    /* Boot sector validator abuse cases */
    memset(sec, 0, sizeof(sec));
    M6_EXPECT(bs_c128_boot_sector_validate(sec, fname, sizeof(fname)) == 0u,
              "Blank sector rejected");
    sec[0] = 'C'; sec[1] = 'B'; sec[2] = 'M';
    sec[5] = 2u; /* invalid bank > 1 */
    M6_EXPECT(bs_c128_boot_sector_validate(sec, fname, sizeof(fname)) == 0u,
              "Boot sector load_bank > 1 rejected");
    sec[5] = 0u;
    sec[6] = 65u; /* invalid extra_sectors > 64 */
    M6_EXPECT(bs_c128_boot_sector_validate(sec, fname, sizeof(fname)) == 0u,
              "Boot sector extra_sectors > 64 rejected");
    sec[6] = 0u;
    memset(sec + 7, 'A', 249u); /* unterminated message */
    M6_EXPECT(bs_c128_boot_sector_validate(sec, fname, sizeof(fname)) == 0u,
              "Boot sector unterminated message rejected");

    /* Valid C128 Track 1 Sector 0 boot block */
    memset(sec, 0, sizeof(sec));
    sec[0] = 'C'; sec[1] = 'B'; sec[2] = 'M';
    memcpy(sec + 7, "BREADSURF 128", 14u);
    memcpy(sec + 21, "BREADSURF128", 13u);
    sec[34] = 0x60u; /* RTS stub */
    M6_EXPECT(bs_c128_boot_sector_validate(sec, fname, sizeof(fname)) == 1u &&
                  strcmp(fname, "BREADSURF128") == 0,
              "Valid C128 CBM boot sector accepted and extracts BREADSURF128");
  }

  /* 11. M6b Smart Universal Launcher hardware + CFG preference target selection. */
  {
    bs_hw_profile_t hw;
    bs_cfg_t lcfg;

    /* 11a. No CFG: C128 VDC -> BREADSURF128; C64+2MB REU -> BREADSURF80; Stock 64K -> BREADSURF. */
    memset(&hw, 0, sizeof(hw));
    M6_EXPECT(bs_launcher_select_target(&hw, NULL, 0u) == BS_BOOT_TARGET_40,
              "Launcher auto-selects BREADSURF on Stock 64K without CFG");

    hw.extmem_type = BS_EXTMEM_REU;
    hw.extmem_kb = 2048u;
    M6_EXPECT(bs_launcher_select_target(&hw, NULL, 0u) == BS_BOOT_TARGET_80,
              "Launcher auto-selects BREADSURF80 on C64+2MB REU without CFG");

    memset(&hw, 0, sizeof(hw));
    hw.vdc_available = 1u;
    hw.vdc_vram_kb = BS_VDC_VRAM_64K;
    M6_EXPECT(bs_launcher_select_target(&hw, NULL, 0u) == BS_BOOT_TARGET_128,
              "Launcher auto-selects BREADSURF128 on C128 VDC without CFG");

    /* 11b. Explicit CFG cols override honored (and cols=128 falls back safely on C64). */
    bs_cfg_defaults(&lcfg);
    lcfg.cols = BS_COLS_40;
    M6_EXPECT(bs_launcher_select_target(&hw, &lcfg, 1u) == BS_BOOT_TARGET_40,
              "Launcher honors CFG cols=40 even on C128");

    lcfg.cols = BS_COLS_VDC;
    hw.vdc_available = 0u;
    M6_EXPECT(bs_launcher_select_target(&hw, &lcfg, 1u) == BS_BOOT_TARGET_80,
              "Launcher safely degrades CFG cols=128 to BREADSURF80 when VDC absent");
  }

  return failures;
}
