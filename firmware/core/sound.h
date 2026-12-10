// O som do Charm sobre o codec da porta (audio.h): tocar em segundo plano, a fala que chega aos pedaços e a voz
// gravada levada a um nível confortável. O mesmo código no aparelho e no simulador.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "audio.h"

// Leva a fala a um nível confortável (ganho até 12x, com limitador suave).
void audio_normalize(int16_t *pcm, size_t frames);

// Toca em segundo plano e libera `pcm` (os_big_free) ao terminar. Substitui o que estiver tocando.
void audio_play(int16_t *pcm, size_t frames);
void audio_stop(void);
bool audio_playing(void);
float audio_play_progress(void);  // 0..1
int64_t audio_first_sound_us(void);  // quando (os_us) a última fala começou a sair no alto-falante; 0: nenhuma

// Uma fala que chega aos pedaços: a conexão escreve (audio_stream_write) e termina (audio_stream_end); o tocador lê
// enquanto chega (audio_play_stream). Nasce com duas referências: a de quem escreve e a de quem toca.
typedef struct audio_stream audio_stream_t;
audio_stream_t *audio_stream_new(size_t est_frames);
void audio_stream_write(audio_stream_t *st, const uint8_t *bytes, size_t n);
void audio_stream_end(audio_stream_t *st);      // quem escreve terminou (solta a sua referência)
void audio_stream_release(audio_stream_t *st);  // quem ia tocar desistiu
void audio_play_stream(audio_stream_t *st);     // o tocador fica com a referência de quem toca
