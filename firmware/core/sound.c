#include "sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "os.h"

#define CHUNK_FRAMES (AUDIO_RATE / 50)  // 20 ms por vez ao codec

void audio_normalize(int16_t *pcm, size_t frames) {
  double sum = 0;
  for (size_t i = 0; i < frames; i++) sum += (double)pcm[i] * pcm[i];
  float rms = frames ? sqrtf((float)(sum / frames)) : 0;
  if (rms < 30) return;  // silêncio: não amplifica o chiado
  float gain = 4000.0f / rms;
  if (gain > 12) gain = 12;
  if (gain < 1) return;
  for (size_t i = 0; i < frames; i++) {
    // Limitador suave: picos acima de ~24000 são comprimidos em vez de estourar.
    float v = pcm[i] * gain / 32767.0f;
    float a = fabsf(v);
    if (a > 0.73f) v = copysignf(0.73f + (1 - 0.73f) * tanhf((a - 0.73f) / (1 - 0.73f)), v);
    pcm[i] = (int16_t)(v * 32767.0f);
  }
}

// Uma fala que chega aos pedaços (a resposta do servidor em fluxo): quem escreve é a conexão, quem lê é o tocador.
// Cresce sob a trava; cada lado solta a sua referência e o último libera.
struct audio_stream {
  os_lock_t lock;
  int16_t *pcm;
  size_t cap, frames;  // em amostras
  uint8_t odd;         // um byte que sobrou de um pedaço (a amostra continua no próximo)
  bool has_odd;
  volatile bool done;
  size_t est_frames;
  int refs;
};

#define STREAM_MAX_FRAMES (AUDIO_RATE * 150)  // 2,5 min de fala

audio_stream_t *audio_stream_new(size_t est_frames) {
  audio_stream_t *st = calloc(1, sizeof *st);
  if (!st) return NULL;
  st->lock = os_mutex_new();
  st->cap = AUDIO_RATE * 10;
  st->pcm = os_big_alloc(st->cap * sizeof(int16_t));
  if (!st->lock || !st->pcm) {
    os_lock_free(st->lock);
    os_big_free(st->pcm);
    free(st);
    return NULL;
  }
  st->est_frames = est_frames;
  st->refs = 2;
  return st;
}

void audio_stream_write(audio_stream_t *st, const uint8_t *bytes, size_t n) {
  if (!st || st->done) return;
  os_take(st->lock, OS_FOREVER);
  while (n > 0) {
    if (st->frames >= st->cap) {
      size_t cap = st->cap * 2 > STREAM_MAX_FRAMES ? STREAM_MAX_FRAMES : st->cap * 2;
      int16_t *grown = cap > st->cap ? os_big_alloc(cap * sizeof(int16_t)) : NULL;
      if (!grown) break;  // cheio: o resto da fala fica de fora (o texto está na tela)
      memcpy(grown, st->pcm, st->frames * sizeof(int16_t));
      os_big_free(st->pcm);
      st->pcm = grown, st->cap = cap;
    }
    if (st->has_odd) {
      st->pcm[st->frames++] = (int16_t)(st->odd | (bytes[0] << 8));
      st->has_odd = false;
      bytes++, n--;
      continue;
    }
    if (n == 1) {
      st->odd = bytes[0], st->has_odd = true;
      break;
    }
    size_t k = n / 2;
    if (k > st->cap - st->frames) k = st->cap - st->frames;
    memcpy(st->pcm + st->frames, bytes, k * 2);
    st->frames += k;
    bytes += k * 2, n -= k * 2;
  }
  os_give(st->lock);
}

static void stream_free(audio_stream_t *st) {
  os_lock_free(st->lock);
  os_big_free(st->pcm);
  free(st);
}

void audio_stream_release(audio_stream_t *st) {
  if (st && __atomic_sub_fetch(&st->refs, 1, __ATOMIC_ACQ_REL) == 0) stream_free(st);
}

void audio_stream_end(audio_stream_t *st) {
  if (!st) return;
  st->done = true;
  audio_stream_release(st);
}

// Tocador em segundo plano: a tela segue viva (páginas, botões) enquanto a resposta toca.
static os_lock_t wake;  // sinal: há o que tocar
static audio_stream_t *volatile play_stream;
static int16_t *volatile play_pcm;
static volatile size_t play_frames, play_at;
static volatile bool play_stop;
static volatile int64_t first_sound_us;  // quando a última fala começou a sair no alto-falante

int64_t audio_first_sound_us(void) { return first_sound_us; }

static void play_streamed(int16_t *buf) {
  audio_stream_t *st = play_stream;
  // Meio segundo guardado antes de começar (ou a fala inteira, se for curta): sem engasgo no início.
  while (!play_stop && !st->done && st->frames < AUDIO_RATE / 2) os_delay_ms(20);
  while (!play_stop) {
    os_take(st->lock, OS_FOREVER);
    size_t avail = st->frames;
    size_t n = avail > play_at ? avail - play_at : 0;
    if (n > CHUNK_FRAMES) n = CHUNK_FRAMES;
    memcpy(buf, st->pcm + play_at, n * sizeof(int16_t));
    os_give(st->lock);
    if (n == 0) {
      if (st->done) break;
      os_delay_ms(20);  // o servidor ainda está fazendo a fala
      audio_touch();
      continue;
    }
    if (play_at == 0) first_sound_us = os_us();
    audio_write(buf, n);
    play_at += n;
  }
  play_stream = NULL;
  audio_stream_release(st);
}

static void player_task(void *arg) {
  BIG_STATIC static int16_t buf[CHUNK_FRAMES];
  for (;;) {
    os_take(wake, OS_FOREVER);
    if (play_stream) {
      play_streamed(buf);
      play_at = 0;
      continue;
    }
    while (play_pcm && play_at < play_frames && !play_stop) {
      size_t n = play_frames - play_at < CHUNK_FRAMES ? play_frames - play_at : CHUNK_FRAMES;
      if (play_at == 0) first_sound_us = os_us();
      audio_write(play_pcm + play_at, n);
      play_at += n;
    }
    os_big_free(play_pcm);
    play_pcm = NULL;
    play_frames = play_at = 0;
  }
}

static void start_player(void) {
  if (wake) return;
  wake = os_signal_new();
  os_task_start(player_task, "tocador", 4096, 6, NULL, OS_TASK_CORE1);
}

void audio_play(int16_t *pcm, size_t frames) {
  audio_stop();
  start_player();
  audio_touch();
  play_stop = false;
  play_at = 0;
  play_frames = frames;
  play_pcm = pcm;
  os_give(wake);
}

void audio_play_stream(audio_stream_t *st) {
  audio_stop();
  if (!st) return;
  start_player();
  audio_touch();
  play_stop = false;
  play_at = 0;
  play_stream = st;
  os_give(wake);
}

void audio_stop(void) {
  if (!play_pcm && !play_stream) return;
  play_stop = true;
  while (play_pcm || play_stream) os_delay_ms(5);
}

bool audio_playing(void) { return play_pcm != NULL || play_stream != NULL; }

float audio_play_progress(void) {
  audio_stream_t *st = play_stream;
  if (st) {  // enquanto chega, o tamanho estimado pelo servidor; depois, o real
    size_t total = st->done || st->frames > st->est_frames ? st->frames : st->est_frames;
    return total ? (float)play_at / total : 0.0f;
  }
  return play_frames ? (float)play_at / play_frames : 1.0f;
}
