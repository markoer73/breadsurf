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
 * @file cookies.h
 * @brief Origin-scoped Cookie & Client-Storage Vault stored in RAM underneath
 *        the $D600-$D7FF SID window (4 slots x 128 B = 512 B, 0 B low-RAM
 *        .bss; $D800-$DDFF is color RAM / CIA / VDC space on real hardware).
 *
 * Security invariants (Gate 3 STRIDE):
 * - Exact case-insensitive host match only (no suffix/subdomain spoofing).
 * - Secure cookies are never emitted over plain HTTP.
 * - Control chars (< 0x20, 0x7F) and delimiter injection (';', '=' in key,
 *   ';' in value) are rejected/stripped.
 * - Cross-domain Set-Cookie Domain= attributes are rejected.
 * - Fixed 4-slot FIFO eviction bounds RAM usage and prevents flood DoS.
 */

#ifndef BREADSURF_COOKIES_H
#define BREADSURF_COOKIES_H

#include "breadsurf/bs_cfg.h"

#include <stdint.h>

/* Cookie & client-storage vault: 4 x 128 B = 512 B of genuine RAM underneath
 * the SID window ($D600-$D7FF), reached with $01=$34 (CHAREN=0). $D800-$DBFF
 * is VIC color RAM, $DC00-$DD0F/$DD00-$DD0F are CIA registers, and $D600-$D6FF
 * is the C128 VDC window, so the vault must not extend past $D7FF. */
#define BS_COOKIE_VAULT_ADDR   0xD600u
#define BS_COOKIE_VAULT_BYTES  (BS_COOKIE_MAX * BS_COOKIE_ENTRY_BYTES)
#define BS_COOKIE_MAX          4u
#define BS_COOKIE_ENTRY_BYTES  128u

#define BS_COOKIE_F_USED       0x01u
#define BS_COOKIE_F_STORAGE    0x02u
#define BS_COOKIE_F_SECURE     0x04u
#define BS_COOKIE_F_VALID_MASK 0x07u

/* Dedicated COOKIES.DAT container: 10 B "BSCK" header + raw vault payload. */
#define BS_COOKIE_DAT_MAGIC_0  'B'
#define BS_COOKIE_DAT_MAGIC_1  'S'
#define BS_COOKIE_DAT_MAGIC_2  'C'
#define BS_COOKIE_DAT_MAGIC_3  'K'
#define BS_COOKIE_DAT_VERSION  1u
#define BS_COOKIE_DAT_HDR_BYTES 10u
#define BS_COOKIE_DAT_FILENAME "COOKIES.DAT"
#define BS_COOKIE_DAT_NAME_LEN 11u
#define BS_COOKIE_DAT_PAYLOAD_BYTES \
  (BS_COOKIE_MAX * BS_COOKIE_ENTRY_BYTES)
#define BS_COOKIE_DAT_BYTES \
  (BS_COOKIE_DAT_HDR_BYTES + BS_COOKIE_DAT_PAYLOAD_BYTES)

/* Tiered capacity ships where the memory map allows it: host tests (reference
 * model) and the 40-col PRG (REU >= 256 KB, spill in the reserved last extmem
 * slot). The 80-col PRG is memory-saturated and stays at the 4-slot tier. */
#if defined(BREADSURF_HOST_TEST) || !defined(BREADSURF_80COL)
#define BS_COOKIE_TIER 1
#else
#define BS_COOKIE_TIER 0
#endif

/* Tiered capacity: on REU/GeoRAM machines with a free extmem slot, the
 * working set (4 RAM slots) is backed by a 12-slot extmem spill so the
 * persisted COOKIES.DAT grows to 16 slots (2,058 B container). The header
 * payload-length field is whitelisted to exactly {512, 2048}. */
#define BS_COOKIE_SPILL_MAX    12u
#define BS_COOKIE_TOTAL_MAX    (BS_COOKIE_MAX + BS_COOKIE_SPILL_MAX)
#define BS_COOKIE_DAT16_PAYLOAD_BYTES \
  (BS_COOKIE_TOTAL_MAX * BS_COOKIE_ENTRY_BYTES)
#define BS_COOKIE_DAT16_BYTES \
  (BS_COOKIE_DAT_HDR_BYTES + BS_COOKIE_DAT16_PAYLOAD_BYTES)

/** @brief 1 if the extmem spill tier is active on this machine, else 0. */
uint8_t bs_cookie_spill_active(void);

/** @brief Fixed 128-byte cookie or client-storage slot inside $D600-$D7FF. */
typedef struct {
  uint8_t flags;
  char host[39];
  char key[24];
  char val[64];
} bs_cookie_entry_t;

typedef char bs_cookie_entry_size_assert[
    (sizeof(bs_cookie_entry_t) == BS_COOKIE_ENTRY_BYTES) ? 1 : -1];

/** @brief Zero all 4 vault slots and reset FIFO eviction pointer. */
void bs_cookie_init(void);

/**
 * @brief Store or update a cookie or client-storage item for @p host.
 * @return 1 on success, 0 if rejected (empty/invalid/CTL/delimiter injection).
 */
uint8_t bs_cookie_set(const char *host, const char *key, const char *val,
                      uint8_t flags);

/**
 * @brief Look up a cookie (@p is_storage=0) or storage item (@p is_storage=1).
 * @return 1 if found and copied to @p out_val, 0 otherwise.
 */
uint8_t bs_cookie_get(const char *host, const char *key, uint8_t is_storage,
                      char *out_val, uint8_t out_max);

/**
 * @brief Delete a cookie or storage item for exact @p host and @p key.
 * @return 1 if an entry was removed, 0 if not found.
 */
uint8_t bs_cookie_delete(const char *host, const char *key, uint8_t is_storage);

/**
 * @brief Parse and ingest an HTTP Set-Cookie header value for @p host.
 *
 * Handles Secure flag, Max-Age<=0 deletion, strips Path/HttpOnly/SameSite/
 * Expires attributes, and rejects cross-domain Domain= overrides.
 * @return 1 if ingested (stored/updated/deleted), 0 if rejected.
 */
uint8_t bs_cookie_ingest_header(const char *host, const char *set_cookie_val);

/**
 * @brief Build a sanitized Cookie header value (without "Cookie: " prefix).
 * @return Byte length written into @p out_buf (0 if none match).
 */
uint8_t bs_cookie_build_header(const char *host, uint8_t is_https,
                               char *out_buf, uint8_t max_len);

/** @brief Return the number of active entries in the vault (0..4). */
uint8_t bs_cookie_count(void);

/**
 * @brief Serialize the full 4-slot vault into a checksum-sealed COOKIES.DAT.
 *
 * Writes a 10 B "BSCK" header (version 1, reserved 0, payload len LE16 = 512,
 * checksum via bs_cfg_checksum16) followed by the raw 512 B vault slots.
 * Returns BS_COOKIE_DAT_BYTES on success, 0 if @p max_len is too small or the
 * overlay is unavailable.
 */
uint16_t bs_cookie_encode(uint8_t *out, uint16_t max_len);

/**
 * @brief Validate and load a COOKIES.DAT image into the vault.
 *
 * Fail-closed: on any malformed header, checksum, flag bit, unterminated field,
 * control/delimiter injection, or invalid entry the vault is emptied and 0 is
 * returned. Valid entries are imported through bs_cookie_set so origin scoping,
 * Secure/storage separation, and FIFO bounds share the normal store path.
 *
 * @return 1 on success (vault replaced with persisted entries), 0 on failure.
 */
uint8_t bs_cookie_decode(const uint8_t *in, uint16_t len);

#ifndef BREADSURF_HOST_TEST
/** @brief Save a COOKIES.DAT image to boot disk @p dev (silent 0 on error). */
uint8_t bs_cookie_save_disk(uint8_t dev, const uint8_t *buf, uint16_t len);

/** @brief Load COOKIES.DAT from boot disk into @p buf (max_len >= 2058). */
uint16_t bs_cookie_load_disk(uint8_t dev, uint8_t *buf, uint16_t max_len);
#endif

#endif /* BREADSURF_COOKIES_H */
