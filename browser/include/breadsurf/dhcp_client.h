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
 * @file dhcp_client.h
 * @brief Clean-room RFC 2131 DHCP client packet builder & hardened parser
 *        linked ONLY into standalone DHCP.PRG (zero bytes in BREADSURF.PRG).
 *
 * Explicitly omits RFC 3203 DHCPFORCERENEW (type 9) to avoid costly HMAC-MD5
 * on 6510 CPUs and unauthenticated DoS renewal spoofing.
 */

#ifndef BREADSURF_DHCP_CLIENT_H
#define BREADSURF_DHCP_CLIENT_H

#include <stdint.h>

#define BS_DHCP_MSG_DISCOVER 1u
#define BS_DHCP_MSG_OFFER    2u
#define BS_DHCP_MSG_REQUEST  3u
#define BS_DHCP_MSG_ACK      5u
#define BS_DHCP_MSG_NAK      6u

#define BS_DHCP_MIN_LEASE_SEC 60u
#define BS_DHCP_MAX_LEASE_SEC 604800u /* 7 days */

/** @brief Validated fields parsed from a DHCPOFFER / DHCPACK / DHCPNAK. */
typedef struct {
  uint8_t msg_type;
  uint8_t yiaddr[4];
  uint8_t netmask[4];
  uint8_t router[4];
  uint8_t dns[4];
  uint8_t ntp[4]; /**< RFC 2132 Option 42 NTP server IPv4 (0.0.0.0 if absent). */
  uint8_t server_id[4];
  uint32_t lease_sec;
  uint32_t t1_sec;
  uint32_t t2_sec;
} bs_dhcp_reply_t;

/** @brief Build an RFC 2131 DHCPDISCOVER message into @p out. Returns length or 0. */
uint16_t bs_dhcp_build_discover(uint32_t xid, const uint8_t mac[6],
                                uint8_t *out, uint16_t max_len);

/** @brief Build an RFC 2131 DHCPREQUEST message into @p out. Returns length or 0. */
uint16_t bs_dhcp_build_request(uint32_t xid, const uint8_t mac[6],
                               const uint8_t req_ip[4],
                               const uint8_t server_id[4],
                               uint8_t *out, uint16_t max_len);

/**
 * @brief Parse & validate a BOOTREPLY DHCP packet (BTM-002 hardened).
 *
 * Rejects truncated packets, wrong op/htype/hlen, mismatched XID or MAC,
 * bad magic cookie, overflowing TLV lengths, DHCPFORCERENEW (type 9), and
 * invalid 0.0.0.0 / 255.255.255.255 yiaddr on OFFER/ACK.
 *
 * @return 1 on valid OFFER/ACK/NAK, 0 on rejected/ignored packet.
 */
uint8_t bs_dhcp_parse_reply(const uint8_t *pkt, uint16_t len, uint32_t expect_xid,
                            const uint8_t expect_mac[6], bs_dhcp_reply_t *out);

#endif /* BREADSURF_DHCP_CLIENT_H */
