/*
 * BreadSurf GEOS - Native GEOS 64/128 Desktop Browser Companion (BREADSURF.CVT)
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
 * @file breadsurf_geos_main.c
 * @brief Clean-room GEOS 64/128 application built with cc65 (`cl65 -t geos-cbm`)
 *        and packaged as an authentic Convert 2.5 `.cvt` container inside
 *        `breadsurf.d81`. Shares BreadSurf's hardened `bs_url_parse()` engine
 *        (rejecting javascript:/file:/data:/CRLF) with native GEOS menus,
 *        dialog boxes, and window chrome.
 */

/* Include standard & BreadSurf headers before <geos.h> because GEOS defines
 * zero-page register macros (e.g. `string` at $24) in <geos/gsym.h>. */
#include <string.h>
#include "breadsurf/url.h"

#include <geos.h>

void do_about(void);
void do_new_tab(void);
void do_home(void);
void do_open_url(void);
void do_quit(void);

#include "breadsurf_geos_res.h"

static char g_url_text[80] = "https://c64ermu.com/retro";
static bs_url_t g_parsed_url;
static unsigned char g_tab_count = 1;

static struct window kClientWin = {16, 199, 0, 319};
static struct window kUrlBarWin = {18, 32, 4, 315};

static void draw_workspace(char *status_line) {
  SetPattern(0);
  InitDrawWindow(&kClientWin);
  Rectangle();

  InitDrawWindow(&kUrlBarWin);
  FrameRectangle(255);
  PutString("URL: ", 28, 8);
  PutString(g_url_text, 28, 34);

  PutString("BreadSurf GEOS 1.0 - C64/C128 Web, IRC & Feeds", 50, 10);
  PutString("Use Navigate menu to enter a URL or open /retro.", 66, 10);
  PutString(status_line, 86, 10);
}

void do_about(void) {
  GotoFirstMenu();
  DlgBoxOk("BreadSurf GEOS V1.0", "Clean-room Apache-2.0 Browser");
  draw_workspace("Ready (GEOS 64/128).");
}

void do_new_tab(void) {
  GotoFirstMenu();
  if (g_tab_count < 4) {
    ++g_tab_count;
    draw_workspace("Opened new GEOS browser tab.");
  } else {
    DlgBoxOk("BreadSurf GEOS", "Maximum 4 tabs reached.");
  }
}

void do_home(void) {
  GotoFirstMenu();
  strcpy(g_url_text, "https://c64ermu.com/retro");
  if (bs_url_parse(g_url_text, &g_parsed_url)) {
    draw_workspace("Validated https://c64ermu.com/retro");
  }
}

void do_open_url(void) {
  GotoFirstMenu();
  if (DlgBoxGetString(g_url_text, sizeof(g_url_text) - 1,
                      "Enter URL (http/https):", "BreadSurf GEOS") == OK) {
    if (bs_url_parse(g_url_text, &g_parsed_url)) {
      draw_workspace("URL validated cleanly (BTM-001 OK).");
    } else {
      DlgBoxOk("Blocked URL", "Unsafe scheme or control chars.");
      strcpy(g_url_text, "https://c64ermu.com/retro");
      draw_workspace("Unsafe URL rejected fail-closed.");
    }
  }
}

void do_quit(void) {
  GotoFirstMenu();
  EnterDeskTop();
}

int main(void) {
  UseSystemFont();
  draw_workspace("Ready - BreadSurf GEOS Companion.");
  DoMenu((struct menu *)&mainMenu);
  MainLoop();
  return 0;
}
