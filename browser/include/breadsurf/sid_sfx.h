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
 * @file sid_sfx.h
 * @brief Lightweight clean-room MOS 6581/8580 SID SFX engine (~50 cycles/frame).
 */

#ifndef BREADSURF_SID_SFX_H
#define BREADSURF_SID_SFX_H

#include <stdint.h>

/** @brief Built-in clean-room SID sound effect identifiers. */
typedef enum {
  BS_SFX_NONE = 0,
  BS_SFX_BOOT,        /**< Commodore 64 startup chime (4-note melody). */
  BS_SFX_TAB_SWITCH,  /**< Short ascending chirp for tab navigation. */
  BS_SFX_BEL,         /**< Authentic terminal BEL (0x07) bell tone. */
  BS_SFX_UNREAD,      /**< Subtle 2-note background-tab unread ping. */
  BS_SFX_DOWNLOAD_OK, /**< Ascending 3-note download complete arpeggio. */
  BS_SFX_ERROR,       /**< Descending 2-note error / 404 tone. */
  BS_SFX_UI_CLICK     /**< Opt-in ~20ms tactile UI click. */
} bs_sfx_id_t;

/** @brief Initialize SID registers cleanly and reset SFX sequencer state. */
void bs_sid_init(void);

/** @brief Enable or disable global SID mute (1 = muted, 0 = audible). */
void bs_sid_set_muted(uint8_t muted);

/** @brief Return 1 when global SID mute is active, 0 otherwise. */
uint8_t bs_sid_is_muted(void);

/** @brief Enable or disable opt-in tactile UI micro-clicks. */
void bs_sid_set_ui_clicks(uint8_t enabled);

/** @brief Trigger a built-in SID SFX (no-op when muted or disabled). */
void bs_sid_play(bs_sfx_id_t sfx);

/** @brief Advance the SID SFX envelope/arpeggio by one VBlank frame (~50 cycles). */
void bs_sid_tick(void);

/** @brief Return 1 while an SFX sequence is actively playing. */
uint8_t bs_sid_active(void);

/** @brief Enable or disable the built-in clean-room 2-voice SID music loop. */
void bs_sid_music_set(uint8_t playing);

/** @brief Return 1 while clean-room SID music is active. */
uint8_t bs_sid_music_is_playing(void);

/** @brief Toggle built-in clean-room SID music on/off. */
void bs_sid_music_toggle(void);

#ifdef BREADSURF_HOST_TEST
/** @brief Inspect virtual SID register shadows ($D400..$D418) in host tests. */
uint8_t bs_sid_host_reg(uint8_t offset);
#endif

#endif /* BREADSURF_SID_SFX_H */
