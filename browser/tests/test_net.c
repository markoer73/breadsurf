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
#include "breadsurf/web_client.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define EXPECT_TRUE(cond, msg)                                                 \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "  [FAIL] test_net: %s (line %d)\n", (msg), __LINE__);   \
      ++g_failures;                                                            \
    }                                                                          \
  } while (0)

#define EXPECT_EQ_U16(a, b, msg)                                               \
  do {                                                                         \
    if ((uint16_t)(a) != (uint16_t)(b)) {                                      \
      fprintf(stderr, "  [FAIL] test_net: %s: got %u expected %u (line %d)\n", \
              (msg), (unsigned)(a), (unsigned)(b), __LINE__);                  \
      ++g_failures;                                                            \
    }                                                                          \
  } while (0)

static void test_petscii_ascii_conversion(void) {
  EXPECT_EQ_U16(bs_petscii_to_ascii(0x41u), 'a', "PETSCII $41 -> ASCII 'a'");
  EXPECT_EQ_U16(bs_petscii_to_ascii(0x5Au), 'z', "PETSCII $5A -> ASCII 'z'");
  EXPECT_EQ_U16(bs_petscii_to_ascii(0xC1u), 'A', "PETSCII $C1 -> ASCII 'A'");
  EXPECT_EQ_U16(bs_petscii_to_ascii(0xDAu), 'Z', "PETSCII $DA -> ASCII 'Z'");
  EXPECT_EQ_U16(bs_petscii_to_ascii(0x30u), '0', "PETSCII '0' -> ASCII '0'");

  EXPECT_EQ_U16(bs_ascii_to_petscii('a'), 0x41u, "ASCII 'a' -> PETSCII $41");
  EXPECT_EQ_U16(bs_ascii_to_petscii('z'), 0x5Au, "ASCII 'z' -> PETSCII $5A");
  EXPECT_EQ_U16(bs_ascii_to_petscii('A'), 0xC1u, "ASCII 'A' -> PETSCII $C1");
  EXPECT_EQ_U16(bs_ascii_to_petscii('Z'), 0xDAu, "ASCII 'Z' -> PETSCII $DA");

  /* Security: charset-switch PETSCII controls must never pass through. */
  EXPECT_TRUE(bs_is_case_switch_char(0x08u), "$08 is case lock");
  EXPECT_TRUE(bs_is_case_switch_char(0x09u), "$09 is case unlock");
  EXPECT_TRUE(bs_is_case_switch_char(0x0Eu), "$0E is lowercase switch");
  EXPECT_TRUE(bs_is_case_switch_char(0x8Eu), "$8E is uppercase switch");
  EXPECT_TRUE(!bs_is_case_switch_char('A'), "'A' is not a case switch");
}

static void test_checksum_and_ipv4_parse(void) {
  /* RFC 1071 sample IPv4 header (checksum at bytes 10..11 zeroed -> 0xB861). */
  static const uint8_t hdr[20] = {
      0x45, 0x00, 0x00, 0x73, 0x00, 0x00, 0x40, 0x00, 0x40, 0x11,
      0x00, 0x00, 0xC0, 0xA8, 0x00, 0x01, 0xC0, 0xA8, 0x00, 0xC7};
  uint8_t ip[4];

  EXPECT_EQ_U16(bs_net_checksum(hdr, 20u), 0xB861u, "RFC 1071 checksum vector");
  {
    static const uint8_t odd1[1] = {0xABu};
    static const uint8_t odd3[3] = {0xFFu, 0xFFu, 0x01u};
    static const uint8_t wrap4[4] = {0xFFu, 0xFFu, 0x00u, 0x01u};
    EXPECT_EQ_U16(bs_net_checksum(odd1, 0u), 0xFFFFu, "RFC 1071 0-byte checksum");
    EXPECT_EQ_U16(bs_net_checksum(odd1, 1u), (uint16_t)(~0xAB00u),
                  "RFC 1071 1-byte odd checksum");
    EXPECT_EQ_U16(bs_net_checksum(odd3, 3u), (uint16_t)(~0x0100u),
                  "RFC 1071 3-byte carry-wrap checksum");
    EXPECT_EQ_U16(bs_net_checksum(wrap4, 4u), (uint16_t)(~0x0001u),
                  "RFC 1071 4-byte 0xFFFF+1 fold checksum");
  }
  EXPECT_TRUE(bs_net_parse_ipv4("10.0.2.2", ip), "Parse 10.0.2.2");
  EXPECT_TRUE(ip[0] == 10u && ip[1] == 0u && ip[2] == 2u && ip[3] == 2u,
              "Parsed 10.0.2.2 octets");
  EXPECT_TRUE(!bs_net_parse_ipv4("wikipedia.org", ip), "Reject hostname");
  EXPECT_TRUE(!bs_net_parse_ipv4("256.0.0.1", ip), "Reject octet > 255");
  EXPECT_TRUE(!bs_net_parse_ipv4("1.2.3", ip), "Reject 3 octets");
}

static void test_dns_query_and_security(void) {
  uint8_t q[128];
  uint16_t qlen;
  uint8_t ip[4];

  /* Valid DNS response for example.com -> 93.184.216.34 with pointer 0xC00C. */
  static const uint8_t valid_resp[] = {
      0x12, 0x34, 0x81, 0x80, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
      0x07, 'e',  'x',  'a',  'm',  'p',  'l',  'e',  0x03, 'c',  'o',  'm',
      0x00, 0x00, 0x01, 0x00, 0x01,
      0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x3C, 0x00, 0x04,
      93,   184,  216,  34};

  /* STRIDE Abuse Case: cyclic compression pointer 0xC0 0x0C pointing to self! */
  static const uint8_t cyclic_resp[] = {
      0x12, 0x34, 0x81, 0x80, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
      0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01,
      0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x3C, 0x00, 0x04,
      1,    2,    3,    4};

  /* STRIDE Abuse Case: out-of-bounds compression pointer 0xC0 0xFF. */
  static const uint8_t oob_resp[] = {
      0x12, 0x34, 0x81, 0x80, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
      0xC0, 0xFF, 0x00, 0x01, 0x00, 0x01};

  qlen = bs_dns_build_query("wikipedia.org", 0x1234u, q, sizeof(q));
  EXPECT_TRUE(qlen > 20u, "DNS query built");
  EXPECT_EQ_U16(q[0], 0x12u, "DNS TXID hi");
  EXPECT_EQ_U16(q[1], 0x34u, "DNS TXID lo");
  EXPECT_EQ_U16(q[12], 9u, "DNS first label len 9 ('wikipedia')");

  EXPECT_TRUE(bs_dns_parse_response(valid_resp, sizeof(valid_resp), 0x1234u, ip),
              "Parse valid DNS A record");
  EXPECT_TRUE(ip[0] == 93u && ip[1] == 184u && ip[2] == 216u && ip[3] == 34u,
              "DNS A record IP matches");

  EXPECT_TRUE(!bs_dns_parse_response(valid_resp, sizeof(valid_resp), 0x9999u, ip),
              "Reject mismatched DNS TXID");
  EXPECT_TRUE(!bs_dns_parse_response(cyclic_resp, sizeof(cyclic_resp), 0x1234u, ip),
              "Reject cyclic DNS compression pointer bomb");
  EXPECT_TRUE(!bs_dns_parse_response(oob_resp, sizeof(oob_resp), 0x1234u, ip),
              "Reject out-of-bounds DNS compression pointer");
}

static void test_http_parser_and_links(void) {
  static bs_page_doc_t doc;
  static bs_http_parser_t parser;
  uint8_t req[256];
  uint16_t rlen;

  static const char resp_part1[] =
      "HTTP/1.0 200 OK\r\n"
      "Content-Type: text/html; charset=us-ascii\r\n"
      "X-C64ermu-Upstream-Scheme: https\r\n"
      "\r\n"
      "<html><head><title>Wikipedia</title>"
      "<style>body{color:red}</style>"
      "<script>alert(1)</script></head>"
      "<body><h1>Welcome &amp; Hello</h1>";
  static const char resp_part2[] =
      "<p>Free encyclopedia &lt;64&gt;.</p>"
      "<p><a href=\"/wiki/Commodore_64\">Commodore 64</a></p>"
      "</body></html>";

  rlen = bs_http_build_request("wikipedia.org", "/", req, sizeof(req));
  EXPECT_TRUE(rlen > 30u, "HTTP/1.0 request built");
  EXPECT_TRUE(strstr((const char *)req, "GET / HTTP/1.0\r\n") != NULL,
              "GET line present");
  EXPECT_TRUE(strstr((const char *)req, "Host: wikipedia.org\r\n") != NULL,
              "Host header present");

  bs_http_parser_init(&parser, &doc, "wikipedia.org", 0u);
  bs_http_parser_feed(&parser, (const uint8_t *)resp_part1,
                      (uint16_t)strlen(resp_part1));
  bs_http_parser_feed(&parser, (const uint8_t *)resp_part2,
                      (uint16_t)strlen(resp_part2));
  bs_http_parser_finish(&parser);

  EXPECT_EQ_U16(doc.status_code, 200u, "HTTP status 200");
  EXPECT_EQ_U16(doc.is_https, 1u, "X-C64ermu-Upstream-Scheme: https detected");
  EXPECT_TRUE(strcmp(doc.title, "Wikipedia") == 0, "HTML <title> extracted");
  EXPECT_TRUE(doc.line_count >= 3u, "Rendered multiple body lines");
  EXPECT_TRUE(doc.link_count == 1u, "Extracted 1 link");
  EXPECT_TRUE(strcmp(doc.links[0].href, "https://wikipedia.org/wiki/Commodore_64") == 0,
              "Resolved relative link href with upstream https");
  EXPECT_TRUE(strstr(doc.lines[0], "Welcome & Hello") != NULL,
              "Decoded &amp; entity in heading");
  /* Verify <script> and <style> contents were stripped. */
  {
    uint8_t i;
    for (i = 0u; i < doc.line_count; ++i) {
      EXPECT_TRUE(strstr(doc.lines[i], "alert") == NULL, "<script> stripped");
      EXPECT_TRUE(strstr(doc.lines[i], "color:red") == NULL, "<style> stripped");
    }
  }
}

static void test_telnet_filter_security(void) {
  bs_telnet_filter_t f;
  uint8_t text[64];
  uint8_t reply[32];
  uint16_t tlen;
  uint16_t rlen = 0u;

  /* Mix of IAC DO ECHO (FF FD 01), IAC WILL SGA (FF FB 03), IAC SB..SE,
   * ENQ (0x05), ANSI DSR probe (ESC [ 6 n), case-switch (0x0E/0x8E), and text. */
  static const uint8_t wire[] = {
      0xFF, 0xFD, 0x01,             /* IAC DO 1 -> must reply IAC WONT 1 */
      0xFF, 0xFB, 0x03,             /* IAC WILL 3 -> must reply IAC DONT 3 */
      0xFF, 0xFA, 0x18, 0x01, 0xFF, 0xF0, /* IAC SB TTYPE SEND IAC SE -> drop */
      0x05,                         /* ENQ probe -> drop, ZERO answerback */
      0x1B, '[',  '6',  'n',        /* CSI 6 n DSR probe -> drop, ZERO answerback */
      0x0E, 0x8E,                   /* PETSCII case switches -> drop */
      'B',  'B',  'S',  ' ',  'O',  'K', '\r', '\n'};

  bs_telnet_filter_init(&f, 0u);
  tlen = bs_telnet_filter_rx(&f, wire, sizeof(wire), text, sizeof(text) - 1u,
                             reply, sizeof(reply), &rlen);
  text[tlen] = '\0';

  EXPECT_EQ_U16(rlen, 6u, "Only IAC WONT + IAC DONT replies generated");
  EXPECT_TRUE(reply[0] == 0xFFu && reply[1] == 0xFCu && reply[2] == 0x01u,
              "Replied IAC WONT to IAC DO");
  EXPECT_TRUE(reply[3] == 0xFFu && reply[4] == 0xFEu && reply[5] == 0x03u,
              "Replied IAC DONT to IAC WILL");
  EXPECT_TRUE(strstr((const char *)text, "BBS OK") != NULL,
              "Visible BBS text preserved cleanly");
  EXPECT_TRUE(strchr((const char *)text, 0x05) == NULL, "ENQ stripped");
  EXPECT_TRUE(strchr((const char *)text, 0x0E) == NULL, "0x0E stripped");
}

int run_net_tests(void) {
  g_failures = 0;
  test_petscii_ascii_conversion();
  test_checksum_and_ipv4_parse();
  test_dns_query_and_security();
  test_http_parser_and_links();
  test_telnet_filter_security();
  return g_failures;
}
