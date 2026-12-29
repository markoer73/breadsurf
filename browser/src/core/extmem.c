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

#include "breadsurf/extmem.h"

#include <stddef.h>
#include <string.h>

static bs_extmem_info_t g_info = {BS_EXTMEM_NONE, 0u, 0u, 0u, 1u};

static uint8_t check_bounds(uint16_t slot, uint16_t offset, uint16_t len) {
  if (g_info.type == BS_EXTMEM_NONE || slot >= g_info.slot_count) {
    return 0u;
  }
  if (len == 0u) {
    return 1u;
  }
  if (offset >= BS_EXTMEM_SLOT_BYTES ||
      len > (uint16_t)(BS_EXTMEM_SLOT_BYTES - offset)) {
    return 0u;
  }
  return 1u;
}

#ifdef BREADSURF_HOST_TEST

#define HOST_MAX_KB 512u
static uint8_t g_host_ram[HOST_MAX_KB * 1024u];

void bs_extmem_host_configure_ex(bs_extmem_type_t type, uint32_t total_kb,
                                 uint8_t turbo_mhz) {
  g_info.type = (total_kb == 0u) ? BS_EXTMEM_NONE : type;
  g_info.size_kb = (g_info.type == BS_EXTMEM_NONE)
                       ? 0u
                       : ((total_kb > 16384u) ? 16384u : (uint16_t)total_kb);
  g_info.slot_count = (g_info.type == BS_EXTMEM_NONE)
                          ? 0u
                          : (uint16_t)(total_kb / 32u);
  g_info.ext_reu_segments =
      (g_info.type == BS_EXTMEM_REU && total_kb > 16384u)
          ? (uint8_t)(total_kb / 16384u)
          : 0u;
  g_info.turbo_mhz = (turbo_mhz == 0u) ? 1u : turbo_mhz;
  memset(g_host_ram, 0, sizeof(g_host_ram));
}

void bs_extmem_host_configure(bs_extmem_type_t type, uint16_t size_kb) {
  if (size_kb > HOST_MAX_KB) {
    size_kb = HOST_MAX_KB;
  }
  bs_extmem_host_configure_ex(type, (uint32_t)size_kb, 1u);
}

uint8_t bs_hw_detect_turbo_mhz(void) {
  return g_info.turbo_mhz;
}

bs_extmem_type_t bs_extmem_detect(bs_extmem_info_t *out) {
  if (out != NULL) {
    *out = g_info;
  }
  return g_info.type;
}

const bs_extmem_info_t *bs_extmem_info(void) {
  return &g_info;
}

uint8_t bs_extmem_write(uint16_t slot, uint16_t offset,
                        const uint8_t *src, uint16_t len) {
  uint32_t addr;
  if (src == NULL || !check_bounds(slot, offset, len)) {
    return 0u;
  }
  addr = ((uint32_t)(slot % (HOST_MAX_KB / 32u)) * (uint32_t)BS_EXTMEM_SLOT_BYTES) +
         (uint32_t)offset;
  memcpy(&g_host_ram[addr], src, len);
  return 1u;
}

uint8_t bs_extmem_read(uint16_t slot, uint16_t offset,
                       uint8_t *dst, uint16_t len) {
  uint32_t addr;
  if (dst == NULL || !check_bounds(slot, offset, len)) {
    return 0u;
  }
  addr = ((uint32_t)(slot % (HOST_MAX_KB / 32u)) * (uint32_t)BS_EXTMEM_SLOT_BYTES) +
         (uint32_t)offset;
  memcpy(dst, &g_host_ram[addr], len);
  return 1u;
}

#else /* Real Commodore 64 / 128 hardware ($DF00 REU, $DE00/$DFFE/$DFFF GeoRAM) */

#define REU_CMD     (*(volatile uint8_t *)0xDF01u)
#define REU_C64_LO  (*(volatile uint8_t *)0xDF02u)
#define REU_C64_HI  (*(volatile uint8_t *)0xDF03u)
#define REU_ADDR_LO (*(volatile uint8_t *)0xDF04u)
#define REU_ADDR_HI (*(volatile uint8_t *)0xDF05u)
#define REU_BANK    (*(volatile uint8_t *)0xDF06u)
#define REU_LEN_LO  (*(volatile uint8_t *)0xDF07u)
#define REU_LEN_HI  (*(volatile uint8_t *)0xDF08u)
#define REU_IMR     (*(volatile uint8_t *)0xDF09u)
#define REU_ACR     (*(volatile uint8_t *)0xDF0Au)
#define REU_EXT_SEG (*(volatile uint8_t *)0xDF0Bu)

#define GEORAM_WIN  ((volatile uint8_t *)0xDE00u)
#define GEORAM_PAGE (*(volatile uint8_t *)0xDFFEu)
#define GEORAM_BLK  (*(volatile uint8_t *)0xDFFFu)

#if defined(__clang__)
#define BS_EXT_NOINLINE __attribute__((noinline))
#else
#define BS_EXT_NOINLINE
#endif

static BS_EXT_NOINLINE void reu_dma(uint8_t cmd, volatile void *c64_ptr,
                                    uint8_t bank, uint16_t addr16,
                                    uint16_t len) {
  uint16_t c64_a = (uint16_t)c64_ptr;
  REU_C64_LO = (uint8_t)(c64_a & 0xFFu);
  REU_C64_HI = (uint8_t)(c64_a >> 8);
  REU_ADDR_LO = (uint8_t)(addr16 & 0xFFu);
  REU_ADDR_HI = (uint8_t)(addr16 >> 8);
  REU_BANK = bank;
  REU_LEN_LO = (uint8_t)(len & 0xFFu);
  REU_LEN_HI = (uint8_t)(len >> 8);
  REU_IMR = 0x00u;
  REU_ACR = 0x00u;
  REU_CMD = cmd; /* 0x90 = C64->REU, 0x91 = REU->C64 (immediate execute) */
}

static uint16_t probe_reu_kb(void) {
  static volatile uint8_t orig0, probe_b, readback, saved_hi;
  uint8_t bank;
  uint16_t detected = 0u;

  /* Register latch check at $DF02/$DF03. */
  REU_C64_LO = 0x55u;
  REU_C64_HI = 0xAAu;
  if (REU_C64_LO != 0x55u || REU_C64_HI != 0xAAu) {
    return 0u;
  }

  /* Save byte at REU offset 0 and write sentinel 0xA5. */
  reu_dma(0x91u, &orig0, 0u, 0u, 1u);
  probe_b = 0xA5u;
  reu_dma(0x90u, &probe_b, 0u, 0u, 1u);
  readback = 0u;
  reu_dma(0x91u, &readback, 0u, 0u, 1u);
  if (readback != 0xA5u) {
    return 0u;
  }

  /* Probe 64 KB bank powers-of-two: bank=2 (128 KB) .. bank=128 (8192 KB -> 16384 KB). */
  detected = 128u;
  for (bank = 2u; bank != 0u; bank <<= 1) {
    saved_hi = 0u;
    reu_dma(0x91u, &saved_hi, bank, 0u, 1u);
    probe_b = 0x5Au;
    reu_dma(0x90u, &probe_b, bank, 0u, 1u);
    readback = 0u;
    reu_dma(0x91u, &readback, 0u, 0u, 1u);
    reu_dma(0x90u, &saved_hi, bank, 0u, 1u);
    if (readback != 0xA5u) {
      break;
    }
    detected <<= 1;
  }
  /* Restore offset 0. */
  reu_dma(0x90u, &orig0, 0u, 0u, 1u);
  return detected;
}

static uint16_t probe_georam_kb(void) {
  uint8_t orig0, orig1, saved;
  uint16_t blk;
  uint16_t detected = 0u;

  GEORAM_BLK = 0u;
  GEORAM_PAGE = 0u;
  orig0 = GEORAM_WIN[0];
  GEORAM_WIN[0] = 0x5Au;
  if (GEORAM_WIN[0] != 0x5Au) {
    GEORAM_WIN[0] = orig0;
    return 0u;
  }
  GEORAM_WIN[0] = 0xA5u;
  if (GEORAM_WIN[0] != 0xA5u) {
    GEORAM_WIN[0] = orig0;
    return 0u;
  }

  /* Verify page-banking works (eliminates flat RAM / open-bus false positives). */
  GEORAM_PAGE = 1u;
  orig1 = GEORAM_WIN[0];
  GEORAM_WIN[0] = 0x3Cu;
  GEORAM_PAGE = 0u;
  if (GEORAM_WIN[0] != 0xA5u) {
    GEORAM_PAGE = 1u;
    GEORAM_WIN[0] = orig1;
    GEORAM_PAGE = 0u;
    GEORAM_WIN[0] = orig0;
    return 0u;
  }
  GEORAM_PAGE = 1u;
  GEORAM_WIN[0] = orig1;
  GEORAM_PAGE = 0u;

  /* Probe 16 KB block wraparound (512K = 32 blocks .. 4M = 256 blocks). */
  for (blk = 32u; blk <= 128u; blk <<= 1) {
    GEORAM_BLK = (uint8_t)blk;
    GEORAM_PAGE = 0u;
    saved = GEORAM_WIN[0];
    GEORAM_WIN[0] = 0x5Au;
    GEORAM_BLK = 0u;
    if (GEORAM_WIN[0] != 0xA5u) {
      GEORAM_BLK = (uint8_t)blk;
      GEORAM_WIN[0] = saved;
      detected = (uint16_t)(blk * 16u);
      break;
    }
    GEORAM_BLK = (uint8_t)blk;
    GEORAM_WIN[0] = saved;
    detected = (uint16_t)(blk * 32u);
  }

  GEORAM_BLK = 0u;
  GEORAM_PAGE = 0u;
  GEORAM_WIN[0] = orig0;
  return detected;
}

#ifdef BREADSURF_VDC
#include "breadsurf/c64_hw.h"

/* Idle VIC Screen RAM ($0480..$04FF) inside bottom 8 KiB Common RAM ($0000-$1FFF). */
#define BS_B1_BOUNCE ((uint8_t *)0x0480u)
#define BS_B1_BASE   0x2000u

static BS_EXT_NOINLINE uint8_t probe_c128_bank1(void) {
  uint8_t saved_b1;
  uint8_t saved_b0;
  uint8_t test_b;
  if (*(volatile uint8_t *)0x02A7u == 0u) {
    return 0u;
  }
  saved_b0 = *(volatile uint8_t *)BS_B1_BASE;
  bs_asm_c128_b1_read(BS_B1_BOUNCE, 1u, BS_B1_BASE);
  saved_b1 = BS_B1_BOUNCE[0];
  BS_B1_BOUNCE[0] = (uint8_t)(saved_b0 ^ 0xA5u);
  bs_asm_c128_b1_write(BS_B1_BOUNCE, 1u, BS_B1_BASE);
  BS_B1_BOUNCE[0] = 0u;
  bs_asm_c128_b1_read(BS_B1_BOUNCE, 1u, BS_B1_BASE);
  test_b = BS_B1_BOUNCE[0];
  BS_B1_BOUNCE[0] = saved_b1;
  bs_asm_c128_b1_write(BS_B1_BOUNCE, 1u, BS_B1_BASE);
  /* Verify Bank 1 retained sentinel and did NOT clobber Bank 0 $2000. */
  return (test_b == (uint8_t)(saved_b0 ^ 0xA5u) &&
          *(volatile uint8_t *)BS_B1_BASE == saved_b0)
             ? 1u
             : 0u;
}
#endif

#ifndef BREADSURF_80COL
/* Probe unlock-gated $DF0B 64 MB Extended REU (BreadSurf Cartridge & c64ermu). */
static uint8_t probe_reu_ext_segments(void) {
  uint8_t probe;
  REU_EXT_SEG = 0x45u;
  REU_EXT_SEG = 0x58u;
  REU_EXT_SEG = 0xFFu;
  probe = REU_EXT_SEG;
  if (probe == 0xFFu || (probe & 0x40u) == 0u) {
    return 0u;
  }
  REU_EXT_SEG = 0x00u;
  return (uint8_t)((probe & 0x03u) + 1u);
}
#endif

uint8_t bs_hw_detect_turbo_mhz(void) {
#ifndef BREADSURF_80COL
  if (g_info.ext_reu_segments >= 4u) {
    return 64u;
  }
  if (((*(volatile uint8_t *)0xD0BCu | *(volatile uint8_t *)0xD0B8u) & 0xC0u) == 0u) {
    return 20u;
  }
#endif
#ifdef BREADSURF_VDC
  return 2u;
#else
  return 1u;
#endif
}

bs_extmem_type_t bs_extmem_detect(bs_extmem_info_t *out) {
  uint16_t kb = probe_reu_kb();
  g_info.ext_reu_segments = 0u;
  g_info.size_kb = 0u;
  g_info.slot_count = 0u;
  g_info.type = BS_EXTMEM_NONE;
  if (kb > 0u) {
    g_info.type = BS_EXTMEM_REU;
    g_info.size_kb = kb;
    g_info.slot_count = (uint16_t)(kb >> 5);
#ifndef BREADSURF_80COL
    if (kb == 16384u) {
      uint8_t segs = probe_reu_ext_segments();
      if (segs > 1u) {
        g_info.ext_reu_segments = segs;
        g_info.slot_count = (uint16_t)((uint16_t)segs << 9);
      }
    }
#endif
  } else {
    kb = probe_georam_kb();
    if (kb > 0u) {
      g_info.type = BS_EXTMEM_GEORAM;
      g_info.size_kb = kb;
      g_info.slot_count = (uint16_t)(kb >> 5);
    }
#ifdef BREADSURF_VDC
    else if (probe_c128_bank1()) {
      g_info.type = BS_EXTMEM_C128_BANK1;
      g_info.size_kb = 56u;
      g_info.slot_count = 1u;
    }
#endif
  }
  g_info.turbo_mhz = bs_hw_detect_turbo_mhz();
  if (out != NULL) {
    *out = g_info;
  }
  return g_info.type;
}

const bs_extmem_info_t *bs_extmem_info(void) {
  return &g_info;
}

static BS_EXT_NOINLINE uint8_t extmem_xfer(uint16_t slot, uint16_t offset,
                                           uint8_t *buf, uint16_t len,
                                           uint8_t is_write) {
  uint16_t page256;
  uint8_t pg_off;
  if (buf == NULL || !check_bounds(slot, offset, len)) {
    return 0u;
  }
  if (len == 0u) {
    return 1u;
  }
  if (g_info.type == BS_EXTMEM_REU) {
#ifndef BREADSURF_80COL
    if (g_info.ext_reu_segments > 1u) {
      REU_EXT_SEG = (uint8_t)((slot >> 9) & 0x03u);
    }
#endif
    reu_dma(is_write ? 0x90u : 0x91u, buf, (uint8_t)((slot >> 1) & 0xFFu),
            (uint16_t)(((slot & 1u) << 15) | offset), len);
#ifndef BREADSURF_80COL
    if (g_info.ext_reu_segments > 1u) {
      REU_EXT_SEG = 0x00u; /* Restore Segment 0 for COOKIES.OVL compatibility */
    }
#endif
    return 1u;
  }
#ifdef BREADSURF_VDC
  if (g_info.type == BS_EXTMEM_C128_BANK1) {
    uint16_t b1_addr = (uint16_t)(BS_B1_BASE + offset);
    while (len > 0u) {
      uint8_t chunk = (len > 128u) ? 128u : (uint8_t)len;
      if (is_write) {
        memcpy(BS_B1_BOUNCE, buf, chunk);
        bs_asm_c128_b1_write(BS_B1_BOUNCE, chunk, b1_addr);
      } else {
        bs_asm_c128_b1_read(BS_B1_BOUNCE, chunk, b1_addr);
        memcpy(buf, BS_B1_BOUNCE, chunk);
      }
      buf += chunk;
      b1_addr = (uint16_t)(b1_addr + chunk);
      len = (uint16_t)(len - chunk);
    }
    return 1u;
  }
#endif
  page256 = (uint16_t)((slot << 7) | (offset >> 8));
  pg_off = (uint8_t)(offset & 0xFFu);
  while (len > 0u) {
    uint16_t chunk = (uint16_t)(256u - pg_off);
    uint16_t i;
    if (chunk > len) {
      chunk = len;
    }
    GEORAM_BLK = (uint8_t)(page256 >> 6);
    GEORAM_PAGE = (uint8_t)(page256 & 0x3Fu);
    for (i = 0u; i < chunk; ++i) {
      if (is_write) {
        GEORAM_WIN[pg_off + i] = *buf++;
      } else {
        *buf++ = GEORAM_WIN[pg_off + i];
      }
    }
    len = (uint16_t)(len - chunk);
    pg_off = 0u;
    ++page256;
  }
  return 1u;
}

uint8_t bs_extmem_write(uint16_t slot, uint16_t offset,
                        const uint8_t *src, uint16_t len) {
  return extmem_xfer(slot, offset, (uint8_t *)src, len, 1u);
}

uint8_t bs_extmem_read(uint16_t slot, uint16_t offset,
                       uint8_t *dst, uint16_t len) {
  return extmem_xfer(slot, offset, dst, len, 0u);
}

#endif
