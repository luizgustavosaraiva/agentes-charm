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
} font_t;

extern const font_t font_small, font_body, font_title;

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } text_align_t;

// Texto em UTF-8, com anti-aliasing, num framebuffer RGB565 240x240.
// `y` é o topo da linha. Devolve a largura desenhada.
int text_draw(uint16_t *fb, const font_t *f, int x, int y, const char *utf8, uint16_t color, text_align_t align);
int text_width(const font_t *f, const char *utf8);
