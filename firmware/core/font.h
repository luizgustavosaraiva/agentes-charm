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

// Os três tamanhos de letra das telas.
typedef struct {
  const font_t *small, *body, *title;
} font_set_t;
extern const font_t font_small, font_body, font_title;
extern const font_t font_small_hd, font_body_hd, font_title_hd;

// Há um jogo de letras por densidade (tools/gen_font.py): o de 240 px e o --hd, 4/3 maior. Cada jogo traz o tamanho
// da unidade de desenho que combina com ele (screen.h): uma unidade é um pixel do desenho das telas de 240 px, na
// escala das letras. Assim o que cabe numa linha cabe igual em qualquer tela, e a tela maior mostra mais.
typedef struct {
  font_set_t set;
  int unit_q8;  // pixels por unidade, ×256
} font_jogo_t;

// A escolha é pela densidade (pixels por milímetro ×100, a da tela): o maior jogo em que a linha do texto corrido
// (F_BODY) não passa de FONT_LINE_UM, ~2,5 mm na mão. Nas telas de 240 px e 27,72 mm (8,66 px/mm) a linha de 19 px
// dá 2,2 mm, e a do --hd daria 2,9: fica o de 240. Na redonda de 466 px (13 a 18 px/mm) a do --hd dá 1,4 a 1,9 mm:
// mesmo tamanho na mão, mais nítida. FONT_FITS é a regra, a mesma na compilação e na partida.
#define FONT_LINE_UM 2500
#define FONT_FITS(line_px, px_per_mm) ((line_px) * 100000 <= FONT_LINE_UM * (px_per_mm))
// A linha do texto corrido de cada jogo, em pixels: font_body.line_height e font_body_hd.line_height
// (tools/gen_font.py). Em números para a escolha poder ser feita na compilação; screen_init confere.
#define FONT_BODY_LINE 19
#define FONT_BODY_LINE_HD 25

// O jogo desta tela. Numa porta de uma tela só (PORT_DISPLAY_W, board_info.h) a escolha é feita na compilação, e o
// binário leva só as letras que usa; no simulador, que faz qualquer tela, na partida.
const font_jogo_t *font_jogo(int px_per_mm);
// As letras da tela (as do jogo que screen_init escolheu); as telas usam só estas.
const font_set_t *fonts(void);
#define F_SMALL (fonts()->small)
#define F_BODY (fonts()->body)
#define F_TITLE (fonts()->title)

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } text_align_t;

// Texto em UTF-8, com anti-aliasing, no quadro RGB565 da tela (em pixels).
// `y` é o topo da linha. Devolve a largura desenhada.
int text_draw(uint16_t *fb, const font_t *f, int x, int y, const char *utf8, uint16_t color, text_align_t align);
int text_width(const font_t *f, const char *utf8);
