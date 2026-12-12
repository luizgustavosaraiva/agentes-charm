// O cancelamento de eco da ligação: tira do microfone o som que o próprio alto-falante pôs nele, usando a referência
// que o codec captura junto (audio_read_ref). Só para "Interromper falando" (Ajustes): sem ele, a ligação fecha o
// microfone enquanto o agente fala. Na placa é o AEC do esp-sr, sozinho (sem o AFE inteiro); no simulador, onde o
// alto-falante não volta ao microfone, só copia.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct echo echo_t;

// Cria o cancelamento de eco. NULL quando não dá (sem referência na placa, sem RAM interna contígua), com o motivo e
// como resolver em `why`, nas palavras da tela.
echo_t *echo_new(char *why, size_t why_size);
// Quantas amostras cada bloco tem (o esp-sr trabalha em blocos fixos).
int echo_block(const echo_t *e);
// Um bloco: `mic` e `ref` entram, `out` sai sem o eco. Os três com echo_block() amostras.
void echo_run(echo_t *e, const int16_t *mic, const int16_t *ref, int16_t *out);
void echo_free(echo_t *e);
