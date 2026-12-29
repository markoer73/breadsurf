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
 * @file ntp_client.h
 * @brief Clean-room RFC 4330 SNTPv4 client, CIA1/CIA2 TOD BCD clock seeder,
 *        RFC 6265 HTTP cookie Expires=/Max-Age= evaluator, and NTP.OVL
 *        ("BSOV" id=7) overlay stage ABI (BTM-002 hardened).
 */

#ifndef BREADSURF_NTP_CLIENT_H
#define BREADSURF_NTP_CLIENT_H

#include <stdint.h>

#define BS_NTP_PORT            123u
#define BS_NTP_PKT_BYTES       48u
#define BS_NTP_UNIX_EPOCH_DIFF 2208988800UL /* Seconds from 1900-01-01 to 1970-01-01 */
#define BS_NTP_MIN_VALID_EPOCH 1577836800UL /* 2020-01-01T00:00:00Z rollback guard */

/* Standard public anycast SNTP fallback (time.cloudflare.com: 162.159.200.1). */
#define BS_NTP_FALLBACK_IP_0   162u
#define BS_NTP_FALLBACK_IP_1   159u
#define BS_NTP_FALLBACK_IP_2   200u
#define BS_NTP_FALLBACK_IP_3   1u

/* Clock source recorded in $0390 handoff & status readout. */
#define BS_CLOCK_SRC_NONE      0u
#define BS_CLOCK_SRC_RTC       1u
#define BS_CLOCK_SRC_NTP       2u

/* NTP.OVL ("BSOV" id=7) cookie expiry operations. */
#define BS_NTP_OP_INGEST       0u
#define BS_NTP_OP_CHECK        1u
#define BS_NTP_OP_RESET        2u
#define BS_NTP_OP_FILTER       3u /**< In-place filter expired keys from Cookie header. */

#define BS_NTP_EXPIRY_SLOTS    16u

/** @brief Compact 12-byte REU cookie expiry entry (16 x 12 = 192 B in REU Bank 2 $A000). */
typedef struct {
  uint32_t exp_epoch;
  uint16_t host_hash;
  uint16_t key_hash;
  uint8_t used;
  uint8_t pad[3];
} bs_ntp_cookie_exp_t;

/** @brief Shared zero-BSS stage passed via bs_asm_run_reu_ovl(0x80u, &st). */
typedef struct {
  uint8_t op;             /**< BS_NTP_OP_INGEST / CHECK / RESET. */
  uint8_t expired;        /**< OUT: 1 if cookie is expired (reject/delete/skip). */
  uint8_t has_expiry;     /**< OUT: 1 if Expires=/Max-Age= was found. */
  uint8_t reserved;
  uint32_t now_epoch;     /**< IN: current UTC Unix epoch seconds. */
  uint32_t exp_epoch;     /**< OUT: computed expiry Unix epoch (0 = session). */
  const char *host;       /**< IN: cookie host string. */
  const char *hdr_or_key; /**< IN: raw Set-Cookie value (INGEST) or key (CHECK). */
} bs_ntp_stage_t;

/**
 * @brief Build a 48-byte RFC 4330 SNTPv4 client request with 8-byte anti-spoof nonce.
 * @return BS_NTP_PKT_BYTES (48) on success, 0 on NULL input.
 */
uint8_t bs_ntp_build_request(uint8_t out[BS_NTP_PKT_BYTES],
                             const uint8_t nonce[8]);

/**
 * @brief Parse & strictly validate a 48-byte SNTPv4 server reply (BTM-002).
 *
 * Rejects truncated packets, LI==3 (unsync), VN not in {3,4}, Mode != 4,
 * stratum 0 (Kiss-o'-Death) or >15, mismatched Originate Timestamp nonce,
 * zero/pre-1970 timestamps, and pre-2020 rollback timestamps.
 *
 * @return 1 on valid verified reply with *out_unix_epoch populated, 0 else.
 */
uint8_t bs_ntp_parse_reply(const uint8_t *pkt, uint16_t len,
                           const uint8_t expect_nonce[8],
                           uint32_t *out_unix_epoch);

/**
 * @brief Convert UTC Unix epoch to C64 CIA 12-hour BCD TOD register bytes.
 *
 * Sets bit 7 of *out_hr_bcd for PM (12:00..23:59), matching MOS 6526 CIA TOD.
 */
void bs_ntp_epoch_to_tod_bcd(uint32_t unix_epoch, uint8_t *out_hr_bcd,
                             uint8_t *out_min_bcd, uint8_t *out_sec_bcd);

#ifndef BREADSURF_HOST_TEST
/** @brief Program CIA1 ($DC0B..$DC08) and CIA2 ($DD0B..$DD08) TOD clocks from epoch. */
void bs_ntp_write_cia_tod(uint32_t unix_epoch);
#endif

/**
 * @brief Parse RFC 1123 / RFC 6265 HTTP date ("Wed, 21 Oct 2026 07:28:00 GMT"
 *        or "Wed, 21-Oct-2026 07:28:00 GMT") into Unix epoch seconds.
 * @return 1 on valid date, 0 fail-closed on malformed/out-of-range input.
 */
uint8_t bs_ntp_parse_http_date(const char *s, uint8_t len, uint32_t *out_epoch);

/**
 * @brief Evaluate one cookie expiry operation against a 16-slot expiry table.
 *
 * Used identically by NTP.OVL (backed by REU Bank 2 $A000) and host unit tests.
 */
void bs_ntp_cookie_eval_table(bs_ntp_cookie_exp_t table[BS_NTP_EXPIRY_SLOTS],
                              bs_ntp_stage_t *st);

#endif /* BREADSURF_NTP_CLIENT_H */
