// O que o hospedeiro mudou no aparelho simulado (toque, Wi-Fi, bateria), lido pelos módulos da porta.
#pragma once
#include <stdbool.h>

typedef struct {
  volatile bool touch_down;
  volatile int touch_x, touch_y;
  volatile bool wifi_up;
  volatile int mv, percent;
  volatile bool charging, usb;
} simstate_t;

extern simstate_t sim;
