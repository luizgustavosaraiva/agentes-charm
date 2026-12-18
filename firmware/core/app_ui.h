// Os ajudantes da tela que app.c usa em todas as suas telas e que as telas em arquivos próprios (avisos.c) também
// usam: esperar um botão ou um gesto, o som, acender a tela, a hora certa, o botão tocado. Os mesmos de app.c, sem
// cópia: o comportamento é o dele.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"
#include "buttons.h"
#include "sounds.h"
#include "touch.h"
#include "ui_apps.h"

// O quadro da tela (o que present() manda ao painel).
extern uint16_t *fb;
// Quando a pessoa usou o Charm pela última vez (ms do relógio interno): a tela apaga contando daí.
extern int64_t last_activity;
// O agente de antes de conhecer os agentes (ou de um que saiu da lista): o braço direito com a cara padrão.
extern const agent_t PLACEHOLDER;

// Espera um botão ou um gesto (até `ms`). false se nada aconteceu, ou se o alarme ou o temporizador tocou no meio.
bool input_wait(button_event_t *e, touch_gesture_t *g, int ms);
// Um som do app, no volume dos Ajustes (nunca por cima do Encontrar dispositivo).
void cue(sound_id_t id);
void set_screen(bool on);
// Sem uso pelo tempo dos Ajustes: a tela de app fecha.
bool screen_idle(void);
// A hora certa agora (segundos desde 1970), ou 0 sem ela.
int64_t wall_now(void);
// O botão de tela tocado (TOUCH_TAP), ou -1.
int tapped(touch_gesture_t g, const app_buttons_t *bs);
// Voltar de um app: PWR, ou deslizar para baixo ou para a direita.
bool app_back(const button_event_t *e, touch_gesture_t g);
// Abre na tela o pedido mais antigo que espera a pessoa (ao sair do foco). true se há um aberto agora.
bool decisions_show_waiting(void);
