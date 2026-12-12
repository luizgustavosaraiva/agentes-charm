// O som do Charm sobre o codec da porta (audio.h): tocar em segundo plano, a fala que chega aos pedaços e a voz
// gravada levada a um nível confortável. O mesmo código no aparelho e no simulador.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "audio.h"
#include "sounds.h"

// Leva a fala a um nível confortável (ganho até 12x, com limitador suave).
void audio_normalize(int16_t *pcm, size_t frames);
// Multiplica por `gain` com o mesmo limitador suave (a fala da ligação, que sai aos pedaços e não dá para medir
// inteira antes).
void audio_gain(int16_t *pcm, size_t frames, float gain);

// Toca em segundo plano e libera `pcm` (os_big_free) ao terminar. Substitui o que estiver tocando.
void audio_play(int16_t *pcm, size_t frames);
void audio_stop(void);
bool audio_playing(void);  // qualquer som, ou uma fala à espera de um som
bool audio_speaking(void);  // uma fala (não um som do app)
float audio_play_progress(void);  // 0..1
int64_t audio_first_sound_us(void);  // quando (os_us) a última fala começou a sair no alto-falante; 0: nenhuma

// Um som do app (sounds.h), tocado da flash em segundo plano, no volume dos Ajustes. Não corta uma fala: com uma
// fala tocando (ou à espera) não toca, e devolve false. A fala que chega com um som tocando espera o fim dele.
bool audio_cue(sound_id_t id);
void audio_wait_cue(void);  // espera o som do app terminar (ex.: antes de abrir o microfone)

// Uma fala que chega aos pedaços: a conexão escreve (audio_stream_write) e termina (audio_stream_end); o tocador lê
// enquanto chega (audio_play_stream). Nasce com duas referências: a de quem escreve e a de quem toca.
typedef struct audio_stream audio_stream_t;
audio_stream_t *audio_stream_new(size_t est_frames);
void audio_stream_write(audio_stream_t *st, const uint8_t *bytes, size_t n);
void audio_stream_end(audio_stream_t *st);      // quem escreve terminou (solta a sua referência)
void audio_stream_release(audio_stream_t *st);  // quem ia tocar desistiu
void audio_play_stream(audio_stream_t *st);     // o tocador fica com a referência de quem toca
