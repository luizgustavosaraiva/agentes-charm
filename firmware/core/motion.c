#include "motion.h"

#include "display.h"
#include "os.h"
#include "screen.h"

static const char *TAG = "transicao";

// Quatro passos, cada um com pelo menos STEP_MIN_MS: cerca de 70 a 90 ms numa tela de 240×240 a 40 MHz, que é o
// tempo de o olho acompanhar sem a pessoa esperar. O SPI dita o ritmo; a espera só entra quando a faixa é pequena.
#define STEPS 4
#define STEP_MIN_MS 16

static bool allowed = true;
static motion_t pending;
static int band_y0 = -1, band_y1 = -1;  // -1: a tela inteira
static motion_stats_t last;

void motion_allow(bool on) { allowed = on; }
bool motion_allowed(void) { return allowed; }

void motion_next(motion_t m) { motion_next_band(m, -1, -1); }

void motion_next_band(motion_t m, int y0, int y1) {
  pending = m;
  band_y0 = y0, band_y1 = y1;
}

void motion_cancel(void) { pending = MOTION_NONE; }
bool motion_pending(void) { return pending != MOTION_NONE; }

void motion_last(motion_stats_t *out) { *out = last; }

// Quanto da tela nova já entrou no passo `k` de STEPS, em milésimos: rápido no começo e assentando no fim (a curva
// quadrática de "ease-out"), 438, 750, 938 e 1000.
static int entered(int k) {
  int rest = STEPS - k;
  return 1000 - 1000 * rest * rest / (STEPS * STEPS);
}

void present(const uint16_t *fb) {
  motion_t m = pending;
  pending = MOTION_NONE;
  if (m == MOTION_NONE || !allowed) {
    display_flush(fb);
    return;
  }
  const int W = screen()->w, H = screen()->h;
  const int y0 = band_y0 >= 0 ? band_y0 : 0, y1 = band_y1 >= 0 && band_y1 <= H ? band_y1 : H, bh = y1 - y0;
  int64_t t0 = os_us(), px = 0, first_us = 0;
  // O que fica fora da faixa vai como está, antes.
  if (y0 > 0) display_flush_rect(fb, 0, 0, W, y0), px += (int64_t)y0 * W;
  if (y1 < H) display_flush_rect(fb, 0, y1, W, H), px += (int64_t)(H - y1) * W;
  const bool vertical = m == MOTION_FROM_BOTTOM || m == MOTION_FROM_TOP;
  const int span = vertical ? bh : W;
  for (int k = 1; k <= STEPS && span > 0; k++) {
    int64_t step0 = os_us();
    int d = span * entered(k) / 1000;
    switch (m) {
      case MOTION_FROM_BOTTOM:  // o alto da tela nova aparece embaixo e sobe
        display_blit(fb, 0, y0, 0, y1 - d, W, d);
        break;
      case MOTION_FROM_TOP:  // o pé da tela nova aparece em cima e desce
        display_blit(fb, 0, y1 - d, 0, y0, W, d);
        break;
      case MOTION_FROM_RIGHT:  // a esquerda da tela nova aparece à direita e anda para a esquerda
        display_blit(fb, 0, y0, W - d, y0, d, bh);
        break;
      case MOTION_FROM_LEFT:
        display_blit(fb, W - d, y0, 0, y0, d, bh);
        break;
      case MOTION_NONE:
        break;
    }
    px += (int64_t)d * (vertical ? W : bh);
    if (k == 1) first_us = os_us() - t0;
    int spent = (int)((os_us() - step0) / 1000);
    if (k < STEPS && spent < STEP_MIN_MS) os_delay_ms(STEP_MIN_MS - spent);
  }
  last = (motion_stats_t){.frames = STEPS, .first_us = first_us, .us = os_us() - t0, .px = px};
  static const char *const SIDES[] = {"", "de baixo", "de cima", "da direita", "da esquerda"};
  LOGI(TAG, "transição %s: %d passos, o primeiro em %lld µs, %lld µs no total, %lld mil pixels", SIDES[m], last.frames,
       (long long)last.first_us, (long long)last.us, (long long)(last.px / 1000));
}
