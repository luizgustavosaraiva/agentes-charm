#pragma once
#include <stdbool.h>

// A ligação com o servidor agentes.chat. Fica separada do código da placa para,
// no futuro, o firmware poder falar com outros servidores pela mesma interface.

#include "board_info.h"
#ifndef CHARM_FIRMWARE  // o simulador pode se passar por uma versão antiga (para testar a atualização)
#define CHARM_FIRMWARE "0.20.1"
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
} pair_code_t;

// Pede um código novo ao servidor configurado.
bool server_pair_start(pair_code_t *code);
// Pergunta uma vez se a pessoa já aceitou. Em PAIR_DONE, o pareamento fica salvo.
pair_state_t server_pair_poll(const pair_code_t *code);

typedef enum {
  ASK_SENT,    // o pedido foi para a pessoa com "Conectar um Charm" aberto nesta rede (`name`)
  ASK_NOBODY,  // ninguém esperando nesta rede: digite o código no agentes.chat
  ASK_GONE,    // o código venceu ou já foi respondido: peça outro
  ASK_LIMIT,   // pedidos demais desta rede: espere um pouco
  ASK_ERROR,   // servidor fora do ar ou resposta estranha
} ask_result_t;

// "Pedir para conectar": o servidor manda o pedido, com este código, a quem está com a janela "Conectar um Charm"
// aberta na mesma internet. Em ASK_SENT, `name` é o primeiro nome dela.
ask_result_t server_pair_ask(const pair_code_t *code, char *name, int name_size);
