// As figurinhas dos agentes, portadas de packages/ui/src/agent/stickers.ts (drawSticker): o agente no humor (pose e
// rosto), a sombra no chão e os adereços em pixel art nas cores dele. A arte dos adereços é const (flash).
#include "sticker.h"

#include <math.h>
#include <string.h>

#include "display.h"
#include "face.h"
#include "screen.h"

#define WAVE_SECONDS 1.6f  // um aceno: acena esse tempo e descansa o mesmo com a mão no alto

static const char *const MOODS[] = {"celebrate", "love", "deal", "thinking", "wow", "dizzy", "wave"};

// Adereços pequenos ("1" = uma célula), nas cores do agente.
static const char *const HEART[] = {"0110110", "1111111", "1111111", "0111110", "0011100", "0001000"};
static const char *const QUESTION[] = {"01110", "10001", "00010", "00100", "00000", "00100"};
static const char *const BANG[] = {"1", "1", "1", "1", "0", "1"};
static const char *const STAR[] = {"00100", "01110", "11111", "01110", "01010"};
static const char *const CHECK[] = {"0000001", "0000011", "1000110", "1101100", "0111000", "0010000"};
static const char *const HAND[] = {"0010100", "0010101", "1010101", "1010101", "1111111", "0111111", "0011110"};

bool sticker_known(const char *mood) {
  for (size_t i = 0; mood && i < sizeof MOODS / sizeof *MOODS; i++)
    if (strcmp(mood, MOODS[i]) == 0) return true;
  return false;
}

// Mistura a cor (r, g, b) sobre o pixel com opacidade `alpha` (0..1): a sombra e os corações que somem.
static void blend_px(uint16_t *fb, int x, int y, int r, int g, int b, float alpha) {
  const screen_t *s = screen();
  if (x < 0 || y < 0 || x >= s->w || y >= s->h) return;
  uint16_t *p = &fb[y * s->w + x];
  int pr = (*p >> 8 & 0xf8) | (*p >> 13), pg = (*p >> 3 & 0xfc) | (*p >> 9 & 3), pb = (*p << 3 & 0xf8) | (*p >> 2 & 7);
  *p = rgb565((uint8_t)lroundf(pr + (r - pr) * alpha), (uint8_t)lroundf(pg + (g - pg) * alpha),
              (uint8_t)lroundf(pb + (b - pb) * alpha));
}

static void rgb_of565(uint16_t c, int *r, int *g, int *b) {
  *r = (c >> 8 & 0xf8) | (c >> 13), *g = (c >> 3 & 0xfc) | (c >> 9 & 3), *b = (c << 3 & 0xf8) | (c >> 2 & 7);
}

// O mapa de pixels `rows` (`count` linhas) com o canto em (x, y) e células de `cell` pixels; `alpha` < 1 desbota.
static void pixels(uint16_t *fb, const char *const *rows, int count, float x, float y, float cell, uint16_t color,
                   float alpha) {
  int side = (int)ceilf(cell), r, g, b;
  rgb_of565(color, &r, &g, &b);
  for (int row = 0; row < count; row++)
    for (int col = 0; rows[row][col]; col++) {
      if (rows[row][col] != '1') continue;
      int px = (int)lroundf(x + col * cell), py = (int)lroundf(y + row * cell);
      if (alpha >= 1) fill_rect(fb, px, py, side, side, color);
      else
        for (int j = 0; j < side; j++)
          for (int i = 0; i < side; i++) blend_px(fb, px + i, py + j, r, g, b, alpha);
    }
}

#define PIXELS(fb, map, x, y, cell, color, alpha) \
  pixels(fb, map, (int)(sizeof map / sizeof *map), x, y, cell, color, alpha)

void sticker_draw(uint16_t *fb, const agent_t *a, const char *mood, float t, int x, int y, int size) {
  uint16_t c1, c2;
  agent_tones(a, &c1, &c2);
  const float S = (float)size;
  int s = (int)lroundf(S * 0.56f);
  float cell = S / 64, bounce = 0, ox = 0;
  agent_pose_t pose = {.t = t};
#define MOOD(name) (strcmp(mood, name) == 0)
  // O balanço do aceno em passos de pixel (-1, 0, 1): nenhum no quadro parado nem enquanto descansa.
  int lean = MOOD("wave") && fmodf(t, WAVE_SECONDS * 2) < WAVE_SECONDS ? (int)lroundf(sinf(t * (float)M_PI * 5)) : 0;
  if (MOOD("celebrate")) {
    float k = fabsf(sinf(t * 5));
    bounce = k * S * 0.12f;
    pose.expression = "star", pose.squash = k < 0.15f ? 1.4f : -0.5f;
  } else if (MOOD("love")) {
    pose.expression = "heart", pose.turn_x = sinf(t * 2) * 0.5f, pose.squash = sinf(t * 4) * 0.4f;
  } else if (MOOD("deal")) {
    pose.expression = "happy", pose.turn_y = sinf(t * 6) * 0.7f;
  } else if (MOOD("thinking")) {
    pose.look_x = 0.06f, pose.look_y = -0.06f;
    pose.turn_x = 0.6f + sinf(t) * 0.15f, pose.turn_y = -0.5f, pose.squash = sinf(t * 1.5f) * 0.3f;
  } else if (MOOD("wow")) {
    pose.expression = "surprised", pose.squash = -1;
    ox = sinf(t * 38) * S * 0.012f, bounce = S * 0.03f;
  } else if (MOOD("dizzy")) {
    pose.expression = "dizzy", pose.turn_x = cosf(t * 3) * 0.8f, pose.turn_y = sinf(t * 3) * 0.4f;
  } else if (MOOD("wave")) {
    pose.expression = "happy", pose.turn_x = 0.2f + lean * 0.15f;
  }
#undef MOOD
  int bx = (int)lroundf((S - s) / 2 + ox), by = (int)lroundf(S - s - S * 0.06f - bounce);
  // A sombra no chão, menor enquanto está no ar.
  float cx = S / 2, cy = S - S * 0.055f, rx = s * 0.42f * (1 - bounce / S), ry = S * 0.025f;
  for (int j = (int)floorf(cy - ry); j <= (int)ceilf(cy + ry); j++)
    for (int i = (int)floorf(cx - rx); i <= (int)ceilf(cx + rx); i++) {
      float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
      if (dx * dx / (rx * rx) + dy * dy / (ry * ry) <= 1) blend_px(fb, x + i, y + j, 0, 0, 0, 0.14f);
    }
  agent_draw(fb, a, x + bx, y + by, s, &pose);

  if (strcmp(mood, "celebrate") == 0) {  // confete das duas cores girando
    for (int i = 0; i < 8; i++) {
      float ang = i / 8.0f * 2 * (float)M_PI + t, r = S * (0.3f + 0.12f * fmodf(t * 1.3f + i * 0.37f, 1));
      int side = (int)ceilf(cell * 2.4f);
      fill_rect(fb, x + (int)lroundf(S / 2 + cosf(ang) * r), y + (int)lroundf(S * 0.38f + sinf(ang) * r * 0.6f), side,
                side, i % 2 ? c1 : c2);
    }
  } else if (strcmp(mood, "love") == 0) {  // três corações subindo e sumindo
    for (int i = 0; i < 3; i++) {
      float p = fmodf(t * 0.5f + i / 3.0f, 1);
      float px = S * (0.62f + i * 0.1f) + sinf(t * 3 + i) * cell * 3;
      PIXELS(fb, HEART, x + px, y + S * 0.4f - p * S * 0.35f, cell * 1.6f, i % 2 ? c1 : c2, 1 - p);
    }
  } else if (strcmp(mood, "deal") == 0) {
    PIXELS(fb, CHECK, x + S * 0.72f, y + S * 0.16f, cell * 2.2f, c2, 1);
  } else if (strcmp(mood, "thinking") == 0) {
    PIXELS(fb, QUESTION, x + S * 0.7f, y + S * 0.08f + sinf(t * 2) * cell * 2, cell * 2.4f, c2, 1);
  } else if (strcmp(mood, "wow") == 0) {
    PIXELS(fb, BANG, x + S * 0.8f, y + S * 0.12f, cell * 2.6f, c2, 1);
  } else if (strcmp(mood, "dizzy") == 0) {  // estrelas girando em volta da cabeça
    for (int i = 0; i < 3; i++) {
      float ang = t * 3 + i * 2.09f;
      PIXELS(fb, STAR, x + S / 2 + cosf(ang) * S * 0.26f - cell * 4, y + S * 0.2f + sinf(ang) * S * 0.06f, cell * 1.5f,
             i % 2 ? c1 : c2, 1);
    }
  } else if (strcmp(mood, "wave") == 0) {  // a mão no alto ao lado, os dedos inclinando mais que a palma
    float hand = cell * 2;
    for (int r = 0; r < (int)(sizeof HAND / sizeof *HAND); r++)
      pixels(fb, &HAND[r], 1, x + S * 0.74f + lean * fmaxf(0, 3 - r) * hand * 0.5f, y + S * 0.22f + r * hand, hand, c2, 1);
  }
}
