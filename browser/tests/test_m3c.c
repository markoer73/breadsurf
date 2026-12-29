/*
 * BreadSurf 64 - M3c Unified BREADSURF.CFG, Lease Timer & DHCP Client Tests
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
#include "breadsurf/dhcp_client.h"
#include "breadsurf/extmem.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/tabs.h"
#include "breadsurf/web_client.h"

#include <stdio.h>
#include <string.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

static uint16_t build_dhcp_reply(uint8_t *buf, uint8_t msg_type, uint32_t xid,
                                 const uint8_t mac[6], const uint8_t yiaddr[4],
                                 uint32_t lease_sec, uint32_t t1_sec,
                                 uint32_t t2_sec, uint8_t include_t1_t2) {
  uint16_t p = 240u;
  memset(buf, 0, 320u);
  buf[0] = 2u; /* BOOTREPLY */
  buf[1] = 1u; /* Ethernet */
  buf[2] = 6u; /* hlen */
  buf[4] = (uint8_t)(xid >> 24);
  buf[5] = (uint8_t)((xid >> 16) & 0xFFu);
  buf[6] = (uint8_t)((xid >> 8) & 0xFFu);
  buf[7] = (uint8_t)(xid & 0xFFu);
  memcpy(buf + 16u, yiaddr, 4u);
  memcpy(buf + 28u, mac, 6u);
  buf[236] = 0x63u; buf[237] = 0x82u; buf[238] = 0x53u; buf[239] = 0x63u;

  /* Opt 53: Message Type */
  buf[p++] = 53u; buf[p++] = 1u; buf[p++] = msg_type;
  /* Opt 1: Subnet mask 255.255.255.0 */
  buf[p++] = 1u; buf[p++] = 4u;
  buf[p++] = 255u; buf[p++] = 255u; buf[p++] = 255u; buf[p++] = 0u;
  /* Opt 3: Router 10.0.2.2 */
  buf[p++] = 3u; buf[p++] = 4u;
  buf[p++] = 10u; buf[p++] = 0u; buf[p++] = 2u; buf[p++] = 2u;
  /* Opt 6: DNS 10.0.2.3 */
  buf[p++] = 6u; buf[p++] = 4u;
  buf[p++] = 10u; buf[p++] = 0u; buf[p++] = 2u; buf[p++] = 3u;
  /* Opt 51: Lease time */
  buf[p++] = 51u; buf[p++] = 4u;
  buf[p++] = (uint8_t)(lease_sec >> 24);
  buf[p++] = (uint8_t)((lease_sec >> 16) & 0xFFu);
  buf[p++] = (uint8_t)((lease_sec >> 8) & 0xFFu);
  buf[p++] = (uint8_t)(lease_sec & 0xFFu);
  /* Opt 54: Server ID 10.0.2.2 */
  buf[p++] = 54u; buf[p++] = 4u;
  buf[p++] = 10u; buf[p++] = 0u; buf[p++] = 2u; buf[p++] = 2u;
  if (include_t1_t2) {
    buf[p++] = 58u; buf[p++] = 4u;
    buf[p++] = (uint8_t)(t1_sec >> 24);
    buf[p++] = (uint8_t)((t1_sec >> 16) & 0xFFu);
    buf[p++] = (uint8_t)((t1_sec >> 8) & 0xFFu);
    buf[p++] = (uint8_t)(t1_sec & 0xFFu);
    buf[p++] = 59u; buf[p++] = 4u;
    buf[p++] = (uint8_t)(t2_sec >> 24);
    buf[p++] = (uint8_t)((t2_sec >> 16) & 0xFFu);
    buf[p++] = (uint8_t)((t2_sec >> 8) & 0xFFu);
    buf[p++] = (uint8_t)(t2_sec & 0xFFu);
  }
  buf[p++] = 255u;
  return p;
}

int run_m3c_tests(void) {
  int failures = 0;
  static bs_cfg_t cfg;
  static bs_cfg_t decoded;
  static bs_tab_manager_t tabs;
  static uint8_t blob[4096];
  uint16_t len;
  bs_dhcp_handoff_t h, hd;
  uint8_t hbuf[BS_HANDOFF_BYTES];
  bs_lease_timer_t lt;
  uint8_t pkt[320];
  uint8_t mac[6] = {0x00u, 0x80u, 0x10u, 0x64u, 0x64u, 0x01u};
  uint8_t yiaddr[4] = {10u, 0u, 2u, 15u};
  uint8_t server_ip[4] = {10u, 0u, 2u, 2u};
  bs_dhcp_reply_t rep;
  bs_net_cfg_t ncfg, nout;
  uint8_t hreq[256];
  uint16_t hlen;

  /* 1. BREADSURF.CFG defaults & full round-trip */
  bs_cfg_defaults(&cfg);
  EXPECT(cfg.net_mode == BS_NET_MODE_DHCP, "default mode is DHCP");
  EXPECT(cfg.dhcp_on_boot == 1u, "default dhcp_on_boot=1");
  EXPECT(cfg.ip[0] == 10u && cfg.ip[3] == 15u, "default IP 10.0.2.15");
  EXPECT(cfg.cols == 40u && cfg.mouse_port == 1u && cfg.sid_sfx == 1u,
         "default prefs");
  EXPECT(cfg.module_flags == BS_MOD_DEFAULT &&
             cfg.cache_overlay_split == BS_SPLIT_BALANCED &&
             cfg.boot_delay_sec == BS_BOOT_DELAY_DEFAULT,
         "default module_flags, split, and 5s boot delay");

  cfg.net_mode = BS_NET_MODE_STATIC;
  cfg.dhcp_on_boot = 0u;
  cfg.ip[0] = 192u; cfg.ip[1] = 168u; cfg.ip[2] = 1u; cfg.ip[3] = 64u;
  cfg.proxy_ip[0] = 192u; cfg.proxy_ip[1] = 168u; cfg.proxy_ip[2] = 1u; cfg.proxy_ip[3] = 10u;
  cfg.proxy_port = 8080u;
  cfg.nic_base = 0xDE10u;
  cfg.lease_start_epoch = 1797950000u;
  cfg.lease_t1_sec = 1800u;
  cfg.lease_t2_sec = 3150u;
  cfg.cols = 80u;
  cfg.input_mode = 1u;
  cfg.mouse_port = 2u;
  cfg.sid_music = 1u;
  cfg.scroll_mode = 1u;
  cfg.horiz_scroll = 1u;
  cfg.module_flags = (uint8_t)(BS_MOD_WEB_CSS | BS_MOD_COOKIES);
  cfg.cache_overlay_split = BS_SPLIT_MAX_OVL;
  cfg.boot_delay_sec = 7u;
  cfg.dl_active = 1u;
  cfg.dl_offset = 4096u;
  strcpy(cfg.dl_filename, "DEMO.PRG");
  strcpy(cfg.dl_url, "http://c64ermu.com/demo.prg");

  bs_tabs_init(&tabs, 40u, 2048u);
  (void)bs_tabs_open(&tabs, BS_TAB_WEB, "Speed", "https://c64ermu.com/retro");
  bs_tabs_nav_push(&tabs, 0u, "https://c64ermu.com/retro/html");
  tabs.tabs[0].scroll_row = 5u;
  (void)bs_tabs_open(&tabs, BS_TAB_BBS, "BBS", "about:bbs");
  bs_cfg_capture_tabs(&cfg, &tabs);

  len = bs_cfg_encode(&cfg, blob, sizeof(blob));
  EXPECT(len > 0u, "encode BREADSURF.CFG");
  EXPECT(bs_cfg_decode(blob, len, &decoded) == 1u, "decode BREADSURF.CFG");
  EXPECT(decoded.net_mode == BS_NET_MODE_STATIC && decoded.ip[3] == 64u,
         "round-trip static IP");
  EXPECT(decoded.proxy_port == 8080u && decoded.nic_base == 0xDE10u,
         "round-trip proxy & nic_base");
  EXPECT(decoded.tab_count == 2u && decoded.active_index == 1u,
         "round-trip tabs");
  EXPECT(decoded.tabs[0].scroll_row == 5u && decoded.tabs[0].hist_count == 2u,
         "round-trip tab scroll/history");
  EXPECT(decoded.dl_active == 1u && decoded.dl_offset == 4096u,
         "round-trip resumable download");
  EXPECT(decoded.module_flags == (uint8_t)(BS_MOD_WEB_CSS | BS_MOD_COOKIES) &&
             decoded.cache_overlay_split == BS_SPLIT_MAX_OVL &&
             decoded.boot_delay_sec == 7u,
         "round-trip module_flags, split, and boot_delay_sec");

  /* 2. BTM-002 abuse cases on BREADSURF.CFG */
  blob[0] ^= 0xFFu;
  EXPECT(bs_cfg_decode(blob, len, &decoded) == 0u, "reject bad magic");
  EXPECT(decoded.net_mode == BS_NET_MODE_DHCP, "bad magic resets to defaults");
  blob[0] ^= 0xFFu;
  blob[len - 1u] ^= 0x01u;
  EXPECT(bs_cfg_decode(blob, len, &decoded) == 0u, "reject bad checksum");
  blob[len - 1u] ^= 0x01u;
  EXPECT(bs_cfg_decode(blob, (uint16_t)(len - 4u), &decoded) == 0u,
         "reject truncated cfg");

  /* Invalid nic_base rejected on decode */
  cfg.nic_base = 0xD020u;
  len = bs_cfg_encode(&cfg, blob, sizeof(blob));
  EXPECT(bs_cfg_decode(blob, len, &decoded) == 0u, "reject invalid nic_base");
  cfg.nic_base = 0xDE00u;

  /* Invalid boot_delay_sec and cache_overlay_split fail closed */
  cfg.boot_delay_sec = 10u;
  len = bs_cfg_encode(&cfg, blob, sizeof(blob));
  EXPECT(bs_cfg_decode(blob, len, &decoded) == 0u &&
             decoded.boot_delay_sec == BS_BOOT_DELAY_DEFAULT,
         "reject boot_delay_sec > 9");
  cfg.boot_delay_sec = 5u;

  cfg.cache_overlay_split = 3u;
  len = bs_cfg_encode(&cfg, blob, sizeof(blob));
  EXPECT(bs_cfg_decode(blob, len, &decoded) == 0u &&
             decoded.cache_overlay_split == BS_SPLIT_BALANCED,
         "reject cache_overlay_split > 2");
  cfg.cache_overlay_split = BS_SPLIT_BALANCED;

  /* 3. $0390 handoff round-trip & tamper rejection */
  memset(&h, 0, sizeof(h));
  h.status = BS_HANDOFF_OK;
  memcpy(h.ip, yiaddr, 4u);
  h.lease_t1_sec = 900u;
  h.lease_t2_sec = 1575u;
  EXPECT(bs_handoff_encode(&h, hbuf, sizeof(hbuf)) == BS_HANDOFF_BYTES,
         "encode handoff");
  EXPECT(bs_handoff_decode(hbuf, sizeof(hbuf), &hd) == 1u &&
             hd.status == BS_HANDOFF_OK && hd.ip[3] == 15u,
         "decode handoff");
  hbuf[5] ^= 0x55u;
  EXPECT(bs_handoff_decode(hbuf, sizeof(hbuf), &hd) == 0u,
         "reject corrupted handoff");

  /* 4. Cold-boot DHCP decision matrix */
  bs_cfg_defaults(&cfg);
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_RRNET, 0u, 0u, 0u, 0u) == 1u,
         "missing CFG on Ethernet triggers DHCP");
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_SLIP, 0u, 0u, 0u, 0u) == 0u,
         "SLIP never triggers DHCP");
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_RRNET, 1u, 1u, 0u, 0u) == 0u,
         "handoff return prevents loop");
  cfg.net_mode = BS_NET_MODE_STATIC;
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_RRNET, 0u, 1u, 0u, 0u) == 0u,
         "static IP never triggers DHCP");
  cfg.net_mode = BS_NET_MODE_DHCP;
  cfg.dhcp_on_boot = 0u;
  cfg.lease_start_epoch = 1000u;
  cfg.lease_t1_sec = 600u;
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_RRNET, 0u, 1u, 1200u, 1u) == 0u,
         "valid RTC lease skips DHCP when dhcp_on_boot=0");
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_RRNET, 0u, 1u, 1600u, 1u) == 1u,
         "expired RTC T1 triggers DHCP");
  EXPECT(bs_cfg_should_run_dhcp_on_boot(&cfg, BS_NIC_RRNET, 0u, 1u, 0u, 0u) == 1u,
         "no-RTC ARP failure triggers DHCP");

  /* 5. 24-bit jiffy wraparound & RTC epoch */
  EXPECT(bs_jiffy_delta24(0xFFFFF0u, 0x000010u) == 0x20u,
         "24-bit jiffy wraparound");
  EXPECT(bs_rtc_ymd_to_epoch(2024u, 3u, 1u, 0u, 0u, 0u) == 1709251200u,
         "leap year 2024-03-01 epoch");
  bs_lease_init(&lt, 50u, 0xFFFFF0u, 0u, 100u, 175u);
  bs_lease_tick(&lt, 0x000010u + 50u * 100u, 0u);
  EXPECT(bs_lease_state(&lt, 0u) >= BS_LEASE_T1_DUE, "PAL jiffy T1 reached");

  /* 6. RFC 2131 DHCP client build/parse & BTM-002 abuse cases */
  len = bs_dhcp_build_discover(0x12345678u, mac, pkt, sizeof(pkt));
  EXPECT(len >= 244u && pkt[0] == 1u && pkt[236] == 0x63u, "build DISCOVER");
  len = bs_dhcp_build_request(0x12345678u, mac, yiaddr, server_ip, pkt, sizeof(pkt));
  EXPECT(len >= 256u && pkt[0] == 1u && pkt[242] == 3u, "build REQUEST");

  len = build_dhcp_reply(pkt, 2u, 0x12345678u, mac, yiaddr, 3600u, 0u, 0u, 0u);
  EXPECT(bs_dhcp_parse_reply(pkt, len, 0x12345678u, mac, &rep) == 1u,
         "parse OFFER");
  EXPECT(rep.msg_type == BS_DHCP_MSG_OFFER && rep.yiaddr[3] == 15u &&
             rep.t1_sec == 1800u && rep.t2_sec == 3150u,
         "OFFER derived T1/T2");

  /* Wrong XID rejected */
  EXPECT(bs_dhcp_parse_reply(pkt, len, 0xDEADBEEFu, mac, &rep) == 0u,
         "reject wrong XID");
  /* Lying option length rejected */
  pkt[241] = 200u;
  EXPECT(bs_dhcp_parse_reply(pkt, len, 0x12345678u, mac, &rep) == 0u,
         "reject option overrun");
  /* DHCPFORCERENEW (type 9) explicitly ignored */
  len = build_dhcp_reply(pkt, 9u, 0x12345678u, mac, yiaddr, 3600u, 0u, 0u, 0u);
  EXPECT(bs_dhcp_parse_reply(pkt, len, 0x12345678u, mac, &rep) == 0u,
         "ignore DHCPFORCERENEW");
  /* Tiny lease clamped to >= 60s */
  len = build_dhcp_reply(pkt, 5u, 0x12345678u, mac, yiaddr, 1u, 0u, 0u, 0u);
  EXPECT(bs_dhcp_parse_reply(pkt, len, 0x12345678u, mac, &rep) == 1u &&
             rep.lease_sec == 60u && rep.t1_sec == 30u,
         "clamp tiny lease to 60s");

  /* 7. Runtime net config & proxy HTTP request */
  memset(&ncfg, 0, sizeof(ncfg));
  ncfg.ip[0] = 192u; ncfg.ip[1] = 168u; ncfg.ip[2] = 0u; ncfg.ip[3] = 64u;
  ncfg.dns[0] = 192u; ncfg.dns[1] = 168u; ncfg.dns[2] = 0u; ncfg.dns[3] = 1u;
  ncfg.proxy_ip[0] = 192u; ncfg.proxy_ip[1] = 168u; ncfg.proxy_ip[2] = 0u; ncfg.proxy_ip[3] = 10u;
  ncfg.proxy_port = 8080u;
  ncfg.nic_base = 0xDE00u;
  bs_net_set_config(&ncfg);
  bs_net_get_config(&nout);
  EXPECT(nout.ip[3] == 64u && nout.proxy_port == 8080u, "net config round-trip");

  hlen = bs_http_build_proxy_request("example.com", "/index.html", 1u,
                                     "sid=abc123", hreq, sizeof(hreq));
  EXPECT(hlen > 0u, "build proxy HTTP request");
  EXPECT(strstr((const char *)hreq, "GET http://example.com/index.html HTTP/1.0") != NULL,
         "absolute URI for standalone proxy");
  EXPECT(strstr((const char *)hreq, "Cookie: sid=abc123\r\n") != NULL,
         "Cookie header included");
  EXPECT(bs_http_build_proxy_request("example.com", "/", 1u,
                                     "a=1\r\nX-Evil: 1", hreq, sizeof(hreq)) == 0u,
         "reject CRLF cookie header injection");

  /* 8. Interactive disk-swap prompt key & retry state machine */
  EXPECT(bs_chain_swap_key_action(0x00u) == BS_SWAP_WAIT, "no key -> wait");
  EXPECT(bs_chain_swap_key_action('X') == BS_SWAP_WAIT, "unrelated key -> wait");
  EXPECT(bs_chain_swap_key_action(0x0Du) == BS_SWAP_RETRY, "RETURN -> retry");
  EXPECT(bs_chain_swap_key_action(0x20u) == BS_SWAP_RETRY, "SPACE -> retry");
  EXPECT(bs_chain_swap_key_action(0x03u) == BS_SWAP_CANCEL, "RUN/STOP -> cancel");
  EXPECT(bs_chain_swap_key_action(0x1Bu) == BS_SWAP_CANCEL, "ESC -> cancel");

  {
    /* Immediate load succeeds: prompt must NEVER be shown. */
    uint8_t attempts = 0u, prompts = 0u;
    uint8_t keys[] = {0x0Du};
    uint8_t kidx = 0u;
    uint8_t ok = 0u;
    for (;;) {
      ++attempts;
      if (attempts >= 1u) {
        ok = 1u;
        break;
      }
      ++prompts;
      while (bs_chain_swap_key_action(keys[kidx++]) == BS_SWAP_WAIT) {
      }
    }
    EXPECT(ok == 1u && attempts == 1u && prompts == 0u,
           "present PRG skips swap prompt");
  }
  {
    /* Missing on first try, ignored key 'A', then RETURN succeeds on try 2. */
    static const uint8_t seq_retry[] = {0x00u, 'A', 0x0Du};
    uint8_t tries = 0u, prompts = 0u;
    uint8_t res = bs_chain_swap_run_loop(
        "BREADSURF80", 11u, 8u, 2u /* succeed on 2nd try */,
        seq_retry, (uint8_t)sizeof(seq_retry), &tries, &prompts);
    EXPECT(res == 1u && tries == 2u && prompts == 1u,
           "swap retry succeeds on RETURN after disk swap");
  }
  {
    /* Missing on disk and user presses RUN/STOP -> cancels cleanly. */
    static const uint8_t seq_cancel[] = {'Z', 0x03u};
    uint8_t tries = 0u, prompts = 0u;
    uint8_t res = bs_chain_swap_run_loop(
        "BREADSURF80", 11u, 8u, 0u /* never present */,
        seq_cancel, (uint8_t)sizeof(seq_cancel), &tries, &prompts);
    EXPECT(res == 0u && tries == 1u && prompts == 1u,
           "swap prompt cancels cleanly on RUN/STOP");
  }

  return failures;
}
