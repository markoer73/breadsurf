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
 * @file bbs_phonebook.h
 * @brief Embedded C64 PETSCII/ANSI BBS Phonebook entries for BBS tabs.
 */

#ifndef BREADSURF_BBS_PHONEBOOK_H
#define BREADSURF_BBS_PHONEBOOK_H

#include <stdint.h>

/** @brief Single embedded BBS directory entry. */
typedef struct {
  const char *name;
  const char *host;
  uint16_t port;
  uint8_t petscii; /**< 1 = C64 PETSCII, 0 = ANSI/ASCII. */
  uint8_t cols;    /**< 40 or 80 columns. */
} bs_bbs_entry_t;

/** @brief Return number of built-in BBS phonebook entries. */
uint8_t bs_bbs_count(void);

/** @brief Return pointer to built-in BBS entry at @p index (or NULL). */
const bs_bbs_entry_t *bs_bbs_get(uint8_t index);

#endif /* BREADSURF_BBS_PHONEBOOK_H */
