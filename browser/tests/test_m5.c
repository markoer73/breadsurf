/*
 * BreadSurf 64 - Host C Unit & STRIDE Abuse Tests for M5 Companion Protocols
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

#include "breadsurf/m5_protocols.h"

#include <stdio.h>
#include <string.h>

static int g_m5_fail = 0;

#define M5_CHECK(cond, msg)                                                    \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "  [FAIL] test_m5: %s (line %d)\n", (msg), __LINE__);    \
      ++g_m5_fail;                                                             \
    }                                                                          \
  } while (0)

static void test_gopher_rfc1436_and_abuse(void) {
  uint8_t req[128];
  uint16_t n;
  bs_gopher_item_t item;

  /* STRIDE BTM-001 abuse: CRLF / tab / control byte injection rejected. */
  M5_CHECK(bs_gopher_build_request("/ok\r\nEVIL", req, sizeof(req)) == 0u,
           "Gopher selector with CRLF rejected");
  M5_CHECK(bs_gopher_build_request("/ok\tsearch", req, sizeof(req)) == 0u,
           "Gopher selector with tab rejected");
  M5_CHECK(bs_gopher_build_request("/bad\x01x", req, sizeof(req)) == 0u,
           "Gopher selector with control char rejected");

  /* Happy path: empty selector -> "\r\n", valid selector -> "<sel>\r\n". */
  n = bs_gopher_build_request("", req, sizeof(req));
  M5_CHECK(n == 2u && memcmp(req, "\r\n", 2u) == 0, "Empty selector sends CRLF");
  n = bs_gopher_build_request("/c64/docs", req, sizeof(req));
  M5_CHECK(n == 11u && memcmp(req, "/c64/docs\r\n", 11u) == 0,
           "Valid selector builds exact RFC 1436 wire request");

  /* Parse valid directory menu item (type '1'). */
  M5_CHECK(bs_gopher_parse_line(
               "1Commodore Archive\t/c64\tgopher.floodgap.com\t70", &item) == 1u,
           "Valid Gopher menu item parses cleanly");
  M5_CHECK(item.type == '1' && strcmp(item.display, "Commodore Archive") == 0 &&
               strcmp(item.selector, "/c64") == 0 &&
               strcmp(item.host, "gopher.floodgap.com") == 0 && item.port == 70u,
           "Parsed Gopher item fields match");

  /* Parse info line (type 'i') without requiring valid port. */
  M5_CHECK(bs_gopher_parse_line("iWelcome to Gopherspace!\tfake\t(NULL)\t0",
                                &item) == 1u,
           "Info line type 'i' accepted with port 0");
  M5_CHECK(item.type == 'i' && strcmp(item.display, "Welcome to Gopherspace!") == 0,
           "Info line display preserved");

  /* STRIDE BTM-001/BTM-002 abuse: hURL dangerous scheme & bad port rejected. */
  M5_CHECK(bs_gopher_parse_line(
               "hBadJS\tURL:javascript:alert(1)\texample.com\t70", &item) == 0u,
           "Gopher hURL javascript: scheme rejected");
  M5_CHECK(bs_gopher_parse_line(
               "hGoodWeb\tURL:https://c64ermu.com/retro\texample.com\t70", &item) == 1u,
           "Gopher hURL https:// scheme accepted");
  M5_CHECK(bs_gopher_parse_line("0File\t/a\texample.com\t0", &item) == 0u,
           "Non-info Gopher item with port 0 rejected");
  M5_CHECK(bs_gopher_parse_line("0File\t/a\texample.com\t99999", &item) == 0u,
           "Non-info Gopher item with port > 65535 rejected");
  M5_CHECK(bs_gopher_parse_line(".", &item) == 0u,
           "Terminator '.' line returns 0");
}

static void test_ftp_readonly_and_pasv_ssrf_abuse(void) {
  uint8_t cmd[96];
  uint8_t peer_ip[4] = {198u, 51u, 100u, 20u};
  uint8_t out_ip[4];
  uint16_t out_port = 0u;
  bs_ftp_entry_t ent;

  /* STRIDE BTM-004: read-only allowlist blocks mutating FTP verbs. */
  M5_CHECK(bs_ftp_build_cmd("STOR", "evil.prg", cmd, sizeof(cmd)) == 0u,
           "FTP STOR blocked (read-only)");
  M5_CHECK(bs_ftp_build_cmd("DELE", "file.txt", cmd, sizeof(cmd)) == 0u,
           "FTP DELE blocked (read-only)");
  M5_CHECK(bs_ftp_build_cmd("SITE", "EXEC id", cmd, sizeof(cmd)) == 0u,
           "FTP SITE blocked (read-only)");

  /* STRIDE BTM-001: CRLF injection in FTP argument rejected. */
  M5_CHECK(bs_ftp_build_cmd("RETR", "a.prg\r\nDELE b", cmd, sizeof(cmd)) == 0u,
           "FTP RETR CRLF injection rejected");

  /* Happy path: valid read-only commands. */
  M5_CHECK(bs_ftp_build_cmd("USER", "anonymous", cmd, sizeof(cmd)) == 16u &&
               memcmp(cmd, "USER anonymous\r\n", 16u) == 0,
           "FTP USER command formatted cleanly");
  M5_CHECK(bs_ftp_build_cmd("PASV", NULL, cmd, sizeof(cmd)) == 6u &&
               memcmp(cmd, "PASV\r\n", 6u) == 0,
           "FTP PASV no-arg command formatted cleanly");

  /* STRIDE BTM-003: PASV SSRF bounce attacks (loopback, metadata, wrong peer, port 0). */
  M5_CHECK(bs_ftp_parse_pasv("227 Entering Passive Mode (127,0,0,1,0,80).",
                             peer_ip, 1u, out_ip, &out_port) == 0u,
           "PASV loopback 127.0.0.1 rejected");
  M5_CHECK(bs_ftp_parse_pasv("227 Entering Passive Mode (169,254,169,254,0,80).",
                             peer_ip, 1u, out_ip, &out_port) == 0u,
           "PASV cloud metadata 169.254.169.254 rejected");
  M5_CHECK(bs_ftp_parse_pasv("227 Entering Passive Mode (203,0,113,9,10,20).",
                             peer_ip, 1u, out_ip, &out_port) == 0u,
           "PASV mismatched peer IP bounce rejected");
  M5_CHECK(bs_ftp_parse_pasv("227 Entering Passive Mode (198,51,100,20,0,0).",
                             peer_ip, 1u, out_ip, &out_port) == 0u,
           "PASV port 0 rejected");

  /* Happy path: valid matching-peer PASV response. */
  M5_CHECK(bs_ftp_parse_pasv("227 Entering Passive Mode (198,51,100,20,19,136).",
                             peer_ip, 1u, out_ip, &out_port) == 1u,
           "Valid matching-peer PASV accepted");
  M5_CHECK(memcmp(out_ip, peer_ip, 4u) == 0 && out_port == 5000u,
           "PASV IP and port (19*256+136=5000) decoded");

  /* Parse UNIX LIST lines (directory vs regular file, sanitizing name). */
  M5_CHECK(bs_ftp_parse_list_line(
               "drwxr-xr-x 2 ftp ftp 4096 Dec 26 12:00 games", &ent) == 1u,
           "FTP UNIX dir LIST line parses");
  M5_CHECK(ent.is_dir == 1u && strcmp(ent.name, "games") == 0,
           "FTP dir entry fields match");
  M5_CHECK(bs_ftp_parse_list_line(
               "-rw-r--r-- 1 ftp ftp 12345 Dec 26 12:00 ../@0:demo.prg", &ent) == 1u,
           "FTP file LIST line parses and sanitizes hostile filename");
  M5_CHECK(ent.is_dir == 0u && strcmp(ent.name, "demo.prg") == 0 &&
               ent.size == 12345u,
           "FTP file entry sanitized to safe CBM name");
}

static void test_xfer_print_swap_and_bbs_refresh(void) {
  bs_xfer_state_t xf;
  uint8_t chunk[32];
  char safe_line[96];
  uint8_t swap_raw[256];
  uint8_t payload[64];
  uint8_t decoded[64];
  uint16_t dec_len = 0u;
  uint8_t dec_slot = 0xFFu;
  uint16_t enc_len;
  bs_bbs_refresh_entry_t bbs;

  memset(chunk, 0x41, sizeof(chunk));

  /* 1. Download Manager: zero auto-exec, filename sanitization & 512 KiB quota. */
  M5_CHECK(bs_xfer_begin(&xf, "../../@0:evil*.prg", BS_XFER_MAX_BYTES + 1u) == 0u,
           "Download exceeding BS_XFER_MAX_BYTES rejected");
  M5_CHECK(bs_xfer_begin(&xf, "../../@0:cool_demo.prg", 64u) == 1u,
           "Valid download starts cleanly");
  M5_CHECK(xf.auto_exec_allowed == 0u, "BTM-004: auto_exec_allowed is strictly 0");
  M5_CHECK(strcmp(xf.cbm_name, "cool_demo.prg") == 0,
           "Download filename sanitized for CBM DOS");
  M5_CHECK(bs_xfer_feed(&xf, chunk, 32u) == 1u && xf.received == 32u,
           "First chunk accepted");
  M5_CHECK(bs_xfer_feed(&xf, chunk, 32u) == 1u && xf.received == 64u,
           "Second chunk completes expected length");
  M5_CHECK(bs_xfer_feed(&xf, chunk, 1u) == 0u && xf.aborted == 1u,
           "Overflow beyond declared length aborts safely");

  /* 2. IEC Device 4 Printer sanitizer (strips ESC, control, case-switch). */
  M5_CHECK(bs_print_sanitize_line("Hello\x1B[2J\x0E\x08\x01 World!\r\n",
                                  safe_line, sizeof(safe_line)) == 12u,
           "Printer sanitizer strips ESC/case-switch/control chars");
  M5_CHECK(strcmp(safe_line, "Hello World!") == 0,
           "Sanitized print output contains only safe printable text");

  /* 3. Tier-3 Disk Swap container ("BSSW" + checksum16 + fail-closed abuse). */
  memset(payload, 0x5Au, sizeof(payload));
  enc_len = bs_swap_encode(3u, payload, sizeof(payload), swap_raw, sizeof(swap_raw));
  M5_CHECK(enc_len == (uint16_t)(BS_SWAP_HDR_BYTES + sizeof(payload)),
           "Tier-3 swap container encoded cleanly");
  M5_CHECK(bs_swap_decode(swap_raw, enc_len, &dec_slot, decoded, sizeof(decoded),
                          &dec_len) == 1u,
           "Valid swap container decodes cleanly");
  M5_CHECK(dec_slot == 3u && dec_len == sizeof(payload) &&
               memcmp(decoded, payload, sizeof(payload)) == 0,
           "Decoded swap slot and payload match byte-for-byte");
  /* Tamper 1 byte -> fail closed */
  swap_raw[enc_len - 1u] ^= 0x01u;
  M5_CHECK(bs_swap_decode(swap_raw, enc_len, &dec_slot, decoded, sizeof(decoded),
                          &dec_len) == 0u,
           "Corrupted swap container fails closed on checksum");
  /* Bad magic -> fail closed */
  swap_raw[0] = 'X';
  M5_CHECK(bs_swap_decode(swap_raw, enc_len, &dec_slot, decoded, sizeof(decoded),
                          &dec_len) == 0u,
           "Bad magic swap container fails closed");

  /* 4. Live BBS directory refresh parser (name|host|port|mode|cols). */
  M5_CHECK(bs_bbs_parse_refresh_line("Particles!|particlesbbs.dyndns.org|6400|PET|40",
                                     &bbs) == 1u,
           "Valid live BBS directory line parses cleanly");
  M5_CHECK(strcmp(bbs.name, "Particles!") == 0 &&
               strcmp(bbs.host, "particlesbbs.dyndns.org") == 0 &&
               bbs.port == 6400u && bbs.petscii == 1u && bbs.cols == 40u,
           "Parsed BBS refresh entry fields match");
  M5_CHECK(bs_bbs_parse_refresh_line("Bad|host with space|6400|PET|40", &bbs) == 0u,
           "BBS refresh rejects host with spaces");
  M5_CHECK(bs_bbs_parse_refresh_line("Bad|ok.example|0|PET|40", &bbs) == 0u,
           "BBS refresh rejects port 0");
  M5_CHECK(bs_bbs_parse_refresh_line("# comment line", &bbs) == 0u,
           "BBS refresh skips comment lines");
}

int main(void) {
  g_m5_fail = 0;
  test_gopher_rfc1436_and_abuse();
  test_ftp_readonly_and_pasv_ssrf_abuse();
  test_xfer_print_swap_and_bbs_refresh();
  if (g_m5_fail != 0) {
    fprintf(stderr, "[FAIL] test_m5 had %d failure(s)\n", g_m5_fail);
    return 1;
  }
  printf("  [OK] test_m5\n");
  printf("[PASS] All BreadSurf 64 M5 protocol & security tests passed!\n");
  return 0;
}
