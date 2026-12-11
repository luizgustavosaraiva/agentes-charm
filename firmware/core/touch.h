// Os gestos da tela de toque, a partir da leitura crua da porta (touch_panel.h): deslizar nas quatro direções, tocar,
// tocar duas vezes (o primeiro toque chega como TAP e o segundo como DOUBLE) e segurar parado (HOLD chega uma vez,
// ainda com o dedo na tela, depois de `touch_set_hold_ms`; soltar depois não gera mais nada). O mesmo código roda no
// aparelho e no simulador.
#pragma once
#include <stdbool.h>

typedef enum { TOUCH_NONE, TOUCH_LEFT, TOUCH_RIGHT, TOUCH_UP, TOUCH_DOWN, TOUCH_TAP, TOUCH_DOUBLE, TOUCH_HOLD } touch_gesture_t;

bool touch_init(void);  // false se a placa não tem toque
// Chame a cada ~20–50 ms.
touch_gesture_t touch_poll(void);
// Onde o último gesto começou, em unidades do quadro de desenho (screen.h), como as telas medem os botões.
void touch_where(int *x, int *y);
// Quanto tempo parado conta como segurar (padrão 700 ms).
void touch_set_hold_ms(int ms);
// O dedo está na tela agora (lê o chip na hora).
bool touch_down_now(void);
// O dedo está na tela agora? Em caso de sim, onde (em unidades, como touch_where).
bool touch_position_now(int *x, int *y);
