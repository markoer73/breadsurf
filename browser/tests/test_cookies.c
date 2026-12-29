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

#include "breadsurf/cookies.h"
#include "breadsurf/extmem.h"

#include <stdio.h>
#include <string.h>

static int g_ck_failures = 0;

#define CK_ASSERT(cond, msg)                                                   \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "  [FAIL] test_cookies:%d: %s\n", __LINE__, (msg));      \
      ++g_ck_failures;                                                         \
    }                                                                          \
  } while (0)

static void ck_reseal(uint8_t *blob) {
  uint16_t c = bs_cfg_checksum16(blob + BS_COOKIE_DAT_HDR_BYTES,
                                 (uint16_t)(BS_COOKIE_MAX * BS_COOKIE_ENTRY_BYTES));
  blob[8] = (uint8_t)(c & 0xFFu);
  blob[9] = (uint8_t)(c >> 8);
}

/* Reseal a container with an arbitrary payload length (tiered capacity). */
static void ck_reseal16(uint8_t *blob, uint16_t payload_len) {
  uint16_t c = bs_cfg_checksum16(blob + BS_COOKIE_DAT_HDR_BYTES, payload_len);
  blob[8] = (uint8_t)(c & 0xFFu);
  blob[9] = (uint8_t)(c >> 8);
}

static uint8_t *ck_slot(uint8_t *blob, uint8_t idx) {
  return blob + BS_COOKIE_DAT_HDR_BYTES +
         (uint16_t)idx * BS_COOKIE_ENTRY_BYTES;
}

int run_cookies_tests(void) {
  char buf[128];
  static uint8_t blob[4096];
  static uint8_t base[BS_COOKIE_DAT_BYTES];
  uint8_t i;
  uint16_t len;

  g_ck_failures = 0;
  bs_extmem_host_configure(BS_EXTMEM_NONE, 0u);
  bs_cookie_init();
  CK_ASSERT(bs_cookie_count() == 0u, "vault starts empty");

  /* 1. Abuse: cross-origin leak & suffix spoof (exact case-insensitive match). */
  CK_ASSERT(bs_cookie_set("C64ERMU.COM", "sid", "abc", 0u) == 1u, "set ok");
  CK_ASSERT(bs_cookie_build_header("c64ermu.com", 1u, buf, sizeof(buf)) > 0u,
            "exact CI match emits cookie");
  CK_ASSERT(strcmp(buf, "sid=abc") == 0, "exact cookie header value");
  CK_ASSERT(bs_cookie_build_header("evil.com", 1u, buf, sizeof(buf)) == 0u,
            "different origin gets no cookie");
  CK_ASSERT(bs_cookie_build_header("notc64ermu.com", 1u, buf, sizeof(buf)) == 0u,
            "suffix spoof gets no cookie");
  CK_ASSERT(bs_cookie_build_header("sub.c64ermu.com", 1u, buf, sizeof(buf)) == 0u,
            "subdomain does not receive host-only cookie");
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com",
                                    "x=1; Domain=evil.com; Path=/") == 0u,
            "cross-domain Domain= rejected");
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com",
                                    "ok=2; Domain=.c64ermu.com; Path=/") == 1u,
            "matching Domain= accepted");

  /* 2. Abuse: Secure cookie downgrade blocked on plain HTTP. */
  bs_cookie_init();
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com",
                                    "pub=1; Path=/; HttpOnly") == 1u,
            "ingest public cookie");
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com",
                                    "sec=top; Path=/; Secure; SameSite=Lax") == 1u,
            "ingest secure cookie");
  CK_ASSERT(bs_cookie_build_header("c64ermu.com", 1u, buf, sizeof(buf)) > 0u,
            "https emits both cookies");
  CK_ASSERT(strcmp(buf, "pub=1; sec=top") == 0, "https header contents");
  CK_ASSERT(bs_cookie_build_header("c64ermu.com", 0u, buf, sizeof(buf)) > 0u,
            "http emits public only");
  CK_ASSERT(strcmp(buf, "pub=1") == 0, "http must omit Secure cookie");

  /* 3. Abuse: CRLF / control-char / delimiter injection rejected. */
  bs_cookie_init();
  CK_ASSERT(bs_cookie_set("c64ermu.com", "a\r\nb", "1", 0u) == 0u, "CRLF key");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "a;b", "1", 0u) == 0u, "semi key");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "a=b", "1", 0u) == 0u, "eq key");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "k", "v\r\nX: y", 0u) == 0u, "CRLF val");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "k", "v;evil", 0u) == 0u, "semi val");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "k", "v\x7F", 0u) == 0u, "DEL val");
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com", "k=v\r\nEvil: 1") == 0u,
            "ingest rejects CRLF");
  CK_ASSERT(bs_cookie_count() == 0u, "no injected cookie stored");

  /* 4. Attribute stripping, update in place, Max-Age=0 delete, storage split. */
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com",
                                    "sid=v1; Path=/; HttpOnly; Max-Age=3600") == 1u,
            "ingest sid=v1");
  CK_ASSERT(bs_cookie_get("c64ermu.com", "sid", 0u, buf, sizeof(buf)) == 1u,
            "get sid");
  CK_ASSERT(strcmp(buf, "v1") == 0, "attributes stripped from val");
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com", "sid=v2; Path=/") == 1u,
            "update sid=v2");
  CK_ASSERT(bs_cookie_count() == 1u, "update does not duplicate slot");
  CK_ASSERT(bs_cookie_get("c64ermu.com", "sid", 0u, buf, sizeof(buf)) == 1u &&
                strcmp(buf, "v2") == 0,
            "updated val");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "sid", "storeval",
                          BS_COOKIE_F_STORAGE) == 1u,
            "set client storage item");
  CK_ASSERT(bs_cookie_build_header("c64ermu.com", 1u, buf, sizeof(buf)) > 0u &&
                strcmp(buf, "sid=v2") == 0,
            "storage item never sent in Cookie header");
  CK_ASSERT(bs_cookie_ingest_header("c64ermu.com", "sid=; Max-Age=0") == 1u,
            "Max-Age=0 deletes cookie");
  CK_ASSERT(bs_cookie_get("c64ermu.com", "sid", 0u, buf, sizeof(buf)) == 0u,
            "deleted cookie absent");
  CK_ASSERT(bs_cookie_get("c64ermu.com", "sid", 1u, buf, sizeof(buf)) == 1u &&
                strcmp(buf, "storeval") == 0,
            "storage item unaffected by cookie delete");

  /* 5. Abuse: FIFO eviction beyond 4 slots + header truncation safety. */
  bs_cookie_init();
  for (i = 0u; i < 20u; ++i) {
    char key[16];
    char val[16];
    snprintf(key, sizeof(key), "k%u", (unsigned)i);
    snprintf(val, sizeof(val), "val%u", (unsigned)i);
    CK_ASSERT(bs_cookie_set("c64ermu.com", key, val, 0u) == 1u, "fifo set");
  }
  CK_ASSERT(bs_cookie_count() == BS_COOKIE_MAX, "capped at 4 slots");
  CK_ASSERT(bs_cookie_get("c64ermu.com", "k0", 0u, buf, sizeof(buf)) == 0u,
            "oldest slot evicted");
  CK_ASSERT(bs_cookie_get("c64ermu.com", "k19", 0u, buf, sizeof(buf)) == 1u,
            "newest slot retained");
  {
    char tiny[16];
    uint8_t n = bs_cookie_build_header("c64ermu.com", 1u, tiny, sizeof(tiny));
    CK_ASSERT(n < sizeof(tiny) && tiny[n] == '\0', "tiny header bounded");
  }

  /* 6. COOKIES.DAT format: header, max_len, full 4-slot round-trip. */
  CK_ASSERT(BS_COOKIE_DAT_BYTES == 522u, "COOKIES.DAT total is 522 B");
  bs_cookie_init();
  for (i = 0u; i < BS_COOKIE_MAX; ++i) {
    char host[32];
    char key[16];
    char val[16];
    uint8_t fl = 0u;
    snprintf(host, sizeof(host), "H%u.EXAMPLE", (unsigned)i);
    snprintf(key, sizeof(key), "k%u", (unsigned)i);
    snprintf(val, sizeof(val), "v%u", (unsigned)i);
    if ((i & 1u) != 0u) {
      fl |= BS_COOKIE_F_STORAGE;
    }
    if (i >= 2u) {
      fl |= BS_COOKIE_F_SECURE;
    }
    CK_ASSERT(bs_cookie_set(host, key, val, fl) == 1u, "set 4-slot entry");
  }
  CK_ASSERT(bs_cookie_count() == BS_COOKIE_MAX, "vault full before encode");
  CK_ASSERT(bs_cookie_encode(blob, BS_COOKIE_DAT_BYTES - 1u) == 0u,
            "encode rejects undersized buffer");
  memset(blob, 0xAA, sizeof(blob));
  len = bs_cookie_encode(blob, sizeof(blob));
  CK_ASSERT(len == BS_COOKIE_DAT_BYTES, "encode returns full COOKIES.DAT size");
  CK_ASSERT(blob[0] == 'B' && blob[1] == 'S' && blob[2] == 'C' && blob[3] == 'K',
            "BSCK magic");
  CK_ASSERT(blob[4] == BS_COOKIE_DAT_VERSION, "BSCK version");
  CK_ASSERT(blob[5] == 0u, "BSCK reserved byte zero");
  CK_ASSERT(blob[6] == 0x00u && blob[7] == 0x02u, "payload length LE16 512");
  CK_ASSERT(((uint16_t)blob[8] | ((uint16_t)blob[9] << 8)) ==
                bs_cfg_checksum16(blob + BS_COOKIE_DAT_HDR_BYTES, 512u),
            "payload checksum");
  {
    static uint8_t exact[BS_COOKIE_DAT_BYTES];
    CK_ASSERT(bs_cookie_encode(exact, sizeof(exact)) == BS_COOKIE_DAT_BYTES,
              "encode fits exact-size buffer");
  }

  bs_cookie_init();
  CK_ASSERT(bs_cookie_count() == 0u, "cleared before decode");
  CK_ASSERT(bs_cookie_decode(blob, len) == 1u, "decode COOKIES.DAT");
  CK_ASSERT(bs_cookie_count() == BS_COOKIE_MAX, "decoded all 4 slots");
  for (i = 0u; i < BS_COOKIE_MAX; ++i) {
    char host[32];
    char key[16];
    char want[16];
    uint8_t is_storage = (uint8_t)(i & 1u);
    snprintf(host, sizeof(host), "h%u.example", (unsigned)i);
    snprintf(key, sizeof(key), "k%u", (unsigned)i);
    snprintf(want, sizeof(want), "v%u", (unsigned)i);
    CK_ASSERT(bs_cookie_get(host, key, is_storage, buf, sizeof(buf)) == 1u &&
                  strcmp(buf, want) == 0,
              "round-trip entry value/storage split");
    if (is_storage) {
      CK_ASSERT(bs_cookie_build_header(host, 1u, buf, sizeof(buf)) == 0u,
                "round-trip storage never emitted in Cookie header");
    } else if (i >= 8u) {
      CK_ASSERT(bs_cookie_build_header(host, 1u, buf, sizeof(buf)) > 0u,
                "round-trip Secure emitted over HTTPS");
      CK_ASSERT(bs_cookie_build_header(host, 0u, buf, sizeof(buf)) == 0u,
                "round-trip Secure omitted over HTTP");
    }
  }

  /* 7. Encode/decode empty vault (clear cookies lifecycle). */
  bs_cookie_init();
  len = bs_cookie_encode(blob, sizeof(blob));
  CK_ASSERT(len == BS_COOKIE_DAT_BYTES, "encode empty vault");
  {
    uint16_t j;
    for (j = 0u; j < BS_COOKIE_MAX * BS_COOKIE_ENTRY_BYTES; ++j) {
      if (blob[BS_COOKIE_DAT_HDR_BYTES + j] != 0u) {
        break;
      }
    }
    CK_ASSERT(j == BS_COOKIE_MAX * BS_COOKIE_ENTRY_BYTES,
              "empty vault payload zeroed");
  }
  CK_ASSERT(bs_cookie_decode(blob, len) == 1u && bs_cookie_count() == 0u,
            "decode empty vault");

  /* 8. Abuse: malformed/truncated/oversize/tampered COOKIES.DAT fails closed. */
  bs_cookie_init();
  CK_ASSERT(bs_cookie_set("c64ermu.com", "keep", "1", 0u) == 1u, "seed valid");
  CK_ASSERT(bs_cookie_set("c64ermu.com", "sec", "2", BS_COOKIE_F_SECURE) == 1u,
            "seed secure");
  len = bs_cookie_encode(blob, sizeof(blob));
  CK_ASSERT(len == BS_COOKIE_DAT_BYTES, "baseline encode");
  memcpy(base, blob, BS_COOKIE_DAT_BYTES);

  CK_ASSERT(bs_cookie_decode(NULL, 0u) == 0u && bs_cookie_count() == 0u,
            "reject NULL buffer and clear vault");
  CK_ASSERT(bs_cookie_decode(blob, (uint16_t)(len - 1u)) == 0u &&
                bs_cookie_count() == 0u,
            "reject truncated COOKIES.DAT and clear vault");
  CK_ASSERT(bs_cookie_decode(blob, (uint16_t)(len + 1u)) == 0u &&
                bs_cookie_count() == 0u,
            "reject oversize/trailing COOKIES.DAT");

  blob[0] = 'X';
  CK_ASSERT(bs_cookie_decode(blob, len) == 0u && bs_cookie_count() == 0u,
            "reject bad magic");
  memcpy(blob, base, BS_COOKIE_DAT_BYTES);

  blob[4] = 2u;
  CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject bad version");
  memcpy(blob, base, BS_COOKIE_DAT_BYTES);

  blob[5] = 1u;
  CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject nonzero reserved byte");
  memcpy(blob, base, BS_COOKIE_DAT_BYTES);

  blob[6] ^= 0x01u;
  CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject bad payload length");
  memcpy(blob, base, BS_COOKIE_DAT_BYTES);

  blob[8] ^= 0x01u;
  CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject bad checksum");
  memcpy(blob, base, BS_COOKIE_DAT_BYTES);

  CK_ASSERT(bs_cookie_decode(blob, len) == 1u && bs_cookie_count() == 2u,
            "baseline decode valid");

  /* 9. Semantic abuse cases with valid checksum (fail closed, no partial import). */
  {
    uint8_t *s0 = ck_slot(blob, 0u);
    uint8_t *s1 = ck_slot(blob, 1u);
    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s1[0] = (uint8_t)(s1[0] | 0x08u);
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u && bs_cookie_count() == 0u,
              "reject reserved flag bits and avoid partial import");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    memset(blob + BS_COOKIE_DAT_HDR_BYTES + 1u, 'a', 39u);
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u,
              "reject non-NUL-terminated host");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    memset(blob + BS_COOKIE_DAT_HDR_BYTES + 40u, 'k', 24u);
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u,
              "reject non-NUL-terminated key");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    memset(blob + BS_COOKIE_DAT_HDR_BYTES + 64u, 'v', 64u);
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u,
              "reject non-NUL-terminated val");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[1] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject empty host");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[40] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject empty key");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[1] = 'a'; s0[2] = '\r'; s0[3] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject CR in host");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[1] = ';'; s0[2] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject semicolon in host");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[1] = '='; s0[2] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject equals in host");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[40] = 'k'; s0[41] = '\n'; s0[42] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject LF in key");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[40] = '='; s0[41] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject equals in key");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[64] = 'v'; s0[65] = ';'; s0[66] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject semicolon in val");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[64] = 'v'; s0[65] = 0x01u; s0[66] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject control char in val");

    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[64] = 'v'; s0[65] = 0x7Fu; s0[66] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 0u, "reject DEL in val");

    /* '=' is valid in cookie values (only ';' and controls are rejected). */
    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s0 = ck_slot(blob, 0u);
    s0[64] = 'a'; s0[65] = '='; s0[66] = 'b'; s0[67] = 0u;
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 1u &&
                  bs_cookie_get("c64ermu.com", "keep", 0u, buf, sizeof(buf)) == 1u &&
                  strcmp(buf, "a=b") == 0,
              "allow equals in val");

    /* Dead slot ignored even if its field bytes contain garbage. */
    memcpy(blob, base, BS_COOKIE_DAT_BYTES);
    s1 = ck_slot(blob, 1u);
    s1[0] = 0u;
    memset(s1 + 1, 0xFF, BS_COOKIE_ENTRY_BYTES - 1u);
    ck_reseal(blob);
    CK_ASSERT(bs_cookie_decode(blob, len) == 1u && bs_cookie_count() == 1u &&
                  bs_cookie_get("c64ermu.com", "keep", 0u, buf, sizeof(buf)) == 1u &&
                  bs_cookie_get("c64ermu.com", "sec", 0u, buf, sizeof(buf)) == 0u,
              "ignore dead slot");
  }

  /* 7. Tiered capacity: REU/GeoRAM spill (16-slot COOKIES.DAT). */
  {
    static uint8_t big[BS_COOKIE_DAT16_BYTES];
    uint16_t spill_slot;

    /* Start from a known extmem state; tier 0 until configured. */
    bs_extmem_host_configure(BS_EXTMEM_NONE, 0u);
    bs_cookie_init();
    CK_ASSERT(bs_cookie_spill_active() == 0u, "tier 0 without extmem");
    CK_ASSERT(bs_cookie_set("t0.example", "k", "v", 0u) == 1u, "tier0 set");
    CK_ASSERT(bs_cookie_encode(blob, sizeof(blob)) == BS_COOKIE_DAT_BYTES,
              "tier0 encode stays 522 B");
    bs_cookie_init();

    /* Tier 1: 2 MB REU configured (host model clamps to 512 KB) -> spill
     * active, 16-slot container. Spill lives in the reserved last slot. */
    bs_extmem_host_configure(BS_EXTMEM_REU, 2048u);
    spill_slot = (uint16_t)((bs_extmem_info()->size_kb / 32u) - 1u);
    CK_ASSERT(bs_cookie_spill_active() == 1u, "tier 1 with 2 MB REU");

    /* Whitelist abuse: payload length 1024 (valid checksum + slots) is
     * neither the 4-slot nor the 16-slot size -> fail closed. */
    memset(big, 0, sizeof(big));
    big[0] = 'B'; big[1] = 'S'; big[2] = 'C'; big[3] = 'K';
    big[4] = 1u;
    big[6] = 0x00u; big[7] = 0x04u; /* payload len 1024 LE - FORBIDDEN */
    big[BS_COOKIE_DAT_HDR_BYTES + 0u] = 0x01u;
    memcpy(big + BS_COOKIE_DAT_HDR_BYTES + 1u, "h.example", 10u);
    memcpy(big + BS_COOKIE_DAT_HDR_BYTES + 40u, "k", 2u);
    memcpy(big + BS_COOKIE_DAT_HDR_BYTES + 64u, "v", 2u);
    ck_reseal16(big, BS_COOKIE_DAT16_PAYLOAD_BYTES / 2u);
    CK_ASSERT(bs_cookie_decode(big, BS_COOKIE_DAT_HDR_BYTES + 1024u) == 0u &&
                  bs_cookie_count() == 0u,
              "reject forbidden payload length 1024");

    /* Tier-1 encode: 6 cookies -> 16-slot container, overflow spilled. */
    bs_cookie_init();
    CK_ASSERT(bs_cookie_set("a.example", "k1", "va1", 0u) == 1u, "set a1");
    CK_ASSERT(bs_cookie_set("b.example", "k2", "vb2", 0u) == 1u, "set b2");
    CK_ASSERT(bs_cookie_set("c.example", "k3", "vc3", 0u) == 1u, "set c3");
    CK_ASSERT(bs_cookie_set("d.example", "k4", "vd4", 0u) == 1u, "set d4");
    CK_ASSERT(bs_cookie_set("e.example", "k5", "ve5", 0u) == 1u, "set e5");
    CK_ASSERT(bs_cookie_set("f.example", "k6", "vf6", 0u) == 1u, "set f6");
    memset(big, 0, sizeof(big));
    len = bs_cookie_encode(big, sizeof(big));
    CK_ASSERT(len == BS_COOKIE_DAT16_BYTES, "tier1 encode is 2,058 B");
    CK_ASSERT(len > 0u && big[6] == 0x00u && big[7] == 0x08u,
              "tier1 payload length LE16 2048");
    CK_ASSERT(((uint16_t)(big[8] | (big[9] << 8))) ==
                  bs_cfg_checksum16(big + BS_COOKIE_DAT_HDR_BYTES,
                                    BS_COOKIE_DAT16_PAYLOAD_BYTES),
              "tier1 payload checksum");

    /* Working set (slots 0-3) holds 4 of the 6; spill holds the rest. */
    CK_ASSERT(ck_slot(big, 0u)[0] == 0x01u, "tier1 slot0 used");
    CK_ASSERT(ck_slot(big, 4u)[0] == 0x01u || ck_slot(big, 5u)[0] == 0x01u,
              "tier1 overflow spilled to slots 4+");

    /* Tier-1 restore: wipe, decode, working set back AND spill served. */
    bs_cookie_init();
    CK_ASSERT(bs_cookie_decode(big, len) == 1u, "tier1 decode 2,058 B");
    CK_ASSERT(bs_cookie_count() == BS_COOKIE_MAX, "tier1 working set = 4");
    CK_ASSERT(bs_cookie_get("e.example", "k5", 0u, buf, sizeof(buf)) == 1u &&
                  strcmp(buf, "ve5") == 0,
              "tier1 restore working set");
    CK_ASSERT(bs_cookie_build_header("e.example", 1u, buf, sizeof(buf)) > 0u &&
                  strstr(buf, "k5=ve5") != NULL,
              "tier1 spilled cookie served by build_header");
    CK_ASSERT(bs_cookie_build_header("f.example", 1u, buf, sizeof(buf)) > 0u &&
                  strstr(buf, "k6=vf6") != NULL,
              "tier1 spilled cookie 2 served by build_header");

    /* Eviction capture: filling the working set spills evicted entries,
     * which must still be emitted and re-persisted. */
    bs_cookie_init();
    CK_ASSERT(bs_cookie_set("w.example", "w1", "v1", 0u) == 1u, "w1");
    CK_ASSERT(bs_cookie_set("w.example", "w2", "v2", 0u) == 1u, "w2");
    CK_ASSERT(bs_cookie_set("w.example", "w3", "v3", 0u) == 1u, "w3");
    CK_ASSERT(bs_cookie_set("w.example", "w4", "v4", 0u) == 1u, "w4");
    CK_ASSERT(bs_cookie_count() == BS_COOKIE_MAX, "working set full");
    CK_ASSERT(bs_cookie_set("x.example", "x1", "vx1", 0u) == 1u, "x1 evicts");
    CK_ASSERT(bs_cookie_build_header("w.example", 1u, buf, sizeof(buf)) > 0u,
              "evicted host still served");
    CK_ASSERT(strstr(buf, "w1=v1") != NULL,
              "FIFO-evicted cookie emitted from spill");
    CK_ASSERT(strstr(buf, "w2=v2") != NULL && strstr(buf, "w3=v3") != NULL &&
                  strstr(buf, "w4=v4") != NULL,
              "remaining working-set cookies still emitted");

    /* Hostile spill: control char in a spilled slot's key must never be
     * emitted (extmem is untrusted storage). */
    {
      uint8_t hostile[BS_COOKIE_ENTRY_BYTES];
      memset(hostile, 0, sizeof(hostile));
      hostile[0] = 0x01u;
      memcpy(hostile + 1u, "evil.example", 13u);
      memcpy(hostile + 40u, "hk", 2u);
      hostile[64] = 'h';
      hostile[65] = 0x01u; /* control char in value */
      hostile[66] = 0u;
      bs_extmem_write(spill_slot, 0u, hostile, BS_COOKIE_ENTRY_BYTES);
      buf[0] = '\0';
      (void)bs_cookie_build_header("evil.example", 1u, buf, sizeof(buf));
      CK_ASSERT(strstr(buf, "hk=h") == NULL,
                "hostile spilled slot never emitted");
    }

    /* Hostile overflow slot inside the FILE: whole file rejected. */
    memset(big, 0, sizeof(big));
    len = bs_cookie_encode(big, sizeof(big));
    if (len == BS_COOKIE_DAT16_BYTES) {
      uint8_t *s5 = ck_slot(big, 5u);
      s5[0] = 0x01u;
      memcpy(s5 + 1u, "evil.example", 13u);
      memcpy(s5 + 40u, "bad;", 5u);
      memcpy(s5 + 64u, "v", 2u);
      ck_reseal16(big, BS_COOKIE_DAT16_PAYLOAD_BYTES);
      CK_ASSERT(bs_cookie_decode(big, len) == 0u && bs_cookie_count() == 0u,
                "reject hostile overflow slot in file");
    }

    /* Back to tier 0: encode returns to the 522 B container. */
    bs_extmem_host_configure(BS_EXTMEM_NONE, 0u);
    bs_cookie_init();
    CK_ASSERT(bs_cookie_spill_active() == 0u, "tier 0 restored");
    CK_ASSERT(bs_cookie_set("t0.example", "k", "v", 0u) == 1u, "tier0 set 2");
    CK_ASSERT(bs_cookie_encode(blob, sizeof(blob)) == BS_COOKIE_DAT_BYTES,
              "tier0 encode after tier1 stays 522 B");
    bs_cookie_init();
  }

  if (g_ck_failures == 0) {
    printf("  [OK] test_cookies\n");
  }
  return g_ck_failures;
}
