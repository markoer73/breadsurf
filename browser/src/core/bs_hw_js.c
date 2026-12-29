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

#include "breadsurf/bs_hw_js.h"

#include <string.h>

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_JS_NOINLINE __attribute__((noinline))
#else
#define BS_JS_NOINLINE
#endif

typedef struct {
  uint8_t is_str;
  int16_t num;
  char str[BS_HW_JS_STR_MAX];
} js_rval_t;

static bs_hw_js_vm_t *g_vm;
static const char *g_src;
static uint16_t g_len;
static uint16_t g_pos;
static uint8_t g_depth;
static js_rval_t g_acc;
static js_rval_t g_lhs;
static char g_tok[BS_HW_JS_IDENT_MAX];
static char g_tok2[BS_HW_JS_IDENT_MAX];

static BS_JS_NOINLINE uint8_t is_ws(char c) {
  return (c == ' ' || c == '\t' || c == '\r' || c == '\n') ? 1u : 0u;
}

static BS_JS_NOINLINE uint8_t is_id0(char c) {
  return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          c == '_' || c == '$') ? 1u : 0u;
}

static BS_JS_NOINLINE uint8_t is_id1(char c) {
  return (is_id0(c) || (c >= '0' && c <= '9')) ? 1u : 0u;
}

static BS_JS_NOINLINE uint8_t vm_tick(void) {
  if (g_vm->aborted) return 0u;
  if (++g_vm->steps > g_vm->budget.max_steps) {
    g_vm->step_limit_hit = 1u;
    g_vm->aborted = 1u;
    return 0u;
  }
  return 1u;
}

static BS_JS_NOINLINE void skip_ws(void) {
  while (g_pos < g_len) {
    char c = g_src[g_pos];
    if (is_ws(c)) {
      ++g_pos;
    } else if ((uint16_t)(g_pos + 1u) < g_len && c == '/' &&
               g_src[g_pos + 1u] == '/') {
      g_pos = (uint16_t)(g_pos + 2u);
      while (g_pos < g_len && g_src[g_pos] != '\n') ++g_pos;
    } else if ((uint16_t)(g_pos + 1u) < g_len && c == '/' &&
               g_src[g_pos + 1u] == '*') {
      g_pos = (uint16_t)(g_pos + 2u);
      while ((uint16_t)(g_pos + 1u) < g_len &&
             !(g_src[g_pos] == '*' && g_src[g_pos + 1u] == '/')) {
        ++g_pos;
      }
      g_pos = ((uint16_t)(g_pos + 1u) < g_len) ? (uint16_t)(g_pos + 2u) : g_len;
    } else {
      break;
    }
  }
}

static BS_JS_NOINLINE uint8_t read_ident(char *out) {
  uint8_t n = 0u;
  skip_ws();
  if (g_pos >= g_len || !is_id0(g_src[g_pos])) {
    out[0] = '\0';
    return 0u;
  }
  while (g_pos < g_len && is_id1(g_src[g_pos])) {
    if ((uint8_t)(n + 1u) < BS_HW_JS_IDENT_MAX) out[n++] = g_src[g_pos];
    ++g_pos;
  }
  out[n] = '\0';
  return n;
}

static BS_JS_NOINLINE uint8_t match_ch(char ch) {
  skip_ws();
  if (g_pos < g_len && g_src[g_pos] == ch) {
    ++g_pos;
    return 1u;
  }
  return 0u;
}

static BS_JS_NOINLINE uint8_t match_kw(const char *kw) {
  uint16_t saved = g_pos;
  if (read_ident(g_tok2) > 0u && strcmp(g_tok2, kw) == 0) return 1u;
  g_pos = saved;
  return 0u;
}

static BS_JS_NOINLINE void read_str(char *out, uint8_t max_len) {
  char q;
  uint8_t n = 0u;
  skip_ws();
  if (g_pos >= g_len || (g_src[g_pos] != '\'' && g_src[g_pos] != '"')) {
    out[0] = '\0';
    return;
  }
  q = g_src[g_pos++];
  while (g_pos < g_len && g_src[g_pos] != q) {
    char ch = g_src[g_pos++];
    if (ch == '\\' && g_pos < g_len) ch = g_src[g_pos++];
    if ((uint8_t)(n + 1u) < max_len && (uint8_t)ch >= 0x20u && (uint8_t)ch < 0x7Fu) {
      out[n++] = ch;
    }
  }
  if (g_pos < g_len && g_src[g_pos] == q) ++g_pos;
  out[n] = '\0';
}

static BS_JS_NOINLINE bs_hw_js_var_t *find_var(const char *name, uint8_t create) {
  uint8_t i;
  uint8_t lim = g_vm->budget.max_vars;
  if (lim > BS_HW_JS_MAX_VARS) lim = BS_HW_JS_MAX_VARS;
  for (i = 0u; i < lim; ++i) {
    if (g_vm->vars[i].used && strcmp(g_vm->vars[i].name, name) == 0) {
      return &g_vm->vars[i];
    }
  }
  if (!create) return NULL;
  for (i = 0u; i < lim; ++i) {
    if (!g_vm->vars[i].used) {
      memset(&g_vm->vars[i], 0, sizeof(g_vm->vars[i]));
      g_vm->vars[i].used = 1u;
      strncpy(g_vm->vars[i].name, name, BS_HW_JS_IDENT_MAX - 1u);
      return &g_vm->vars[i];
    }
  }
  return NULL;
}

static BS_JS_NOINLINE bs_hw_js_node_t *find_node(const char *id) {
  uint8_t i;
  uint8_t lim = g_vm->budget.max_nodes;
  if (lim > BS_HW_JS_MAX_NODES) lim = BS_HW_JS_MAX_NODES;
  for (i = 0u; i < lim; ++i) {
    if (g_vm->nodes[i].used && strcmp(g_vm->nodes[i].id, id) == 0) {
      return &g_vm->nodes[i];
    }
  }
  return NULL;
}

static BS_JS_NOINLINE uint8_t safe_url(const char *u) {
  uint8_t i;
  if (u[0] == '\0') return 0u;
  for (i = 0u; u[i] != '\0'; ++i) {
    if ((uint8_t)u[i] < 0x20u || (uint8_t)u[i] == 0x7Fu) return 0u;
  }
  if (u[0] == '/' && u[1] != '/') return 1u;
  if (strncmp(u, "http://", 7u) == 0 || strncmp(u, "https://", 8u) == 0) return 1u;
  return 0u;
}

static void eval_expr(void);

static BS_JS_NOINLINE void eval_primary(void) {
  memset(&g_acc, 0, sizeof(g_acc));
  if (!vm_tick() || g_depth >= 8u) {
    g_vm->aborted = 1u;
    return;
  }
  skip_ws();
  if (g_pos >= g_len) return;

  if (g_src[g_pos] == '\'' || g_src[g_pos] == '"') {
    g_acc.is_str = 1u;
    read_str(g_acc.str, BS_HW_JS_STR_MAX);
    return;
  }
  if ((g_src[g_pos] >= '0' && g_src[g_pos] <= '9') ||
      (g_src[g_pos] == '-' && (uint16_t)(g_pos + 1u) < g_len &&
       g_src[g_pos + 1u] >= '0' && g_src[g_pos + 1u] <= '9')) {
    uint8_t neg = 0u;
    int16_t v = 0;
    if (g_src[g_pos] == '-') { neg = 1u; ++g_pos; }
    while (g_pos < g_len && g_src[g_pos] >= '0' && g_src[g_pos] <= '9') {
      v = (int16_t)((v << 3) + (v << 1) + (int16_t)(g_src[g_pos++] - '0'));
    }
    g_acc.num = neg ? (int16_t)(-v) : v;
    return;
  }
  if (g_src[g_pos] == '(') {
    ++g_pos;
    ++g_depth;
    eval_expr();
    --g_depth;
    (void)match_ch(')');
    return;
  }
  if (is_id0(g_src[g_pos])) {
    read_ident(g_tok2);
    if (strcmp(g_tok2, "true") == 0) { g_acc.num = 1; return; }
    if (strcmp(g_tok2, "false") == 0) { g_acc.num = 0; return; }
    if (strcmp(g_tok2, "navigator") == 0 && match_ch('.')) {
      read_ident(g_tok2);
      if (strcmp(g_tok2, "userAgent") == 0) {
        g_acc.is_str = 1u;
        strncpy(g_acc.str, g_vm->user_agent, BS_HW_JS_STR_MAX - 1u);
      }
      return;
    }
    {
      bs_hw_js_var_t *v = find_var(g_tok2, 0u);
      if (v != NULL) {
        g_acc.is_str = v->is_str;
        g_acc.num = v->num;
        strncpy(g_acc.str, v->str, BS_HW_JS_STR_MAX - 1u);
      }
    }
  }
}

static BS_JS_NOINLINE void eval_add(void) {
  eval_primary();
  while (vm_tick()) {
    char op;
    skip_ws();
    if (g_pos >= g_len) break;
    op = g_src[g_pos];
    if ((op == '+' || op == '-') && (uint16_t)(g_pos + 1u) < g_len &&
        g_src[g_pos + 1u] != '=' && g_src[g_pos + 1u] != op) {
      ++g_pos;
      g_lhs = g_acc;
      eval_primary();
      if (op == '+' && (g_lhs.is_str || g_acc.is_str)) {
        uint8_t cur = (uint8_t)strlen(g_lhs.str);
        uint8_t room = (cur < (uint8_t)(BS_HW_JS_STR_MAX - 1u))
                           ? (uint8_t)(BS_HW_JS_STR_MAX - 1u - cur)
                           : 0u;
        g_lhs.is_str = 1u;
        if (room > 0u) strncat(g_lhs.str, g_acc.str, room);
        g_acc = g_lhs;
      } else {
        g_acc.is_str = 0u;
        g_acc.num = (op == '+') ? (int16_t)(g_lhs.num + g_acc.num)
                                : (int16_t)(g_lhs.num - g_acc.num);
      }
    } else {
      break;
    }
  }
}

static BS_JS_NOINLINE void eval_expr(void) {
  eval_add();
  skip_ws();
  if (g_pos >= g_len) return;
  if ((uint16_t)(g_pos + 1u) < g_len &&
      ((g_src[g_pos] == '=' && g_src[g_pos + 1u] == '=') ||
       (g_src[g_pos] == '!' && g_src[g_pos + 1u] == '='))) {
    uint8_t neg = (g_src[g_pos] == '!') ? 1u : 0u;
    uint8_t eq;
    g_pos = (uint16_t)(g_pos + 2u);
    if (g_pos < g_len && g_src[g_pos] == '=') ++g_pos;
    g_lhs = g_acc;
    eval_add();
    eq = (g_lhs.is_str && g_acc.is_str) ? (uint8_t)(strcmp(g_lhs.str, g_acc.str) == 0)
                                        : (uint8_t)(g_lhs.num == g_acc.num);
    g_acc.is_str = 0u;
    g_acc.num = neg ? (eq ? 0 : 1) : (eq ? 1 : 0);
  } else if (g_src[g_pos] == '<' || g_src[g_pos] == '>') {
    char op = g_src[g_pos++];
    uint8_t eq_ok = 0u;
    if (g_pos < g_len && g_src[g_pos] == '=') { eq_ok = 1u; ++g_pos; }
    g_lhs = g_acc;
    eval_add();
    g_acc.is_str = 0u;
    if (op == '<') g_acc.num = eq_ok ? (g_lhs.num <= g_acc.num) : (g_lhs.num < g_acc.num);
    else g_acc.num = eq_ok ? (g_lhs.num >= g_acc.num) : (g_lhs.num > g_acc.num);
  }
}

static BS_JS_NOINLINE void skip_stmt(void) {
  skip_ws();
  if (g_pos >= g_len) return;
  if (g_src[g_pos] == '{') {
    uint8_t d = 1u;
    ++g_pos;
    while (g_pos < g_len && d > 0u) {
      if (g_src[g_pos] == '{') ++d;
      else if (g_src[g_pos] == '}') --d;
      ++g_pos;
    }
    return;
  }
  while (g_pos < g_len && g_src[g_pos] != ';' && g_src[g_pos] != '}') ++g_pos;
  if (g_pos < g_len && g_src[g_pos] == ';') ++g_pos;
}

static void exec_stmt(void);

static BS_JS_NOINLINE void exec_block(void) {
  if (!match_ch('{')) {
    exec_stmt();
    return;
  }
  while (g_pos < g_len && vm_tick()) {
    skip_ws();
    if (g_pos >= g_len || g_src[g_pos] == '}') {
      if (g_pos < g_len) ++g_pos;
      break;
    }
    exec_stmt();
  }
}

static BS_JS_NOINLINE void exec_doc(void) {
  bs_hw_js_node_t *nd;
  if (!match_ch('.')) return;
  read_ident(g_tok2);
  if (strcmp(g_tok2, "getElementById") != 0) { skip_stmt(); return; }
  (void)match_ch('(');
  read_str(g_tok2, BS_HW_JS_IDENT_MAX);
  (void)match_ch(')');
  nd = find_node(g_tok2);
  if (!match_ch('.')) return;
  read_ident(g_tok2);
  if (strcmp(g_tok2, "textContent") == 0 || strcmp(g_tok2, "innerText") == 0 ||
      strcmp(g_tok2, "innerHTML") == 0) {
    if (match_ch('=')) {
      eval_expr();
      if (nd != NULL) {
        strncpy(nd->text, g_acc.str, BS_HW_JS_STR_MAX - 1u);
        nd->text[BS_HW_JS_STR_MAX - 1u] = '\0';
      }
    }
  } else if (strcmp(g_tok2, "style") == 0 && match_ch('.')) {
    read_ident(g_tok2);
    if (match_ch('=')) {
      eval_expr();
      if (nd != NULL && strcmp(g_tok2, "display") == 0) {
        nd->hidden = (strcmp(g_acc.str, "none") == 0) ? 1u : 0u;
      }
    }
  }
  (void)match_ch(';');
}

static BS_JS_NOINLINE void exec_stmt(void) {
  if (!vm_tick()) return;
  skip_ws();
  if (g_pos >= g_len) return;
  if (g_src[g_pos] == ';') { ++g_pos; return; }
  if (g_src[g_pos] == '{') { exec_block(); return; }

  if (match_kw("var") || match_kw("let") || match_kw("const")) {
    if (read_ident(g_tok) > 0u) {
      bs_hw_js_var_t *v = find_var(g_tok, 1u);
      memset(&g_acc, 0, sizeof(g_acc));
      if (match_ch('=')) eval_expr();
      if (v != NULL) {
        v->is_str = g_acc.is_str;
        v->num = g_acc.num;
        strncpy(v->str, g_acc.str, BS_HW_JS_STR_MAX - 1u);
      }
    }
    (void)match_ch(';');
    return;
  }

  if (match_kw("if")) {
    uint8_t truth;
    (void)match_ch('(');
    eval_expr();
    (void)match_ch(')');
    truth = g_acc.is_str ? (uint8_t)(g_acc.str[0] != '\0')
                         : (uint8_t)(g_acc.num != 0);
    if (truth) {
      exec_block();
      if (match_kw("else")) skip_stmt();
    } else {
      skip_stmt();
      if (match_kw("else")) exec_block();
    }
    return;
  }

  if (match_kw("while")) {
    uint16_t cp, bp, ap;
    (void)match_ch('(');
    cp = g_pos;
    while (g_pos < g_len && g_src[g_pos] != ')') ++g_pos;
    if (g_pos < g_len) ++g_pos;
    bp = g_pos;
    skip_stmt();
    ap = g_pos;
    while (vm_tick()) {
      g_pos = cp;
      eval_expr();
      if (!(g_acc.is_str ? (g_acc.str[0] != '\0') : (g_acc.num != 0))) break;
      g_pos = bp;
      exec_block();
    }
    g_pos = ap;
    return;
  }

  if (read_ident(g_tok) > 0u) {
    if (strcmp(g_tok, "document") == 0) { exec_doc(); return; }
    if (strcmp(g_tok, "location") == 0 && match_ch('.')) {
      read_ident(g_tok2);
      if (strcmp(g_tok2, "href") == 0 && match_ch('=')) {
        eval_expr();
        if (g_acc.is_str && safe_url(g_acc.str)) {
          strncpy(g_vm->redirect_url, g_acc.str, BS_HW_JS_URL_MAX - 1u);
          g_vm->redirect_url[BS_HW_JS_URL_MAX - 1u] = '\0';
        }
      }
      (void)match_ch(';');
      return;
    }
    skip_ws();
    if (g_pos < g_len &&
        (g_src[g_pos] == '=' ||
         ((uint16_t)(g_pos + 1u) < g_len &&
          (g_src[g_pos] == '+' || g_src[g_pos] == '-') &&
          g_src[g_pos + 1u] == '='))) {
      char op = g_src[g_pos++];
      bs_hw_js_var_t *v;
      if (op != '=') ++g_pos;
      v = find_var(g_tok, 1u);
      eval_expr();
      if (v != NULL) {
        if (op == '=') {
          v->is_str = g_acc.is_str;
          v->num = g_acc.num;
          strncpy(v->str, g_acc.str, BS_HW_JS_STR_MAX - 1u);
        } else if (op == '+') {
          v->num = (int16_t)(v->num + g_acc.num);
        } else {
          v->num = (int16_t)(v->num - g_acc.num);
        }
      }
    }
    (void)match_ch(';');
    return;
  }
  ++g_pos;
}

void bs_hw_js_budget_for_hw(const bs_hw_profile_t *hw, bs_hw_js_budget_t *out) {
  memset(out, 0, sizeof(*out));
  if (hw != NULL && (hw->ext_reu_64mb != 0u || hw->turbo_mhz >= 64u ||
                     hw->extmem_kb >= 65536u)) {
    out->hw_tier = 3u;
    out->max_steps = 32768u;
    out->max_nodes = BS_HW_JS_MAX_NODES;
    out->max_vars = BS_HW_JS_MAX_VARS;
    out->reu_heap_slots = 128u;
    return;
  }
  if (hw != NULL && hw->turbo_mhz >= 20u) {
    out->hw_tier = 2u;
    out->max_steps = 4096u;
    out->max_nodes = BS_HW_JS_MAX_NODES;
    out->max_vars = BS_HW_JS_MAX_VARS;
    out->reu_heap_slots = 16u;
    return;
  }
  if (hw != NULL && hw->extmem_type != BS_EXTMEM_NONE && hw->extmem_kb >= 256u) {
    out->hw_tier = 1u;
    out->max_steps = 256u;
    out->max_nodes = 8u;
    out->max_vars = 8u;
    out->reu_heap_slots = 2u;
    return;
  }
  out->hw_tier = 0u;
  out->max_steps = 64u;
  out->max_nodes = 4u;
  out->max_vars = 4u;
  out->reu_heap_slots = 0u;
}

void bs_hw_js_init(bs_hw_js_vm_t *vm, const bs_hw_js_budget_t *budget,
                   const char *user_agent) {
  memset(vm, 0, sizeof(*vm));
  if (budget != NULL) {
    vm->budget = *budget;
  } else {
    vm->budget.max_steps = 256u;
    vm->budget.max_nodes = BS_HW_JS_MAX_NODES;
    vm->budget.max_vars = BS_HW_JS_MAX_VARS;
  }
  if (user_agent != NULL) {
    strncpy(vm->user_agent, user_agent, BS_HW_JS_STR_MAX - 1u);
  }
}

uint8_t bs_hw_js_add_node(bs_hw_js_vm_t *vm, const char *id, const char *text) {
  uint8_t i;
  uint8_t lim = vm->budget.max_nodes;
  if (lim > BS_HW_JS_MAX_NODES) lim = BS_HW_JS_MAX_NODES;
  for (i = 0u; i < lim; ++i) {
    if (!vm->nodes[i].used) {
      memset(&vm->nodes[i], 0, sizeof(vm->nodes[i]));
      vm->nodes[i].used = 1u;
      strncpy(vm->nodes[i].id, id, BS_HW_JS_IDENT_MAX - 1u);
      if (text != NULL) strncpy(vm->nodes[i].text, text, BS_HW_JS_STR_MAX - 1u);
      return 1u;
    }
  }
  return 0u;
}

void bs_hw_js_exec(bs_hw_js_vm_t *vm, const char *src, uint16_t len) {
  if (vm == NULL || src == NULL || len == 0u) return;
  g_vm = vm;
  g_src = src;
  g_len = len;
  g_pos = 0u;
  g_depth = 0u;
  while (g_pos < g_len && vm_tick()) {
    exec_stmt();
  }
}

const char *bs_hw_js_get_text(const bs_hw_js_vm_t *vm, const char *id) {
  uint8_t i;
  if (vm == NULL || id == NULL) return "";
  for (i = 0u; i < BS_HW_JS_MAX_NODES; ++i) {
    if (vm->nodes[i].used && strcmp(vm->nodes[i].id, id) == 0) {
      return vm->nodes[i].text;
    }
  }
  return "";
}

uint8_t bs_hw_js_is_hidden(const bs_hw_js_vm_t *vm, const char *id) {
  uint8_t i;
  if (vm == NULL || id == NULL) return 0u;
  for (i = 0u; i < BS_HW_JS_MAX_NODES; ++i) {
    if (vm->nodes[i].used && strcmp(vm->nodes[i].id, id) == 0) {
      return vm->nodes[i].hidden;
    }
  }
  return 0u;
}
