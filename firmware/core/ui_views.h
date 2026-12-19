// As telas que um agente mostra (views.h) e o app Mural, que as guarda. Desenham o que recebem; o que cada toque faz
// está em mural.c. Cada coisa que se toca é um alvo (ui_kit.h) de pelo menos 7 mm, com o id dito abaixo.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "views.h"

// Os alvos que não são um item (os itens, os timers e as telas do Mural têm o índice deles).
enum { UI_VIEW_HIT_TIMER = 100, UI_VIEW_HIT_RESTART };

typedef enum { UI_TIMER_READY, UI_TIMER_RUNNING, UI_TIMER_PAUSED, UI_TIMER_ENDED } ui_timer_state_t;
typedef struct {
  char clock[16];  // "04:59"
  uint8_t state;   // ui_timer_state_t
} ui_view_timer_t;

typedef struct {
  const view_t *v;
  int page;               // lista: a página
  int focus;              // o item (ou o botão) realçado pelos botões físicos; -1 sem
  const char *status;     // a linha de baixo no lugar da dica: o que aconteceu (NULL: a dica)
  bool status_warn;
  const char *hint;       // como usar, no pé
  const char *hint_short; // a mesma, mais curta, para quando a de cima não cabe (NULL: corta)
  const char *banner;     // por cima, no alto: o que chegou enquanto a tela estava aberta (NULL: nada)
  ui_view_timer_t timers[VIEW_TIMERS];  // timers: os da tela; passo a passo: o do passo de agora
} ui_view_t;

// Quantos itens de uma lista cabem numa página (cada um com 7 mm de altura, no mínimo).
int ui_view_rows(void);
// A tela. Devolve quantas páginas a lista tem (1 nas outras).
int ui_draw_view(uint16_t *fb, const ui_view_t *s);
// O que está no ponto (x, y) unidades: o índice do item ou do timer, UI_VIEW_HIT_*, ou -1.
int ui_view_hit(int x, int y);

// O Mural: as telas guardadas, da mais nova para a mais velha (cada uma um alvo com o índice dela), `focus` a
// realçada pelos botões físicos, ou como pedir uma quando não há nenhuma. Quando não cabem numa página (a tela
// deitada), mostra a página `page` e o "1/2" na dica. Devolve quantas páginas há.
int ui_draw_mural(uint16_t *fb, view_t *const *views, int count, int page, int focus, const char *warn,
                  const char *hint);
