#pragma once
#include <stdbool.h>

// O Charm inteiro. A porta chama depois de ligar (app_main no ESP32, a tarefa do núcleo no simulador) e não volta.
void app_run(void);

// Conectar a um servidor pelo cabo (a página de instalação, por Improv): grava o servidor e o convite, esquece o
// pareamento que houver e pede um código novo assim que o Wi-Fi estiver no ar. false: endereço ou convite inválido.
// Pode ser chamada de outra tarefa.
bool app_connect(const char *server, const char *invite);

typedef struct {
  // "asked": o pedido foi para a pessoa do convite (`name`); "invalid": convite vencido ou já usado, vale o QR;
  // "qr": sem convite, o QR na tela; "offline": o servidor não respondeu; "nowifi": ainda sem Wi-Fi.
  char state[12];
  char name[48];
  char code[16];  // o código na tela, K7Q·4ZP
} app_connect_outcome_t;
// O que deu o pedido de código que app_connect provocou; false enquanto ele não aconteceu.
bool app_connect_result(app_connect_outcome_t *out);
// O mesmo, esperando até `timeout_ms`; sem resposta, "nowifi" ou "offline".
void app_connect_wait(app_connect_outcome_t *out, int timeout_ms);
