#pragma once
#include <stdbool.h>

typedef enum { BTN_BOOT, BTN_PLUS, BTN_PWR, BTN_COUNT } button_t;

typedef struct {
  button_t button;
  bool pressed;  // true ao apertar, false ao soltar
} button_event_t;

void buttons_init(void);
// Espera um evento de botão até `ms` milissegundos; false se nada aconteceu.
bool buttons_wait(button_event_t *out, int ms);
const char *button_name(button_t b);
// Leitura mais espaçada enquanto o chip cochila (menos despertares).
void buttons_slow(bool on);
