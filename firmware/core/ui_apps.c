#include "ui_apps.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_kit.h"

#define HIT_MIN_UM 7000  // a altura mínima de um alvo de toque
#define HINT_Y 214

int app_button_hit(const app_buttons_t *bs, int x, int y) {
  for (int i = 0; i < bs->count; i++) {
    const app_button_t *b = &bs->b[i];
    if (x >= b->x && x < b->x + b->w && y >= b->hit_y0 && y < b->hit_y1) return i;
  }
  return -1;
}

// Uma fileira de até 3 botões lado a lado em `y`, com o alvo de toque crescendo para cima e para baixo até 7 mm.
static void button_row(uint16_t *fb, int y, const char *const *labels, int count, int primary, int focus,
                       app_buttons_t *out) {
  const int h = 34, gap = 8, x0 = 12, w = (SCREEN_UNITS - 2 * x0 - (count - 1) * gap) / (count ? count : 1);
  int grow = (screen_um_units(HIT_MIN_UM) - h + 1) / 2;
  if (grow < 4) grow = 4;
  char line[40];
  for (int i = 0; i < count && out->count < APP_MAX_BUTTONS; i++) {
    int x = x0 + i * (w + gap);
    bool main = i == primary, lit = i == focus;
    if (lit) round_rect(fb, x - 3, y - 3, w + 6, h + 6, 13, INK);
    round_rect(fb, x, y, w, h, 10, main ? AGENT : RAISED);
    ui_fit(F_BODY, labels[i], w - 8, line, sizeof line);
    draw_text(fb, F_BODY, x + w / 2, y + (h - lh(F_BODY)) / 2, line, main ? ON_AGENT : INK, ALIGN_CENTER);
    out->b[out->count++] = (app_button_t){x, y, w, h, y - grow, y + h + grow, labels[i], main};
  }
}

static void hint_line(uint16_t *fb, const char *hint) {
  char line[96];
  int left, right;
  screen_band(HINT_Y, HINT_Y + lh(F_SMALL), 8, &left, &right);
  ui_fit(F_SMALL, hint ? hint : "", right - left, line, sizeof line);
  draw_text(fb, F_SMALL, SCREEN_UNITS / 2, HINT_Y, line, FAINT, ALIGN_CENTER);
}

static void title_line(uint16_t *fb, const char *title) {
  draw_text(fb, F_BODY, SCREEN_UNITS / 2, 8, title, MUTED, ALIGN_CENTER);
}

void ui_draw_clock_app(uint16_t *fb, const char *clock, const char *date, const char *alarm, const char *warn,
                       int focus, const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  title_line(fb, "Relógio");
  ui_draw_big(fb, SCREEN_UNITS / 2, 40, 8, clock[0] ? clock : "--:--", INK, RAISED);
  draw_text(fb, F_BODY, SCREEN_UNITS / 2, 106, date, MUTED, ALIGN_CENTER);
  // O cartão do alarme: um botão inteiro, que abre a edição.
  int y = 128, h = 44;
  if (focus == 0) round_rect(fb, 9, y - 3, SCREEN_UNITS - 18, h + 6, 14, INK);
  round_rect(fb, 12, y, SCREEN_UNITS - 24, h, 12, RAISED);
  draw_text(fb, F_SMALL, 24, y + 5, "Alarme", FAINT, ALIGN_LEFT);
  draw_text(fb, F_BODY, 24, y + 5 + lh(F_SMALL), alarm, INK, ALIGN_LEFT);
  // A seta de "abre": dois traços em pixel art.
  for (int i = 0; i < 4; i++) {
    rect(fb, SCREEN_UNITS - 32 + i * 2, y + h / 2 - 8 + i * 2, 3, 2, MUTED);
    rect(fb, SCREEN_UNITS - 32 + i * 2, y + h / 2 + 6 - i * 2, 3, 2, MUTED);
  }
  out->b[out->count++] = (app_button_t){12, y, SCREEN_UNITS - 24, h, y - 4, y + h + 4, "Alarme", false};
  if (warn && warn[0]) ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, 178, 212, warn, WARN, 2);
  hint_line(fb, hint);
}

void ui_draw_alarm_edit(uint16_t *fb, int hour, int minute, bool on, int field, const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  title_line(fb, "Alarme");
  // Dois campos, cada um com + em cima e − embaixo; o realce dos botões físicos é um sublinhado.
  const int cell = 7, y = 70, cols[2] = {66, 174};
  char text[4];
  for (int i = 0; i < 2; i++) {
    snprintf(text, sizeof text, "%02d", i == 0 ? hour : minute);
    ui_draw_big(fb, cols[i], y, cell, text, on ? INK : MUTED, RAISED);
    if (field == i) round_rect(fb, cols[i] - 34, y + 7 * cell + 6, 68, 4, 2, INK);
    int bx = cols[i] - 40, grow = (screen_um_units(HIT_MIN_UM) - 30 + 1) / 2;
    round_rect(fb, bx, 30, 80, 30, 10, RAISED);
    draw_text(fb, F_TITLE, cols[i], 30 + (30 - lh(F_TITLE)) / 2, "+", INK, ALIGN_CENTER);
    round_rect(fb, bx, 132, 80, 30, 10, RAISED);
    draw_text(fb, F_TITLE, cols[i], 132 + (30 - lh(F_TITLE)) / 2, "-", INK, ALIGN_CENTER);
    if (grow < 4) grow = 4;
    out->b[out->count++] = (app_button_t){bx, 30, 80, 30, 30 - grow, 60 + 6, "+", false};
    out->b[out->count++] = (app_button_t){bx, 132, 80, 30, 132 - 6, 162 + grow, "-", false};
  }
  ui_draw_big(fb, SCREEN_UNITS / 2, y, cell, ":", on ? INK : MUTED, RAISED);
  if (field == 2) round_rect(fb, 37, 167, 166, 36, 14, INK);
  round_rect(fb, 40, 170, 160, 30, 12, on ? OK : RAISED);
  draw_text(fb, F_BODY, SCREEN_UNITS / 2, 170 + (30 - lh(F_BODY)) / 2, on ? "Ligado" : "Desligado",
            on ? ON_AGENT : MUTED, ALIGN_CENTER);
  hint_line(fb, hint);
}

bool ui_alarm_toggle_hit(int x, int y) { return x >= 30 && x < SCREEN_UNITS - 30 && y >= 164 && y < 212; }

void ui_draw_stopwatch(uint16_t *fb, const char *elapsed, const char *const *laps, int lap_count,
                       const char *const *labels, int label_count, int focus, const char *note, bool warn,
                       const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  title_line(fb, "Cronômetro");
  int cell = ui_big_width(elapsed, 6) <= 216 ? 6 : 5;
  ui_draw_big(fb, SCREEN_UNITS / 2, 36, cell, elapsed, INK, RAISED);
  // Os botões embaixo: até 2 numa fileira; um terceiro (anotar) ocupa a de baixo, inteiro. Entre o tempo e eles, o
  // aviso da anotação, se houver, ou as últimas voltas.
  int buttons_top = label_count > 2 ? 132 : 172, y = 88, room = (buttons_top - 4 - y) / lh(F_SMALL);
  if (note && note[0]) {
    ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, y, 212, note, warn ? WARN : OK, room);
  } else {
    for (int i = 0; i < lap_count && i < room; i++, y += lh(F_SMALL))
      draw_text(fb, F_SMALL, SCREEN_UNITS / 2, y, laps[i], i ? FAINT : MUTED, ALIGN_CENTER);
  }
  button_row(fb, buttons_top, labels, label_count < 2 ? label_count : 2, 0, focus, out);
  if (label_count > 2) button_row(fb, 172, &labels[2], 1, -1, focus == 2 ? 0 : -1, out);
  hint_line(fb, hint);
}

void ui_draw_timer(uint16_t *fb, const char *left, int done_pct, bool adjustable, const char *const *labels,
                   int label_count, int focus, const char *hint, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  title_line(fb, "Temporizador");
  ui_draw_big(fb, SCREEN_UNITS / 2, 44, 6, left, INK, RAISED);
  if (adjustable) {  // − e + ao lado do tempo, só com ele parado
    int grow = (screen_um_units(HIT_MIN_UM) - 40 + 1) / 2;
    if (grow < 4) grow = 4;
    round_rect(fb, 4, 50, 30, 40, 10, RAISED);
    draw_text(fb, F_TITLE, 19, 70 - lh(F_TITLE) / 2, "-", INK, ALIGN_CENTER);
    round_rect(fb, SCREEN_UNITS - 34, 50, 30, 40, 10, RAISED);
    draw_text(fb, F_TITLE, SCREEN_UNITS - 19, 70 - lh(F_TITLE) / 2, "+", INK, ALIGN_CENTER);
  }
  // A barra do quanto já passou, com o pontilhado dos agentes na parte cheia.
  rect(fb, 30, 112, 180, 6, LINE);
  if (done_pct > 0) rect(fb, 30, 112, 180 * (done_pct > 100 ? 100 : done_pct) / 100, 6, WARN);
  button_row(fb, 172, labels, label_count, 0, focus, out);
  hint_line(fb, hint);
}

int ui_timer_adjust_hit(int x, int y) {
  if (y < 40 || y >= 100) return 0;
  if (x < 46) return -1;
  if (x >= SCREEN_UNITS - 46) return 1;
  return 0;
}

void ui_draw_calories(uint16_t *fb, const agent_t *agent, const char *who, const char *warn, const char *hint) {
  clear(fb);
  title_line(fb, "Calorias");
  if (agent) draw_agent(fb, agent, SCREEN_UNITS / 2 - 26, 42, 52, NULL);
  char line[80];
  snprintf(line, sizeof line, "Diga o que comeu para %s", who);
  ui_draw_wrapped_center(fb, F_BODY, SCREEN_UNITS / 2, 104, 212, line, INK, 2);
  ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, 142, 212,
                         "Segure BOOT (ou o dedo na tela) e fale. Ele soma e guarda o dia na conversa.", MUTED, 3);
  if (warn && warn[0]) ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, 184, 212, warn, WARN, 2);
  hint_line(fb, hint);
}

void ui_draw_say_instead(uint16_t *fb, const char *title, const char *why, const char *say, const char *hint) {
  clear(fb);
  title_line(fb, title);
  int y = 34;
  y += lh(F_SMALL) * ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, y, 212, why, WARN, 4) + 10;
  draw_text(fb, F_SMALL, SCREEN_UNITS / 2, y, "Segure BOOT e diga:", MUTED, ALIGN_CENTER);
  y += lh(F_SMALL) + 6;
  round_rect(fb, 12, y, SCREEN_UNITS - 24, 210 - y - 6, 12, RAISED);
  ui_draw_wrapped_center(fb, F_BODY, SCREEN_UNITS / 2, y + 8, 200, say, INK, 4);
  hint_line(fb, hint);
}

void ui_draw_ringing(uint16_t *fb, icon_t icon, const char *title, const char *detail, float t) {
  clear(fb);
  int wobble = (int)lroundf(6 * sinf(t * 18)) * ((int)(t * 2) % 2 == 0);  // balança em rajadas, como um despertador
  icon_draw(fb, icon, SCREEN_UNITS / 2 - 40 + wobble, 30, 80, NULL);
  draw_text(fb, F_TITLE, SCREEN_UNITS / 2, 124, title, INK, ALIGN_CENTER);
  ui_draw_wrapped_center(fb, F_BODY, SCREEN_UNITS / 2, 152, 212, detail, MUTED, 2);
  hint_line(fb, "Toque ou aperte um botão para parar");
}
