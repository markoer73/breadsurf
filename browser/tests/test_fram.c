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

/**
 * @file test_fram.c
 * @brief Abuse-case-first TDD suite for bs_fram ($DE01-$DE02 SPI FRAM driver).
 */

#include "breadsurf/bs_fram.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Behavioral FM25W256 32 KiB SPI FRAM matching c64ermu::SpiFramNvram & spi_fram.v */
static uint8_t g_sim_mem[BS_FRAM_SIZE_BYTES];
static uint8_t g_sim_present = 1u;
static uint8_t g_sim_cs = 0u;
static uint8_t g_sim_wel = 0u;
static uint8_t g_sim_wp = 0u;
static uint8_t g_sim_state = 0u; /* 0=op, 1=ahi, 2=alo, 3=rd, 4=wr */
static uint16_t g_sim_addr = 0u;
static uint8_t g_sim_rx = 0xFFu;
static uint8_t g_sim_op = 0u;

static void sim_fram_reset(uint8_t clear_mem) {
  if (clear_mem) {
    memset(g_sim_mem, 0xFF, sizeof(g_sim_mem));
  }
  g_sim_cs = 0u;
  g_sim_wel = 0u;
  g_sim_wp = 0u;
  g_sim_state = 0u;
  g_sim_addr = 0u;
  g_sim_rx = 0xFFu;
  g_sim_op = 0u;
}

uint8_t bs_fram_hw_read_reg(uint16_t addr) {
  if (!g_sim_present) {
    return 0xFFu; /* Open bus on plain Magic Desk cart */
  }
  if (addr == BS_FRAM_REG_DATA) {
    return g_sim_rx;
  }
  if (addr == BS_FRAM_REG_CTRL) {
    return (uint8_t)(0xA0u | (g_sim_cs & 1u) | (g_sim_wp ? 0x04u : 0x00u));
  }
  return 0xFFu;
}

void bs_fram_hw_write_reg(uint16_t addr, uint8_t val) {
  if (!g_sim_present) {
    return;
  }
  if (addr == BS_FRAM_REG_CTRL) {
    if ((val & 0x02u) != 0u) {
      g_sim_wp = 1u; /* One-way hardware WP_EN latch until reset */
    }
    g_sim_cs = (uint8_t)(val & 0x01u);
    if (!g_sim_cs) {
      if (g_sim_op == 0x02u) {
        g_sim_wel = 0u;
      }
      g_sim_state = 0u;
      g_sim_op = 0u;
    }
    return;
  }
  if (addr == BS_FRAM_REG_DATA) {
    if (!g_sim_cs) {
      g_sim_rx = 0xFFu;
      return;
    }
    g_sim_rx = 0xFFu;
    if (g_sim_state == 0u) {
      g_sim_op = val;
      if (val == 0x06u) {
        if (!g_sim_wp) {
          g_sim_wel = 1u;
        }
      } else if (val == 0x04u) {
        g_sim_wel = 0u;
      } else if (val == 0x02u || val == 0x03u) {
        g_sim_state = 1u;
      }
    } else if (g_sim_state == 1u) {
      g_sim_addr = (uint16_t)((uint16_t)(val & 0x7Fu) << 8);
      g_sim_state = 2u;
    } else if (g_sim_state == 2u) {
      g_sim_addr |= val;
      g_sim_state = (g_sim_op == 0x03u) ? 3u : 4u;
    } else if (g_sim_state == 3u) {
      g_sim_rx = g_sim_mem[g_sim_addr & BS_FRAM_ADDR_MASK];
      g_sim_addr = (uint16_t)((g_sim_addr + 1u) & BS_FRAM_ADDR_MASK);
    } else if (g_sim_state == 4u) {
      if (g_sim_wel && !g_sim_wp) {
        g_sim_mem[g_sim_addr & BS_FRAM_ADDR_MASK] = val;
      }
      g_sim_addr = (uint16_t)((g_sim_addr + 1u) & BS_FRAM_ADDR_MASK);
    }
  }
}

static void test_probe_open_bus_vs_present(void) {
  g_sim_present = 0u;
  assert(bs_fram_probe() == 0u);
  g_sim_present = 1u;
  sim_fram_reset(1u);
  assert(bs_fram_probe() == 1u);
}

static void test_atomic_ab_commit_corruption_fallback_and_wp_latch(void) {
  uint8_t out[64];
  uint16_t out_len = 0u;
  const uint8_t rec1[] = "BSCF_RECORD_ONE_V1";
  const uint8_t rec2[] = "BSCF_RECORD_TWO_V2_NEWER";
  const uint8_t evil[] = "HOSTILE_OVERWRITE";

  g_sim_present = 1u;
  sim_fram_reset(1u);

  /* Blank 0xFF FRAM must fail closed (0 bytes) */
  assert(bs_fram_load_slot(BS_FRAM_REGION_CFG, out, sizeof(out), &out_len) == 0u);

  /* Commit 1 -> Slot A (seq 1), load returns rec1 */
  assert(bs_fram_save_slot(BS_FRAM_REGION_CFG, rec1, (uint16_t)sizeof(rec1)) == 1u);
  assert(bs_fram_load_slot(BS_FRAM_REGION_CFG, out, sizeof(out), &out_len) == 1u);
  assert(out_len == sizeof(rec1) && memcmp(out, rec1, sizeof(rec1)) == 0);

  /* Commit 2 -> Slot B (seq 2), load returns rec2 */
  assert(bs_fram_save_slot(BS_FRAM_REGION_CFG, rec2, (uint16_t)sizeof(rec2)) == 1u);
  assert(bs_fram_load_slot(BS_FRAM_REGION_CFG, out, sizeof(out), &out_len) == 1u);
  assert(out_len == sizeof(rec2) && memcmp(out, rec2, sizeof(rec2)) == 0);

  /* STRIDE Abuse: simulate power-cut corruption of Slot B -> MUST fall back cleanly to Slot A (rec1)! */
  g_sim_mem[BS_FRAM_CFG_SLOT_B_ADDR + 12u] ^= 0x5Au;
  assert(bs_fram_load_slot(BS_FRAM_REGION_CFG, out, sizeof(out), &out_len) == 1u);
  assert(out_len == sizeof(rec1) && memcmp(out, rec1, sizeof(rec1)) == 0);

  /* STRIDE Abuse: reject oversized payload (> slot max) and empty payload */
  assert(bs_fram_save_slot(BS_FRAM_REGION_CFG, rec1, 0u) == 0u);
  assert(bs_fram_save_slot(BS_FRAM_REGION_CFG, rec1, 4000u) == 0u);

  /* STRIDE Abuse: latch WP_EN -> subsequent commit MUST fail and preserve rec1! */
  bs_fram_lock_wp();
  assert(bs_fram_save_slot(BS_FRAM_REGION_CFG, evil, (uint16_t)sizeof(evil)) == 0u);
  assert(bs_fram_load_slot(BS_FRAM_REGION_CFG, out, sizeof(out), &out_len) == 1u);
  assert(out_len == sizeof(rec1) && memcmp(out, rec1, sizeof(rec1)) == 0);

  /* After hardware reset, FRAM retains rec1 and writes succeed again */
  sim_fram_reset(0u);
  assert(bs_fram_save_slot(BS_FRAM_REGION_COOKIES, rec2, (uint16_t)sizeof(rec2)) == 1u);
  assert(bs_fram_load_slot(BS_FRAM_REGION_COOKIES, out, sizeof(out), &out_len) == 1u);
  assert(out_len == sizeof(rec2) && memcmp(out, rec2, sizeof(rec2)) == 0);
}

int main(void) {
  test_probe_open_bus_vs_present();
  test_atomic_ab_commit_corruption_fallback_and_wp_latch();
  printf("PASS: test_fram (SPI FRAM probe, atomic A/B corruption fallback & WP_EN abuse guard)\n");
  return 0;
}
