// Os avisos dos agentes, o modo foco, os lugares e a primeira tela do dia, ligados ao resto do Charm (o contrato e o
// porquê de cada regra estão no ADR 0310 do agentes.chat). A conta fica em notices.c, focus.c, places.c e wake.c, as
// telas em ui_avisos.c; aqui, o que cada uma faz na hora e o que vai ao servidor. app.c chama estas funções nos
// pontos de sempre: a partida, os eventos da conexão, a volta do relógio (clocks_tick), o menu de ícones, os gestos
// da tela principal e o menu do Wi-Fi.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#include "link.h"

// Na partida, depois dos lembretes: o foco, os lugares e o que vai no `prefs`.
void avisos_init(void);
// Os Ajustes, o foco ou os lugares mudaram: o servidor fica sabendo (link_set_prefs).
void avisos_prefs(void);
// A conexão ficou pronta: os "vistos", as chegadas e saídas e a primeira tela do dia que esperavam.
void avisos_online(void);
// Um aviso chegou (LINK_NOTICE). Em foco, um que não é urgente espera em silêncio.
void avisos_notice(const link_notice_t *n);
// Um pedido chegou (LINK_DECISION): true se o foco o segura (sem som e sem abrir; sai no resumo).
bool avisos_hold_decision(void);
// A volta do relógio (de clocks_tick, a cada meio segundo): os lugares, a primeira tela do dia e o aviso que pode
// aparecer agora (`can_show`: nada de ligação nem de fala em curso). true se desenhou uma tela (quem chamou desenha a
// sua de novo).
bool avisos_tick(bool screen_on, bool can_show);
// O app Foco: entra em foco (se não estava) e mostra a tela dele. true se, ao sair, um pedido que esperou ficou aberto
// na tela principal (o menu fecha para ele aparecer).
bool avisos_focus_app(void);
// Na tela principal com a tela acesa, o Charm virou para baixo (`down`: entra em foco) ou voltou (a tela do foco, com
// "Sair do foco"). true se desenhou (quem chamou desenha a sua de novo).
bool avisos_turned(bool down);
// Ajustes › Wi-Fi › uma rede › Lugar: escolher Casa, Trabalho ou Nenhum. `connected`: é a rede de agora.
void avisos_place_menu(const char *ssid, bool connected);
// A legenda da tela principal em foco ("Em foco · 1 aviso, 1 pedido", ou "Em foco desde 14:05" se nada espera), ou
// NULL fora dele.
const char *avisos_caption(char *buf, size_t size);
