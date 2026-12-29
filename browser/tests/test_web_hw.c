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
#include "breadsurf/bs_hw_css.h"
#include "breadsurf/bs_hw_js.h"
#include "breadsurf/bs_setup.h"
#include "breadsurf/extmem.h"
#include "breadsurf/web_client.h"

#include <stdio.h>
#include <string.h>

static int g_fail = 0;

#define EXPECT_TRUE(cond)                                                      \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
      ++g_fail;                                                                \
    }                                                                          \
  } while (0)

#define EXPECT_EQ(a, b)                                                        \
  do {                                                                         \
    if ((a) != (b)) {                                                          \
      fprintf(stderr, "FAIL %s:%d: %s (%ld) != %s (%ld)\n", __FILE__,          \
              __LINE__, #a, (long)(a), #b, (long)(b));                         \
      ++g_fail;                                                                \
    }                                                                          \
  } while (0)

static void test_hw_css_mobile_media_and_abuse_guards(void) {
  bs_hw_css_sheet_t sheet;
  bs_hw_css_props_t props;
  const char *css =
      "/* leading comment */"
      ".desk { display: block; color: #ffff00; } "
      "@media (max-width: 600px) { "
      "  .desk { display: none; } "
      "  #hero { font-weight: bold; font-style: italic; color: cyan; } "
      "} "
      "@media (min-width: 1024px) { #hero { display: none; } }";

  bs_hw_css_init(&sheet, 390u, BS_HW_CSS_MAX_RULES);
  bs_hw_css_parse(&sheet, css, (uint16_t)strlen(css));

  /* On mobile viewport (390px): .desk is hidden, #hero is bold+italic+cyan! */
  bs_hw_css_match(&sheet, "div", "", "desk", &props);
  EXPECT_EQ(props.hidden, 1u);

  bs_hw_css_match(&sheet, "div", "hero", "", &props);
  EXPECT_EQ(props.hidden, 0u);
  EXPECT_EQ(props.bold, 1u);
  EXPECT_EQ(props.italic, 1u);
  EXPECT_EQ(props.has_fg, 1u);
  EXPECT_EQ(props.fg_color, 3u); /* C64 Cyan */

  /* STRIDE TB5 Abuse: unterminated comment + 100-rule bomb clamps safely. */
  {
    static char bomb[2048];
    uint16_t p = 0u;
    uint8_t i;
    for (i = 0u; i < 80u && (uint16_t)(p + 24u) < sizeof(bomb); ++i) {
      memcpy(bomb + p, ".r{font-weight:bold;} ", 22u);
      p = (uint16_t)(p + 22u);
    }
    memcpy(bomb + p, "/* unterminated", 15u);
    p = (uint16_t)(p + 15u);
    bomb[p] = '\0';
    bs_hw_css_init(&sheet, 390u, 16u);
    bs_hw_css_parse(&sheet, bomb, p);
    EXPECT_TRUE(sheet.rule_count <= 16u);
  }
}

static void test_hw_js_vm_dom_and_stride_abuse_guards(void) {
  bs_hw_js_vm_t vm;
  bs_hw_js_budget_t bud;
  bs_hw_profile_t cart_hw;

  memset(&cart_hw, 0, sizeof(cart_hw));
  cart_hw.extmem_type = BS_EXTMEM_REU;
  cart_hw.extmem_kb = 65536u;
  cart_hw.ext_reu_64mb = 1u;
  cart_hw.turbo_mhz = 64u;
  cart_hw.has_cart_rom = 1u;

  bs_hw_js_budget_for_hw(&cart_hw, &bud);
  EXPECT_TRUE(bud.max_steps >= 16384u);
  EXPECT_TRUE(bud.reu_heap_slots >= 64u);

  bs_hw_js_init(&vm, &bud, "Mozilla/5.0 Mobile");
  EXPECT_TRUE(bs_hw_js_add_node(&vm, "status", "Loading...") == 1u);
  EXPECT_TRUE(bs_hw_js_add_node(&vm, "cam", "Wait") == 1u);

  {
    const char *script =
        "var n = 2; "
        "var total = n + 3; "
        "if (total == 5) { "
        "  document.getElementById('status').textContent = 'A2 Graz Ready'; "
        "  document.getElementById('cam').style.display = 'none'; "
        "} "
        "location.href = '/webcams/a2';";
    bs_hw_js_exec(&vm, script, (uint16_t)strlen(script));
    EXPECT_EQ(vm.aborted, 0u);
    EXPECT_EQ(strcmp(bs_hw_js_get_text(&vm, "status"), "A2 Graz Ready"), 0);
    EXPECT_EQ(bs_hw_js_is_hidden(&vm, "cam"), 1u);
    EXPECT_EQ(strcmp(vm.redirect_url, "/webcams/a2"), 0);
  }

  /* STRIDE TB5 Abuse 1: infinite while(1){} aborts cleanly at max_steps! */
  bud.max_steps = 128u;
  bs_hw_js_init(&vm, &bud, "BreadSurf/1.0");
  {
    const char *inf = "var i = 0; while (i < 9999) { i += 1; }";
    bs_hw_js_exec(&vm, inf, (uint16_t)strlen(inf));
    EXPECT_EQ(vm.step_limit_hit, 1u);
    EXPECT_EQ(vm.aborted, 1u);
  }

  /* STRIDE TB5 Abuse 2: hostile javascript:/file: location.href rejected! */
  bs_hw_js_init(&vm, &bud, "BreadSurf/1.0");
  {
    const char *evil = "location.href = 'javascript:alert(1)';";
    bs_hw_js_exec(&vm, evil, (uint16_t)strlen(evil));
    EXPECT_EQ(vm.redirect_url[0], '\0');
  }
}

static void test_cartridge_64mb_64mhz_planner_and_cfg_ua(void) {
  bs_hw_profile_t cart_hw;
  bs_hw_profile_t stock_hw;
  bs_cfg_t cfg;
  bs_budget_report_t rep;
  static uint8_t buf[sizeof(bs_cfg_t) + BS_CFG_HDR_BYTES + 16u];
  uint16_t enc_len;
  bs_cfg_t decoded;

  /* 64 MB Extended REU + 64 MHz BreadSurf Cartridge recommends HW CSS + HW JS + Mobile UA! */
  memset(&cart_hw, 0, sizeof(cart_hw));
  cart_hw.extmem_type = BS_EXTMEM_REU;
  cart_hw.extmem_kb = 65536u;
  cart_hw.ext_reu_64mb = 1u;
  cart_hw.turbo_mhz = 64u;
  cart_hw.has_cart_rom = 1u;

  bs_cfg_defaults(&cfg);
  bs_setup_recommend_cfg(&cart_hw, &cfg);
  EXPECT_TRUE((cfg.module_flags & BS_MOD_WEB_CSS) != 0u);
  EXPECT_TRUE((cfg.web_flags & BS_WEB_HW_JS) != 0u);
  EXPECT_EQ(bs_cfg_get_ua_mode(&cfg), BS_UA_MOBILE);
  bs_setup_eval_budget(&cart_hw, &cfg, &rep);
  EXPECT_EQ(rep.fits, 1u);
  EXPECT_EQ(rep.hw_tier, 3u); /* Tier 3 BreadSurf Cartridge */

  /* Round-trip UA mode + HW JS flag through BREADSURF.CFG zero-growth encoding! */
  enc_len = bs_cfg_encode(&cfg, buf, sizeof(buf));
  EXPECT_TRUE(enc_len > 0u);
  EXPECT_EQ(bs_cfg_decode(buf, enc_len, &decoded), 1u);
  EXPECT_EQ(bs_cfg_get_ua_mode(&decoded), BS_UA_MOBILE);
  EXPECT_TRUE((decoded.web_flags & BS_WEB_HW_JS) != 0u);

  /* Stock 64K C64 keeps HW JS off and stays Tier 0. */
  memset(&stock_hw, 0, sizeof(stock_hw));
  stock_hw.turbo_mhz = 1u;
  bs_cfg_defaults(&cfg);
  bs_setup_recommend_cfg(&stock_hw, &cfg);
  EXPECT_EQ((uint8_t)(cfg.web_flags & BS_WEB_HW_JS), 0u);
  bs_setup_eval_budget(&stock_hw, &cfg, &rep);
  EXPECT_EQ(rep.fits, 1u);
  EXPECT_EQ(rep.hw_tier, 0u);

  /* 64 MB Extended REU slot math (2,048 x 32 KiB slots, segment 0..3). */
  bs_extmem_host_configure_ex(BS_EXTMEM_REU, 65536u, 64u);
  EXPECT_EQ(bs_extmem_total_kb(bs_extmem_info()), 65536u);
  EXPECT_EQ(bs_extmem_info()->size_kb, 16384u); /* Legacy 24-bit REU safe */
  EXPECT_EQ(bs_extmem_info()->slot_count, 2048u);
  EXPECT_EQ(bs_extmem_info()->ext_reu_segments, 4u);
  EXPECT_EQ(bs_extmem_info()->turbo_mhz, 64u);
  EXPECT_EQ(bs_extmem_write(2048u, 0u, buf, 4u), 0u); /* OOB slot rejected */

  /* Verify X-BS-UA and X-BS-HW headers emit cleanly from BreadSurf client. */
  {
    uint8_t req[256];
    uint16_t n;
    bs_http_set_client_profile(BS_UA_MOBILE, 3u); /* Mobile + CSS + JS */
    n = bs_http_build_proxy_request("asfinag.at", "/webcams", 0u, NULL, req,
                                    sizeof(req));
    EXPECT_TRUE(n > 0u);
    EXPECT_TRUE(strstr((const char *)req, "X-BS-UA: mobile\r\n") != NULL);
    EXPECT_TRUE(strstr((const char *)req, "X-BS-HW: css,js\r\n") != NULL);
    bs_http_set_client_profile(BS_UA_BREADSURF, 0u); /* Reset for other tests */
  }
}

int run_web_hw_tests(void) {
  g_fail = 0;
  test_hw_css_mobile_media_and_abuse_guards();
  test_hw_js_vm_dom_and_stride_abuse_guards();
  test_cartridge_64mb_64mhz_planner_and_cfg_ua();
  return g_fail;
}
