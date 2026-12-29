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

#include "breadsurf/dhcp_client.h"

#include <stddef.h>
#include <string.h>

static void put_be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

static uint32_t get_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void init_bootp_header(uint8_t *out, uint32_t xid,
                              const uint8_t mac[6]) {
  memset(out, 0, 240u);
  out[0] = 1u; /* BOOTREQUEST */
  out[1] = 1u; /* Ethernet */
  out[2] = 6u; /* MAC length */
  put_be32(out + 4u, xid);
  out[10] = 0x80u; /* Broadcast flag so routers reply before we hold an IP */
  memcpy(out + 28u, mac, 6u);
  /* RFC 2131 magic cookie: 99.130.83.99 */
  out[236] = 0x63u;
  out[237] = 0x82u;
  out[238] = 0x53u;
  out[239] = 0x63u;
}

uint16_t bs_dhcp_build_discover(uint32_t xid, const uint8_t mac[6],
                                uint8_t *out, uint16_t max_len) {
  uint16_t p = 240u;
  if (mac == NULL || out == NULL || max_len < 260u) {
    return 0u;
  }
  init_bootp_header(out, xid, mac);
  /* Opt 53: DHCPDISCOVER */
  out[p++] = 53u; out[p++] = 1u; out[p++] = BS_DHCP_MSG_DISCOVER;
  /* Opt 55: Parameter Request List (Mask, Router, DNS, NTP, Lease, T1, T2) */
  out[p++] = 55u; out[p++] = 7u;
  out[p++] = 1u; out[p++] = 3u; out[p++] = 6u; out[p++] = 42u;
  out[p++] = 51u; out[p++] = 58u; out[p++] = 59u;
  /* End */
  out[p++] = 255u;
  return p;
}

uint16_t bs_dhcp_build_request(uint32_t xid, const uint8_t mac[6],
                               const uint8_t req_ip[4],
                               const uint8_t server_id[4],
                               uint8_t *out, uint16_t max_len) {
  uint16_t p = 240u;
  if (mac == NULL || req_ip == NULL || server_id == NULL ||
      out == NULL || max_len < 272u) {
    return 0u;
  }
  init_bootp_header(out, xid, mac);
  /* Opt 53: DHCPREQUEST */
  out[p++] = 53u; out[p++] = 1u; out[p++] = BS_DHCP_MSG_REQUEST;
  /* Opt 50: Requested IPv4 address */
  out[p++] = 50u; out[p++] = 4u;
  memcpy(out + p, req_ip, 4u); p += 4u;
  /* Opt 54: Server Identifier */
  out[p++] = 54u; out[p++] = 4u;
  memcpy(out + p, server_id, 4u); p += 4u;
  /* Opt 55: Parameter Request List */
  out[p++] = 55u; out[p++] = 7u;
  out[p++] = 1u; out[p++] = 3u; out[p++] = 6u; out[p++] = 42u;
  out[p++] = 51u; out[p++] = 58u; out[p++] = 59u;
  /* End */
  out[p++] = 255u;
  return p;
}

static uint8_t is_usable_yiaddr(const uint8_t ip[4]) {
  if (ip[0] == 0u && ip[1] == 0u && ip[2] == 0u && ip[3] == 0u) {
    return 0u;
  }
  if (ip[0] == 255u && ip[1] == 255u && ip[2] == 255u && ip[3] == 255u) {
    return 0u;
  }
  return 1u;
}

uint8_t bs_dhcp_parse_reply(const uint8_t *pkt, uint16_t len, uint32_t expect_xid,
                            const uint8_t expect_mac[6], bs_dhcp_reply_t *out) {
  uint16_t p = 240u;
  uint8_t saw_end = 0u;

  if (pkt == NULL || expect_mac == NULL || out == NULL || len < 241u) {
    return 0u;
  }
  if (pkt[0] != 2u || pkt[1] != 1u || pkt[2] != 6u) {
    return 0u;
  }
  if (get_be32(pkt + 4u) != expect_xid) {
    return 0u;
  }
  if (memcmp(pkt + 28u, expect_mac, 6u) != 0) {
    return 0u;
  }
  if (pkt[236] != 0x63u || pkt[237] != 0x82u ||
      pkt[238] != 0x53u || pkt[239] != 0x63u) {
    return 0u;
  }

  memset(out, 0, sizeof(*out));
  memcpy(out->yiaddr, pkt + 16u, 4u);

  while (p < len) {
    uint8_t code = pkt[p++];
    uint8_t olen;
    if (code == 0u) {
      continue;
    }
    if (code == 255u) {
      saw_end = 1u;
      break;
    }
    if (p >= len) {
      return 0u;
    }
    olen = pkt[p++];
    if ((uint32_t)p + olen > len) {
      return 0u; /* Lying option length */
    }
    if (code == 53u && olen == 1u) {
      out->msg_type = pkt[p];
    } else if (code == 1u && olen == 4u) {
      memcpy(out->netmask, pkt + p, 4u);
    } else if (code == 3u && olen >= 4u) {
      memcpy(out->router, pkt + p, 4u);
    } else if (code == 6u && olen >= 4u) {
      memcpy(out->dns, pkt + p, 4u);
    } else if (code == 42u && olen >= 4u) {
      uint8_t b0 = pkt[p];
      if (is_usable_yiaddr(pkt + p) && b0 != 127u && b0 < 224u) {
        memcpy(out->ntp, pkt + p, 4u);
      }
    } else if (code == 51u && olen == 4u) {
      out->lease_sec = get_be32(pkt + p);
    } else if (code == 54u && olen == 4u) {
      memcpy(out->server_id, pkt + p, 4u);
    } else if (code == 58u && olen == 4u) {
      out->t1_sec = get_be32(pkt + p);
    } else if (code == 59u && olen == 4u) {
      out->t2_sec = get_be32(pkt + p);
    }
    p = (uint16_t)(p + olen);
  }

  (void)saw_end;
  if (out->msg_type == BS_DHCP_MSG_NAK) {
    return 1u;
  }
  /* Explicitly ignore DHCPFORCERENEW (9) and anything other than OFFER/ACK. */
  if (out->msg_type != BS_DHCP_MSG_OFFER && out->msg_type != BS_DHCP_MSG_ACK) {
    return 0u;
  }
  if (!is_usable_yiaddr(out->yiaddr)) {
    return 0u;
  }
  if (out->lease_sec == 0u) {
    out->lease_sec = 3600u;
  } else if (out->lease_sec < BS_DHCP_MIN_LEASE_SEC) {
    out->lease_sec = BS_DHCP_MIN_LEASE_SEC;
  } else if (out->lease_sec > BS_DHCP_MAX_LEASE_SEC) {
    out->lease_sec = BS_DHCP_MAX_LEASE_SEC;
  }
  if (out->t1_sec == 0u || out->t1_sec >= out->lease_sec) {
    out->t1_sec = out->lease_sec >> 1;
  }
  if (out->t2_sec == 0u || out->t2_sec <= out->t1_sec ||
      out->t2_sec >= out->lease_sec) {
    out->t2_sec = out->lease_sec - (out->lease_sec >> 3);
  }
  return 1u;
}
