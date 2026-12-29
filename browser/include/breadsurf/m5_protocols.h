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
 * @file m5_protocols.h
 * @brief M5 Companion Protocols (RFC 1436 Gopher, read-only FTP, hardened
 *        Download Manager, IEC Device 4 print sanitizer, Tier-3 Disk Swap
 *        container, and live BBS directory refresh parser).
 */

#ifndef BREADSURF_M5_PROTOCOLS_H
#define BREADSURF_M5_PROTOCOLS_H

#include "breadsurf/url.h"

#include <stdint.h>

/** @brief Maximum permitted single download size (512 KiB; BTM-005 quota). */
#define BS_XFER_MAX_BYTES   524288u

/** @brief Tier-3 disk swap container header size ("BSSW" + ver + slot + len + csum16). */
#define BS_SWAP_HDR_BYTES   10u

/** @brief Maximum Tier-3 swap slot payload (4 KiB, matching REU cache slot). */
#define BS_SWAP_MAX_PAYLOAD 4096u

/** @brief Parsed RFC 1436 Gopher menu line. */
typedef struct {
  char type;
  char display[40];
  char selector[BS_URL_MAX_PATH + 1u];
  char host[BS_URL_MAX_HOST + 1u];
  uint16_t port;
} bs_gopher_item_t;

/** @brief Parsed read-only FTP directory listing entry. */
typedef struct {
  uint8_t is_dir;
  uint32_t size;
  char name[BS_CBM_MAX_FILENAME + 1u];
} bs_ftp_entry_t;

/** @brief Hardened Download Manager state (strictly pure-data, zero auto-exec). */
typedef struct {
  uint8_t active;
  uint8_t aborted;
  uint8_t auto_exec_allowed; /**< BTM-004 invariant: always 0. */
  uint32_t expected_len;
  uint32_t received;
  char cbm_name[BS_CBM_MAX_FILENAME + 1u];
} bs_xfer_state_t;

/** @brief Parsed entry from live c64ermu.online BBS directory refresh text. */
typedef struct {
  char name[20];
  char host[BS_URL_MAX_HOST + 1u];
  uint16_t port;
  uint8_t petscii;
  uint8_t cols;
} bs_bbs_refresh_entry_t;

/**
 * @brief Build a hardened RFC 1436 Gopher selector request ("<selector>\r\n").
 *
 * BTM-001: rejects selectors containing CR, LF, TAB, NUL, or control bytes.
 * @return Wire byte length (> 0), or 0 if rejected/insufficient buffer.
 */
uint16_t bs_gopher_build_request(const char *selector, uint8_t *out_buf,
                                 uint16_t max_len);

/**
 * @brief Parse one RFC 1436 Gopher directory line ("<type><disp>\t<sel>\t<host>\t<port>").
 *
 * Validates port (1..65535 for non-'i' items) and checks `hURL:` links via
 * bs_url_parse() so dangerous schemes (javascript:, file:, data:) fail closed.
 * @return 1 on valid item, 0 on terminator '.', malformed, or blocked item.
 */
uint8_t bs_gopher_parse_line(const char *line, bs_gopher_item_t *out);

/**
 * @brief Build a read-only FTP control command ("<VERB>[ <arg>]\r\n").
 *
 * BTM-004: strictly allows only read-only verbs (USER, PASS, TYPE, PASV, CWD,
 * LIST, RETR, SIZE, QUIT). BTM-001: rejects any control/CRLF chars in @p arg.
 * @return Wire byte length (> 0), or 0 if verb/arg is forbidden or too long.
 */
uint16_t bs_ftp_build_cmd(const char *verb, const char *arg, uint8_t *out_buf,
                          uint16_t max_len);

/**
 * @brief Parse an FTP 227 PASV response with SSRF / bounce protection (BTM-003).
 *
 * Rejects loopback (127.0.0.0/8), unspecified (0.0.0.0/8), link-local/metadata
 * (169.254.0.0/16), multicast/reserved (>= 224.0.0.0), port 0, and mismatched
 * peer IP when @p require_same_host is non-zero.
 * @return 1 on valid safe endpoint, 0 when rejected.
 */
uint8_t bs_ftp_parse_pasv(const char *resp_line, const uint8_t peer_ip[4],
                          uint8_t require_same_host, uint8_t out_ip[4],
                          uint16_t *out_port);

/**
 * @brief Parse a UNIX-style FTP LIST line and sanitize the filename for CBM DOS.
 *
 * @return 1 on valid file/dir entry, 0 on header/total/malformed line.
 */
uint8_t bs_ftp_parse_list_line(const char *line, bs_ftp_entry_t *out);

/**
 * @brief Initialize a pure-data download transfer (BTM-004/BTM-005).
 *
 * Enforces @p expected_len <= BS_XFER_MAX_BYTES, sanitizes @p remote_name into
 * a safe <=16-char CBM filename, and locks auto_exec_allowed = 0.
 * @return 1 on valid start, 0 if quota exceeded or invalid args.
 */
uint8_t bs_xfer_begin(bs_xfer_state_t *xf, const char *remote_name,
                      uint32_t expected_len);

/**
 * @brief Account for a received download chunk, aborting on quota/declared overflow.
 *
 * @return 1 if chunk accepted, 0 if aborted (quota or declared length exceeded).
 */
uint8_t bs_xfer_feed(bs_xfer_state_t *xf, const uint8_t *data, uint16_t len);

/**
 * @brief Sanitize a text line for safe IEC Device 4 printing (MPS-801/803).
 *
 * Strips ESC/ANSI CSI sequences, control bytes (< 0x20, 0x7F), and PETSCII
 * case-switch bytes ($08/$09/$0E/$8E).
 * @return Length of sanitized output written to @p out.
 */
uint8_t bs_print_sanitize_line(const char *in, char *out, uint8_t max_len);

/**
 * @brief Encode a Tier-3 Disk Swap slot into a checksummed "BSSW" container.
 *
 * @return Total encoded byte count (BS_SWAP_HDR_BYTES + payload_len), or 0 on error.
 */
uint16_t bs_swap_encode(uint8_t slot_id, const uint8_t *payload,
                        uint16_t payload_len, uint8_t *out_buf,
                        uint16_t out_max);

/**
 * @brief Decode and verify a Tier-3 Disk Swap "BSSW" container (fail-closed).
 *
 * Verifies magic ("BSSW"), version (1), length bounds (<= BS_SWAP_MAX_PAYLOAD),
 * and 16-bit checksum before copying into @p out_payload.
 * @return 1 on valid verified container, 0 on any corruption/tampering.
 */
uint8_t bs_swap_decode(const uint8_t *in_buf, uint16_t in_len,
                       uint8_t *out_slot_id, uint8_t *out_payload,
                       uint16_t payload_max, uint16_t *out_len);

/**
 * @brief Parse one live BBS directory refresh line ("name|host|port|PET/ANS|cols").
 *
 * Rejects comments ('#'), spaces/controls in host, invalid ports, and bad fields.
 * @return 1 on valid entry, 0 on comment/blank/invalid line.
 */
uint8_t bs_bbs_parse_refresh_line(const char *line,
                                  bs_bbs_refresh_entry_t *out);

#endif /* BREADSURF_M5_PROTOCOLS_H */
