// O que app.c divide com as telas que moram fora dele (o Mural, mural.c; os avisos e o foco, avisos.c): a tela, a
// espera por botão e toque com os relógios tocando, a legenda passageira, o som curto, a hora certa e a entrega de um
// evento do servidor ao Charm. Cada um é o mesmo de app.c, sem cópia: quem desenha fora dele segue as mesmas regras
// (acender, voltar, apagar parado).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"
#include "buttons.h"
#include "link.h"
#include "sound.h"
#include "sounds.h"
#include "touch.h"
#include "ui_apps.h"

extern uint16_t *fb;           // o quadro que as telas desenham (o que vai ao painel)
extern bool has_touch;         // a placa tem tela de toque
extern int64_t last_activity;  // o último botão ou toque (ms): a tela apaga parada desde então
// O agente de antes de conhecer os agentes (ou de um que saiu da lista): o braço direito com a cara padrão.
extern const agent_t PLACEHOLDER;

// O relógio monotônico, em ms.
int64_t now_ms(void);
// A hora certa agora (segundos desde 1970), ou 0 sem ela.
int64_t wall_now(void);
// Espera até `ms` por um botão (`e`) ou um gesto na tela (`g`); false se nada veio, ou se o alarme, um timer ou um
// lembrete tocou no meio (a tela de quem chamou precisa ser desenhada de novo).
bool input_wait(button_event_t *e, touch_gesture_t *g, int ms);
// Voltar de um app: PWR, ou deslizar para baixo ou para a direita.
bool app_back(const button_event_t *e, touch_gesture_t g);
// O botão de tela tocado (TOUCH_TAP), ou -1.
int tapped(touch_gesture_t g, const app_buttons_t *bs);
// Parado há mais que o tempo de tela dos Ajustes: o app fecha e a tela apaga.
bool screen_idle(void);
void set_screen(bool on);
// Envia ao painel só o que mudou desde o último quadro (a tela já à vista).
void flush_changed(int y0, int y1);
// A legenda passageira da tela principal, por `ms`.
void show_note(const char *text, bool warn, int ms);
// Um som do app, no volume dos Ajustes (nunca por cima do Encontrar dispositivo).
void cue(sound_id_t id);
// A tela de agora de novo: a resposta aberta, ou a principal.
void redraw(void);
// Um evento do servidor, como o laço principal o trata.
void handle_link(link_event_t *e);
// Uma tela por cima da principal (o Mural) fechou: o que chegou enquanto ela estava aberta abre agora, como abriria
// sem ela (a resposta da fila; senão o pedido que chegou); sem nada, a tela de agora de novo.
void app_overlay_closed(void);
// Abre na tela o pedido mais antigo que espera a pessoa (ao sair do foco). true se há um aberto agora.
bool decisions_show_waiting(void);
