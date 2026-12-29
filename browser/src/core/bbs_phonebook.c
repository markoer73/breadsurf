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

#include "breadsurf/bbs_phonebook.h"

#include <stddef.h>

static const bs_bbs_entry_t kBuiltinBbs[] = {
    {"c64ermu Demo", "bbs.c64ermu.online", 6400u, 1u, 40u},
    {"Particles BBS", "particlesbbs.dyndns.org", 6400u, 1u, 40u},
    {"Cottonwood", "cottonwood.servebbs.com", 6502u, 1u, 40u},
    {"Borderline", "borderlinebbs.dyndns.org", 6400u, 1u, 40u},
    {"Heatwave", "heatwave.ddns.net", 9640u, 1u, 80u},
    {"Underground", "theunderground.us", 6400u, 1u, 40u},
    {"8-Bit Boyz", "bbs.8bitboyz.com", 6400u, 1u, 40u},
    {"Antidote BBS", "antidote.hopto.org", 64128u, 1u, 40u}
};

uint8_t bs_bbs_count(void) {
  return (uint8_t)(sizeof(kBuiltinBbs) / sizeof(kBuiltinBbs[0]));
}

const bs_bbs_entry_t *bs_bbs_get(uint8_t index) {
  if (index >= bs_bbs_count()) {
    return NULL;
  }
  return &kBuiltinBbs[index];
}
