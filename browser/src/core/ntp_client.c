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

#include "breadsurf/ntp_client.h"

#include <stddef.h>
#include <string.h>

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_NTP_NOINLINE __attribute__((noinline))
#else
#define BS_NTP_NOINLINE
#endif

static uint32_t ntp_get_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static BS_NTP_NOINLINE uint8_t sub_div16(uint16_t *rem, uint16_t d) {
  uint8_t q = 0u;
  uint16_t v = *rem;
  while (v >= d) {
    v = (uint16_t)(v - d);
    ++q;
#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
    __asm__ volatile("" : "+r"(v));
#endif
  }
  *rem = v;
  return q;
}

static BS_NTP_NOINLINE uint8_t ntp_to_bcd(uint8_t v) {
  uint16_t r = v;
  uint8_t tens = sub_div16(&r, 10u);
  return (uint8_t)((tens << 4) | (uint8_t)r);
}

static char ntp_low(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

uint8_t bs_ntp_build_request(uint8_t out[BS_NTP_PKT_BYTES],
                             const uint8_t nonce[8]) {
  if (out == NULL || nonce == NULL) {
    return 0u;
  }
  memset(out, 0, BS_NTP_PKT_BYTES);
  out[0] = 0x23u; /* LI=0 (no warning), VN=4, Mode=3 (Client) */
  memcpy(out + 40u, nonce, 8u);
  return BS_NTP_PKT_BYTES;
}

BS_NTP_NOINLINE uint8_t bs_ntp_parse_reply(const uint8_t *pkt, uint16_t len,
                           const uint8_t expect_nonce[8],
                           uint32_t *out_unix_epoch) {
  uint8_t li;
  uint8_t vn;
  uint8_t mode;
  uint8_t stratum;
  uint32_t tx_sec;
  uint32_t unix_sec;

  if (pkt == NULL || expect_nonce == NULL || out_unix_epoch == NULL ||
      len < BS_NTP_PKT_BYTES) {
    return 0u;
  }
  li = (uint8_t)(pkt[0] >> 6);
  vn = (uint8_t)((pkt[0] >> 3) & 0x07u);
  mode = (uint8_t)(pkt[0] & 0x07u);
  stratum = pkt[1];

  /* Reject unsync (LI==3), non-SNTPv3/v4, non-Server mode, Kiss-o'-Death (0), >15. */
  if (li == 3u || (vn != 3u && vn != 4u) || mode != 4u ||
      stratum == 0u || stratum > 15u) {
    return 0u;
  }
  /* Anti-spoofing: server must echo our 8-byte Transmit Timestamp in Originate (24..31). */
  if (memcmp(pkt + 24u, expect_nonce, 8u) != 0) {
    return 0u;
  }
  tx_sec = ntp_get_be32(pkt + 40u);
  if (tx_sec < BS_NTP_UNIX_EPOCH_DIFF) {
    return 0u;
  }
  unix_sec = tx_sec - BS_NTP_UNIX_EPOCH_DIFF;
  if (unix_sec < BS_NTP_MIN_VALID_EPOCH) {
    return 0u; /* Anti-rollback guard (blocks pre-2020 spoofed epochs). */
  }
  *out_unix_epoch = unix_sec;
  return 1u;
}

BS_NTP_NOINLINE void bs_ntp_epoch_to_tod_bcd(uint32_t unix_epoch, uint8_t *out_hr_bcd,
                             uint8_t *out_min_bcd, uint8_t *out_sec_bcd) {
  uint32_t sod = unix_epoch;
  uint32_t step = 86400UL << 15; /* 2,831,155,200; 16 steps cover all uint32_t */
  uint16_t rem;
  uint8_t k, hr12 = 0u, mn = 0u, pm = 0u;

  for (k = 0u; k < 16u; ++k) {
    if (sod >= step) {
      sod -= step;
    }
    step >>= 1;
  }
  if (sod >= 43200UL) {
    sod -= 43200UL;
    pm = 0x80u;
  }
  rem = (uint16_t)sod;
  hr12 = sub_div16(&rem, 3600u);
  if (hr12 == 0u) {
    hr12 = 12u;
  }
  mn = sub_div16(&rem, 60u);
  if (out_hr_bcd != NULL) {
    *out_hr_bcd = (uint8_t)(pm | ntp_to_bcd(hr12));
  }
  if (out_min_bcd != NULL) {
    *out_min_bcd = ntp_to_bcd(mn);
  }
  if (out_sec_bcd != NULL) {
    *out_sec_bcd = ntp_to_bcd((uint8_t)rem);
  }
}

#ifndef BREADSURF_HOST_TEST
BS_NTP_NOINLINE void bs_ntp_write_cia_tod(uint32_t unix_epoch) {
  uint8_t hr, mn, sc;
  volatile uint8_t *cia = (volatile uint8_t *)0xDC00u;
  uint8_t i;
  if (unix_epoch < BS_NTP_MIN_VALID_EPOCH) {
    return;
  }
  bs_ntp_epoch_to_tod_bcd(unix_epoch, &hr, &mn, &sc);
  for (i = 0u; i < 2u; ++i, cia += 0x100u) {
    cia[0x0Fu] &= (uint8_t)~0x80u;
    cia[0x0Bu] = hr;
    cia[0x0Au] = mn;
    cia[0x09u] = sc;
    cia[0x08u] = 0x00u;
  }
}
#endif

static uint8_t parse_dec_n(const char *s, uint8_t n, uint16_t *out) {
  uint16_t v = 0u;
  uint8_t i;
  for (i = 0u; i < n; ++i) {
    uint8_t c = (uint8_t)s[i];
    if (c < '0' || c > '9') {
      return 0u;
    }
    v = (uint16_t)(v * 10u + (uint16_t)(c - '0'));
  }
  *out = v;
  return 1u;
}

static uint8_t parse_month3(const char *s) {
  static const char kMon[37] =
      "janfebmaraprmayjunjulaugsepoctnovdec";
  uint8_t m;
  char a = ntp_low(s[0]);
  char b = ntp_low(s[1]);
  char c = ntp_low(s[2]);
  for (m = 0u; m < 12u; ++m) {
    uint8_t o = (uint8_t)(m * 3u);
    if (kMon[o] == a && kMon[o + 1u] == b && kMon[o + 2u] == c) {
      return (uint8_t)(m + 1u);
    }
  }
  return 0u;
}

static uint32_t ymd_to_epoch_utc(uint16_t year, uint8_t month, uint8_t day,
                                 uint8_t hour, uint8_t min, uint8_t sec) {
  static const uint8_t kDim[12] = {31u, 28u, 31u, 30u, 31u, 30u,
                                   31u, 31u, 30u, 31u, 30u, 31u};
  uint16_t y;
  uint8_t m;
  uint8_t dim;
  uint32_t days = 0u;
  if (year < 1970u || year > 2099u || month < 1u || month > 12u ||
      hour > 23u || min > 59u || sec > 59u) {
    return 0u;
  }
  dim = kDim[month - 1u];
  if (month == 2u && (year & 3u) == 0u) {
    ++dim;
  }
  if (day < 1u || day > dim) {
    return 0u;
  }
  for (y = 1970u; y < year; ++y) {
    days += ((y & 3u) == 0u) ? 366u : 365u;
  }
  for (m = 1u; m < month; ++m) {
    days += kDim[m - 1u];
    if (m == 2u && (year & 3u) == 0u) {
      ++days;
    }
  }
  days += (uint32_t)(day - 1u);
  {
    uint32_t t = ((days << 4) + (days << 3)) + (uint32_t)hour; /* * 24 + hr */
    t = ((t << 6) - (t << 2)) + (uint32_t)min;                 /* * 60 + mn */
    t = ((t << 6) - (t << 2)) + (uint32_t)sec;                 /* * 60 + sc */
    return t;
  }
}

uint8_t bs_ntp_parse_http_date(const char *s, uint8_t len, uint32_t *out_epoch) {
  uint8_t i = 0u;
  uint16_t day, year, hr, mn, sc;
  uint8_t mon;
  uint32_t ep;

  if (s == NULL || out_epoch == NULL || len < 20u) {
    return 0u;
  }
  /* Skip optional weekday prefix ("Wed, "). */
  while (i < len && (s[i] == ' ' || s[i] == '\t')) {
    ++i;
  }
  if ((uint8_t)(len - i) > 5u && s[i + 3u] == ',') {
    i = (uint8_t)(i + 4u);
    while (i < len && (s[i] == ' ' || s[i] == '\t')) {
      ++i;
    }
  }
  /* Expect "DD Mon YYYY HH:MM:SS" or "DD-Mon-YYYY HH:MM:SS" (20 chars). */
  if ((uint8_t)(len - i) < 20u) {
    return 0u;
  }
  if (!parse_dec_n(s + i, 2u, &day)) {
    return 0u;
  }
  if (s[i + 2u] != ' ' && s[i + 2u] != '-') {
    return 0u;
  }
  mon = parse_month3(s + i + 3u);
  if (mon == 0u || (s[i + 6u] != ' ' && s[i + 6u] != '-')) {
    return 0u;
  }
  if (!parse_dec_n(s + i + 7u, 4u, &year) || s[i + 11u] != ' ') {
    return 0u;
  }
  if (!parse_dec_n(s + i + 12u, 2u, &hr) || s[i + 14u] != ':' ||
      !parse_dec_n(s + i + 15u, 2u, &mn) || s[i + 17u] != ':' ||
      !parse_dec_n(s + i + 18u, 2u, &sc)) {
    return 0u;
  }
  ep = ymd_to_epoch_utc(year, mon, (uint8_t)day, (uint8_t)hr, (uint8_t)mn,
                        (uint8_t)sc);
  if (ep == 0u) {
    return 0u;
  }
  *out_epoch = ep;
  return 1u;
}

static uint16_t hash_str16(const char *s, uint8_t len, uint8_t ci) {
  uint16_t h = 0x5381u;
  uint8_t i;
  for (i = 0u; i < len; ++i) {
    uint8_t c = (uint8_t)(ci ? ntp_low(s[i]) : s[i]);
    h = (uint16_t)((h << 5) + h + c);
  }
  return h;
}

static uint8_t ci_prefix(const char *s, const char *lit, uint8_t n) {
  uint8_t i;
  for (i = 0u; i < n; ++i) {
    if (ntp_low(s[i]) != lit[i]) {
      return 0u;
    }
  }
  return 1u;
}

static uint8_t find_exp_slot(const bs_ntp_cookie_exp_t table[BS_NTP_EXPIRY_SLOTS],
                             uint16_t hh, uint16_t kh) {
  uint8_t i;
  for (i = 0u; i < BS_NTP_EXPIRY_SLOTS; ++i) {
    if (table[i].used && table[i].host_hash == hh && table[i].key_hash == kh) {
      return i;
    }
  }
  return 0xFFu;
}

void bs_ntp_cookie_eval_table(bs_ntp_cookie_exp_t table[BS_NTP_EXPIRY_SLOTS],
                              bs_ntp_stage_t *st) {
  uint16_t hh;
  uint16_t kh;
  uint8_t idx;

  if (table == NULL || st == NULL) {
    return;
  }
  st->expired = 0u;
  st->has_expiry = 0u;
  st->exp_epoch = 0u;

  if (st->op == BS_NTP_OP_RESET) {
    memset(table, 0, sizeof(bs_ntp_cookie_exp_t) * BS_NTP_EXPIRY_SLOTS);
    return;
  }
  if (st->host == NULL || st->hdr_or_key == NULL || st->now_epoch == 0u) {
    return;
  }
  hh = hash_str16(st->host, (uint8_t)strlen(st->host), 1u);

  if (st->op == BS_NTP_OP_CHECK) {
    kh = hash_str16(st->hdr_or_key, (uint8_t)strlen(st->hdr_or_key), 0u);
    idx = find_exp_slot(table, hh, kh);
    if (idx != 0xFFu && table[idx].exp_epoch > 0u) {
      st->has_expiry = 1u;
      st->exp_epoch = table[idx].exp_epoch;
      if (st->now_epoch >= table[idx].exp_epoch) {
        st->expired = 1u;
        table[idx].used = 0u;
      }
    }
    return;
  }

  if (st->op == BS_NTP_OP_FILTER) {
    /* In-place filter of "k1=v1; k2=v2" removing keys expired at now_epoch. */
    char *buf = (char *)st->hdr_or_key;
    uint8_t r = 0u, w = 0u;
    while (buf[r] != '\0') {
      uint8_t s0, eq, e0, klen, seg_len;
      while (buf[r] == ' ' || buf[r] == ';') {
        ++r;
      }
      if (buf[r] == '\0') {
        break;
      }
      s0 = r;
      eq = r;
      while (buf[eq] != '\0' && buf[eq] != '=' && buf[eq] != ';') {
        ++eq;
      }
      e0 = eq;
      while (buf[e0] != '\0' && buf[e0] != ';') {
        ++e0;
      }
      klen = (uint8_t)(eq - s0);
      seg_len = (uint8_t)(e0 - s0);
      kh = hash_str16(buf + s0, klen, 0u);
      idx = find_exp_slot(table, hh, kh);
      if (idx != 0xFFu && table[idx].exp_epoch > 0u &&
          st->now_epoch >= table[idx].exp_epoch) {
        table[idx].used = 0u;
        st->expired = 1u;
      } else {
        uint8_t j;
        if (w > 0u) {
          buf[w++] = ';';
          buf[w++] = ' ';
        }
        for (j = 0u; j < seg_len; ++j) {
          buf[w++] = buf[s0 + j];
        }
      }
      r = e0;
    }
    buf[w] = '\0';
    st->reserved = w;
    return;
  }

  if (st->op == BS_NTP_OP_INGEST) {
    const char *s = st->hdr_or_key;
    uint8_t i = 0u, k0, k1;
    uint8_t has_ma = 0u, has_exp = 0u;
    uint32_t ma_epoch = 0u, exp_epoch = 0u;
    uint8_t ma_expired = 0u;

    while (s[i] == ' ' || s[i] == '\t') {
      ++i;
    }
    k0 = i;
    while (s[i] != '\0' && s[i] != '=' && s[i] != ';') {
      ++i;
    }
    if (s[i] != '=' || i == k0) {
      return;
    }
    k1 = i;
    while (k1 > k0 && (s[k1 - 1u] == ' ' || s[k1 - 1u] == '\t')) {
      --k1;
    }
    kh = hash_str16(s + k0, (uint8_t)(k1 - k0), 0u);

    /* Advance past value to first ';' attribute. */
    while (s[i] != '\0' && s[i] != ';') {
      ++i;
    }
    while (s[i] == ';') {
      uint8_t a0, a1, alen;
      ++i;
      while (s[i] == ' ' || s[i] == '\t') {
        ++i;
      }
      a0 = i;
      while (s[i] != '\0' && s[i] != ';') {
        ++i;
      }
      a1 = i;
      while (a1 > a0 && (s[a1 - 1u] == ' ' || s[a1 - 1u] == '\t')) {
        --a1;
      }
      alen = (uint8_t)(a1 - a0);
      if (alen > 8u && ci_prefix(s + a0, "max-age=", 8u)) {
        uint8_t m = (uint8_t)(a0 + 8u);
        uint32_t secs = 0u;
        uint8_t ok = 1u;
        while (m < a1 && (s[m] == ' ' || s[m] == '\t')) {
          ++m;
        }
        if (m < a1 && s[m] == '-') {
          has_ma = 1u;
          ma_expired = 1u;
        } else if (m < a1) {
          for (; m < a1; ++m) {
            if (s[m] < '0' || s[m] > '9') {
              ok = 0u;
              break;
            }
            if (secs > 200000000UL) {
              secs = 2000000000UL; /* Clamp overflow safely */
            } else {
              secs = secs * 10UL + (uint32_t)(s[m] - '0');
            }
          }
          if (ok) {
            has_ma = 1u;
            if (secs == 0u) {
              ma_expired = 1u;
            } else {
              ma_expired = 0u;
              ma_epoch = st->now_epoch + secs;
            }
          }
        }
      } else if (alen > 8u && ci_prefix(s + a0, "expires=", 8u)) {
        uint32_t parsed = 0u;
        if (bs_ntp_parse_http_date(s + a0 + 8u, (uint8_t)(alen - 8u), &parsed)) {
          has_exp = 1u;
          exp_epoch = parsed;
        }
      }
    }

    idx = find_exp_slot(table, hh, kh);
    if (has_ma) {
      st->has_expiry = 1u;
      if (ma_expired) {
        st->expired = 1u;
        st->exp_epoch = 1u; /* Tombstone suppresses any prior RAM/spill copy */
      } else {
        st->exp_epoch = ma_epoch;
      }
    } else if (has_exp) {
      st->has_expiry = 1u;
      st->exp_epoch = exp_epoch;
      if (st->now_epoch >= exp_epoch) {
        st->expired = 1u;
        st->exp_epoch = 1u;
      }
    } else {
      /* Session cookie: clear any prior persistent expiry entry. */
      if (idx != 0xFFu) {
        table[idx].used = 0u;
      }
      return;
    }

    if (idx == 0xFFu) {
      uint8_t j;
      idx = 0u;
      for (j = 0u; j < BS_NTP_EXPIRY_SLOTS; ++j) {
        if (!table[j].used) {
          idx = j;
          break;
        }
      }
    }
    table[idx].used = 1u;
    table[idx].host_hash = hh;
    table[idx].key_hash = kh;
    table[idx].exp_epoch = st->exp_epoch;
  }
}
