/*
 * BreadSurf 64 - Host C Unit Tests for 1351 Mouse Driver & Hit-Testing
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/mouse.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/tabs.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int run_mouse_tests(void) {
  bs_mouse_state_t st;
  bs_tab_manager_t mgr;
  bs_hit_result_t hit;

  /* 1. 7-bit & 8-bit 1351 POT wrap arithmetic */
  assert(bs_mouse_pot_delta(100u, 100u) == 0);
  assert(bs_mouse_pot_delta(105u, 100u) == 5);
  assert(bs_mouse_pot_delta(95u, 100u) == -5);
  /* Real 1351 7-bit wrap (64..191) */
  assert(bs_mouse_pot_delta(65u, 191u) == 2);
  assert(bs_mouse_pot_delta(190u, 65u) == -3);
  /* 8-bit counter wrap (0..255) */
  assert(bs_mouse_pot_delta(1u, 254u) == 3);
  assert(bs_mouse_pot_delta(255u, 2u) == -3);

  /* 2. Init centers cursor and first sample sets baseline without jumping */
  bs_mouse_state_init(&st);
  assert(st.x == 160u);
  assert(st.y == 100u);
  bs_mouse_apply_sample(&st, 128u, 128u, 0u, 0u);
  assert(st.x == 160u);
  assert(st.y == 100u);

  /* 3. Movement: +POTX moves right, +POTY moves UP (standard 1351 polarity) */
  bs_mouse_apply_sample(&st, 138u, 138u, 0u, 0u);
  assert(st.x == 170u);
  assert(st.y == 90u);

  /* 4. Screen boundary clamping */
  bs_mouse_apply_sample(&st, 138u, 188u, 0u, 0u); /* y -> 40 */
  bs_mouse_apply_sample(&st, 138u, 238u, 0u, 0u); /* y -> 0 (clamped) */
  assert(st.y == 0u);

  /* 5. Button press edge detection (fires once on transition, not while held) */
  bs_mouse_apply_sample(&st, 138u, 238u, 1u, 0u);
  assert(st.left_down == 1u && st.left_clicked == 1u);
  assert(st.right_down == 0u && st.right_clicked == 0u);
  bs_mouse_apply_sample(&st, 138u, 238u, 1u, 1u);
  assert(st.left_down == 1u && st.left_clicked == 0u);
  assert(st.right_down == 1u && st.right_clicked == 1u);
  bs_mouse_apply_sample(&st, 138u, 238u, 0u, 0u);
  assert(st.left_down == 0u && st.left_clicked == 0u);
  assert(st.right_down == 0u && st.right_clicked == 0u);

  /* 6. UI Chrome Hit-Testing */
  bs_tabs_init(&mgr, 40u, 2048u);
  bs_tabs_open(&mgr, BS_TAB_WEB, "Speed", "https://c64ermu.com/retro");
  bs_tabs_open(&mgr, BS_TAB_BBS, "BBS", "about:bbs");

  /* Tab 0 occupies row 0, cols 0..7 -> pixels x=0..63, y=0..7 */
  bs_mouse_hit_test(&mgr, 16u, 3u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 0u);

  /* Tab 1 occupies row 0, cols 9..16 -> pixels x=72..135, y=0..7 */
  bs_mouse_hit_test(&mgr, 80u, 4u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 1u);

  /* [+] button occupies row 0, cols 36..39 -> pixels x=288..319, y=0..7 */
  bs_mouse_hit_test(&mgr, 296u, 4u, &hit);
  assert(hit.kind == BS_HIT_NEW_TAB);

  /* Status bar SID:ON/OFF occupies row 24, cols 31..39 -> pixels x=248..319, y=192..199 */
  bs_mouse_hit_test(&mgr, 280u, 195u, &hit);
  assert(hit.kind == BS_HIT_SID_TOGGLE);

  /* Address bar occupies row 1 (y=8..15) */
  bs_mouse_hit_test(&mgr, 100u, 11u, &hit);
  assert(hit.kind == BS_HIT_ADDR_BAR);

  /* Speed Dial clickable links on active Web tab (Tab 0) */
  bs_tabs_activate(&mgr, 0u);
  bs_mouse_hit_test(&mgr, 200u, 8u * 8u + 3u, &hit); /* [+] New Web Tab */
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_NEW_TAB);
  bs_mouse_hit_test(&mgr, 60u, 10u * 8u + 3u, &hit); /* [B] Open BBS Tab */
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_OPEN_BBS);
  bs_mouse_hit_test(&mgr, 200u, 10u * 8u + 3u, &hit); /* [C] about:cache */
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_OPEN_CACHE);
  bs_mouse_hit_test(&mgr, 60u, 12u * 8u + 3u, &hit); /* [F7] Context Menu */
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_CTX_MENU);
  bs_mouse_hit_test(&mgr, 200u, 12u * 8u + 3u, &hit); /* [M] SID Mute/Bel */
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_TOGGLE_SID);

  /* BBS Phonebook entries on active BBS tab (Tab 1, rows 6..) */
  bs_tabs_activate(&mgr, 1u);
  bs_mouse_hit_test(&mgr, 80u, 6u * 8u + 3u, &hit); /* Entry 0 */
  assert(hit.kind == BS_HIT_BBS_ENTRY && hit.index == 0u);
  bs_mouse_hit_test(&mgr, 80u, 8u * 8u + 3u, &hit); /* Entry 2 */
  assert(hit.kind == BS_HIT_BBS_ENTRY && hit.index == 2u);
  bs_mouse_hit_test(&mgr, 80u, 22u * 8u + 3u, &hit); /* Footer hint -> NONE */
  assert(hit.kind == BS_HIT_NONE);

  /* Viewport empty area returns BS_HIT_NONE */
  bs_tabs_activate(&mgr, 0u);
  bs_mouse_hit_test(&mgr, 160u, 160u, &hit);
  assert(hit.kind == BS_HIT_NONE);

  /* 7. 80-column Hi-Res UI Chrome Hit-Testing (Standard & Smooth modes) */
  bs_tabs_init(&mgr, 80u, 2048u);
  bs_tabs_open(&mgr, BS_TAB_WEB, "Speed", "https://c64ermu.com/retro");
  bs_tabs_open(&mgr, BS_TAB_WEB, "Tab2", "https://c64ermu.com/2");
  bs_tabs_open(&mgr, BS_TAB_WEB, "Tab3", "https://c64ermu.com/3");
  bs_tabs_open(&mgr, BS_TAB_WEB, "Tab4", "https://c64ermu.com/4");
  bs_tabs_activate(&mgr, 0u);

  /* Standard mode: Tab bar on row 0 (stride 16 col80 = 64 px), [+] at x=288..315 */
  mgr.scroll_mode = BS_SCROLL_STANDARD;
  bs_mouse_hit_test(&mgr, 20u, 4u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 0u);
  bs_mouse_hit_test(&mgr, 84u, 4u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 1u);
  bs_mouse_hit_test(&mgr, 148u, 4u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 2u);
  bs_mouse_hit_test(&mgr, 212u, 4u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 3u);
  bs_mouse_hit_test(&mgr, 288u, 4u, &hit);
  assert(hit.kind == BS_HIT_NEW_TAB);
  bs_mouse_hit_test(&mgr, 296u, 4u, &hit);
  assert(hit.kind == BS_HIT_NEW_TAB);
  bs_mouse_hit_test(&mgr, 315u, 4u, &hit);
  assert(hit.kind == BS_HIT_NEW_TAB);

  /* 80-col Welcome screen shortcuts on row vp_start + 5 (row 7 in Standard)
   * Text at col80=2: "[1-4]Tab [+]New [X]Cls [B]BBS [C]Cache"
   * Cell40 centers: [+]New=col 5 (x=44), [X]Cls=col 9 (x=76), [B]BBS=col 13 (x=104), [C]Cache=col 17 (x=136). */
  bs_mouse_hit_test(&mgr, 44u, 7u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_NEW_TAB);
  bs_mouse_hit_test(&mgr, 76u, 7u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_CLOSE_TAB);
  bs_mouse_hit_test(&mgr, 104u, 7u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_OPEN_BBS);
  bs_mouse_hit_test(&mgr, 136u, 7u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_OPEN_CACHE);

  /* 80-col status bar row 24: "SID:ON/OFF" sits around col80 34..45 (cell40 17..22) */
  bs_mouse_hit_test(&mgr, 148u, 195u, &hit);
  assert(hit.kind == BS_HIT_SID_TOGGLE);
  bs_mouse_hit_test(&mgr, 280u, 195u, &hit);
  assert(hit.kind == BS_HIT_NONE);

  /* Smooth mode: Tab bar moves to row 22, Address bar to row 23, row 0 is viewport */
  mgr.scroll_mode = BS_SCROLL_SMOOTH;
  bs_mouse_hit_test(&mgr, 296u, 22u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_NEW_TAB);
  bs_mouse_hit_test(&mgr, 84u, 22u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_TAB && hit.index == 1u);
  bs_mouse_hit_test(&mgr, 100u, 23u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_ADDR_BAR);
  bs_mouse_hit_test(&mgr, 296u, 4u, &hit);
  assert(hit.kind == BS_HIT_NONE);
  /* Smooth mode Welcome screen shortcuts move up to row 5 */
  bs_mouse_hit_test(&mgr, 44u, 5u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_SHORTCUT && hit.index == BS_SHORTCUT_NEW_TAB);

  /* 8. Clickable [STOP] button & abuse guard when not loading */
  mgr.loading = 0u;
  bs_mouse_hit_test(&mgr, 296u, 23u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_ADDR_BAR);
  mgr.loading = 1u;
  bs_mouse_hit_test(&mgr, 272u, 23u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_STOP);
  bs_mouse_hit_test(&mgr, 315u, 23u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_STOP);
  bs_mouse_hit_test(&mgr, 100u, 23u * 8u + 4u, &hit);
  assert(hit.kind == BS_HIT_ADDR_BAR);

  mgr.scroll_mode = BS_SCROLL_STANDARD;
  bs_mouse_hit_test(&mgr, 296u, 11u, &hit);
  assert(hit.kind == BS_HIT_STOP);
  bs_mouse_hit_test(&mgr, 100u, 11u, &hit);
  assert(hit.kind == BS_HIT_ADDR_BAR);

  bs_tabs_init(&mgr, 40u, 2048u);
  mgr.loading = 1u;
  bs_mouse_hit_test(&mgr, 296u, 11u, &hit);
  assert(hit.kind == BS_HIT_STOP);
  mgr.loading = 0u;
  bs_mouse_hit_test(&mgr, 296u, 11u, &hit);
  assert(hit.kind == BS_HIT_ADDR_BAR);

  /* 9. Animated emptying + 180-deg rotating hourglass busy cursor (8 frames) */
  {
    uint8_t arrow[63];
    uint8_t frames[8][63];
    uint8_t f, r;
    bs_mouse_render_cursor_bitmap(BS_CURSOR_ARROW, 0u, arrow);
    assert(arrow[0] == 0x80u && arrow[62] == 0x00u);
    for (f = 0u; f < 8u; ++f) {
      uint8_t nz = 0u;
      bs_mouse_render_cursor_bitmap(BS_CURSOR_BUSY, f, frames[f]);
      for (r = 0u; r < 21u; ++r) {
        assert(frames[f][r * 3u + 2u] == 0x00u);
        if (r >= 14u) {
          assert(frames[f][r * 3u] == 0x00u && frames[f][r * 3u + 1u] == 0x00u);
        }
        nz = (uint8_t)(nz | frames[f][r * 3u] | frames[f][r * 3u + 1u]);
      }
      assert(nz != 0u);
      assert(memcmp(frames[f], arrow, 63u) != 0);
    }
    for (f = 0u; f < 8u; ++f) {
      uint8_t g;
      for (g = (uint8_t)(f + 1u); g < 8u; ++g) {
        assert(memcmp(frames[f], frames[g], 63u) != 0);
      }
    }
    /* Geometry: frame 0 upright cap, frame 6 90-deg horiz, frame 7 mirrors frame 5 */
    assert(frames[0][0] == 0xFFu);
    assert(frames[6][0] == 0x00u && frames[6][1] == 0x00u);
    assert(frames[6][3] == 0x80u && frames[6][4] == 0x08u);
    for (r = 0u; r < 14u; ++r) {
      assert(frames[7][r * 3u] == frames[5][(13u - r) * 3u]);
      assert(frames[7][r * 3u + 1u] == frames[5][(13u - r) * 3u + 1u]);
    }

    bs_mouse_state_init(&st);
    assert(st.cursor_mode == BS_CURSOR_ARROW);
    assert(bs_mouse_anim_tick(&st) == 0u);
    bs_mouse_set_cursor_mode(&st, BS_CURSOR_BUSY);
    assert(st.cursor_mode == BS_CURSOR_BUSY && st.anim_frame == 0u);
    for (f = 0u; f < 9u; ++f) {
      assert(bs_mouse_anim_tick(&st) == 0u);
    }
    assert(bs_mouse_anim_tick(&st) == 1u && st.anim_frame == 1u);
    for (f = 0u; f < 30u; ++f) {
      (void)bs_mouse_anim_tick(&st);
    }
    assert(st.anim_frame == 4u);
    for (f = 0u; f < 10u; ++f) {
      (void)bs_mouse_anim_tick(&st);
    }
    assert(st.anim_frame == 5u);
    for (f = 0u; f < 30u; ++f) {
      (void)bs_mouse_anim_tick(&st);
    }
    assert(st.anim_frame == 0u);
    bs_mouse_set_cursor_mode(&st, BS_CURSOR_ARROW);
    assert(st.cursor_mode == BS_CURSOR_ARROW && st.anim_frame == 0u &&
           st.anim_tick == 0u);

    /* 10. Working-in-background cursor (BS_CURSOR_LOADING):
     *     Arrow pointer (bytes 0..1) + 7x9 mini spinning hourglass (byte 2, rows 10..18). */
    {
      uint8_t lframes[8][63];
      for (f = 0u; f < 8u; ++f) {
        uint8_t nz2 = 0u;
        bs_mouse_render_cursor_bitmap(BS_CURSOR_LOADING, f, lframes[f]);
        for (r = 0u; r < 21u; ++r) {
          assert(lframes[f][r * 3u] == arrow[r * 3u]);
          assert(lframes[f][r * 3u + 1u] == arrow[r * 3u + 1u]);
          if (r < 10u || r > 18u) {
            assert(lframes[f][r * 3u + 2u] == 0x00u);
          } else {
            nz2 = (uint8_t)(nz2 | lframes[f][r * 3u + 2u]);
          }
        }
        assert(nz2 != 0u);
      }
      for (f = 0u; f < 8u; ++f) {
        uint8_t g;
        for (g = (uint8_t)(f + 1u); g < 8u; ++g) {
          assert(memcmp(lframes[f], lframes[g], 63u) != 0);
        }
      }
      for (r = 0u; r < 9u; ++r) {
        assert(lframes[7][(10u + r) * 3u + 2u] == lframes[5][(18u - r) * 3u + 2u]);
      }
      bs_mouse_set_cursor_mode(&st, BS_CURSOR_LOADING);
      assert(st.cursor_mode == BS_CURSOR_LOADING && st.anim_frame == 0u);
      for (f = 0u; f < 10u; ++f) {
        (void)bs_mouse_anim_tick(&st);
      }
      assert(st.anim_frame == 1u);
    }
  }

  /* 11. Zero-cable USB 2.0 / Bluetooth 5.0 HID Mailbox ($DE28-$DE2A) polling */
  {
    uint8_t hl = 0u;
    uint8_t hr = 0u;
    bs_mouse_state_init(&st);
    /* Bit 7 clear -> inactive; ignored completely. */
    assert(bs_mouse_apply_hid_mailbox(&st, 0x00u, 25, -15, &hl, &hr) == 0u);
    assert(st.x == 160u && st.y == 100u && hl == 0u && hr == 0u);
    /* Bit 7 set + signed mouse deltas (+20, +12) + left mouse button (bit 6 low). */
    assert(bs_mouse_apply_hid_mailbox(&st, 0xBFu, 20, 12, &hl, &hr) == 1u);
    assert(st.x == 180u && st.y == 112u && hl == 1u && hr == 0u);
    /* Bit 7 set + joystick Up/Left (bits 0,2 low) + right mouse button (bit 5 low). */
    hl = 0u;
    hr = 0u;
    assert(bs_mouse_apply_hid_mailbox(&st, 0xDAu, 0, 0, &hl, &hr) == 1u);
    assert(st.x < 180u && st.y < 112u && hl == 0u && hr == 1u);
    /* Bit 7 set + joystick Fire (bit 4 low) -> left click + top clamp. */
    hl = 0u;
    hr = 0u;
    assert(bs_mouse_apply_hid_mailbox(&st, 0xEFu, -127, -127, &hl, &hr) == 1u);
    assert(st.y == 0u && hl == 1u && hr == 0u);
  }

  /* 12. C128 VDC hardware cursor cell mapping (80x25 & 80x50i) and R10 modes */
  {
    assert(bs_vdc_cursor_cell(0u, 0u, 25u) == 0u);
    assert(bs_vdc_cursor_cell(160u, 100u, 25u) == 12u * 80u + 40u);
    assert(bs_vdc_cursor_cell(319u, 199u, 25u) == 24u * 80u + 79u);
    assert(bs_vdc_cursor_cell(319u, 199u, 50u) == 49u * 80u + 79u);
    assert(bs_vdc_cursor_cell(400u, 300u, 25u) == 24u * 80u + 79u);
    assert(bs_vdc_cursor_r10(BS_CURSOR_ARROW) == 0x00u);
    assert(bs_vdc_cursor_r10(BS_CURSOR_LOADING) == 0x40u);
    assert(bs_vdc_cursor_r10(BS_CURSOR_BUSY) == 0x64u);
  }

  printf("  [OK] test_mouse\n");
  return 0;
}
