#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "agent.h"

// A conversa com o servidor agentes.chat por WebSocket (/api/gadgets/connect): a lista de agentes com quem a pessoa
// fala, a fala dela indo para a DM do agente escolhido e a resposta voltando em texto e em áudio.

#define LINK_MAX_AGENTS 16

typedef enum {
  LINK_ONLINE,        // conectado e autenticado: a lista de agentes chegou
  LINK_OFFLINE,       // caiu; tenta de novo sozinho
  LINK_AGENTS,        // a lista ou a aparência de um agente mudou
  LINK_SENT,          // a fala chegou ao servidor
  LINK_HEARD,         // o que a pessoa disse, em texto (vazio: não deu para entender)
  LINK_THINKING,      // o agente escolhido está pensando
  LINK_TYPING,        // ... escrevendo
  LINK_IDLE,          // ... parou
  LINK_STATUS,        // frase de trabalho do agente (`text`; vazia: parou)
  LINK_WORK,          // trabalho em segundo plano: `text` o título, `live`, `next_s` até o próximo update
  LINK_REPLY,         // resposta completa: texto e áudio em `reply` (`ask`: espera a pessoa)
  LINK_ERROR,         // `text` diz o quê
  LINK_UNAUTHORIZED,  // o Charm foi removido: precisa parear de novo
  LINK_LAST,          // a última conversa com um agente: `text` o que a pessoa disse, `reply.text` a resposta
  LINK_DECISION,      // um pedido que espera a pessoa: `id`, `text` o pedido, `reply.text` o porquê, `yes`/`no`
  LINK_DECIDED,       // a decisão `id` foi tomada (`live` = fechou; senão `text` diz por que não deu)
  LINK_UPDATE,        // a pessoa tocou em Atualizar no app (Dispositivos): `text` a versão
  LINK_OFFER,         // saiu uma versão nova para esta placa: `text` a versão, `live` = importante (min-version)
  LINK_FIND,          // a pessoa tocou em Encontrar dispositivo no app: `text` quem pede (pode ser vazio), `next_s` o limite
  LINK_FIND_STOP,     // ... e tocou em Parar no app
} link_event_type_t;

typedef struct {
  char *text;   // resposta em texto (malloc; quem recebe libera com link_event_free)
  int16_t *pcm; // fala da resposta, mono 16 kHz (pode ser NULL)
  size_t frames;
  struct audio_stream *stream;  // ou a fala chegando aos pedaços (toque com audio_play_stream)
} link_reply_t;

typedef struct {
  link_event_type_t type;
  char agent[40];  // de qual agente (id); vazio quando não é de um agente
  char text[200];
  bool live;       // LINK_WORK
  int next_s;      // LINK_WORK: segundos até o próximo update (-1: sem data)
  bool ask;        // LINK_REPLY: um pedido que espera a pessoa (aprovar, ir ao computador)
  bool history;    // LINK_REPLY montado da última conversa (não é uma resposta nova)
  char sticker[12];  // LINK_REPLY: o humor da figurinha que o agente mandou ("celebrate"…); vazio: não é figurinha
  bool failed;     // LINK_REPLY de um agente que não conseguiu responder: `text` o título, `reply.text` o motivo
  char id[40];     // LINK_DECISION/LINK_DECIDED
  char yes[24], no[24];
  link_reply_t reply;
} link_event_t;

void link_start(void);
void link_stop(void);
bool link_online(void);
// Há quanto tempo (ms) a conexão foi pedida e ainda não está pronta; 0 quando está pronta ou parada.
int64_t link_waiting_ms(void);
// O último erro de conexão, em palavras ("" se nenhum desde a última vez online).
const char *link_last_error(void);
// Espera um evento até `ms`; false se nada chegou.
bool link_wait(link_event_t *out, int ms);
void link_event_free(link_event_t *e);

// Posição do agente `id` na lista, ou -1.
int link_agent_index(const char *id);
// Lista atual (cópia) e o escolhido.
int link_agents(agent_t *out, int max);
int link_selected(void);
// Escolhe o agente: o próximo áudio vai para a DM dele. Fica salvo para o próximo boot.
void link_select(int index);

// Avisa que a pessoa começou a falar: o servidor já prepara o agente que vai responder (um servidor antigo ignora).
void link_talk_begin(void);

// Manda uma fala gravada (mono 16 kHz) ao agente escolhido.
bool link_talk(const int16_t *pcm, size_t frames);

// Falar as respostas (true) ou só mostrar o texto: vale já e nas próximas conexões.
void link_set_speak(bool speak);
// Pede a última conversa com o agente `index`; chega como LINK_LAST.
void link_last(int index);
// Números de energia e desempenho, para o diagnóstico de bateria (só números).
void link_stats(const int *values, const char *const *keys, int count);
// Quantas vezes a conexão pronta com o servidor caiu (diagnóstico).
int link_drops(void);
// Responde um pedido (LINK_DECISION) com sim ou não; o resultado volta como LINK_DECIDED.
void link_decide(const char *id, bool yes);
// Diz ao app como vai a atualização pedida por ele: `state` "installing", "failed" ou "busy"; `text` o motivo.
void link_update_status(const char *state, const char *text);
// Diz ao app como vai o Encontrar dispositivo: `state` "ringing" (começou a tocar) ou "stopped" (`by`: "touch",
// "button", "timeout" ou "app"). Devolve false se não deu para dizer (sem conexão): quem chama tenta de novo ao voltar.
bool link_find_status(const char *state, const char *by);
