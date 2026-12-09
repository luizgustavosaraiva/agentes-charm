#include "font.h"

#include <stddef.h>

#include "board.h"
#include "display.h"

// O próximo código UTF-8 de `s`. Uma sequência cortada no fim do texto vira U+FFFD, sem ler além do \0.
static uint32_t next_code(const char **s) {
  const uint8_t *p = (const uint8_t *)*s;
  uint32_t c = *p++;
  int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (more) c &= 0x3F >> more;
  for (; more; more--) {
    if ((*p & 0xC0) != 0x80) {
      c = 0xFFFD;
      break;
    }
    c = (c << 6) | (*p++ & 0x3F);
  }
  *s = (const char *)p;
  return c;
}

// As letras vêm em ordem de código (tools/gen_font.py).
static const glyph_t *lookup(const font_t *f, uint32_t code) {
  int lo = 0, hi = f->count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t c = f->glyphs[mid].code;
    if (c == code) return &f->glyphs[mid];
    if (c < code) lo = mid + 1;
    else hi = mid - 1;
  }
  return NULL;
}

// O que a fonte não tem vira um equivalente em ASCII que a pessoa lê ("≥" vira ">="); "" não desenha nada
// (emoji, seletores de variação, espaços de largura zero); NULL: sem equivalente, desenha "?".
static const char *substitute(uint32_t c) {
  switch (c) {
    case 0x00A0: case 0x2007: case 0x202F: case 0x205F: case 0x3000: return " ";
    case 0x00AD: case 0x200B: case 0x200C: case 0x200D: case 0x2060: case 0xFEFF: return "";
    case 0x2010: case 0x2011: case 0x2012: return "-";
    case 0x2032: return "'";
    case 0x2033: return "\"";
    case 0x2030: return "%o";
    case 0x2248: return "~";
    case 0x2260: return "!=";
    case 0x2264: return "<=";
    case 0x2265: return ">=";
    case 0x2192: return "->";
    case 0x2190: return "<-";
    case 0x2194: return "<->";
    case 0x21D2: return "=>";
    case 0x2713: case 0x2714: case 0x2705: case 0x2611: return "v";
    case 0x2717: case 0x2718: case 0x2715: case 0x274C: return "x";
    case 0x22C5: case 0x2219: return "*";
    case 0x221E: return "inf";
    case 0x221A: return "raiz ";
    case 0x2211: return "soma ";
    case 0x00AC: return "~";
    case 0x00B5: case 0x03BC: return "u";
    case 0x03C0: return "pi";
    case 0x03A9: return "Ohm";
    case 0x0394: case 0x2206: case 0x03B4: return "delta ";
    case 0x03B1: return "alfa";
    case 0x03B2: return "beta";
    case 0x03B3: return "gama";
    case 0x03B8: return "teta";
    case 0x03BB: return "lambda";
    case 0x03C3: return "sigma";
    case 0x03C6: return "fi";
    case 0x03C9: return "omega";
    case 0x2605: return "*";
  }
  if (c >= 0x2000 && c <= 0x200A) return " ";
  if (c >= 0xFE00 && c <= 0xFE0F) return "";             // seletores de variação (o "️" dos emoji)
  if (c >= 0x1F000 && c <= 0x1FAFF) return "";           // emoji
  if (c >= 0x2600 && c <= 0x27BF) return "";             // símbolos e dingbats (☀ ✨ ❤)
  if (c >= 0xE0000 && c <= 0xE007F) return "";           // marcas de bandeira
  return NULL;
}

// Anda pelo texto letra a letra, já com as trocas: devolve NULL no fim.
typedef struct {
  const char *s, *sub;
} walk_t;

static const glyph_t *next_glyph(const font_t *f, walk_t *w) {
  for (;;) {
    if (w->sub && *w->sub) return lookup(f, (uint8_t)*w->sub++);
    if (!*w->s) return NULL;
    uint32_t c = next_code(&w->s);
    const glyph_t *g = lookup(f, c);
    if (g) return g;
    w->sub = substitute(c);
    if (!w->sub) return lookup(f, '?');
  }
}

int text_width(const font_t *f, const char *s) {
  int w16 = 0;
  walk_t w = {s, NULL};
  for (const glyph_t *g; (g = next_glyph(f, &w));) w16 += g->advance;
  return (w16 + 8) >> 4;
}

// Mistura em RGB565 com os bytes já trocados para o painel.
static inline uint16_t blend(uint16_t bg_sw, uint16_t fg, int a /*0..15*/) {
  uint16_t bg = (uint16_t)((bg_sw >> 8) | (bg_sw << 8));
  int r = ((fg >> 11) * a + (bg >> 11) * (15 - a)) / 15;
  int g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a)) / 15;
  int b = ((fg & 31) * a + (bg & 31) * (15 - a)) / 15;
  uint16_t c = (uint16_t)((r << 11) | (g << 5) | b);
  return (uint16_t)((c >> 8) | (c << 8));
}

int text_draw(uint16_t *fb, const font_t *f, int x, int y, const char *s, uint16_t color, text_align_t align) {
  int w = text_width(f, s);
  if (align == ALIGN_CENTER) x -= w / 2;
  if (align == ALIGN_RIGHT) x -= w;
  // `color` chega no formato do painel (rgb565()); a mistura usa o valor natural.
  uint16_t fg = (uint16_t)((color >> 8) | (color << 8));
  int pen16 = x << 4;  // a posição em 1/16 de pixel; cada letra cai no pixel mais próximo da soma exata
  walk_t walk = {s, NULL};
  for (const glyph_t *g; (g = next_glyph(f, &walk));) {
    x = (pen16 + 8) >> 4;
    for (int row = 0; row < g->h; row++) {
      int py = y + g->y + row;
      if (py < 0 || py >= BOARD_LCD_H) continue;
      for (int col = 0; col < g->w; col++) {
        int px = x + g->x + col;
        if (px < 0 || px >= BOARD_LCD_W) continue;
        int i = row * g->w + col;
        uint8_t byte = f->bits[g->offset + i / 2];
        int a = (i & 1) ? (byte & 15) : (byte >> 4);
        if (a) fb[py * BOARD_LCD_W + px] = a == 15 ? color : blend(fb[py * BOARD_LCD_W + px], fg, a);
      }
    }
    pen16 += g->advance;
  }
  return w;
}
