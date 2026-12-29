/*
 * BreadSurf 64 - URL Parser & CBM Filename Sanitizer Security Tests (BTM-001/003)
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/url.h"

#include <stdio.h>
#include <string.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_url_tests(void) {
  int failures = 0;
  bs_url_t u;
  char fn[BS_CBM_MAX_FILENAME + 1u];
  char long_host[96];

  /* BTM-001 Abuse Cases: CRLF / control-char injection */
  EXPECT(bs_url_parse("http://c64ermu.com/\r\nX-Injected: 1", &u) == 0,
         "reject CRLF in HTTP path");
  EXPECT(bs_url_parse("gopher://gopher.c64ermu.online:70/0/a\nQUIT", &u) == 0,
         "reject LF in Gopher selector");
  EXPECT(bs_url_parse("ftp://ftp.zimmers.net/pub\rDELE x", &u) == 0,
         "reject CR in FTP path");
  EXPECT(bs_url_parse("http://example.com/\x1b[2J", &u) == 0,
         "reject ESC control char in URL");

  /* BTM-001 Abuse Cases: dangerous schemes */
  EXPECT(bs_url_parse("javascript:alert(1)", &u) == 0, "reject javascript:");
  EXPECT(bs_url_parse("file:///etc/passwd", &u) == 0, "reject file:");
  EXPECT(bs_url_parse("data:text/html,<h1>x</h1>", &u) == 0, "reject data:");
  EXPECT(bs_url_parse("vbscript:msgbox(1)", &u) == 0, "reject vbscript:");
  EXPECT(bs_url_parse("", &u) == 0, "reject empty URL");
  EXPECT(bs_url_parse(NULL, &u) == 0, "reject NULL URL");

  /* BTM-001 Abuse Cases: oversized host & invalid ports */
  memset(long_host, 'a', sizeof(long_host) - 1u);
  long_host[sizeof(long_host) - 1u] = '\0';
  EXPECT(bs_url_parse(long_host, &u) == 0, "reject oversized hostname");
  EXPECT(bs_url_parse("telnet://bbs.example.org:0", &u) == 0, "reject port 0");
  EXPECT(bs_url_parse("telnet://bbs.example.org:70000", &u) == 0,
         "reject port > 65535");
  EXPECT(bs_url_parse("telnet://bbs.example.org:abc", &u) == 0,
         "reject non-numeric port");

  /* Functional: https:// normalizes wire_port to 80 for 6510 RetroNetProxy */
  EXPECT(bs_url_parse("https://c64ermu.com/retro", &u) == 1, "parse https URL");
  EXPECT(u.scheme == BS_SCHEME_HTTPS, "scheme is HTTPS");
  EXPECT(u.requested_https == 1, "requested_https set");
  EXPECT(u.wire_port == 80u, "6510 wire port stays 80 for RetroNetProxy");
  EXPECT(u.display_port == 443u, "logical display port is 443");
  EXPECT(strcmp(u.host, "c64ermu.com") == 0, "host extracted");
  EXPECT(strcmp(u.path, "/retro") == 0, "path extracted");

  /* Functional: bare host defaults to http:// in low-level bs_url_parse */
  EXPECT(bs_url_parse("c64ermu.com", &u) == 1, "parse bare host");
  EXPECT(u.scheme == BS_SCHEME_HTTP, "bare host defaults to HTTP");
  EXPECT(u.wire_port == 80u, "default HTTP port 80");
  EXPECT(strcmp(u.path, "/") == 0, "default root path");

  /* Functional: bs_url_ensure_https auto-prepends https:// when scheme removed */
  {
    char buf[96];
    strcpy(buf, "wikipedia.org");
    EXPECT(bs_url_ensure_https(buf, sizeof(buf)) == 1, "prepend https to bare host");
    EXPECT(strcmp(buf, "https://wikipedia.org") == 0, "bare host becomes https://");

    strcpy(buf, "  c64ermu.com/retro");
    EXPECT(bs_url_ensure_https(buf, sizeof(buf)) == 1, "trim leading spaces and prepend");
    EXPECT(strcmp(buf, "https://c64ermu.com/retro") == 0, "trimmed path becomes https://");

    strcpy(buf, "example.com:8080/page");
    EXPECT(bs_url_ensure_https(buf, sizeof(buf)) == 1, "prepend https to host:port");
    EXPECT(strcmp(buf, "https://example.com:8080/page") == 0, "host:port becomes https://");

    /* Existing valid schemes remain untouched */
    for (int i = 0; i < 6; ++i) {
      static const char *const kKeep[6] = {
          "https://a.com", "http://a.com", "about:bbs",
          "telnet://bbs.org:6400", "gopher://x", "ftp://x"};
      strcpy(buf, kKeep[i]);
      EXPECT(bs_url_ensure_https(buf, sizeof(buf)) == 0, "keep explicit scheme");
      EXPECT(strcmp(buf, kKeep[i]) == 0, "explicit scheme unmodified");
    }

    /* BTM-001 abuse cases: never prepend https:// to dangerous/invalid inputs */
    for (int i = 0; i < 6; ++i) {
      static const char *const kBad[6] = {
          "javascript:alert(1)", "file:///etc/passwd",
          "data:text/html,<h1>x</h1>", "vbscript:x", "", "   "};
      strcpy(buf, kBad[i]);
      EXPECT(bs_url_ensure_https(buf, sizeof(buf)) == 0, "do not prefix dangerous/empty");
      EXPECT(strcmp(buf, kBad[i]) == 0, "dangerous/empty untouched");
      EXPECT(bs_url_parse(buf, &u) == 0, "bs_url_parse still rejects dangerous/empty");
    }

    /* Buffer overflow guard: len + 8 >= max_len returns 0 untouched */
    strcpy(buf, "abcdefgh");
    EXPECT(bs_url_ensure_https(buf, 16u) == 0, "reject when len + 8 >= max_len");
    EXPECT(strcmp(buf, "abcdefgh") == 0, "overflow input untouched");
  }

  /* Functional: telnet://, gopher://, ftp://, about: */
  EXPECT(bs_url_parse("telnet://particlesbbs.dyndns.org:6400", &u) == 1,
         "parse telnet BBS URL");
  EXPECT(u.scheme == BS_SCHEME_TELNET && u.wire_port == 6400u,
         "telnet port 6400");

  EXPECT(bs_url_parse("gopher://gopher.c64ermu.online:70/1/news", &u) == 1,
         "parse gopher URL");
  EXPECT(u.scheme == BS_SCHEME_GOPHER && u.wire_port == 70u, "gopher port 70");
  EXPECT(strcmp(u.path, "/1/news") == 0, "gopher selector preserved");

  EXPECT(bs_url_parse("ftp://ftp.zimmers.net/pub/cbm/", &u) == 1,
         "parse ftp URL");
  EXPECT(u.scheme == BS_SCHEME_FTP && u.wire_port == 21u, "ftp port 21");

  EXPECT(bs_url_parse("about:bbs", &u) == 1, "parse about:bbs");
  EXPECT(u.scheme == BS_SCHEME_ABOUT && strcmp(u.path, "bbs") == 0,
         "about target extracted");

  /* BTM-003 Abuse Case: CBM DOS filename sanitization */
  EXPECT(bs_sanitize_cbm_filename("@0:../../evil*?.prg", fn) > 0,
         "sanitize malicious CBM filename");
  EXPECT(strchr(fn, '@') == NULL && strchr(fn, ':') == NULL &&
             strchr(fn, '/') == NULL && strchr(fn, '*') == NULL &&
             strchr(fn, '?') == NULL && strstr(fn, "..") == NULL,
         "strip CBM overwrite prefix, traversal, and wildcards");
  EXPECT(strlen(fn) <= BS_CBM_MAX_FILENAME, "cap CBM filename to 16 chars");

  EXPECT(bs_sanitize_cbm_filename(":::///...", fn) > 0 &&
             strcmp(fn, "DOWNLOAD") == 0,
         "fallback to DOWNLOAD when all chars stripped");

  return failures;
}
