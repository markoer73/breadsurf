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

#include "breadsurf/net_ip.h"

#include "breadsurf/c64_hw.h"
#include "breadsurf/extmem.h"

#include <stddef.h>
#include <string.h>

static bs_nic_type_t g_nic_type = BS_NIC_NONE;
static const uint8_t kMyMac[6] = {0x00u, 0x80u, 0x10u, 0x64u, 0x64u, 0x01u};
static bs_net_cfg_t g_net_cfg = {
    {10u, 0u, 2u, 15u},
    {255u, 255u, 255u, 0u},
    {10u, 0u, 2u, 2u},
    {10u, 0u, 2u, 3u},
    {0u, 0u, 0u, 0u},
    0u,
    0u
};

void bs_net_set_config(const bs_net_cfg_t *cfg) {
  if (cfg != NULL) {
    g_net_cfg = *cfg;
  }
}

void bs_net_get_config(bs_net_cfg_t *out) {
  if (out != NULL) {
    *out = g_net_cfg;
  }
}

const bs_net_cfg_t *bs_net_config_ptr(void) {
  return &g_net_cfg;
}

const uint8_t *bs_net_mac(void) {
  return kMyMac;
}

uint8_t bs_is_case_switch_char(uint8_t ch) {
  return (ch == 0x08u || ch == 0x09u || ch == 0x0Eu || ch == 0x8Eu) ? 1u : 0u;
}

uint8_t bs_petscii_to_ascii(uint8_t ch) {
  if (ch >= 0x41u && ch <= 0x5Au) {
    return (uint8_t)(ch + 0x20u); /* PETSCII lowercase a..z -> ASCII a..z */
  }
  if (ch >= 0xC1u && ch <= 0xDAu) {
    return (uint8_t)(ch - 0x80u); /* PETSCII uppercase A..Z -> ASCII A..Z */
  }
  return ch;
}

uint8_t bs_ascii_to_petscii(uint8_t ch) {
  if (bs_is_case_switch_char(ch)) {
    return 0x20u;
  }
  if (ch >= 0x61u && ch <= 0x7Au) {
    return (uint8_t)(ch - 0x20u); /* ASCII a..z -> PETSCII $41..$5A */
  }
  if (ch >= 0x41u && ch <= 0x5Au) {
    return (uint8_t)(ch + 0x80u); /* ASCII A..Z -> PETSCII $C1..$DA */
  }
  return ch;
}

void bs_str_to_ascii(const char *src, char *dst, uint8_t max_len) {
  uint8_t i = 0u;
  if (max_len == 0u) {
    return;
  }
  while (src[i] != '\0' && (uint8_t)(i + 1u) < max_len) {
#ifdef __CC65__
    dst[i] = (char)bs_petscii_to_ascii((uint8_t)src[i]);
#else
    dst[i] = src[i];
#endif
    ++i;
  }
  dst[i] = '\0';
}

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_NET_NOINLINE_CSUM __attribute__((noinline))
#else
#define BS_NET_NOINLINE_CSUM
#endif

static BS_NET_NOINLINE_CSUM uint16_t csum_acc16(uint16_t sum,
                                                const uint8_t *buf,
                                                uint16_t len) {
  uint16_t i = 0u;
  while (i < len) {
    uint16_t w = (uint16_t)((uint16_t)buf[i] << 8);
    if ((uint16_t)(i + 1u) < len) {
      w |= buf[i + 1u];
    }
    sum = (uint16_t)(sum + w);
    if (sum < w) {
      ++sum;
    }
    i = (uint16_t)(i + 2u);
  }
  return sum;
}

uint16_t bs_net_checksum(const uint8_t *buf, uint16_t len) {
  return (uint16_t)(~csum_acc16(0u, buf, len));
}

uint8_t bs_net_parse_ipv4(const char *ascii_host, uint8_t out_ip[4]) {
  uint8_t oct = 0u;
  uint16_t val = 0u;
  uint8_t digits = 0u;
  uint8_t i = 0u;

  for (;;) {
    char c = ascii_host[i++];
    if (c >= '0' && c <= '9') {
      val = (uint16_t)(val * 10u + (uint16_t)(c - '0'));
      if (val > 255u) {
        return 0u;
      }
      ++digits;
    } else if (c == '.' || c == '\0') {
      if (digits == 0u || oct >= 4u) {
        return 0u;
      }
      out_ip[oct++] = (uint8_t)val;
      val = 0u;
      digits = 0u;
      if (c == '\0') {
        return (oct == 4u) ? 1u : 0u;
      }
    } else {
      return 0u;
    }
  }
}

uint16_t bs_dns_build_query(const char *ascii_host, uint16_t txid,
                            uint8_t *out_buf, uint16_t max_len) {
  uint16_t pos = 12u;
  uint16_t label_pos;
  uint8_t label_len;
  uint8_t i = 0u;

  if (ascii_host == NULL || ascii_host[0] == '\0' || max_len < 32u) {
    return 0u;
  }
  memset(out_buf, 0, 12u);
  out_buf[0] = (uint8_t)(txid >> 8);
  out_buf[1] = (uint8_t)(txid & 0xFFu);
  out_buf[2] = 0x01u; /* RD = recursion desired */
  out_buf[5] = 0x01u; /* QDCOUNT = 1 */

  while (ascii_host[i] != '\0') {
    label_pos = pos++;
    label_len = 0u;
    if (pos >= (uint16_t)(max_len - 6u)) {
      return 0u;
    }
    while (ascii_host[i] != '\0' && ascii_host[i] != '.') {
      if (label_len >= 63u || pos >= (uint16_t)(max_len - 6u)) {
        return 0u;
      }
      out_buf[pos++] = (uint8_t)ascii_host[i++];
      ++label_len;
    }
    if (label_len == 0u) {
      return 0u;
    }
    out_buf[label_pos] = label_len;
    if (ascii_host[i] == '.') {
      ++i;
    }
  }
  out_buf[pos++] = 0x00u; /* root label */
  out_buf[pos++] = 0x00u;
  out_buf[pos++] = 0x01u; /* QTYPE = A */
  out_buf[pos++] = 0x00u;
  out_buf[pos++] = 0x01u; /* QCLASS = IN */
  return pos;
}

static uint16_t dns_skip_name(const uint8_t *pkt, uint16_t pkt_len,
                              uint16_t offset) {
  uint8_t jumps = 0u;
  uint16_t end_pos = 0u;
  uint8_t jumped = 0u;

  while (offset < pkt_len) {
    uint8_t b = pkt[offset];
    if (b == 0u) {
      return jumped ? end_pos : (uint16_t)(offset + 1u);
    }
    if ((b & 0xC0u) == 0xC0u) {
      uint16_t ptr;
      if ((uint16_t)(offset + 1u) >= pkt_len || jumps >= 8u) {
        return 0xFFFFu;
      }
      ptr = (uint16_t)(((uint16_t)(b & 0x3Fu) << 8) | pkt[offset + 1u]);
      if (ptr >= pkt_len) {
        return 0xFFFFu;
      }
      if (!jumped) {
        end_pos = (uint16_t)(offset + 2u);
        jumped = 1u;
      }
      offset = ptr;
      ++jumps;
    } else if ((b & 0xC0u) != 0u) {
      return 0xFFFFu;
    } else {
      offset = (uint16_t)(offset + 1u + (uint16_t)b);
      if (offset > pkt_len) {
        return 0xFFFFu;
      }
    }
  }
  return 0xFFFFu;
}

uint8_t bs_dns_parse_response(const uint8_t *pkt, uint16_t pkt_len,
                              uint16_t expect_txid, uint8_t out_ip[4]) {
  uint16_t qdcount;
  uint16_t ancount;
  uint16_t pos = 12u;
  uint16_t i;

  if (pkt == NULL || pkt_len < 12u) {
    return 0u;
  }
  if ((((uint16_t)pkt[0] << 8) | pkt[1]) != expect_txid) {
    return 0u;
  }
  if ((pkt[2] & 0x80u) == 0u || (pkt[3] & 0x0Fu) != 0u) {
    return 0u; /* not a response or non-zero RCODE */
  }
  qdcount = (uint16_t)(((uint16_t)pkt[4] << 8) | pkt[5]);
  ancount = (uint16_t)(((uint16_t)pkt[6] << 8) | pkt[7]);
  if (qdcount > 8u || ancount == 0u || ancount > 32u) {
    return 0u;
  }

  for (i = 0u; i < qdcount; ++i) {
    pos = dns_skip_name(pkt, pkt_len, pos);
    if (pos == 0xFFFFu || (uint16_t)(pos + 4u) > pkt_len) {
      return 0u;
    }
    pos = (uint16_t)(pos + 4u);
  }

  for (i = 0u; i < ancount; ++i) {
    uint16_t rtype;
    uint16_t rclass;
    uint16_t rdlen;
    pos = dns_skip_name(pkt, pkt_len, pos);
    if (pos == 0xFFFFu || (uint16_t)(pos + 10u) > pkt_len) {
      return 0u;
    }
    rtype = (uint16_t)(((uint16_t)pkt[pos] << 8) | pkt[pos + 1u]);
    rclass = (uint16_t)(((uint16_t)pkt[pos + 2u] << 8) | pkt[pos + 3u]);
    rdlen = (uint16_t)(((uint16_t)pkt[pos + 8u] << 8) | pkt[pos + 9u]);
    pos = (uint16_t)(pos + 10u);
    if ((uint16_t)(pos + rdlen) > pkt_len) {
      return 0u;
    }
    if (rtype == 1u && rclass == 1u && rdlen == 4u) {
      memcpy(out_ip, pkt + pos, 4u);
      return 1u;
    }
    pos = (uint16_t)(pos + rdlen);
  }
  return 0u;
}

bs_nic_type_t bs_net_nic_type(void) {
  return g_nic_type;
}

#define BS_SLIP_END     0xC0u
#define BS_SLIP_ESC     0xDBu
#define BS_SLIP_ESC_END 0xDCu
#define BS_SLIP_ESC_ESC 0xDDu

uint16_t bs_slip_encode(const uint8_t *ip_pkt, uint16_t ip_len,
                        uint8_t *out_buf, uint16_t out_max) {
  uint16_t i;
  uint16_t pos = 0u;
  if (ip_pkt == NULL || ip_len < 20u || out_buf == NULL || out_max < 4u) {
    return 0u;
  }
  out_buf[pos++] = BS_SLIP_END;
  for (i = 0u; i < ip_len; ++i) {
    uint8_t b = ip_pkt[i];
    if (b == BS_SLIP_END || b == BS_SLIP_ESC) {
      if ((uint16_t)(pos + 2u) >= out_max) {
        return 0u;
      }
      out_buf[pos++] = BS_SLIP_ESC;
      out_buf[pos++] = (b == BS_SLIP_END) ? BS_SLIP_ESC_END : BS_SLIP_ESC_ESC;
    } else {
      if ((uint16_t)(pos + 1u) >= out_max) {
        return 0u;
      }
      out_buf[pos++] = b;
    }
  }
  out_buf[pos++] = BS_SLIP_END;
  return pos;
}

void bs_slip_rx_init(bs_slip_rx_t *rx, uint8_t *out_buf, uint16_t max_len) {
  rx->buf = out_buf;
  rx->max_len = max_len;
  rx->len = 0u;
  rx->in_esc = 0u;
  rx->drop_frame = 0u;
}

uint16_t bs_slip_rx_feed(bs_slip_rx_t *rx, uint8_t byte) {
  if (byte == BS_SLIP_END) {
    uint16_t done_len = 0u;
    if (!rx->drop_frame && !rx->in_esc && rx->len >= 20u &&
        (rx->buf[0] & 0xF0u) == 0x40u) {
      done_len = rx->len;
    }
    rx->len = 0u;
    rx->in_esc = 0u;
    rx->drop_frame = 0u;
    return done_len;
  }
  if (rx->drop_frame) {
    return 0u;
  }
  if (rx->in_esc) {
    rx->in_esc = 0u;
    if (byte == BS_SLIP_ESC_END) {
      byte = BS_SLIP_END;
    } else if (byte == BS_SLIP_ESC_ESC) {
      byte = BS_SLIP_ESC;
    } else {
      rx->drop_frame = 1u;
      return 0u;
    }
  } else if (byte == BS_SLIP_ESC) {
    rx->in_esc = 1u;
    return 0u;
  }
  if (rx->len >= rx->max_len) {
    rx->drop_frame = 1u;
    return 0u;
  }
  rx->buf[rx->len++] = byte;
  return 0u;
}

#ifdef BREADSURF_HOST_TEST

bs_nic_type_t bs_net_init(void) {
  g_nic_type = BS_NIC_NONE;
  return g_nic_type;
}

#else /* Real C64 / c64ermu hardware CS8900A + client TCP/IP micro-stack */

#define CS_REG_DATA   0x00u
#define CS_REG_TXCMD  0x04u
#define CS_REG_TXLEN  0x06u
#define CS_REG_PPPTR  0x0Au
#define CS_REG_PPDATA 0x0Cu

static uint16_t g_cs_base = 0xDE00u;
static uint8_t g_cs_xor = 0x08u;
#ifndef BREADSURF_DHCP_CLIENT
static volatile uint8_t *g_acia_base = NULL;
static bs_slip_rx_t g_slip_rx;
#endif

#define kMyIp  (g_net_cfg.ip)
#define kGwIp  (g_net_cfg.gateway)
#define kDnsIp (g_net_cfg.dns)

static uint8_t g_gw_mac[6];
static uint8_t g_gw_known = 0u;

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
/* Split Bank 0 $0400-$07FF: TX=$0400-$04FF (256 B), parser/fetch/mouse=$0500-$05FF, RX=$0600-$07FF (512 B). */
#define BS_TX_MTU 256u
extern uint8_t g_tx_buf[BS_TX_MTU];
extern uint8_t g_rx_buf[BS_NET_MTU];
#else
#define BS_TX_MTU BS_NET_MTU
static uint8_t g_tx_buf[BS_TX_MTU];
static uint8_t g_rx_buf[BS_NET_MTU];
#endif

static uint16_t g_ip_id = 1u;
static uint16_t g_dns_txid = 0x4264u;

/* Active single client TCP connection state. */
static uint8_t g_tcp_state = 0u; /* 0=closed, 1=syn_sent, 2=established */
static uint8_t g_tcp_peer_ip[4];
static uint16_t g_tcp_peer_port = 0u;
static uint16_t g_tcp_local_port = 49152u;
static uint32_t g_tcp_seq = 0x10006400u;
static uint32_t g_tcp_ack = 0u;

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_NET_NOINLINE __attribute__((noinline))
#else
#define BS_NET_NOINLINE
#endif

static BS_NET_NOINLINE uint8_t cs_in(uint8_t reg) {
  return ((volatile uint8_t *)g_cs_base)[reg ^ g_cs_xor];
}

static BS_NET_NOINLINE void cs_out(uint8_t reg, uint8_t val) {
  ((volatile uint8_t *)g_cs_base)[reg ^ g_cs_xor] = val;
}

static BS_NET_NOINLINE uint16_t cs_pp_read(uint16_t addr) {
  uint8_t lo, hi;
  cs_out(CS_REG_PPPTR, (uint8_t)(addr & 0xFFu));
  cs_out((uint8_t)(CS_REG_PPPTR + 1u), (uint8_t)(addr >> 8));
  lo = cs_in(CS_REG_PPDATA);
  hi = cs_in((uint8_t)(CS_REG_PPDATA + 1u));
  return (uint16_t)(((uint16_t)hi << 8) | lo);
}

static BS_NET_NOINLINE void cs_pp_write(uint16_t addr, uint16_t val) {
  cs_out(CS_REG_PPPTR, (uint8_t)(addr & 0xFFu));
  cs_out((uint8_t)(CS_REG_PPPTR + 1u), (uint8_t)(addr >> 8));
  cs_out(CS_REG_PPDATA, (uint8_t)(val & 0xFFu));
  cs_out((uint8_t)(CS_REG_PPDATA + 1u), (uint8_t)(val >> 8));
}

static uint8_t cs_probe_mode(uint16_t base, uint8_t xor_mask) {
  uint16_t pid;
  g_cs_base = base;
  g_cs_xor = xor_mask;
  pid = cs_pp_read(0x0000u);
  return (pid == 0x630Eu) ? 1u : 0u;
}

static uint8_t jiffy_lo(void) {
  return *(volatile uint8_t *)0x00A2u;
}

#ifndef BREADSURF_DHCP_CLIENT
static BS_NET_NOINLINE uint8_t acia_probe(uint16_t addr) {
  volatile uint8_t *a = (volatile uint8_t *)addr;
  a[1] = 0x00u; /* Programmed reset: CMD->0x02, TDRE=1 */
  if ((a[1] & 0x10u) == 0u || a[2] != 0x02u) {
    return 0u;
  }
  a[3] = 0x1Fu; /* 8N1, internal baud gen 19.2K / 38.4K SwiftLink */
  if (a[3] != 0x1Fu) {
    return 0u;
  }
  a[3] = 0x1Eu;
  if (a[3] != 0x1Eu) {
    return 0u;
  }
  a[3] = 0x1Fu;
  a[2] = 0x0Bu; /* DTR=1, RTS active, TX/RX enabled, IRQ disabled */
  if (a[2] != 0x0Bu) {
    return 0u;
  }
  if ((a[1] & 0x08u) != 0u) {
    (void)a[0]; /* Flush stale RX byte */
  }
  g_acia_base = a;
  return 1u;
}

static BS_NET_NOINLINE void slip_tx_byte(uint8_t b) {
  uint16_t spins;
  for (spins = 0u; spins < 4000u; ++spins) {
    if ((g_acia_base[1] & 0x10u) != 0u) {
      break;
    }
  }
  g_acia_base[0] = b;
}

static void slip_send_ipv4(const uint8_t *ip_pkt, uint16_t ip_len) {
  uint16_t i;
  slip_tx_byte(BS_SLIP_END);
  for (i = 0u; i < ip_len; ++i) {
    uint8_t b = ip_pkt[i];
    if (b == BS_SLIP_END || b == BS_SLIP_ESC) {
      slip_tx_byte(BS_SLIP_ESC);
      b = (b == BS_SLIP_END) ? BS_SLIP_ESC_END : BS_SLIP_ESC_ESC;
    }
    slip_tx_byte(b);
  }
  slip_tx_byte(BS_SLIP_END);
}
#endif /* !BREADSURF_DHCP_CLIENT */

static BS_NET_NOINLINE void cs_probe_base(uint16_t b) {
  if (cs_probe_mode(b, 0x08u)) {
    g_nic_type = BS_NIC_RRNET;
  } else if (cs_probe_mode(b, 0x00u)) {
    g_nic_type = BS_NIC_TFE;
  }
}

bs_nic_type_t bs_net_init(void) {
  uint16_t spins;
  uint16_t pref = g_net_cfg.nic_base;
  const bs_extmem_info_t *ext = bs_extmem_info();
  g_nic_type = BS_NIC_NONE;
  g_gw_known = 0u;
  g_tcp_state = 0u;
#ifndef BREADSURF_DHCP_CLIENT
  g_acia_base = NULL;
#endif

  if (pref != 0u) {
    cs_probe_base(pref);
  } else {
    cs_probe_base(0xDE10u);
    if (g_nic_type == BS_NIC_NONE && ext->type != BS_EXTMEM_GEORAM) {
      cs_probe_base(0xDE00u);
    }
  }
  if (g_nic_type == BS_NIC_NONE) {
#ifndef BREADSURF_DHCP_CLIENT
    uint8_t ok = pref ? acia_probe(pref)
                      : (uint8_t)((ext->type != BS_EXTMEM_GEORAM && acia_probe(0xDE00u)) ||
                                  (ext->type != BS_EXTMEM_REU && acia_probe(0xDF00u)) ||
                                  acia_probe(0xDF80u));
    if (ok) {
      g_nic_type = BS_NIC_SLIP;
      g_gw_known = 1u;
      bs_slip_rx_init(&g_slip_rx, g_rx_buf + 14u, (uint16_t)(BS_NET_MTU - 14u));
    }
#endif
    return g_nic_type;
  }

  /* Software reset CS8900A and wait for INITD (bit 7 of SelfST $0136). */
  cs_pp_write(0x0114u, 0x0040u);
  for (spins = 0u; spins < 500u; ++spins) {
    if ((cs_pp_read(0x0136u) & 0x0080u) != 0u) {
      break;
    }
  }
  /* Program MAC address into IA ($0158..$015D). */
  for (spins = 0u; spins < 3u; ++spins) {
    cs_pp_write((uint16_t)(0x0158u + (spins << 1)),
                (uint16_t)kMyMac[spins << 1] |
                    ((uint16_t)kMyMac[(spins << 1) + 1u] << 8));
  }
  /* RxCTL: accept broadcast + individual + correct frames (0x0D05). */
  cs_pp_write(0x0104u, 0x0D05u);
  /* LineCTL: enable RX and TX (0x00D3). */
  cs_pp_write(0x0112u, 0x00D3u);
  return g_nic_type;
}

static BS_NET_NOINLINE void cs_send_frame(const uint8_t *frame, uint16_t len) {
  uint16_t wire_len = (len < 60u) ? 60u : len;
  uint16_t spins;

  if (g_nic_type == BS_NIC_NONE || wire_len > BS_TX_MTU) {
    return;
  }
#ifndef BREADSURF_DHCP_CLIENT
  if (g_nic_type == BS_NIC_SLIP) {
    if (len >= 34u && frame[12] == 0x08u && frame[13] == 0x00u) {
      slip_send_ipv4(frame + 14u, (uint16_t)(len - 14u));
    }
    return;
  }
#endif
  if (len < 60u && frame == g_tx_buf) {
    memset(g_tx_buf + len, 0, (size_t)(60u - len));
  }
  cs_out(CS_REG_TXCMD, 0xC9u);
  cs_out((uint8_t)(CS_REG_TXCMD + 1u), 0x00u);
  cs_out(CS_REG_TXLEN, (uint8_t)(wire_len & 0xFFu));
  cs_out((uint8_t)(CS_REG_TXLEN + 1u), (uint8_t)(wire_len >> 8));

  for (spins = 0u; spins < 1000u; ++spins) {
    if ((cs_pp_read(0x0138u) & 0x0100u) != 0u) {
      break;
    }
  }
  if (spins >= 1000u) {
    return;
  }

  bs_asm_cs8900a_write(frame, wire_len, (uint16_t)(g_cs_base + g_cs_xor));
}

static BS_NET_NOINLINE uint16_t cs_poll_frame(uint8_t *buf, uint16_t max_len) {
  uint16_t ev;
  uint16_t flen;

  if (g_nic_type == BS_NIC_NONE) {
    return 0u;
  }
#ifndef BREADSURF_DHCP_CLIENT
  if (g_nic_type == BS_NIC_SLIP) {
    uint16_t budget = 0u;
    while ((g_acia_base[1] & 0x08u) != 0u && budget < 640u) {
      uint16_t ip_len = bs_slip_rx_feed(&g_slip_rx, g_acia_base[0]);
      ++budget;
      if (ip_len > 0u && (uint16_t)(14u + ip_len) <= max_len) {
        if (buf != g_rx_buf) {
          memcpy(buf + 14u, g_rx_buf + 14u, ip_len);
        }
        buf[12] = 0x08u;
        buf[13] = 0x00u;
        return (uint16_t)(14u + ip_len);
      }
    }
    return 0u;
  }
#endif
  ev = cs_pp_read(0x0124u);
  if ((ev & 0x0100u) == 0u) {
    return 0u;
  }
  /* Header status & length arrive HIGH byte first in 8-bit I/O mode. */
  (void)cs_in((uint8_t)(CS_REG_DATA + 1u));
  (void)cs_in(CS_REG_DATA);
  flen = (uint16_t)cs_in((uint8_t)(CS_REG_DATA + 1u)) << 8;
  flen |= (uint16_t)cs_in(CS_REG_DATA);

  if (flen == 0u || flen > max_len) {
    /* Discard oversized frame safely via RxCFG Skip_1 ($0102 bit 6). */
    cs_pp_write(0x0102u, 0x0040u);
    return 0u;
  }
  bs_asm_cs8900a_read(buf, flen, (uint16_t)(g_cs_base + g_cs_xor));
  return flen;
}

static void put_be16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)(v & 0xFFu);
}

static void put_be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

static uint16_t get_be16(const uint8_t *p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t get_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void send_arp(uint16_t op, const uint8_t dst_mac[6],
                     const uint8_t target_ip[4]) {
  memset(g_tx_buf, 0, 42u);
  memcpy(g_tx_buf + 0u, dst_mac, 6u);
  memcpy(g_tx_buf + 6u, kMyMac, 6u);
  put_be16(g_tx_buf + 12u, 0x0806u);
  put_be16(g_tx_buf + 14u, 0x0001u); /* Ethernet */
  put_be16(g_tx_buf + 16u, 0x0800u); /* IPv4 */
  g_tx_buf[18] = 6u;
  g_tx_buf[19] = 4u;
  put_be16(g_tx_buf + 20u, op);
  memcpy(g_tx_buf + 22u, kMyMac, 6u);
  memcpy(g_tx_buf + 28u, kMyIp, 4u);
  if (op == 2u) {
    memcpy(g_tx_buf + 32u, dst_mac, 6u);
  }
  memcpy(g_tx_buf + 38u, target_ip, 4u);
  cs_send_frame(g_tx_buf, 42u);
}

static BS_NET_NOINLINE void handle_arp(const uint8_t *f, uint16_t flen) {
  uint16_t op;
  if (flen < 42u || get_be16(f + 16u) != 0x0800u) {
    return;
  }
  op = get_be16(f + 20u);
  if (memcmp(f + 28u, kGwIp, 4u) == 0) {
    memcpy(g_gw_mac, f + 22u, 6u);
    g_gw_known = 1u;
  }
  if (op == 1u && memcmp(f + 38u, kMyIp, 4u) == 0) {
    send_arp(2u, f + 22u, f + 28u);
  }
}

static BS_NET_NOINLINE uint16_t fill_ipv4_hdr(const uint8_t dst_ip[4], uint8_t proto,
                                              uint16_t payload_len) {
  uint16_t total_len = (uint16_t)(20u + payload_len);
  memcpy(g_tx_buf + 0u, g_gw_mac, 6u);
  memcpy(g_tx_buf + 6u, kMyMac, 6u);
  put_be16(g_tx_buf + 12u, 0x0800u);
  g_tx_buf[14] = 0x45u;
  g_tx_buf[15] = 0x00u;
  put_be16(g_tx_buf + 16u, total_len);
  put_be16(g_tx_buf + 18u, g_ip_id++);
  put_be16(g_tx_buf + 20u, 0x4000u); /* DF */
  g_tx_buf[22] = 64u;
  g_tx_buf[23] = proto;
  g_tx_buf[24] = 0u;
  g_tx_buf[25] = 0u;
  memcpy(g_tx_buf + 26u, kMyIp, 4u);
  memcpy(g_tx_buf + 30u, dst_ip, 4u);
  put_be16(g_tx_buf + 24u, bs_net_checksum(g_tx_buf + 14u, 20u));
  return (uint16_t)(14u + total_len);
}

static BS_NET_NOINLINE uint16_t l4_checksum(const uint8_t dst_ip[4], uint8_t proto,
                                            const uint8_t *seg, uint16_t seg_len) {
  uint8_t pseudo[12];
  uint16_t sum;
  memcpy(pseudo + 0u, kMyIp, 4u);
  memcpy(pseudo + 4u, dst_ip, 4u);
  pseudo[8] = 0u;
  pseudo[9] = proto;
  put_be16(pseudo + 10u, seg_len);
  sum = csum_acc16(0u, pseudo, 12u);
  sum = csum_acc16(sum, seg, seg_len);
  return (uint16_t)(~sum);
}

static const uint8_t kBcastMac[6] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu};

static BS_NET_NOINLINE void send_arp_gw(void) {
  send_arp(1u, kBcastMac, kGwIp);
}

uint8_t bs_net_arp_probe_gateway(void) {
  uint8_t start_j;
  if (g_nic_type != BS_NIC_RRNET && g_nic_type != BS_NIC_TFE) {
    return (g_nic_type == BS_NIC_SLIP) ? 1u : 0u;
  }
  g_gw_known = 0u;
  send_arp_gw();
  start_j = jiffy_lo();
  while ((uint8_t)(jiffy_lo() - start_j) < 25u && !g_gw_known) {
    uint16_t flen = cs_poll_frame(g_rx_buf, BS_NET_MTU);
    if (flen >= 14u && get_be16(g_rx_buf + 12u) == 0x0806u) {
      handle_arp(g_rx_buf, flen);
    }
  }
  return g_gw_known;
}

#ifdef BREADSURF_DHCP_CLIENT
static BS_NET_NOINLINE void send_udp_raw(const uint8_t dst_mac[6],
                                         const uint8_t src_ip[4],
                                         const uint8_t dst_ip[4],
                                         uint16_t src_port, uint16_t dst_port,
                                         const uint8_t *payload, uint16_t len) {
  uint16_t udp_len = (uint16_t)(8u + len);
  uint16_t ip_len = (uint16_t)(20u + udp_len);
  if ((g_nic_type != BS_NIC_RRNET && g_nic_type != BS_NIC_TFE) ||
      payload == NULL || (uint16_t)(42u + len) > BS_TX_MTU) {
    return;
  }
  memcpy(g_tx_buf + 0u, dst_mac, 6u);
  memcpy(g_tx_buf + 6u, kMyMac, 6u);
  put_be16(g_tx_buf + 12u, 0x0800u);
  g_tx_buf[14] = 0x45u;
  g_tx_buf[15] = 0x00u;
  put_be16(g_tx_buf + 16u, ip_len);
  put_be16(g_tx_buf + 18u, g_ip_id++);
  put_be16(g_tx_buf + 20u, 0x0000u);
  g_tx_buf[22] = 64u;
  g_tx_buf[23] = 17u;
  put_be16(g_tx_buf + 24u, 0u);
  memcpy(g_tx_buf + 26u, src_ip, 4u);
  memcpy(g_tx_buf + 30u, dst_ip, 4u);
  put_be16(g_tx_buf + 24u, bs_net_checksum(g_tx_buf + 14u, 20u));
  put_be16(g_tx_buf + 34u, src_port);
  put_be16(g_tx_buf + 36u, dst_port);
  put_be16(g_tx_buf + 38u, udp_len);
  put_be16(g_tx_buf + 40u, 0u); /* Legal RFC 768 zero IPv4 UDP checksum */
  memcpy(g_tx_buf + 42u, payload, len);
  cs_send_frame(g_tx_buf, (uint16_t)(14u + ip_len));
}

void bs_net_send_dhcp(const uint8_t *payload, uint16_t len) {
  static const uint8_t kZeroIp[4] = {0u, 0u, 0u, 0u};
  static const uint8_t kBcastIp[4] = {255u, 255u, 255u, 255u};
  send_udp_raw(kBcastMac, kZeroIp, kBcastIp, 68u, 67u, payload, len);
}

void bs_net_send_udp(const uint8_t dst_ip[4], uint16_t src_port,
                     uint16_t dst_port, const uint8_t *payload, uint16_t len) {
  send_udp_raw(g_gw_known ? g_gw_mac : kBcastMac, kMyIp, dst_ip,
               src_port, dst_port, payload, len);
}

BS_NET_NOINLINE uint16_t bs_net_poll_udp(const uint8_t expect_ip[4],
                                         uint16_t expect_src_port,
                                         uint16_t expect_dst_port,
                                         uint8_t *out_buf, uint16_t max_len) {
  uint16_t rlen = cs_poll_frame(g_rx_buf, BS_NET_MTU);
  uint8_t ihl;
  uint16_t udp_off, dlen;
  if (rlen < 42u || get_be16(g_rx_buf + 12u) != 0x0800u ||
      g_rx_buf[23] != 17u) {
    return 0u;
  }
  if (expect_ip != NULL && memcmp(g_rx_buf + 26u, expect_ip, 4u) != 0) {
    return 0u;
  }
  ihl = (uint8_t)((g_rx_buf[14] & 0x0Fu) << 2);
  udp_off = (uint16_t)(14u + ihl);
  if ((uint16_t)(udp_off + 8u) > rlen ||
      get_be16(g_rx_buf + udp_off + 0u) != expect_src_port ||
      get_be16(g_rx_buf + udp_off + 2u) != expect_dst_port) {
    return 0u;
  }
  if (expect_ip == NULL) {
    /* Learn gateway/router MAC directly from the DHCP server frame (0 B ARP). */
    memcpy(g_gw_mac, g_rx_buf + 6u, 6u);
    g_gw_known = 1u;
  }
  dlen = (uint16_t)(rlen - (udp_off + 8u));
  if (dlen > max_len) {
    dlen = max_len;
  }
  memcpy(out_buf, g_rx_buf + udp_off + 8u, dlen);
  return dlen;
}

uint16_t bs_net_poll_dhcp(uint8_t *out_buf, uint16_t max_len) {
  return bs_net_poll_udp(NULL, 67u, 68u, out_buf, max_len);
}
#endif /* BREADSURF_DHCP_CLIENT */

/* Shared cooperative non-blocking ARP/DNS/TCP-SYN state machine. */
#define BS_OP_IDLE      0u
#define BS_OP_ARP_DNS   1u
#define BS_OP_ARP_TCP   2u
#define BS_OP_DNS_WAIT  3u
#define BS_OP_SYN_WAIT  4u
#define BS_OP_DONE_OK   5u
#define BS_OP_DONE_FAIL 6u

static uint8_t g_op_stage = BS_OP_IDLE;
static uint8_t g_op_attempt = 0u;
static uint8_t g_op_start_j = 0u;
static uint16_t g_dns_src_port = 0u;
static uint16_t g_dns_cur_txid = 0u;
static uint16_t g_dns_udp_len = 0u;
static uint8_t g_dns_res_ip[4];
static const char *g_dns_host_ptr = NULL;

static void tcp_send_seg(uint8_t flags, const uint8_t *data, uint16_t len);

static BS_NET_NOINLINE void send_dns_query_pkt(void) {
  uint16_t qlen = bs_dns_build_query(g_dns_host_ptr, g_dns_cur_txid,
                                     g_tx_buf + 42u,
                                     (uint16_t)(BS_TX_MTU - 42u));
  uint16_t flen;
  if (qlen == 0u) {
    g_op_stage = BS_OP_DONE_FAIL;
    return;
  }
  g_dns_udp_len = (uint16_t)(8u + qlen);
  put_be16(g_tx_buf + 34u, g_dns_src_port);
  put_be16(g_tx_buf + 36u, 53u);
  put_be16(g_tx_buf + 38u, g_dns_udp_len);
  put_be16(g_tx_buf + 40u, 0u);
  put_be16(g_tx_buf + 40u,
           l4_checksum(kDnsIp, 17u, g_tx_buf + 34u, g_dns_udp_len));
  flen = fill_ipv4_hdr(kDnsIp, 17u, g_dns_udp_len);
  cs_send_frame(g_tx_buf, flen);
  g_op_start_j = jiffy_lo();
  g_op_stage = BS_OP_DNS_WAIT;
}

static BS_NET_NOINLINE void start_arp_op(uint8_t stage) {
  send_arp_gw();
  g_op_start_j = jiffy_lo();
  g_op_stage = stage;
}

static BS_NET_NOINLINE void start_syn_op(void) {
  tcp_send_seg(0x02u, NULL, 0u);
  g_op_start_j = jiffy_lo();
  g_op_stage = BS_OP_SYN_WAIT;
}

void bs_net_resolve_start(const char *ascii_host) {
  if (bs_net_parse_ipv4(ascii_host, g_dns_res_ip)) {
    g_op_stage = BS_OP_DONE_OK;
    return;
  }
  if (g_nic_type == BS_NIC_NONE || ascii_host == NULL || ascii_host[0] == '\0') {
    g_op_stage = BS_OP_DONE_FAIL;
    return;
  }
  g_dns_host_ptr = ascii_host;
  g_dns_cur_txid = ++g_dns_txid;
  g_dns_src_port = (uint16_t)(53000u + (g_dns_cur_txid & 0x0FFFu));
  g_op_attempt = 0u;
  if (!g_gw_known) {
    start_arp_op(BS_OP_ARP_DNS);
  } else {
    send_dns_query_pkt();
  }
}

static void tcp_send_seg(uint8_t flags, const uint8_t *data, uint16_t len) {
  uint8_t opt_len = (flags & 0x02u) ? 4u : 0u; /* MSS=512 on SYN */
  uint8_t hdr_len = (uint8_t)(20u + opt_len);
  uint16_t tcp_len = (uint16_t)(hdr_len + len);
  uint16_t frame_len;
  uint8_t *t = g_tx_buf + 34u;

  if ((uint16_t)(34u + tcp_len) > BS_TX_MTU) {
    return;
  }
  memset(t, 0, hdr_len);
  put_be16(t + 0u, g_tcp_local_port);
  put_be16(t + 2u, g_tcp_peer_port);
  put_be32(t + 4u, g_tcp_seq);
  put_be32(t + 8u, g_tcp_ack);
  t[12] = (uint8_t)((hdr_len >> 2) << 4);
  t[13] = flags;
  put_be16(t + 14u, BS_TCP_MSS); /* Advertise window fitting BS_NET_MTU */
  if (opt_len == 4u) {
    t[20] = 0x02u; /* MSS option */
    t[21] = 0x04u;
    put_be16(t + 22u, BS_TCP_MSS);
  }
  if (len > 0u) {
    memcpy(t + hdr_len, data, len);
  }
  put_be16(t + 16u, l4_checksum(g_tcp_peer_ip, 6u, t, tcp_len));
  frame_len = fill_ipv4_hdr(g_tcp_peer_ip, 6u, tcp_len);
  cs_send_frame(g_tx_buf, frame_len);
}

void bs_tcp_connect_start(const uint8_t ip[4], uint16_t port) {
  if (g_nic_type == BS_NIC_NONE) {
    g_tcp_state = 0u;
    g_op_stage = BS_OP_DONE_FAIL;
    return;
  }
  memcpy(g_tcp_peer_ip, ip, 4u);
  g_tcp_peer_port = port;
  g_tcp_local_port = (uint16_t)(49152u + ((g_tcp_local_port + 7u) & 0x3FFFu));
  g_tcp_seq += 4096u;
  g_tcp_ack = 0u;
  g_tcp_state = 1u;
  g_op_attempt = 0u;
  if (!g_gw_known) {
    start_arp_op(BS_OP_ARP_TCP);
  } else {
    start_syn_op();
  }
}

static bs_net_status_t net_op_poll_common(uint8_t *out_ip) {
  uint8_t spins;
  uint8_t wait_j;
  uint8_t max_att;

  if (g_op_stage == BS_OP_DONE_OK) {
    if (out_ip != NULL) {
      memcpy(out_ip, g_dns_res_ip, 4u);
    }
    g_op_stage = BS_OP_IDLE;
    return BS_NET_OK;
  }
  if (g_op_stage == BS_OP_DONE_FAIL || g_op_stage == BS_OP_IDLE ||
      (g_op_stage <= BS_OP_ARP_TCP && g_nic_type == BS_NIC_NONE)) {
    goto fail_op;
  }

  for (spins = 0u; spins < 4u; ++spins) {
    uint16_t rlen = cs_poll_frame(g_rx_buf, BS_NET_MTU);
    uint16_t etype;
    if (rlen < 14u) {
      if (rlen == 0u) {
        break;
      }
      continue;
    }
    etype = get_be16(g_rx_buf + 12u);
    if (etype == 0x0806u) {
      handle_arp(g_rx_buf, rlen);
      if (g_gw_known) {
        g_op_attempt = 0u;
        if (g_op_stage == BS_OP_ARP_DNS) {
          send_dns_query_pkt();
          return (g_op_stage == BS_OP_DONE_FAIL) ? BS_NET_FAIL : BS_NET_PENDING;
        }
        if (g_op_stage == BS_OP_ARP_TCP) {
          start_syn_op();
          return BS_NET_PENDING;
        }
      }
    } else if (etype == 0x0800u) {
      uint8_t ihl = (uint8_t)((g_rx_buf[14] & 0x0Fu) << 2);
      if (g_op_stage == BS_OP_DNS_WAIT && rlen >= 42u && g_rx_buf[23] == 17u) {
        uint16_t udp_off = (uint16_t)(14u + ihl);
        if ((uint16_t)(udp_off + 8u) <= rlen &&
            get_be16(g_rx_buf + udp_off + 2u) == g_dns_src_port &&
            bs_dns_parse_response(g_rx_buf + udp_off + 8u,
                                  (uint16_t)(rlen - (udp_off + 8u)),
                                  g_dns_cur_txid, g_dns_res_ip)) {
          if (out_ip != NULL) {
            memcpy(out_ip, g_dns_res_ip, 4u);
          }
          g_op_stage = BS_OP_IDLE;
          return BS_NET_OK;
        }
      } else if (g_op_stage == BS_OP_SYN_WAIT && rlen >= 54u &&
                 g_rx_buf[23] == 6u) {
        const uint8_t *t = g_rx_buf + 14u + ihl;
        if ((uint16_t)(14u + ihl + 20u) <= rlen &&
            memcmp(g_rx_buf + 26u, g_tcp_peer_ip, 4u) == 0 &&
            get_be16(t + 0u) == g_tcp_peer_port &&
            get_be16(t + 2u) == g_tcp_local_port) {
          uint8_t flags = t[13];
          if ((flags & 0x04u) != 0u) { /* RST */
            goto fail_op;
          }
          if ((flags & 0x12u) == 0x12u) { /* SYN+ACK */
            g_tcp_seq += 1u;
            g_tcp_ack = get_be32(t + 4u) + 1u;
            g_tcp_state = 2u;
            g_op_stage = BS_OP_IDLE;
            tcp_send_seg(0x10u, NULL, 0u); /* ACK */
            return BS_NET_OK;
          }
        }
      }
    }
  }

  wait_j = (g_op_stage <= BS_OP_ARP_TCP) ? 25u : 60u;
  max_att = (g_op_stage <= BS_OP_ARP_TCP) ? 4u : 3u;
  if ((uint8_t)(jiffy_lo() - g_op_start_j) >= wait_j) {
    if (++g_op_attempt >= max_att) {
      goto fail_op;
    }
    if (g_op_stage <= BS_OP_ARP_TCP) {
      start_arp_op(g_op_stage);
    } else if (g_op_stage == BS_OP_DNS_WAIT) {
      send_dns_query_pkt();
    } else {
      start_syn_op();
    }
  }
  return BS_NET_PENDING;

fail_op:
  if (out_ip == NULL) {
    g_tcp_state = 0u;
  }
  g_op_stage = BS_OP_IDLE;
  return BS_NET_FAIL;
}

bs_net_status_t bs_net_resolve_poll(uint8_t out_ip[4]) {
  return net_op_poll_common(out_ip);
}

bs_net_status_t bs_tcp_connect_poll(void) {
  return net_op_poll_common(NULL);
}

void bs_net_op_abort(void) {
  g_op_stage = BS_OP_IDLE;
  bs_tcp_close();
}

uint8_t bs_tcp_send(const uint8_t *data, uint16_t len) {
  uint16_t sent = 0u;
  if (g_tcp_state != 2u) {
    return 0u;
  }
  while (sent < len) {
    uint16_t chunk = (uint16_t)(len - sent);
    if (chunk > BS_TCP_MSS) {
      chunk = BS_TCP_MSS;
    }
    tcp_send_seg(0x18u, data + sent, chunk); /* PSH+ACK */
    g_tcp_seq += chunk;
    sent = (uint16_t)(sent + chunk);
  }
  return 1u;
}

int16_t bs_tcp_poll_rx(const uint8_t **out_ptr) {
  uint16_t rlen;
  uint8_t ihl;
  uint16_t ip_tot;
  uint8_t thl;
  const uint8_t *t;
  uint16_t dlen;
  uint8_t flags;
  uint32_t seg_seq;

  if (g_tcp_state != 2u) {
    return -1;
  }
  rlen = cs_poll_frame(g_rx_buf, BS_NET_MTU);
  if (rlen < 14u) {
    return 0;
  }
  if (get_be16(g_rx_buf + 12u) == 0x0806u) {
    handle_arp(g_rx_buf, rlen);
    return 0;
  }
  if (get_be16(g_rx_buf + 12u) != 0x0800u || rlen < 54u || g_rx_buf[23] != 6u) {
    return 0;
  }
  ihl = (uint8_t)((g_rx_buf[14] & 0x0Fu) << 2);
  ip_tot = get_be16(g_rx_buf + 16u);
  if ((uint16_t)(14u + ip_tot) > rlen || ip_tot < (uint16_t)(ihl + 20u)) {
    return 0;
  }
  t = g_rx_buf + 14u + ihl;
  if (memcmp(g_rx_buf + 26u, g_tcp_peer_ip, 4u) != 0 ||
      get_be16(t + 0u) != g_tcp_peer_port ||
      get_be16(t + 2u) != g_tcp_local_port) {
    /* Client-only: silently drop unsolicited packets from other hosts/ports. */
    return 0;
  }
  flags = t[13];
  if ((flags & 0x04u) != 0u) { /* RST */
    g_tcp_state = 0u;
    return -1;
  }
  thl = (uint8_t)((t[12] >> 4) << 2);
  if (ip_tot < (uint16_t)(ihl + thl)) {
    return 0;
  }
  dlen = (uint16_t)(ip_tot - ihl - thl);
  seg_seq = get_be32(t + 4u);

  if (dlen > 0u) {
    if (seg_seq == g_tcp_ack) {
      *out_ptr = t + thl;
      g_tcp_ack += dlen;
      if ((flags & 0x01u) != 0u) { /* FIN with data */
        g_tcp_ack += 1u;
        tcp_send_seg(0x11u, NULL, 0u); /* FIN+ACK */
        g_tcp_state = 0u;
      } else {
        tcp_send_seg(0x10u, NULL, 0u); /* ACK */
      }
      return (int16_t)dlen;
    } else {
      /* Duplicate or out-of-order segment: re-send current ACK. */
      tcp_send_seg(0x10u, NULL, 0u);
      return 0;
    }
  }
  if ((flags & 0x01u) != 0u) { /* FIN */
    g_tcp_ack += 1u;
    tcp_send_seg(0x11u, NULL, 0u); /* FIN+ACK */
    g_tcp_state = 0u;
    return -1;
  }
  return 0;
}

void bs_tcp_close(void) {
  if (g_tcp_state == 2u) {
    tcp_send_seg(0x11u, NULL, 0u); /* FIN+ACK */
    g_tcp_seq += 1u;
  }
  g_tcp_state = 0u;
}

uint8_t bs_tcp_is_connected(void) {
  return (g_tcp_state == 2u) ? 1u : 0u;
}

#endif /* BREADSURF_HOST_TEST */
