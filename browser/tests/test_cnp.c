/*
 * BreadSurf 64 - Host C99 Unit & Abuse Tests for Clean-Room CNP Transport
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/bs_net_cnp.h"

#include <stdio.h>
#include <string.h>

typedef struct {
  uint8_t tx_buf[1024];
  uint16_t tx_len;
  uint8_t rx_buf[1024];
  uint16_t rx_len;
  uint16_t rx_pos;
} mock_pipe_t;

static uint8_t mock_tx(void *ctx, uint8_t b) {
  mock_pipe_t *p = (mock_pipe_t *)ctx;
  if (p->tx_len >= sizeof(p->tx_buf)) return 0u;
  p->tx_buf[p->tx_len++] = b;
  return 1u;
}

static uint8_t mock_rx(void *ctx, uint8_t *out) {
  mock_pipe_t *p = (mock_pipe_t *)ctx;
  if (p->rx_pos >= p->rx_len) return 0u;
  *out = p->rx_buf[p->rx_pos++];
  return 1u;
}

int run_cnp_tests(void) {
  mock_pipe_t pipe;
  bs_cnp_client_t cli;
  uint8_t port = 0u;
  uint8_t buf[300];
  uint16_t n = 0u;

  /* 1. Abuse: hostile hosts & port 0 fail closed with zero bytes emitted. */
  memset(&pipe, 0, sizeof(pipe));
  bs_cnp_init(&cli, mock_tx, mock_rx, &pipe, 0u);
  if (bs_cnp_open(&cli, 1u, "", 80u) != 0u) return 1;
  if (bs_cnp_open(&cli, 1u, "example.com", 0u) != 0u) return 2;
  if (bs_cnp_open(&cli, 1u, "evil\r\n.com", 80u) != 0u) return 3;
  if (bs_cnp_open(&cli, 1u, "host:80", 80u) != 0u) return 4;
  if (pipe.tx_len != 0u) return 5;

  /* 2. PETSCII pt_open + 256-byte pt_data framing (dsiz == 0). */
  memset(&pipe, 0, sizeof(pipe));
  bs_cnp_init(&cli, mock_tx, mock_rx, &pipe, 1u);
  if (bs_cnp_open(&cli, 0x09u, "c64ermu.com", 80u) != 1u) return 6;
  if (pipe.tx_buf[0] != 0x4Fu || pipe.tx_buf[1] != 0x09u) return 7;
  if (pipe.tx_buf[2] != 15u) return 8; /* "c64ermu.com:80\0" = 15 bytes */
  if (pipe.tx_buf[3] != bs_cnp_xor_csum(pipe.tx_buf + 4, 15u)) return 9;

  memset(buf, 'Z', 256u);
  pipe.tx_len = 0u;
  if (bs_cnp_send(&cli, 0x09u, buf, 256u) != 1u) return 10;
  if (pipe.tx_len != 260u || pipe.tx_buf[0] != 0x44u || pipe.tx_buf[2] != 0u) return 11;
  if (pipe.tx_buf[3] != 0u) return 12; /* XOR of 256 identical bytes is 0 */

  /* 3. Abuse: corrupt incoming payload checksum sends pt_nak ('N') and drops frame. */
  memset(&pipe, 0, sizeof(pipe));
  bs_cnp_init(&cli, mock_tx, mock_rx, &pipe, 1u);
  pipe.rx_buf[0] = 0x44u; /* 'D' */
  pipe.rx_buf[1] = 0x03u;
  pipe.rx_buf[2] = 0x02u;
  pipe.rx_buf[3] = (uint8_t)('A' ^ 'B' ^ 0xFFu); /* bad csum */
  pipe.rx_buf[4] = 'A';
  pipe.rx_buf[5] = 'B';
  pipe.rx_len = 6u;
  if (bs_cnp_poll(&cli, &port, buf, sizeof(buf), &n) != BS_CNP_EV_NONE) return 13;
  if (pipe.tx_len != 2u || pipe.tx_buf[0] != 0x4Eu || pipe.tx_buf[1] != 0x03u) return 14;

  /* 4. Valid HTTP Date: header UTC clock sync + anti-rollback rejection. */
  {
    const char *good_hdr =
        "HTTP/1.0 200 OK\r\nDate: Mon, 28 Dec 2026 15:42:00 GMT\r\n\r\n";
    const char *old_hdr =
        "HTTP/1.0 200 OK\r\nDate: Fri, 01 Jan 2010 00:00:00 GMT\r\n\r\n";
    uint32_t epoch = 0u;
    if (!bs_cnp_parse_http_date_header(good_hdr, (uint16_t)strlen(good_hdr), &epoch)) return 15;
    if (epoch != 1798472520u) return 16;
    if (bs_cnp_parse_http_date_header(old_hdr, (uint16_t)strlen(old_hdr), &epoch)) return 17;
  }

  printf("test_cnp: PASS\n");
  return 0;
}
