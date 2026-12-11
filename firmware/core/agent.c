// O desenho dos agentes, portado de packages/ui/src/agent/engine.js (drawAgent, eyeShapes, drawAccessory):
// corpo com degradê pontilhado (Bayer 4x4), cantos arredondados com o de baixo à esquerda cortado, olhos brancos e
// acessório em pixel art numa grade de 16 por lado. As tabelas vêm de agent_art.c, gerado do mesmo arquivo.
#include "agent.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "agent_art.h"
#include "os.h"
#include "display.h"
#include "face.h"
#include "screen.h"

#define BODY_RADIUS 0.29f
#define BODY_CUT 0.054f
#define POLY_MAX 40  // vértices de um polígono de olho (o coração tem 28)

static const float BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

typedef struct {
  uint8_t r, g, b;
} rgb_t;

static rgb_t rgb_of(uint32_t v) { return (rgb_t){(v >> 16) & 255, (v >> 8) & 255, v & 255}; }
static rgb_t mix(rgb_t a, rgb_t b, float k) {
  return (rgb_t){(uint8_t)lroundf(a.r + (b.r - a.r) * k), (uint8_t)lroundf(a.g + (b.g - a.g) * k),
                 (uint8_t)lroundf(a.b + (b.b - a.b) * k)};
}
static uint16_t to565(rgb_t c) { return rgb565(c.r, c.g, c.b); }

static void gradient_of(const agent_t *a, rgb_t *top, rgb_t *bottom) {
  const char *color = a->color;
  if (a->top || a->bottom) {  // o servidor manda o degradê já resolvido, com o destaque do workspace
    *top = rgb_of(a->top);
    *bottom = rgb_of(a->bottom);
    return;
  }
  if (color && color[0] == '#' && strlen(color) == 7) {
    // Cor própria: o motor do app clareia e escurece a partir dela.
    rgb_t c = rgb_of((uint32_t)strtoul(color + 1, NULL, 16));
    *top = mix(c, (rgb_t){255, 255, 255}, 0.35f);
    *bottom = c;
    return;
  }
  const agent_color_t *found = &AGENT_COLORS[0];  // sky
  for (int i = 0; i < AGENT_COLOR_COUNT; i++)
    if (color && strcmp(color, AGENT_COLORS[i].name) == 0) found = &AGENT_COLORS[i];
  *top = rgb_of(found->top);
  *bottom = rgb_of(found->bottom);
}

void agent_tones(const agent_t *a, uint16_t *top, uint16_t *bottom) {
  rgb_t t, b;
  gradient_of(a, &t, &b);
  *top = to565(t), *bottom = to565(b);
}

void agent_rgb(const agent_t *a, uint32_t *top, uint32_t *bottom) {
  rgb_t t, b;
  gradient_of(a, &t, &b);
  *top = (uint32_t)t.r << 16 | t.g << 8 | t.b;
  *bottom = (uint32_t)b.r << 16 | b.g << 8 | b.b;
}

uint16_t agent_accent(const agent_t *a) {
  rgb_t top, bottom;
  gradient_of(a, &top, &bottom);
  return to565(mix(bottom, top, 0.5f));
}

// Se o ponto (u, v), em frações do lado, está dentro do corpo.
static bool in_body(float u, float v) {
  float r = BODY_RADIUS, c = BODY_CUT;
  float cx, cy, rr;
  if (u < r && v < r) cx = r, cy = r, rr = r;                    // em cima, à esquerda
  else if (u > 1 - r && v < r) cx = 1 - r, cy = r, rr = r;       // em cima, à direita
  else if (u > 1 - r && v > 1 - r) cx = 1 - r, cy = 1 - r, rr = r;  // embaixo, à direita
  else if (u < c && v > 1 - c) cx = c, cy = 1 - c, rr = c;       // o canto cortado
  else return u >= 0 && u <= 1 && v >= 0 && v <= 1;
  return (u - cx) * (u - cx) + (v - cy) * (v - cy) <= rr * rr;
}

static int tone_at(int x, int y, int n, float tx, float ty) {
  float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
  float f = 0.92f - 0.75f * v - 0.12f * u - 0.16f * tx * (u - 0.5f) - 0.12f * ty * (v - 0.5f);
  float k = fmaxf(0, fminf(4, f * 4));
  int lo = (int)floorf(k);
  float t = (BAYER[(x & 3) + (y & 3) * 4] + 0.5f) / 16;
  int idx = k - lo > t ? lo + 1 : lo;
  return idx > 4 ? 4 : idx;
}

static void put(uint16_t *fb, int x, int y, uint16_t c) {
  const screen_t *s = screen();
  if (x >= 0 && y >= 0 && x < s->w && y < s->h) fb[y * s->w + x] = c;
}

// Contorno de elipse (ou só a metade de cima/baixo), com espessura `lw`.
static void stroke_ellipse(uint16_t *fb, float cx, float cy, float rx, float ry, float lw, int half, uint16_t c) {
  int x0 = (int)floorf(cx - rx - lw), x1 = (int)ceilf(cx + rx + lw);
  int y0 = (int)floorf(cy - ry - lw), y1 = (int)ceilf(cy + ry + lw);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      if (half < 0 && dy > 0) continue;  // só em cima (∩)
      if (half > 0 && dy < 0) continue;  // só embaixo (∪)
      float d = sqrtf((dx * dx) / (rx * rx) + (dy * dy) / (ry * ry));
      if (fabsf(d - 1) * fminf(rx, ry) <= lw / 2) put(fb, x, y, c);
    }
}

static void fill_ellipse(uint16_t *fb, float cx, float cy, float rx, float ry, int half, uint16_t c) {
  for (int y = (int)floorf(cy - ry); y <= (int)ceilf(cy + ry); y++)
    for (int x = (int)floorf(cx - rx); x <= (int)ceilf(cx + rx); x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      if (half > 0 && dy < 0) continue;
      if ((dx * dx) / (rx * rx) + (dy * dy) / (ry * ry) <= 1) put(fb, x, y, c);
    }
}

// As expressões do app (EXPRESSIONS) que o Charm desenha.
static const eye_style_t EXPRESSION_LIST[] = {
    {"closed", 0.17f, 0.08f, 0.5f, EYE_CUP},
    {"happy", 0.17f, 0.1f, 0.45f, EYE_ARC},
    {"surprised", 0.17f, 0.23f, 0.46f, EYE_RING},
    {"wink", 0.093f, 0.27f, 0.465f, EYE_PILL},  // o direito fecha (abaixo)
    {"dizzy", 0.23f, 0.23f, 0.465f, EYE_SPIRAL},
    {"heart", 0.2f, 0.19f, 0.465f, EYE_HEART},
    {"star", 0.22f, 0.22f, 0.465f, EYE_STAR},
};

// Preenche um polígono (regra par-ímpar) com vértices em pixels, amostrando o centro de cada pixel.
static void fill_poly(uint16_t *fb, const float *vx, const float *vy, int n, uint16_t c) {
  float y_min = vy[0], y_max = vy[0];
  for (int i = 1; i < n; i++) y_min = fminf(y_min, vy[i]), y_max = fmaxf(y_max, vy[i]);
  for (int y = (int)floorf(y_min); y <= (int)ceilf(y_max); y++) {
    float yc = y + 0.5f, xs[POLY_MAX];
    int k = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      if ((vy[i] > yc) == (vy[j] > yc)) continue;
      xs[k++] = vx[i] + (yc - vy[i]) / (vy[j] - vy[i]) * (vx[j] - vx[i]);
    }
    for (int a = 1; a < k; a++)  // poucos cruzamentos: ordena por inserção
      for (int b = a; b > 0 && xs[b] < xs[b - 1]; b--) {
        float tmp = xs[b];
        xs[b] = xs[b - 1], xs[b - 1] = tmp;
      }
    for (int a = 0; a + 1 < k; a += 2)
      for (int x = (int)ceilf(xs[a] - 0.5f); x < (int)ceilf(xs[a + 1] - 0.5f); x++) put(fb, x, y, c);
  }
}

// Traço de (x0, y0) a (x1, y1) de espessura `lw` com pontas redondas.
static void stroke_line(uint16_t *fb, float x0, float y0, float x1, float y1, float lw, uint16_t c) {
  float r = lw / 2, dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
  for (int y = (int)floorf(fminf(y0, y1) - r); y <= (int)ceilf(fmaxf(y0, y1) + r); y++)
    for (int x = (int)floorf(fminf(x0, x1) - r); x <= (int)ceilf(fmaxf(x0, x1) + r); x++) {
      float px = x + 0.5f - x0, py = y + 0.5f - y0;
      float k = len2 > 0 ? fmaxf(0, fminf(1, (px * dx + py * dy) / len2)) : 0;
      float ex = px - k * dx, ey = py - k * dy;
      if (ex * ex + ey * ey <= r * r) put(fb, x, y, c);
    }
}

// Espiral (@) do engine: uma volta e meia a partir de um núcleo pequeno, traço mais fino para ficar aberta.
static void draw_spiral(uint16_t *fb, float cx, float cy, float w, float h, float lw, uint16_t c) {
  const int steps = 48;
  float r = fminf(w, h) / 2 - lw / 2, px = 0, py = 0;
  for (int i = 0; i <= steps; i++) {
    float a = (float)i / steps * 1.6f * 2 * (float)M_PI, rr = r * (0.18f + 0.82f * i / steps);
    float x = cx + cosf(a) * rr, y = cy + sinf(a) * rr;
    if (i) stroke_line(fb, px, py, x, y, lw * 0.75f, c);
    px = x, py = y;
  }
}

// Coração do engine: duas curvas de Bézier a partir da ponta de baixo, achatadas em segmentos.
static void draw_heart(uint16_t *fb, float ex, float ey, float w, float h, uint16_t c) {
  const int steps = 14;
  float cx = ex + w / 2, vx[2 * steps + 1], vy[2 * steps + 1];
  const float p[2][4][2] = {
      {{cx, ey + h}, {ex - w * 0.1f, ey + h * 0.55f}, {ex, ey - h * 0.1f}, {cx, ey + h * 0.3f}},
      {{cx, ey + h * 0.3f}, {ex + w, ey - h * 0.1f}, {ex + w * 1.1f, ey + h * 0.55f}, {cx, ey + h}},
  };
  int n = 0;
  for (int s = 0; s < 2; s++)
    for (int i = (s ? 1 : 0); i <= steps; i++, n++) {
      float t = (float)i / steps, u = 1 - t;
      float a = u * u * u, b = 3 * u * u * t, d = 3 * u * t * t, e = t * t * t;
      vx[n] = a * p[s][0][0] + b * p[s][1][0] + d * p[s][2][0] + e * p[s][3][0];
      vy[n] = a * p[s][0][1] + b * p[s][1][1] + d * p[s][2][1] + e * p[s][3][1];
    }
  fill_poly(fb, vx, vy, n - 1, c);  // o último ponto repete o primeiro
}

// Estrela de quatro pontas do engine: oito vértices, pontas no raio inteiro e dobras em 32%.
static void draw_star(uint16_t *fb, float cx, float cy, float w, float h, uint16_t c) {
  float r = fminf(w, h) / 2, vx[8], vy[8];
  for (int i = 0; i < 8; i++) {
    float a = (float)i / 8 * 2 * (float)M_PI - (float)M_PI / 2, rr = i % 2 ? r * 0.32f : r;
    vx[i] = cx + cosf(a) * rr, vy[i] = cy + sinf(a) * rr;
  }
  fill_poly(fb, vx, vy, 8, c);
}

static void draw_eyes(uint16_t *fb, int bx, int by, int s, const char *style, const agent_pose_t *p) {
  static const float EYE_X[2] = {0.375f, 0.625f};
  eye_style_t e = EYE_STYLE_LIST[0];
  for (int i = 0; i < EYE_STYLE_COUNT; i++)
    if (style && strcmp(style, EYE_STYLE_LIST[i].name) == 0) e = EYE_STYLE_LIST[i];
  bool wink = false;
  if (p && p->expression && !p->writing)
    for (int i = 0; i < (int)(sizeof EXPRESSION_LIST / sizeof *EXPRESSION_LIST); i++)
      if (strcmp(p->expression, EXPRESSION_LIST[i].name) == 0) {
        e = EXPRESSION_LIST[i];
        wink = strcmp(e.name, "wink") == 0;
      }
  if (p && p->writing) e = (eye_style_t){"writing", 0.15f, 0.065f, 0.52f, EYE_PILL};
  if (p && p->blink && (e.kind == EYE_PILL || e.kind == EYE_RING)) e.h = fmaxf(0.03f, e.h * 0.12f), e.kind = EYE_PILL;
  uint16_t white = rgb565(255, 255, 255);
  float lw = fmaxf(1.4f, s * 0.055f);
  float tx = p ? p->turn_x : 0, ty = p ? p->turn_y : 0;
  float dx = (p ? p->look_x : 0) + 0.025f * tx, dy = (p ? p->look_y : 0) + 0.02f * ty;
  eye_style_t base = e;
  for (int side = 0; side < 2; side++) {
    e = base;
    if (wink && side == 1) e = (eye_style_t){"wink", 0.17f, 0.08f, 0.5f, EYE_CUP};
    // O olho do lado para onde a cabeça vira fica mais longe: mais estreito.
    float far = (side == 1 && tx > 0) || (side == 0 && tx < 0) ? fabsf(tx) : 0;
    e.w *= 1 - 0.12f * far;
    float w = e.w * s, h = e.h * s;
    float cx = bx + (EYE_X[side] + dx) * s, cy = by + (e.cy + dy) * s;
    float ex = cx - w / 2, ey = cy - h / 2;
    switch (e.kind) {
      case EYE_ARC:  // feliz: ∩
        stroke_ellipse(fb, cx, ey + h, fmaxf(0.5f, w / 2 - lw / 2), h, lw, -1, white);
        break;
      case EYE_CUP:  // fechado: ∪
        stroke_ellipse(fb, cx, ey, fmaxf(0.5f, w / 2 - lw / 2), h, lw, 1, white);
        break;
      case EYE_LID:  // sonolento: meia pílula
        fill_ellipse(fb, cx, ey, w / 2, h, 1, white);
        break;
      case EYE_RING:
        stroke_ellipse(fb, cx, cy, w / 2 - lw / 2, h / 2 - lw / 2, lw, 0, white);
        break;
      case EYE_SPIRAL:  // tonto: @
        draw_spiral(fb, cx, cy, w, h, lw, white);
        break;
      case EYE_HEART:  // apaixonado
        draw_heart(fb, ex, ey, w, h, white);
        break;
      case EYE_STAR:  // encantado
        draw_star(fb, cx, cy, w, h, white);
        break;
      default: {  // pílula
        int r = (int)fminf(w, h) / 2;
        fill_round(fb, (int)lroundf(ex), (int)lroundf(ey), (int)lroundf(w), (int)lroundf(h), r, white);
      }
    }
  }
}

static uint32_t accessory_rgb(char ch) {
  for (int i = 0; i < ACCESSORY_COLOR_COUNT; i++)
    if (ACCESSORY_COLORS[i].ch == ch) return ACCESSORY_COLORS[i].rgb;
  return 0;
}

static void draw_accessory(uint16_t *fb, int bx, int by, int s, const char *name, const agent_pose_t *p) {
  // Letras que viram xadrez de duas cores (ACCESSORY_CHECK do motor).
  static const char CHECK[][3] = {{'c', 'K', 'k'}, {'h', 'Y', 'y'}, {'s', 'R', 'r'}, {'m', 'N', 'n'}};
  const accessory_t *a = NULL;
  for (int i = 0; i < ACCESSORY_COUNT; i++)
    if (name && strcmp(name, ACCESSORY_LIST[i].name) == 0) a = &ACCESSORY_LIST[i];
  if (!a) return;
  float u = s / 16.0f;
  for (int j = 0; j < a->count; j++) {
    const char *row = a->rows[j];
    for (int i = 0; row[i]; i++) {
      char ch = row[i];
      if (ch == ' ') continue;
      int gx = a->ox + i, gy = a->oy + j;
      for (int k = 0; k < 4; k++)
        if (CHECK[k][0] == ch) ch = CHECK[k][1 + ((gx + gy) & 1)];
      // A luz da antena pisca enquanto o agente trabalha.
      rgb_t c = rgb_of(ch == 'A' && p && p->active && ((int)(p->t * 3)) % 2 ? 0xffd0c9 : accessory_rgb(ch));
      int x0 = bx + (int)lroundf(gx * u), y0 = by + (int)lroundf(gy * u);
      int x1 = bx + (int)lroundf((gx + 1) * u), y1 = by + (int)lroundf((gy + 1) * u);
      fill_rect(fb, x0, y0, x1 - x0, y1 - y0, to565(c));
    }
  }
}

static float hash2(float a, float b) {
  float v = sinf(a * 127.1f + b * 311.7f) * 43758.5453f;
  return v - floorf(v);
}

static float ease(float k) { return k < 0.5f ? 2 * k * k : 1 - powf(-2 * k + 2, 2) / 2; }

void agent_idle_pose(float t, float seed, bool active, agent_pose_t *out) {
  static const char *EXPRESSIONS[] = {"happy", "closed", "wink", "surprised"};
  float period = active ? 1.2f : 2.6f;
  float at = t / period + seed * 3.1f;
  float i = floorf(at);
  float ax = (hash2(i, seed) * 2 - 1) * 0.85f, ay = (hash2(i + 0.5f, seed + 1) * 2 - 1) * 0.5f;
  float bx = (hash2(i + 1, seed) * 2 - 1) * 0.85f, by = (hash2(i + 1.5f, seed + 1) * 2 - 1) * 0.5f;
  float k = ease(fminf(1, (at - i) * 2.4f));
  out->turn_x = ax + (bx - ax) * k;
  out->turn_y = ay + (by - ay) * k;
  out->blink = fmodf(t + seed * 1.7f, 3.9f) < 0.12f;
  out->squash = sinf(t * (active ? 4 : 2.1f) + seed) * (active ? 0.7f : 0.35f);
  out->active = active;
  out->t = t;
  out->depth = 0;
  out->lift = 0.5f + 0.5f * sinf(t * (active ? 3.2f : 1.5f) + seed * 2);
  out->expression = NULL;
  if (!active) {
    float every = 6.5f, phase = fmodf(t + seed * 5, every);
    if (phase > every - 1.7f) out->expression = EXPRESSIONS[(int)(hash2(floorf((t + seed * 5) / every), seed + 2) * 4) % 4];
  }
}


// O contorno do corpo para um tamanho: em cada linha, a primeira e a última coluna dentro (in_body), e a célula de
// cada coluna. Muda só com a respiração (poucos tamanhos), então fica guardado.
#define SHAPES 8
#define SHAPE_MAX 160
typedef struct {
  int16_t w, h, n;
  int16_t first[SHAPE_MAX], last[SHAPE_MAX];  // -1: linha vazia; first = -2: linha com buraco (pixel a pixel)
  uint8_t cell_x[SHAPE_MAX];
} shape_t;
static shape_t *shapes;
static int shape_next;

static const shape_t *shape_of(int w, int h, int n) {
  if (w > SHAPE_MAX || h > SHAPE_MAX) return NULL;
  if (!shapes) shapes = os_big_calloc(SHAPES, sizeof(shape_t));
  if (!shapes) return NULL;
  for (int i = 0; i < SHAPES; i++)
    if (shapes[i].w == w && shapes[i].h == h && shapes[i].n == n) return &shapes[i];
  shape_t *sh = &shapes[shape_next];
  shape_next = (shape_next + 1) % SHAPES;
  sh->w = w, sh->h = h, sh->n = n;
  for (int px = 0; px < w; px++) sh->cell_x[px] = (uint8_t)(((px + 0.5f) / w) * n);
  for (int py = 0; py < h; py++) {
    float v = (py + 0.5f) / h;
    int first = -1, last = -1, count = 0;
    for (int px = 0; px < w; px++)
      if (in_body((px + 0.5f) / w, v)) {
        if (first < 0) first = px;
        last = px, count++;
      }
    sh->first[py] = first >= 0 && count != last - first + 1 ? -2 : first;
    sh->last[py] = last;
  }
  return sh;
}

// O mesmo corpo de agent_draw: o tom de cada célula uma vez (n×n), depois linhas inteiras sem conta nenhuma.
static bool draw_body_fast(uint16_t *fb, const uint16_t *tones, int bx, int by, int w, int h, int n, float tx,
                           float ty) {
  const shape_t *sh = shape_of(w, h, n);
  if (!sh || n > 32) return false;
  const int W = screen()->w, H = screen()->h;
  uint16_t cell[32 * 32];
  for (int cy = 0; cy < n; cy++)
    for (int cx = 0; cx < n; cx++) cell[cy * n + cx] = tones[tone_at(cx, cy, n, tx, ty)];
  for (int py = 0; py < h; py++) {
    int y = by + py;
    if (y < 0 || y >= H || sh->last[py] < 0) continue;
    float v = (py + 0.5f) / h;
    const uint16_t *row_cells = &cell[(int)(v * n) * n];
    uint16_t *row = fb + y * W;
    if (sh->first[py] == -2) {  // linha com buraco: pixel a pixel, como antes
      for (int px = 0; px < w; px++)
        if (in_body((px + 0.5f) / w, v) && bx + px >= 0 && bx + px < W)
          row[bx + px] = row_cells[sh->cell_x[px]];
      continue;
    }
    for (int px = sh->first[py]; px <= sh->last[py]; px++) {
      int x = bx + px;
      if (x >= 0 && x < W) row[x] = row_cells[sh->cell_x[px]];
    }
  }
  return true;
}

void agent_overhang(const agent_t *a, float *left, float *top, float *right, float *bottom) {
  *left = *top = *right = *bottom = 0;
  for (int i = 0; i < ACCESSORY_COUNT; i++) {
    const accessory_t *acc = &ACCESSORY_LIST[i];
    if (strcmp(acc->name, a->accessory) != 0) continue;
    int width = 0;
    for (int r = 0; r < acc->count; r++) width = (int)strlen(acc->rows[r]) > width ? (int)strlen(acc->rows[r]) : width;
    if (acc->ox < 0) *left = -acc->ox / 16.0f;
    if (acc->oy < 0) *top = -acc->oy / 16.0f;
    if (acc->ox + width > 16) *right = (acc->ox + width - 16) / 16.0f;
    if (acc->oy + acc->count > 16) *bottom = (acc->oy + acc->count - 16) / 16.0f;
  }
}

// A sombra no chão, debaixo do corpo: uma elipse pontilhada (Bayer) num tom bem escuro do agente, por cima do fundo
// que já está no quadro. Mais alto o corpo, menor e mais rala.
static void draw_shadow(uint16_t *fb, float cx, float cy, float rx, float ry, float strength, uint16_t c) {
  const screen_t *scr = screen();
  for (int y = (int)floorf(cy - ry); y <= (int)ceilf(cy + ry); y++) {
    if (y < 0 || y >= scr->h) continue;
    float dy = (y + 0.5f - cy) / ry;
    if (dy * dy >= 1) continue;
    float half = rx * sqrtf(1 - dy * dy);
    for (int x = (int)floorf(cx - half); x <= (int)ceilf(cx + half); x++) {
      if (x < 0 || x >= scr->w) continue;
      float dx = (x + 0.5f - cx) / rx, d = dx * dx + dy * dy;
      if (d >= 1) continue;
      // Mais densa no meio: o limiar do pontilhado cai do centro para a borda.
      if ((1 - d) * strength > (BAYER[(x & 3) + (y & 3) * 4] + 0.5f) / 16) fb[y * scr->w + x] = c;
    }
  }
}

void agent_draw(uint16_t *fb, const agent_t *a, int x, int y, int s, const agent_pose_t *pose) {
  rgb_t top, bottom;
  gradient_of(a, &top, &bottom);
  rgb_t black = {0, 0, 0}, white = {255, 255, 255};
  uint16_t tones[5] = {to565(mix(bottom, black, 0.38f)), to565(bottom), to565(mix(bottom, top, 0.5f)), to565(top),
                       to565(mix(top, white, 0.5f))};
  int n = s <= 64 ? 18 : s <= 160 ? 22 : 26;  // células do pontilhado (ditherCells)
  float tx = pose ? pose->turn_x : 0, ty = pose ? pose->turn_y : 0, sq = pose ? pose->squash : 0;
  float depth = pose ? pose->depth : 0, lift = pose ? pose->lift : 0;
  // A respiração (bodyFrame): o corpo alarga e achata em volta do meio de baixo.
  int w = (int)lroundf(s * (1 + 0.035f * sq)), h = (int)lroundf(s * (1 - 0.045f * sq));
  int bx = x + (s - w) / 2, by = y + (s - h);
  // Em camadas: cada plano anda com a cabeça na proporção da sua distância (a sombra, no chão, quase nada e para o
  // lado oposto; o corpo pouco; o acessório mais; os olhos, na frente, mais que todos), e o corpo flutua.
  int eye_dx = 0, eye_dy = 0, acc_dx = 0;
  if (depth > 0) {
    float rise = depth * lift * 0.035f * s;
    draw_shadow(fb, x + s * (0.5f - 0.03f * depth * tx), y + s * 1.01f, s * (0.40f - 0.06f * lift * depth), s * 0.04f,
                1.15f - 0.45f * lift * depth, to565(mix(bottom, black, 0.55f)));
    bx += (int)lroundf(depth * 0.025f * tx * s);
    by -= (int)lroundf(rise);
    eye_dx = (int)lroundf(depth * 0.03f * tx * s), eye_dy = (int)lroundf(depth * 0.025f * ty * s);
    acc_dx = (int)lroundf(depth * 0.04f * tx * s);
  }
  // Pixel a pixel só se faltar memória para o contorno guardado (o mesmo desenho, mais lento).
  if (!draw_body_fast(fb, tones, bx, by, w, h, n, tx, ty))
  for (int py = 0; py < h; py++) {
    float v = (py + 0.5f) / h;
    int cy = (int)(v * n);
    for (int px = 0; px < w; px++) {
      float u = (px + 0.5f) / w;
      if (!in_body(u, v)) continue;
      put(fb, bx + px, by + py, tones[tone_at((int)(u * n), cy, n, tx, ty)]);
    }
  }
  draw_eyes(fb, bx + eye_dx, by + eye_dy, w < h ? w : h, pose && pose->eyes ? pose->eyes : a->eyes, pose);
  // Os acessórios acompanham a cabeça, um pouco menos que os olhos.
  int hx = (int)lroundf((0.02f * tx) * s), hy = (int)lroundf((0.015f * ty - 0.03f * sq) * s);
  draw_accessory(fb, x + hx + acc_dx, by + hy, s, a->accessory, pose);
}
