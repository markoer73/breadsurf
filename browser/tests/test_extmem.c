/*
 * BreadSurf 64 - Extended Memory (REU / GeoRAM / Stock 64K) Tests (BTM-002)
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/extmem.h"

#include <stdio.h>
#include <string.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_extmem_tests(void) {
  int failures = 0;
  bs_extmem_info_t info;
  uint8_t src[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  uint8_t dst[16];

  /* Stock 64 KB (0 KB extmem): fail closed on read/write without crashing */
  bs_extmem_host_configure(BS_EXTMEM_NONE, 0u);
  EXPECT(bs_extmem_detect(&info) == BS_EXTMEM_NONE, "detect Stock 64K");
  EXPECT(info.size_kb == 0u && info.slot_count == 0u, "0 slots on Stock 64K");
  EXPECT(bs_extmem_write(0u, 0u, src, 16u) == 0u, "reject write on Stock 64K");
  EXPECT(bs_extmem_read(0u, 0u, dst, 16u) == 0u, "reject read on Stock 64K");

  /* REU 512 KB (16 slots): bounds & 16-bit overflow abuse cases */
  bs_extmem_host_configure(BS_EXTMEM_REU, 512u);
  EXPECT(bs_extmem_detect(&info) == BS_EXTMEM_REU, "detect REU");
  EXPECT(info.slot_count == 16u, "512K has 16 x 32K slots");
  EXPECT(bs_extmem_write(16u, 0u, src, 16u) == 0u, "reject out-of-range slot");
  EXPECT(bs_extmem_write(0u, 32760u, src, 16u) == 0u,
         "reject slot boundary overrun");
  EXPECT(bs_extmem_write(0u, 65530u, src, 16u) == 0u,
         "reject uint16 offset+len wraparound");

  /* Valid REU slot round-trip */
  memset(dst, 0, sizeof(dst));
  EXPECT(bs_extmem_write(3u, 1024u, src, 16u) == 1u, "write REU slot 3");
  EXPECT(bs_extmem_read(3u, 1024u, dst, 16u) == 1u, "read REU slot 3");
  EXPECT(memcmp(src, dst, 16u) == 0, "REU round-trip matches byte-for-byte");

  /* GeoRAM 512 KB round-trip */
  bs_extmem_host_configure(BS_EXTMEM_GEORAM, 512u);
  EXPECT(bs_extmem_detect(&info) == BS_EXTMEM_GEORAM, "detect GeoRAM");
  memset(dst, 0, sizeof(dst));
  EXPECT(bs_extmem_write(1u, 250u, src, 16u) == 1u,
         "write GeoRAM across 256-byte page boundary");
  EXPECT(bs_extmem_read(1u, 250u, dst, 16u) == 1u,
         "read GeoRAM across 256-byte page boundary");
  EXPECT(memcmp(src, dst, 16u) == 0, "GeoRAM cross-page round-trip matches");

  return failures;
}
