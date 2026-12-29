/*
 * BreadSurf 64 - Standalone Lean Boot & RFC 2131 DHCP Client (DHCP.PRG)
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
 * @file dhcp_main.c
 * @brief Lean standalone Boot & RFC 2131 DHCP client packaged inside
 *        breadsurf.d81 (kept well under 16 KiB for fast stock-1541 boots).
 *        Displays active config, acquires/renews IPv4+DNS during the boot
 *        countdown, auto-selects C128 VDC on first C128 boot, and chains to
 *        on-demand SETUP.PRG when F1/S is pressed.
 */

#include "breadsurf/bs_cfg.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/c64_vdc.h"
#include "breadsurf/dhcp_client.h"
#include "breadsurf/extmem.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/ntp_client.h"

#include <stdint.h>
#include <string.h>

#define SCR_RAM ((volatile uint8_t *)0x0400u)
#define COL_RAM ((volatile uint8_t *)0xD800u)

static bs_cfg_t g_cfg;
static uint8_t g_cfg_buf[4096];
static uint8_t g_dhcp_tx[320];
static uint8_t g_dhcp_rx[400];
static bs_dhcp_reply_t g_reply;
static bs_dhcp_handoff_t g_handoff;
static char g_line[40];
static uint8_t g_want_setup = 0u;
static uint8_t g_skip_wait = 0u;
static uint8_t g_hz = 50u;
static uint8_t g_vdc_available = 0u;
static bs_extmem_info_t g_ext;

static uint8_t ch_to_scr(char c) {
  uint8_t ch = (uint8_t)c;
  if (ch >= 0x61u && ch <= 0x7Au) { return (uint8_t)(ch - 0x60u); }
  if (ch >= 0x41u && ch <= 0x5Au) { return ch; }
  if (ch >= 0x20u && ch <= 0x3Fu) { return ch; }
  if (ch == 0x5Bu || ch == 0x5Du) { return (uint8_t)(ch - 0x40u); }
  return 0x20u;
}

static void clear_console(void) {
  bs_asm_clear_screen();
  if (g_vdc_available) {
    bs_vdc_con_clear();
  }
}

static void print_row(uint8_t row, uint8_t col, const char *s) {
  {
    uint16_t off = (uint16_t)(((uint16_t)row << 5) + ((uint16_t)row << 3));
    uint8_t i;
    for (i = 0u; i < 40u; ++i) {
      SCR_RAM[off + i] = 0x20u;
      COL_RAM[off + i] = BS_COLOR_WHITE;
    }
    i = 0u;
    while (s[i] != '\0' && i < 38u) {
      SCR_RAM[off + i] = ch_to_scr(s[i]);
      COL_RAM[off + i] = col;
      ++i;
    }
  }
  if (g_vdc_available) {
    bs_vdc_con_print_row(row, col, s);
  }
}

static void l_clr(void) { g_line[0] = '\0'; }

static void l_add(const char *s) {
  uint8_t n = (uint8_t)strlen(g_line);
  while (*s != '\0' && n < 38u) {
    g_line[n++] = *s++;
  }
  g_line[n] = '\0';
}

static void l_u16(uint16_t v) {
  static const uint16_t kPow[4] = {10000u, 1000u, 100u, 10u};
  uint8_t started = 0u;
  uint8_t i;
  uint8_t n = (uint8_t)strlen(g_line);
  for (i = 0u; i < 4u; ++i) {
    uint8_t d = 0u;
    while (v >= kPow[i]) {
      v = (uint16_t)(v - kPow[i]);
      ++d;
    }
    if (d != 0u || started) {
      started = 1u;
      if (n < 38u) { g_line[n++] = (char)('0' + d); }
    }
  }
  if (n < 38u) { g_line[n++] = (char)('0' + v); }
  g_line[n] = '\0';
}

static void l_ip(const uint8_t ip[4]) {
  uint8_t i;
  for (i = 0u; i < 4u; ++i) {
    if (i > 0u) { l_add("."); }
    l_u16((uint16_t)ip[i]);
  }
}

static uint8_t stop_pressed(void) {
  return (*(volatile uint8_t *)0x0091u == 0x7Fu) ? 1u : 0u;
}

static uint8_t poll_boot_keys(void) {
  uint8_t k = bs_asm_kernal_getin();
  if (k == 0x85u || k == 'S' || k == 's' || k == 0xD3u) {
    g_want_setup = 1u;
    return 1u;
  }
  if (k == 0x20u || k == 0x0Du) {
    g_skip_wait = 1u;
    return 2u;
  }
  return 0u;
}

static const char *display_name(uint8_t cols) {
  if (cols == BS_COLS_VDC && g_vdc_available) { return "C128"; }
  if (cols == BS_COLS_VDC || cols == BS_COLS_80) { return "80c"; }
  return "40c";
}

static void render_config_banner(void) {
  const char *ext_s = (g_ext.type == BS_EXTMEM_REU) ? "REU" :
                      (g_ext.type == BS_EXTMEM_GEORAM) ? "GEO" : "64K";
  print_row(1u, BS_COLOR_YELLOW, "BreadSurf 64 DHCP Client & Setup");
  print_row(2u, BS_COLOR_GRAY2,  "--------------------------------------");

  l_clr();
  l_add("Cols:");
  l_add(display_name(g_cfg.cols));
  l_add(" RAM:");
  l_add(ext_s);
  l_add(":");
  l_u16(g_ext.size_kb);
  l_add("K Net:");
  l_add(g_cfg.net_mode ? "STAT" : "DHCP");
  print_row(3u, BS_COLOR_GRAY3, g_line);

  l_clr();
  l_add("Ck:");
  l_add((g_cfg.module_flags & BS_MOD_COOKIES) ? "ON" : "OFF");
  l_add(" CSS:");
  l_add((g_cfg.module_flags & BS_MOD_WEB_CSS) ? "ON" : "OFF");
  l_add(" Sfx:");
  l_add(g_cfg.sid_sfx ? (g_cfg.sid_music ? "MUS" : "ON") : "OFF");
  l_add(" Dly:");
  l_u16((uint16_t)g_cfg.boot_delay_sec);
  l_add("s");
  print_row(4u, BS_COLOR_CYAN, g_line);

  l_clr();
  l_add("IP:");
  l_ip(g_cfg.ip);
  l_add(" DNS:");
  l_ip(g_cfg.dns);
  print_row(5u, BS_COLOR_LIGHTGREEN, g_line);
  print_row(6u, BS_COLOR_GRAY2,  "--------------------------------------");
}

static void render_countdown_row(uint8_t rem_sec) {
  l_clr();
  l_add("F1/S: Setup  SPACE: Boot  In ");
  l_u16((uint16_t)rem_sec);
  l_add("s");
  print_row(22u, BS_COLOR_YELLOW, g_line);
}

static void save_cfg_all(uint8_t dev) {
  uint16_t enc = bs_cfg_encode(&g_cfg, g_cfg_buf, sizeof(g_cfg_buf));
  if (enc > 0u) {
    (void)bs_cfg_save_extmem(g_cfg_buf, enc);
    (void)bs_cfg_save_disk(dev, g_cfg_buf, enc);
  }
}

static void write_handoff(uint8_t status) {
  uint8_t buf[BS_HANDOFF_BYTES];
  g_handoff.status = status;
  memcpy(g_handoff.ip, g_cfg.ip, 16u);
  g_handoff.lease_start_epoch = g_cfg.lease_start_epoch;
  g_handoff.lease_t1_sec = g_cfg.lease_t1_sec;
  g_handoff.lease_t2_sec = g_cfg.lease_t2_sec;
  if (bs_handoff_encode(&g_handoff, buf, sizeof(buf)) == BS_HANDOFF_BYTES) {
    memcpy((void *)BS_HANDOFF_ADDR, buf, BS_HANDOFF_BYTES);
  }
}

static uint8_t rem_sec_ceil(uint32_t min_j, uint32_t elapsed) {
  uint16_t left;
  uint8_t sec = 0u;
  if (elapsed >= min_j) {
    return 0u;
  }
  left = (uint16_t)(min_j - elapsed);
  while (left > 0u) {
    ++sec;
    if (left <= g_hz) {
      break;
    }
    left = (uint16_t)(left - g_hz);
  }
  return sec;
}

static uint8_t wait_dhcp_reply(uint32_t xid, const uint8_t mac[6],
                               uint8_t expect_type, uint8_t timeout_j,
                               uint32_t boot_start_j, uint32_t min_j) {
  uint8_t start_j = *(volatile uint8_t *)0x00A2u;
  uint8_t last_rem = 0xFFu;
  while ((uint8_t)(*(volatile uint8_t *)0x00A2u - start_j) < timeout_j) {
    uint16_t n;
    uint32_t elapsed = bs_jiffy_delta24(boot_start_j, bs_asm_read_jiffy24());
    uint8_t rem = rem_sec_ceil(min_j, elapsed);
    if (rem != last_rem) {
      last_rem = rem;
      render_countdown_row(rem);
    }
    if (stop_pressed() || poll_boot_keys() == 1u) {
      return 0u;
    }
    n = bs_net_poll_dhcp(g_dhcp_rx, sizeof(g_dhcp_rx));
    if (n > 0u && bs_dhcp_parse_reply(g_dhcp_rx, n, xid, mac, &g_reply)) {
      if (g_reply.msg_type == expect_type || g_reply.msg_type == BS_DHCP_MSG_NAK) {
        return 1u;
      }
    }
  }
  return 0u;
}

static __attribute__((noinline)) uint32_t try_sntp_sync(uint32_t seed) {
  static const uint8_t kFallbackNtp[4] = {
      BS_NTP_FALLBACK_IP_0, BS_NTP_FALLBACK_IP_1,
      BS_NTP_FALLBACK_IP_2, BS_NTP_FALLBACK_IP_3
  };
  const uint8_t *srv = (g_cfg.ntp_ip[0] != 0u) ? g_cfg.ntp_ip : kFallbackNtp;
  uint8_t nonce[8];
  uint16_t src_port = (uint16_t)(54123u + (uint16_t)(seed & 0x03FFu));
  uint8_t start_j;
  uint32_t epoch = 0u;

  nonce[0] = (uint8_t)(seed >> 24);
  nonce[1] = (uint8_t)(seed >> 16);
  nonce[2] = (uint8_t)(seed >> 8);
  nonce[3] = (uint8_t)seed;
  nonce[4] = *(volatile uint8_t *)0x00A2u;
  nonce[5] = 0x42u;
  nonce[6] = 0x53u;
  nonce[7] = *(volatile uint8_t *)0xDC04u;

  if (bs_ntp_build_request(g_dhcp_tx, nonce) == 0u) {
    return 0u;
  }
  bs_net_send_udp(srv, src_port, BS_NTP_PORT, g_dhcp_tx, BS_NTP_PKT_BYTES);
  start_j = *(volatile uint8_t *)0x00A2u;
  while ((uint8_t)(*(volatile uint8_t *)0x00A2u - start_j) < 25u) {
    uint16_t n;
    if (stop_pressed() || poll_boot_keys() == 1u) {
      break;
    }
    n = bs_net_poll_udp(srv, BS_NTP_PORT, src_port, g_dhcp_rx, sizeof(g_dhcp_rx));
    if (n >= BS_NTP_PKT_BYTES &&
        bs_ntp_parse_reply(g_dhcp_rx, n, nonce, &epoch)) {
      return epoch;
    }
  }
  return 0u;
}

int main(void) {
  uint8_t dev = *(volatile uint8_t *)0x00BAu;
  bs_net_cfg_t ncfg;
  bs_nic_type_t nic;
  uint16_t clen;
  uint8_t attempt;
  uint8_t got_lease = 0u;
  uint32_t xid;
  uint32_t boot_start_j;
  uint32_t min_j;
  uint8_t open_setup_now = 0u;
  uint8_t cfg_found = 0u;
  const uint8_t *mac;

  if (dev < 8u) {
    dev = 8u;
  }

  *(volatile uint8_t *)0x0001u = 0x36u;
  *(volatile uint8_t *)0xD020u = BS_COLOR_BLUE;
  *(volatile uint8_t *)0xD021u = BS_COLOR_BLACK;
  *(volatile uint8_t *)0x0291u = 0x80u;
  *(volatile uint8_t *)0xD018u = 0x17u;

  g_hz = (*(volatile uint8_t *)0x02A6u == 0u) ? 60u : 50u;
  bs_cfg_defaults(&g_cfg);
  bs_extmem_detect(&g_ext);
  g_vdc_available = bs_vdc_detect();
  bs_asm_clear_screen();
  if (g_vdc_available) {
    bs_vdc_con_init();
  }

  if (bs_handoff_decode((const uint8_t *)BS_HANDOFF_ADDR, BS_HANDOFF_BYTES,
                        &g_handoff) &&
      g_handoff.status == BS_HANDOFF_OPEN_SETUP) {
    open_setup_now = 1u;
    memset((void *)BS_HANDOFF_ADDR, 0, BS_HANDOFF_BYTES);
  }

  clen = bs_cfg_load_disk(dev, g_cfg_buf, sizeof(g_cfg_buf));
  if (clen == 0u) {
    clen = bs_cfg_load_extmem(g_cfg_buf, sizeof(g_cfg_buf));
  }
  if (clen > 0u && bs_cfg_decode(g_cfg_buf, clen, &g_cfg)) {
    cfg_found = 1u;
  } else {
    bs_cfg_defaults(&g_cfg);
  }
  if (!cfg_found && g_vdc_available) {
    g_cfg.cols = BS_COLS_VDC;
  }

  boot_start_j = bs_asm_read_jiffy24();
  {
    uint8_t d = g_cfg.boot_delay_sec;
    uint16_t mj = 0u;
    while (d > 0u) {
      mj = (uint16_t)(mj + g_hz);
      --d;
    }
    min_j = mj;
  }
  render_config_banner();

  if (open_setup_now) {
    g_want_setup = 1u;
  } else {
    memset(&ncfg, 0, sizeof(ncfg));
    memcpy(ncfg.ip, g_cfg.ip, 20u);
    ncfg.nic_base = g_cfg.nic_base;
    bs_net_set_config(&ncfg);

    print_row(8u, BS_COLOR_WHITE, "Probing Ethernet NIC...");
    nic = bs_net_init();
    if (nic != BS_NIC_RRNET && nic != BS_NIC_TFE) {
      print_row(10u, BS_COLOR_LIGHTRED, "No RR-Net/TFE Ethernet found.");
      write_handoff(BS_HANDOFF_FAILED);
    } else {
      mac = bs_net_mac();
      xid = (boot_start_j ^ 0x42536401u);
      if (xid == 0u) {
        xid = 0x42536401u;
      }

      for (attempt = 0u; attempt < 3u && !got_lease && !g_want_setup; ++attempt) {
        uint16_t dlen;
        uint8_t srv[4];
        uint8_t req_ip[4];
        if (stop_pressed() || poll_boot_keys() == 1u) {
          break;
        }
        print_row(10u, BS_COLOR_CYAN, "Sending DHCPDISCOVER...");
        dlen = bs_dhcp_build_discover(xid, mac, g_dhcp_tx, sizeof(g_dhcp_tx));
        if (dlen == 0u) {
          break;
        }
        bs_net_send_dhcp(g_dhcp_tx, dlen);
        if (!wait_dhcp_reply(xid, mac, BS_DHCP_MSG_OFFER, 90u, boot_start_j, min_j) ||
            g_reply.msg_type != BS_DHCP_MSG_OFFER) {
          ++xid;
          continue;
        }

        memcpy(req_ip, g_reply.yiaddr, 4u);
        memcpy(srv, g_reply.server_id, 4u);
        print_row(11u, BS_COLOR_CYAN, "Sending DHCPREQUEST...");
        dlen = bs_dhcp_build_request(xid, mac, req_ip, srv,
                                     g_dhcp_tx, sizeof(g_dhcp_tx));
        if (dlen == 0u) {
          break;
        }
        bs_net_send_dhcp(g_dhcp_tx, dlen);
        if (wait_dhcp_reply(xid, mac, BS_DHCP_MSG_ACK, 90u, boot_start_j, min_j) &&
            g_reply.msg_type == BS_DHCP_MSG_ACK) {
          got_lease = 1u;
        } else {
          ++xid;
        }
      }

      if (got_lease) {
        uint32_t ntp_ep;
        print_row(13u, BS_COLOR_LIGHTGREEN, "Lease acquired! Syncing NTP...");
        memcpy(g_cfg.ip, g_reply.yiaddr, 4u);
        if (g_reply.netmask[0] != 0u) {
          memcpy(g_cfg.netmask, g_reply.netmask, 4u);
        }
        if (g_reply.router[0] != 0u) {
          memcpy(g_cfg.gateway, g_reply.router, 4u);
        }
        if (g_reply.dns[0] != 0u) {
          memcpy(g_cfg.dns, g_reply.dns, 4u);
        }
        if (g_reply.ntp[0] != 0u) {
          memcpy(g_cfg.ntp_ip, g_reply.ntp, 4u);
        }
        memcpy(ncfg.ip, g_cfg.ip, 20u);
        ncfg.proxy_port = g_cfg.proxy_port;
        ncfg.nic_base = g_cfg.nic_base;
        bs_net_set_config(&ncfg);
        g_cfg.net_mode = BS_NET_MODE_DHCP;
        ntp_ep = try_sntp_sync(xid ^ boot_start_j);
        if (ntp_ep != 0u) {
          g_cfg.lease_start_epoch = ntp_ep;
          g_handoff.clock_src = BS_CLOCK_SRC_NTP;
          bs_ntp_write_cia_tod(ntp_ep);
          print_row(13u, BS_COLOR_LIGHTGREEN, "Lease + NTP synced! Saving...");
        } else {
          g_cfg.lease_start_epoch = bs_rtc_read_epoch();
          g_handoff.clock_src =
              (g_cfg.lease_start_epoch != 0u) ? BS_CLOCK_SRC_RTC : BS_CLOCK_SRC_NONE;
          print_row(13u, BS_COLOR_LIGHTGREEN, "Lease acquired! Saving config...");
        }
        g_cfg.lease_t1_sec = g_reply.t1_sec;
        g_cfg.lease_t2_sec = g_reply.t2_sec;
        save_cfg_all(dev);
        write_handoff(BS_HANDOFF_OK);
        render_config_banner();
      } else {
        print_row(13u, BS_COLOR_YELLOW, "DHCP timeout; using fallback IP.");
        write_handoff(BS_HANDOFF_FAILED);
      }
    }

    /* Hold remaining minimum boot countdown so user can press F1/S for Setup. */
    {
      uint8_t last_rem = 0xFFu;
      while (!g_want_setup && !g_skip_wait && !stop_pressed()) {
        uint32_t elapsed = bs_jiffy_delta24(boot_start_j, bs_asm_read_jiffy24());
        uint8_t rem = rem_sec_ceil(min_j, elapsed);
        if (rem == 0u) {
          break;
        }
        if (rem != last_rem) {
          last_rem = rem;
          render_countdown_row(rem);
        }
        (void)poll_boot_keys();
      }
    }
  }

  /* On-demand SETUP.PRG chain-load when F1/S or in-browser Setup requested. */
  if (g_want_setup) {
    save_cfg_all(dev);
    write_handoff(BS_HANDOFF_OPEN_SETUP);
    clear_console();
    print_row(11u, BS_COLOR_YELLOW, "Loading BreadSurf SETUP...");
    if (bs_asm_chain_load("SETUP", 5u, dev) != 0u) {
      return 0;
    }
  }

  clear_console();
  {
    bs_boot_target_t target =
        bs_boot_target_for_cols(g_cfg.cols, g_vdc_available);
    const char *name = bs_boot_target_name(target);
    uint8_t nlen = (target == BS_BOOT_TARGET_128) ? 12u :
                   (target == BS_BOOT_TARGET_80) ? 11u : 9u;
    l_clr();
    l_add("Launching ");
    l_add(name);
    l_add("...");
    print_row(11u, BS_COLOR_WHITE, g_line);
    if (bs_asm_chain_load(name, nlen, dev) == 0u &&
        target != BS_BOOT_TARGET_40) {
      (void)bs_asm_chain_load("BREADSURF", 9u, dev);
    }
  }
  *(volatile uint8_t *)0x0291u = 0x00u;
  *(volatile uint8_t *)0x0001u = 0x37u;
  return 0;
}
