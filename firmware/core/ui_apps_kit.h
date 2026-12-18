// O desenho comum das telas de app (ui_apps.c), para as telas de app em arquivos próprios (ui_avisos.c): a fileira de
// botões, a dica no pé e o título. Os mesmos de ui_apps.c, sem cópia.
#pragma once
#include <stdint.h>

#include "ui_apps.h"
#include "ui_kit.h"

// Nas telas quadradas as medidas são as das de 240×240, com a dica presa ao pé do quadro e tudo centrado em UW / 2.
// Na deitada (WIDE) cada app tem o seu arranjo: o número grande em cima, os botões mais baixos e a dica numa linha.
#define HINT_Y (WIDE ? UH - 17 : UH - 26)  // 214 nas telas de 240
#define BUTTON_H (WIDE ? 28 : 34)

// Uma fileira de até 3 botões lado a lado em `y`, com o alvo de toque crescendo para cima e para baixo até 7 mm.
void button_row(uint16_t *fb, int y, const char *const *labels, int count, int primary, int focus, app_buttons_t *out);
// A dica no pé da tela. `shorter`: a mesma dica, mais curta, usada quando `hint` não cabe (NULL: corta `hint`).
void hint_line_or(uint16_t *fb, const char *hint, const char *shorter);
void hint_line(uint16_t *fb, const char *hint);
// O título pequeno no alto, centrado.
void title_line(uint16_t *fb, const char *title);
