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

#include "breadsurf/bs_net_cnp.h"
#include "breadsurf/ntp_client.h"

#include <stddef.h>
#include <string.h>

enum {
  CNP_ST_TYPE = 0,
  CNP_ST_PORT = 1,
  CNP_ST_SIZE = 2,
  CNP_ST_CSUM = 3,
  CNP_ST_DATA = 4
};

uint8_t bs_cnp_xor_csum(const uint8_t *data, uint16_t len) {
  uint8_t x = 0u;
  uint16_t i;
  for (i = 0u; i < len; ++i) {
    x ^= data[i];
  }
  return x;
}

static uint8_t cnp_wire_type(const bs_cnp_client_t *c, uint8_t ascii_lower) {
  if (c->petscii_upper && ascii_lower >= 'a' && ascii_lower <= 'z') {
    return (uint8_t)(ascii_lower - 0x20u);
  }
  return ascii_lower;
}

static uint8_t cnp_norm_lower(uint8_t b) {
  if (b >= 0x41u && b <= 0x5Au) {
    return (uint8_t)(b + 0x20u);
  }
  return b;
}

static uint8_t cnp_tx_ctrl(bs_cnp_client_t *c, uint8_t ascii_lower,
                           uint8_t port) {
  if (!c || !c->tx) {
    return 0u;
  }
  return (c->tx(c->ctx, cnp_wire_type(c, ascii_lower)) &&
          c->tx(c->ctx, port))
             ? 1u
             : 0u;
}

static uint8_t cnp_tx_framed(bs_cnp_client_t *c, uint8_t ascii_lower,
                             uint8_t port, const uint8_t *data, uint16_t len) {
  uint8_t dsiz;
  uint8_t csum;
  uint16_t i;
  if (!c || !c->tx || !data || len == 0u || len > 256u) {
    return 0u;
  }
  dsiz = (len == 256u) ? 0u : (uint8_t)len;
  csum = bs_cnp_xor_csum(data, len);
  if (!c->tx(c->ctx, cnp_wire_type(c, ascii_lower)) ||
      !c->tx(c->ctx, port) ||
      !c->tx(c->ctx, dsiz) ||
      !c->tx(c->ctx, csum)) {
    return 0u;
  }
  for (i = 0u; i < len; ++i) {
    if (!c->tx(c->ctx, data[i])) {
      return 0u;
    }
  }
  return 1u;
}

void bs_cnp_init(bs_cnp_client_t *c, bs_cnp_tx_fn tx, bs_cnp_rx_fn rx,
                 void *ctx, uint8_t petscii_upper) {
  if (!c) {
    return;
  }
  memset(c, 0, sizeof(*c));
  c->tx = tx;
  c->rx = rx;
  c->ctx = ctx;
  c->petscii_upper = petscii_upper ? 1u : 0u;
}

uint8_t bs_cnp_ping(bs_cnp_client_t *c) {
  return (c && c->tx) ? c->tx(c->ctx, (uint8_t)'+') : 0u;
}

/* Zero-divlib decimal u16 formatter for 6502 size efficiency. */
static uint8_t fmt_u16(uint16_t v, uint8_t *dst) {
  static const uint16_t kPow[5] = {10000u, 1000u, 100u, 10u, 1u};
  uint8_t n = 0u;
  uint8_t started = 0u;
  uint8_t i;
  for (i = 0u; i < 5u; ++i) {
    uint8_t d = 0u;
    while (v >= kPow[i]) {
      v = (uint16_t)(v - kPow[i]);
      ++d;
    }
    if (d != 0u || started || i == 4u) {
      dst[n++] = (uint8_t)('0' + d);
      started = 1u;
    }
  }
  return n;
}

uint8_t bs_cnp_open(bs_cnp_client_t *c, uint8_t cnp_port,
                    const char *host, uint16_t tcp_port) {
  uint8_t target[256];
  uint16_t n = 0u;
  if (!c || !host || tcp_port == 0u) {
    return 0u;
  }
  while (host[n] != '\0') {
    uint8_t ch = (uint8_t)host[n];
    if (n >= 240u || ch < 0x21u || ch >= 0x7Fu || ch == ':') {
      return 0u;
    }
    target[n++] = ch;
  }
  if (n == 0u) {
    return 0u;
  }
  target[n++] = (uint8_t)':';
  n = (uint16_t)(n + fmt_u16(tcp_port, target + n));
  target[n++] = 0u; /* NUL-terminated per C64 OS pt_open spec */
  return cnp_tx_framed(c, (uint8_t)'o', cnp_port, target, n);
}

uint8_t bs_cnp_send(bs_cnp_client_t *c, uint8_t cnp_port,
                    const uint8_t *data, uint16_t len) {
  uint16_t off = 0u;
  if (!c || (!data && len > 0u)) {
    return 0u;
  }
  while (off < len) {
    uint16_t chunk = (uint16_t)(len - off);
    if (chunk > 256u) {
      chunk = 256u;
    }
    if (!cnp_tx_framed(c, (uint8_t)'d', cnp_port, data + off, chunk)) {
      return 0u;
    }
    off = (uint16_t)(off + chunk);
  }
  return 1u;
}

uint8_t bs_cnp_close(bs_cnp_client_t *c, uint8_t cnp_port) {
  return cnp_tx_ctrl(c, (uint8_t)'c', cnp_port);
}

bs_cnp_event_t bs_cnp_poll(bs_cnp_client_t *c, uint8_t *out_port,
                           uint8_t *out_buf, uint16_t max_len,
                           uint16_t *out_len) {
  uint8_t b;
  if (out_len) {
    *out_len = 0u;
  }
  if (!c || !c->rx) {
    return BS_CNP_EV_NONE;
  }

  while (c->rx(c->ctx, &b)) {
    switch (c->state) {
      case CNP_ST_TYPE: {
        uint8_t low;
        if (b == (uint8_t)'-') {
          return BS_CNP_EV_PONG;
        }
        if (b == (uint8_t)'+') {
          if (c->tx) {
            (void)c->tx(c->ctx, (uint8_t)'-');
          }
          break;
        }
        low = cnp_norm_lower(b);
        if (low == 'a' || low == 'n' || low == 'c' || low == 't' || low == 'd') {
          c->cur_type = low;
          c->state = CNP_ST_PORT;
        }
        break;
      }

      case CNP_ST_PORT:
        c->cur_port = b;
        if (c->cur_type == 'd') {
          c->state = CNP_ST_SIZE;
        } else {
          uint8_t t = c->cur_type;
          c->state = CNP_ST_TYPE;
          if (out_port) {
            *out_port = c->cur_port;
          }
          if (t == 'a') return BS_CNP_EV_ACK;
          if (t == 'n') return BS_CNP_EV_NAK;
          if (t == 'c') return BS_CNP_EV_CLOSE;
          if (t == 't') return BS_CNP_EV_TIME;
        }
        break;

      case CNP_ST_SIZE:
        c->cur_expected = (b == 0u) ? 256u : (uint16_t)b;
        c->state = CNP_ST_CSUM;
        break;

      case CNP_ST_CSUM:
        c->cur_csum = b;
        c->cur_pos = 0u;
        c->state = CNP_ST_DATA;
        break;

      case CNP_ST_DATA:
        c->payload[c->cur_pos++] = b;
        if (c->cur_pos == c->cur_expected) {
          uint8_t calc = bs_cnp_xor_csum(c->payload, c->cur_expected);
          c->state = CNP_ST_TYPE;
          if (calc != c->cur_csum) {
            /* BTM-002: drop corrupt payload and send pt_nak. */
            (void)cnp_tx_ctrl(c, (uint8_t)'n', c->cur_port);
            break;
          }
          if (out_port) {
            *out_port = c->cur_port;
          }
          if (out_buf && max_len > 0u) {
            uint16_t copy_n = c->cur_expected;
            if (copy_n > max_len) {
              copy_n = max_len;
            }
            memcpy(out_buf, c->payload, copy_n);
            if (out_len) {
              *out_len = copy_n;
            }
          }
          return BS_CNP_EV_DATA;
        }
        break;

      default:
        c->state = CNP_ST_TYPE;
        break;
    }
  }
  return BS_CNP_EV_NONE;
}

static uint8_t match_date_hdr_ci(const char *p, uint16_t rem) {
  static const char kDate[5] = {'d', 'a', 't', 'e', ':'};
  uint8_t i;
  if (rem < 5u) {
    return 0u;
  }
  for (i = 0u; i < 5u; ++i) {
    uint8_t c = (uint8_t)p[i];
    if (c >= 'A' && c <= 'Z') {
      c = (uint8_t)(c + 0x20u);
    }
    if (c != (uint8_t)kDate[i]) {
      return 0u;
    }
  }
  return 1u;
}

uint8_t bs_cnp_parse_http_date_header(const char *headers, uint16_t len,
                                      uint32_t *out_epoch) {
  uint16_t i = 0u;
  if (!headers || len < 10u || !out_epoch) {
    return 0u;
  }
  while (i < len) {
    uint16_t line_start = i;
    uint16_t line_end = i;
    while (line_end < len && headers[line_end] != '\r' &&
           headers[line_end] != '\n') {
      ++line_end;
    }
    if (match_date_hdr_ci(headers + line_start, (uint16_t)(line_end - line_start))) {
      uint16_t val_start = (uint16_t)(line_start + 5u);
      uint16_t val_len;
      uint32_t epoch = 0u;
      while (val_start < line_end && headers[val_start] == ' ') {
        ++val_start;
      }
      val_len = (uint16_t)(line_end - val_start);
      if (val_len > 0u && val_len <= 64u &&
          bs_ntp_parse_http_date(headers + val_start, (uint8_t)val_len,
                                 &epoch) != 0u &&
          epoch >= 1735689600UL) {
        *out_epoch = epoch;
        return 1u;
      }
      return 0u;
    }
    i = line_end;
    if (i < len && headers[i] == '\r') ++i;
    if (i < len && headers[i] == '\n') ++i;
  }
  return 0u;
}
