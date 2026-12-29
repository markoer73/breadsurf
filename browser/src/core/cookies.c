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

#ifndef BREADSURF_HOST_TEST
#include "breadsurf/c64_hw.h"
#if BS_COOKIE_TIER
#include "breadsurf/ntp_client.h"
#endif
#endif

#include <stddef.h>
#include <string.h>

#ifdef BREADSURF_HOST_TEST
static char ck_low(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static uint8_t ck_ci_match(const char *a, const char *b, uint8_t n) {
  uint8_t i;
  for (i = 0u; i < n; ++i) {
    if (a[i] == '\0' || ck_low(a[i]) != ck_low(b[i])) {
      return 0u;
    }
  }
  return 1u;
}
#endif


#ifdef BREADSURF_HOST_TEST
static bs_cookie_entry_t g_ck;
static bs_cookie_entry_t g_host_vault[BS_COOKIE_MAX];
static const char *g_qk;
static const char *g_qv;
static uint8_t g_qkl;
static uint8_t g_qvl;
static uint8_t g_free_slot;
static uint8_t g_cookie_evict_idx;
/* Host model of the overlay's last-evicted entry (see take-evicted ABI). */
static bs_cookie_entry_t g_ck_evicted;
static uint8_t g_ck_evicted_pending;

static void ck_slot_rw(uint8_t idx, uint8_t wr) {
  if (wr) {
    g_host_vault[idx] = g_ck;
  } else {
    g_ck = g_host_vault[idx];
  }
}

static uint8_t ck_read_flags(uint8_t idx) {
  return g_host_vault[idx].flags;
}

static uint8_t ck_valid(const char *s, uint8_t n, uint8_t no_eq) {
  uint8_t i;
  if (s == NULL) {
    return 0u;
  }
  for (i = 0u; i < n; ++i) {
    uint8_t c = (uint8_t)s[i];
    if (c < 0x20u || c == 0x7Fu || c == ';' || (no_eq && c == '=')) {
      return 0u;
    }
  }
  return 1u;
}

static uint8_t ck_clamp(uint8_t n, uint8_t cap) {
  return (n > cap) ? cap : n;
}

static void ck_copy_n(char *dst, const char *src, uint8_t n) {
  uint8_t i;
  for (i = 0u; i < n; ++i) {
    dst[i] = src[i];
  }
  dst[n] = '\0';
}

static uint8_t ck_find(const char *host, uint8_t is_storage) {
  uint8_t i;
  uint8_t hlen = (uint8_t)strlen(host);
  uint8_t st = is_storage ? BS_COOKIE_F_STORAGE : 0u;
  g_free_slot = 0xFFu;
  for (i = 0u; i < BS_COOKIE_MAX; ++i) {
    uint8_t fl = ck_read_flags(i);
    if ((fl & BS_COOKIE_F_USED) == 0u) {
      if (g_free_slot == 0xFFu) {
        g_free_slot = i;
      }
      continue;
    }
    if ((uint8_t)(fl & BS_COOKIE_F_STORAGE) != st) {
      continue;
    }
    ck_slot_rw(i, 0u);
    if (g_ck.host[hlen] == '\0' && ck_ci_match(g_ck.host, host, hlen)) {
      uint8_t k;
      for (k = 0u; k < g_qkl && g_ck.key[k] == g_qk[k]; ++k) {
      }
      if (k == g_qkl && g_ck.key[k] == '\0') {
        return i;
      }
    }
  }
  return 0xFFu;
}

static uint8_t ck_store(const char *host, uint8_t flags) {
  uint8_t hlen;
  uint8_t slot;
  uint8_t st = (uint8_t)(flags & BS_COOKIE_F_STORAGE);

  if (host == NULL || g_qkl == 0u) {
    return 0u;
  }
  hlen = (uint8_t)strlen(host);
  if (hlen == 0u || !ck_valid(host, hlen, 1u) ||
      !ck_valid(g_qk, g_qkl, 1u) || !ck_valid(g_qv, g_qvl, 0u)) {
    return 0u;
  }

  slot = ck_find(host, st);
  if (slot == 0xFFu) {
    if (g_free_slot == 0xFFu) {
      g_free_slot = g_cookie_evict_idx;
      g_cookie_evict_idx =
          (uint8_t)((g_cookie_evict_idx + 1u) & (BS_COOKIE_MAX - 1u));
      /* FIFO eviction: hand the victim to the spill layer (take-evicted). */
      g_ck_evicted = g_host_vault[g_free_slot];
      g_ck_evicted_pending = 1u;
    }
    slot = g_free_slot;
    memset(&g_ck, 0, sizeof(g_ck));
    hlen = ck_clamp(hlen, (uint8_t)(sizeof(g_ck.host) - 1u));
    ck_copy_n(g_ck.host, host, hlen);
    for (; hlen > 0u; ) {
      --hlen;
      g_ck.host[hlen] = ck_low(g_ck.host[hlen]);
    }
    ck_copy_n(g_ck.key, g_qk, ck_clamp(g_qkl, (uint8_t)(sizeof(g_ck.key) - 1u)));
  }
  g_ck.flags = (uint8_t)(BS_COOKIE_F_USED | st | (flags & BS_COOKIE_F_SECURE));
  ck_copy_n(g_ck.val, g_qv, ck_clamp(g_qvl, (uint8_t)(sizeof(g_ck.val) - 1u)));
  ck_slot_rw(slot, 1u);
  return 1u;
}

static void ck_ram_init(void) {
  uint8_t i;
  memset(&g_ck, 0, sizeof(g_ck));
  for (i = 0u; i < BS_COOKIE_MAX; ++i) {
    ck_slot_rw(i, 1u);
  }
  g_cookie_evict_idx = 0u;
}

static uint8_t ck_ram_set(const char *host, const char *key, const char *val,
                          uint8_t flags) {
  if (key == NULL || val == NULL) {
    return 0u;
  }
  g_qk = key;
  g_qkl = (uint8_t)strlen(key);
  g_qv = val;
  g_qvl = (uint8_t)strlen(val);
  return ck_store(host, flags);
}

static uint8_t ck_ram_get(const char *host, const char *key, uint8_t is_storage,
                      char *out_val, uint8_t out_max) {
  if (host == NULL || key == NULL || out_val == NULL || out_max == 0u) {
    return 0u;
  }
  g_qk = key;
  g_qkl = (uint8_t)strlen(key);
  if (ck_find(host, is_storage) == 0xFFu) {
    return 0u;
  }
  ck_copy_n(out_val, g_ck.val,
            ck_clamp((uint8_t)strlen(g_ck.val), (uint8_t)(out_max - 1u)));
  return 1u;
}

static uint8_t ck_del_current(const char *host, uint8_t st) {
  uint8_t slot = ck_find(host, st);
  if (slot == 0xFFu) {
    return 0u;
  }
  g_ck.flags = 0u;
  ck_slot_rw(slot, 1u);
  return 1u;
}

static uint8_t ck_ram_delete(const char *host, const char *key,
                         uint8_t is_storage) {
  if (host == NULL || key == NULL) {
    return 0u;
  }
  g_qk = key;
  g_qkl = (uint8_t)strlen(key);
  return ck_del_current(host, is_storage ? BS_COOKIE_F_STORAGE : 0u);
}

static uint8_t ck_is_ws(char c) {
  return (c == ' ' || c == '\t') ? 1u : 0u;
}

static uint8_t ck_ram_ingest(const char *host, const char *s) {
  uint8_t i = 0u;
  uint8_t k0, k1, v0, v1;
  uint8_t flags = 0u;
  uint8_t do_delete = 0u;

  if (host == NULL || host[0] == '\0' || s == NULL) {
    return 0u;
  }
  while (s[i] != '\0') {
    uint8_t c = (uint8_t)s[i];
    if (c < 0x20u || c == 0x7Fu || i == 254u) {
      return 0u;
    }
    ++i;
  }

  i = 0u;
  while (ck_is_ws(s[i])) {
    ++i;
  }
  k0 = i;
  while (s[i] != '\0' && s[i] != '=' && s[i] != ';') {
    ++i;
  }
  if (s[i] != '=') {
    return 0u;
  }
  k1 = i;
  while (k1 > k0 && ck_is_ws(s[k1 - 1u])) {
    --k1;
  }
  if (k1 == k0) {
    return 0u;
  }
  ++i;

  while (ck_is_ws(s[i])) {
    ++i;
  }
  v0 = i;
  while (s[i] != '\0' && s[i] != ';') {
    ++i;
  }
  v1 = i;
  while (v1 > v0 && ck_is_ws(s[v1 - 1u])) {
    --v1;
  }

  while (s[i] == ';') {
    uint8_t a0, a1, alen;
    ++i;
    while (ck_is_ws(s[i])) {
      ++i;
    }
    a0 = i;
    while (s[i] != '\0' && s[i] != ';') {
      ++i;
    }
    a1 = i;
    while (a1 > a0 && ck_is_ws(s[a1 - 1u])) {
      --a1;
    }
    alen = (uint8_t)(a1 - a0);
    if (alen == 6u && ck_ci_match(s + a0, "secure", 6u)) {
      flags |= BS_COOKIE_F_SECURE;
    } else if (alen > 8u && ck_ci_match(s + a0, "max-age=", 8u)) {
      uint8_t m = (uint8_t)(a0 + 8u);
      while (m < a1 && ck_is_ws(s[m])) {
        ++m;
      }
      if (m < a1 && (s[m] == '-' || (s[m] == '0' && (uint8_t)(m + 1u) == a1))) {
        do_delete = 1u;
      }
    } else if (alen > 7u && ck_ci_match(s + a0, "domain=", 7u)) {
      uint8_t d0 = (uint8_t)(a0 + 7u);
      uint8_t dl;
      while (d0 < a1 && ck_is_ws(s[d0])) {
        ++d0;
      }
      if (d0 < a1 && s[d0] == '.') {
        ++d0;
      }
      dl = (uint8_t)(a1 - d0);
      if (dl > 0u && !(host[dl] == '\0' && ck_ci_match(host, s + d0, dl))) {
        return 0u;
      }
    }
  }

  g_qk = s + k0;
  g_qkl = (uint8_t)(k1 - k0);
  g_qv = s + v0;
  g_qvl = (uint8_t)(v1 - v0);
  if (do_delete) {
    (void)ck_del_current(host, 0u);
    return 1u;
  }
  return ck_store(host, flags);
}

static uint8_t ck_ram_build(const char *host, uint8_t is_https,
                               char *out_buf, uint8_t max_len) {
  uint8_t i;
  uint8_t pos = 0u;
  uint8_t hlen;

  if (out_buf == NULL || max_len == 0u) {
    return 0u;
  }
  out_buf[0] = '\0';
  if (host == NULL || host[0] == '\0') {
    return 0u;
  }
  hlen = (uint8_t)strlen(host);
  for (i = 0u; i < BS_COOKIE_MAX; ++i) {
    uint8_t fl = ck_read_flags(i);
    uint8_t klen, vlen, need;
    if ((fl & BS_COOKIE_F_USED) == 0u ||
        (fl & BS_COOKIE_F_STORAGE) != 0u ||
        ((fl & BS_COOKIE_F_SECURE) != 0u && !is_https)) {
      continue;
    }
    ck_slot_rw(i, 0u);
    if (g_ck.host[hlen] != '\0' || !ck_ci_match(g_ck.host, host, hlen)) {
      continue;
    }
    klen = (uint8_t)strlen(g_ck.key);
    vlen = (uint8_t)strlen(g_ck.val);
    need = (uint8_t)((pos > 0u ? 2u : 0u) + klen + 1u + vlen);
    if ((uint16_t)pos + (uint16_t)need >= (uint16_t)max_len) {
      break;
    }
    if (pos > 0u) {
      out_buf[pos++] = ';';
      out_buf[pos++] = ' ';
    }
    ck_copy_n(out_buf + pos, g_ck.key, klen);
    pos = (uint8_t)(pos + klen);
    out_buf[pos++] = '=';
    ck_copy_n(out_buf + pos, g_ck.val, vlen);
    pos = (uint8_t)(pos + vlen);
  }
  return pos;
}

static uint8_t ck_ram_count(void) {
  uint8_t i;
  uint8_t cnt = 0u;
  for (i = 0u; i < BS_COOKIE_MAX; ++i) {
    if ((ck_read_flags(i) & BS_COOKIE_F_USED) != 0u) {
      ++cnt;
    }
  }
  return cnt;
}

static uint8_t ck_ram_take_evicted(uint8_t *out_entry) {
  if (g_ck_evicted_pending == 0u) {
    return 0u;
  }
  g_ck_evicted_pending = 0u;
  memcpy(out_entry, &g_ck_evicted, BS_COOKIE_ENTRY_BYTES);
  return 1u;
}
#else
extern uint8_t g_cookies_ovl_ready;
extern uint8_t bs_asm_cookie_export(uint8_t *out);
#if BS_COOKIE_TIER
extern void bs_cookie_ram_init(uint8_t *evict_dst);
extern uint8_t bs_cookie_ram_set(const char *host, const char *key,
                                 const char *val, uint8_t flags);
extern uint8_t bs_cookie_ram_ingest_header(const char *host,
                                           const char *set_cookie_val);
extern uint8_t bs_cookie_ram_build_header(const char *host, uint8_t is_https,
                                          char *out_buf, uint8_t max_len);
extern uint8_t bs_cookie_ram_build_spill(void);
#endif
#endif

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_CK_NOINLINE __attribute__((noinline))
#else
#define BS_CK_NOINLINE
#endif

static BS_CK_NOINLINE uint8_t ck_field_ok(const char *s, uint8_t max_bytes,
                                          uint8_t no_eq);

/* Validate one untrusted 128 B slot (flags, NUL-terminated clean fields). */
#if BS_COOKIE_TIER
static BS_CK_NOINLINE uint8_t ck_entry_valid(const uint8_t *p) {
#else
static inline uint8_t ck_entry_valid(const uint8_t *p) {
#endif
  uint8_t fl = p[0];
  if ((fl & ~(uint8_t)BS_COOKIE_F_VALID_MASK) != 0u ||
      (fl & BS_COOKIE_F_USED) == 0u) {
    return 0u;
  }
  if (p[1] == 0u || p[40] == 0u ||
      !ck_field_ok((const char *)(p + 1), 39u, 1u) ||
      !ck_field_ok((const char *)(p + 40), 24u, 1u) ||
      !ck_field_ok((const char *)(p + 64), 64u, 0u)) {
    return 0u;
  }
  return 1u;
}

#if BS_COOKIE_TIER

/* -------------------- Tiered spill layer (shared) --------------------
 * On REU machines with >= 256 KB (>= 8 extmem slots) the 4-slot RAM working
 * set is backed by a 12-slot extmem spill in the reserved last extmem slot.
 * Spill contents are untrusted storage: every entry is re-validated with the
 * same rules as COOKIES.DAT decode before use. On the 40-col C64 build the
 * eviction capture/flush runs in asm (overlay stage + stub REU DMA) while
 * the host build runs the same semantics in C. */

#ifdef BREADSURF_HOST_TEST
#define bs_cookie_ram_init ck_ram_init
#define bs_cookie_ram_set ck_ram_set
#define bs_cookie_ram_get ck_ram_get
#define bs_cookie_ram_delete ck_ram_delete
#define bs_cookie_ram_ingest_header ck_ram_ingest
#define bs_cookie_ram_build_header ck_ram_build
#define bs_cookie_ram_count ck_ram_count
#endif

static uint8_t ck_field_ok(const char *s, uint8_t max_bytes, uint8_t no_eq);

static uint8_t g_ck_scratch[BS_COOKIE_ENTRY_BYTES]; /* spill & evicted buffer */
static uint8_t g_ck_spill_cur;
#ifdef BREADSURF_HOST_TEST
static uint8_t g_ck_probe[BS_COOKIE_ENTRY_BYTES];   /* spill read-backs */
#endif

static BS_CK_NOINLINE uint8_t ck_tier(void) {
  const bs_extmem_info_t *info = bs_extmem_info();
  return (info->type == BS_EXTMEM_REU && info->size_kb >= 256u) ? 1u : 0u;
}

uint8_t bs_cookie_spill_active(void) {
  return ck_tier();
}

static BS_CK_NOINLINE uint16_t ck_spill_slot(void) {
  return (uint16_t)((bs_extmem_info()->size_kb >> 5) - 1u);
}

/* Spill ops require the RAM layer to be live (overlay resident on C64). */
static BS_CK_NOINLINE uint8_t ck_spill_ok(void) {
#ifdef BREADSURF_HOST_TEST
  return ck_tier();
#else
  return (ck_tier() && g_cookies_ovl_ready != 0u) ? 1u : 0u;
#endif
}

#ifdef BREADSURF_HOST_TEST
/* Place a spilled entry: first free overflow slot, else FIFO round-robin. */
static void ck_spill_place(const uint8_t *entry) {
  uint16_t slot = ck_spill_slot();
  uint8_t j;
  for (j = 0u; j < BS_COOKIE_SPILL_MAX; ++j) {
    bs_extmem_read(slot, (uint16_t)((uint16_t)j * BS_COOKIE_ENTRY_BYTES),
                   g_ck_probe, BS_COOKIE_ENTRY_BYTES);
    if ((g_ck_probe[0] & BS_COOKIE_F_USED) == 0u) {
      break;
    }
  }
  if (j == BS_COOKIE_SPILL_MAX) {
    j = g_ck_spill_cur;
    g_ck_spill_cur = (uint8_t)((g_ck_spill_cur + 1u) % BS_COOKIE_SPILL_MAX);
  }
  bs_extmem_write(slot, (uint16_t)((uint16_t)j * BS_COOKIE_ENTRY_BYTES), entry,
                  BS_COOKIE_ENTRY_BYTES);
}
#endif /* BREADSURF_HOST_TEST */

/* Post-store spill bookkeeping: rescue the FIFO-evicted entry into the REU
 * spill ring. Re-stored cookies keep a stale spill copy until FIFO reuses
 * the slot; the header builder skips spill entries superseded by the working
 * set or a newer spill entry. */
#ifndef BREADSURF_HOST_TEST
static BS_CK_NOINLINE void ck_spill_rw(uint8_t idx, uint8_t wr) {
  uint16_t slot = ck_spill_slot();
  uint16_t off = (uint16_t)((uint16_t)idx << 7);
  if (wr) {
    bs_extmem_write(slot, off, g_ck_scratch, BS_COOKIE_ENTRY_BYTES);
  } else {
    bs_extmem_read(slot, off, g_ck_scratch, BS_COOKIE_ENTRY_BYTES);
  }
}
#endif

static BS_CK_NOINLINE void ck_spill_after_store(void) {
  if (!ck_spill_ok()) {
    return;
  }
#ifdef BREADSURF_HOST_TEST
  if (ck_ram_take_evicted(g_ck_scratch) != 0u && ck_entry_valid(g_ck_scratch)) {
    ck_spill_place(g_ck_scratch);
  }
#else
  if ((g_ck_scratch[0] & BS_COOKIE_F_USED) != 0u) {
    ck_spill_rw(g_ck_spill_cur, 1u);
    g_ck_scratch[0] = 0u;
    if (++g_ck_spill_cur >= BS_COOKIE_SPILL_MAX) {
      g_ck_spill_cur = 0u;
    }
  }
#endif
}

#ifdef BREADSURF_HOST_TEST
/* Remove any spilled entry matching exact host + key (CI host). */
static void ck_spill_dedup(const char *host, const char *key) {
  uint16_t slot = ck_spill_slot();
  uint8_t hlen = (uint8_t)strlen(host);
  uint8_t klen = (uint8_t)strlen(key);
  uint8_t j;
  for (j = 0u; j < BS_COOKIE_SPILL_MAX; ++j) {
    bs_extmem_read(slot, (uint16_t)((uint16_t)j * BS_COOKIE_ENTRY_BYTES),
                   g_ck_probe, BS_COOKIE_ENTRY_BYTES);
    if ((g_ck_probe[0] & BS_COOKIE_F_USED) != 0u &&
        g_ck_probe[1u + hlen] == 0u &&
        ck_ci_match(host, (const char *)&g_ck_probe[1], hlen) &&
        g_ck_probe[40u + klen] == 0u &&
        memcmp(&g_ck_probe[40], key, klen) == 0) {
      memset(g_ck_probe, 0, BS_COOKIE_ENTRY_BYTES);
      bs_extmem_write(slot, (uint16_t)((uint16_t)j * BS_COOKIE_ENTRY_BYTES),
                      g_ck_probe, BS_COOKIE_ENTRY_BYTES);
    }
  }
}
#endif

#ifndef BREADSURF_HOST_TEST
extern uint8_t g_hw_ovl_ready;
bs_ntp_stage_t g_ntp_st; /* Lives in .bss (hiram) — zero soft stack! */

static BS_CK_NOINLINE uint8_t ck_ntp_run(uint8_t op) {
  if ((g_hw_ovl_ready & 4u) == 0u ||
      (op != BS_NTP_OP_RESET && ((const uint8_t *)&g_ntp_st.now_epoch)[3] == 0u)) {
    return 0u;
  }
  g_ntp_st.op = op;
  bs_asm_run_reu_ovl(0x80u, &g_ntp_st);
  return g_ntp_st.expired;
}
#endif

static void ck_spill_clear(void) {
  uint8_t j;
  if (!ck_tier()) {
    return;
  }
  memset(g_ck_scratch, 0, BS_COOKIE_ENTRY_BYTES);
  j = BS_COOKIE_SPILL_MAX;
  do {
    --j;
#ifdef BREADSURF_HOST_TEST
    bs_extmem_write(ck_spill_slot(),
                    (uint16_t)((uint16_t)j * BS_COOKIE_ENTRY_BYTES),
                    g_ck_scratch, BS_COOKIE_ENTRY_BYTES);
#else
    ck_spill_rw(j, 1u);
#endif
  } while (j != 0u);
  g_ck_spill_cur = 0u;
}

/* ----------------------------- Public API ----------------------------- */

void bs_cookie_init(void) {
#ifdef BREADSURF_HOST_TEST
  bs_cookie_ram_init();
  g_ck_evicted_pending = 0u;
#else
  bs_cookie_ram_init(g_ck_scratch);
#if BS_COOKIE_TIER
  (void)ck_ntp_run(BS_NTP_OP_RESET);
#endif
#endif
#if BS_COOKIE_TIER
  ck_spill_clear();
#endif
}

#ifdef BREADSURF_HOST_TEST
uint8_t bs_cookie_set(const char *host, const char *key, const char *val,
                      uint8_t flags) {
  uint8_t ok = bs_cookie_ram_set(host, key, val, flags);
  if (ok != 0u) {
    ck_spill_after_store();
  }
  return ok;
}
#endif

#ifdef BREADSURF_HOST_TEST
uint8_t bs_cookie_get(const char *host, const char *key, uint8_t is_storage,
                      char *out_val, uint8_t out_max) {
  return bs_cookie_ram_get(host, key, is_storage, out_val, out_max);
}
#endif /* BREADSURF_HOST_TEST */

#ifdef BREADSURF_HOST_TEST
uint8_t bs_cookie_delete(const char *host, const char *key,
                         uint8_t is_storage) {
  uint8_t ok = bs_cookie_ram_delete(host, key, is_storage);
  if (ok != 0u) {
    ck_spill_dedup(host, key);
  }
  return ok;
}
#endif /* BREADSURF_HOST_TEST */

uint8_t bs_cookie_ingest_header(const char *host, const char *s) {
  uint8_t ok;
#ifndef BREADSURF_HOST_TEST
  g_ntp_st.host = host;
  g_ntp_st.hdr_or_key = s;
  if (ck_ntp_run(BS_NTP_OP_INGEST) != 0u) {
    return 1u;
  }
  g_ck_scratch[0] = 0u;
#endif
  ok = bs_cookie_ram_ingest_header(host, s);
  if (ok != 0u) {
    ck_spill_after_store();
  }
  return ok;
}

#ifdef BREADSURF_HOST_TEST
uint8_t bs_cookie_count(void) {
  return bs_cookie_ram_count();
}
#endif /* BREADSURF_HOST_TEST */

#ifdef BREADSURF_HOST_TEST
uint8_t bs_cookie_build_header(const char *host, uint8_t is_https,
                               char *out_buf, uint8_t max_len) {
  uint8_t pos = bs_cookie_ram_build_header(host, is_https, out_buf, max_len);
  uint16_t slot;
  uint8_t j;
  uint8_t hlen;
  if (!ck_spill_ok() || host == NULL || host[0] == '\0') {
    return pos;
  }
  slot = ck_spill_slot();
  hlen = (uint8_t)strlen(host);
  for (j = 0u; j < BS_COOKIE_SPILL_MAX; ++j) {
    const uint8_t *p = g_ck_probe;
    uint8_t fl;
    uint8_t klen;
    uint8_t vlen;
    uint8_t need;
    bs_extmem_read(slot, (uint16_t)((uint16_t)j * BS_COOKIE_ENTRY_BYTES),
                   g_ck_probe, BS_COOKIE_ENTRY_BYTES);
    fl = p[0];
    if ((fl & BS_COOKIE_F_USED) == 0u || (fl & BS_COOKIE_F_STORAGE) != 0u ||
        ((fl & BS_COOKIE_F_SECURE) != 0u && is_https == 0u)) {
      continue;
    }
    if (!ck_entry_valid(p) || p[1u + hlen] != 0u ||
        !ck_ci_match(host, (const char *)&p[1], hlen)) {
      continue;
    }
    /* Skip spill entries superseded by the working set (re-set cookies).
     * The get writes only on success, so p[64..] survives the miss case. */
    if (bs_cookie_ram_get(host, (const char *)&p[40],
                          (uint8_t)((fl & BS_COOKIE_F_STORAGE) != 0u ? 1u : 0u),
                          (char *)&p[64], 64u) != 0u) {
      continue;
    }
    klen = (uint8_t)strlen((const char *)&p[40]);
    vlen = (uint8_t)strlen((const char *)&p[64]);
    need = (uint8_t)((pos > 0u ? 2u : 0u) + klen + 1u + vlen);
    if ((uint16_t)pos + (uint16_t)need >= (uint16_t)max_len) {
      break;
    }
    if (pos > 0u) {
      out_buf[pos++] = ';';
      out_buf[pos++] = ' ';
    }
    memcpy(out_buf + pos, &p[40], klen);
    pos = (uint8_t)(pos + klen);
    out_buf[pos++] = '=';
    memcpy(out_buf + pos, &p[64], vlen);
    pos = (uint8_t)(pos + vlen);
  }
  out_buf[pos] = '\0';
  return pos;
}
#else
uint8_t bs_cookie_build_header(const char *host, uint8_t is_https,
                               char *out_buf, uint8_t max_len) {
  uint8_t pos = bs_cookie_ram_build_header(host, is_https, out_buf, max_len);
  uint8_t j;
  uint8_t idx;
  if (!ck_spill_ok() || host == NULL || host[0] == '\0' ||
      out_buf == NULL || max_len == 0u) {
    return pos;
  }
  idx = g_ck_spill_cur;
  j = BS_COOKIE_SPILL_MAX;
  do {
    uint8_t fl;
    idx = (idx == 0u) ? (uint8_t)(BS_COOKIE_SPILL_MAX - 1u)
                      : (uint8_t)(idx - 1u);
    ck_spill_rw(idx, 0u);
    fl = g_ck_scratch[0];
    if ((fl & BS_COOKIE_F_STORAGE) == 0u &&
        ((fl & BS_COOKIE_F_SECURE) == 0u || is_https != 0u) &&
        ck_entry_valid(g_ck_scratch)) {
      pos = bs_cookie_ram_build_spill();
    }
  } while (--j != 0u);
  g_ck_scratch[0] = 0u;
  if (pos > 0u) {
    g_ntp_st.host = host;
    g_ntp_st.hdr_or_key = out_buf;
    if (ck_ntp_run(BS_NTP_OP_FILTER) != 0u) {
      pos = g_ntp_st.reserved;
    }
  }
  return pos;
}
#endif /* BREADSURF_HOST_TEST */


#endif /* BS_COOKIE_TIER */

static const uint8_t kCkMagic[6] = {
    BS_COOKIE_DAT_MAGIC_0, BS_COOKIE_DAT_MAGIC_1,
    BS_COOKIE_DAT_MAGIC_2, BS_COOKIE_DAT_MAGIC_3,
    BS_COOKIE_DAT_VERSION, 0u
};

static BS_CK_NOINLINE uint8_t ck_field_ok(const char *s, uint8_t max_bytes,
                                          uint8_t no_eq) {
  uint8_t i;
  for (i = 0u; i < max_bytes; ++i) {
    uint8_t c = (uint8_t)s[i];
    if (c == 0u) {
      return 1u;
    }
    if (c < 0x20u || c == 0x7Fu || c == ';' || (no_eq && c == '=')) {
      return 0u;
    }
  }
  return 0u;
}

uint16_t bs_cookie_encode(uint8_t *out, uint16_t max_len) {
  uint16_t csum;
  uint16_t payload;
  uint8_t spill;
  if (out == NULL || max_len < BS_COOKIE_DAT_BYTES) {
    return 0u;
  }
#if BS_COOKIE_TIER
  spill = ck_spill_ok();
#else
  spill = 0u;
#endif
  payload = (spill != 0u) ? (uint16_t)BS_COOKIE_DAT16_PAYLOAD_BYTES
                          : (uint16_t)BS_COOKIE_DAT_PAYLOAD_BYTES;
  if (spill != 0u && max_len < (uint16_t)BS_COOKIE_DAT16_BYTES) {
    return 0u;
  }
#ifdef BREADSURF_HOST_TEST
  memcpy(out + BS_COOKIE_DAT_HDR_BYTES, (const uint8_t *)g_host_vault,
         BS_COOKIE_DAT_PAYLOAD_BYTES);
#else
  if (g_cookies_ovl_ready == 0u ||
      bs_asm_cookie_export(out + BS_COOKIE_DAT_HDR_BYTES) == 0u) {
    return 0u;
  }
#endif
#if BS_COOKIE_TIER
  if (spill != 0u) {
    bs_extmem_read(ck_spill_slot(), 0u,
                   out + BS_COOKIE_DAT_HDR_BYTES +
                       (uint16_t)((uint16_t)BS_COOKIE_MAX *
                                  BS_COOKIE_ENTRY_BYTES),
                   (uint16_t)BS_COOKIE_DAT16_PAYLOAD_BYTES -
                       (uint16_t)BS_COOKIE_DAT_PAYLOAD_BYTES);
  }
#endif
  memcpy(out, kCkMagic, 6u);
  out[6] = (uint8_t)(payload & 0xFFu);
  out[7] = (uint8_t)(payload >> 8);
  csum = bs_cfg_checksum16(out + BS_COOKIE_DAT_HDR_BYTES, payload);
  out[8] = (uint8_t)(csum & 0xFFu);
  out[9] = (uint8_t)(csum >> 8);
  return (uint16_t)(BS_COOKIE_DAT_HDR_BYTES + payload);
}

uint8_t bs_cookie_decode(const uint8_t *in, uint16_t len) {
  uint8_t i;
  uint8_t nslots;
  const uint8_t *p;
  uint16_t payload;
#ifndef BREADSURF_HOST_TEST
  if (g_cookies_ovl_ready == 0u) {
    return 0u;
  }
#endif
  if (in == NULL) {
    goto fail;
  }
  /* Payload length is whitelisted to exactly {512, 2048} (tier builds). */
  payload = (uint16_t)((uint16_t)in[6] | ((uint16_t)in[7] << 8));
  if (payload == (uint16_t)BS_COOKIE_DAT_PAYLOAD_BYTES) {
    nslots = (uint8_t)BS_COOKIE_MAX;
#if BS_COOKIE_TIER
  } else if (payload == (uint16_t)BS_COOKIE_DAT16_PAYLOAD_BYTES) {
    nslots = (uint8_t)BS_COOKIE_TOTAL_MAX;
#endif
  } else {
    goto fail;
  }
  if (len != (uint16_t)(BS_COOKIE_DAT_HDR_BYTES + payload) ||
      memcmp(in, kCkMagic, 6u) != 0 ||
      (uint16_t)((uint16_t)in[8] | ((uint16_t)in[9] << 8)) !=
          bs_cfg_checksum16(in + BS_COOKIE_DAT_HDR_BYTES, payload)) {
    goto fail;
  }
  p = in + BS_COOKIE_DAT_HDR_BYTES;
  for (i = 0u; i < nslots; ++i, p += BS_COOKIE_ENTRY_BYTES) {
    uint8_t fl = p[0];
    if ((fl & (uint8_t)(~BS_COOKIE_F_VALID_MASK)) != 0u) {
      goto fail;
    }
    if ((fl & BS_COOKIE_F_USED) == 0u) {
      continue;
    }
    if (!ck_entry_valid(p)) {
      goto fail;
    }
  }
  bs_cookie_init();
#if BS_COOKIE_TIER
  if (ck_tier() && nslots > BS_COOKIE_MAX) {
    /* Persist overflow slots through one bulk extmem write. */
    bs_extmem_write(ck_spill_slot(), 0u,
                    in + BS_COOKIE_DAT_HDR_BYTES +
                        (uint16_t)((uint16_t)BS_COOKIE_MAX *
                                   BS_COOKIE_ENTRY_BYTES),
                    (uint16_t)(payload -
                               (uint16_t)BS_COOKIE_DAT_PAYLOAD_BYTES));
  }
#endif
  p = in + BS_COOKIE_DAT_HDR_BYTES;
  for (i = 0u; i < BS_COOKIE_MAX; ++i, p += BS_COOKIE_ENTRY_BYTES) {
    uint8_t fl = p[0];
    if ((fl & BS_COOKIE_F_USED) != 0u) {
#if BS_COOKIE_TIER
      (void)bs_cookie_ram_set((const char *)(p + 1), (const char *)(p + 40),
                              (const char *)(p + 64),
                              (uint8_t)(fl & (BS_COOKIE_F_STORAGE |
                                              BS_COOKIE_F_SECURE)));
#else
      (void)bs_cookie_set((const char *)(p + 1), (const char *)(p + 40),
                          (const char *)(p + 64),
                          (uint8_t)(fl & (BS_COOKIE_F_STORAGE |
                                          BS_COOKIE_F_SECURE)));
#endif
    }
  }
  return 1u;
fail:
  bs_cookie_init();
  return 0u;
}

#ifndef BREADSURF_HOST_TEST
uint8_t bs_cookie_save_disk(uint8_t dev, const uint8_t *buf, uint16_t len) {
  return (dev >= 8u && buf != NULL && len > 0u)
             ? bs_asm_kernal_save_file(BS_COOKIE_DAT_FILENAME,
                                       (uint8_t)BS_COOKIE_DAT_NAME_LEN, dev,
                                       buf, len)
             : 0u;
}

uint16_t bs_cookie_load_disk(uint8_t dev, uint8_t *buf, uint16_t max_len) {
#if BS_COOKIE_TIER
  return (dev >= 8u && buf != NULL && max_len >= BS_COOKIE_DAT16_BYTES)
             ? bs_asm_kernal_load_file(BS_COOKIE_DAT_FILENAME,
                                       (uint8_t)BS_COOKIE_DAT_NAME_LEN, dev, buf,
                                       (uint16_t)BS_COOKIE_DAT16_BYTES)
             : 0u;
#else
  return (dev >= 8u && buf != NULL && max_len >= BS_COOKIE_DAT_BYTES)
             ? bs_asm_kernal_load_file(BS_COOKIE_DAT_FILENAME,
                                       (uint8_t)BS_COOKIE_DAT_NAME_LEN, dev, buf,
                                       (uint16_t)BS_COOKIE_DAT_BYTES)
             : 0u;
#endif
}
#endif
