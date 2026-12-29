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
 * @file bs_cfg.h
 * @brief Unified BREADSURF.CFG binary persistence, session storage, $0390
 *        DHCP handoff record, RTC reader, and 24-bit jiffy T1/T2 lease
 *        renewal timer (BTM-002 hardened). Cookies persist separately in
 *        COOKIES.DAT via cookies.h.
 */

#ifndef BREADSURF_BS_CFG_H
#define BREADSURF_BS_CFG_H

#include "breadsurf/net_ip.h"
#include "breadsurf/tabs.h"

#include <stdint.h>

#define BS_CFG_MAGIC_0 'B'
#define BS_CFG_MAGIC_1 'S'
#define BS_CFG_MAGIC_2 'C'
#define BS_CFG_MAGIC_3 'F'
#define BS_CFG_VERSION 1u
#define BS_CFG_HDR_BYTES 10u

#define BS_CFG_MAX_TABS    4u
#define BS_DL_NAME_MAX     17u

#define BS_CFG_FILENAME "BREADSURF.CFG"

#define BS_NET_MODE_DHCP   0u
#define BS_NET_MODE_STATIC 1u

#define BS_HANDOFF_ADDR       0x0390u
#define BS_HANDOFF_BYTES      38u
#define BS_HANDOFF_NONE       0u
#define BS_HANDOFF_OK         1u
#define BS_HANDOFF_FAILED     2u
#define BS_HANDOFF_OPEN_SETUP 3u

/* User-configurable module flags (BREADSURF.CFG). */
#define BS_MOD_COOKIES     0x01u
#define BS_MOD_WEB_CSS     0x02u
#define BS_MOD_SID_MUSIC   0x04u
#define BS_MOD_TELNET      0x08u
#define BS_MOD_GOPHER      0x10u
#define BS_MOD_FTP         0x20u
#define BS_MOD_HIRES_FONTS 0x40u
#define BS_MOD_AUTO_PRESET 0x80u
#define BS_MOD_DEFAULT     0x8Fu

/* Granular Web rendering feature flags (BREADSURF.CFG `web_flags`). */
#define BS_WEB_RICHTEXT 0x01u
#define BS_WEB_FRAMES   0x02u
#define BS_WEB_IMAGES   0x04u
#define BS_WEB_BLINK    0x08u
#define BS_WEB_PRINT    0x10u
#define BS_WEB_HW_JS    0x20u /**< Real-hardware JS.OVL on-C64/65816 execution. */
#define BS_WEB_UA_MASK  0xC0u /**< Bits 6..7: upstream User-Agent profile. */
#define BS_WEB_UA_SHIFT 6u
#define BS_WEB_DEFAULT  0x1Fu

/* Upstream User-Agent profile values stored in web_flags bits 6..7. */
#define BS_UA_BREADSURF 0u
#define BS_UA_MOBILE    1u
#define BS_UA_DESKTOP   2u

#define bs_cfg_get_ua_mode(cfg) \
  ((uint8_t)(((cfg)->web_flags & BS_WEB_UA_MASK) >> BS_WEB_UA_SHIFT))
#define bs_cfg_set_ua_mode(cfg, mode)                                    \
  do {                                                                   \
    uint8_t _m = (uint8_t)((mode) & 0x03u);                              \
    if (_m > BS_UA_DESKTOP) { _m = BS_UA_BREADSURF; }                    \
    (cfg)->web_flags = (uint8_t)(((cfg)->web_flags & (uint8_t)~BS_WEB_UA_MASK) | \
                                 (uint8_t)(_m << BS_WEB_UA_SHIFT));      \
  } while (0)

#define BS_TAB_LIMIT_AUTO 0u
#define BS_TAB_LIMIT_MAX  8u

/* REU/GeoRAM/Bank 1 cache vs. overlay allocation split. */
#define BS_SPLIT_BALANCED  0u
#define BS_SPLIT_MAX_CACHE 1u
#define BS_SPLIT_MAX_OVL   2u

#define BS_BOOT_DELAY_DEFAULT 5u
#define BS_BOOT_DELAY_MAX     9u

#define BS_LEASE_OK     0u
#define BS_LEASE_T1_DUE 1u
#define BS_LEASE_T2_DUE 2u

/** @brief Saved tab session entry inside BREADSURF.CFG. */
typedef struct {
  uint16_t scroll_row;
  uint8_t in_use;
  uint8_t kind;
  uint8_t upstream_https;
  uint8_t hist_count;
  uint8_t hist_pos;
  char title[BS_TAB_TITLE_MAX + 1u];
  char url[BS_TAB_URL_MAX + 1u];
  char hist_urls[BS_TAB_HIST_MAX][BS_TAB_URL_MAX + 1u];
} bs_cfg_tab_t;

/** @brief Unified BREADSURF.CFG runtime & persistent configuration record. */
typedef struct {
  /* 32-bit fields first (zero padding on both 6502 and 64-bit hosts). */
  uint32_t lease_start_epoch;
  uint32_t lease_t1_sec;
  uint32_t lease_t2_sec;
  uint32_t dl_offset;

  /* 16-bit fields. */
  uint16_t proxy_port;
  uint16_t nic_base;

  /* Network addresses & mode. */
  uint8_t net_mode;
  uint8_t dhcp_on_boot;
  uint8_t ip[4];
  uint8_t netmask[4];
  uint8_t gateway[4];
  uint8_t dns[4];
  uint8_t proxy_ip[4];
  uint8_t ntp_ip[4]; /**< RFC 2132 Option 42 or user NTP server IPv4. */

  /* Browser preferences. */
  uint8_t cols;
  uint8_t input_mode;
  uint8_t mouse_port;
  uint8_t sid_sfx;
  uint8_t sid_music;
  uint8_t scroll_mode;
  uint8_t horiz_scroll;
  uint8_t module_flags;
  uint8_t web_flags;
  uint8_t tab_limit;
  uint8_t cache_overlay_split;
  uint8_t boot_delay_sec;
  uint8_t vdc_mode;
  uint8_t ntp_enabled; /**< 1 = load opt-in NTP.OVL for cookie Expires=/Max-Age=. */

  /* Session and resumable download state. */
  uint8_t active_index;
  uint8_t tab_count;
  uint8_t dl_active;
  char dl_filename[BS_DL_NAME_MAX];
  char dl_url[BS_TAB_URL_MAX + 1u];
  bs_cfg_tab_t tabs[BS_CFG_MAX_TABS];
} bs_cfg_t;

/** @brief Tiny RAM handoff record at $0390 across DHCP <-> BREADSURF chains. */
typedef struct {
  uint32_t lease_start_epoch;
  uint32_t lease_t1_sec;
  uint32_t lease_t2_sec;
  uint8_t ip[4];
  uint8_t netmask[4];
  uint8_t gateway[4];
  uint8_t dns[4];
  uint8_t status;
  uint8_t clock_src; /**< BS_CLOCK_SRC_NONE / RTC / NTP. */
  uint8_t pad[2];
} bs_dhcp_handoff_t;

/** @brief Runtime DHCP T1/T2 lease tracker (RTC epoch + 24-bit jiffy fallback). */
typedef struct {
  uint8_t hz;
  uint16_t jiffy_rem;
  uint32_t elapsed_sec;
  uint32_t start_jiffy;
  uint32_t last_jiffy;
  uint32_t start_epoch;
  uint32_t t1_sec;
  uint32_t t2_sec;
} bs_lease_timer_t;

/** @brief Populate @p cfg with clean-room default settings. */
void bs_cfg_defaults(bs_cfg_t *cfg);

/** @brief Compute 16-bit integrity checksum over @p data. */
uint16_t bs_cfg_checksum16(const uint8_t *data, uint16_t len);

/** @brief Encode @p cfg into compact binary BREADSURF.CFG format. Returns size or 0. */
uint16_t bs_cfg_encode(const bs_cfg_t *cfg, uint8_t *out, uint16_t max_len);

/**
 * @brief Validate and decode binary BREADSURF.CFG buffer into @p out.
 *
 * Strictly checks magic, version, length, checksum, ranges, IP validity, and
 * control-character hygiene (BTM-002). Resets @p out to defaults on error.
 *
 * @return 1 if valid, 0 if corrupt/invalid/tampered.
 */
uint8_t bs_cfg_decode(const uint8_t *in, uint16_t len, bs_cfg_t *out);

/** @brief Snapshot open tabs, active index, scroll rows, and history into @p cfg. */
void bs_cfg_capture_tabs(bs_cfg_t *cfg, const bs_tab_manager_t *mgr);

/** @brief Restore saved tabs, active index, scroll rows, and history into @p mgr. */
void bs_cfg_restore_tabs(const bs_cfg_t *cfg, bs_tab_manager_t *mgr);

/** @brief Encode $0390 DHCP handoff record. Returns BS_HANDOFF_BYTES or 0. */
uint8_t bs_handoff_encode(const bs_dhcp_handoff_t *h, uint8_t *out,
                          uint8_t max_len);

/** @brief Decode & verify $0390 DHCP handoff record. Returns 1 on valid record. */
uint8_t bs_handoff_decode(const uint8_t *in, uint8_t len,
                          bs_dhcp_handoff_t *out);

/** @brief Compute unsigned delta between two 24-bit KERNAL jiffy timestamps. */
uint32_t bs_jiffy_delta24(uint32_t start, uint32_t now);

/** @brief Convert UTC calendar date/time to Unix epoch seconds (1970-01-01). */
uint32_t bs_rtc_ymd_to_epoch(uint16_t year, uint8_t month, uint8_t day,
                             uint8_t hour, uint8_t min, uint8_t sec);

/** @brief Initialize lease tracker from PAL/NTSC Hz, jiffy24, and optional RTC epoch. */
void bs_lease_init(bs_lease_timer_t *lt, uint8_t hz, uint32_t now_jiffy,
                   uint32_t now_epoch, uint32_t t1_sec, uint32_t t2_sec);

/** @brief Accumulate elapsed 24-bit jiffies (call at least once every ~70 hours). */
void bs_lease_tick(bs_lease_timer_t *lt, uint32_t now_jiffy, uint32_t now_epoch);

/** @brief Return elapsed lease seconds using RTC when available, else jiffies. */
uint32_t bs_lease_elapsed_sec(const bs_lease_timer_t *lt, uint32_t now_epoch);

/** @brief Return BS_LEASE_OK, BS_LEASE_T1_DUE, or BS_LEASE_T2_DUE. */
uint8_t bs_lease_state(const bs_lease_timer_t *lt, uint32_t now_epoch);

/**
 * @brief Decide whether cold boot should chain-load standalone DHCP.PRG.
 *
 * Static IP, SLIP, missing NIC, and handoff-return NEVER launch DHCP.PRG.
 */
uint8_t bs_cfg_should_run_dhcp_on_boot(const bs_cfg_t *cfg,
                                       bs_nic_type_t nic,
                                       uint8_t returned_from_dhcp,
                                       uint8_t cfg_found,
                                       uint32_t rtc_now_epoch,
                                       uint8_t arp_gw_alive);

#define BS_SWAP_WAIT   0u
#define BS_SWAP_RETRY  1u
#define BS_SWAP_CANCEL 2u

/**
 * @brief Classify a PETSCII/ASCII key during the missing-PRG disk-swap prompt.
 *
 * Returns BS_SWAP_RETRY on RETURN ($0D) / SPACE ($20), BS_SWAP_CANCEL on
 * RUN/STOP ($03) / ESC ($1B), and BS_SWAP_WAIT for all other keys.
 */
uint8_t bs_chain_swap_key_action(uint8_t key);

#ifdef BREADSURF_HOST_TEST
/**
 * @brief Host-testable driver for the chain-load + disk-swap retry loop.
 *
 * Simulates bs_asm_chain_load succeeding on attempt @p succeed_on_try (0 = never),
 * feeding @p keys when the swap prompt waits for user input.
 */
uint8_t bs_chain_swap_run_loop(const char *name, uint8_t name_len, uint8_t dev,
                               uint8_t succeed_on_try,
                               const uint8_t *keys, uint8_t key_count,
                               uint8_t *out_tries, uint8_t *out_prompts);
#endif

#ifndef BREADSURF_HOST_TEST
/** @brief Probe UCI RTC ($DF1C-$DF1F); returns Unix epoch seconds or 0 if absent. */
uint32_t bs_rtc_read_epoch(void);

/** @brief Mirror encoded BREADSURF.CFG in the highest extmem slot (>= 2 slots). */
uint8_t bs_cfg_save_extmem(const uint8_t *buf, uint16_t len);

/** @brief Load mirrored BREADSURF.CFG from extmem. Returns byte count or 0. */
uint16_t bs_cfg_load_extmem(uint8_t *buf, uint16_t max_len);

/** @brief Save encoded BREADSURF.CFG to boot disk (silent 0 on read-only media). */
uint8_t bs_cfg_save_disk(uint8_t dev, const uint8_t *buf, uint16_t len);

/** @brief Load encoded BREADSURF.CFG from boot disk. Returns byte count or 0. */
uint16_t bs_cfg_load_disk(uint8_t dev, uint8_t *buf, uint16_t max_len);
#endif

#endif /* BREADSURF_BS_CFG_H */
