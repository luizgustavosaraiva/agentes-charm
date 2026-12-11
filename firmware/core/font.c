#include "font.h"

#include <stdbool.h>
#include <stddef.h>

#include "display.h"
#include "emoji.h"
#include "screen.h"

// Os jogos de letras. Com a tela dada na compilação (PORT_DISPLAY_W e PORT_DISPLAY_WIDTH_UM, board_info.h), só o jogo
// dela é declarado aqui: o outro fica sem referência, e o ligador o deixa fora do binário.
#define JOGO_SD {{&font_small, &font_body, &font_title}, 256}
#define JOGO_HD {{&font_small_hd, &font_body_hd, &font_title_hd}, 341}
#ifdef PORT_DISPLAY_W
#define FIXED_PX_PER_MM (PORT_DISPLAY_W * 100000 / PORT_DISPLAY_WIDTH_UM)  // no #if, a conta é em intmax_t
#if FONT_FITS(FONT_BODY_LINE_HD, FIXED_PX_PER_MM)
static const font_jogo_t fixed = JOGO_HD;
#else
static const font_jogo_t fixed = JOGO_SD;
#endif
const font_jogo_t *font_jogo(int px_per_mm) {
  (void)px_per_mm;  // a escolha já foi feita na compilação, com a mesma regra
  return &fixed;
}
#else
const font_jogo_t *font_jogo(int px_per_mm) {
  static const font_jogo_t sd = JOGO_SD, hd = JOGO_HD;
  return FONT_FITS(FONT_BODY_LINE_HD, px_per_mm) ? &hd : &sd;
}
#endif

const font_set_t *fonts(void) { return &font_jogo(screen()->px_per_mm)->set; }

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

// Os emoji coloridos (core/emoji.c), também em ordem de código.
static const emoji_t *lookup_emoji(uint32_t code) {
  int lo = 0, hi = emoji_set.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t c = emoji_set.list[mid].code;
    if (c == code) return &emoji_set.list[mid];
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
    case 0x20E3: return "";  // o quadradinho de "1️⃣": fica o número
  }
  if (c >= 0x2000 && c <= 0x200A) return " ";
  if (c >= 0xFE00 && c <= 0xFE0F) return "";             // seletores de variação (o "️" dos emoji)
  if (c >= 0x1F000 && c <= 0x1FAFF) return "";           // emoji
  if (c >= 0x2600 && c <= 0x27BF) return "";             // símbolos e dingbats (☀ ✨ ❤)
  if (c >= 0xE0000 && c <= 0xE007F) return "";           // marcas de bandeira
  return NULL;
}

// Anda pelo texto letra a letra, já com as trocas: cada passo é uma letra da fonte ou um emoji; false no fim.
typedef struct {
  const char *s, *sub;
  const glyph_t *g;
  const emoji_t *e;
} walk_t;

// O lado de um emoji na fonte `f`: o do desenho, ou o que a fonte pede (as maiores, --hd).
static int emoji_px(const font_t *f) { return f->emoji_px ? f->emoji_px : emoji_set.px; }
// Um emoji ocupa o seu quadrado e um pixel de cada lado, em 1/16 de pixel como as letras.
#define EMOJI_ADVANCE(f) ((emoji_px(f) + 2) << 4)

static bool next_item(const font_t *f, walk_t *w) {
  w->g = NULL;
  w->e = NULL;
  for (;;) {
    // Uma letra da troca que a fonte não tenha não desenha nada (g fica NULL) e o texto segue.
    if (w->sub && *w->sub) {
      w->g = lookup(f, (uint8_t)*w->sub++);
      return true;
    }
    if (!*w->s) return false;
    uint32_t c = next_code(&w->s);
    if ((w->g = lookup(f, c))) return true;
    if ((w->e = lookup_emoji(c))) return true;
    // Depois do "junta" (U+200D) vem a outra metade de um emoji composto (👨‍💻): fica só a primeira.
    if (c == 0x200D) {
      if (*w->s) next_code(&w->s);
      continue;
    }
    w->sub = substitute(c);
    if (!w->sub) {
      w->g = lookup(f, '?');
      return true;
    }
  }
}

static int item_advance(const font_t *f, const walk_t *w) { return w->e ? EMOJI_ADVANCE(f) : w->g ? w->g->advance : 0; }

int text_width(const font_t *f, const char *s) {
  int w16 = 0;
  walk_t w = {s, NULL, NULL, NULL};
  while (next_item(f, &w)) w16 += item_advance(f, &w);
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

// Um emoji em cores, com o alfa do desenho: o quadrado assenta na linha de base, como no app. Numa fonte maior que o
// desenho, cada pixel dele cobre os da tela que caem nele (o mais próximo).
static void draw_emoji(uint16_t *fb, const font_t *f, const emoji_t *e, int x, int y) {
  const int W = screen()->w, H = screen()->h, src = emoji_set.px, px = emoji_px(f);
  int top = y + f->ascent - px + 2;
  const uint8_t *bits = emoji_set.bits + e->offset;
  for (int row = 0; row < px; row++) {
    int py = top + row;
    if (py < 0 || py >= H) continue;
    const uint8_t *line = bits + (row * src / px) * src * 3;
    for (int col = 0; col < px; col++) {
      int qx = x + 1 + col;
      const uint8_t *p = line + (col * src / px) * 3;
      if (qx < 0 || qx >= W || !p[2]) continue;
      uint16_t c = (uint16_t)((p[0] << 8) | p[1]);
      uint16_t c_sw = (uint16_t)((c >> 8) | (c << 8));
      fb[py * W + qx] = p[2] == 15 ? c_sw : blend(fb[py * W + qx], c, p[2]);
    }
  }
}

int text_draw(uint16_t *fb, const font_t *f, int x, int y, const char *s, uint16_t color, text_align_t align) {
  const int W = screen()->w, H = screen()->h;
  int w = text_width(f, s);
  if (align == ALIGN_CENTER) x -= w / 2;
  if (align == ALIGN_RIGHT) x -= w;
  // `color` chega no formato do painel (rgb565()); a mistura usa o valor natural.
  uint16_t fg = (uint16_t)((color >> 8) | (color << 8));
  int pen16 = x << 4;  // a posição em 1/16 de pixel; cada letra cai no pixel mais próximo da soma exata
  walk_t walk = {s, NULL, NULL, NULL};
  while (next_item(f, &walk)) {
    x = (pen16 + 8) >> 4;
    pen16 += item_advance(f, &walk);
    if (walk.e) {
      draw_emoji(fb, f, walk.e, x, y);
      continue;
    }
    const glyph_t *g = walk.g;
    if (!g) continue;
    for (int row = 0; row < g->h; row++) {
      int py = y + g->y + row;
      if (py < 0 || py >= H) continue;
      for (int col = 0; col < g->w; col++) {
        int px = x + g->x + col;
        if (px < 0 || px >= W) continue;
        int i = row * g->w + col;
        uint8_t byte = f->bits[g->offset + i / 2];
        int a = (i & 1) ? (byte & 15) : (byte >> 4);
        if (a) fb[py * W + px] = a == 15 ? color : blend(fb[py * W + px], fg, a);
      }
    }
  }
  return w;
}
