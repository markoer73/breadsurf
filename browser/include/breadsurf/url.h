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
 * @file url.h
 * @brief Hardened URL parser and CBM filename sanitizer for BreadSurf 64.
 */

#ifndef BREADSURF_URL_H
#define BREADSURF_URL_H

#include <stdint.h>

/** @brief Maximum length of a parsed hostname (excluding NUL). */
#if defined(BREADSURF_HOST_TEST)
#define BS_URL_MAX_HOST 63u
#else
#define BS_URL_MAX_HOST 47u
#endif
/** @brief Maximum length of a parsed path or Gopher selector (excluding NUL). */
#if defined(BREADSURF_HOST_TEST)
#define BS_URL_MAX_PATH 127u
#else
#define BS_URL_MAX_PATH 95u
#endif
/** @brief Maximum length of a sanitized CBM DOS filename (excluding NUL). */
#define BS_CBM_MAX_FILENAME 16u

/** @brief Supported BreadSurf URL schemes (strict allowlist; BTM-001). */
typedef enum {
  BS_SCHEME_INVALID = 0,
  BS_SCHEME_HTTP,
  BS_SCHEME_HTTPS,
  BS_SCHEME_TELNET,
  BS_SCHEME_GOPHER,
  BS_SCHEME_FTP,
  BS_SCHEME_ABOUT
} bs_scheme_t;

/** @brief Parsed, validated URL components with fixed 6502-safe buffers. */
typedef struct {
  bs_scheme_t scheme;
  uint8_t requested_https; /**< Non-zero when user entered https:// (wire stays HTTP:80). */
  uint16_t wire_port;      /**< Target TCP port on the wire (always 80 for https:// proxy). */
  uint16_t display_port;   /**< Logical port for display (443 for default https://). */
  char host[BS_URL_MAX_HOST + 1u];
  char path[BS_URL_MAX_PATH + 1u];
} bs_url_t;

/**
 * @brief Parse and validate a URL string against BTM-001 security rules.
 *
 * Rejects CRLF/control characters, dangerous schemes (javascript:, file:,
 * data:, vbscript:), invalid ports, and oversized host/path fields.
 * Bare hostnames without a scheme default to http://.
 *
 * @param input NUL-terminated URL string.
 * @param out Destination parsed URL struct (zeroed on failure).
 * @return 1 on valid URL, 0 when rejected.
 */
uint8_t bs_url_parse(const char *input, bs_url_t *out);

/**
 * @brief Ensure a URL string has an explicit scheme by prepending "https://".
 *
 * Trims leading spaces when prepending. Preserves valid existing schemes
 * (http:, https:, about:, telnet:, gopher:, ftp:) and leaves dangerous/unknown
 * schemes (javascript:, file:, data:, vbscript:), empty strings, and
 * buffer-overflowing inputs untouched so bs_url_parse() can reject them.
 *
 * @param buf NUL-terminated mutable URL buffer.
 * @param max_len Total capacity of @p buf in bytes (including NUL).
 * @return 1 if "https://" was prepended, 0 if buffer was left unchanged.
 */
uint8_t bs_url_ensure_https(char *buf, uint8_t max_len);

/**
 * @brief Sanitize an untrusted remote filename into a safe CBM DOS filename.
 *
 * Strips path separators, traversal (".."), drive/overwrite prefixes ("@0:"),
 * wildcards ('*', '?'), and control characters; caps output at 16 characters.
 *
 * @param raw Untrusted filename from HTTP/Gopher/FTP/BBS transfer.
 * @param out Destination buffer of at least BS_CBM_MAX_FILENAME + 1 bytes.
 * @return Length of sanitized filename (always >= 1; falls back to "DOWNLOAD").
 */
uint8_t bs_sanitize_cbm_filename(const char *raw, char *out);

#endif /* BREADSURF_URL_H */
