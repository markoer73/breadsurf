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

#include "breadsurf/bs_cfg.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/extmem.h"

#include <stddef.h>
#include <string.h>

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_CFG_NOINLINE __attribute__((noinline))
#else
#define BS_CFG_NOINLINE
#endif

static BS_CFG_NOINLINE void put_le16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)(v >> 8);
}

static BS_CFG_NOINLINE uint16_t get_le16(const uint8_t *p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint8_t is_valid_nic_base(uint16_t base) {
  return (base == 0x0000u || base == 0xDE00u || base == 0xDE10u ||
          base == 0xDF00u || base == 0xDF80u)
             ? 1u
             : 0u;
}

static uint8_t is_valid_host_ip(const uint8_t ip[4]) {
  if ((ip[0] | ip[1] | ip[2] | ip[3]) == 0u) {
    return 0u;
  }
  if ((ip[0] & ip[1] & ip[2] & ip[3]) == 0xFFu) {
    return 0u;
  }
  return 1u;
}

#ifndef BREADSURF_CFG_LITE
static BS_CFG_NOINLINE uint8_t is_clean_str(const char *s, uint16_t max_bytes,
                                            uint8_t forbid_semi) {
  uint16_t i;
  for (i = 0u; i < max_bytes; ++i) {
    uint8_t c = (uint8_t)s[i];
    if (c == 0u) {
      return 1u;
    }
    if (c < 0x20u || c == 0x7Fu) {
      return 0u;
    }
    if (forbid_semi && c == ';') {
      return 0u;
    }
  }
  return 0u;
}
#endif /* !BREADSURF_CFG_LITE */

#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
#include "breadsurf/web_client.h"
extern bs_page_doc_t g_doc;
extern bs_tab_manager_t g_tabs;
#define CFG_G  ((bs_cfg_t *)&g_doc)
#define MGR_G  (&g_tabs)
#endif

BS_CFG_NOINLINE void bs_cfg_defaults(bs_cfg_t *cfg) {
#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
  (void)cfg;
  cfg = CFG_G;
#endif
  memset(cfg, 0, sizeof(*cfg));
  cfg->dhcp_on_boot = 1u;
  cfg->ip[0] = 10u; cfg->ip[2] = 2u; cfg->ip[3] = 15u;
  cfg->netmask[0] = 255u; cfg->netmask[1] = 255u; cfg->netmask[2] = 255u;
  cfg->gateway[0] = 10u; cfg->gateway[2] = 2u; cfg->gateway[3] = 2u;
  cfg->dns[0] = 10u; cfg->dns[2] = 2u; cfg->dns[3] = 3u;
  cfg->cols = 40u;
  cfg->mouse_port = 1u;
  cfg->sid_sfx = 1u;
  cfg->module_flags = BS_MOD_DEFAULT;
  cfg->web_flags = BS_WEB_DEFAULT;
  cfg->tab_limit = BS_TAB_LIMIT_AUTO;
  cfg->cache_overlay_split = BS_SPLIT_BALANCED;
  cfg->boot_delay_sec = BS_BOOT_DELAY_DEFAULT;
  cfg->vdc_mode = BS_VDC_MODE_DEFAULT;
}

uint16_t bs_cfg_checksum16(const uint8_t *data, uint16_t len) {
  uint16_t h = 0x9E37u;
  uint16_t i;
  for (i = 0u; i < len; ++i) {
    h ^= (uint16_t)data[i];
    h = (uint16_t)((h << 5) | (h >> 11));
    h = (uint16_t)(h + 0x1B87u);
  }
  return h;
}

static const uint8_t kCfgMagic[6] = {
    BS_CFG_MAGIC_0, BS_CFG_MAGIC_1, BS_CFG_MAGIC_2, BS_CFG_MAGIC_3,
    BS_CFG_VERSION, 0u
};

uint16_t bs_cfg_encode(const bs_cfg_t *cfg, uint8_t *out, uint16_t max_len) {
  const uint16_t payload_len = (uint16_t)sizeof(bs_cfg_t);
  const uint16_t total = (uint16_t)(BS_CFG_HDR_BYTES + payload_len);
  const uint8_t *src;
  uint8_t *dst;
  uint16_t k;
#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
  (void)cfg;
  cfg = CFG_G;
#endif
  src = (const uint8_t *)cfg;
  if (cfg == NULL || out == NULL || max_len < total) {
    return 0u;
  }
  dst = out + BS_CFG_HDR_BYTES;
  for (k = payload_len; k > 0u; --k) {
    dst[k - 1u] = src[k - 1u];
  }
  memcpy(out, kCfgMagic, 6u);
  put_le16(out + 6u, payload_len);
  put_le16(out + 8u, bs_cfg_checksum16(out + BS_CFG_HDR_BYTES, payload_len));
  return total;
}

uint8_t bs_cfg_decode(const uint8_t *in, uint16_t len, bs_cfg_t *out) {
  const uint16_t payload_len = (uint16_t)sizeof(bs_cfg_t);
  const uint16_t total = (uint16_t)(BS_CFG_HDR_BYTES + payload_len);
  uint8_t i, h;

#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
  (void)out;
  out = CFG_G;
#endif
  if (out == NULL) {
    return 0u;
  }
  if (in == NULL || len < total) {
    goto fail;
  }
  if (memcmp(in, kCfgMagic, 5u) != 0 || get_le16(in + 6u) != payload_len ||
      bs_cfg_checksum16(in + BS_CFG_HDR_BYTES, payload_len) != get_le16(in + 8u)) {
    goto fail;
  }
  memcpy((uint8_t *)out, in + BS_CFG_HDR_BYTES, payload_len);

  if (out->net_mode > BS_NET_MODE_STATIC || out->dhcp_on_boot > 1u ||
      !is_valid_host_ip(out->ip) || !is_valid_nic_base(out->nic_base) ||
      (out->cols != BS_COLS_40 && out->cols != BS_COLS_80 &&
       out->cols != BS_COLS_VDC) ||
      out->vdc_mode > BS_VDC_MODE_640X400I || out->input_mode > 3u ||
      (out->mouse_port != 1u && out->mouse_port != 2u) ||
      bs_cfg_get_ua_mode(out) > BS_UA_DESKTOP ||
      out->tab_limit > BS_TAB_LIMIT_MAX ||
      out->cache_overlay_split > BS_SPLIT_MAX_OVL ||
      out->boot_delay_sec > BS_BOOT_DELAY_MAX ||
      out->tab_count > BS_CFG_MAX_TABS ||
      (out->tab_count > 0u && out->active_index >= out->tab_count) ||
      out->dl_active > 1u) {
    goto fail;
  }
#ifndef BREADSURF_CFG_LITE
  if (out->ntp_enabled > 1u) {
    goto fail;
  }
  if (out->dl_active &&
      (!is_clean_str(out->dl_filename, BS_DL_NAME_MAX, 0u) ||
       !is_clean_str(out->dl_url, BS_TAB_URL_MAX + 1u, 0u))) {
    goto fail;
  }
  for (i = 0u; i < out->tab_count; ++i) {
    const bs_cfg_tab_t *t = &out->tabs[i];
    if (t->kind > BS_TAB_ABOUT || t->hist_count > BS_TAB_HIST_MAX ||
        (t->hist_count > 0u && t->hist_pos >= t->hist_count) ||
        !is_clean_str(t->title, BS_TAB_TITLE_MAX + 1u, 0u) ||
        !is_clean_str(t->url, BS_TAB_URL_MAX + 1u, 0u)) {
      goto fail;
    }
    for (h = 0u; h < t->hist_count; ++h) {
      if (!is_clean_str(t->hist_urls[h], BS_TAB_URL_MAX + 1u, 0u)) {
        goto fail;
      }
    }
  }
#else
  (void)h;
  for (i = 0u; i < out->tab_count; ++i) {
    bs_cfg_tab_t *t = &out->tabs[i];
    t->title[BS_TAB_TITLE_MAX] = '\0';
    t->url[BS_TAB_URL_MAX] = '\0';
    if (t->kind > BS_TAB_ABOUT || t->hist_count > BS_TAB_HIST_MAX ||
        (t->hist_count > 0u && t->hist_pos >= t->hist_count)) {
      goto fail;
    }
  }
#endif
  return 1u;

fail:
  bs_cfg_defaults(out);
  return 0u;
}

void bs_cfg_capture_tabs(bs_cfg_t *cfg, const bs_tab_manager_t *mgr) {
  uint8_t i, out_i = 0u;
  const bs_tab_t *src;
#ifndef BS_HIST_IN_IORAM
  const char (*hsrc)[BS_TAB_HIST_MAX][BS_TAB_URL_MAX + 1u];
#endif
  bs_cfg_tab_t *dst;
#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
  (void)cfg;
  (void)mgr;
  cfg = CFG_G;
  mgr = MGR_G;
#endif
  src = mgr->tabs;
#ifndef BS_HIST_IN_IORAM
  hsrc = mgr->hist_urls;
#endif
  dst = cfg->tabs;
  cfg->tab_count = 0u;
  cfg->active_index = 0u;
  for (i = 0u; i < BS_MAX_TABS_HARD && out_i < BS_CFG_MAX_TABS;
       ++i, ++src
#ifndef BS_HIST_IN_IORAM
       , ++hsrc
#endif
  ) {
    if (!src->in_use) {
      continue;
    }
    if (i == mgr->active_index) {
      cfg->active_index = out_i;
    }
    dst->in_use = 1u;
    dst->kind = (uint8_t)src->kind;
    dst->upstream_https = src->upstream_https;
    dst->scroll_row = src->scroll_row;
    dst->hist_count = src->hist_count;
    dst->hist_pos = src->hist_pos;
    memcpy(dst->title, src->title, BS_TAB_TITLE_MAX + 1u);
    memcpy(dst->url, src->url, BS_TAB_URL_MAX + 1u);
#ifdef BS_HIST_IN_IORAM
    {
      uint8_t h;
      for (h = 0u; h < BS_TAB_HIST_MAX; ++h) {
        bs_tabs_hist_get(mgr, i, h, dst->hist_urls[h]);
      }
    }
#else
    memcpy(dst->hist_urls, *hsrc, sizeof(dst->hist_urls));
#endif
    ++dst;
    ++out_i;
  }
  cfg->tab_count = out_i;
}

void bs_cfg_restore_tabs(const bs_cfg_t *cfg, bs_tab_manager_t *mgr) {
  uint8_t i;
  const bs_cfg_tab_t *src;
#if defined(BREADSURF_CFG_LITE) && !defined(BREADSURF_HOST_TEST)
  (void)cfg;
  (void)mgr;
  cfg = CFG_G;
  mgr = MGR_G;
#endif
  src = cfg->tabs;
  for (i = 0u; i < cfg->tab_count && i < BS_CFG_MAX_TABS; ++i, ++src) {
    uint8_t slot;
    bs_tab_t *t;
    if (!src->in_use) {
      continue;
    }
    slot = bs_tabs_open(mgr, (bs_tab_kind_t)src->kind, src->title, src->url);
    if (slot == 0xFFu) {
      break;
    }
    t = bs_tabs_at(mgr, slot);
    t->upstream_https = src->upstream_https;
    t->scroll_row = src->scroll_row;
    if (src->hist_count > 0u) {
      t->hist_count = src->hist_count;
      t->hist_pos = src->hist_pos;
#ifdef BS_HIST_IN_IORAM
      {
        uint8_t h;
        for (h = 0u; h < BS_TAB_HIST_MAX; ++h) {
          bs_tabs_hist_set(mgr, slot, h, src->hist_urls[h]);
        }
      }
#else
      memcpy(&mgr->hist_urls[0][0][0] + (uint16_t)slot * sizeof(src->hist_urls),
             src->hist_urls, sizeof(src->hist_urls));
#endif
    }
  }
  if (cfg->active_index < mgr->tab_count) {
    (void)bs_tabs_activate(mgr, cfg->active_index);
  }
}

uint8_t bs_handoff_encode(const bs_dhcp_handoff_t *h, uint8_t *out,
                          uint8_t max_len) {
  if (h == NULL || out == NULL || max_len < BS_HANDOFF_BYTES) {
    return 0u;
  }
  out[0] = 'B'; out[1] = 'S'; out[2] = 'D'; out[3] = 'H';
  memcpy(out + 4u, h, sizeof(bs_dhcp_handoff_t));
  put_le16(out + 4u + sizeof(bs_dhcp_handoff_t),
           bs_cfg_checksum16(out + 4u, (uint16_t)sizeof(bs_dhcp_handoff_t)));
  return BS_HANDOFF_BYTES;
}

uint8_t bs_handoff_decode(const uint8_t *in, uint8_t len,
                          bs_dhcp_handoff_t *out) {
  if (in == NULL || out == NULL || len < BS_HANDOFF_BYTES) {
    return 0u;
  }
  if (in[0] != 'B' || in[1] != 'S' || in[2] != 'D' || in[3] != 'H' ||
      bs_cfg_checksum16(in + 4u, (uint16_t)sizeof(bs_dhcp_handoff_t)) !=
          get_le16(in + 4u + sizeof(bs_dhcp_handoff_t))) {
    return 0u;
  }
  memcpy(out, in + 4u, sizeof(bs_dhcp_handoff_t));
  return 1u;
}

#ifndef BREADSURF_CFG_LITE
uint32_t bs_jiffy_delta24(uint32_t start, uint32_t now) {
  return (now - start) & 0x00FFFFFFu;
}

static uint32_t mul60(uint32_t x) {
  return (x << 6) - (x << 2);
}

/* Pure shift/add UTC epoch conversion (zero __mulsi3/__udivsi3, 1970..2099). */
uint32_t bs_rtc_ymd_to_epoch(uint16_t year, uint8_t month, uint8_t day,
                             uint8_t hour, uint8_t min, uint8_t sec) {
  static const uint8_t kDim[12] = {31u, 28u, 31u, 30u, 31u, 30u,
                                   31u, 31u, 30u, 31u, 30u, 31u};
  uint16_t y;
  uint8_t m;
  uint32_t days = 0u;
  uint32_t total;
  if (year < 1970u || year > 2099u || month < 1u || month > 12u ||
      day < 1u || day > 31u) {
    return 0u;
  }
  for (y = 1970u; y < year; ++y) {
    days += ((y & 3u) == 0u) ? 366u : 365u;
  }
  for (m = 1u; m < month; ++m) {
    days += kDim[m - 1u];
    if (m == 2u && (year & 3u) == 0u) {
      ++days;
    }
  }
  days += (uint32_t)(day - 1u);
  total = ((days << 4) + (days << 3)) + hour; /* * 24 + hour */
  total = mul60(total) + min;
  total = mul60(total) + sec;
  return total;
}

void bs_lease_init(bs_lease_timer_t *lt, uint8_t hz, uint32_t now_jiffy,
                   uint32_t now_epoch, uint32_t t1_sec, uint32_t t2_sec) {
  lt->hz = (hz == 60u) ? 60u : 50u;
  lt->jiffy_rem = 0u;
  lt->elapsed_sec = 0u;
  lt->start_jiffy = now_jiffy & 0x00FFFFFFu;
  lt->last_jiffy = lt->start_jiffy;
  lt->start_epoch = now_epoch;
  lt->t1_sec = t1_sec;
  lt->t2_sec = t2_sec;
}

void bs_lease_tick(bs_lease_timer_t *lt, uint32_t now_jiffy, uint32_t now_epoch) {
  uint32_t delta = bs_jiffy_delta24(lt->last_jiffy, now_jiffy);
  uint16_t hz = lt->hz;
  lt->last_jiffy = now_jiffy & 0x00FFFFFFu;
  while (delta >= hz) {
    delta -= hz;
    ++lt->elapsed_sec;
  }
  lt->jiffy_rem = (uint16_t)(lt->jiffy_rem + (uint16_t)delta);
  while (lt->jiffy_rem >= hz) {
    lt->jiffy_rem = (uint16_t)(lt->jiffy_rem - hz);
    ++lt->elapsed_sec;
  }
  (void)now_epoch;
}

BS_CFG_NOINLINE uint32_t bs_lease_elapsed_sec(const bs_lease_timer_t *lt,
                                              uint32_t now_epoch) {
  if (lt->start_epoch > 0u && now_epoch >= lt->start_epoch) {
    return now_epoch - lt->start_epoch;
  }
  return lt->elapsed_sec;
}

uint8_t bs_lease_state(const bs_lease_timer_t *lt, uint32_t now_epoch) {
  uint32_t elapsed = bs_lease_elapsed_sec(lt, now_epoch);
  if (lt->t2_sec > 0u && elapsed >= lt->t2_sec) {
    return BS_LEASE_T2_DUE;
  }
  if (lt->t1_sec > 0u && elapsed >= lt->t1_sec) {
    return BS_LEASE_T1_DUE;
  }
  return BS_LEASE_OK;
}

uint8_t bs_cfg_should_run_dhcp_on_boot(const bs_cfg_t *cfg,
                                       bs_nic_type_t nic,
                                       uint8_t returned_from_dhcp,
                                       uint8_t cfg_found,
                                       uint32_t rtc_now_epoch,
                                       uint8_t arp_gw_alive) {
  if (cfg->net_mode == BS_NET_MODE_STATIC || returned_from_dhcp ||
      (nic != BS_NIC_RRNET && nic != BS_NIC_TFE)) {
    return 0u;
  }
  if (!cfg_found || cfg->dhcp_on_boot) {
    return 1u;
  }
  if (rtc_now_epoch > 0u && cfg->lease_start_epoch > 0u && cfg->lease_t1_sec > 0u) {
    return (rtc_now_epoch >= cfg->lease_start_epoch + cfg->lease_t1_sec) ? 1u : 0u;
  }
  return arp_gw_alive ? 0u : 1u;
}
#endif /* !BREADSURF_CFG_LITE */

uint8_t bs_chain_swap_key_action(uint8_t key) {
  if (key == 0x0Du || key == 0x20u) {
    return BS_SWAP_RETRY;
  }
  if (key == 0x03u || key == 0x1Bu) {
    return BS_SWAP_CANCEL;
  }
  return BS_SWAP_WAIT;
}

#ifdef BREADSURF_HOST_TEST
uint8_t bs_chain_swap_run_loop(const char *name, uint8_t name_len, uint8_t dev,
                               uint8_t succeed_on_try,
                               const uint8_t *keys, uint8_t key_count,
                               uint8_t *out_tries, uint8_t *out_prompts) {
  uint8_t tries = 0u;
  uint8_t prompts = 0u;
  uint8_t kpos = 0u;
  (void)name;
  (void)name_len;
  (void)dev;
  for (;;) {
    ++tries;
    if (succeed_on_try != 0u && tries >= succeed_on_try) {
      if (out_tries) *out_tries = tries;
      if (out_prompts) *out_prompts = prompts;
      return 1u;
    }
    ++prompts;
    for (;;) {
      uint8_t act;
      if (kpos >= key_count) {
        if (out_tries) *out_tries = tries;
        if (out_prompts) *out_prompts = prompts;
        return 0u;
      }
      act = bs_chain_swap_key_action(keys[kpos++]);
      if (act == BS_SWAP_RETRY) {
        break;
      }
      if (act == BS_SWAP_CANCEL) {
        if (out_tries) *out_tries = tries;
        if (out_prompts) *out_prompts = prompts;
        return 0u;
      }
    }
  }
}
#endif

#ifndef BREADSURF_HOST_TEST

#ifndef BREADSURF_CFG_LITE
#define UCI_CTRL (*(volatile uint8_t *)0xDF1Cu)
#define UCI_CMD  (*(volatile uint8_t *)0xDF1Du)
#define UCI_DATA (*(volatile uint8_t *)0xDF1Eu)

uint32_t bs_rtc_read_epoch(void) {
  uint8_t id = UCI_CMD;
  uint8_t buf[7];
  uint16_t spins;
  uint8_t i;

  if ((id != 0xC9u && id != 0x49u) || (UCI_CTRL & 0x30u) != 0x00u) {
    return 0u;
  }
  UCI_CMD = 0x01u;
  UCI_CMD = 0x26u;
  UCI_CMD = 0x01u;
  UCI_CTRL = 0x01u;
  for (spins = 0u; spins < 4000u && (UCI_CTRL & 0x80u) == 0u; ++spins) {
  }
  if ((UCI_CTRL & 0x80u) == 0u || (UCI_CTRL & 0x08u) != 0u) {
    UCI_CTRL = 0x04u;
    return 0u;
  }
  for (i = 0u; i < 7u; ++i) {
    buf[i] = UCI_DATA;
  }
  UCI_CTRL = 0x02u;
  return bs_rtc_ymd_to_epoch((uint16_t)(1900u + buf[0]), buf[1], buf[2],
                             buf[4], buf[5], buf[6]);
}
#endif /* !BREADSURF_CFG_LITE */

#ifndef BREADSURF_CFG_LITE
static BS_CFG_NOINLINE uint16_t extmem_cfg_io(uint8_t *buf, uint16_t len_or_max,
                                              uint8_t is_write) {
  const bs_extmem_info_t *ext = bs_extmem_info();
  uint16_t slot;
  uint8_t hdr[2];
  uint16_t len;
  if (ext->slot_count < 2u || buf == NULL || len_or_max < BS_CFG_HDR_BYTES ||
      len_or_max > 4096u) {
    return 0u;
  }
  slot = (uint16_t)(ext->slot_count - 1u);
  if (is_write) {
    put_le16(hdr, len_or_max);
    return (bs_extmem_write(slot, 0u, hdr, 2u) &&
            bs_extmem_write(slot, 2u, buf, len_or_max))
               ? len_or_max
               : 0u;
  }
  if (!bs_extmem_read(slot, 0u, hdr, 2u)) {
    return 0u;
  }
  len = get_le16(hdr);
  if (len < BS_CFG_HDR_BYTES || len > len_or_max ||
      !bs_extmem_read(slot, 2u, buf, len)) {
    return 0u;
  }
  return len;
}

uint8_t bs_cfg_save_extmem(const uint8_t *buf, uint16_t len) {
  return (extmem_cfg_io((uint8_t *)buf, len, 1u) != 0u) ? 1u : 0u;
}

uint16_t bs_cfg_load_extmem(uint8_t *buf, uint16_t max_len) {
  return extmem_cfg_io(buf, max_len, 0u);
}
#endif /* !BREADSURF_CFG_LITE */

uint8_t bs_cfg_save_disk(uint8_t dev, const uint8_t *buf, uint16_t len) {
  return (dev >= 8u && buf != NULL && len > 0u)
             ? bs_asm_kernal_save_file(BS_CFG_FILENAME, 13u, dev, buf, len)
             : 0u;
}

uint16_t bs_cfg_load_disk(uint8_t dev, uint8_t *buf, uint16_t max_len) {
  return (dev >= 8u && buf != NULL && max_len >= BS_CFG_HDR_BYTES)
             ? bs_asm_kernal_load_file(BS_CFG_FILENAME, 13u, dev, buf,
                                       max_len)
             : 0u;
}

#endif /* BREADSURF_HOST_TEST */
