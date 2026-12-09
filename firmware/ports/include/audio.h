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
