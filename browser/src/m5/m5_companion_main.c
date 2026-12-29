/*
 * BreadSurf 64 - M5 Companion Protocol Suite (PROTOCOLS.PRG)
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
 * @file m5_companion_main.c
 * @brief Standalone chain-loadable C64 Companion Protocols binary
 *        (Gopher RFC 1436, Read-Only FTP, Download Manager, IEC Device 4 Print,
 *        and Tier-3 Disk Swap) keeping resident Web browsing #1 in BREADSURF.
 */

#include "breadsurf/c64_hw.h"
#include "breadsurf/m5_protocols.h"

#include <stdint.h>
#include <string.h>

#define SCR_RAM ((uint8_t *)0x0400u)
#define COL_RAM ((uint8_t *)0xD800u)

static uint8_t to_scr(char c) {
  uint8_t ch = (uint8_t)c;
  if (ch >= 0x61u && ch <= 0x7Au) return (uint8_t)(ch - 0x60u);
  if (ch >= 0x41u && ch <= 0x5Au) return ch;
  if (ch >= 0x20u && ch <= 0x3Fu) return ch;
  if (ch == 0x40u) return 0x00u;
  if (ch >= 0x5Bu && ch <= 0x5Eu) return (uint8_t)(ch - 0x40u);
  return 0x20u;
}

static void put_row(uint8_t row, uint8_t col, uint8_t color, const char *s) {
  uint16_t off = (uint16_t)row * 40u + col;
  while (*s != '\0' && col < 40u) {
    SCR_RAM[off] = to_scr(*s++);
    COL_RAM[off] = color;
    ++off;
    ++col;
  }
}

int main(void) {
  static bs_gopher_item_t gitem;
  static bs_xfer_state_t xfer;
  static char pline[40];
  uint8_t dev = *(volatile uint8_t *)0xBAu;

  if (dev < 8u || dev > 11u) {
    dev = 8u;
  }

  *(volatile uint8_t *)0x0291u = 0x80u;
  *(volatile uint8_t *)0xD018u = 0x17u;
  *(volatile uint8_t *)0xD020u = BS_COLOR_BLUE;
  *(volatile uint8_t *)0xD021u = BS_COLOR_BLACK;
  bs_asm_clear_screen();

  put_row(1u, 1u, BS_COLOR_YELLOW, "BreadSurf 64 M5 - Companion Suite");
  put_row(2u, 1u, BS_COLOR_LIGHTBLUE, "--------------------------------------");
  put_row(4u, 2u, BS_COLOR_WHITE, "[1] Gopher (RFC 1436, hURL guard)");
  put_row(6u, 2u, BS_COLOR_CYAN, "[2] Read-Only FTP (PASV SSRF guard)");
  put_row(8u, 2u, BS_COLOR_LIGHTGREEN, "[3] Download Manager (Pure Data)");
  put_row(10u, 2u, BS_COLOR_GRAY3, "[4] IEC Device 4 Print Sanitizer");
  put_row(12u, 2u, BS_COLOR_LIGHTBLUE, "[5] Tier-3 Disk Swap (BSSW csum16)");
  put_row(15u, 2u, BS_COLOR_YELLOW, "[B] Return to BreadSurf  [Q] Quit");

  /* Quick self-check exercising core M5 modules so LTO retains all handlers. */
  if (bs_gopher_parse_line("1Gopher Ready\t/\tgopher.floodgap.com\t70", &gitem) &&
      bs_xfer_begin(&xfer, "README.TXT", 1024u) &&
      bs_print_sanitize_line("M5 Modules: OK (BTM-001..007)", pline, sizeof(pline)) > 0u) {
    put_row(19u, 2u, BS_COLOR_LIGHTGREEN, pline);
  }

  for (;;) {
    uint8_t k = bs_asm_kernal_getin();
    if (k == 0x42u || k == 0x62u) { /* 'B' -> chain-load back via LAUNCHER/BREADSURF */
      if (bs_asm_chain_load("LAUNCHER", 8u, dev) == 0u) {
        (void)bs_asm_chain_load("BREADSURF", 9u, dev);
      }
    } else if (k == 0x51u || k == 0x71u || k == 0x03u) { /* 'Q' / RUN-STOP */
      break;
    }
    bs_asm_wait_vblank();
  }
  return 0;
}
