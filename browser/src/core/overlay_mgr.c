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

#include "breadsurf/overlay_mgr.h"

#include "breadsurf/extmem.h"

#include <stddef.h>
#include <string.h>

typedef struct {
  uint8_t present;
  uint16_t payload_len;
  uint16_t checksum;
} bs_ovl_entry_t;

static uint8_t g_ovl_slots = 0u;
static uint8_t g_active_ovl = BS_OVL_NONE;
static uint16_t g_swap_count = 0u;
static bs_ovl_entry_t g_ovls[BS_OVL_MAX_COUNT];

uint16_t bs_ovl_checksum(const uint8_t *data, uint16_t len) {
  uint8_t s1 = 0xA5u;
  uint8_t s2 = 0x5Au;
  uint16_t i;
  for (i = 0u; i < len; ++i) {
    s1 = (uint8_t)(s1 + data[i]);
    s2 = (uint8_t)(s2 ^ s1);
  }
  return (uint16_t)(((uint16_t)s2 << 8) | s1);
}

void bs_ovl_init(uint8_t overlay_slots) {
  g_ovl_slots = overlay_slots;
  g_active_ovl = BS_OVL_NONE;
  g_swap_count = 0u;
  memset(g_ovls, 0, sizeof(g_ovls));
}

uint8_t bs_ovl_register(uint8_t id, const uint8_t *image, uint16_t image_len) {
  uint16_t plen;
  uint16_t expect_csum;
  uint16_t slot;
  uint16_t off;

  if (id >= BS_OVL_MAX_COUNT || g_ovl_slots == 0u || image == NULL ||
      image_len < BS_OVL_HEADER_BYTES) {
    return 0u;
  }
  if (image[0] != 'B' || image[1] != 'S' || image[2] != 'O' || image[3] != 'V') {
    return 0u;
  }
  if (image[4] != id) {
    return 0u;
  }
  plen = (uint16_t)image[6] | ((uint16_t)image[7] << 8);
  expect_csum = (uint16_t)image[8] | ((uint16_t)image[9] << 8);
  if (plen == 0u || plen > BS_OVL_MAX_PAYLOAD ||
      (uint16_t)(BS_OVL_HEADER_BYTES + plen) != image_len) {
    return 0u;
  }
  if (bs_ovl_checksum(image + BS_OVL_HEADER_BYTES, plen) != expect_csum) {
    return 0u;
  }

  /* Pack 4 x 8 KiB overlays inside each 32 KiB extmem overlay slot. */
  slot = (uint16_t)(id >> 2);
  if (slot >= g_ovl_slots) {
    return 0u;
  }
  off = (uint16_t)(((uint16_t)(id & 3u)) << 13);
  if (!bs_extmem_write(slot, off, image + BS_OVL_HEADER_BYTES, plen)) {
    return 0u;
  }
  g_ovls[id].present = 1u;
  g_ovls[id].payload_len = plen;
  g_ovls[id].checksum = expect_csum;
  return 1u;
}

uint8_t bs_ovl_load(uint8_t id, uint8_t *target_window, uint16_t window_max) {
  uint16_t slot;
  uint16_t off;
  const bs_ovl_entry_t *e;

  if (id >= BS_OVL_MAX_COUNT || target_window == NULL || !g_ovls[id].present) {
    return 0u;
  }
  if (g_active_ovl == id) {
    return 1u; /* O(1) fast path: already resident in window. */
  }
  e = &g_ovls[id];
  if (e->payload_len > window_max) {
    return 0u;
  }
  slot = (uint16_t)(id >> 2);
  off = (uint16_t)(((uint16_t)(id & 3u)) << 13);
  if (!bs_extmem_read(slot, off, target_window, e->payload_len)) {
    return 0u;
  }
  if (bs_ovl_checksum(target_window, e->payload_len) != e->checksum) {
    g_active_ovl = BS_OVL_NONE;
    return 0u;
  }
  g_active_ovl = id;
  ++g_swap_count;
  return 1u;
}

uint8_t bs_ovl_active_id(void) {
  return g_active_ovl;
}

uint16_t bs_ovl_swap_count(void) {
  return g_swap_count;
}
