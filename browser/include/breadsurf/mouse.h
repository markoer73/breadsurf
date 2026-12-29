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
 * @file mouse.h
 * @brief Commodore 1351 proportional 2-button mouse driver, VIC-II Sprite 0
 *        pointer rendering, and UI hit-testing (real-hardware portable).
 */

#ifndef BREADSURF_MOUSE_H
#define BREADSURF_MOUSE_H

#include "breadsurf/tabs.h"

#include <stdint.h>

/** @brief Screen bounds for logical cursor coordinates (320x200). */
#define BS_MOUSE_MAX_X 319u
#define BS_MOUSE_MAX_Y 199u

/** @brief UI hit-test region classification. */
typedef enum {
  BS_HIT_NONE = 0,
  BS_HIT_TAB = 1,
  BS_HIT_NEW_TAB = 2,
  BS_HIT_SID_TOGGLE = 3,
  BS_HIT_ADDR_BAR = 4,
  BS_HIT_BBS_ENTRY = 5,
  BS_HIT_SHORTCUT = 6,
  BS_HIT_STOP = 7
} bs_hit_kind_t;

/** @brief Sprite 0 pointer shape mode. */
typedef enum {
  BS_CURSOR_ARROW = 0,   /**< Idle arrow pointer. */
  BS_CURSOR_LOADING = 1, /**< Arrow + mini spinning hourglass (clickable/cancellable). */
  BS_CURSOR_BUSY = 2     /**< Full spinning hourglass (blocking wait). */
} bs_cursor_mode_t;

/** @brief Speed Dial shortcut indices returned when kind == BS_HIT_SHORTCUT. */
typedef enum {
  BS_SHORTCUT_NEW_TAB = 0,
  BS_SHORTCUT_OPEN_BBS = 1,
  BS_SHORTCUT_OPEN_CACHE = 2,
  BS_SHORTCUT_CTX_MENU = 3,
  BS_SHORTCUT_TOGGLE_SID = 4,
  BS_SHORTCUT_CLOSE_TAB = 5,
  BS_SHORTCUT_EXIT = 6
} bs_shortcut_id_t;

/** @brief Hit-test result for a screen click. */
typedef struct {
  bs_hit_kind_t kind;
  uint8_t index; /**< Tab, BBS entry, or shortcut index. */
} bs_hit_result_t;

/** @brief Live 1351 mouse state. */
typedef struct {
  uint16_t x;           /**< Logical screen X (0..319). */
  uint16_t y;           /**< Logical screen Y (0..199). */
  uint8_t prev_pot_x;   /**< Previous SID $D419 sample. */
  uint8_t prev_pot_y;   /**< Previous SID $D41A sample. */
  uint8_t pot_inited;   /**< Bit 0: POT baseline captured; Bit 1: $DE28-$DE2A HID mailbox present. */
  uint8_t left_down;    /**< Current left button state (1 = pressed). */
  uint8_t right_down;   /**< Current right button state (1 = pressed). */
  uint8_t left_clicked; /**< 1 on fresh left button press edge. */
  uint8_t right_clicked;/**< 1 on fresh right button press edge. */
  uint8_t visible;      /**< 1 when VIC-II Sprite 0 cursor is enabled. */
  uint8_t cursor_mode;  /**< BS_CURSOR_ARROW or BS_CURSOR_BUSY (hourglass). */
  uint8_t anim_frame;   /**< Current hourglass animation frame (0..7: 5 drain + 3 flip). */
  uint8_t anim_tick;    /**< VBlank tick divider for cursor animation. */
} bs_mouse_state_t;

/** @brief Compute signed 7-bit wrapping delta from Commodore 1351 POT values. */
int8_t bs_mouse_pot_delta(uint8_t cur_pot, uint8_t prev_pot);

/** @brief Initialize mouse state centered on screen (160, 100). */
void bs_mouse_state_init(bs_mouse_state_t *st);

/**
 * @brief Apply raw 1351 POTX/POTY samples and button states to mouse state.
 *
 * Updates (x, y) clamped to 0..319 x 0..199 (with standard 1351 inverted Y)
 * and computes edge-triggered left_clicked / right_clicked flags.
 */
void bs_mouse_apply_sample(bs_mouse_state_t *st,
                           uint8_t pot_x,
                           uint8_t pot_y,
                           uint8_t left_pressed,
                           uint8_t right_pressed);

/**
 * @brief Apply USB 2.0 / Bluetooth 5.0 HID mailbox registers (`$DE28-$DE2A`).
 *
 * When `$DE28` bit 7 is set, applies signed relative mouse deltas (`$DE29` dx,
 * `$DE2A` dy) plus active-low joystick directions (`bits 0..3`) to `(x, y)`
 * clamped to screen bounds, and merges active-low left (`bit 6` / fire `bit 4`)
 * and right (`bit 5`) buttons into `*left_out` / `*right_out`.
 *
 * @return 1 if bit 7 was set and HID state was applied, 0 if inactive.
 */
uint8_t bs_mouse_apply_hid_mailbox(bs_mouse_state_t *st,
                                   uint8_t hid_status,
                                   int8_t dx,
                                   int8_t dy,
                                   uint8_t *left_out,
                                   uint8_t *right_out);

/** @brief Hit-test logical screen pixel (x, y) against BreadSurf UI chrome. */
void bs_mouse_hit_test(const bs_tab_manager_t *mgr,
                       uint16_t x,
                       uint16_t y,
                       bs_hit_result_t *out);

/** @brief Set cursor mode (arrow vs busy hourglass), resetting frame when changed. */
void bs_mouse_set_cursor_mode(bs_mouse_state_t *st, bs_cursor_mode_t mode);

/**
 * @brief Advance animated busy cursor by one VBlank tick.
 * @return 1 if anim_frame changed and Sprite 0 bitmap should be refreshed.
 */
uint8_t bs_mouse_anim_tick(bs_mouse_state_t *st);

/** @brief Render 63-byte C64 sprite bitmap for arrow or hourglass frame (0..7). */
void bs_mouse_render_cursor_bitmap(uint8_t mode, uint8_t frame,
                                   uint8_t out_sprite63[63]);

#ifndef BREADSURF_HOST_TEST
void bs_mouse_hw_init_g(void);
void bs_mouse_hw_set_busy_g(uint8_t busy);
void bs_mouse_hw_shutdown_g(void);

/** @brief Upload arrow cursor bitmap to $0340 and enable VIC-II Sprite 0. */
#define bs_mouse_hw_init(st) ((void)(st), bs_mouse_hw_init_g())

/** @brief Switch hardware Sprite 0 between white arrow and yellow hourglass. */
#define bs_mouse_hw_set_busy(st, busy) ((void)(st), bs_mouse_hw_set_busy_g(busy))

/** @brief Poll real C64 SID $D419/$D41A, CIA1 $DC01 Port 1 & $DE28-$DE2A HID, update Sprite 0. */
#define bs_mouse_hw_poll(st) ((void)(st), bs_mouse_hw_service())

/**
 * @brief Lightweight mid-work mouse poll that latches click edges.
 *
 * Keeps pointer motion and hourglass animation responsive during HTML parsing
 * and Hi-Res redraws without dropping quick clicks on [STOP] or UI buttons.
 */
void bs_mouse_hw_service(void);

/** @brief Disable VIC-II Sprite 0 / VDC hardware cursor cleanly on exit. */
#define bs_mouse_hw_shutdown(st) ((void)(st), bs_mouse_hw_shutdown_g())

#ifdef BREADSURF_VDC
/** @brief Re-apply VDC hardware cursor registers (R10/R11/R14/R15) after mode switch. */
void bs_mouse_hw_sync_vdc(void);
#endif
#else
#define bs_mouse_hw_service() ((void)0)
#endif

#endif /* BREADSURF_MOUSE_H */
