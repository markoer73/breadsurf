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

#include "breadsurf/c64_vdc.h"

#ifndef BREADSURF_HOST_TEST

#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_hw.h"

#define BS_VDC_ADDR ((volatile uint8_t *)0xD600u)
#define BS_VDC_DATA ((volatile uint8_t *)0xD601u)

#define BS_VDC_READY_TIMEOUT 2048u

static void vdc_wait_ready(void) {
  uint16_t n = BS_VDC_READY_TIMEOUT;
  while (n != 0u && ((*BS_VDC_ADDR & 0x80u) == 0u)) {
    --n;
  }
}

void bs_vdc_write_reg(uint8_t reg, uint8_t val) {
  vdc_wait_ready();
  *BS_VDC_ADDR = reg;
  vdc_wait_ready();
  *BS_VDC_DATA = val;
}

uint8_t bs_vdc_read_reg(uint8_t reg) {
  vdc_wait_ready();
  *BS_VDC_ADDR = reg;
  vdc_wait_ready();
  return *BS_VDC_DATA;
}

void bs_vdc_apply_regs(const uint8_t *regs) {
  uint8_t i;
  for (i = 0u; i < BS_VDC_REG_COUNT; ++i) {
    bs_vdc_write_reg(i, regs[i]);
  }
}

void bs_vdc_set_update_addr(uint16_t addr) {
  bs_vdc_write_reg(18u, (uint8_t)(addr >> 8));
  bs_vdc_write_reg(19u, (uint8_t)(addr & 0xFFu));
  vdc_wait_ready();
  *BS_VDC_ADDR = 31u;
  vdc_wait_ready();
}

void bs_vdc_fill_vram(uint16_t addr, uint8_t val, uint16_t len) {
  uint16_t i;
  bs_vdc_set_update_addr(addr);
  for (i = 0u; i < len; ++i) {
    vdc_wait_ready();
    *BS_VDC_DATA = val;
  }
}

void bs_vdc_write_bytes(uint16_t addr, const uint8_t *src, uint16_t len) {
  uint16_t i;
  bs_vdc_set_update_addr(addr);
  for (i = 0u; i < len; ++i) {
    vdc_wait_ready();
    *BS_VDC_DATA = src[i];
  }
}

void bs_vdc_enable_2mhz_blank_vic(void) {
  /* C128 VIC-IIe $D030 bit 0 = 2 MHz CPU clock (no badline impact). */
  *(volatile uint8_t *)0xD030u = 0x01u;
  /* Blank VIC-II display (DEN = 0) to free the 40-col bus completely. */
  *(volatile uint8_t *)0xD011u = (uint8_t)(*(volatile uint8_t *)0xD011u & ~0x10u);
}

void bs_vdc_set_2mhz(uint8_t fast) {
  *(volatile uint8_t *)0xD030u = fast ? 0x01u : 0x00u;
}

void bs_vdc_con_clear(void) {
  bs_vdc_fill_vram(0x0000u, 0x20u, 2000u);
  bs_vdc_fill_vram(0x0800u, bs_vdc_attr_byte(BS_COLOR_WHITE, 0u), 2000u);
}

void bs_vdc_con_init(void) {
  uint8_t regs[BS_VDC_REG_COUNT];
  /* Keep VIC-II unblanked at 1 MHz so dual-monitor and 40-col-only C128 setups
   * see Launcher/DHCP/Setup mirrored cleanly on both VIC and VDC; BREADSURF128
   * switches to 2 MHz and blanks VIC once the 80-column browser starts. */
  bs_vdc_text_init_regs_mode(regs, 0u);
  bs_vdc_apply_regs(regs);
  bs_vdc_write_reg(26u, 0xF0u);
  bs_vdc_con_clear();
}

void bs_vdc_con_print_row(uint8_t row, uint8_t c64_color, const char *s) {
  uint8_t sc[80];
  uint8_t at[80];
  uint8_t i;
  uint16_t off = (uint16_t)row * 80u;
  uint8_t base_at = bs_vdc_attr_byte(BS_COLOR_WHITE, 0u);
  for (i = 0u; i < 80u; ++i) {
    sc[i] = 0x20u;
    at[i] = base_at;
  }
  i = 0u;
  while (s[i] != '\0' && i < 76u) {
    uint8_t attr = 0u;
    sc[2u + i] = bs_vdc_encode_text_cell((uint8_t)s[i], c64_color, 0u, &attr);
    at[2u + i] = attr;
    ++i;
  }
  bs_vdc_write_bytes(off, sc, 80u);
  bs_vdc_write_bytes((uint16_t)(0x0800u + off), at, 80u);
}

uint8_t bs_vdc_detect(void) {
  uint8_t raw_d600;
  uint8_t raw_d601;
  uint8_t orig_r18;
  uint8_t orig_r19;
  uint8_t ok;

  /* Ready-flag read first: never touches SID mirror registers if absent. */
  vdc_wait_ready();
  if ((*BS_VDC_ADDR & 0x80u) == 0u) {
    return 0u;
  }
  /* On a stock C64 the emulator mirrors SID registers into $D600/$D601. */
  raw_d600 = *BS_VDC_ADDR;
  raw_d601 = *BS_VDC_DATA;

  orig_r18 = bs_vdc_read_reg(18u);
  orig_r19 = bs_vdc_read_reg(19u);
  bs_vdc_write_reg(18u, 0x5Au);
  bs_vdc_write_reg(19u, 0xA5u);
  ok = bs_vdc_probe_is_vdc(bs_vdc_read_reg(18u), bs_vdc_read_reg(19u));
  bs_vdc_write_reg(18u, orig_r18);
  bs_vdc_write_reg(19u, orig_r19);

  if (ok != 0u) {
    return 1u;
  }
  /* Restore the SID-mirror bytes clobbered during the failed probe. */
  *BS_VDC_ADDR = raw_d600;
  *BS_VDC_DATA = raw_d601;
  return 0u;
}

uint8_t bs_vdc_detect_vram_kb(void) {
  uint8_t orig_r28;
  uint8_t marker;

  orig_r28 = bs_vdc_read_reg(28u);
  /* With R28 bit4=1 (64K addressing) a 16K VRAM decodes only A0-A7 plus
   * A9-A14, so $0100 aliases $0000 (bit 8 is dropped). On 64K VRAM the two
   * locations are distinct. */
  bs_vdc_write_reg(28u, (uint8_t)((orig_r28 & ~0x10u) | 0x10u));
  bs_vdc_set_update_addr(0x0000u);
  vdc_wait_ready();
  *BS_VDC_DATA = 0x5Au;
  bs_vdc_set_update_addr(0x0100u);
  vdc_wait_ready();
  *BS_VDC_DATA = 0xA5u;
  bs_vdc_set_update_addr(0x0000u);
  vdc_wait_ready();
  marker = *BS_VDC_DATA;
  bs_vdc_write_reg(28u, orig_r28);
  return bs_vdc_vram_kb_from_probe((marker == 0x5Au) ? 0u : 1u);
}

#endif /* !BREADSURF_HOST_TEST */
