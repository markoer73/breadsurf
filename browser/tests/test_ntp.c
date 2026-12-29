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

#include "breadsurf/bs_cfg.h"
#include "breadsurf/bs_setup.h"
#include "breadsurf/dhcp_client.h"
#include "breadsurf/ntp_client.h"

#include <stdio.h>
#include <string.h>

static int g_ntp_fail = 0;

#define EXPECT_TRUE(cond)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "  [FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
      ++g_ntp_fail;                                                           \
    }                                                                         \
  } while (0)

static void put_be32_t(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

/* Build a valid SNTPv4 server reply echoing nonce with unix_epoch. */
static void make_sntp_reply(uint8_t pkt[48], const uint8_t nonce[8],
                            uint32_t unix_epoch) {
  memset(pkt, 0, 48u);
  pkt[0] = 0x24u; /* LI=0, VN=4, Mode=4 (Server) */
  pkt[1] = 2u;    /* Stratum 2 */
  memcpy(pkt + 24u, nonce, 8u);
  put_be32_t(pkt + 40u, unix_epoch + BS_NTP_UNIX_EPOCH_DIFF);
}

static void test_sntp_abuse_and_roundtrip(void) {
  const uint8_t nonce[8] = {0xDEu, 0xADu, 0xBEu, 0xEFu, 0x12u, 0x34u, 0x56u, 0x78u};
  uint8_t req[48];
  uint8_t rep[48];
  uint32_t epoch = 0u;
  const uint32_t kDec28_2026 = 1798449000UL; /* 2026-12-28 09:10:00 UTC */

  /* Request format */
  EXPECT_TRUE(bs_ntp_build_request(req, nonce) == 48u);
  EXPECT_TRUE(req[0] == 0x23u); /* LI=0, VN=4, Mode=3 (Client) */
  EXPECT_TRUE(memcmp(req + 40u, nonce, 8u) == 0);

  /* Valid reply */
  make_sntp_reply(rep, nonce, kDec28_2026);
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 1u);
  EXPECT_TRUE(epoch == kDec28_2026);

  /* ABUSE 1: Truncated packet (< 48 B) */
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 47u, nonce, &epoch) == 0u);

  /* ABUSE 2: Spoofed Originate Timestamp (nonce mismatch) */
  make_sntp_reply(rep, nonce, kDec28_2026);
  rep[31] ^= 0x01u;
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);

  /* ABUSE 3: Kiss-o'-Death (stratum == 0) and stratum > 15 */
  make_sntp_reply(rep, nonce, kDec28_2026);
  rep[1] = 0u;
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);
  rep[1] = 16u;
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);

  /* ABUSE 4: Unsynchronized clock (LI == 3) and wrong mode (Mode != 4) */
  make_sntp_reply(rep, nonce, kDec28_2026);
  rep[0] = 0xE4u; /* LI=3 */
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);
  rep[0] = 0x23u; /* Mode=3 client echo */
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);
  rep[0] = 0x14u; /* VN=2 */
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);

  /* ABUSE 5: Pre-1970 or pre-2020 rollback attack (year 2000 = 946684800) */
  make_sntp_reply(rep, nonce, 0u);
  put_be32_t(rep + 40u, 1000u);
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);
  make_sntp_reply(rep, nonce, 946684800UL);
  EXPECT_TRUE(bs_ntp_parse_reply(rep, 48u, nonce, &epoch) == 0u);
}

static void test_tod_bcd_conversion(void) {
  uint8_t hr = 0u, mn = 0u, sc = 0u;
  /* 00:05:09 UTC -> 12:05:09 AM (hr=0x12, PM bit clear) */
  bs_ntp_epoch_to_tod_bcd(1798416309UL, &hr, &mn, &sc);
  EXPECT_TRUE(hr == 0x12u && mn == 0x05u && sc == 0x09u);
  /* 12:30:45 UTC -> 12:30:45 PM (hr=0x92) */
  bs_ntp_epoch_to_tod_bcd(1798461045UL, &hr, &mn, &sc);
  EXPECT_TRUE(hr == 0x92u && mn == 0x30u && sc == 0x45u);
  /* 15:42:59 UTC -> 03:42:59 PM (hr=0x83) */
  bs_ntp_epoch_to_tod_bcd(1798472579UL, &hr, &mn, &sc);
  EXPECT_TRUE(hr == 0x83u && mn == 0x42u && sc == 0x59u);
}

static void test_http_date_and_cookie_expiry(void) {
  uint32_t ep = 0u;
  bs_ntp_cookie_exp_t table[BS_NTP_EXPIRY_SLOTS];
  bs_ntp_stage_t st;
  const uint32_t kNow = 1798449000UL; /* 2026-12-28 09:10:00 UTC */

  /* RFC 1123 & Netscape dash formats */
  {
    const char *d1 = "Mon, 28 Dec 2026 09:10:00 GMT";
    const char *d2 = "Wed, 21-Oct-2026 07:28:00 GMT";
    EXPECT_TRUE(bs_ntp_parse_http_date(d1, (uint8_t)strlen(d1), &ep) == 1u);
    EXPECT_TRUE(ep == kNow);
    EXPECT_TRUE(bs_ntp_parse_http_date(d2, (uint8_t)strlen(d2), &ep) == 1u);
    EXPECT_TRUE(ep == 1792567680UL);
  }
  /* Malformed dates rejected fail-closed */
  {
    const char *bad1 = "Mon, 32 Dec 2026 09:10:00 GMT";
    const char *bad2 = "Mon, 28 Foo 2026 09:10:00 GMT";
    const char *bad3 = "Mon, 28 Dec 2026 25:10:00 GMT";
    EXPECT_TRUE(bs_ntp_parse_http_date(bad1, (uint8_t)strlen(bad1), &ep) == 0u);
    EXPECT_TRUE(bs_ntp_parse_http_date(bad2, (uint8_t)strlen(bad2), &ep) == 0u);
    EXPECT_TRUE(bs_ntp_parse_http_date(bad3, (uint8_t)strlen(bad3), &ep) == 0u);
  }

  /* Cookie expiry table via bs_ntp_cookie_eval_table */
  memset(&st, 0, sizeof(st));
  st.op = BS_NTP_OP_RESET;
  bs_ntp_cookie_eval_table(table, &st);

  /* Past Expires= -> immediately expired */
  memset(&st, 0, sizeof(st));
  st.op = BS_NTP_OP_INGEST;
  st.now_epoch = kNow;
  st.host = "c64ermu.com";
  st.hdr_or_key = "old=1; Expires=Wed, 21 Oct 2026 07:28:00 GMT";
  bs_ntp_cookie_eval_table(table, &st);
  EXPECT_TRUE(st.has_expiry == 1u && st.expired == 1u);

  /* Future Expires= -> accepted, then expires after clock advances */
  memset(&st, 0, sizeof(st));
  st.op = BS_NTP_OP_INGEST;
  st.now_epoch = kNow;
  st.host = "c64ermu.com";
  st.hdr_or_key = "fut=ok; Expires=Tue, 29 Dec 2026 09:10:00 GMT";
  bs_ntp_cookie_eval_table(table, &st);
  EXPECT_TRUE(st.has_expiry == 1u && st.expired == 0u);
  EXPECT_TRUE(st.exp_epoch == kNow + 86400UL);

  memset(&st, 0, sizeof(st));
  st.op = BS_NTP_OP_CHECK;
  st.now_epoch = kNow + 100UL;
  st.host = "C64ERMU.COM";
  st.hdr_or_key = "fut";
  bs_ntp_cookie_eval_table(table, &st);
  EXPECT_TRUE(st.expired == 0u);

  memset(&st, 0, sizeof(st));
  st.op = BS_NTP_OP_CHECK;
  st.now_epoch = kNow + 86400UL;
  st.host = "c64ermu.com";
  st.hdr_or_key = "fut";
  bs_ntp_cookie_eval_table(table, &st);
  EXPECT_TRUE(st.expired == 1u);

  /* Max-Age takes precedence over Expires per RFC 6265 */
  memset(&st, 0, sizeof(st));
  st.op = BS_NTP_OP_INGEST;
  st.now_epoch = kNow;
  st.host = "c64ermu.com";
  st.hdr_or_key = "short=1; Max-Age=60; Expires=Tue, 29 Dec 2026 09:10:00 GMT";
  bs_ntp_cookie_eval_table(table, &st);
  EXPECT_TRUE(st.has_expiry == 1u && st.expired == 0u);
  EXPECT_TRUE(st.exp_epoch == kNow + 60UL);

  /* BS_NTP_OP_FILTER removes expired keys in-place while keeping live/session keys */
  {
    char hdr[64] = "sess=ok; short=1; keep=yes";
    memset(&st, 0, sizeof(st));
    st.op = BS_NTP_OP_FILTER;
    st.now_epoch = kNow + 60UL;
    st.host = "c64ermu.com";
    st.hdr_or_key = hdr;
    bs_ntp_cookie_eval_table(table, &st);
    EXPECT_TRUE(st.expired == 1u);
    EXPECT_TRUE(strcmp(hdr, "sess=ok; keep=yes") == 0);
    EXPECT_TRUE(st.reserved == (uint8_t)strlen("sess=ok; keep=yes"));
  }
}

static void test_dhcp_option42_and_setup_defaults(void) {
  const uint8_t mac[6] = {0x02u, 0x64u, 0x42u, 0x53u, 0x00u, 0x01u};
  uint8_t pkt[300];
  bs_dhcp_reply_t rep;
  uint16_t p;

  /* Build DHCPACK containing Option 42 (NTP server 162.159.200.1) */
  memset(pkt, 0, sizeof(pkt));
  pkt[0] = 2u; pkt[1] = 1u; pkt[2] = 6u;
  put_be32_t(pkt + 4u, 0x11223344UL);
  pkt[16] = 10u; pkt[17] = 0u; pkt[18] = 2u; pkt[19] = 15u;
  memcpy(pkt + 28u, mac, 6u);
  pkt[236] = 0x63u; pkt[237] = 0x82u; pkt[238] = 0x53u; pkt[239] = 0x63u;
  p = 240u;
  pkt[p++] = 53u; pkt[p++] = 1u; pkt[p++] = BS_DHCP_MSG_ACK;
  pkt[p++] = 42u; pkt[p++] = 4u;
  pkt[p++] = 162u; pkt[p++] = 159u; pkt[p++] = 200u; pkt[p++] = 1u;
  pkt[p++] = 255u;

  EXPECT_TRUE(bs_dhcp_parse_reply(pkt, p, 0x11223344UL, mac, &rep) == 1u);
  EXPECT_TRUE(rep.ntp[0] == 162u && rep.ntp[1] == 159u &&
              rep.ntp[2] == 200u && rep.ntp[3] == 1u);

  /* ABUSE: Reject loopback / multicast Option 42 NTP IP */
  pkt[245] = 127u; pkt[246] = 0u; pkt[247] = 0u; pkt[248] = 1u;
  EXPECT_TRUE(bs_dhcp_parse_reply(pkt, p, 0x11223344UL, mac, &rep) == 1u);
  EXPECT_TRUE(rep.ntp[0] == 0u);
  pkt[245] = 224u; pkt[246] = 0u; pkt[247] = 0u; pkt[248] = 1u;
  EXPECT_TRUE(bs_dhcp_parse_reply(pkt, p, 0x11223344UL, mac, &rep) == 1u);
  EXPECT_TRUE(rep.ntp[0] == 0u);

  /* Hardware default matrix for NTP.OVL opt-in/out */
  {
    bs_hw_profile_t hw;
    bs_cfg_t cfg;
    bs_budget_report_t bud;

    /* Stock C64 64K -> NTP.OVL OFF by default */
    memset(&hw, 0, sizeof(hw));
    bs_cfg_defaults(&cfg);
    bs_setup_recommend_cfg(&hw, &cfg);
    EXPECT_TRUE(cfg.ntp_enabled == 0u);
    bs_setup_eval_budget(&hw, &cfg, &bud);
    EXPECT_TRUE(bud.fits == 1u);

    /* C64 + 128 KB REU -> NTP.OVL OFF by default */
    hw.extmem_type = BS_EXTMEM_REU;
    hw.extmem_kb = 128u;
    bs_setup_recommend_cfg(&hw, &cfg);
    EXPECT_TRUE(cfg.ntp_enabled == 0u);

    /* C64 + 2 MB REU (80-col recommended) -> NTP.OVL OFF on 80-col (saturated map) */
    hw.extmem_kb = 2048u;
    bs_setup_recommend_cfg(&hw, &cfg);
    EXPECT_TRUE(cfg.cols == BS_COLS_80);
    EXPECT_TRUE(cfg.ntp_enabled == 0u);

    /* C128 Stock (no REU) -> NTP.OVL OFF by default */
    memset(&hw, 0, sizeof(hw));
    hw.vdc_available = 1u;
    hw.vdc_vram_kb = BS_VDC_VRAM_64K;
    bs_setup_recommend_cfg(&hw, &cfg);
    EXPECT_TRUE(cfg.cols == BS_COLS_VDC);
    EXPECT_TRUE(cfg.ntp_enabled == 0u);

    /* C128 + 2 MB REU -> NTP.OVL ON by default */
    hw.extmem_type = BS_EXTMEM_REU;
    hw.extmem_kb = 2048u;
    bs_setup_recommend_cfg(&hw, &cfg);
    EXPECT_TRUE(cfg.cols == BS_COLS_VDC);
    EXPECT_TRUE(cfg.ntp_enabled == 1u);
    bs_setup_eval_budget(&hw, &cfg, &bud);
    EXPECT_TRUE(bud.fits == 1u);
  }
}

int run_ntp_tests(void) {
  g_ntp_fail = 0;
  test_sntp_abuse_and_roundtrip();
  test_tod_bcd_conversion();
  test_http_date_and_cookie_expiry();
  test_dhcp_option42_and_setup_defaults();
  if (g_ntp_fail == 0) {
    printf("  [OK] test_ntp\n");
  }
  return g_ntp_fail;
}
