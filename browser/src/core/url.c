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

#include "breadsurf/url.h"

#include <stddef.h>
#include <string.h>

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_URL_NOINLINE __attribute__((noinline))
#else
#define BS_URL_NOINLINE
#endif

static char ascii_lower(char c) {
  if (c >= 'A' && c <= 'Z') {
    return (char)(c + ('a' - 'A'));
  }
  return c;
}

static BS_URL_NOINLINE uint8_t starts_with_ci(const char *s, const char *prefix) {
  while (*prefix != '\0') {
    if (ascii_lower(*s) != ascii_lower(*prefix)) {
      return 0u;
    }
    ++s;
    ++prefix;
  }
  return 1u;
}

static uint8_t has_control_or_crlf(const char *s) {
  while (*s != '\0') {
    unsigned char ch = (unsigned char)(*s);
    if (ch < 0x20u || ch == 0x7Fu) {
      return 1u;
    }
    ++s;
  }
  return 0u;
}

static BS_URL_NOINLINE uint8_t url_copy(char *dst, const char *src,
                                        const char *end, uint8_t max_len) {
  uint8_t n = 0u;
  while ((end != NULL ? (src < end) : (*src != '\0'))) {
    if (n >= max_len) {
      return 0u;
    }
    dst[n++] = *src++;
  }
  dst[n] = '\0';
  return (n > 0u) ? 1u : 0u;
}

#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
bs_url_t g_shared_url;
#define U_PTR (&g_shared_url)
#else
#define U_PTR (out)
#endif

uint8_t bs_url_parse(const char *input, bs_url_t *out) {
  const char *p;
  const char *host_start;
  const char *colon;
  const char *path_start;
  uint16_t port_acc;

#if !defined(BREADSURF_CFG_LITE) || defined(BREADSURF_HOST_TEST)
  if (out == NULL) {
    return 0u;
  }
#else
  (void)out;
#endif
  memset(U_PTR, 0, sizeof(*U_PTR));
  if (input == NULL || *input == '\0' || has_control_or_crlf(input)) {
    return 0u;
  }

  p = input;
  while (*p == ' ') {
    ++p;
  }
  if (*p == '\0') {
    return 0u;
  }

  /* Handle about:<page> first (no host/port). */
  if (starts_with_ci(p, "about:")) {
    if (!url_copy(U_PTR->path, p + 6, NULL, BS_URL_MAX_PATH)) {
      return 0u;
    }
    U_PTR->scheme = BS_SCHEME_ABOUT;
    return 1u;
  }

  /* Strict scheme allowlist (BTM-001). */
  {
    static const char *const kSchemePfx[5] = {
        "https://", "http://", "telnet://", "gopher://", "ftp://"
    };
    static const uint8_t kSchemeLen[5] = {8u, 7u, 9u, 9u, 6u};
    static const uint8_t kSchemeId[5] = {
        BS_SCHEME_HTTPS, BS_SCHEME_HTTP, BS_SCHEME_TELNET,
        BS_SCHEME_GOPHER, BS_SCHEME_FTP
    };
    static const uint8_t kSchemePort[5] = {80u, 80u, 23u, 70u, 21u};
    uint8_t si;
    uint8_t matched = 0u;
    for (si = 0u; si < 5u; ++si) {
      if (starts_with_ci(p, kSchemePfx[si])) {
        U_PTR->scheme = (bs_scheme_t)kSchemeId[si];
        U_PTR->requested_https = (si == 0u) ? 1u : 0u;
        U_PTR->wire_port = kSchemePort[si];
        U_PTR->display_port = (si == 0u) ? 443u : kSchemePort[si];
        p += kSchemeLen[si];
        matched = 1u;
        break;
      }
    }
    if (!matched) {
      /* Reject any unknown or dangerous scheme containing ':' before '/'. */
      const char *scan = p;
      while (*scan != '\0' && *scan != '/') {
        if (*scan == ':') {
          if (scan[1] == '/' && scan[2] == '/') {
            return 0u;
          }
          if (scan[1] < '0' || scan[1] > '9') {
            return 0u;
          }
          break;
        }
        ++scan;
      }
      U_PTR->scheme = BS_SCHEME_HTTP;
      U_PTR->wire_port = 80u;
      U_PTR->display_port = 80u;
    }
  }

  host_start = p;
  colon = NULL;
  while (*p != '\0' && *p != '/') {
    if (*p == ' ' || *p == '@') {
      /* Reject spaces and userinfo credentials in URLs. */
      return 0u;
    }
    if (*p == ':') {
      if (colon != NULL) {
        return 0u;
      }
      colon = p;
    }
    ++p;
  }
  path_start = p;
  if (!url_copy(U_PTR->host, host_start, (colon != NULL) ? colon : path_start,
                BS_URL_MAX_HOST)) {
    return 0u;
  }

  if (colon != NULL) {
    const char *dp = colon + 1;
    if (dp == path_start) {
      return 0u;
    }
    port_acc = 0u;
    while (dp < path_start) {
      uint8_t d;
      if (*dp < '0' || *dp > '9') {
        return 0u;
      }
      d = (uint8_t)(*dp - '0');
      if (port_acc > 6553u || (port_acc == 6553u && d > 5u)) {
        return 0u;
      }
      port_acc = (uint16_t)(((port_acc << 3) + (port_acc << 1)) + d);
      ++dp;
    }
    if (port_acc == 0u) {
      return 0u;
    }
    U_PTR->display_port = (uint16_t)port_acc;
    /* For https://, 6510 wire still routes via plain HTTP port 80 to proxy. */
    if (U_PTR->scheme != BS_SCHEME_HTTPS) {
      U_PTR->wire_port = (uint16_t)port_acc;
    }
  }

  if (*path_start == '\0') {
    U_PTR->path[0] = '/';
    U_PTR->path[1] = '\0';
  } else if (!url_copy(U_PTR->path, path_start, NULL, BS_URL_MAX_PATH)) {
    return 0u;
  }

  return 1u;
}

uint8_t bs_url_ensure_https(char *buf, uint8_t max_len) {
  const char *p;
  const char *scan;
  size_t len;

  if (buf == NULL || max_len <= 9u) {
    return 0u;
  }
  p = buf;
  while (*p == ' ') {
    ++p;
  }
  if (*p == '\0') {
    return 0u;
  }
  /* Leave explicit schemes (valid or dangerous) untouched; allow host:port. */
  scan = p;
  while (*scan != '\0' && *scan != '/') {
    if (*scan == ':') {
      if (scan[1] < '0' || scan[1] > '9') {
        return 0u;
      }
      break;
    }
    ++scan;
  }
  len = strlen(p);
  if (len + 8u >= (size_t)max_len) {
    return 0u;
  }
  {
    uint8_t k = (uint8_t)(len + 1u);
    while (k-- > 0u) {
      buf[8u + k] = p[k];
    }
  }
  memcpy(buf, "https://", 8u);
  return 1u;
}

uint8_t bs_sanitize_cbm_filename(const char *raw, char *out) {
  const char *p;
  uint8_t n = 0u;
  uint8_t prev_dot = 0u;

  if (out == NULL) {
    return 0u;
  }
  if (raw != NULL) {
    /* Start after last '/' or '\\' or ':' to strip directories & @0: prefix. */
    p = raw;
    while (*p != '\0') {
      if (*p == '/' || *p == '\\' || *p == ':') {
        raw = p + 1;
      }
      ++p;
    }
    p = raw;
    while (*p != '\0' && n < BS_CBM_MAX_FILENAME) {
      unsigned char ch = (unsigned char)(*p);
      ++p;
      if (ch < 0x20u || ch >= 0x7Fu) {
        continue;
      }
      if (ch == '@' || ch == ':' || ch == '/' || ch == '\\' ||
          ch == '*' || ch == '?' || ch == '=' || ch == ',' || ch == '"') {
        continue;
      }
      if (ch == '.') {
        if (n == 0u || prev_dot) {
          continue;
        }
        prev_dot = 1u;
      } else {
        prev_dot = 0u;
      }
      out[n++] = (char)ch;
    }
  }

  /* Strip trailing dots. */
  while (n > 0u && out[n - 1u] == '.') {
    --n;
  }

  if (n == 0u) {
    memcpy(out, "DOWNLOAD", 9u);
    return 8u;
  }
  out[n] = '\0';
  return n;
}
