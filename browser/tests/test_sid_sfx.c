/*
 * BreadSurf 64 - Clean-Room SID SFX Sequencer Tests
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/sid_sfx.h"

#include <stdio.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_sid_sfx_tests(void) {
  int failures = 0;
  uint8_t frame;

  bs_sid_init();
  EXPECT(bs_sid_is_muted() == 0u, "unmuted by default");
  EXPECT(bs_sid_active() == 0u, "idle after init");

  /* Opt-in UI clicks are OFF by default */
  bs_sid_play(BS_SFX_UI_CLICK);
  EXPECT(bs_sid_active() == 0u, "UI clicks ignored while disabled");

  /* Terminal BEL plays and terminates cleanly (never stuck gate!) */
  bs_sid_play(BS_SFX_BEL);
  EXPECT(bs_sid_active() == 1u, "BEL becomes active");
  EXPECT((bs_sid_host_reg(0x04u) & 0x01u) != 0u, "Voice 1 gate asserted");
  for (frame = 0u; frame < 60u; ++frame) {
    bs_sid_tick();
  }
  EXPECT(bs_sid_active() == 0u, "BEL completes within 60 frames");
  EXPECT((bs_sid_host_reg(0x04u) & 0x01u) == 0u, "Voice 1 gate released");

  /* Global mute silences master volume ($D418) and blocks new triggers */
  bs_sid_set_muted(1u);
  EXPECT(bs_sid_host_reg(0x18u) == 0x00u, "master volume zeroed when muted");
  bs_sid_play(BS_SFX_DOWNLOAD_OK);
  EXPECT(bs_sid_active() == 0u, "SFX ignored while muted");

  /* Clean-room 2-voice SID background music (Voices 2 & 3) */
  bs_sid_set_muted(0u);
  bs_sid_music_set(1u);
  bs_sid_tick();
  EXPECT(bs_sid_music_is_playing() == 1u, "music playing");
  EXPECT((bs_sid_host_reg(0x0Bu) & 0x01u) != 0u, "Voice 2 gate asserted");
  EXPECT((bs_sid_host_reg(0x12u) & 0x01u) != 0u, "Voice 3 gate asserted");
  bs_sid_music_set(0u);
  EXPECT(bs_sid_music_is_playing() == 0u, "music stopped");
  EXPECT((bs_sid_host_reg(0x0Bu) & 0x01u) == 0u, "Voice 2 gate released");
  EXPECT((bs_sid_host_reg(0x12u) & 0x01u) == 0u, "Voice 3 gate released");

  /* Boot chime plays and terminates cleanly */
  bs_sid_init();
  bs_sid_play(BS_SFX_BOOT);
  EXPECT(bs_sid_active() == 1u, "boot chime becomes active");
  EXPECT((bs_sid_host_reg(0x01u) & 0x3Fu) == 0x28u, "boot chime note 1: Middle C");
  for (frame = 0u; frame < 10u; ++frame) {
    bs_sid_tick();
  }
  EXPECT(bs_sid_active() == 1u, "boot chime continues");
  for (frame = 0u; frame < 60u; ++frame) {
    bs_sid_tick();
  }
  EXPECT(bs_sid_active() == 0u, "boot chime completes within 60 frames");

  return failures;
}
