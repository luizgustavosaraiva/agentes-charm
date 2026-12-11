#include "face.h"

#include "display.h"
#include "screen.h"

static const char *names[FACE_COUNT] = {"ocioso", "ouvindo", "pensando", "feliz"};
const char *face_name(face_t f) { return f < FACE_COUNT ? names[f] : "?"; }

void fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c) {
  const int W = screen()->w, H = screen()->h;
  for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++)
    for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) fb[j * W + i] = c;
}

// Retângulo de cantos arredondados (raio r).
void fill_round(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c) {
  const int W = screen()->w, H = screen()->h;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int dx = i < r ? r - i : (i >= w - r ? i - (w - r - 1) : 0);
      int dy = j < r ? r - j : (j >= h - r ? j - (h - r - 1) : 0);
      if (dx * dx + dy * dy <= r * r) {
        int px = x + i, py = y + j;
        if (px >= 0 && px < W && py >= 0 && py < H) fb[py * W + px] = c;
      }
    }
}

// Arco de "olho feliz": a metade de cima de um anel.
static void fill_arc(uint16_t *fb, int cx, int cy, int r, int t, uint16_t c) {
  for (int j = -r; j <= 0; j++)
    for (int i = -r; i <= r; i++) {
      int d = i * i + j * j;
      if (d <= r * r && d >= (r - t) * (r - t)) fill_rect(fb, cx + i, cy + j, 1, 1, c);
    }
}

void face_draw(uint16_t *fb, face_t face) {
  const int W = screen()->w, H = screen()->h;
  // Céu em degradê, do índigo ao azul, como o fundo dos agentes no app.
  for (int y = 0; y < H; y++) {
    uint8_t g = (uint8_t)(20 + y / 6), b = (uint8_t)(70 + y / 2);
    fill_rect(fb, 0, y, W, 1, rgb565(16, g, b));
  }

  // Corpo teal.
  uint16_t teal = rgb565(32, 196, 170), dark = rgb565(16, 120, 110), eye = rgb565(18, 28, 36);
  fill_round(fb, 50, 60, 140, 130, 34, dark);
  fill_round(fb, 50, 56, 140, 126, 34, teal);

  int lx = 92, rx = 148, ey = 116;
  switch (face) {
    case FACE_IDLE:  // olhos em pílula
      fill_round(fb, lx - 8, ey - 14, 16, 28, 8, eye);
      fill_round(fb, rx - 8, ey - 14, 16, 28, 8, eye);
      break;
    case FACE_LISTEN:  // olhos bem abertos
      fill_round(fb, lx - 12, ey - 18, 24, 36, 12, eye);
      fill_round(fb, rx - 12, ey - 18, 24, 36, 12, eye);
      break;
    case FACE_THINK:  // olhando para cima e para o lado
      fill_round(fb, lx - 2, ey - 22, 14, 22, 7, eye);
      fill_round(fb, rx - 2, ey - 22, 14, 22, 7, eye);
      break;
    case FACE_HAPPY:  // olhos em arco
      fill_arc(fb, lx, ey + 6, 14, 5, eye);
      fill_arc(fb, rx, ey + 6, 14, 5, eye);
      break;
    default:
      break;
  }
}
