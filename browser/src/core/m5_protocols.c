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

#include "breadsurf/m5_protocols.h"

#include <stddef.h>
#include <string.h>

static uint8_t has_ctl(const char *s) {
  while (*s != '\0') {
    uint8_t c = (uint8_t)(*s++);
    if (c < 0x20u || c == 0x7Fu) {
      return 1u;
    }
  }
  return 0u;
}

static uint8_t parse_u16_bounded(const char *s, const char *end,
                                 uint16_t *out_val) {
  uint32_t acc = 0u;
  uint8_t digits = 0u;
  while ((end != NULL ? (s < end) : (*s != '\0'))) {
    char c = *s++;
    if (c < '0' || c > '9') {
      return 0u;
    }
    acc = acc * 10u + (uint32_t)(c - '0');
    if (acc > 65535u) {
      return 0u;
    }
    ++digits;
  }
  if (digits == 0u) {
    return 0u;
  }
  *out_val = (uint16_t)acc;
  return 1u;
}

static uint16_t swap_checksum16(const uint8_t *data, uint16_t len) {
  uint16_t a = 1u;
  uint16_t b = 0u;
  uint16_t i;
  for (i = 0u; i < len; ++i) {
    a = (uint16_t)((a + data[i]) % 251u);
    b = (uint16_t)((b + a) % 251u);
  }
  return (uint16_t)((b << 8) | a);
}

uint16_t bs_gopher_build_request(const char *selector, uint8_t *out_buf,
                                 uint16_t max_len) {
  uint16_t len = 0u;
  if (out_buf == NULL || max_len < 3u) {
    return 0u;
  }
  if (selector != NULL) {
    if (has_ctl(selector)) {
      return 0u;
    }
    while (selector[len] != '\0') {
      if ((uint16_t)(len + 3u) > max_len) {
        return 0u;
      }
      out_buf[len] = (uint8_t)selector[len];
      ++len;
    }
  }
  out_buf[len++] = 0x0Du;
  out_buf[len++] = 0x0Au;
  out_buf[len] = 0u;
  return len;
}

static void copy_clean_span(char *dst, const char *src, const char *end,
                            uint8_t max_len) {
  uint8_t n = 0u;
  while (src < end && n < max_len) {
    uint8_t c = (uint8_t)(*src++);
    if (c >= 0x20u && c <= 0x7Eu) {
      dst[n++] = (char)c;
    }
  }
  dst[n] = '\0';
}

uint8_t bs_gopher_parse_line(const char *line, bs_gopher_item_t *out) {
  const char *t1;
  const char *t2;
  const char *t3;
  const char *end;
  uint16_t port = 0u;

  if (line == NULL || out == NULL || line[0] == '\0') {
    return 0u;
  }
  memset(out, 0, sizeof(*out));
  if (line[0] == '.' && (line[1] == '\0' || line[1] == '\r' || line[1] == '\n')) {
    return 0u;
  }
  t1 = strchr(line + 1, '\t');
  if (t1 == NULL) {
    return 0u;
  }
  t2 = strchr(t1 + 1, '\t');
  if (t2 == NULL) {
    return 0u;
  }
  t3 = strchr(t2 + 1, '\t');
  if (t3 == NULL) {
    return 0u;
  }
  end = t3 + 1;
  while (*end != '\0' && *end != '\r' && *end != '\n' && *end != '\t') {
    ++end;
  }

  out->type = line[0];
  copy_clean_span(out->display, line + 1, t1, (uint8_t)(sizeof(out->display) - 1u));
  copy_clean_span(out->selector, t1 + 1, t2, BS_URL_MAX_PATH);
  copy_clean_span(out->host, t2 + 1, t3, BS_URL_MAX_HOST);

  if (out->type == 'i' || out->type == '3') {
    out->port = 0u;
    return 1u;
  }
  if (!parse_u16_bounded(t3 + 1, end, &port) || port == 0u || out->host[0] == '\0') {
    return 0u;
  }
  out->port = port;

  /* BTM-001: validate Gopher+ hURL: links through bs_url_parse allowlist. */
  if (out->type == 'h' &&
      (strncmp(out->selector, "URL:", 4u) == 0 ||
       strncmp(out->selector, "url:", 4u) == 0)) {
    bs_url_t parsed;
    if (!bs_url_parse(out->selector + 4, &parsed)) {
      return 0u;
    }
    if (parsed.scheme != BS_SCHEME_HTTP && parsed.scheme != BS_SCHEME_HTTPS) {
      return 0u;
    }
  }
  return 1u;
}

uint16_t bs_ftp_build_cmd(const char *verb, const char *arg, uint8_t *out_buf,
                          uint16_t max_len) {
  static const char *const kAllowed[9] = {
      "USER", "PASS", "TYPE", "PASV", "CWD", "LIST", "RETR", "SIZE", "QUIT"
  };
  uint8_t i;
  uint8_t ok = 0u;
  uint16_t pos = 0u;

  if (verb == NULL || out_buf == NULL || max_len < 8u) {
    return 0u;
  }
  for (i = 0u; i < 9u; ++i) {
    if (strcmp(verb, kAllowed[i]) == 0) {
      ok = 1u;
      break;
    }
  }
  if (!ok) {
    return 0u;
  }
  while (verb[pos] != '\0') {
    if ((uint16_t)(pos + 4u) >= max_len) {
      return 0u;
    }
    out_buf[pos] = (uint8_t)verb[pos];
    ++pos;
  }
  if (arg != NULL && arg[0] != '\0') {
    uint16_t k = 0u;
    if (has_ctl(arg)) {
      return 0u;
    }
    out_buf[pos++] = (uint8_t)' ';
    while (arg[k] != '\0') {
      if ((uint16_t)(pos + 3u) > max_len) {
        return 0u;
      }
      out_buf[pos++] = (uint8_t)arg[k++];
    }
  }
  out_buf[pos++] = 0x0Du;
  out_buf[pos++] = 0x0Au;
  out_buf[pos] = 0u;
  return pos;
}

uint8_t bs_ftp_parse_pasv(const char *resp_line, const uint8_t peer_ip[4],
                          uint8_t require_same_host, uint8_t out_ip[4],
                          uint16_t *out_port) {
  const char *p;
  uint16_t vals[6];
  uint8_t idx = 0u;
  uint16_t port;

  if (resp_line == NULL || out_ip == NULL || out_port == NULL) {
    return 0u;
  }
  p = strchr(resp_line, '(');
  if (p == NULL) {
    return 0u;
  }
  ++p;
  for (idx = 0u; idx < 6u; ++idx) {
    const char *start = p;
    uint16_t v = 0u;
    while (*p >= '0' && *p <= '9') {
      ++p;
    }
    if (!parse_u16_bounded(start, p, &v) || v > 255u) {
      return 0u;
    }
    vals[idx] = v;
    if (idx < 5u) {
      if (*p != ',') {
        return 0u;
      }
      ++p;
    } else if (*p != ')') {
      return 0u;
    }
  }

  /* BTM-003: block loopback, unspecified, link-local/metadata, multicast. */
  if (vals[0] == 0u || vals[0] == 127u || vals[0] >= 224u ||
      (vals[0] == 169u && vals[1] == 254u)) {
    return 0u;
  }
  port = (uint16_t)((vals[4] << 8) | vals[5]);
  if (port == 0u) {
    return 0u;
  }
  out_ip[0] = (uint8_t)vals[0];
  out_ip[1] = (uint8_t)vals[1];
  out_ip[2] = (uint8_t)vals[2];
  out_ip[3] = (uint8_t)vals[3];
  if (require_same_host && peer_ip != NULL &&
      memcmp(out_ip, peer_ip, 4u) != 0) {
    return 0u;
  }
  *out_port = port;
  return 1u;
}

uint8_t bs_ftp_parse_list_line(const char *line, bs_ftp_entry_t *out) {
  const char *p = line;
  uint8_t field = 0u;
  uint32_t fsize = 0u;

  if (line == NULL || out == NULL || (line[0] != '-' && line[0] != 'd')) {
    return 0u;
  }
  memset(out, 0, sizeof(*out));
  out->is_dir = (line[0] == 'd') ? 1u : 0u;

  /* UNIX LIST format: perms links owner group size mon day time/yr name */
  while (*p != '\0' && field < 8u) {
    while (*p != '\0' && *p != ' ' && *p != '\t') {
      if (field == 4u && *p >= '0' && *p <= '9') {
        fsize = fsize * 10u + (uint32_t)(*p - '0');
      }
      ++p;
    }
    while (*p == ' ' || *p == '\t') {
      ++p;
    }
    ++field;
  }
  if (field < 8u || *p == '\0') {
    return 0u;
  }
  out->size = fsize;
  (void)bs_sanitize_cbm_filename(p, out->name);
  return 1u;
}

uint8_t bs_xfer_begin(bs_xfer_state_t *xf, const char *remote_name,
                      uint32_t expected_len) {
  if (xf == NULL || expected_len > BS_XFER_MAX_BYTES) {
    return 0u;
  }
  memset(xf, 0, sizeof(*xf));
  xf->active = 1u;
  xf->aborted = 0u;
  xf->auto_exec_allowed = 0u; /* BTM-004 invariant: strictly pure data */
  xf->expected_len = expected_len;
  xf->received = 0u;
  (void)bs_sanitize_cbm_filename(remote_name, xf->cbm_name);
  return 1u;
}

uint8_t bs_xfer_feed(bs_xfer_state_t *xf, const uint8_t *data, uint16_t len) {
  if (xf == NULL || !xf->active || xf->aborted || (len > 0u && data == NULL)) {
    return 0u;
  }
  if (xf->received > BS_XFER_MAX_BYTES - (uint32_t)len ||
      (xf->expected_len > 0u &&
       xf->received + (uint32_t)len > xf->expected_len)) {
    xf->aborted = 1u;
    xf->active = 0u;
    return 0u;
  }
  xf->received += (uint32_t)len;
  return 1u;
}

uint8_t bs_print_sanitize_line(const char *in, char *out, uint8_t max_len) {
  uint8_t n = 0u;
  uint8_t esc = 0u;

  if (out == NULL || max_len == 0u) {
    return 0u;
  }
  if (in != NULL) {
    while (*in != '\0' && (uint8_t)(n + 1u) < max_len) {
      uint8_t b = (uint8_t)(*in++);
      if (esc == 1u) {
        esc = (b == '[') ? 2u : 0u;
        continue;
      }
      if (esc == 2u) {
        if (b >= 0x40u && b <= 0x7Eu) {
          esc = 0u;
        }
        continue;
      }
      if (b == 0x1Bu) {
        esc = 1u;
        continue;
      }
      /* Strip control chars and PETSCII case switches ($08/$09/$0E/$8E). */
      if (b < 0x20u || b >= 0x7Fu) {
        continue;
      }
      out[n++] = (char)b;
    }
  }
  out[n] = '\0';
  return n;
}

uint16_t bs_swap_encode(uint8_t slot_id, const uint8_t *payload,
                        uint16_t payload_len, uint8_t *out_buf,
                        uint16_t out_max) {
  uint16_t csum;
  if (out_buf == NULL || payload == NULL || payload_len == 0u ||
      payload_len > BS_SWAP_MAX_PAYLOAD ||
      (uint16_t)(BS_SWAP_HDR_BYTES + payload_len) > out_max) {
    return 0u;
  }
  out_buf[0] = 'B';
  out_buf[1] = 'S';
  out_buf[2] = 'S';
  out_buf[3] = 'W';
  out_buf[4] = 1u;
  out_buf[5] = slot_id;
  out_buf[6] = (uint8_t)(payload_len & 0xFFu);
  out_buf[7] = (uint8_t)(payload_len >> 8);
  csum = swap_checksum16(payload, payload_len);
  out_buf[8] = (uint8_t)(csum & 0xFFu);
  out_buf[9] = (uint8_t)(csum >> 8);
  memcpy(out_buf + BS_SWAP_HDR_BYTES, payload, payload_len);
  return (uint16_t)(BS_SWAP_HDR_BYTES + payload_len);
}

uint8_t bs_swap_decode(const uint8_t *in_buf, uint16_t in_len,
                       uint8_t *out_slot_id, uint8_t *out_payload,
                       uint16_t payload_max, uint16_t *out_len) {
  uint16_t plen;
  uint16_t want_csum;
  uint16_t got_csum;

  if (in_buf == NULL || out_payload == NULL || out_len == NULL ||
      in_len < BS_SWAP_HDR_BYTES) {
    return 0u;
  }
  if (in_buf[0] != 'B' || in_buf[1] != 'S' || in_buf[2] != 'S' ||
      in_buf[3] != 'W' || in_buf[4] != 1u) {
    return 0u;
  }
  plen = (uint16_t)((uint16_t)in_buf[6] | ((uint16_t)in_buf[7] << 8));
  if (plen == 0u || plen > BS_SWAP_MAX_PAYLOAD || plen > payload_max ||
      (uint16_t)(BS_SWAP_HDR_BYTES + plen) != in_len) {
    return 0u;
  }
  want_csum = (uint16_t)((uint16_t)in_buf[8] | ((uint16_t)in_buf[9] << 8));
  got_csum = swap_checksum16(in_buf + BS_SWAP_HDR_BYTES, plen);
  if (got_csum != want_csum) {
    return 0u;
  }
  if (out_slot_id != NULL) {
    *out_slot_id = in_buf[5];
  }
  memcpy(out_payload, in_buf + BS_SWAP_HDR_BYTES, plen);
  *out_len = plen;
  return 1u;
}

uint8_t bs_bbs_parse_refresh_line(const char *line,
                                  bs_bbs_refresh_entry_t *out) {
  const char *p1;
  const char *p2;
  const char *p3;
  const char *p4;
  const char *end;
  const char *h;
  uint16_t port = 0u;
  uint16_t cols = 0u;

  if (line == NULL || out == NULL || line[0] == '\0' || line[0] == '#') {
    return 0u;
  }
  memset(out, 0, sizeof(*out));
  p1 = strchr(line, '|');
  if (p1 == NULL) return 0u;
  p2 = strchr(p1 + 1, '|');
  if (p2 == NULL) return 0u;
  p3 = strchr(p2 + 1, '|');
  if (p3 == NULL) return 0u;
  p4 = strchr(p3 + 1, '|');
  if (p4 == NULL) return 0u;
  end = p4 + 1;
  while (*end != '\0' && *end != '\r' && *end != '\n') {
    ++end;
  }

  /* Validate host has no spaces or control characters. */
  for (h = p1 + 1; h < p2; ++h) {
    uint8_t c = (uint8_t)(*h);
    if (c <= 0x20u || c >= 0x7Fu) {
      return 0u;
    }
  }
  if (!parse_u16_bounded(p2 + 1, p3, &port) || port == 0u) {
    return 0u;
  }
  if (!parse_u16_bounded(p4 + 1, end, &cols) || (cols != 40u && cols != 80u)) {
    return 0u;
  }
  copy_clean_span(out->name, line, p1, (uint8_t)(sizeof(out->name) - 1u));
  copy_clean_span(out->host, p1 + 1, p2, BS_URL_MAX_HOST);
  if (out->name[0] == '\0' || out->host[0] == '\0') {
    return 0u;
  }
  out->port = port;
  out->petscii = (p3[1] == 'P' || p3[1] == 'p') ? 1u : 0u;
  out->cols = (uint8_t)cols;
  return 1u;
}
