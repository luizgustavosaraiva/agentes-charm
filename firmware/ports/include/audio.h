// O codec de áudio da placa: o microfone, o alto-falante, o volume e a energia. Em 16 kHz, 16 bits, mono (a porta
// converte do e para o que o codec usa). O tocador, a fala em fluxo e a normalização são do núcleo (core/sound.c).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_RATE 16000

void audio_init(void);
// Lê `frames` amostras do microfone. Bloqueia até ter os dados.
void audio_read(int16_t *mono, size_t frames);
// O mesmo, com a referência do cancelamento de eco: o que está saindo no alto-falante, capturado pelo codec no mesmo
// instante e pelo mesmo relógio do microfone (sem atraso de software a acertar). `ref` recebe zeros onde a placa não
// tem referência (audio_has_ref). Ler e tocar ao mesmo tempo, de tarefas diferentes, é permitido.
void audio_read_ref(int16_t *mono, int16_t *ref, size_t frames);
bool audio_has_ref(void);
// Toca `frames` amostras no alto-falante. Bloqueia até entregar ao codec.
void audio_write(const int16_t *mono, size_t frames);
// 0..100, curva perceptual; 0 = mudo.
void audio_volume(int percent);
void audio_speaker(int on);
// Há som a caminho (uma fala em fluxo esperando o servidor): não desliga o codec ainda.
void audio_touch(void);
// Desliga codecs, amplificador e I2S depois de 3 s sem som (chame no laço principal). Religam sozinhos ao usar.
void audio_idle_tick(void);
bool audio_powered(void);
// Na ligação: o amplificador descansa enquanto só se ouve, e o microfone (onde é um chip à parte) enquanto o agente
// fala sem ninguém ouvir por cima. Voltam sozinhos no próximo audio_write e audio_read.
void audio_amp_rest(void);
void audio_mic_rest(void);
