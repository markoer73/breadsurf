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
 * @file bs_net_cnp.h
 * @brief Clean-room Commodore Network Protocol (CNP) client transport for
 *        BreadSurf 64/128 and C64 OS (4-byte header multiplexed TCP sockets,
 *        zero IPv4/ARP/UDP/DNS/TCP stack overhead, BTM-002 hardened).
 */

#ifndef BREADSURF_BS_NET_CNP_H
#define BREADSURF_BS_NET_CNP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Events returned by bs_cnp_poll(). */
typedef enum {
  BS_CNP_EV_NONE = 0,
  BS_CNP_EV_PONG = 1,
  BS_CNP_EV_ACK = 2,
  BS_CNP_EV_NAK = 3,
  BS_CNP_EV_CLOSE = 4,
  BS_CNP_EV_TIME = 5,
  BS_CNP_EV_DATA = 6
} bs_cnp_event_t;

/** @brief Byte transmit callback (returns 1 on success, 0 on error). */
typedef uint8_t (*bs_cnp_tx_fn)(void *ctx, uint8_t byte);

/** @brief Non-blocking byte receive callback (returns 1 if byte read, 0 if empty). */
typedef uint8_t (*bs_cnp_rx_fn)(void *ctx, uint8_t *out_byte);

/** @brief Lightweight CNP framing client state (fits in ~280 B RAM). */
typedef struct {
  bs_cnp_tx_fn tx;
  bs_cnp_rx_fn rx;
  void *ctx;
  uint8_t petscii_upper; /**< 1 = emit PETSCII $4F/$44/$43, 0 = ASCII 'o'/'d'/'c'. */
  uint8_t state;
  uint8_t cur_type;
  uint8_t cur_port;
  uint8_t cur_csum;
  uint16_t cur_expected;
  uint16_t cur_pos;
  uint8_t payload[256];
} bs_cnp_client_t;

/** @brief Compute 8-bit XOR checksum over @p data[0..len-1]. */
uint8_t bs_cnp_xor_csum(const uint8_t *data, uint16_t len);

/** @brief Initialize a CNP client transport over pluggable byte I/O callbacks. */
void bs_cnp_init(bs_cnp_client_t *c, bs_cnp_tx_fn tx, bs_cnp_rx_fn rx,
                 void *ctx, uint8_t petscii_upper);

/** @brief Transmit a 1-byte CNP keep-alive ping ('+'). */
uint8_t bs_cnp_ping(bs_cnp_client_t *c);

/**
 * @brief Open virtual outbound TCP socket @p cnp_port to "@p host:@p tcp_port".
 *
 * Rejects control characters, whitespace, empty/oversized hosts, and port 0.
 * Returns 1 if the pt_open frame was transmitted, 0 on validation/tx failure.
 */
uint8_t bs_cnp_open(bs_cnp_client_t *c, uint8_t cnp_port,
                    const char *host, uint16_t tcp_port);

/**
 * @brief Stream @p data[0..len-1] on @p cnp_port in <=256-byte CNP pt_data frames.
 *
 * Returns 1 on success, 0 on tx error.
 */
uint8_t bs_cnp_send(bs_cnp_client_t *c, uint8_t cnp_port,
                    const uint8_t *data, uint16_t len);

/** @brief Close virtual socket @p cnp_port (2-byte pt_close frame). */
uint8_t bs_cnp_close(bs_cnp_client_t *c, uint8_t cnp_port);

/**
 * @brief Poll incoming bytes from @p c->rx until one complete CNP event arrives
 *        or the input stream drains.
 *
 * Corrupt payload checksums automatically transmit pt_nak ('n') and are dropped.
 */
bs_cnp_event_t bs_cnp_poll(bs_cnp_client_t *c, uint8_t *out_port,
                           uint8_t *out_buf, uint16_t max_len,
                           uint16_t *out_len);

/**
 * @brief Extract Unix UTC epoch from an HTTP response "Date:" header line.
 *
 * Provides UTC wall-clock sync over TCP-only CNP links where UDP/123 SNTP is
 * unavailable. Rejects dates prior to 2020-01-01 (anti-rollback).
 *
 * @return 1 if a valid Date header was parsed into @p out_epoch, 0 otherwise.
 */
uint8_t bs_cnp_parse_http_date_header(const char *headers, uint16_t len,
                                      uint32_t *out_epoch);

#ifdef __cplusplus
}
#endif

#endif /* BREADSURF_BS_NET_CNP_H */
