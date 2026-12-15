#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "gesture.h"

#define MOVE_GAP 8  // amostras entre batidas: mais que a janela do pegar

// `n` amostras iguais; só a última pode trazer o gesto esperado (um quadro antes ou depois falha o teste).
static void hold(gesture_state_t *g, float x, float y, float z, int n, gesture_t expected) {
  float a[3] = {x, y, z};
  for (int i = 1; i <= n; i++) assert(gesture_step(g, a) == (i == n ? expected : GESTURE_NONE));
}

// Uma amostra só, e o gesto que ela traz.
static gesture_t one(gesture_state_t *g, float x, float y, float z) {
  float a[3] = {x, y, z};
  return gesture_step(g, a);
}

int main(void) {
  gesture_state_t g;

  // Na mesa, tela para cima: nada. Uma batida na mesa (uma amostra fora) não é "pegar".
  gesture_reset(&g);
  hold(&g, 0, 0, 1, GESTURE_HZ * 2, GESTURE_NONE);
  assert(one(&g, 0, 0, 1.4f) == GESTURE_NONE);
  hold(&g, 0, 0, 1, GESTURE_HZ * 2, GESTURE_NONE);

  // Pegar: inclina de verdade por três amostras seguidas; o terceiro movimento confirma.
  assert(one(&g, 0, 0.3f, 0.95f) == GESTURE_NONE);
  assert(one(&g, 0, 0.6f, 0.8f) == GESTURE_NONE);
  assert(one(&g, 0, 0.9f, 0.45f) == GESTURE_PICKUP);
  // Na mão, mexendo: nenhum outro "pegar" logo em seguida.
  for (int i = 0; i < GESTURE_HZ; i++) assert(one(&g, 0.2f * (i % 2), 0.9f, 0.45f) != GESTURE_PICKUP);

  // Um gesto que hesita (cada posição em duas amostras) também é "pegar".
  gesture_reset(&g);
  hold(&g, 0, 0, 1, GESTURE_HZ * 2, GESTURE_NONE);
  float slow[][3] = {{0, 0.3f, 0.95f}, {0, 0.3f, 0.95f}, {0, 0.6f, 0.8f}, {0, 0.6f, 0.8f}};
  for (int i = 0; i < 4; i++) assert(one(&g, slow[i][0], slow[i][1], slow[i][2]) == GESTURE_NONE);
  assert(one(&g, 0, 0.9f, 0.45f) == GESTURE_PICKUP);
  // Batidas separadas (cada uma uma amostra fora, longe uma da outra) não somam.
  gesture_reset(&g);
  hold(&g, 0, 0, 1, GESTURE_HZ * 2, GESTURE_NONE);
  for (int k = 0; k < 3; k++) {
    assert(one(&g, 0, 0, 1.4f) == GESTURE_NONE);
    hold(&g, 0, 0, 1, MOVE_GAP, GESTURE_NONE);
  }

  // Chacoalhar forte: quatro picos em menos de 1 s.
  gesture_reset(&g);
  hold(&g, 0, 0, 1, GESTURE_HZ, GESTURE_NONE);
  gesture_t seen = GESTURE_NONE;
  for (int i = 0; i < 8 && seen == GESTURE_NONE; i++) seen = one(&g, i % 2 ? 2.6f : -1.8f, 0.4f, 1);
  assert(seen == GESTURE_SHAKE);
  // Logo depois, o mesmo chacoalhar não avisa de novo, nem vira um "pegar".
  for (int i = 0; i < GESTURE_HZ; i++) assert(one(&g, i % 2 ? 2.6f : -1.8f, 0.4f, 1) == GESTURE_NONE);

  // Dois picos fortes (um tranco) não são um chacoalhar.
  gesture_reset(&g);
  hold(&g, 0, 0, 1, GESTURE_HZ, GESTURE_NONE);
  assert(one(&g, 2.6f, 0, 1) != GESTURE_SHAKE);
  assert(one(&g, -1.8f, 0, 1) != GESTURE_SHAKE);
  hold(&g, 0, 0, 1, GESTURE_HZ * 2, GESTURE_NONE);

  // Tela para baixo, parado, por 1 s: avisa uma vez. Volta para cima: avisa que voltou.
  gesture_reset(&g);
  hold(&g, 0, 0, 1, GESTURE_HZ * 2, GESTURE_NONE);
  float turn[][3] = {{0, 0.7f, 0.7f}, {0, 1, 0}, {0, 0.7f, -0.7f}};
  for (int i = 0; i < 3; i++) (void)one(&g, turn[i][0], turn[i][1], turn[i][2]);
  hold(&g, 0, 0, -1, GESTURE_HZ, GESTURE_FACE_DOWN);
  hold(&g, 0, 0, -1, GESTURE_HZ * 3, GESTURE_NONE);
  assert(one(&g, 0, 0.7f, 0.7f) == GESTURE_FACE_UP);

  // De lado (em pé), ou para baixo sacudindo na mão: não é "para baixo".
  gesture_reset(&g);
  hold(&g, 0, -1, 0, GESTURE_HZ * 3, GESTURE_NONE);
  gesture_reset(&g);
  for (int i = 0; i < GESTURE_HZ * 2; i++) assert(one(&g, 0, 0, i % 2 ? -1.5f : -0.5f) != GESTURE_FACE_DOWN);

  puts("Gestos: pegar, batida, chacoalhar, tranco, tela para baixo e de volta ok");
}
