// As telas da ligação, inspiradas no Grok Bot do relógio, em 2D e pixel art: "Chamando…" (o agente com anéis finos
// pulsando em volta e o botão vermelho), a ligação (o agente pequeno no canto com o nome na cor dele, a legenda do
// que ele fala rolando no meio, a fala da pessoa num balão à direita e os três botões redondos embaixo: mudo,
// desligar e "…"), as opções do "…" e a de encerrada. O fundo é um degradê vertical suave na cor do agente, uma cor
// por linha. A organização sai da forma da tela, como as outras (veja "A ligação" em DECISOES.md). Os botões têm um
// alvo de pelo menos 7 mm: na deitada, os três ficam lado a lado na metade de baixo; o "…" usa um 2×2.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"
#include "screen.h"

typedef enum {
  CALL_UI_CALLING,   // chamando: o servidor ainda não atendeu
  CALL_UI_LISTEN,    // o microfone aberto, esperando a pessoa
  CALL_UI_HEARING,   // a pessoa está falando (a fala já vai ao servidor)
  CALL_UI_THINKING,  // enviada: o agente pensa
  CALL_UI_SPEAKING,  // o agente fala (a legenda acompanha)
  CALL_UI_ENDED,     // encerrada (o motivo embaixo)
} call_ui_state_t;

typedef struct {
  const agent_t *agent;
  call_ui_state_t state;
  bool muted;
  bool mic_open;       // o ícone pequeno de microfone ao lado da hora
  const char *clock;   // "15:54", ou vazio
  const char *line;    // o estado sob o nome ("Ouvindo", "Pensando…", o aviso de desligar)
  bool line_warn;
  const char *heard;   // o que a pessoa disse por último (o balão); vazio: nenhum ainda
  const char *said;    // o texto do agente
  int said_bytes;      // quanto dele já foi dito: a legenda mostra até aqui
  const char *hint;    // com nada dito ainda, o que fazer (no meio da tela)
  const char *ended;   // encerrada: o motivo e como resolver
  bool ended_warn;
  const char *length;  // encerrada: quanto durou ("2:31")
  float t;             // segundos, para os anéis
} ui_call_t;

// A tela inteira.
void ui_draw_call(uint16_t *fb, const ui_call_t *c, const agent_pose_t *pose);
// Só o que anda: chamando, os anéis e o agente (cada anel é apagado e desenhado de novo, só o contorno); na ligação, o
// agente pequeno do canto. As linhas que mudaram em *y0..*y1 (pixels).
void ui_draw_call_motion(uint16_t *fb, const ui_call_t *c, const agent_pose_t *pose, int *y0, int *y1);
// Só a legenda e o balão (a fala andou): as linhas em *y0..*y1 (pixels).
void ui_draw_call_text(uint16_t *fb, const ui_call_t *c, int *y0, int *y1);
// Só o cabeçalho (o estado, a hora, o microfone): as linhas em *y0..*y1 (pixels).
void ui_draw_call_header(uint16_t *fb, const ui_call_t *c, int *y0, int *y1);

// O que um toque na ligação acertou (os alvos de toque da tela desenhada por último).
typedef enum { CALL_HIT_NONE = -1, CALL_HIT_MUTE = 1, CALL_HIT_HANGUP, CALL_HIT_MORE } ui_call_hit_t;
ui_call_hit_t ui_call_hit(int x, int y);

// As opções do "…": o volume (- e +, com o nível), "Segurar para falar" (desliga e volta à tela principal, onde se
// fala segurando o BOOT ou o dedo) e "Voltar à ligação".
void ui_draw_call_more(uint16_t *fb, const ui_call_t *c, int volume, const char *hint);
typedef enum { MORE_HIT_NONE = -1, MORE_HIT_DOWN = 1, MORE_HIT_UP, MORE_HIT_PTT, MORE_HIT_BACK } ui_more_hit_t;
ui_more_hit_t ui_call_more_hit(int x, int y);

// O botão redondo "Ligar" da tela principal, com o telefone (o desenho é de ui.c, que o põe onde a forma deixa).
void ui_draw_phone_button(uint16_t *fb, int cx, int cy, int d);

// A área de toque de um botão desenhado em (cx, cy) com `d` unidades: um quadrado de pelo menos 7 mm, centrado no
// desenho e inteiro no quadro. Só a conta: quem pergunta "o toque caiu nele?" usa a mesma área que a tela registrou.
rect_t ui_call_rect(int cx, int cy, int d);
// Registra essa área como alvo `id` da tela (ui_target). Usado pelos botões da ligação e pelo "Ligar".
void ui_call_target(int id, const char *label, int cx, int cy, int d);
