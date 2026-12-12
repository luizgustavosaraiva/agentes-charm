// As telas da ligação (ui_call.h). Tudo em unidades (screen.h), com três organizações: em coluna (as quadradas, a
// redonda e a de 320×240), deitada (o agente ou os botões ao lado do texto) e, dentro delas, o que a redonda pede
// (screen_band para o que encosta nas bordas). Os custos e as escolhas estão em "A ligação" de DECISOES.md.
#include "ui_call.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "os.h"
#include "screen.h"
#include "ui_kit.h"

// ---- O fundo: um degradê vertical na cor do agente ------------------------------------------------------------------
// Do alto (um toque da cor do agente) ao fundo de sempre, em 60% da altura, uma cor por linha: apagar um pedaço é
// pintar as linhas dele, sem guardar nada. No AMOLED fica o preto de verdade (o pixel apagado não gasta).

static uint32_t tint;    // a cor do alto, 0xRRGGBB
static uint32_t accent;  // a cor do agente (a de cima do degradê dele), para os anéis e o nome

static uint32_t bg_rgb(void) { return screen()->oled ? 0x000000 : 0x0f0f0e; }

static uint32_t mix_rgb(uint32_t a, uint32_t b, int k, int of) {
  uint32_t out = 0;
  for (int s = 0; s <= 16; s += 8) {
    int ca = (int)(a >> s & 0xff), cb = (int)(b >> s & 0xff);
    out |= (uint32_t)(ca + (cb - ca) * k / of) << s;
  }
  return out;
}

static void set_theme(const agent_t *a) {
  uint32_t top, bottom;
  agent_rgb(a, &top, &bottom);
  accent = top;
  tint = mix_rgb(bg_rgb(), top, 40, 256);
}

static uint16_t row_color(int py) {
  if (screen()->oled) return BG;
  int span = screen()->h * 3 / 5;
  return py >= span ? BG : ui_mix(tint, bg_rgb(), py, span);
}

// Um retângulo (pixels) de volta ao fundo.
static void fill_bg_px(uint16_t *fb, int x, int y, int w, int h) {
  if (screen()->oled) {
    fill_rect(fb, x, y, w, h, BG);
    return;
  }
  for (int r = 0; r < h; r++) fill_rect(fb, x, y + r, w, 1, row_color(y + r));
}

static void fill_bg(uint16_t *fb, int x, int y, int w, int h) {
  int x0 = sx(x), y0 = sy(y);
  fill_bg_px(fb, x0, y0, sx(x + w) - x0, sy(y + h) - y0);
}

// A tela inteira no fundo e uma lista nova de alvos.
static void clear_call(uint16_t *fb, const agent_t *a) {
  set_theme(a);
  fill_bg_px(fb, 0, 0, screen()->w, screen()->h);
  ui_targets_reset();
}

// ---- Os desenhos em pixel art --------------------------------------------------------------------------------------
// Cada símbolo é uma grade de 11×11; cada célula vira um quadrado inteiro de pixels (como o agente), nunca uma escala
// quebrada.

#define GLYPH 11
static const char *const GLYPH_MIC[GLYPH] = {
    "....XXX....", "...XXXXX...", "...XXXXX...", "...XXXXX...", "...XXXXX...", ".X.XXXXX.X.",
    ".X..XXX..X.", "..X.....X..", "...XXXXX...", ".....X.....", "...XXXXX...",
};
static const char *const GLYPH_HANGUP[GLYPH] = {
    "...........", "...........", "...........", "..XXXXXXX..", ".XXXXXXXXX.", "XXXX...XXXX",
    "XXX.....XXX", "XXX.....XXX", ".X.......X.", "...........", "...........",
};
static const char *const GLYPH_PHONE[GLYPH] = {
    ".XXX.......", "XXXXX......", "XXXXX......", "XXXX.......", ".XXX.......", "..XXX......",
    "...XXX.....", "....XXX.XX.", ".....XXXXXX", "......XXXXX", ".......XXX.",
};
static const char *const GLYPH_DOTS[GLYPH] = {
    "...........", "...........", "...........", "...........", "XX...XX...XX", "XX...XX...XX",
    "...........", "...........", "...........", "...........", "...........",
};

// O símbolo centrado em (cx, cy) pixels, com células de `cell` pixels.
static void glyph(uint16_t *fb, const char *const *rows, int cx, int cy, int cell, uint16_t c) {
  int x0 = cx - GLYPH * cell / 2, y0 = cy - GLYPH * cell / 2;
  for (int r = 0; r < GLYPH; r++)
    for (int k = 0; k < GLYPH && rows[r][k]; k++)
      if (rows[r][k] == 'X') fill_rect(fb, x0 + k * cell, y0 + r * cell, cell, cell, c);
}

// A célula para um símbolo com mais ou menos metade de `d` unidades.
static int glyph_cell(int d) {
  int cell = su(d) / 2 / GLYPH;
  return cell < 1 ? 1 : cell;
}

// Um botão redondo de diâmetro `d` centrado em (cx, cy) unidades, com o símbolo.
static void round_button(uint16_t *fb, int cx, int cy, int d, uint16_t fill, const char *const *g, uint16_t ink) {
  round_rect(fb, cx - d / 2, cy - d / 2, d, d, d / 2, fill);
  glyph(fb, g, sx(cx), sy(cy), glyph_cell(d), ink);
}

// O microfone riscado (mudo): o símbolo e uma diagonal por cima.
static void muted_mic(uint16_t *fb, int cx, int cy, int d, uint16_t ink) {
  int cell = glyph_cell(d), px = sx(cx), py = sy(cy), half = GLYPH * cell / 2;
  glyph(fb, GLYPH_MIC, px, py, cell, ink);
  for (int i = -half; i < half; i += cell) fill_rect(fb, px + i, py + i, cell + cell / 2 + 1, cell, ink);
}

void ui_draw_phone_button(uint16_t *fb, int cx, int cy, int d) {
  round_button(fb, cx, cy, d, OK, GLYPH_PHONE, WHITE);
}

// Um anel fino (pixels): o contorno entre os raios `r0` e `r1`, linha a linha.
static void ring_px(uint16_t *fb, int cx, int cy, int r0, int r1, uint16_t c) {
  for (int dy = -r1; dy <= r1; dy++) {
    int out = (int)sqrtf((float)(r1 * r1 - dy * dy));
    int in = abs(dy) < r0 ? (int)sqrtf((float)(r0 * r0 - dy * dy)) : -1;
    if (in < 0) {
      fill_rect(fb, cx - out, cy + dy, 2 * out + 1, 1, c);
    } else {
      fill_rect(fb, cx - out, cy + dy, out - in, 1, c);
      fill_rect(fb, cx + in + 1, cy + dy, out - in, 1, c);
    }
  }
}

// ---- O plano de cada tela -------------------------------------------------------------------------------------------

#define BUTTON_D (WIDE ? 32 : 44)  // o desenho dos três botões; o toque cresce até 7 mm onde há lugar

typedef struct {
  // Chamando
  int ring_cx, ring_cy;
  int text_cx, text_w;  // a coluna do texto (deitada: à direita dos anéis)
  // Ligação
  int head_x0, head_x1, head_y;
  int text_x0, text_x1, text_y0, text_y1;
  int btn_cx[3], btn_cy[3];
} plan_t;

static const int RING_R[3] = {36, 46, 56};
#define RING_THICK 2

static plan_t plan(void) {
  plan_t p = {0};
  if (WIDE) {
    p.ring_cx = 64, p.ring_cy = UH / 2;
    p.text_cx = (128 + UW - 6) / 2, p.text_w = UW - 6 - 128;
    p.head_x0 = 8, p.head_x1 = UW - 52, p.head_y = 4;
    p.text_x0 = 8, p.text_x1 = UW - 52, p.text_y0 = 40, p.text_y1 = UH - 4;
    for (int i = 0; i < 3; i++) p.btn_cx[i] = UW - 26, p.btn_cy[i] = UH * (2 * i + 1) / 6;
    return p;
  }
  p.ring_cx = UW / 2, p.ring_cy = 92;
  p.text_cx = UW / 2, p.text_w = UW - 28;
  p.head_y = 8;
  screen_band(p.head_y, p.head_y + 30, 10, &p.head_x0, &p.head_x1);
  int bcy = UH - 30, bx0, bx1;
  screen_band(bcy - BUTTON_D / 2, bcy + BUTTON_D / 2, 6, &bx0, &bx1);
  int gap = (bx1 - bx0 - BUTTON_D) / 2;
  if (gap > 66) gap = 66;
  for (int i = 0; i < 3; i++) p.btn_cx[i] = UW / 2 + (i - 1) * gap, p.btn_cy[i] = bcy;
  // Os botões do meio para fora: mudo, desligar, mais.
  screen_band(48, bcy - BUTTON_D / 2 - 4, 12, &p.text_x0, &p.text_x1);
  p.text_y0 = 48, p.text_y1 = bcy - BUTTON_D / 2 - 4;
  return p;
}


static uint16_t accent565(void) { return ui_mix(accent, accent, 0, 1); }

// ---- Chamando ------------------------------------------------------------------------------------------------------
// O agente no meio de três anéis finos de raio fixo; o brilho anda de dentro para fora como uma onda. Cada quadro
// pinta só os contornos (sem apagar nada) e o agente.

#define CALLING_AGENT 56  // a caixa do agente dentro do anel menor

static void calling_rings(uint16_t *fb, const plan_t *p, float t) {
  int cx = sx(p->ring_cx), cy = sy(p->ring_cy);
  for (int i = 0; i < 3; i++) {
    float w = 0.5f + 0.5f * cosf(6.2832f * (t * 0.9f - i / 3.0f));
    int k = 50 + (int)(w * 190);
    ring_px(fb, cx, cy, su(RING_R[i] - RING_THICK), su(RING_R[i]), ui_mix(bg_rgb(), accent, k, 256));
  }
}

static void calling_agent(uint16_t *fb, const ui_call_t *c, const plan_t *p, const agent_pose_t *pose) {
  int b = CALLING_AGENT, x = p->ring_cx - b / 2, y = p->ring_cy - b / 2;
  fill_bg(fb, x, y, b, b);
  ui_draw_mini(fb, c->agent, x, y, b, b, b * 4 / 5, pose);
}

// O botão vermelho de desligar (o mesmo nas telas de chamando e da ligação), com o alvo de 7 mm onde couber.
static void hangup_button(uint16_t *fb, int cx, int cy, int d, int room) {
  round_button(fb, cx, cy, d, BAD, GLYPH_HANGUP, WHITE);
  int top, h, w = d > screen_touch_min() ? d : screen_touch_min();
  ui_touch_band(cy - d / 2, d, room, &top, &h);
  ui_target(CALL_HIT_HANGUP, "Desligar", cx - w / 2, top, w, h);
}

static void draw_calling(uint16_t *fb, const ui_call_t *c, const agent_pose_t *pose) {
  plan_t p = plan();
  char line[64];
  calling_rings(fb, &p, c->t);
  calling_agent(fb, c, &p, pose);
  ui_fit(F_BODY, c->agent->name, p.text_w, line, sizeof line);
  if (WIDE) {
    draw_text(fb, F_BODY, p.text_cx, 12, line, accent565(), ALIGN_CENTER);
    draw_text(fb, F_TITLE, p.text_cx, 36, "Chamando…", INK, ALIGN_CENTER);
    hangup_button(fb, p.text_cx, UH - 30, 40, 10);
    return;
  }
  draw_text(fb, F_BODY, UW / 2, 10, line, accent565(), ALIGN_CENTER);
  draw_text(fb, F_TITLE, UW / 2, p.ring_cy + RING_R[2] + 8, "Chamando…", INK, ALIGN_CENTER);
  hangup_button(fb, UW / 2, UH - 30, BUTTON_D, 6);
}

// ---- Em ligação ----------------------------------------------------------------------------------------------------

#define HEAD_AGENT 26

static void header(uint16_t *fb, const ui_call_t *c, const plan_t *p) {
  char line[64];
  int x = p->head_x0 + HEAD_AGENT + 6, right = p->head_x1;
  if (c->clock && c->clock[0]) {
    int w = text_w(F_SMALL, c->clock);
    draw_text(fb, F_SMALL, right, p->head_y, c->clock, MUTED, ALIGN_RIGHT);
    right -= w + 4;
    if (c->mic_open) {  // o microfone aberto: o símbolo pequeno ao lado da hora, em verde
      int cell = su(lh(F_SMALL)) * 3 / 4 / GLYPH;
      if (cell < 1) cell = 1;
      int gw = us(GLYPH * cell);
      glyph(fb, GLYPH_MIC, sx(right - gw / 2), sy(p->head_y + lh(F_SMALL) / 2), cell, OK);
      right -= gw + 4;
    }
  }
  ui_fit(F_BODY, c->agent->name, right - x - 4, line, sizeof line);
  draw_text(fb, F_BODY, x, p->head_y - 2, line, accent565(), ALIGN_LEFT);
  if (c->line && c->line[0]) {
    ui_fit(F_SMALL, c->line, p->head_x1 - x, line, sizeof line);
    draw_text(fb, F_SMALL, x, p->head_y - 2 + lh(F_BODY), line, c->line_warn ? WARN : MUTED, ALIGN_LEFT);
  }
}

static void header_agent(uint16_t *fb, const ui_call_t *c, const plan_t *p, const agent_pose_t *pose) {
  fill_bg(fb, p->head_x0, p->head_y, HEAD_AGENT, HEAD_AGENT);
  ui_draw_mini(fb, c->agent, p->head_x0, p->head_y, HEAD_AGENT, HEAD_AGENT, HEAD_AGENT * 4 / 5, pose);
}

// O balão da pessoa, à direita, até duas linhas (o resto vira reticências). Devolve a altura (0 sem nada).
static int bubble(uint16_t *fb, const ui_call_t *c, const plan_t *p, bool draw) {
  if (!c->heard || !c->heard[0]) return 0;
  const int pad = 6, width = (p->text_x1 - p->text_x0) * 3 / 4 - 2 * pad;
  const char *starts[3];
  int lens[3];
  int n = ui_wrap(F_BODY, c->heard, width, starts, lens, 3);
  char lines[2][96];
  int widest = 0, shown = n > 2 ? 2 : n;
  for (int i = 0; i < shown; i++) {
    int len = lens[i] < 95 ? lens[i] : 95;
    if (i == 1 && n > 2) {  // a segunda leva o resto, cortado
      ui_fit(F_BODY, starts[1], width, lines[1], sizeof lines[1]);
    } else {
      memcpy(lines[i], starts[i], len);
      lines[i][len] = 0;
    }
    int w = text_w(F_BODY, lines[i]);
    if (w > widest) widest = w;
  }
  int bw = widest + 2 * pad, bh = shown * lh(F_BODY) + 6, x = p->text_x1 - bw;
  if (draw) {
    round_rect(fb, x, p->text_y0, bw, bh, 8, RAISED);
    for (int i = 0; i < shown; i++) draw_text(fb, F_BODY, x + pad, p->text_y0 + 3 + i * lh(F_BODY), lines[i], INK, ALIGN_LEFT);
  }
  return bh;
}

// A legenda do agente: o que ele já disse, as últimas linhas que cabem (rola sozinha enquanto ele fala).
static void caption(uint16_t *fb, const ui_call_t *c, const plan_t *p, int y) {
  const int w = p->text_x1 - p->text_x0, fit = (p->text_y1 - y) / lh(F_BODY);
  int said = c->said ? (int)strlen(c->said) : 0;
  if (c->said_bytes < said) said = c->said_bytes;
  if (said <= 0 || fit <= 0) {
    if (c->hint && c->hint[0] && fit > 0)
      ui_draw_wrapped_center(fb, F_BODY, (p->text_x0 + p->text_x1) / 2, y + (p->text_y1 - y - lh(F_BODY) * 2) / 2,
                             w, c->hint, MUTED, fit < 3 ? fit : 3);
    return;
  }
  // Só o fim: o que cabe em 24 linhas de sobra (ui_wrap para nelas), começando numa palavra inteira.
  BIG_STATIC static char tail[480];
  int from = said > (int)sizeof tail - 1 ? said - ((int)sizeof tail - 1) : 0;
  while (from > 0 && from < said && c->said[from - 1] != ' ') from++;
  memcpy(tail, c->said + from, (size_t)(said - from));
  tail[said - from] = 0;
  BIG_STATIC static const char *starts[24];
  BIG_STATIC static int lens[24];
  int n = ui_wrap(F_BODY, tail, w, starts, lens, 24);
  char line[160];
  for (int i = n > fit ? n - fit : 0, row = 0; i < n; i++, row++) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    draw_text(fb, F_BODY, p->text_x0, y + row * lh(F_BODY), line, INK, ALIGN_LEFT);
  }
}

static void text_area(uint16_t *fb, const ui_call_t *c, const plan_t *p) {
  int bh = bubble(fb, c, p, false);
  bool has_said = c->said && c->said[0] && c->said_bytes > 0;
  // Sem lugar para o balão e duas linhas da legenda (a deitada), a legenda fica com a tela.
  if (has_said && bh + 6 + 2 * lh(F_BODY) > p->text_y1 - p->text_y0) bh = 0;
  if (bh) bubble(fb, c, p, true);
  caption(fb, c, p, p->text_y0 + (bh ? bh + 6 : 0));
}

static void buttons(uint16_t *fb, const ui_call_t *c, const plan_t *p) {
  const int d = BUTTON_D, cell = WIDE ? UH / 3 : (p->btn_cx[1] - p->btn_cx[0]);
  // Mudo: o microfone (riscado e em âmbar quando fechado).
  if (c->muted) {
    round_rect(fb, p->btn_cx[0] - d / 2, p->btn_cy[0] - d / 2, d, d, d / 2, WARN);
    muted_mic(fb, p->btn_cx[0], p->btn_cy[0], d, BG_LCD);
  } else {
    round_button(fb, p->btn_cx[0], p->btn_cy[0], d, RAISED, GLYPH_MIC, INK);
  }
  round_button(fb, p->btn_cx[2], p->btn_cy[2], d, RAISED, GLYPH_DOTS, INK);
  if (WIDE) {  // uma coluna à direita, um terço da altura para cada
    round_button(fb, p->btn_cx[1], p->btn_cy[1], d, BAD, GLYPH_HANGUP, WHITE);
    const char *labels[3] = {c->muted ? "Abrir microfone" : "Mudo", "Desligar", "Mais"};
    const int ids[3] = {CALL_HIT_MUTE, CALL_HIT_HANGUP, CALL_HIT_MORE};
    for (int i = 0; i < 3; i++) ui_target(ids[i], labels[i], UW - 52, i * cell, 52, i == 2 ? UH - 2 * cell : cell);
    return;
  }
  hangup_button(fb, p->btn_cx[1], p->btn_cy[1], d, 8);
  int top, h, w = cell < screen_touch_min() ? cell : screen_touch_min();
  ui_touch_band(p->btn_cy[0] - d / 2, d, 8, &top, &h);
  ui_target(CALL_HIT_MUTE, c->muted ? "Abrir microfone" : "Mudo", p->btn_cx[0] - w / 2, top, w, h);
  ui_target(CALL_HIT_MORE, "Mais", p->btn_cx[2] - w / 2, top, w, h);
}

// ---- Encerrada -----------------------------------------------------------------------------------------------------

static void draw_ended(uint16_t *fb, const ui_call_t *c, const agent_pose_t *pose) {
  plan_t p = plan();
  calling_agent(fb, c, &p, pose);
  const char *why = c->ended && c->ended[0] ? c->ended : "";
  if (WIDE) {
    draw_text(fb, F_TITLE, p.text_cx, 14, "Encerrada", INK, ALIGN_CENTER);
    int y = 14 + lh(F_TITLE) + 2;
    if (c->length && c->length[0]) draw_text(fb, F_SMALL, p.text_cx, y, c->length, MUTED, ALIGN_CENTER), y += lh(F_SMALL) + 4;
    ui_draw_wrapped_center(fb, F_SMALL, p.text_cx, y, p.text_w, why, c->ended_warn ? WARN : MUTED, 3);
    return;
  }
  int y = p.ring_cy + CALLING_AGENT / 2 + 12;
  draw_text(fb, F_TITLE, UW / 2, y, "Ligação encerrada", INK, ALIGN_CENTER);
  y += lh(F_TITLE) + 2;
  if (c->length && c->length[0]) draw_text(fb, F_SMALL, UW / 2, y, c->length, MUTED, ALIGN_CENTER), y += lh(F_SMALL) + 6;
  ui_draw_wrapped_center(fb, F_SMALL, UW / 2, y, UW - 36, why, c->ended_warn ? WARN : MUTED, 3);
}

// ---- O que app.c chama ----------------------------------------------------------------------------------------------

void ui_draw_call(uint16_t *fb, const ui_call_t *c, const agent_pose_t *pose) {
  clear_call(fb, c->agent);
  if (c->state == CALL_UI_CALLING) return draw_calling(fb, c, pose);
  if (c->state == CALL_UI_ENDED) return draw_ended(fb, c, pose);
  plan_t p = plan();
  header_agent(fb, c, &p, pose);
  header(fb, c, &p);
  text_area(fb, c, &p);
  buttons(fb, c, &p);
}

void ui_draw_call_motion(uint16_t *fb, const ui_call_t *c, const agent_pose_t *pose, int *y0, int *y1) {
  set_theme(c->agent);
  plan_t p = plan();
  if (c->state == CALL_UI_CALLING || c->state == CALL_UI_ENDED) {
    if (c->state == CALL_UI_CALLING) calling_rings(fb, &p, c->t);
    calling_agent(fb, c, &p, pose);
    int r = c->state == CALL_UI_CALLING ? RING_R[2] : CALLING_AGENT / 2;
    *y0 = sy(p.ring_cy - r), *y1 = sy(p.ring_cy + r) + 1;
    return;
  }
  header_agent(fb, c, &p, pose);
  *y0 = sy(p.head_y), *y1 = sy(p.head_y + HEAD_AGENT);
}

void ui_draw_call_text(uint16_t *fb, const ui_call_t *c, int *y0, int *y1) {
  set_theme(c->agent);
  plan_t p = plan();
  fill_bg(fb, p.text_x0 - 2, p.text_y0, p.text_x1 - p.text_x0 + 4, p.text_y1 - p.text_y0);
  text_area(fb, c, &p);
  *y0 = sy(p.text_y0), *y1 = sy(p.text_y1);
}

void ui_draw_call_header(uint16_t *fb, const ui_call_t *c, int *y0, int *y1) {
  set_theme(c->agent);
  plan_t p = plan();
  int x = p.head_x0 + HEAD_AGENT + 2, bottom = p.head_y - 2 + lh(F_BODY) + lh(F_SMALL) + 2;
  fill_bg(fb, x, 0, (WIDE ? UW - 52 : UW) - x, bottom);
  header(fb, c, &p);
  *y0 = 0, *y1 = sy(bottom);
}

ui_call_hit_t ui_call_hit(int x, int y) {
  int id = ui_target_at(x, y);
  return id == CALL_HIT_MUTE || id == CALL_HIT_HANGUP || id == CALL_HIT_MORE ? (ui_call_hit_t)id : CALL_HIT_NONE;
}

// ---- As opções do "…" ----------------------------------------------------------------------------------------------

void ui_draw_call_more(uint16_t *fb, const ui_call_t *c, int volume, const char *hint) {
  clear_call(fb, c->agent);
  char pct[8];
  snprintf(pct, sizeof pct, volume ? "%d%%" : "Mudo", volume);
  const int x0 = 14, x1 = UW - 14, d = WIDE ? 30 : 40;
  int y = WIDE ? 4 : 18;
  draw_text(fb, F_TITLE, x0, y, "Volume", INK, ALIGN_LEFT);
  draw_text(fb, F_TITLE, x1, y, pct, volume ? accent565() : WARN, ALIGN_RIGHT);
  // O volume: "-" e "+" redondos nas pontas e os dez degraus entre eles.
  int vy = y + lh(F_TITLE) + (WIDE ? 4 : 10), vcy = vy + d / 2;
  round_rect(fb, x0, vy, d, d, d / 2, RAISED);
  round_rect(fb, x1 - d, vy, d, d, d / 2, RAISED);
  draw_text(fb, F_TITLE, x0 + d / 2, vcy - lh(F_TITLE) / 2, "-", INK, ALIGN_CENTER);
  draw_text(fb, F_TITLE, x1 - d / 2, vcy - lh(F_TITLE) / 2, "+", INK, ALIGN_CENTER);
  const int steps = 10, bx = x0 + d + 8, bw = x1 - d - 8 - bx, gap = 3, bar = (bw - (steps - 1) * gap) / steps;
  for (int i = 0; i < steps; i++) {
    int h = 6 + i * (d - 8) / steps;
    round_rect(fb, bx + i * (bar + gap), vy + d - 2 - h, bar, h, 2, volume >= (i + 1) * 10 ? accent565() : LINE);
  }
  int top, h;
  ui_touch_band(vy, d, 6, &top, &h);
  ui_target(MORE_HIT_DOWN, "-", 0, top, UW / 2, h);
  ui_target(MORE_HIT_UP, "+", UW / 2, top, UW - UW / 2, h);
  // Os dois botões: lado a lado na deitada, um embaixo do outro nas outras.
  const int bh = WIDE ? 30 : 34;
  int by = vy + d + (WIDE ? 10 : 18);
  if (WIDE) {
    int w = (x1 - x0 - 8) / 2;
    round_rect(fb, x0, by, w, bh, 8, RAISED);
    round_rect(fb, x0 + w + 8, by, w, bh, 8, accent565());
    draw_text(fb, F_SMALL, x0 + w / 2, by + (bh - lh(F_SMALL)) / 2, "Segurar p/ falar", INK, ALIGN_CENTER);
    draw_text(fb, F_SMALL, x0 + w + 8 + w / 2, by + (bh - lh(F_SMALL)) / 2, "Voltar", ui_on_gradient(accent, accent),
              ALIGN_CENTER);
    ui_touch_band(by, bh, 4, &top, &h);
    ui_target(MORE_HIT_PTT, "Segurar para falar", x0, top, w, h);
    ui_target(MORE_HIT_BACK, "Voltar à ligação", x0 + w + 8, top, w, h);
    return;
  }
  round_rect(fb, x0, by, x1 - x0, bh, 8, accent565());
  draw_text(fb, F_BODY, UW / 2, by + (bh - lh(F_BODY)) / 2, "Voltar à ligação", ui_on_gradient(accent, accent),
            ALIGN_CENTER);
  ui_touch_band(by, bh, 4, &top, &h);
  ui_target(MORE_HIT_BACK, "Voltar à ligação", x0, top, x1 - x0, h);
  by += bh + 8;
  round_rect(fb, x0, by, x1 - x0, bh, 8, RAISED);
  draw_text(fb, F_BODY, UW / 2, by + (bh - lh(F_BODY)) / 2, "Segurar para falar", INK, ALIGN_CENTER);
  ui_touch_band(by, bh, 4, &top, &h);
  ui_target(MORE_HIT_PTT, "Segurar para falar", x0, top, x1 - x0, h);
  if (hint && hint[0] && by + bh + 6 + lh(F_SMALL) <= UH - 4)
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, by + bh + 6, UW - 28, hint, FAINT, 2);
}

ui_more_hit_t ui_call_more_hit(int x, int y) {
  int id = ui_target_at(x, y);
  return id >= MORE_HIT_DOWN && id <= MORE_HIT_BACK ? (ui_more_hit_t)id : MORE_HIT_NONE;
}
