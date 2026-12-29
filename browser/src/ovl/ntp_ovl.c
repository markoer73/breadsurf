/*
 * BreadSurf 64 - NTP.OVL ("BSOV" id=7) Real-Hardware SNTP & Cookie Expiry Overlay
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

#include "breadsurf/ntp_client.h"

#include <stddef.h>

/* REU-backed scratch workspace at $8800 (saved/restored by $CE80 trampoline).
 * The 16-entry cookie expiry table (192 B) persists in REU Bank 2 at $A000. */
#define BS_NTP_SCRATCH_TABLE ((bs_ntp_cookie_exp_t *)0x8800u)
#define BS_NTP_TABLE_BYTES   ((uint16_t)(sizeof(bs_ntp_cookie_exp_t) * BS_NTP_EXPIRY_SLOTS))

static void reu_table_dma(uint8_t cmd) {
  *(volatile uint8_t *)0xDF0Bu = 0x00u; /* Segment 0 */
  *(volatile uint8_t *)0xDF02u = 0x00u; /* C64 lo = $00 */
  *(volatile uint8_t *)0xDF03u = 0x88u; /* C64 hi = $88 ($8800) */
  *(volatile uint8_t *)0xDF04u = 0x00u; /* REU lo = $00 */
  *(volatile uint8_t *)0xDF05u = 0xA0u; /* REU hi = $A0 ($A000) */
  *(volatile uint8_t *)0xDF06u = 0x02u; /* REU Bank 2 */
  *(volatile uint8_t *)0xDF07u = (uint8_t)(BS_NTP_TABLE_BYTES & 0xFFu);
  *(volatile uint8_t *)0xDF08u = (uint8_t)(BS_NTP_TABLE_BYTES >> 8);
  *(volatile uint8_t *)0xDF09u = 0x00u;
  *(volatile uint8_t *)0xDF0Au = 0x00u;
  *(volatile uint8_t *)0xDF01u = cmd;   /* $90 STASH / $91 FETCH */
}

static void bs_ntp_apply_stage(bs_ntp_stage_t *st) {
  if (st == NULL) {
    return;
  }
  if (st->op != BS_NTP_OP_RESET) {
    reu_table_dma(0x91u); /* FETCH 192 B table from REU Bank 2 $A000 -> $8800 */
  }
  bs_ntp_cookie_eval_table(BS_NTP_SCRATCH_TABLE, st);
  reu_table_dma(0x90u);   /* STASH updated 192 B table $8800 -> REU Bank 2 $A000 */
}

typedef struct {
  uint8_t magic[4];
  uint8_t abi_version;
  uint8_t ovl_id;
  void (*apply_stage)(bs_ntp_stage_t *);
  uint8_t (*build_request)(uint8_t[BS_NTP_PKT_BYTES], const uint8_t[8]);
  uint8_t (*parse_reply)(const uint8_t *, uint16_t, const uint8_t[8], uint32_t *);
  uint8_t (*parse_http_date)(const char *, uint8_t, uint32_t *);
} bs_ntp_ovl_vtable_t;

__attribute__((section(".ovl_header"), used))
const bs_ntp_ovl_vtable_t bs_ntp_ovl_entry = {
    {'N', 'T', 'P', '1'},
    1u,
    7u,
    bs_ntp_apply_stage,
    bs_ntp_build_request,
    bs_ntp_parse_reply,
    bs_ntp_parse_http_date
};
