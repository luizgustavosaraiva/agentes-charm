#pragma once
#include <stddef.h>
#include <stdint.h>

// Áudio em 16 kHz, 16 bits. Os microfones chegam em estéreo (MIC1, MIC2) e a
// saída é mono; o formato que vai e vem do servidor é mono 16 kHz.
#define AUDIO_RATE 16000

void audio_init(void);
// Lê `frames` amostras mono do microfone (MIC1). Bloqueia até ter os dados.
void audio_read(int16_t *mono, size_t frames);
// Toca `frames` amostras mono no alto-falante.
void audio_write(const int16_t *mono, size_t frames);
// 0..100, curva perceptual; 0 = mudo.
void audio_volume(int percent);
// Leva a fala a um nível confortável (ganho até 12x, com limitador suave).
void audio_normalize(int16_t *pcm, size_t frames);
void audio_speaker(int on);

// O barramento I2C dos codecs, que outros chips da placa também usam (o toque).
#include "driver/i2c_master.h"
i2c_master_bus_handle_t audio_i2c_bus(void);

#include <stdbool.h>
// Toca em segundo plano e libera `pcm` (heap_caps_free) ao terminar. Substitui o que estiver tocando.
void audio_play(int16_t *pcm, size_t frames);
void audio_stop(void);
bool audio_playing(void);
float audio_play_progress(void);  // 0..1
// Desliga codecs, amplificador e I2S depois de 3 s sem som (chame no laço principal). Religam sozinhos ao usar.
void audio_idle_tick(void);
bool audio_powered(void);

// Uma fala que chega aos pedaços: a conexão escreve (audio_stream_write) e termina (audio_stream_end); o tocador lê
// enquanto chega (audio_play_stream). Nasce com duas referências: a de quem escreve e a de quem toca.
typedef struct audio_stream audio_stream_t;
audio_stream_t *audio_stream_new(size_t est_frames);
void audio_stream_write(audio_stream_t *st, const uint8_t *bytes, size_t n);
void audio_stream_end(audio_stream_t *st);      // quem escreve terminou (solta a sua referência)
void audio_stream_release(audio_stream_t *st);  // quem ia tocar desistiu
void audio_play_stream(audio_stream_t *st);     // o tocador fica com a referência de quem toca
