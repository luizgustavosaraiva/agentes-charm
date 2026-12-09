// A tela de toque crua: onde está o dedo agora. Os gestos (tocar, segurar, deslizar) são do núcleo (core/touch.c).
#pragma once
#include <stdbool.h>

bool touch_panel_init(void);  // false se a placa não tem toque
// 1 com o dedo na tela (e onde), 0 sem dedo, -1 se não deu para ler.
int touch_panel_read(int *x, int *y);
