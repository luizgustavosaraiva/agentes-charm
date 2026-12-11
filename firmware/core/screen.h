// A tela como o núcleo a vê: o tamanho e o formato que a porta informa (board()->display) e o plano que leva o
// desenho do Charm para ela.
//
// As telas do núcleo são desenhadas em **unidades**, num quadro de 240×240 unidades (o tamanho das primeiras
// placas). O plano põe esse quadro dentro da área útil da tela e diz quantos pixels vale cada unidade:
//
//   - tela quadrada: o quadro ocupa o painel inteiro (centrado, se o painel não for quadrado);
//   - tela redonda: o quadro é um quadrado dentro do círculo, com folga na borda; nada do que importa fica de fora.
//
// Nas placas de 240×240 uma unidade é um pixel: o desenho é o de sempre, pixel a pixel. Os tamanhos físicos (os
// gestos, a área mínima de um toque) vêm em micrômetros e passam pela densidade do painel.
#pragma once
#include <stdbool.h>

#define SCREEN_UNITS 240  // o lado do quadro de desenho, em unidades

typedef struct {
  int x, y, w, h;
} rect_t;

typedef struct {
  int w, h;        // o painel, em pixels
  bool round;      // redonda: o útil é o círculo inscrito
  bool oled;       // AMOLED: o preto de verdade apaga o pixel (e gasta menos)
  int px_per_mm;   // densidade, em pixels por milímetro ×100 (866 numa tela de 240 px e 27,72 mm)
  rect_t frame;    // onde o quadro de 240 unidades cai, em pixels
  int unit_q8;     // pixels por unidade, ×256 (256 = 1 pixel por unidade)
} screen_t;

// Lê a tela de board() e monta o plano. A partida chama uma vez, antes de desenhar.
void screen_init(void);
const screen_t *screen(void);

// Unidades → pixels: um comprimento, e uma posição no quadro (x e y).
int su(int units);
int sx(int ux);
int sy(int uy);
// Pixels → unidades: um comprimento (a largura de um texto) e um ponto da tela (onde caiu um toque).
int us(int px);
void screen_to_units(int *x, int *y);
// Um comprimento físico (micrômetros) em pixels e em unidades.
int screen_um_px(int um);
int screen_um_units(int um);

// O plano de uma faixa horizontal (de `y0` a `y1`, em unidades): de onde a onde ela cabe na área útil, em unidades,
// já com `inset` de folga em cada ponta. Na tela quadrada é o painel inteiro; na redonda, a corda do círculo na
// ponta da faixa mais longe do centro. Para quem alinha coisas às bordas (a barra de status, as dicas embaixo).
void screen_band(int y0, int y1, int inset, int *x0, int *x1);
