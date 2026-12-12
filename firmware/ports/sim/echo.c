// echo.h no simulador: o alto-falante não volta ao microfone (cada um é um arquivo), então não há eco a tirar: o bloco
// sai igual. O hospedeiro pode fingir que não deu para criar (agsim_echo_fail), para os testes verem a tela do motivo.
#include "echo.h"

#include <stdlib.h>
#include <string.h>

#include "agsim.h"

#define BLOCK 512  // o mesmo bloco do esp-sr (32 ms a 16 kHz)

struct echo {
  int block;
};

static volatile int fail;

void agsim_echo_fail(int on) { fail = on; }

echo_t *echo_new(char *why, size_t why_size) {
  if (fail) {
    strncpy(why, "Sem memória interna para o eco · use os botões para interromper", why_size - 1);
    why[why_size - 1] = 0;
    return NULL;
  }
  echo_t *e = calloc(1, sizeof *e);
  if (e) e->block = BLOCK;
  return e;
}

int echo_block(const echo_t *e) { return e->block; }

void echo_run(echo_t *e, const int16_t *mic, const int16_t *ref, int16_t *out) {
  (void)ref;
  memmove(out, mic, (size_t)e->block * sizeof *out);
}

void echo_free(echo_t *e) { free(e); }
