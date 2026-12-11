#pragma once
#include <stdint.h>

typedef struct {
  uint32_t code;
  uint8_t w, h;
  int8_t x, y;      // deslocamento a partir do ponto de origem (topo da linha)
  uint16_t advance;  // em 1/16 de pixel: o texto anda pela soma exata, como no navegador
  uint32_t offset;  // em font_t.bits, 4 bits por pixel
} glyph_t;

typedef struct {
  const glyph_t *glyphs;
  uint16_t count;
  const uint8_t *bits;
  uint8_t line_height, ascent;
  uint8_t emoji_px;  // o lado de um emoji nesta fonte (0: o do desenho, emoji_set.px)
} font_t;

// Os três tamanhos de letra das telas. Há um jogo por densidade (tools/gen_font.py): o de 240 px, em que uma unidade
// de desenho é um pixel, e o --hd, 4/3 maior. fonts() dá o que combina com a tela (screen.h); as telas usam só ele.
typedef struct {
  const font_t *small, *body, *title;
} font_set_t;
extern const font_t font_small, font_body, font_title;
extern const font_t font_small_hd, font_body_hd, font_title_hd;
const font_set_t *fonts(void);
#define F_SMALL (fonts()->small)
#define F_BODY (fonts()->body)
#define F_TITLE (fonts()->title)

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } text_align_t;

// Texto em UTF-8, com anti-aliasing, no quadro RGB565 da tela (em pixels).
// `y` é o topo da linha. Devolve a largura desenhada.
int text_draw(uint16_t *fb, const font_t *f, int x, int y, const char *utf8, uint16_t color, text_align_t align);
int text_width(const font_t *f, const char *utf8);
