/*
 * BreadSurf 64 - Embedded BBS Phonebook Unit Tests
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 * Licensed under the Apache License, Version 2.0.
 */

#include "breadsurf/bbs_phonebook.h"

#include <stdio.h>
#include <string.h>

#define EXPECT(cond, msg)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));     \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

int run_bbs_phonebook_tests(void) {
  int failures = 0;
  uint8_t count = bs_bbs_count();
  uint8_t i;

  EXPECT(count >= 8u, "at least 8 built-in BBS entries");
  for (i = 0u; i < count; ++i) {
    const bs_bbs_entry_t *e = bs_bbs_get(i);
    EXPECT(e != NULL, "BBS entry non-NULL");
    if (e != NULL) {
      EXPECT(e->name != NULL && e->name[0] != '\0', "BBS name non-empty");
      EXPECT(e->host != NULL && e->host[0] != '\0', "BBS host non-empty");
      EXPECT(e->port > 0u, "BBS port > 0");
      EXPECT(e->cols == 40u || e->cols == 80u, "BBS cols is 40 or 80");
    }
  }
  EXPECT(bs_bbs_get(count) == NULL, "out-of-range index returns NULL");
  EXPECT(bs_bbs_get(255u) == NULL, "max index returns NULL");
  if (failures == 0) {
    printf("  [OK] test_bbs_phonebook\n");
  }
  return failures;
}
