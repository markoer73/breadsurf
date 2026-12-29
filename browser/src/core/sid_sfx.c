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

#include "breadsurf/sid_sfx.h"

#include <string.h>

typedef struct {
  uint8_t freq_hi;
  uint8_t waveform;
  uint8_t frames;
} sfx_step_t;

static const sfx_step_t kSfxBel[] = {
    {0x38u, 0x11u, 6u},
    {0x38u, 0x10u, 4u},
    {0u, 0u, 0u}
};

static const sfx_step_t kSfxUnread[] = {
    {0x28u, 0x11u, 3u},
    {0x3Cu, 0x11u, 4u},
    {0x3Cu, 0x10u, 2u},
    {0u, 0u, 0u}
};

static const sfx_step_t kSfxDownloadOk[] = {
    {0x22u, 0x11u, 4u},
    {0x2Bu, 0x11u, 4u},
    {0x38u, 0x11u, 6u},
    {0x38u, 0x10u, 3u},
    {0u, 0u, 0u}
};

static const sfx_step_t kSfxError[] = {
    {0x18u, 0x21u, 5u},
    {0x10u, 0x21u, 8u},
    {0x10u, 0x20u, 3u},
    {0u, 0u, 0u}
};

static const sfx_step_t kSfxClick[] = {
    {0x50u, 0x11u, 1u},
    {0x50u, 0x10u, 1u},
    {0u, 0u, 0u}
};

/* Clean-room Apache 2.0 Commodore 64 startup chime (4-note melody). */
static const sfx_step_t kSfxBoot[] = {
    {0x28u, 0x11u, 3u},  /* Note 1: Middle C, 3 frames */
    {0x30u, 0x11u, 3u},  /* Note 2: E, 3 frames */
    {0x38u, 0x11u, 4u},  /* Note 3: G, 4 frames */
    {0x38u, 0x10u, 3u},  /* Final note with slower release, 3 frames */
    {0u, 0u, 0u}         /* End marker */
};

/* Tab switch sound - short ascending chirp */
static const sfx_step_t kSfxTabSwitch[] = {
    {0x20u, 0x11u, 2u},  /* Low tone, 2 frames */
    {0x28u, 0x11u, 2u},  /* Higher tone, 2 frames */
    {0u, 0u, 0u}         /* End marker */
};

static uint8_t g_muted = 0u;
static uint8_t g_ui_clicks = 0u;
static const sfx_step_t *g_seq = NULL;
static uint8_t g_step = 0u;
static uint8_t g_frames_left = 0u;

/* Clean-room Apache 2.0 16-step C-minor chiptune (SID Voices 2 & 3). */
static const uint8_t kLeadHi[16] = {
    0x11u, 0x14u, 0x19u, 0x22u, 0x1Eu, 0x19u, 0x14u, 0x19u,
    0x15u, 0x19u, 0x1Eu, 0x28u, 0x22u, 0x1Eu, 0x19u, 0x14u
};
static const uint8_t kBassHi[16] = {
    0x08u, 0x08u, 0x0Cu, 0x08u, 0x0Au, 0x0Au, 0x0Fu, 0x0Au,
    0x0Bu, 0x0Bu, 0x0Fu, 0x0Bu, 0x0Cu, 0x0Cu, 0x0Au, 0x08u
};
static uint8_t g_music_on = 0u;
static uint8_t g_music_step = 0u;
static uint8_t g_music_div = 0u;

#ifdef BREADSURF_HOST_TEST
static uint8_t g_sid_shadow[29];
static void sid_write(uint8_t reg, uint8_t val) {
  if (reg < sizeof(g_sid_shadow)) {
    g_sid_shadow[reg] = val;
  }
}
uint8_t bs_sid_host_reg(uint8_t offset) {
  return (offset < sizeof(g_sid_shadow)) ? g_sid_shadow[offset] : 0u;
}
#else
static void sid_write(uint8_t reg, uint8_t val) {
  ((volatile uint8_t *)0xD400u)[reg] = val;
}
#endif

static void apply_current_step(void) {
  const sfx_step_t *st;
  if (g_seq == NULL) {
    return;
  }
  st = &g_seq[g_step];
  if (st->frames == 0u) {
    sid_write(0x04u, 0x00u);
    g_seq = NULL;
    g_frames_left = 0u;
    return;
  }
  sid_write(0x00u, 0x00u);
  sid_write(0x01u, st->freq_hi);
  sid_write(0x05u, 0x08u); /* Attack=0, Decay=8 */
  sid_write(0x06u, 0x46u); /* Sustain=4, Release=6 */
  sid_write(0x04u, st->waveform);
  g_frames_left = st->frames;
}

static void silence_music_voices(void) {
  sid_write(0x0Bu, 0x00u); /* Voice 2 gate off */
  sid_write(0x12u, 0x00u); /* Voice 3 gate off */
}

static void apply_music_step(void) {
  uint8_t idx = (uint8_t)(g_music_step & 0x0Fu);
  /* Voice 2: pulse lead (50% duty, gentle ADSR). */
  sid_write(0x07u, 0x00u);
  sid_write(0x08u, kLeadHi[idx]);
  sid_write(0x09u, 0x00u);
  sid_write(0x0Au, 0x06u);
  sid_write(0x0Cu, 0x17u);
  sid_write(0x0Du, 0x35u);
  sid_write(0x0Bu, 0x41u);
  /* Voice 3: warm triangle bassline. */
  sid_write(0x0Eu, 0x00u);
  sid_write(0x0Fu, kBassHi[idx]);
  sid_write(0x13u, 0x08u);
  sid_write(0x14u, 0x54u);
  sid_write(0x12u, 0x11u);
}

void bs_sid_init(void) {
  uint8_t i;
  for (i = 0u; i < 25u; ++i) {
    sid_write(i, 0x00u);
  }
  g_muted = 0u;
  g_ui_clicks = 0u;
  g_seq = NULL;
  g_step = 0u;
  g_frames_left = 0u;
  g_music_on = 0u;
  g_music_step = 0u;
  g_music_div = 0u;
  sid_write(0x18u, 0x0Au); /* Clean moderate volume */
}

void bs_sid_set_muted(uint8_t muted) {
  g_muted = (muted != 0u) ? 1u : 0u;
  if (g_muted) {
    g_seq = NULL;
    g_frames_left = 0u;
    sid_write(0x04u, 0x00u);
    silence_music_voices();
    sid_write(0x18u, 0x00u);
  } else {
    sid_write(0x18u, 0x0Au);
    if (g_music_on) {
      g_music_div = 0u;
    }
  }
}

uint8_t bs_sid_is_muted(void) {
  return g_muted;
}

void bs_sid_set_ui_clicks(uint8_t enabled) {
  g_ui_clicks = (enabled != 0u) ? 1u : 0u;
}

void bs_sid_play(bs_sfx_id_t sfx) {
  static const sfx_step_t *const kSfxTable[8] = {
      NULL, kSfxBoot, kSfxTabSwitch, kSfxBel,
      kSfxUnread, kSfxDownloadOk, kSfxError, kSfxClick
  };
  if (g_muted || (uint8_t)sfx == 0u || (uint8_t)sfx > (uint8_t)BS_SFX_UI_CLICK ||
      (sfx == BS_SFX_UI_CLICK && !g_ui_clicks)) {
    return;
  }
  g_seq = kSfxTable[(uint8_t)sfx];
  g_step = 0u;
  apply_current_step();
}

void bs_sid_tick(void) {
  if (g_muted) {
    return;
  }
  if (g_seq != NULL) {
    if (g_frames_left > 0u) {
      --g_frames_left;
    }
    if (g_frames_left == 0u) {
      ++g_step;
      apply_current_step();
    }
  }
  if (g_music_on) {
    if (g_music_div == 0u) {
      apply_music_step();
      ++g_music_step;
      g_music_div = 9u;
    } else {
      if (g_music_div == 2u) {
        sid_write(0x0Bu, 0x40u); /* Release pulse note smoothly */
        sid_write(0x12u, 0x10u); /* Release bass note smoothly */
      }
      --g_music_div;
    }
  }
}

uint8_t bs_sid_active(void) {
  return (g_seq != NULL) ? 1u : 0u;
}

void bs_sid_music_set(uint8_t playing) {
  g_music_on = (playing != 0u) ? 1u : 0u;
  if (!g_music_on) {
    silence_music_voices();
  } else {
    g_music_div = 0u;
  }
}

uint8_t bs_sid_music_is_playing(void) {
  return g_music_on;
}

void bs_sid_music_toggle(void) {
  bs_sid_music_set(g_music_on ? 0u : 1u);
}
