// As telas dos avisos e do foco: o aviso de um agente, o foco e o resumo ao sair dele. Desenham o que recebem; o que
// cada toque faz está em avisos.c. Cada tela devolve os botões que desenhou, para o toque ser conferido no mesmo lugar.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"
#include "ui_apps.h"

// Um aviso: quem mandou (o rosto pequeno e o nome), quando (`when`, "14:05"; um que esperou diz a hora em que foi
// mandado), o texto e o botão "Ok". `urgent`: o selo âmbar "Urgente". `t`: segundos desde que apareceu (o agente pula
// no começo). `focus`: o botão realçado pelos botões físicos, -1.
typedef struct {
  const agent_t *who;
  const char *when, *text, *hint;
  bool urgent;
  float t;
  int focus;
} ui_notice_t;
void ui_draw_notice(uint16_t *fb, const ui_notice_t *v, app_buttons_t *out);

// O foco: desde quando (`since`, "14:05"; vazio sem hora certa), o que espera (`waiting`, "2 avisos, 1 pedido"; vazio
// se nada) e o botão "Sair do foco".
typedef struct {
  const char *since, *waiting, *hint;
  int focus;
} ui_focus_t;
void ui_draw_focus(uint16_t *fb, const ui_focus_t *v, app_buttons_t *out);

// Ao sair do foco: o que esperou (`counts`, "3 avisos, 1 pedido"; vazio se nada) e o botão "Ver" (ou "Ok").
void ui_draw_focus_left(uint16_t *fb, const char *counts, const char *hint, int focus, app_buttons_t *out);
