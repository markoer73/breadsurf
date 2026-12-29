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

#include "breadsurf/bs_fram.h"

#include <stddef.h>

#define FM25_OP_WREN  0x06u
#define FM25_OP_READ  0x03u
#define FM25_OP_WRITE 0x02u

static inline uint8_t reg_read(uint16_t addr) {
#ifdef BREADSURF_HOST_TEST
  return bs_fram_hw_read_reg(addr);
#else
  return *(volatile uint8_t *)addr;
#endif
}

static inline void reg_write(uint16_t addr, uint8_t val) {
#ifdef BREADSURF_HOST_TEST
  bs_fram_hw_write_reg(addr, val);
#else
  *(volatile uint8_t *)addr = val;
#endif
}

static uint8_t spi_xfer(uint8_t tx) {
  reg_write(BS_FRAM_REG_DATA, tx);
  return reg_read(BS_FRAM_REG_DATA);
}

static uint16_t fram_checksum16(const uint8_t *data, uint16_t len) {
  uint8_t s1 = 0x5Au;
  uint8_t s2 = 0xA5u;
  uint16_t i;
  for (i = 0u; i < len; ++i) {
    s1 = (uint8_t)(s1 + data[i]);
    s2 = (uint8_t)(s2 ^ s1);
  }
  return (uint16_t)(((uint16_t)s2 << 8) | s1);
}

static uint8_t region_geometry(uint8_t region, uint16_t *slot_a,
                               uint16_t *slot_b, uint16_t *max_payload,
                               uint8_t magic[4]) {
  if (region == BS_FRAM_REGION_CFG) {
    *slot_a = BS_FRAM_CFG_SLOT_A_ADDR;
    *slot_b = BS_FRAM_CFG_SLOT_B_ADDR;
    *max_payload = BS_FRAM_CFG_SLOT_MAX_BYTES;
    magic[0] = 'B';
    magic[1] = 'S';
    magic[2] = 'C';
    magic[3] = 'F';
    return 1u;
  }
  if (region == BS_FRAM_REGION_COOKIES) {
    *slot_a = BS_FRAM_CK_SLOT_A_ADDR;
    *slot_b = BS_FRAM_CK_SLOT_B_ADDR;
    *max_payload = BS_FRAM_CK_SLOT_MAX_BYTES;
    magic[0] = 'B';
    magic[1] = 'S';
    magic[2] = 'C';
    magic[3] = 'K';
    return 1u;
  }
  return 0u;
}

uint8_t bs_fram_probe(void) {
  uint8_t st = reg_read(BS_FRAM_REG_CTRL);
  return ((st & BS_FRAM_SIG_MASK) == BS_FRAM_SIG_VALUE) ? 1u : 0u;
}

void bs_fram_lock_wp(void) {
  reg_write(BS_FRAM_REG_CTRL, BS_FRAM_CTRL_WP_EN);
}

void bs_fram_read_raw(uint16_t addr, uint8_t *dst, uint16_t len) {
  uint16_t i;
  if (dst == NULL || len == 0u) {
    return;
  }
  reg_write(BS_FRAM_REG_CTRL, BS_FRAM_CTRL_CS);
  (void)spi_xfer(FM25_OP_READ);
  (void)spi_xfer((uint8_t)((addr >> 8) & 0x7Fu));
  (void)spi_xfer((uint8_t)(addr & 0xFFu));
  for (i = 0u; i < len; ++i) {
    dst[i] = spi_xfer(0x00u);
  }
  reg_write(BS_FRAM_REG_CTRL, 0x00u);
}

uint8_t bs_fram_write_raw(uint16_t addr, const uint8_t *src, uint16_t len) {
  uint16_t i;
  uint8_t ok = 1u;
  if (src == NULL || len == 0u || !bs_fram_probe()) {
    return 0u;
  }
  /* WREN */
  reg_write(BS_FRAM_REG_CTRL, BS_FRAM_CTRL_CS);
  (void)spi_xfer(FM25_OP_WREN);
  reg_write(BS_FRAM_REG_CTRL, 0x00u);

  /* WRITE */
  reg_write(BS_FRAM_REG_CTRL, BS_FRAM_CTRL_CS);
  (void)spi_xfer(FM25_OP_WRITE);
  (void)spi_xfer((uint8_t)((addr >> 8) & 0x7Fu));
  (void)spi_xfer((uint8_t)(addr & 0xFFu));
  for (i = 0u; i < len; ++i) {
    (void)spi_xfer(src[i]);
  }
  reg_write(BS_FRAM_REG_CTRL, 0x00u);

  /* Streaming read-back verify (catches WP_EN lock or bus fault immediately) */
  reg_write(BS_FRAM_REG_CTRL, BS_FRAM_CTRL_CS);
  (void)spi_xfer(FM25_OP_READ);
  (void)spi_xfer((uint8_t)((addr >> 8) & 0x7Fu));
  (void)spi_xfer((uint8_t)(addr & 0xFFu));
  for (i = 0u; i < len; ++i) {
    if (spi_xfer(0x00u) != src[i]) {
      ok = 0u;
      break;
    }
  }
  reg_write(BS_FRAM_REG_CTRL, 0x00u);
  return ok;
}

static uint8_t inspect_slot(uint16_t base_addr, const uint8_t magic[4],
                            uint16_t max_payload, uint16_t *seq_out,
                            uint16_t *len_out) {
  uint8_t hdr[BS_FRAM_SLOT_HDR_BYTES];
  uint16_t plen;
  uint16_t expected_csum;
  uint8_t s1 = 0x5Au;
  uint8_t s2 = 0xA5u;
  uint16_t i;

  bs_fram_read_raw(base_addr, hdr, BS_FRAM_SLOT_HDR_BYTES);
  if (hdr[0] != magic[0] || hdr[1] != magic[1] ||
      hdr[2] != magic[2] || hdr[3] != magic[3]) {
    return 0u;
  }
  plen = (uint16_t)((uint16_t)hdr[6] | ((uint16_t)hdr[7] << 8));
  if (plen == 0u || plen > max_payload) {
    return 0u;
  }
  expected_csum = (uint16_t)((uint16_t)hdr[8] | ((uint16_t)hdr[9] << 8));

  /* Verify streaming payload checksum directly from FRAM without extra RAM buffer */
  reg_write(BS_FRAM_REG_CTRL, BS_FRAM_CTRL_CS);
  (void)spi_xfer(FM25_OP_READ);
  (void)spi_xfer((uint8_t)(((base_addr + BS_FRAM_SLOT_HDR_BYTES) >> 8) & 0x7Fu));
  (void)spi_xfer((uint8_t)((base_addr + BS_FRAM_SLOT_HDR_BYTES) & 0xFFu));
  for (i = 0u; i < plen; ++i) {
    uint8_t b = spi_xfer(0x00u);
    s1 = (uint8_t)(s1 + b);
    s2 = (uint8_t)(s2 ^ s1);
  }
  reg_write(BS_FRAM_REG_CTRL, 0x00u);

  if ((uint16_t)(((uint16_t)s2 << 8) | s1) != expected_csum) {
    return 0u;
  }
  *seq_out = (uint16_t)((uint16_t)hdr[4] | ((uint16_t)hdr[5] << 8));
  *len_out = plen;
  return 1u;
}

uint8_t bs_fram_save_slot(uint8_t region, const uint8_t *data, uint16_t len) {
  uint16_t slot_a, slot_b, max_payload;
  uint8_t magic[4];
  uint16_t seq_a = 0u, len_a = 0u;
  uint16_t seq_b = 0u, len_b = 0u;
  uint8_t valid_a, valid_b;
  uint16_t target_addr;
  uint16_t next_seq;
  uint16_t csum;
  uint8_t hdr[BS_FRAM_SLOT_HDR_BYTES];

  if (!bs_fram_probe() || data == NULL || len == 0u) {
    return 0u;
  }
  if (!region_geometry(region, &slot_a, &slot_b, &max_payload, magic) ||
      len > max_payload) {
    return 0u;
  }

  valid_a = inspect_slot(slot_a, magic, max_payload, &seq_a, &len_a);
  valid_b = inspect_slot(slot_b, magic, max_payload, &seq_b, &len_b);

  if (!valid_a && !valid_b) {
    target_addr = slot_a;
    next_seq = 1u;
  } else if (valid_a && !valid_b) {
    target_addr = slot_b;
    next_seq = (uint16_t)(seq_a + 1u);
  } else if (!valid_a && valid_b) {
    target_addr = slot_a;
    next_seq = (uint16_t)(seq_b + 1u);
  } else if ((int16_t)(seq_b - seq_a) > 0) {
    target_addr = slot_a;
    next_seq = (uint16_t)(seq_b + 1u);
  } else {
    target_addr = slot_b;
    next_seq = (uint16_t)(seq_a + 1u);
  }

  /* Write payload FIRST, then seal header so a mid-write power loss leaves previous slot intact */
  if (!bs_fram_write_raw((uint16_t)(target_addr + BS_FRAM_SLOT_HDR_BYTES), data, len)) {
    return 0u;
  }
  csum = fram_checksum16(data, len);
  hdr[0] = magic[0];
  hdr[1] = magic[1];
  hdr[2] = magic[2];
  hdr[3] = magic[3];
  hdr[4] = (uint8_t)(next_seq & 0xFFu);
  hdr[5] = (uint8_t)(next_seq >> 8);
  hdr[6] = (uint8_t)(len & 0xFFu);
  hdr[7] = (uint8_t)(len >> 8);
  hdr[8] = (uint8_t)(csum & 0xFFu);
  hdr[9] = (uint8_t)(csum >> 8);
  return bs_fram_write_raw(target_addr, hdr, BS_FRAM_SLOT_HDR_BYTES);
}

uint8_t bs_fram_load_slot(uint8_t region, uint8_t *out, uint16_t out_max,
                          uint16_t *out_len) {
  uint16_t slot_a, slot_b, max_payload;
  uint8_t magic[4];
  uint16_t seq_a = 0u, len_a = 0u;
  uint16_t seq_b = 0u, len_b = 0u;
  uint8_t valid_a, valid_b;
  uint16_t chosen_addr;
  uint16_t chosen_len;

  if (!bs_fram_probe() || out == NULL || out_len == NULL) {
    return 0u;
  }
  if (!region_geometry(region, &slot_a, &slot_b, &max_payload, magic)) {
    return 0u;
  }

  valid_a = inspect_slot(slot_a, magic, max_payload, &seq_a, &len_a);
  valid_b = inspect_slot(slot_b, magic, max_payload, &seq_b, &len_b);
  if (!valid_a && !valid_b) {
    return 0u;
  }
  if (valid_a && (!valid_b || (int16_t)(seq_a - seq_b) >= 0)) {
    chosen_addr = slot_a;
    chosen_len = len_a;
  } else {
    chosen_addr = slot_b;
    chosen_len = len_b;
  }
  if (chosen_len > out_max) {
    return 0u;
  }
  bs_fram_read_raw((uint16_t)(chosen_addr + BS_FRAM_SLOT_HDR_BYTES), out, chosen_len);
  *out_len = chosen_len;
  return 1u;
}
