#include "ui_kit.h"

#include <stdio.h>
#include <string.h>

void ui_fit(const font_t *f, const char *in, int width, char *out, size_t size) {
  strlcpy(out, in, size);
  if (text_w(f, out) <= width) return;
  size_t n = strlen(out);
  while (n > 0) {
    do n--; while (n > 0 && (out[n] & 0xC0) == 0x80);  // volta um caractere UTF-8 inteiro
    out[n] = 0;
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s…", out);
    if (text_w(f, tmp) <= width) {
      strlcpy(out, tmp, size);
      return;
    }
  }
}

int ui_wrap(const font_t *f, const char *text, int width, const char **starts, int *lens, int max) {
  int count = 0;
  const char *p = text;
  char buf[256];
  while (*p && count < max) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *line = p, *end = p, *best = NULL;
    for (;;) {
      const char *q = end;
      while (*q && *q != ' ' && *q != '\n') q++;  // fim da próxima palavra
      int n = (int)(q - line);
      if (n >= (int)sizeof buf) n = sizeof buf - 1;
      memcpy(buf, line, n);
      buf[n] = 0;
      if (text_w(f, buf) > width) break;
      best = q;
      if (!*q || *q == '\n') break;
      end = q + 1;
    }
    if (!best) {  // uma palavra maior que a linha: corta pelos caracteres
      best = line;
      do {
        const char *next = best + 1;
        while ((*next & 0xC0) == 0x80) next++;
        int n = (int)(next - line);
        memcpy(buf, line, n);
        buf[n] = 0;
        if (text_w(f, buf) > width && best > line) break;
        best = next;
      } while (*best && *best != ' ');
    }
    starts[count] = line;
    lens[count] = (int)(best - line);
    count++;
    p = best;
    if (*p == '\n') p++;
  }
  return count;
}

// As linhas da última quebra (as telas desenham uma de cada vez, no mesmo laço, então uma só basta).
#define MAX_LINES 24
static const char *line_starts[MAX_LINES];
static int line_lens[MAX_LINES];

int ui_count_lines(const font_t *f, const char *text, int width, int max) {
  return ui_wrap(f, text ? text : "", width, line_starts, line_lens, max < MAX_LINES ? max : MAX_LINES);
}

static int draw_lines(uint16_t *fb, const font_t *f, int x, int y, int width, const char *text, uint16_t color, int max,
                      text_align_t align) {
  char line[160];
  int n = ui_count_lines(f, text, width, max);
  for (int i = 0; i < n; i++) {
    int len = line_lens[i] < (int)sizeof line - 1 ? line_lens[i] : (int)sizeof line - 1;
    memcpy(line, line_starts[i], len);
    line[len] = 0;
    draw_text(fb, f, x, y + i * lh(f), line, color, align);
  }
  return n;
}

int ui_draw_wrapped(uint16_t *fb, const font_t *f, int x, int y, int width, const char *text, uint16_t color,
                    int max) {
  return draw_lines(fb, f, x, y, width, text, color, max, ALIGN_LEFT);
}

int ui_draw_wrapped_center(uint16_t *fb, const font_t *f, int cx, int y, int width, const char *text, uint16_t color,
                           int max) {
  return draw_lines(fb, f, cx, y, width, text, color, max, ALIGN_CENTER);
}

uint16_t ui_mix(uint32_t a, uint32_t b, int k, int of) {
  int c[3];
  for (int i = 0; i < 3; i++) {
    int sh = 16 - 8 * i, ca = (a >> sh) & 255, cb = (b >> sh) & 255;
    c[i] = ca + (cb - ca) * k / of;
  }
  return rgb565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
}

void ui_round_grad(uint16_t *fb, int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom) {
  const int W = screen()->w, H = screen()->h;
  int x0 = sx(x), y0 = sy(y);
  w = sx(x + w) - x0, h = sy(y + h) - y0, r = su(r);
  x = x0, y = y0;
  for (int j = 0; j < h; j++) {
    uint16_t c = ui_mix(top, bottom, j, h > 1 ? h - 1 : 1);
    for (int i = 0; i < w; i++) {
      int dx = i < r ? r - i : (i >= w - r ? i - (w - r - 1) : 0);
      int dy = j < r ? r - j : (j >= h - r ? j - (h - r - 1) : 0);
      int px = x + i, py = y + j;
      if (dx * dx + dy * dy <= r * r && px >= 0 && px < W && py >= 0 && py < H) fb[py * W + px] = c;
    }
  }
}

uint16_t ui_on_gradient(uint32_t top, uint32_t bottom) {
  static const int weight[3] = {299, 587, 114};  // luminosidade de R, G e B
  int sum = 0;
  for (int i = 0; i < 3; i++) {
    int sh = 16 - 8 * i;
    sum += weight[i] * (int)(((top >> sh) & 255) + ((bottom >> sh) & 255)) / 2;
  }
  return sum / 1000 > 150 ? rgb565(0x10, 0x16, 0x1d) : rgb565(0xff, 0xff, 0xff);
}
