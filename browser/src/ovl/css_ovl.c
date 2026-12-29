/*
 * BreadSurf 64 - CSS.OVL ("BSOV" id=5) Real-Hardware CSS Cascade Overlay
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

#include "breadsurf/bs_hw_css.h"
#include "breadsurf/bs_hw_stage.h"

#include <stddef.h>

/* REU-backed scratch workspace at $8800-$91FF (2,560 B, saved/restored by $CE80). */
#define BS_OVL_SCRATCH_ADDR  ((uint8_t *)0x8800u)
#define BS_OVL_SCRATCH_BYTES 2560u

typedef char bs_css_workspace_fits[
    (sizeof(bs_hw_css_sheet_t) <= BS_OVL_SCRATCH_BYTES) ? 1 : -1];

static char *row_ptr(bs_hw_stage_t *st, uint8_t row) {
  char *p = st->lines_base;
  while (row--) {
    p += st->line_stride;
  }
  return p;
}

static void bs_css_apply_stage(bs_hw_stage_t *st) {
  bs_hw_css_sheet_t *sh = (bs_hw_css_sheet_t *)BS_OVL_SCRATCH_ADDR;
  bs_hw_css_props_t pr;
  uint8_t i;
  if (st == NULL || st->lines_base == NULL || st->css_len == 0u) {
    return;
  }
  bs_hw_css_init(sh, st->viewport_px, BS_HW_CSS_MAX_RULES);
  bs_hw_css_parse(sh, st->css_buf, st->css_len);
  bs_hw_css_match(sh, "body", NULL, NULL, &pr);
  if (pr.has_bg) {
    *st->page_bg_ptr = pr.bg_color;
  }
  for (i = 0u; i < st->id_count && i < BS_HW_STAGE_MAX_IDS; ++i) {
    uint8_t row = st->ids[i].line_idx;
    if (row >= st->max_lines) {
      continue;
    }
    bs_hw_css_match(sh, "p", st->ids[i].id, NULL, &pr);
    if (pr.hidden) {
      row_ptr(st, row)[0] = '\0';
    } else if (pr.has_fg) {
      st->colors_base[row] = pr.fg_color;
    }
  }
  st->applied_flags |= 1u;
}

typedef struct {
  uint8_t magic[4];
  uint8_t abi_version;
  uint8_t ovl_id;
  void (*apply_stage)(bs_hw_stage_t *);
  void (*init)(bs_hw_css_sheet_t *, uint16_t, uint8_t);
  void (*parse)(bs_hw_css_sheet_t *, const char *, uint16_t);
  void (*match)(const bs_hw_css_sheet_t *, const char *, const char *,
                const char *, bs_hw_css_props_t *);
  uint8_t (*parse_color)(const char *);
} bs_css_ovl_vtable_t;

__attribute__((section(".ovl_header"), used))
const bs_css_ovl_vtable_t bs_css_ovl_entry = {
    {'C', 'S', 'S', '1'},
    1u,
    5u,
    bs_css_apply_stage,
    bs_hw_css_init,
    bs_hw_css_parse,
    bs_hw_css_match,
    bs_hw_css_parse_color
};
