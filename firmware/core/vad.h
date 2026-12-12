// Onde a fala começa e termina, pela energia (sem rede neural): quadros de 20 ms comparados com o ruído de fundo, que
// é medido o tempo todo e se adapta ao lugar (desce rápido quando fica quieto, sobe devagar quando há barulho
// constante). Começa com uns quadros seguidos bem acima do ruído; termina com ~700 ms abaixo dele; uma fala curta
// demais é ruído (uma porta, um toque na mesa), e uma longa demais termina no teto.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "audio.h"

#define VAD_FRAME (AUDIO_RATE / 50)  // 20 ms
#define VAD_END_MS 700               // silêncio que termina a fala
#define VAD_MAX_MS 30000             // o teto de uma fala

typedef enum {
  VAD_NONE,
  VAD_START,  // a fala começou (neste quadro; os anteriores, guardados por quem chama, são o começo dela)
  VAD_END,    // terminou: VAD_END_MS de silêncio
  VAD_LONG,   // chegou ao teto (VAD_MAX_MS) ainda falando: termina aqui
  VAD_NOISE,  // o que começou era curto demais para ser fala: descarte
} vad_event_t;

typedef struct {
  float floor_db;   // o ruído de fundo, em dBFS
  float level_db;   // o último quadro, em dBFS
  int warm;         // quadros de aprendizado que faltam (o ruído antes de julgar)
  int above;        // quadros seguidos acima do limiar de começo
  int quiet;        // quadros seguidos abaixo do limiar de fim, dentro da fala
  bool speech;      // no meio de uma fala
  int frames;       // quadros desde o começo da fala
  int voiced;       // quadros com voz na fala
  bool strict;      // o agente está falando (só com o cancelamento de eco): pede mais para começar, porque o resto
                    // do eco não pode virar uma fala
} vad_t;

// Do zero: o ruído é aprendido de novo nos primeiros 200 ms.
void vad_reset(vad_t *v);
// Esquece a fala em curso e volta a esperar uma, guardando o ruído aprendido (entre os turnos da ligação).
void vad_rearm(vad_t *v);
// Um quadro de VAD_FRAME amostras.
vad_event_t vad_step(vad_t *v, const int16_t *pcm);
// O nível de `n` amostras em dBFS (-96 no silêncio digital).
float vad_dbfs(const int16_t *pcm, int n);
