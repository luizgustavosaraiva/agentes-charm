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
// A referência do eco: o que foi tocado, guardado numa volta de 1 s. O microfone lê dela o mesmo instante (o tempo
// real anda igual nos dois lados), como o codec da placa devolve a saída junto com a entrada.
#define REF_RING AUDIO_RATE
static int16_t ref_ring[REF_RING];
static size_t ref_written;
static int64_t ref_at_us;  // quando o último pedaço foi tocado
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

bool audio_has_ref(void) { return true; }

void audio_read_ref(int16_t *mono, int16_t *ref, size_t frames) {
  audio_read(mono, frames);
  if (!ref) return;
  pthread_mutex_lock(&mic_lock);
  // O que acabou de sair: os últimos `frames` tocados, se o alto-falante tocou agora há pouco (senão, silêncio).
  bool live = os_us() - ref_at_us < 60000 && frames <= REF_RING;
  size_t start = ref_written > frames ? ref_written - frames : 0;
  for (size_t i = 0; i < frames; i++) ref[i] = live && start + i < ref_written ? ref_ring[(start + i) % REF_RING] : 0;
  pthread_mutex_unlock(&mic_lock);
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
  pthread_mutex_lock(&mic_lock);
  for (size_t i = 0; i < frames; i++) ref_ring[ref_written++ % REF_RING] = mono[i];
  ref_at_us = os_us();
  pthread_mutex_unlock(&mic_lock);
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
void audio_amp_rest(void) {}
void audio_mic_rest(void) {}
