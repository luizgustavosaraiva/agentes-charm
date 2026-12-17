// O que o Charm captura para depois (ADR 0308 do agentes.chat): os atalhos de anotar, a fala dita sem internet e a vez
// da caixa de saída (outbox.h), que manda o que ficou guardado assim que a conexão volta, um registro de cada vez e
// esperando o servidor dizer que guardou. As telas ficam em app.c; o gravador, em rec.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "link.h"

void capture_init(void);
// A conexão ficou pronta: os atalhos e o que o servidor sabe ficam guardados para quando ela cair.
void capture_online(void);

// Os atalhos do menu: os do último servidor que os mandou (sobrevivem sem internet e ao desligar).
int capture_shortcuts(link_shortcut_t *out, int max);
// O atalho de nome de app `id`, ou NULL.
bool capture_shortcut(const char *id, link_shortcut_t *out);

// O gravador está à mão: há onde guardar e o último servidor recebe gravações ("rec").
bool capture_recorder(void);
// Dá para guardar a fala agora (sem internet), para mandar depois; senão `why` diz por quê.
bool capture_can_keep(char *why, size_t why_size);
// Guarda a fala (já normalizada) dita ao agente `agent` no app `app` (NULL: a conversa comum). false: não coube.
bool capture_keep_talk(const int16_t *pcm, size_t frames, const char *app, const char *agent);
// Quantas falas esperam a internet.
int capture_waiting(void);
// Por que as falas guardadas não estão indo agora, nas palavras do servidor (o limite de voz do dia…), ou NULL.
const char *capture_holding(void);
// Um id novo para o que nasce no Charm (`prefix` + contador guardado + relógio): nunca repete no mesmo aparelho.
void capture_new_id(const char *prefix, char *out, size_t size);
// A hora certa (segundos desde 1970), ou 0 se o relógio ainda não acertou.
int64_t capture_wall(void);

// A vez da caixa: lê as respostas do servidor e manda o próximo registro. No laço principal e nas telas (clocks_tick),
// nunca durante uma fala ou uma ligação.
void capture_tick(void);
// O que a caixa tem a dizer na tela (uma fala entregue, uma recusada), uma vez; false se nada. `warn`: deu errado.
bool capture_note(char *out, size_t size, bool *warn);
