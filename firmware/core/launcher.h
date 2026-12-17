// O menu de ícones: uma grade de toque, como a de um relógio ou celular, com tudo o que o Charm faz além de conversar
// (os apps, o Wi-Fi, a bateria, o volume, a atualização, encontrar, os ajustes e o sobre). Só o desenho e o plano da
// grade; quem abre cada ícone é app.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "icons.h"
#include "screen.h"

// O plano da grade nesta tela, em unidades: cada célula (o ícone e o nome) é um alvo de toque de pelo menos 7 mm de
// lado, com lugar para o nome e um ladrilho de 3 pixels por pixel da arte, então quantas cabem por página depende do
// tamanho da tela (3×3 nas de 240 px, 3×2 na redonda de 466, 3×1 na deitada de 240×135, 4×3 numa de 320×240).
typedef struct {
  int cols, rows, per_page, pages;
  int top, cell_w, cell_h;  // onde a grade começa e o tamanho de cada célula
  int tile;                 // o lado do ladrilho
} launcher_plan_t;
void launcher_plan(launcher_plan_t *p);

// O que a grade mostra e em que ordem (os atalhos e o gravador antes dos de sempre): `ids` por posição. Daqui em
// diante, `focus`, o ícone aceso e o que launcher_hit devolve são posições na grade; launcher_icon diz qual é o ícone.
void launcher_set_order(const icon_t *ids, int n);
int launcher_count(void);
icon_t launcher_icon(int pos);

// A página `page` da grade. `focus`: o ícone realçado pelos botões (-1: nenhum, nas placas só de toque). `states`: o
// que cada ícone mostra do aparelho (ICON_COUNT itens). `hint`: como usar, no alto.
void ui_draw_launcher(uint16_t *fb, int page, int focus, const icon_state_t *states, const char *hint);
// Arrastando para os lados: só a faixa da grade, com a página `page` deslocada `offset_px` pixels (negativo: para a
// esquerda) e a vizinha entrando do outro lado (as páginas andam em roda). A dica e os pontos ficam como estão; `*y0` e
// `*y1` são as linhas que mudaram, as únicas a enviar. Na primeira chamada, a página `page` é tirada do próprio `fb`
// (que a mostra como ui_draw_launcher a deixou); a vizinha é desenhada uma vez. As duas ficam em dois quadros na PSRAM
// até launcher_drag_end; false se não há memória para eles (a página troca ao soltar).
bool ui_draw_launcher_drag(uint16_t *fb, int page, int offset_px, int focus, const icon_state_t *states, int *y0,
                           int *y1);
// O arrasto acabou: os quadros das páginas voltam à PSRAM.
void launcher_drag_end(void);
// O dedo em cima do ícone da posição `id` da página `page` (`pressed`) ou não: redesenha só a célula dele, com o fundo realçado, e
// diz onde ela fica no painel (`px`, pixels), para enviar só ela. false se o ícone não está nesta página.
bool ui_draw_launcher_press(uint16_t *fb, int page, int id, bool pressed, const icon_state_t *states, rect_t *px);
// As linhas do painel (pixels, y0 a y1-1) da grade: o que muda ao passar a página.
void launcher_band(int *y0, int *y1);
// A posição do ícone no ponto (x, y) unidades da página `page`, ou -1.
int launcher_hit(int page, int x, int y);
