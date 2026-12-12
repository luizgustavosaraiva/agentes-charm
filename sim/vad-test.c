#include <assert.h>
#include <stdio.h>

#include "vad.h"

// Uma sequência até a borda esperada: se o evento chegar um quadro antes ou depois, o teste falha.
static void feed(vad_t *v, int amplitude, int frames, vad_event_t expected) {
  int16_t pcm[VAD_FRAME];
  for (int i = 0; i < VAD_FRAME; i++) pcm[i] = i % 2 ? amplitude : -amplitude;
  for (int i = 1; i <= frames; i++)
    assert(vad_step(v, pcm) == (i == frames ? expected : VAD_NONE));
}

int main(void) {
  vad_t v;
  vad_reset(&v);
  feed(&v, 30, 10, VAD_NONE);
  feed(&v, 1500, 3, VAD_START);
  feed(&v, 30, VAD_END_MS / 20, VAD_NOISE);
  feed(&v, 1500, 3, VAD_START);
  feed(&v, 1500, 9, VAD_NONE);
  feed(&v, 30, VAD_END_MS / 20 - 1, VAD_NONE);
  feed(&v, 1500, 2, VAD_NONE);
  feed(&v, 30, VAD_END_MS / 20, VAD_END);
  v.strict = true;
  feed(&v, 120, 10, VAD_NONE);
  feed(&v, 1500, 5, VAD_START);
  feed(&v, 1500, VAD_MAX_MS / 20 - 5, VAD_LONG);
  assert(!v.speech);
  puts("VAD: ruído, pausa curta, fim, interrupção e limite ok");
}
