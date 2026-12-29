/*
 * BreadSurf 64 - JS.OVL ("BSOV" id=6) Real-Hardware Micro-JS + DOM-Lite Overlay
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

#include "breadsurf/bs_hw_js.h"
#include "breadsurf/bs_hw_stage.h"

#include <stddef.h>

/* REU-backed scratch workspace at $8800-$91FF (2,560 B, saved/restored by $CE80). */
#define BS_OVL_SCRATCH_ADDR  ((uint8_t *)0x8800u)
#define BS_OVL_SCRATCH_BYTES 2560u

typedef char bs_js_workspace_fits[
    (sizeof(bs_hw_js_vm_t) <= BS_OVL_SCRATCH_BYTES) ? 1 : -1];

static char *row_ptr(bs_hw_stage_t *st, uint8_t row) {
  char *p = st->lines_base;
  while (row--) {
    p += st->line_stride;
  }
  return p;
}

static void bs_js_apply_stage(bs_hw_stage_t *st) {
  bs_hw_js_vm_t *vm = (bs_hw_js_vm_t *)BS_OVL_SCRATCH_ADDR;
  bs_hw_js_budget_t bud;
  uint8_t i;
  uint8_t n = 0u;
  uint8_t max_cols;
  if (st == NULL || st->lines_base == NULL || st->js_len == 0u ||
      st->line_stride < 2u) {
    return;
  }
  max_cols = (uint8_t)(st->line_stride - 1u);
  bs_hw_js_budget_for_hw(&st->hw, &bud);
  bs_hw_js_init(vm, &bud, "BreadSurf/1.0");
  for (i = 0u; i < st->id_count && i < BS_HW_STAGE_MAX_IDS; ++i) {
    uint8_t row = st->ids[i].line_idx;
    if (row < st->max_lines && bs_hw_js_add_node(vm, st->ids[i].id, row_ptr(st, row))) {
      ++n;
    }
  }
  bs_hw_js_exec(vm, st->js_buf, st->js_len);
  for (i = 0u; i < n; ++i) {
    uint8_t row = st->ids[i].line_idx;
    char *dst = row_ptr(st, row);
    if (vm->nodes[i].hidden) {
      dst[0] = '\0';
    } else {
      const char *txt = vm->nodes[i].text;
      uint8_t k = 0u;
      while (txt[k] != '\0' && k < max_cols) {
        dst[k] = txt[k];
        ++k;
      }
      dst[k] = '\0';
    }
  }
  st->applied_flags |= 2u;
}

typedef struct {
  uint8_t magic[4];
  uint8_t abi_version;
  uint8_t ovl_id;
  void (*apply_stage)(bs_hw_stage_t *);
} bs_js_ovl_vtable_t;

__attribute__((section(".ovl_header"), used))
const bs_js_ovl_vtable_t bs_js_ovl_entry = {
    {'J', 'S', 'V', '1'},
    1u,
    6u,
    bs_js_apply_stage
};
