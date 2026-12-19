#include "ui_views.h"

#include <stdio.h>
#include <string.h>

#include "ui_apps.h"
#include "ui_kit.h"

// O arranjo de todas: o título da tela no alto (e, à direita, quanto já foi: "3/8", "2/5"), o conteúdo no meio e a
// dica (ou o que acabou de acontecer) no pé. Nas telas de 240 px: título 6..25, conteúdo 29..212, dica 214.
#define TITLE_Y (WIDE ? 2 : 6)
#define TOP (TITLE_Y + lh(F_BODY) + 4)
#define BOTTOM (APP_HINT_Y - 2)

// Os desenhos pequenos, numa grade de 12×12 como os ícones do menu: os das linhas do cartão e os de cada tipo de
// tela no Mural.
#define GRID 12
static const char *const ICON_ART[VIEW_ICON_COUNT][GRID] = {
    [VIEW_ICON_CALENDAR] = {".#......#...", "############", "#..........#", "############", "#..........#",
                            "#.##.##.##.#", "#..........#", "#.##.##.##.#", "#..........#", "#.##.##....#",
                            "#..........#", "############"},
    [VIEW_ICON_CLOCK] = {"....####....", "..##....##..", ".#........#.", ".#...#....#.", "#....#.....#",
                         "#....#.....#", "#....####..#", "#..........#", ".#........#.", ".#........#.",
                         "..##....##..", "....####...."},
    [VIEW_ICON_CHECK] = {"............", "...........#", "..........##", ".........##.", "........##..",
                         "#......##...", "##....##....", ".##..##.....", "..####......", "...##.......",
                         "............", "............"},
    [VIEW_ICON_ALERT] = {".....##.....", ".....##.....", "....####....", "....#..#....", "...##..##...",
                         "...##..##...", "..###..###..", "..###..###..", ".##########.", ".####..####.",
                         "############", "............"},
    [VIEW_ICON_SUN] = {".....##.....", ".#...##...#.", "..#......#..", "....####....", "...######...",
                       "##.######.##", "##.######.##", "...######...", "....####....", "..#......#..",
                       ".#...##...#.", ".....##....."},
    [VIEW_ICON_RAIN] = {"....####....", "..##....##..", ".#........#.", "#..........#", "#..........#",
                        ".##########.", "............", "..#...#...#.", ".#...#...#..", "............",
                        "...#...#....", "..#...#....."},
    [VIEW_ICON_CLOUD] = {"............", "............", "....####....", "..##....##..", ".#........#.",
                         ".#........##", "#...........", "#..........#", "#..........#", ".##########.",
                         "............", "............"},
    [VIEW_ICON_AGENT] = {"............", "..########..", ".#........#.", ".#........#.", ".#..#..#..#.",
                         ".#..#..#..#.", ".#........#.", ".#.#....#.#.", ".#..####..#.", "..########..",
                         "............", "............"},
};
static const char *const KIND_ART[4][GRID] = {
    [VIEW_LIST] = {"............", "##..#######.", "##..........", "............", "##..#######.",
                   "##..........", "............", "##..#####...", "##..........", "............",
                   "##..######..", "##.........."},
    [VIEW_CARD] = {"############", "#..........#", "#.########.#", "#..........#", "#.######...#",
                   "#..........#", "#.#######..#", "#..........#", "#.####.....#", "#..........#",
                   "############", "............"},
    [VIEW_STEPS] = {"............", "##..........", "##..######..", "............", "....##......",
                    "....##..####", "............", "........##..", "........##..", "............",
                    "............", "............"},
    [VIEW_TIMERS_KIND] = {"....####....", ".....##.....", "...######.#.", "..#......#..", ".#........#.",
                          ".#....#...#.", ".#....#...#.", ".#...##...#.", ".#........#.", "..#......#..",
                          "...######...", "............"},
};

// Um desenho de 12×12 num quadrado de `size` unidades, cada célula um número inteiro de pixels (pixel art não se
// estica torta), centrado nele.
static void glyph(uint16_t *fb, const char *const *art, int x, int y, int size, uint16_t color) {
  int side = su(size), cell = side / GRID;
  if (cell < 1) cell = 1;
  int gx = sx(x) + (side - cell * GRID) / 2, gy = sy(y) + (side - cell * GRID) / 2;
  for (int r = 0; r < GRID; r++)
    for (int c = 0; c < GRID; c++)
      if (art[r][c] == '#') fill_rect(fb, gx + c * cell, gy + r * cell, cell, cell, color);
}

static uint16_t icon_color(view_icon_t icon) {
  switch (icon) {
    case VIEW_ICON_CHECK: return OK;
    case VIEW_ICON_ALERT:
    case VIEW_ICON_SUN: return WARN;
    case VIEW_ICON_CLOUD: return MUTED;
    default: return AGENT;
  }
}

int ui_view_rows(void) {
  int row = screen_touch_min_ceil();
  int n = (BOTTOM - TOP) / row;
  return n < 1 ? 1 : n;
}

// A altura de uma linha da lista: o espaço dividido pelos que cabem (nunca menos de 7 mm).
static int row_height(void) { return (BOTTOM - TOP) / ui_view_rows(); }

// O título à esquerda e, à direita, quanto já foi (`count`, vazio: nada), em `color`.
static void header(uint16_t *fb, const char *title, const char *count, uint16_t color) {
  int x0, x1;
  screen_band(TITLE_Y, TITLE_Y + lh(F_BODY), 10, &x0, &x1);
  int right = count && count[0] ? text_w(F_SMALL, count) + 8 : 0;
  char line[120];
  if (right) draw_text(fb, F_SMALL, x1, TITLE_Y + (lh(F_BODY) - lh(F_SMALL)) / 2 + 1, count, color, ALIGN_RIGHT);
  ui_fit(F_BODY, title, x1 - x0 - 2 * right, line, sizeof line);
  // Centrado no quadro, como o título dos apps; a contagem fica à direita, sem cobrir.
  draw_text(fb, F_BODY, UW / 2, TITLE_Y, line, INK, ALIGN_CENTER);
}

static void footer(uint16_t *fb, const ui_view_t *s, int page, int pages) {
  if (s->status && s->status[0]) {
    char line[120];
    int x0, x1;
    screen_band(APP_HINT_Y, APP_HINT_Y + lh(F_SMALL), 8, &x0, &x1);
    ui_fit(F_SMALL, s->status, x1 - x0, line, sizeof line);
    draw_text(fb, F_SMALL, UW / 2, APP_HINT_Y, line, s->status_warn ? WARN : OK, ALIGN_CENTER);
    return;
  }
  char hint[120], shorter[120];
  const char *h = s->hint ? s->hint : "", *hs = s->hint_short ? s->hint_short : h;
  if (pages > 1) {
    snprintf(hint, sizeof hint, "%d/%d · %s", page + 1, pages, h);
    snprintf(shorter, sizeof shorter, "%d/%d · %s", page + 1, pages, hs);
  } else {
    strlcpy(hint, h, sizeof hint);
    strlcpy(shorter, hs, sizeof shorter);
  }
  ui_app_hint(fb, hint, shorter);
}

// A caixa de marcar: vazia, ou cheia de verde com o visto.
static void checkbox(uint16_t *fb, int x, int y, int side, bool on) {
  if (on) {
    round_rect(fb, x, y, side, side, side / 4, OK);
    glyph(fb, ICON_ART[VIEW_ICON_CHECK], x + 2, y + 2, side - 4, BG_LCD);
  } else {
    round_rect(fb, x, y, side, side, side / 4, MUTED);
    round_rect(fb, x + 2, y + 2, side - 4, side - 4, side / 4 - 1, RAISED);
  }
}

// `text` em até `max` linhas a partir de (x, y), cada uma alinhada por `align` em `x` (a do meio: `x` é o centro): o
// que não cabe termina em reticências na última, em vez de sumir.
static void draw_clamped(uint16_t *fb, const font_t *f, int x, int y, int width, const char *text, uint16_t color,
                         int max, text_align_t align) {
  const char *starts[24];
  int lens[24];
  if (max > 24) max = 24;
  int n = ui_wrap(f, text, width, starts, lens, max);
  bool cut = n == max && starts[n - 1] + lens[n - 1] < text + strlen(text);
  char line[256];
  for (int i = 0; i < n; i++, y += lh(f)) {
    if (i == n - 1 && cut) {
      ui_fit(f, starts[i], width, line, sizeof line);  // o resto todo, cortado com reticências
      if (text_w(f, line) == text_w(f, starts[i])) strlcat(line, "…", sizeof line);
    } else {
      snprintf(line, sizeof line, "%.*s", lens[i], starts[i]);
    }
    draw_text(fb, f, x, y, line, color, align);
  }
}

// `text` quebrado em até `max` linhas na fonte maior que couber em `h` unidades; devolve a fonte e as linhas.
static const font_t *fit_font(const char *text, int width, int h, const font_t *const *sizes, int nfonts, int *lines) {
  for (int k = 0; k < nfonts; k++) {
    int max = h / lh(sizes[k]);
    int n = ui_count_lines(sizes[k], text, width, max + 1);
    if (n <= max) {
      *lines = n;
      return sizes[k];
    }
  }
  const font_t *last = sizes[nfonts - 1];
  *lines = h / lh(last);
  return last;
}

static int draw_list(uint16_t *fb, const ui_view_t *s) {
  const view_t *v = s->v;
  const int per = ui_view_rows(), rows = row_height(), pages = (v->count + per - 1) / per;
  int page = s->page < pages ? s->page : pages - 1;
  int checked = views_checked(v);
  bool all = v->check && checked == v->count;
  char count[16] = "";
  if (v->check) snprintf(count, sizeof count, "%d/%d", checked, v->count);
  header(fb, v->title, count, all ? OK : FAINT);
  const font_t *const sizes[] = {F_BODY, F_SMALL};
  for (int k = 0; k < per; k++) {
    int i = page * per + k;
    if (i >= v->count) break;
    int y = TOP + k * rows, x0, x1;
    screen_band(y, y + rows, 6, &x0, &x1);
    const bool done = v->e[i].done;
    if (s->focus == i) round_rect(fb, x0 - 2, y, x1 - x0 + 4, rows - 2, 14, INK);
    round_rect(fb, x0, y + 2, x1 - x0, rows - 6, 12, RAISED);
    int tx = x0 + 12;
    const int box = 22;
    if (v->check) {
      checkbox(fb, tx, y + (rows - 4 - box) / 2, box, done);
      tx += box + 10;
    } else {
      round_rect(fb, tx + 2, y + (rows - 4) / 2 - 3, 6, 6, 3, AGENT);  // um ponto, sem caixa: só para ler
      tx += 16;
    }
    int lines;
    const font_t *f = fit_font(view_text(v, i), x1 - 10 - tx, rows - 10, sizes, 2, &lines);
    int ty = y + 2 + (rows - 6 - lines * lh(f)) / 2;
    draw_clamped(fb, f, tx, ty, x1 - 10 - tx, view_text(v, i), done ? FAINT : INK, lines, ALIGN_LEFT);
    if (v->check) ui_target(i, view_text(v, i), x0, y, x1 - x0, rows);
  }
  ui_view_t shown = *s;
  if (all && !s->status) shown.status = "Tudo marcado", shown.status_warn = false;
  footer(fb, &shown, page, pages);
  return pages;
}

static int draw_card(uint16_t *fb, const ui_view_t *s) {
  const view_t *v = s->v;
  header(fb, v->title, "", FAINT);
  int x0, x1;
  screen_band(TOP, BOTTOM, 6, &x0, &x1);
  round_rect(fb, x0, TOP, x1 - x0, BOTTOM - 2 - TOP, 14, RAISED);
  const int pad = 10, icon = 16, tx = x0 + pad + icon + 8, tw = x1 - pad - tx;
  int top = TOP + 8, bottom = BOTTOM - 2 - 8;
  if (v->footer != 0xFFFF) {
    bottom -= lh(F_SMALL) + 4;
    char line[120];
    ui_fit(F_SMALL, v->texts + v->footer, x1 - x0 - 2 * pad, line, sizeof line);
    draw_text(fb, F_SMALL, UW / 2, bottom + 4, line, FAINT, ALIGN_CENTER);
  }
  // Cada linha inteira (até 3 quebras) na fonte do corpo; senão na menor; e, se nem assim, cada uma ganha as quebras
  // que couberem, da primeira para a última, e o resto termina em reticências.
  const int room = bottom - top, gap0 = 3;
  int lines[6], want[6];
  const font_t *f = F_BODY;
  for (int pass = 0; pass < 2; pass++) {
    f = pass ? F_SMALL : F_BODY;
    int h = (v->count - 1) * gap0;
    for (int i = 0; i < v->count; i++) {
      want[i] = ui_count_lines(f, view_text(v, i), tw, 3);
      if (want[i] < 1) want[i] = 1;
      lines[i] = want[i];
      h += lines[i] * lh(f);
    }
    if (h <= room) break;
    if (pass == 1) {
      h = (v->count - 1) * gap0 + v->count * lh(f);
      for (int i = 0; i < v->count; i++) lines[i] = 1;
      for (int i = 0; i < v->count; i++)
        while (lines[i] < want[i] && h + lh(f) <= room) lines[i]++, h += lh(f);
    }
  }
  int used = (v->count - 1) * gap0;
  for (int i = 0; i < v->count; i++) used += lines[i] * lh(f);
  // O que sobra vai entre as linhas (até 12), e o bloco fica no meio do cartão.
  int gap = gap0, spare = room - used;
  if (spare > 0 && v->count > 1) {
    int more = spare / (v->count + 1);
    gap += more > 9 ? 9 : more;
    used += (gap - gap0) * (v->count - 1);
  }
  int y = top + (room - used > 0 ? (room - used) / 2 : 0);
  for (int i = 0; i < v->count && y < bottom; i++) {
    view_icon_t ic = (view_icon_t)v->e[i].icon;
    if (ic != VIEW_ICON_NONE) glyph(fb, ICON_ART[ic], x0 + pad, y + (lh(f) - icon) / 2, icon, icon_color(ic));
    else round_rect(fb, x0 + pad + icon / 2 - 3, y + lh(f) / 2 - 3, 6, 6, 3, FAINT);
    draw_clamped(fb, f, tx, y, tw, view_text(v, i), INK, lines[i], ALIGN_LEFT);
    y += lines[i] * lh(f) + gap;
  }
  footer(fb, s, 0, 1);
  return 1;
}

static const char *timer_label(const ui_view_timer_t *t, bool step, char *out, size_t size) {
  switch (t->state) {
    case UI_TIMER_RUNNING: snprintf(out, size, "Pausar · %s", t->clock); break;
    case UI_TIMER_PAUSED: snprintf(out, size, "Continuar · %s", t->clock); break;
    case UI_TIMER_ENDED: snprintf(out, size, "Acabou · recomeçar"); break;
    default: snprintf(out, size, step ? "Iniciar timer · %s" : "Começar · %s", t->clock); break;
  }
  return out;
}

static int draw_steps(uint16_t *fb, const ui_view_t *s) {
  const view_t *v = s->v;
  char count[16];
  bool finished = v->step >= v->count;
  snprintf(count, sizeof count, "%d/%d", finished ? v->count : v->step + 1, v->count);
  header(fb, v->title, count, finished ? OK : FAINT);
  // Os passos em pontos: os feitos cheios, o de agora maior.
  const int dot = 6, dgap = v->count > 14 ? 3 : 5, dots_w = v->count * dot + (v->count - 1) * dgap;
  for (int i = 0; i < v->count; i++) {
    int x = UW / 2 - dots_w / 2 + i * (dot + dgap);
    round_rect(fb, x, TOP, dot, dot, dot / 2, i < v->step || finished ? OK : i == v->step ? AGENT : LINE);
  }
  const int text_top = TOP + dot + 8;
  const int button_y = APP_HINT_Y - 4 - APP_BUTTON_H;
  app_buttons_t bs = {0};
  if (finished) {
    glyph(fb, ICON_ART[VIEW_ICON_CHECK], UW / 2 - 24, text_top + 6, 48, OK);
    draw_text(fb, F_TITLE, UW / 2, text_top + 60, "Pronto!", INK, ALIGN_CENTER);
    char line[96];
    snprintf(line, sizeof line, "%d passos feitos", v->count);
    draw_text(fb, F_BODY, UW / 2, text_top + 60 + lh(F_TITLE), line, MUTED, ALIGN_CENTER);
    const char *labels[] = {"Recomeçar"};
    ui_app_buttons(fb, button_y, labels, 1, -1, s->focus == UI_VIEW_HIT_RESTART ? 0 : -1, &bs);
    ui_targets_reset();  // o alvo vai com o id da tela, não com o índice do botão
    ui_target(UI_VIEW_HIT_RESTART, labels[0], bs.b[0].x, bs.b[0].hit_y0, bs.b[0].w, bs.b[0].hit_y1 - bs.b[0].hit_y0);
    footer(fb, s, 0, 1);
    return 1;
  }
  const view_entry_t *e = &v->e[v->step];
  int text_bottom = (e->seconds ? button_y - 16 : BOTTOM) - 2;
  int x0, x1;
  screen_band(text_top, text_bottom, 12, &x0, &x1);
  const font_t *const sizes[] = {F_TITLE, F_BODY, F_SMALL};
  int lines;
  const font_t *f = fit_font(view_text(v, v->step), x1 - x0, text_bottom - text_top, sizes, 3, &lines);
  int ty = text_top + (text_bottom - text_top - lines * lh(f)) / 2;
  draw_clamped(fb, f, UW / 2, ty, x1 - x0, view_text(v, v->step), INK, lines, ALIGN_CENTER);
  if (e->seconds) {
    char label[48];
    const char *labels[] = {timer_label(&s->timers[0], true, label, sizeof label)};
    bool primary = s->timers[0].state == UI_TIMER_READY || s->timers[0].state == UI_TIMER_ENDED;
    ui_app_buttons(fb, button_y, labels, 1, primary ? 0 : -1, s->focus == UI_VIEW_HIT_TIMER ? 0 : -1, &bs);
    ui_targets_reset();
    ui_target(UI_VIEW_HIT_TIMER, "Timer", bs.b[0].x, bs.b[0].hit_y0, bs.b[0].w, bs.b[0].hit_y1 - bs.b[0].hit_y0);
  }
  footer(fb, s, 0, 1);
  return 1;
}

// O que a célula do timer diz; `narrow`: a célula de um quarto da tela, onde só cabe o essencial.
static const char *timer_state_text(uint8_t state, bool narrow) {
  switch (state) {
    case UI_TIMER_RUNNING: return "toque pausa";
    case UI_TIMER_PAUSED: return narrow ? "pausado" : "pausado · toque segue";
    case UI_TIMER_ENDED: return narrow ? "acabou" : "acabou · toque recomeça";
    default: return "toque começa";
  }
}

static int draw_timers(uint16_t *fb, const ui_view_t *s) {
  const view_t *v = s->v;
  header(fb, v->title, "", FAINT);
  // 1: uma célula inteira; 2: uma em cima da outra; 3 e 4: dois por dois.
  const int n = v->count, cols = n > 2 ? 2 : 1, rows = n > 1 ? 2 : 1, gap = 6;
  int x0, x1;
  screen_band(TOP, BOTTOM, 6, &x0, &x1);
  const int cw = (x1 - x0 - (cols - 1) * gap) / cols, ch = (BOTTOM - 2 - TOP - (rows - 1) * gap) / rows;
  for (int i = 0; i < n; i++) {
    const ui_view_timer_t *t = &s->timers[i];
    int x = x0 + (i % cols) * (cw + gap), y = TOP + (i / cols) * (ch + gap);
    bool lit = t->state == UI_TIMER_RUNNING, ended = t->state == UI_TIMER_ENDED;
    if (s->focus == i) round_rect(fb, x - 3, y - 3, cw + 6, ch + 6, 15, INK);
    round_rect(fb, x, y, cw, ch, 12, lit ? AGENT_SOFT : RAISED);
    char line[100];
    ui_fit(F_SMALL, view_text(v, i), cw - 12, line, sizeof line);
    draw_text(fb, F_SMALL, x + cw / 2, y + 4, line, MUTED, ALIGN_CENTER);
    const char *state = timer_state_text(t->state, false);
    if (text_w(F_SMALL, state) > cw - 8) state = timer_state_text(t->state, true);
    bool state_fits = ch >= lh(F_SMALL) * 2 + 7 * 3 + 12;
    int room_h = ch - lh(F_SMALL) - 8 - (state_fits ? lh(F_SMALL) : 0);
    int cell = 6;
    while (cell > 2 && (ui_big_width(t->clock, cell) > cw - 12 || 7 * cell > room_h)) cell--;
    int by = y + 4 + lh(F_SMALL) + (room_h - 7 * cell) / 2;
    ui_draw_big(fb, x + cw / 2, by, cell, t->clock, ended ? WARN : lit ? INK : MUTED, BG);
    if (state_fits) {
      ui_fit(F_SMALL, state, cw - 8, line, sizeof line);
      draw_text(fb, F_SMALL, x + cw / 2, y + ch - lh(F_SMALL) - 3, line, ended ? WARN : FAINT, ALIGN_CENTER);
    }
    ui_target(i, view_text(v, i), x, y, cw, ch);
  }
  footer(fb, s, 0, 1);
  return 1;
}

static void banner(uint16_t *fb, const char *text) {
  int x0, x1, h = lh(F_BODY) + 6;
  screen_band(TITLE_Y - 2, TITLE_Y - 2 + h, 6, &x0, &x1);
  round_rect(fb, x0, TITLE_Y - 3, x1 - x0, h, 10, AGENT);
  char line[120];
  ui_fit(F_BODY, text, x1 - x0 - 16, line, sizeof line);
  draw_text(fb, F_BODY, UW / 2, TITLE_Y, line, ON_AGENT, ALIGN_CENTER);
}

int ui_draw_view(uint16_t *fb, const ui_view_t *s) {
  clear(fb);
  int pages = 1;
  switch (s->v->kind) {
    case VIEW_LIST: pages = draw_list(fb, s); break;
    case VIEW_CARD: pages = draw_card(fb, s); break;
    case VIEW_STEPS: pages = draw_steps(fb, s); break;
    default: pages = draw_timers(fb, s); break;
  }
  if (s->banner && s->banner[0]) banner(fb, s->banner);
  return pages;
}

int ui_view_hit(int x, int y) { return ui_target_at(x, y); }

// O que a tela é, numa linha: "Lodi · lista, 3 de 8", "Lodi · passo 2 de 5"…
static void summary(const view_t *v, char *out, size_t size) {
  const char *who = v->agent_name[0] ? v->agent_name : "Agente";
  switch (v->kind) {
    case VIEW_LIST:
      if (v->check) snprintf(out, size, "%s · lista, %d de %d", who, views_checked(v), v->count);
      else snprintf(out, size, "%s · lista de %d", who, v->count);
      break;
    case VIEW_CARD: snprintf(out, size, "%s · cartão", who); break;
    case VIEW_STEPS:
      if (v->step >= v->count) snprintf(out, size, "%s · %d passos, feito", who, v->count);
      else snprintf(out, size, "%s · passo %d de %d", who, v->step + 1, v->count);
      break;
    default: snprintf(out, size, "%s · %d timer%s", who, v->count, v->count > 1 ? "s" : ""); break;
  }
  if (views_owed(v)) strlcat(out, " · a enviar", size);
}

int ui_draw_mural(uint16_t *fb, view_t *const *views, int count, int page, int focus, const char *warn,
                  const char *hint) {
  clear(fb);
  ui_app_title(fb, "Mural");
  int warn_lines = warn && warn[0] ? ui_count_lines(F_SMALL, warn, UW - 28, 2) : 0;
  if (!count) {
    int y = TOP + (WIDE ? 4 : 30);
    y += lh(F_BODY) * ui_draw_wrapped_center(fb, F_BODY, UW / 2, y, UW - 28, "Nada no mural", INK, 1) + 6;
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, y, UW - 36,
                           "Peça a um agente, falando pelo Charm: \"põe a lista do mercado no meu Charm\".", MUTED,
                           (APP_HINT_Y - 4 - warn_lines * lh(F_SMALL) - y) / lh(F_SMALL));
  }
  const int rows = row_height(), per = ui_view_rows();
  const int pages = count > per ? (count + per - 1) / per : 1;
  if (page < 0 || page >= pages) page = 0;
  const int first = page * per, shown = count - first < per ? count - first : per;
  for (int i = first; i < first + shown; i++) {
    const view_t *v = views[i];
    int y = TOP + (i - first) * rows, x0, x1;
    screen_band(y, y + rows, 6, &x0, &x1);
    if (focus == i) round_rect(fb, x0 - 2, y, x1 - x0 + 4, rows - 2, 14, INK);
    round_rect(fb, x0, y + 2, x1 - x0, rows - 6, 12, RAISED);
    const int icon = 24, tx = x0 + 12 + icon + 10;
    glyph(fb, KIND_ART[v->kind], x0 + 12, y + (rows - 4 - icon) / 2, icon, AGENT);
    int ty = y + 2 + (rows - 6 - lh(F_BODY) - lh(F_SMALL)) / 2;
    char line[120], sub[120];
    ui_fit(F_BODY, v->title, x1 - 10 - tx, line, sizeof line);
    draw_text(fb, F_BODY, tx, ty, line, INK, ALIGN_LEFT);
    summary(v, sub, sizeof sub);
    ui_fit(F_SMALL, sub, x1 - 10 - tx, line, sizeof line);
    draw_text(fb, F_SMALL, tx, ty + lh(F_BODY), line, views_owed(v) ? WARN : MUTED, ALIGN_LEFT);
    ui_target(i, v->title, x0, y, x1 - x0, rows);
  }
  // O aviso (sem conexão…) vai acima da dica se sobra lugar; com o mural cheio, no lugar dela.
  int below = TOP + shown * rows;
  if (warn_lines && below + warn_lines * lh(F_SMALL) <= APP_HINT_Y - 2) {
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, APP_HINT_Y - 2 - warn_lines * lh(F_SMALL), UW - 28, warn, WARN,
                           warn_lines);
  } else if (warn_lines) {
    char line[120];
    int x0, x1;
    screen_band(APP_HINT_Y, APP_HINT_Y + lh(F_SMALL), 8, &x0, &x1);
    ui_fit(F_SMALL, warn, x1 - x0, line, sizeof line);
    draw_text(fb, F_SMALL, UW / 2, APP_HINT_Y, line, WARN, ALIGN_CENTER);
    return pages;
  }
  if (pages > 1) {
    char line[120];
    snprintf(line, sizeof line, "%d/%d · %s", page + 1, pages, hint);
    ui_app_hint(fb, line, NULL);
  } else {
    ui_app_hint(fb, hint, NULL);
  }
  return pages;
}
