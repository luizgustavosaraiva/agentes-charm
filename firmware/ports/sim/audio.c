// audio.h no simulador: o microfone lê o que o hospedeiro pôs na fila (um WAV, ou silêncio), o alto-falante manda o
// som para o hospedeiro. Os dois andam no tempo real, como o codec.
#include "audio.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "agsim.h"
#include "os.h"
#include "sim.h"

#define MIC_MAX (AUDIO_RATE * 120)  // 2 min na fila

static pthread_mutex_t mic_lock = PTHREAD_MUTEX_INITIALIZER;
static int16_t *mic;
static size_t mic_len, mic_at;
static int volume = 80;
static bool powered;
static int64_t last_use_us;

void audio_init(void) {}

void agsim_mic(const int16_t *pcm, int frames) {
  pthread_mutex_lock(&mic_lock);
  if (!mic) mic = malloc(MIC_MAX * sizeof(int16_t));
  if (mic_at == mic_len) mic_at = mic_len = 0;
  size_t room = MIC_MAX - mic_len;
  size_t n = (size_t)frames < room ? (size_t)frames : room;
  memcpy(mic + mic_len, pcm, n * sizeof(int16_t));
  mic_len += n;
  pthread_mutex_unlock(&mic_lock);
}

static void use(void) {
  powered = true;
  last_use_us = os_us();
}

void audio_read(int16_t *mono, size_t frames) {
  use();
  os_delay_ms((int)(frames * 1000 / AUDIO_RATE));
  pthread_mutex_lock(&mic_lock);
  size_t have = mic_len - mic_at;
  size_t n = have < frames ? have : frames;
  if (n) memcpy(mono, mic + mic_at, n * sizeof(int16_t));
  mic_at += n;
  pthread_mutex_unlock(&mic_lock);
  if (n < frames) memset(mono + n, 0, (frames - n) * sizeof(int16_t));
}

void audio_write(const int16_t *mono, size_t frames) {
  use();
  sim_out(OUT_SPEAKER, 0, volume, mono, frames * sizeof(int16_t));
  os_delay_ms((int)(frames * 1000 / AUDIO_RATE));
}

void audio_volume(int percent) { volume = percent; }
void audio_speaker(int on) { (void)on; }
void audio_touch(void) { last_use_us = os_us(); }
void audio_idle_tick(void) {
  if (powered && os_us() - last_use_us >= 3000000) powered = false;
}
bool audio_powered(void) { return powered; }
