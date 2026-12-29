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

#include <stdio.h>

int run_url_tests(void);
int run_tabs_tests(void);
int run_extmem_tests(void);
int run_sid_sfx_tests(void);
int run_mouse_tests(void);
int run_net_tests(void);
int run_html_tests(void);
int run_bbs_phonebook_tests(void);
int run_m3b_tests(void);
int run_m3c_tests(void);
int run_m2b_tests(void);
int run_m4_tests(void);
int run_cookies_tests(void);
int run_style_palette_tests(void);
int run_m6_tests(void);
int run_m6_extras_tests(void);
int run_clip_tests(void);
int run_web_hw_tests(void);
int run_ntp_tests(void);
int run_cnp_tests(void);

int main(void) {
  int failures = 0;
  failures += run_url_tests();
  failures += run_tabs_tests();
  failures += run_extmem_tests();
  failures += run_sid_sfx_tests();
  failures += run_mouse_tests();
  failures += run_net_tests();
  failures += run_html_tests();
  failures += run_bbs_phonebook_tests();
  failures += run_m3b_tests();
  failures += run_m3c_tests();
  failures += run_m2b_tests();
  failures += run_m4_tests();
  failures += run_cookies_tests();
  failures += run_style_palette_tests();
  failures += run_m6_tests();
  failures += run_m6_extras_tests();
  failures += run_clip_tests();
  failures += run_web_hw_tests();
  failures += run_ntp_tests();
  failures += run_cnp_tests();
  if (failures == 0) {
    printf("[PASS] All BreadSurf 64 host C unit & security tests passed!\n");
    return 0;
  }
  fprintf(stderr, "[FAIL] %d BreadSurf 64 test assertion(s) failed.\n",
          failures);
  return 1;
}
