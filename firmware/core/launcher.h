// O menu de ícones: uma grade de toque, como a de um relógio ou celular, com tudo o que o Charm faz além de conversar
// (os apps, o Wi-Fi, a bateria, o volume, a atualização, encontrar, os ajustes e o sobre). Só o desenho e o plano da
// grade; quem abre cada ícone é app.c.
#pragma once
#include <stdint.h>

#include "icons.h"

// O plano da grade nesta tela, em unidades: cada célula (o ícone e o nome) é um alvo de toque de pelo menos 7 mm de
// lado, com lugar para o nome e um ladrilho de 3 pixels por pixel da arte, então quantas cabem por página depende do
// tamanho da tela (3×3 nas de 240 px, 3×2 na redonda de 466, 3×1 na deitada de 240×135, 4×3 numa de 320×240).
typedef struct {
  int cols, rows, per_page, pages;
  int top, cell_w, cell_h;  // onde a grade começa e o tamanho de cada célula
  int tile;                 // o lado do ladrilho
} launcher_plan_t;
void launcher_plan(launcher_plan_t *p);

// A página `page` da grade. `focus`: o ícone realçado pelos botões (-1: nenhum, nas placas só de toque). `states`: o
// que cada ícone mostra do aparelho (ICON_COUNT itens). `hint`: como usar, no alto.
void ui_draw_launcher(uint16_t *fb, int page, int focus, const icon_state_t *states, const char *hint);
// O ícone no ponto (x, y) unidades da página `page`, ou -1.
int launcher_hit(int page, int x, int y);
