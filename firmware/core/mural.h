// O Mural: as telas que os agentes mostram no Charm (uma lista para marcar, um cartão, um passo a passo, timers com
// nome; ADR 0309 do agentes.chat). Uma tela nova abre sozinha por cima da tela principal ou de uma resposta; por cima
// de uma ligação, de um pedido ou da procura, ela espera no app Mural, que guarda as VIEWS_MAX mais novas para abrir
// sem conexão. O que a pessoa marca volta ao agente quando ela sai da tela (ou quando a conexão volta).
#pragma once
#include <stdbool.h>

#include "link.h"

// Lê as telas guardadas (na partida).
void mural_init(void);
// Uma tela aberta agora: as outras telas de app.c só guardam o que chega (a resposta, o pedido) para depois.
bool mural_showing(void);
// LINK_VIEW e LINK_VIEW_CLOSE fora de uma tela de agente. `can_open`: nada por cima da tela principal ou da resposta
// (nem ligação, nem pedido, nem procura): uma tela nova abre agora.
void mural_event(link_event_t *e, bool can_open);
// A conexão voltou: o que a pessoa mudou sem ela vai ao servidor.
void mural_online(void);
// O app do menu. true: chegou algo que abre na tela principal (uma resposta, um pedido, a procura): o menu fecha.
bool mural_app(void);
// Quantas telas guardadas (o ponto no ícone).
int mural_count(void);
