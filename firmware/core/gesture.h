// Gestos do Charm pelo acelerômetro, sem rede neural: amostras em g, na ordem da tela (x para a direita, y para cima,
// z saindo da tela para quem olha), a um ritmo fixo. Só números e contas, para testar no computador (sim/gesture-test.c)
// e servir a qualquer placa que tenha o sensor (imu.h).
//
//   - Chacoalhar: picos fortes (a força passa de 1 g por bem mais que o peso) várias vezes em pouco tempo.
//   - Pegar: o Charm estava parado e se move de verdade: a direção do peso muda ou a força varia em algumas amostras
//     dentro de um instante. Uma batida na mesa é uma amostra só e não conta (a confirmação).
//   - Virar para baixo: a tela voltada para a mesa, parada, por um tempo. Avisa uma vez, até a tela voltar para cima.
#pragma once
#include <stdbool.h>

#define GESTURE_HZ 25  // o ritmo das amostras que gesture_step espera

typedef enum {
  GESTURE_NONE,
  GESTURE_SHAKE,      // chacoalhou forte
  GESTURE_PICKUP,     // estava parado e foi pego (ou movido de verdade)
  GESTURE_FACE_DOWN,  // ficou com a tela para baixo, parado
  GESTURE_FACE_UP,    // saiu de baixo (a tela voltou a aparecer)
} gesture_t;

typedef struct {
  float last[3];   // a amostra anterior
  bool primed;     // já há uma amostra anterior
  int still;       // amostras seguidas paradas
  int moving;      // amostras em movimento na janela do pegar, depois de parado
  int move_window; // amostras que restam na janela do pegar (abre no primeiro movimento)
  int peaks;       // picos fortes na janela do chacoalhar
  int window;      // amostras que restam na janela do chacoalhar
  int quiet;       // amostras de pausa depois de um gesto (nenhum outro antes disso)
  int down;        // amostras seguidas com a tela para baixo
  bool face_down;  // avisou que está para baixo (e não avisou que voltou)
} gesture_state_t;

void gesture_reset(gesture_state_t *g);
// Uma amostra (em g, na ordem da tela). Devolve o gesto que terminou nesta amostra, ou GESTURE_NONE.
gesture_t gesture_step(gesture_state_t *g, const float a[3]);
const char *gesture_name(gesture_t g);
