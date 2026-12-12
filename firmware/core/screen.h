// A tela como o núcleo a vê: o tamanho e o formato que a porta informa (board()->display) e o plano que leva o
// desenho do Charm para ela.
//
// As telas do núcleo são desenhadas em **unidades**. Uma unidade é um pixel do desenho das primeiras placas (240×240,
// 1,54"), na escala das letras que a densidade da tela pediu (font.h): 1 pixel nas telas de 240 px, 4/3 de pixel com
// as letras --hd. O plano põe um quadro na área útil da tela e diz quantas unidades ele tem:
//
//   - quadrada: o quadro é o painel inteiro (240×240 unidades nas placas de 240 px);
//   - deitada (mais larga que alta e baixa, como a de 240×135 do M5Stack Cardputer): o painel inteiro também, e as
//     telas põem o agente à esquerda e o texto ao lado; uma deitada alta o bastante para as telas em coluna (320×240)
//     conta como quadrada e só ganha largura;
//   - redonda: um quadrado dentro do círculo, com folga na borda; nada do que importa fica de fora, e quem quer usar o
//     resto do círculo pergunta a screen_band onde cada faixa cabe.
//
// As telas se organizam pelo tamanho do quadro (UW × UH unidades): numa tela maior cabem mais linhas e mais ícones, em
// vez de tudo esticar. Nas placas de 240×240 o desenho é o de sempre, pixel a pixel. Os tamanhos físicos (os gestos, a
// área mínima de um toque) vêm em micrômetros e passam pela densidade do painel.
#pragma once
#include <stdbool.h>

typedef struct {
  int x, y, w, h;
} rect_t;

// A forma da tela, que decide a organização das telas.
typedef enum { SCREEN_SQUARE, SCREEN_WIDE, SCREEN_ROUND } screen_form_t;
// A menor altura, em unidades, em que as telas em coluna (o agente em cima, o texto embaixo) cabem.
#define SCREEN_COLUMN_UH 200

typedef struct {
  int w, h;        // o painel, em pixels
  bool round;      // redonda: o útil é o círculo inscrito
  bool oled;       // AMOLED: o preto de verdade apaga o pixel (e gasta menos)
  int px_per_mm;   // densidade, em pixels por milímetro ×100 (865 numa tela de 240 px e 27,72 mm)
  screen_form_t form;
  rect_t frame;    // onde o quadro cai, em pixels
  int unit_q8;     // pixels por unidade, ×256 (256 = 1 pixel por unidade): o do jogo de letras (font.h)
  int uw, uh;      // o quadro, em unidades
} screen_t;

// O tamanho do quadro, em unidades: as telas se organizam por ele.
#define UW (screen()->uw)
#define UH (screen()->uh)
#define WIDE (screen()->form == SCREEN_WIDE)

// Lê a tela de board() e monta o plano. A partida chama uma vez, antes de desenhar.
void screen_init(void);
const screen_t *screen(void);

// Unidades → pixels: um comprimento, e uma posição no quadro (x e y).
int su(int units);
int sx(int ux);
int sy(int uy);
// Desloca o que for desenhado em unidades `dx_px` pixels para o lado (o que sair do painel é cortado); 0 volta ao lugar.
// Para a tela que acompanha o dedo (as páginas do menu de ícones): desenhar a página onde o dedo a levou.
void screen_shift(int dx_px);
// Pixels → unidades: um comprimento (a largura de um texto) e um ponto da tela (onde caiu um toque).
int us(int px);
void screen_to_units(int *x, int *y);
// Um comprimento físico (micrômetros) em pixels e em unidades.
int screen_um_px(int um);
int screen_um_units(int um);

// O lado mínimo de um alvo de toque (7 mm), em unidades: os botões, as células do menu e as faixas de toque das telas
// partem disto.
#define TOUCH_MIN_UM 7000
int screen_touch_min(void);

// O círculo da tela redonda em unidades do quadro: o centro e o raio (nas outras, o círculo inscrito no painel).
void screen_circle(int *cx, int *cy, int *r);

// O plano de uma faixa horizontal (de `y0` a `y1`, em unidades): de onde a onde ela cabe na área útil, em unidades,
// já com `inset` de folga em cada ponta. Na tela quadrada é o painel inteiro; na redonda, a corda do círculo na
// ponta da faixa mais longe do centro. Para quem alinha coisas às bordas (a barra de status, as dicas embaixo).
void screen_band(int y0, int y1, int inset, int *x0, int *x1);
