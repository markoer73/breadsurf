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
 * @file net_ip.h
 * @brief Clean-room client-only CS8900A Ethernet + ARP/IPv4/ICMP/UDP-DNS/TCP
 *        micro-stack and PETSCII/ASCII wire translation.
 *
 * Strictly client-only (zero listening sockets). Compatible with real C64
 * RR-Net / TFE / 64NIC+ hardware at $DE00 and SLIRP/RetroNetProxy networks
 * (default 10.0.2.15/24, gateway 10.0.2.2, DNS 10.0.2.3).
 */

#ifndef BREADSURF_NET_IP_H
#define BREADSURF_NET_IP_H

#include <stdint.h>

/** @brief Maximum Ethernet frame payload buffer (handles MSS 512 cleanly). */
#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
#define BS_NET_MTU 512u
#else
#define BS_NET_MTU 600u
#endif

/** @brief Advertised TCP MSS/window guaranteed to fit inside BS_NET_MTU (14 Eth + 20 IP + 20 TCP + 6 margin). */
#define BS_TCP_MSS ((BS_NET_MTU > 572u) ? 512u : (uint16_t)(BS_NET_MTU - 60u))

/** @brief Detected network hardware backend (CS8900A Ethernet or SwiftLink SLIP). */
typedef enum {
  BS_NIC_NONE = 0,
  BS_NIC_RRNET = 1,
  BS_NIC_TFE = 2,
  BS_NIC_SLIP = 3
} bs_nic_type_t;

/** @brief Runtime IPv4 / proxy / NIC base configuration. */
typedef struct {
  uint8_t ip[4];
  uint8_t netmask[4];
  uint8_t gateway[4];
  uint8_t dns[4];
  uint8_t proxy_ip[4];
  uint16_t proxy_port;
  uint16_t nic_base; /**< 0 = auto, or $DE00/$DE10/$DF00/$DF80. */
} bs_net_cfg_t;

/** @brief Streaming RFC 1055 SLIP frame decoder state. */
typedef struct {
  uint8_t *buf;
  uint16_t max_len;
  uint16_t len;
  uint8_t in_esc;
  uint8_t drop_frame;
} bs_slip_rx_t;

/** @brief Return 1 if byte is a C64 PETSCII charset/case-switch control code. */
uint8_t bs_is_case_switch_char(uint8_t ch);

/** @brief Convert a single C64 PETSCII byte to wire ASCII. */
uint8_t bs_petscii_to_ascii(uint8_t ch);

/** @brief Convert a single wire ASCII byte to C64 PETSCII (lowercase mode). */
uint8_t bs_ascii_to_petscii(uint8_t ch);

/**
 * @brief Copy C string into wire ASCII buffer (converts PETSCII on __CC65__).
 */
void bs_str_to_ascii(const char *src, char *dst, uint8_t max_len);

/** @brief Compute standard RFC 1071 16-bit one's-complement Internet checksum. */
uint16_t bs_net_checksum(const uint8_t *buf, uint16_t len);

/** @brief Parse an ASCII dotted-quad IPv4 literal ("a.b.c.d") into 4 bytes. */
uint8_t bs_net_parse_ipv4(const char *ascii_host, uint8_t out_ip[4]);

/**
 * @brief Build an RFC 1035 DNS Type-A / Class-IN query packet.
 *
 * @return Query packet length in bytes, or 0 if hostname is invalid/too long.
 */
uint16_t bs_dns_build_query(const char *ascii_host, uint16_t txid,
                            uint8_t *out_buf, uint16_t max_len);

/**
 * @brief Parse an RFC 1035 DNS response for the first IPv4 A record.
 *
 * Hardened against truncated packets and cyclic/out-of-bounds compression
 * pointers (max 8 pointer jumps).
 *
 * @return 1 if an IPv4 A record matching @p expect_txid was extracted, 0 else.
 */
uint8_t bs_dns_parse_response(const uint8_t *pkt, uint16_t pkt_len,
                              uint16_t expect_txid, uint8_t out_ip[4]);

/** @brief Encode an IPv4 packet with RFC 1055 SLIP framing (leading & trailing END). */
uint16_t bs_slip_encode(const uint8_t *ip_pkt, uint16_t ip_len,
                        uint8_t *out_buf, uint16_t out_max);

/** @brief Initialize streaming RFC 1055 SLIP decoder targeting @p out_buf. */
void bs_slip_rx_init(bs_slip_rx_t *rx, uint8_t *out_buf, uint16_t max_len);

/**
 * @brief Feed one serial byte into the hardened RFC 1055 SLIP decoder.
 *
 * Drops frames with invalid escapes, dangling ESC before END, oversized
 * payloads, or <20-byte / non-IPv4 headers, resynchronizing on next END (0xC0).
 *
 * @return Completed IPv4 packet length in bytes (>0), or 0 while accumulating.
 */
uint16_t bs_slip_rx_feed(bs_slip_rx_t *rx, uint8_t byte);

/** @brief Update runtime IPv4 / gateway / DNS / proxy / NIC base configuration. */
void bs_net_set_config(const bs_net_cfg_t *cfg);

/** @brief Copy active runtime network configuration into @p out. */
void bs_net_get_config(bs_net_cfg_t *out);

/** @brief Return read-only pointer to active runtime network configuration. */
const bs_net_cfg_t *bs_net_config_ptr(void);

/** @brief Return pointer to BreadSurf's 6-byte Ethernet MAC address. */
const uint8_t *bs_net_mac(void);

/** @brief Detect and initialize CS8900A ($DE00/$DE10/$DF00/$DF80) or SwiftLink SLIP. */
bs_nic_type_t bs_net_init(void);

/** @brief Return the detected NIC type without re-probing hardware. */
bs_nic_type_t bs_net_nic_type(void);

/** @brief Cooperative non-blocking status returned by DNS/TCP poll steps. */
typedef enum {
  BS_NET_PENDING = 0,
  BS_NET_OK = 1,
  BS_NET_FAIL = 2
} bs_net_status_t;

#ifndef BREADSURF_HOST_TEST
/** @brief Send 1-packet ARP request for configured gateway; returns 1 if alive. */
uint8_t bs_net_arp_probe_gateway(void);

/** @brief Broadcast a raw DHCP payload over UDP 68->67 (0.0.0.0 -> 255.255.255.255). */
void bs_net_send_dhcp(const uint8_t *payload, uint16_t len);

/** @brief Non-blocking poll for UDP 67->68 DHCP reply payload. Returns length or 0. */
uint16_t bs_net_poll_dhcp(uint8_t *out_buf, uint16_t max_len);

/** @brief Send one client UDP datagram (DHCP.PRG SNTPv4 sync). */
void bs_net_send_udp(const uint8_t dst_ip[4], uint16_t src_port,
                     uint16_t dst_port, const uint8_t *payload, uint16_t len);

/** @brief Non-blocking poll for UDP reply matching exact server IP & ports. */
uint16_t bs_net_poll_udp(const uint8_t expect_ip[4], uint16_t expect_src_port,
                         uint16_t expect_dst_port, uint8_t *out_buf,
                         uint16_t max_len);

/** @brief Begin non-blocking resolution of @p ascii_host (must stay live until poll completes). */
void bs_net_resolve_start(const char *ascii_host);

/** @brief Advance non-blocking ARP/DNS resolution by one cooperative frame step. */
bs_net_status_t bs_net_resolve_poll(uint8_t out_ip[4]);

/** @brief Begin non-blocking client-only TCP connection to @p ip:@p port. */
void bs_tcp_connect_start(const uint8_t ip[4], uint16_t port);

/** @brief Advance non-blocking ARP/TCP handshake by one cooperative frame step. */
bs_net_status_t bs_tcp_connect_poll(void);

/** @brief Abort any in-flight ARP/DNS/TCP connect or established TCP session. */
void bs_net_op_abort(void);

/** @brief Send payload bytes over the active TCP connection. */
uint8_t bs_tcp_send(const uint8_t *data, uint16_t len);

/**
 * @brief Non-blocking poll of NIC and active TCP stream.
 *
 * @return >0 bytes received into @p out_buf, 0 if no data ready yet,
 *         -1 if peer closed or reset the connection.
 */
/**
 * @brief Non-blocking zero-copy TCP receive returning a pointer into the
 *        driver's RX frame buffer (valid until the next poll/send call).
 */
int16_t bs_tcp_poll_rx(const uint8_t **out_ptr);

/** @brief Gracefully close the active TCP connection. */
void bs_tcp_close(void);

/** @brief Return 1 if the client TCP socket is currently ESTABLISHED. */
uint8_t bs_tcp_is_connected(void);
#endif

#endif /* BREADSURF_NET_IP_H */
