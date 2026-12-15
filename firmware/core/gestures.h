// Os gestos do Charm ao vivo: uma tarefa pequena lê o acelerômetro (imu.h) a GESTURE_HZ só quando alguém precisa, e
// entrega o que o detector (gesture.h) viu numa fila. Sem o sensor, nada disso existe e nada muda.
#pragma once
#include <stdbool.h>

#include "gesture.h"

typedef enum {
  GESTURES_OFF,   // ninguém precisa: o sensor dorme
  GESTURES_LIFT,  // a tela apagada, com "Acender ao pegar": só o pegar e o chacoalhar acendem
  GESTURES_ALL,   // a tela acesa, ou tocando: todos
} gestures_need_t;

// Depois do áudio (o sensor divide o barramento com os codecs). false: a placa não tem o sensor.
bool gestures_start(void);
bool gestures_present(void);
// O que o app precisa agora; muda o ritmo da tarefa (e desliga o sensor em GESTURES_OFF).
void gestures_need(gestures_need_t need);
// O próximo gesto da fila, sem esperar. false se não há.
bool gestures_poll(gesture_t *out);
