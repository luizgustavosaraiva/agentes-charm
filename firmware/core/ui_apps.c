#include "ui_apps.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_kit.h"

// Nas telas quadradas as medidas são as das de 240×240, com a dica presa ao pé do quadro e tudo centrado em UW / 2.
// Na deitada (WIDE) cada app tem o seu arranjo: o número grande em cima, os botões mais baixos e a dica numa linha.
#define HINT_Y APP_HINT_Y
#define BUTTON_H APP_BUTTON_H

// Os alvos de toque que não são botões da lista (os botões são 0, 1, 2…).
enum { ALARM_TOGGLE = 100, TIMER_MINUS, TIMER_PLUS };

int app_button_hit(const app_buttons_t *bs, int x, int y) {
  for (int i = 0; i < bs->count; i++) {
    const app_button_t *b = &bs->b[i];
    if (x >= b->x && x < b->x + b->w && y >= b->hit_y0 && y < b->hit_y1) return i;
  }
  return -1;
}

// Guarda o botão na lista da tela e nos alvos de toque (o que o simulador mostra).
static void add_button(app_buttons_t *out, app_button_t b) {
  if (out->count >= APP_MAX_BUTTONS) return;
  out->b[out->count++] = b;
  ui_target(out->count - 1, b.label, b.x, b.hit_y0, b.w, b.hit_y1 - b.hit_y0);
}

// Quanto o alvo de um botão de `h` unidades cresce para cima e para baixo até 7 mm (pelo menos 4).
static int grow_of(int h) {
  int grow = (screen_touch_min() - h + 1) / 2;
  return grow < 4 ? 4 : grow;
}

void ui_app_buttons(uint16_t *fb, int y, const char *const *labels, int count, int primary, int focus,
                    app_buttons_t *out) {
  const int h = BUTTON_H, gap = 8, x0 = 12, w = (UW - 2 * x0 - (count - 1) * gap) / (count ? count : 1);
  int grow = grow_of(h);
  char line[40];
  for (int i = 0; i < count && out->count < APP_MAX_BUTTONS; i++) {
    int x = x0 + i * (w + gap);
    bool main = i == primary, lit = i == focus;
    if (lit) round_rect(fb, x - 3, y - 3, w + 6, h + 6, 13, INK);
    round_rect(fb, x, y, w, h, 10, main ? AGENT : RAISED);
    ui_fit(F_BODY, labels[i], w - 8, line, sizeof line);
    draw_text(fb, F_BODY, x + w / 2, y + (h - lh(F_BODY)) / 2, line, main ? ON_AGENT : INK, ALIGN_CENTER);
    add_button(out, (app_button_t){x, y, w, h, y - grow, y + h + grow, labels[i], main});
  }
}

void ui_app_hint(uint16_t *fb, const char *hint, const char *shorter) {
  char line[96];
  int left, right;
  screen_band(HINT_Y, HINT_Y + lh(F_SMALL), 8, &left, &right);
  if (!hint) hint = "";
  if (shorter && text_w(F_SMALL, hint) > right - left) hint = shorter;
  ui_fit(F_SMALL, hint, right - left, line, sizeof line);
  draw_text(fb, F_SMALL, UW / 2, HINT_Y, line, FAINT, ALIGN_CENTER);
}

static void hint_line(uint16_t *fb, const char *hint) { ui_app_hint(fb, hint, NULL); }

void ui_app_title(uint16_t *fb, const char *title) {
  draw_text(fb, F_BODY, UW / 2, WIDE ? 2 : 8, title, MUTED, ALIGN_CENTER);
}

void ui_draw_clock_app(uint16_t *fb, const char *clock, const char *date, const char *alarm, const char *warn,
                       int focus, const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  // A hora grande, a data e o cartão do alarme (um botão inteiro, que abre a edição). Na deitada, sem o título: a hora
  // menor em cima e o cartão mais baixo.
  int big_y = 40, cell = 8, date_y = 106, y = 128, h = 44, warn_y = 178;
  if (WIDE) {
    big_y = 2, cell = 6, date_y = 46, y = 80, h = 34, warn_y = date_y;  // o aviso (2 linhas) no lugar da data
  } else {
    ui_app_title(fb, "Relógio");
  }
  ui_draw_big(fb, UW / 2, big_y, cell, clock[0] ? clock : "--:--", INK, RAISED);
  draw_text(fb, F_BODY, UW / 2, date_y, date, MUTED, ALIGN_CENTER);
  if (focus == 0) round_rect(fb, 9, y - 3, UW - 18, h + 6, 14, INK);
  round_rect(fb, 12, y, UW - 24, h, 12, RAISED);
  int label_y = y + (h - lh(F_SMALL) - lh(F_BODY)) / 2;
  if (!WIDE) label_y = y + 5;
  draw_text(fb, F_SMALL, 24, label_y, "Alarme", FAINT, ALIGN_LEFT);
  draw_text(fb, F_BODY, 24, label_y + lh(F_SMALL), alarm, INK, ALIGN_LEFT);
  // A seta de "abre": dois traços em pixel art.
  for (int i = 0; i < 4; i++) {
    rect(fb, UW - 32 + i * 2, y + h / 2 - 8 + i * 2, 3, 2, MUTED);
    rect(fb, UW - 32 + i * 2, y + h / 2 + 6 - i * 2, 3, 2, MUTED);
  }
  add_button(out, (app_button_t){12, y, UW - 24, h, y - 4, y + h + 4, "Alarme", false});
  if (warn && warn[0]) ui_draw_wrapped_center(fb, F_SMALL, UW / 2, warn_y, UW - 28, warn, WARN, 2);
  hint_line(fb, hint);
}

// O liga/desliga do alarme: o seu retângulo (o alvo de toque é ele com folga).
static rect_t alarm_toggle(void) {
  if (WIDE) return (rect_t){UW - 62, 38, 54, 36};
  return (rect_t){40, 170, UW - 80, 30};
}

void ui_draw_alarm_edit(uint16_t *fb, int hour, int minute, bool on, int field, const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  // Dois campos, cada um com + em cima e − embaixo; o realce dos botões físicos é um sublinhado. Na deitada os campos
  // ficam à esquerda e o liga/desliga à direita deles.
  const int cell = WIDE ? 5 : 7, y = WIDE ? 38 : 70, bh = 30, bw = WIDE ? 64 : 80;
  const int plus_y = WIDE ? 2 : 30, minus_y = WIDE ? y + 7 * cell + 5 : 132;
  const int cols[2] = {WIDE ? 46 : UW / 2 - 54, WIDE ? 128 : UW / 2 + 54};
  const rect_t tg = alarm_toggle();
  if (!WIDE) ui_app_title(fb, "Alarme");
  char text[4];
  for (int i = 0; i < 2; i++) {
    snprintf(text, sizeof text, "%02d", i == 0 ? hour : minute);
    ui_draw_big(fb, cols[i], y, cell, text, on ? INK : MUTED, RAISED);
    if (field == i) round_rect(fb, cols[i] - 34, y + 7 * cell + (WIDE ? 1 : 6), 68, WIDE ? 3 : 4, 2, INK);
    int bx = cols[i] - bw / 2, grow = grow_of(bh);
    round_rect(fb, bx, plus_y, bw, bh, 10, RAISED);
    draw_text(fb, F_TITLE, cols[i], plus_y + (bh - lh(F_TITLE)) / 2, "+", INK, ALIGN_CENTER);
    round_rect(fb, bx, minus_y, bw, bh, 10, RAISED);
    draw_text(fb, F_TITLE, cols[i], minus_y + (bh - lh(F_TITLE)) / 2, "-", INK, ALIGN_CENTER);
    // O − não invade o liga/desliga (embaixo dele, nas quadradas).
    int minus_end = minus_y + bh + grow;
    if (!WIDE && minus_end > tg.y - 6) minus_end = tg.y - 6;
    add_button(out, (app_button_t){bx, plus_y, bw, bh, plus_y - grow, plus_y + bh + 6, "+", false});
    add_button(out, (app_button_t){bx, minus_y, bw, bh, minus_y - 6, minus_end, "-", false});
  }
  ui_draw_big(fb, (cols[0] + cols[1]) / 2, y, cell, ":", on ? INK : MUTED, RAISED);
  if (field == 2) round_rect(fb, tg.x - 3, tg.y - 3, tg.w + 6, tg.h + 6, 14, INK);
  round_rect(fb, tg.x, tg.y, tg.w, tg.h, 12, on ? OK : RAISED);
  const char *state = on ? "Ligado" : "Desligado";
  if (WIDE) {
    ui_draw_wrapped_center(fb, F_SMALL, tg.x + tg.w / 2, tg.y + (tg.h - lh(F_SMALL)) / 2, tg.w - 4, on ? "Liga" : "Desl.",
                           on ? ON_AGENT : MUTED, 1);
  } else {
    draw_text(fb, F_BODY, UW / 2, tg.y + (tg.h - lh(F_BODY)) / 2, state, on ? ON_AGENT : MUTED, ALIGN_CENTER);
  }
  if (WIDE) ui_target(ALARM_TOGGLE, state, tg.x - 6, tg.y - 12, UW - (tg.x - 6), tg.h + 24);
  else ui_target(ALARM_TOGGLE, state, 30, tg.y - 6, UW - 60, 48);
  hint_line(fb, hint);
}

bool ui_alarm_toggle_hit(int x, int y) { return ui_target_at(x, y) == ALARM_TOGGLE; }

void ui_draw_stopwatch(uint16_t *fb, const char *elapsed, const char *const *laps, int lap_count,
                       const char *const *labels, int label_count, int focus, const char *note, bool warn,
                       const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  // Os botões embaixo: até 2 numa fileira; um terceiro (anotar) ocupa a de baixo, inteiro. Entre o tempo e eles, o
  // aviso da anotação, se houver, ou as últimas voltas.
  int max_w = UW - 24, top = 36, row2 = 172, buttons_top = label_count > 2 ? 132 : 172, y = 88;
  if (WIDE) {
    row2 = HINT_Y - 3 - BUTTON_H, buttons_top = label_count > 2 ? row2 - 8 - BUTTON_H : row2, top = 2;
  } else {
    ui_app_title(fb, "Cronômetro");
  }
  int cell = WIDE ? 5 : 6;
  while (cell > 3 && ui_big_width(elapsed, cell) > max_w) cell--;
  ui_draw_big(fb, UW / 2, top, cell, elapsed, INK, RAISED);
  if (WIDE) y = top + 7 * cell + 4;
  int room = (buttons_top - 4 - y) / lh(F_SMALL);
  if (note && note[0]) {
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, y, UW - 28, note, warn ? WARN : OK, room);
  } else {
    for (int i = 0; i < lap_count && i < room; i++, y += lh(F_SMALL))
      draw_text(fb, F_SMALL, UW / 2, y, laps[i], i ? FAINT : MUTED, ALIGN_CENTER);
  }
  ui_app_buttons(fb, buttons_top, labels, label_count < 2 ? label_count : 2, 0, focus, out);
  if (label_count > 2) ui_app_buttons(fb, row2, &labels[2], 1, -1, focus == 2 ? 0 : -1, out);
  hint_line(fb, hint);
}

// Os − e + do Temporizador, ao lado do tempo.
static void timer_adjust(rect_t *minus, rect_t *plus) {
  int y = WIDE ? 4 : 50, h = WIDE ? 36 : 40;
  *minus = (rect_t){4, y, 30, h};
  *plus = (rect_t){UW - 34, y, 30, h};
}

void ui_draw_timer(uint16_t *fb, const char *left, int done_pct, bool adjustable, const char *const *labels,
                   int label_count, int focus, const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  int big_y = 44, bar_y = 112, row = 172;
  if (WIDE) {
    big_y = 4, bar_y = 52, row = HINT_Y - 3 - BUTTON_H;
  } else {
    ui_app_title(fb, "Temporizador");
  }
  ui_draw_big(fb, UW / 2, big_y, WIDE ? 5 : 6, left, INK, RAISED);
  if (adjustable) {  // − e + ao lado do tempo, só com ele parado
    rect_t m, p;
    timer_adjust(&m, &p);
    int grow = grow_of(m.h);
    round_rect(fb, m.x, m.y, m.w, m.h, 10, RAISED);
    draw_text(fb, F_TITLE, m.x + m.w / 2, m.y + m.h / 2 - lh(F_TITLE) / 2, "-", INK, ALIGN_CENTER);
    round_rect(fb, p.x, p.y, p.w, p.h, 10, RAISED);
    draw_text(fb, F_TITLE, p.x + p.w / 2, p.y + p.h / 2 - lh(F_TITLE) / 2, "+", INK, ALIGN_CENTER);
    int top = m.y - grow < 0 ? 0 : m.y - grow;
    if (!WIDE) top = 40;  // as medidas de sempre nas telas quadradas: de 40 a 100, e 46 da borda
    int h = WIDE ? m.h + 2 * grow : 60;
    ui_target(TIMER_MINUS, "-", 0, top, 46, h);
    ui_target(TIMER_PLUS, "+", UW - 46, top, 46, h);
  }
  // A barra do quanto já passou, com o pontilhado dos agentes na parte cheia.
  rect(fb, 30, bar_y, UW - 60, 6, LINE);
  if (done_pct > 0) rect(fb, 30, bar_y, (UW - 60) * (done_pct > 100 ? 100 : done_pct) / 100, 6, WARN);
  ui_app_buttons(fb, row, labels, label_count, 0, focus, out);
  hint_line(fb, hint);
}

int ui_timer_adjust_hit(int x, int y) {
  int id = ui_target_at(x, y);
  return id == TIMER_MINUS ? -1 : id == TIMER_PLUS ? 1 : 0;
}

void ui_draw_calories(uint16_t *fb, const agent_t *agent, const char *who, const char *warn, const char *hint) {
  clear(fb);
  char line[80];
  snprintf(line, sizeof line, "Diga o que comeu para %s", who);
  static const char how[] = "Segure BOOT (ou o dedo na tela) e fale. Ele soma e guarda o dia na conversa.";
  if (WIDE) {  // o agente à esquerda e o que fazer ao lado
    ui_app_title(fb, "Calorias");
    if (agent) ui_draw_mini(fb, agent, 6, 26, 64, UH - 26 - 22, 48, NULL);
    int x = 76, w = UW - 6 - x, cx = x + w / 2, y = 26;
    y += ui_draw_wrapped_center(fb, F_BODY, cx, y, w, line, INK, 2) * lh(F_BODY) + 2;
    bool warned = warn && warn[0];
    int lines = (HINT_Y - 2 - y) / lh(F_SMALL) - (warned ? 1 : 0);
    y += ui_draw_wrapped_center(fb, F_SMALL, cx, y, w, how, MUTED, lines) * lh(F_SMALL);
    if (warned) ui_draw_wrapped_center(fb, F_SMALL, cx, HINT_Y - 2 - lh(F_SMALL), w, warn, WARN, 1);
    hint_line(fb, hint);
    return;
  }
  ui_app_title(fb, "Calorias");
  if (agent) draw_agent(fb, agent, UW / 2 - 26, 42, 52, NULL);
  ui_draw_wrapped_center(fb, F_BODY, UW / 2, 104, UW - 28, line, INK, 2);
  // O como e o aviso até a dica, sem encostar nela (com as letras --hd as linhas são mais altas).
  int warn_n = warn && warn[0] ? ui_count_lines(F_SMALL, warn, UW - 28, 2) : 0;
  int warn_y = warn_n ? HINT_Y - warn_n * lh(F_SMALL) : HINT_Y;
  if (warn_y > 184) warn_y = 184;
  int how_n = (warn_y + 6 - 142) / lh(F_SMALL);  // a última linha pode entrar na folga de baixo da do aviso
  ui_draw_wrapped_center(fb, F_SMALL, UW / 2, 142, UW - 28, how, MUTED, how_n < 3 ? how_n : 3);
  if (warn_n) ui_draw_wrapped_center(fb, F_SMALL, UW / 2, warn_y, UW - 28, warn, WARN, warn_n);
  hint_line(fb, hint);
}

void ui_draw_say_instead(uint16_t *fb, const char *title, const char *why, const char *say, const char *hint) {
  clear(fb);
  ui_app_title(fb, title);
  int y = WIDE ? 24 : 34;
  y += lh(F_SMALL) * ui_draw_wrapped_center(fb, F_SMALL, UW / 2, y, UW - 28, why, WARN, WIDE ? 2 : 4) + (WIDE ? 4 : 10);
  if (!WIDE) {  // na deitada a dica embaixo já diz para segurar BOOT
    draw_text(fb, F_SMALL, UW / 2, y, "Segure BOOT e diga:", MUTED, ALIGN_CENTER);
    y += lh(F_SMALL) + 6;
  }
  int bottom = WIDE ? HINT_Y - 3 : 210 - 6 + (UH - 240);
  round_rect(fb, 12, y, UW - 24, bottom - y, 12, RAISED);
  int lines = (bottom - y - 8) / lh(F_BODY);
  ui_draw_wrapped_center(fb, F_BODY, UW / 2, y + (WIDE ? 4 : 8), UW - 40, say, INK, lines < 4 ? lines : 4);
  hint_line(fb, hint);
}

void ui_draw_shortcut(uint16_t *fb, icon_t icon, const char *name, const char *example, const char *line, bool warn,
                      const char *hint) {
  clear(fb);
  static const char how[] = "Segure BOOT ou o dedo na tela e diga, por exemplo:";
  int bottom = HINT_Y - 2, cx = UW / 2, w = UW - 28, y;
  if (WIDE) {  // o ícone à esquerda; o nome, o exemplo e o aviso ao lado
    int side = 56, x = 10, tx = x + side + 10;
    icon_draw(fb, icon, x, 18, side, NULL);
    w = UW - 6 - tx, cx = tx + w / 2, y = 4;
    draw_text(fb, F_BODY, cx, y, name, INK, ALIGN_CENTER);
    y += lh(F_BODY) + 2;
  } else {
    icon_draw(fb, icon, UW / 2 - 28, 14, 56, NULL);
    y = 76;
    draw_text(fb, F_TITLE, cx, y, name, INK, ALIGN_CENTER);
    y += lh(F_TITLE) + 4;
    y += ui_draw_wrapped_center(fb, F_SMALL, cx, y, w, how, MUTED, 2) * lh(F_SMALL) + 4;
  }
  int line_n = line && line[0] ? ui_count_lines(F_SMALL, line, w, 2) : 0;
  int line_y = bottom - line_n * lh(F_SMALL);
  int card_h = line_y - 6 - y;
  if (card_h > 2 * lh(F_BODY) + 12) card_h = 2 * lh(F_BODY) + 12;
  if (card_h >= lh(F_BODY) + 6) {
    round_rect(fb, cx - w / 2, y, w, card_h, 12, RAISED);
    int lines = (card_h - 6) / lh(F_BODY);
    ui_draw_wrapped_center(fb, F_BODY, cx, y + (card_h - lines * lh(F_BODY)) / 2, w - 12, example, INK, lines);
  }
  if (line_n) ui_draw_wrapped_center(fb, F_SMALL, cx, line_y, w, line, warn ? WARN : OK, line_n);
  hint_line(fb, hint);
}

void ui_draw_recorder(uint16_t *fb, const char *elapsed, const char *status, bool live, bool warn,
                      const char *const *info, int info_count, const char *const *labels, int label_count, int focus,
                      const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  int top = 34, buttons_top = 172, y;
  if (WIDE) {
    top = 2, buttons_top = HINT_Y - 3 - BUTTON_H;
  } else {
    ui_app_title(fb, "Gravador");
  }
  int cell = WIDE ? 5 : 6;
  while (cell > 3 && ui_big_width(elapsed, cell) > UW - 24) cell--;
  ui_draw_big(fb, UW / 2, top, cell, elapsed, live ? INK : MUTED, RAISED);
  y = top + 7 * cell + (WIDE ? 3 : 8);
  // A situação, com o ponto vermelho de gravando à esquerda dela.
  char line[96];
  int room = buttons_top - 4 - y, status_n = room / lh(F_SMALL) > 1 && (!WIDE || warn) ? 2 : 1;  // o motivo de um erro nunca é cortado
  int dot = live ? 8 : 0, w = UW - 28 - (dot ? dot + 6 : 0);
  int n = ui_count_lines(F_SMALL, status, w, status_n);
  if (n == 1) {
    ui_fit(F_SMALL, status, w, line, sizeof line);
    int tw = text_w(F_SMALL, line), x = UW / 2 - (tw + (dot ? dot + 6 : 0)) / 2;
    if (dot) round_rect(fb, x, y + (lh(F_SMALL) - dot) / 2, dot, dot, dot / 2, BAD);
    draw_text(fb, F_SMALL, x + (dot ? dot + 6 : 0), y, line, warn ? WARN : live ? INK : MUTED, ALIGN_LEFT);
  } else {
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, y, UW - 28, status, warn ? WARN : MUTED, n);
  }
  y += n * lh(F_SMALL) + 2;
  for (int i = 0; i < info_count && y + lh(F_SMALL) <= buttons_top - 4; i++, y += lh(F_SMALL)) {
    ui_fit(F_SMALL, info[i], UW - 28, line, sizeof line);
    draw_text(fb, F_SMALL, UW / 2, y, line, FAINT, ALIGN_CENTER);
  }
  ui_app_buttons(fb, buttons_top, labels, label_count < 2 ? label_count : 2, 0, focus, out);
  hint_line(fb, hint);
}

void ui_draw_ringing(uint16_t *fb, icon_t icon, const char *title, const char *detail, float t) {
  clear(fb);
  int wobble = (int)lroundf(6 * sinf(t * 18)) * ((int)(t * 2) % 2 == 0);  // balança em rajadas, como um despertador
  if (WIDE) {  // o ícone à esquerda, o título e o detalhe ao lado
    int side = UH - 50, x = 14, w = UW - 6 - (x + side + 12), cx = x + side + 12 + w / 2;
    icon_draw(fb, icon, x + wobble, 12, side, NULL);
    char fit[120];  // um timer com nome (de uma tela de agente) pode ter um nome longo
    ui_fit(F_TITLE, title, w, fit, sizeof fit);
    draw_text(fb, F_TITLE, cx, 20, fit, INK, ALIGN_CENTER);
    ui_draw_wrapped_center(fb, F_BODY, cx, 20 + lh(F_TITLE) + 4, w, detail, MUTED, 2);
  } else {
    icon_draw(fb, icon, UW / 2 - 40 + wobble, 30, 80, NULL);
    char fit[120];
    ui_fit(F_TITLE, title, UW - 28, fit, sizeof fit);
    draw_text(fb, F_TITLE, UW / 2, 124, fit, INK, ALIGN_CENTER);
    ui_draw_wrapped_center(fb, F_BODY, UW / 2, 152, UW - 28, detail, MUTED, 2);
  }
  hint_line(fb, "Toque ou aperte um botão para parar");
}

void ui_draw_reminder(uint16_t *fb, const ui_reminder_t *r, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  // Quem marcou em cima (o rosto pequeno pula enquanto toca), o texto no meio e os botões embaixo. Na deitada, tudo
  // mais baixo e o motivo do perdido no lugar da linha de baixo do nome.
  const int face = WIDE ? 30 : 46, top = WIDE ? 2 : 8, name_x = 12 + face + 8;
  agent_pose_t pose = {0};
  agent_idle_pose(r->t, 2, r->ringing, &pose);
  if (r->ringing) pose.squash = sinf(r->t * 14) * 0.6f, pose.expression = "surprised";
  int hop = r->ringing ? (int)lroundf(fabsf(sinf(r->t * 7)) * (WIDE ? 3 : 5)) : 0;
  ui_draw_mini(fb, r->who, 12, top - hop + (WIDE ? 0 : 2), face, face, face - (WIDE ? 6 : 8), &pose);
  char line[96], sub[80];
  ui_fit(WIDE ? F_BODY : F_TITLE, r->who->name, UW - name_x - 10, line, sizeof line);
  int name_y = top + (WIDE ? 1 : 4);
  draw_text(fb, WIDE ? F_BODY : F_TITLE, name_x, name_y, line, INK, ALIGN_LEFT);
  if (r->place && !r->missed) snprintf(sub, sizeof sub, "Ao chegar em %s", r->place);
  else snprintf(sub, sizeof sub, r->missed ? "Era às %s" : "Lembrete · %s", r->when);
  int sub_y = name_y + lh(WIDE ? F_BODY : F_TITLE);
  ui_fit(F_SMALL, sub, UW - name_x - 10, line, sizeof line);
  draw_text(fb, F_SMALL, name_x, sub_y, line, r->missed ? WARN : MUTED, ALIGN_LEFT);
  // Os botões e, logo acima, o motivo do perdido ou o que a escolha fez.
  const int row = WIDE ? HINT_Y - 3 - BUTTON_H : 172;
  const bool has_status = r->status && r->status[0];
  const char *note = has_status ? r->status : r->missed && r->why ? r->why : "";
  const char *note_short = has_status ? r->status_short : r->missed ? r->why_short : NULL;
  uint16_t note_color = has_status ? (r->warn ? WARN : OK) : WARN;
  int text_y = sub_y + lh(F_SMALL) + (WIDE ? 4 : 12);
  // A nota usa até 2 linhas, sem tirar do texto a primeira linha dele; se não couber assim, vai a versão curta: o
  // motivo aparece inteiro, nunca cortado.
  int note_max = (row - 6 - 4 - text_y - lh(F_BODY)) / lh(F_SMALL);
  note_max = note_max > 2 ? 2 : note_max < 1 ? 1 : note_max;
  if (note_short && ui_count_lines(F_SMALL, note, UW - 28, note_max + 1) > note_max) note = note_short;
  int note_lines = note[0] ? ui_count_lines(F_SMALL, note, UW - 28, note_max) : 0;
  int note_y = row - 6 - note_lines * lh(F_SMALL);
  int lines = (note_y - 4 - text_y) / lh(F_BODY);
  if (lines < 1) lines = 1;
  ui_draw_wrapped(fb, F_BODY, 16, text_y, UW - 32, r->text, INK, lines);
  if (note_lines) ui_draw_wrapped_center(fb, F_SMALL, UW / 2, note_y, UW - 28, note, note_color, note_lines);
  static const char *const LABELS[] = {"Adiar 10 min", "Ok"};
  ui_app_buttons(fb, row, LABELS, 2, 1, r->focus, out);
  ui_app_hint(fb, r->hint, r->hint_short);
}

void ui_draw_reminder_list(uint16_t *fb, const ui_reminder_row_t *rows, int count, int max, int first, const char *warn,
                           const char *hint, int *shown) {
  clear(fb);
  ui_app_title(fb, "Lembretes");
  *shown = 0;
  char line[96];
  int y = WIDE ? 2 + lh(F_BODY) : 8 + lh(F_BODY) + 2;
  if (count) {
    snprintf(line, sizeof line, "%d de %d guardados no Charm", count, max);
    draw_text(fb, F_SMALL, UW / 2, y, line, FAINT, ALIGN_CENTER);
    y += lh(F_SMALL) + (WIDE ? 2 : 6);
  }
  int warn_lines = warn && warn[0] ? ui_count_lines(F_SMALL, warn, UW - 28, 2) : 0;
  int bottom = HINT_Y - 4 - warn_lines * lh(F_SMALL);
  if (!count) {
    int cy = y + (WIDE ? 4 : 24);
    cy += lh(F_BODY) * ui_draw_wrapped_center(fb, F_BODY, UW / 2, cy, UW - 28, "Nenhum lembrete guardado", INK, 1) + 6;
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, cy, UW - 28,
                           "Peça a um agente, falando pelo Charm: \"me lembra às 15h de ligar pro médico\".", MUTED,
                           (bottom - cy) / lh(F_SMALL));
  }
  // Cada lembrete numa faixa: a hora e quem marcou em cima, o texto embaixo.
  const int row_h = lh(F_BODY) + lh(F_SMALL) + (WIDE ? 4 : 8);
  for (int i = first; i < count && y + row_h <= bottom + (WIDE ? 2 : 4); i++, y += row_h) {
    const ui_reminder_row_t *r = &rows[i];
    round_rect(fb, 10, y, UW - 20, row_h - (WIDE ? 2 : 4), 8, RAISED);
    snprintf(line, sizeof line, r->missed ? "Perdido · era %s · %s" : "%s · %s", r->when, r->who);
    char fit[96];
    ui_fit(F_BODY, line, UW - 36, fit, sizeof fit);
    draw_text(fb, F_BODY, 18, y + 2, fit, r->missed ? WARN : INK, ALIGN_LEFT);
    ui_fit(F_SMALL, r->text, UW - 36, fit, sizeof fit);
    draw_text(fb, F_SMALL, 18, y + 2 + lh(F_BODY), fit, MUTED, ALIGN_LEFT);
    ui_target(i, r->text, 10, y, UW - 20, row_h - (WIDE ? 2 : 4));
    (*shown)++;
  }
  if (count > *shown) {  // há mais: quantos, e como chegar neles
    snprintf(line, sizeof line, "%d a %d de %d", first + 1, first + *shown, count);
    draw_text(fb, F_SMALL, UW - 12, WIDE ? 2 : 10, line, FAINT, ALIGN_RIGHT);
  }
  if (warn_lines) ui_draw_wrapped_center(fb, F_SMALL, UW / 2, HINT_Y - 2 - warn_lines * lh(F_SMALL), UW - 28, warn, WARN,
                                         warn_lines);
  hint_line(fb, hint);
}

int ui_reminder_list_hit(int x, int y) { return ui_target_at(x, y); }
