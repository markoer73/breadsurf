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
 * @file bs_hw_js.h
 * @brief Real-hardware on-Commodore Micro-JS + DOM-Lite VM packaged into
 *        "BSOV" overlay JS.OVL (id=6, <= 8 KiB) scaling dynamically with
 *        C64/C128 REU, 20 MHz SuperCPU, and 64 MB / 64 MHz BreadSurf Cartridge.
 */

#ifndef BREADSURF_BS_HW_JS_H
#define BREADSURF_BS_HW_JS_H

#include "breadsurf/bs_setup.h"

#include <stdint.h>

#define BS_HW_JS_MAX_VARS   16u
#define BS_HW_JS_MAX_NODES  16u
#define BS_HW_JS_IDENT_MAX  16u
#define BS_HW_JS_STR_MAX    44u
#define BS_HW_JS_URL_MAX    64u

/** @brief Hardware-scaled execution limits computed from detected Commodore HW. */
typedef struct {
  uint16_t max_steps;      /**< Step budget (256..32768 scaled by MHz). */
  uint8_t max_nodes;       /**< Active DOM-lite nodes in fast RAM. */
  uint8_t max_vars;        /**< Active VM variable slots. */
  uint16_t reu_heap_slots; /**< Extended REU 32 KiB slots reserved for JS/CSS cache. */
  uint8_t hw_tier;         /**< 0=Stock 64K, 1=REU/C128, 2=20MHz SCPU, 3=64MB/64MHz Cart. */
} bs_hw_js_budget_t;

typedef struct {
  uint8_t used;
  uint8_t is_str;
  char name[BS_HW_JS_IDENT_MAX];
  int16_t num;
  char str[BS_HW_JS_STR_MAX];
} bs_hw_js_var_t;

typedef struct {
  uint8_t used;
  uint8_t hidden;
  uint8_t fg_color;
  char id[BS_HW_JS_IDENT_MAX];
  char text[BS_HW_JS_STR_MAX];
} bs_hw_js_node_t;

/** @brief Self-contained zero-malloc Micro-JS VM state for 6510 / 65816 CPUs. */
typedef struct {
  bs_hw_js_budget_t budget;
  uint16_t steps;
  uint8_t step_limit_hit;
  uint8_t aborted;
  char user_agent[BS_HW_JS_STR_MAX];
  char redirect_url[BS_HW_JS_URL_MAX];
  bs_hw_js_var_t vars[BS_HW_JS_MAX_VARS];
  bs_hw_js_node_t nodes[BS_HW_JS_MAX_NODES];
} bs_hw_js_vm_t;

/** @brief Compute dynamic VM & REU heap budgets from detected Commodore hardware. */
void bs_hw_js_budget_for_hw(const bs_hw_profile_t *hw, bs_hw_js_budget_t *out);

/** @brief Reset VM state with @p budget and active @p user_agent string. */
void bs_hw_js_init(bs_hw_js_vm_t *vm, const bs_hw_js_budget_t *budget,
                   const char *user_agent);

/** @brief Register a DOM-Lite node addressable via document.getElementById(id). */
uint8_t bs_hw_js_add_node(bs_hw_js_vm_t *vm, const char *id, const char *text);

/** @brief Execute a bounded JavaScript snippet directly on the 6510/65816 CPU. */
void bs_hw_js_exec(bs_hw_js_vm_t *vm, const char *src, uint16_t len);

/** @brief Read back updated textContent for DOM node @p id (or "" if missing). */
const char *bs_hw_js_get_text(const bs_hw_js_vm_t *vm, const char *id);

/** @brief Return 1 if DOM node @p id was hidden via style.display='none'. */
uint8_t bs_hw_js_is_hidden(const bs_hw_js_vm_t *vm, const char *id);

#endif /* BREADSURF_BS_HW_JS_H */
