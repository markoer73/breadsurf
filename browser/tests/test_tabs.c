/*
 * BreadSurf 64 - Hardware-Scaled Tab & History Budget Tests (BTM-002)
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/tabs.h"

#include <stdio.h>
#include <string.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_tabs_tests(void) {
  int failures = 0;
  bs_tab_manager_t mgr;
  uint8_t idx0, idx1, idx2, idx3, overflow;

  /* Stock 64 KB (0 KB extmem): 1 tab, 0 history */
  bs_tabs_init(&mgr, 40u, 0u);
  EXPECT(mgr.max_tabs == 1u, "stock 64K max_tabs == 1");
  EXPECT(mgr.history_slots == 0u, "stock 64K history_slots == 0");

  /* 128 KB REU (4 slots): 1 overlay + 2 tabs + 1 history */
  bs_tabs_init(&mgr, 80u, 128u);
  EXPECT(mgr.max_tabs == 2u, "128K max_tabs == 2");
  EXPECT(mgr.history_slots == 1u, "128K history_slots == 1");

  /* 512 KB REU/GeoRAM (16 slots): 40-col caps at 4, 80-col caps at 6 */
  bs_tabs_init(&mgr, 40u, 512u);
  EXPECT(mgr.max_tabs == 4u, "512K 40-col max_tabs == 4");
  bs_tabs_init(&mgr, 80u, 512u);
  EXPECT(mgr.max_tabs == 6u, "512K 80-col max_tabs == 6");

  /* 2 MB REU: 40-col caps at 4, 80-col caps at 8 */
  bs_tabs_init(&mgr, 40u, 2048u);
  EXPECT(mgr.max_tabs == 4u, "2MB 40-col max_tabs == 4");
  bs_tabs_init(&mgr, 80u, 2048u);
  EXPECT(mgr.max_tabs == 8u, "2MB 80-col max_tabs == 8");

  /* 16 MB REU: history_slots hard-capped at BS_MAX_HISTORY_SLOTS (64) */
  bs_tabs_init(&mgr, 80u, 16384u);
  EXPECT(mgr.history_slots == BS_MAX_HISTORY_SLOTS,
         "16MB history hard-capped at 64");

  /* Abuse case: opening beyond max_tabs fails closed */
  bs_tabs_init(&mgr, 40u, 2048u);
  idx0 = bs_tabs_open(&mgr, BS_TAB_WEB, "c64ermu", "https://c64ermu.com/");
  idx1 = bs_tabs_open(&mgr, BS_TAB_BBS, "BBS Dir", "about:bbs");
  idx2 = bs_tabs_open(&mgr, BS_TAB_GOPHER, "Gopher",
                      "gopher://gopher.c64ermu.online:70/");
  idx3 = bs_tabs_open(&mgr, BS_TAB_FTP, "Zimmers", "ftp://ftp.zimmers.net/");
  overflow = bs_tabs_open(&mgr, BS_TAB_WEB, "Extra", "http://example.com/");
  EXPECT(idx0 != 0xFFu && idx1 != 0xFFu && idx2 != 0xFFu && idx3 != 0xFFu,
         "open up to 4 tabs in 40-col");
  EXPECT(overflow == 0xFFu, "5th tab in 40-col fails closed");
  EXPECT(mgr.tab_count == 4u, "tab_count stays 4");

  /* Background unread badge clears on activation */
  bs_tabs_mark_unread(&mgr, idx1);
  EXPECT(mgr.tabs[idx1].unread == 1u, "background tab marked unread");
  bs_tabs_mark_unread(&mgr, idx3);
  EXPECT(mgr.tabs[idx3].unread == 0u, "active tab never marked unread");
  EXPECT(bs_tabs_activate(&mgr, idx1) == 1u, "switch to BBS tab");
  EXPECT(mgr.tabs[idx1].unread == 0u, "unread cleared on focus");

  /* Closing tabs leaves at least 1 tab open */
  EXPECT(bs_tabs_close(&mgr, idx3) == 1u, "close 4th tab");
  EXPECT(bs_tabs_close(&mgr, idx2) == 1u, "close 3rd tab");
  EXPECT(bs_tabs_close(&mgr, idx1) == 1u, "close 2nd tab");
  EXPECT(bs_tabs_close(&mgr, idx0) == 0u, "cannot close last open tab");
  EXPECT(mgr.tab_count == 1u, "1 tab remains open");

  /* Per-tab Back/Forward history + visited link ring */
  bs_tabs_nav_push(&mgr, idx0, "https://c64ermu.com/retro/html");
  bs_tabs_nav_push(&mgr, idx0, "https://c64ermu.com/retro/music");
  EXPECT(bs_tabs_can_back(&mgr, idx0) == 1u, "can go back");
  EXPECT(bs_tabs_go_back(&mgr, idx0) == 1u, "go back to /retro/html");
  EXPECT(strcmp(mgr.tabs[idx0].url, "https://c64ermu.com/retro/html") == 0,
         "back URL matches");
  EXPECT(bs_tabs_can_forward(&mgr, idx0) == 1u, "can go forward");
  EXPECT(bs_tabs_go_forward(&mgr, idx0) == 1u, "go forward to /retro/music");
  EXPECT(strcmp(mgr.tabs[idx0].url, "https://c64ermu.com/retro/music") == 0,
         "forward URL matches");

  bs_visited_clear();
  EXPECT(bs_visited_check("https://c64ermu.com/retro/html") == 0u, "unvisited");
  bs_visited_mark("https://c64ermu.com/retro/html");
  EXPECT(bs_visited_check("HTTPS://C64ERMU.COM/retro/html") == 1u, "visited");

  return failures;
}
