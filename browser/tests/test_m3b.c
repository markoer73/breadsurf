/*
 * BreadSurf 64 - M3b REU Page Cache, 8 KB Overlay Swapper & SLIP Tests
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/extmem.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/overlay_mgr.h"
#include "breadsurf/page_cache.h"
#include "breadsurf/web_client.h"

#include <stdio.h>
#include <string.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_m3b_tests(void) {
  int failures = 0;
  bs_extmem_info_t info;
  static bs_page_doc_t doc;
  static bs_page_doc_t out;
  uint16_t scroll = 0u;
  uint8_t pkt[24];
  uint8_t wire[64];
  uint8_t rx_buf[BS_NET_MTU];
  bs_slip_rx_t rx;
  uint16_t wlen, i, got;
  uint8_t ovl_img[BS_OVL_HEADER_BYTES + 32u];
  uint8_t ovl_win[64];
  uint16_t csum;

  /* 1. REU Page Cache round-trip & stale URL rejection */
  bs_extmem_host_configure(BS_EXTMEM_REU, 2048u);
  bs_extmem_detect(&info);
  bs_cache_init();
  bs_doc_clear(&doc);
  doc.loaded = 1u;
  doc.is_https = 1u;
  strcpy(doc.title, "Cached");
  bs_doc_append_line(&doc, "REU Instant Restore", 1u);

  EXPECT(bs_cache_store(2u, 0u, 0u, "https://c64ermu.com/retro", 7u, &doc) == 1u,
         "store REU cache entry");
  EXPECT(bs_cache_load(2u, 0u, 0u, "https://c64ermu.com/retro", &scroll, &out) == 1u,
         "load REU cache entry");
  EXPECT(scroll == 7u && strcmp(out.lines[0], "REU Instant Restore") == 0,
         "restored content & scroll match");
  EXPECT(bs_cache_load(2u, 0u, 0u, "https://other.example/", &scroll, &out) == 0u,
         "mismatched URL misses cache");

  /* 2. Overlay Swapper verification & tamper rejection */
  bs_ovl_init(1u);
  memset(ovl_img, 0, sizeof(ovl_img));
  ovl_img[0] = 'B'; ovl_img[1] = 'S'; ovl_img[2] = 'O'; ovl_img[3] = 'V';
  ovl_img[4] = BS_OVL_WEB;
  ovl_img[6] = 32u;
  memset(ovl_img + BS_OVL_HEADER_BYTES, 0xEA, 32u);
  csum = bs_ovl_checksum(ovl_img + BS_OVL_HEADER_BYTES, 32u);
  ovl_img[8] = (uint8_t)(csum & 0xFFu);
  ovl_img[9] = (uint8_t)(csum >> 8);
  EXPECT(bs_ovl_register(BS_OVL_WEB, ovl_img, sizeof(ovl_img)) == 1u,
         "register valid overlay");
  EXPECT(bs_ovl_load(BS_OVL_WEB, ovl_win, sizeof(ovl_win)) == 1u,
         "load overlay from REU");
  EXPECT(ovl_win[0] == 0xEAu && ovl_win[31] == 0xEAu, "overlay bytes intact");
  ovl_img[BS_OVL_HEADER_BYTES] ^= 0xFFu;
  EXPECT(bs_ovl_register(BS_OVL_WEB, ovl_img, sizeof(ovl_img)) == 0u,
         "reject tampered overlay checksum");

  /* 3. RFC 1055 SLIP encode/decode round-trip */
  memset(pkt, 0, sizeof(pkt));
  pkt[0] = 0x45u; pkt[3] = 24u; pkt[16] = 0xC0u; pkt[17] = 0xDBu; pkt[23] = 0x5Au;
  wlen = bs_slip_encode(pkt, sizeof(pkt), wire, sizeof(wire));
  EXPECT(wlen > sizeof(pkt) + 3u, "SLIP escaped END and ESC");
  bs_slip_rx_init(&rx, rx_buf, sizeof(rx_buf));
  got = 0u;
  for (i = 0u; i < wlen; ++i) {
    uint16_t n = bs_slip_rx_feed(&rx, wire[i]);
    if (n > 0u) got = n;
  }
  EXPECT(got == sizeof(pkt) && memcmp(rx_buf, pkt, sizeof(pkt)) == 0,
         "SLIP decoded packet matches byte-for-byte");

  if (failures == 0) {
    printf("  [OK] test_m3b\n");
  }
  return failures;
}
