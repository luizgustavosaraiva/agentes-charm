#pragma once
#include <stdint.h>

// Rosto provisório para validar tela e orientação. O desenho fiel ao Lodi
// (port de packages/ui/src/agent/engine.js) substitui este depois.
typedef enum { FACE_IDLE, FACE_LISTEN, FACE_THINK, FACE_HAPPY, FACE_COUNT } face_t;

void face_draw(uint16_t *fb, face_t face);
const char *face_name(face_t f);

// Primitivas de desenho no framebuffer (cores via rgb565()).
void fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c);
void fill_round(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c);
