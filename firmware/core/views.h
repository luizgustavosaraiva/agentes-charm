// As telas que um agente mostra no Charm (ADR 0309 do agentes.chat): uma lista para marcar, um cartão com um resumo,
// um passo a passo e timers com nome. Chegam do servidor (o frame `view`) e ficam guardadas na flash, as VIEWS_MAX
// mais novas em VIEWS_BUDGET bytes, para abrir sem conexão (o app Mural). O que a pessoa marca, e o passo onde parou,
// vale aqui até o servidor mandar a tela dizendo o mesmo: até lá é "a contar" e vai de novo a cada conexão.
//
// Só o modelo e a guarda; as telas estão em ui_views.c e mural.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VIEWS_MAX 3          // quantas telas o Charm guarda
#define VIEWS_BUDGET 6144    // quanto as guardadas ocupam na flash, juntas
#define VIEW_ENTRIES 30      // itens de uma lista (os passos são até 20; as linhas do cartão, 6; os timers, 4)
#define VIEW_TEXTS 5120      // os textos de uma tela (o servidor garante até 5.000 bytes)
#define VIEW_TIMERS 4

typedef enum { VIEW_LIST, VIEW_CARD, VIEW_STEPS, VIEW_TIMERS_KIND } view_kind_t;

// Os ícones das linhas de um cartão, na ordem de CHARM_CARD_ICONS do servidor.
typedef enum {
  VIEW_ICON_NONE,
  VIEW_ICON_CALENDAR,
  VIEW_ICON_CLOCK,
  VIEW_ICON_CHECK,
  VIEW_ICON_ALERT,
  VIEW_ICON_SUN,
  VIEW_ICON_RAIN,
  VIEW_ICON_CLOUD,
  VIEW_ICON_AGENT,
  VIEW_ICON_COUNT
} view_icon_t;

typedef struct {
  char key[16];      // o id do item ou do timer (o servidor o tira do texto)
  uint16_t text;     // onde o texto começa em `texts`
  uint8_t done;      // lista: marcado
  uint8_t touched;   // lista: a pessoa mudou aqui e o servidor ainda não mandou a tela dizendo o mesmo
  uint8_t icon;      // cartão: view_icon_t
  int32_t seconds;   // passo: o timer dele (0: sem); timer: quanto conta
} view_entry_t;

typedef struct {
  uint8_t version;       // 0: lugar livre
  uint8_t kind;          // view_kind_t
  uint8_t count;         // itens, linhas, passos ou timers
  uint8_t check;         // lista: a pessoa marca os itens
  uint8_t step;          // passo a passo: onde a pessoa está (`count`: terminou)
  uint8_t step_touched;  // ... mudado aqui, ainda não confirmado pelo servidor
  uint16_t footer;       // cartão: onde o rodapé começa em `texts` (0xFFFF: sem rodapé)
  uint32_t seq;          // a ordem de chegada: a maior é a mais nova
  char id[40];
  char agent[40];        // o id do agente que mostrou
  char agent_name[40];   // e o nome, para a tela sem a lista de agentes (o Charm ligou sem conexão)
  char title[96];        // até 40 caracteres
  uint16_t used;         // bytes ocupados em `texts`
  view_entry_t e[VIEW_ENTRIES];
  char texts[VIEW_TEXTS];
} view_t;

// Lê o que está guardado (na partida).
void views_init(void);
// Quantas há, e a `i`-ésima, da mais nova para a mais velha.
int views_count(void);
view_t *views_at(int i);
view_t *views_find(const char *id);
static inline const char *view_text(const view_t *v, int i) { return v->texts + v->e[i].text; }

typedef enum {
  VIEWS_ADDED,     // nova
  VIEWS_UPDATED,   // o agente mudou o que ela mostra
  VIEWS_SAME,      // a mesma de novo (o agente a mostra outra vez)
  VIEWS_ECHO,      // a resposta do servidor ao que a pessoa mandou: só confirma
  VIEWS_BAD,       // não deu para ler (ou não cabe)
} views_put_t;
// Um frame `view` (o JSON inteiro). O servidor manda a tela de volta logo depois de um `view.done`: uma igual que
// chega nos segundos seguintes é essa resposta (VIEWS_ECHO), não um pedido para mostrar de novo. `now`: o relógio
// monotônico (ms). Guarda na flash; a mais velha sai para caber. `*out`: a tela guardada.
views_put_t views_put(const char *json, int64_t now, view_t **out);
// O agente fechou: sai daqui. false se não estava.
bool views_close(const char *id);

// A pessoa marcou ou desmarcou o item `i`, ou foi ao passo `step`: fica a contar até o servidor confirmar.
void views_toggle(view_t *v, int i);
void views_go(view_t *v, int step);
// O que falta contar ao servidor de `v`.
bool views_owed(const view_t *v);
// Manda o `view.done` de `v` (se há o que contar). `now`: para reconhecer a resposta. false: ficou para depois.
bool views_report(view_t *v, int64_t now);
// Manda o de todas (ao conectar). Devolve quantas ficaram para depois.
int views_report_all(int64_t now);
// Guarda `v` na flash depois de mudar.
void views_save(const view_t *v);

// Quantos itens marcados.
int views_checked(const view_t *v);
