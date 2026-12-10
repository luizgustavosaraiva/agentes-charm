#pragma once
#include <stdbool.h>

// A ligação com o servidor agentes.chat. Fica separada do código da placa para,
// no futuro, o firmware poder falar com outros servidores pela mesma interface.

#include "board_info.h"
#ifndef CHARM_FIRMWARE  // o simulador pode se passar por uma versão antiga (para testar a atualização)
#define CHARM_FIRMWARE "0.19.0"
#endif

typedef struct {
  char token[96];   // agg_…; vazio quando não pareado
  char org[64];     // workspace
  char person[64];  // quem aceitou o pareamento
} server_pairing_t;

// Pareamento guardado na NVS (vazio se nunca pareou).
void server_pairing(server_pairing_t *out);
bool server_paired(void);
void server_forget_pairing(void);

typedef enum {
  PAIR_WAITING,   // código na tela, esperando a pessoa aceitar
  PAIR_DONE,      // aceito: token guardado
  PAIR_DENIED,    // "Não fui eu"
  PAIR_EXPIRED,   // o código venceu: peça outro
  PAIR_ERROR,     // servidor fora do ar ou resposta estranha
} pair_state_t;

typedef struct {
  char user_code[16];  // K7Q4ZP
  char url[160];       // link do QR code
  char device_code[96];
  int interval_s;
  // Com um convite: "asked" (o pedido foi para a pessoa do convite, `asked_name`) ou "invalid" (vencido ou já usado:
  // vale o QR). Vazio sem convite.
  char invite[8];
  char asked_name[48];
} pair_code_t;

// Pede um código novo ao servidor configurado.
bool server_pair_start(pair_code_t *code);
// Pergunta uma vez se a pessoa já aceitou. Em PAIR_DONE, o pareamento fica salvo.
pair_state_t server_pair_poll(const pair_code_t *code);
