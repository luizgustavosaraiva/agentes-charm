#include "call.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "echo.h"
#include "link.h"
#include "os.h"
#include "sound.h"
#include "vad.h"

static const char *TAG = "ligacao";

#define PREROLL_FRAMES 15  // 300 ms antes do começo da fala vão junto: o começo da primeira sílaba não se perde
#define REOPEN_SKIP 5      // ao abrir o microfone, os primeiros 100 ms saem (o que ficou no I2S e o fim do som)
// No primeiro segundo depois de abrir, o VAD pede a fala clara (o limiar de interromper): o codec que acabou de
// religar e o resto da voz do agente na sala ainda passam do limiar normal e abririam um turno sozinhos.
#define REOPEN_STRICT 50
#define ECHO_MAX_BLOCK 1024
#define ECHO_LOG_MS 3000   // de quanto em quanto tempo o eco vai ao registro (níveis, atraso, custo)
#define ENV_STEP 16        // o envelope para medir o atraso: um ponto por ms
#define ENV_POINTS 512     // ~0,5 s de envelope
#define DELAY_MAX_MS 48

static volatile bool running, quit;
static volatile call_mic_t mic_mode;
static volatile bool send_now;
static volatile float level;
static volatile bool turn_open;
static os_lock_t done;
static os_queue_t events;
static echo_t *echo;
static void (*volatile sink)(const int16_t *frame, int n);  // o gravador: cada quadro vai para ele, sem turnos

// O que a tarefa usa, na PSRAM (só a CPU lê e escreve).
BIG_STATIC static int16_t mic20[VAD_FRAME], ref20[VAD_FRAME];
BIG_STATIC static int16_t preroll[PREROLL_FRAMES][VAD_FRAME];
BIG_STATIC static int16_t echo_mic[ECHO_MAX_BLOCK + VAD_FRAME], echo_ref[ECHO_MAX_BLOCK + VAD_FRAME];
BIG_STATIC static int16_t echo_out[ECHO_MAX_BLOCK];
BIG_STATIC static int16_t clean[ECHO_MAX_BLOCK + VAD_FRAME];
static int echo_fill, clean_fill, preroll_n, preroll_at;
static vad_t vad;
// Quadros que ainda pedem a fala clara depois de abrir o microfone (`REOPEN_STRICT`).
static int strict_left;

// O ganho da fala ao vivo: o mesmo alvo da fala gravada (audio_normalize), acompanhando a voz quadro a quadro.
static float gain, voice_rms;

// As medidas do eco (só com ele): níveis somados enquanto a referência tem som, o tempo do AEC e os envelopes.
BIG_STATIC static struct {
  double mic, out, ref;  // potência somada (linear)
  int blocks;  // com o alto-falante tocando
  int all;     // todos os blocos da janela
  int64_t us;
  int64_t since;
  float env_mic[ENV_POINTS], env_ref[ENV_POINTS];
  int env_at, env_n;
} em;

static void post(call_ev_t ev) { os_queue_send(events, &ev, 0); }

static void agc_frame(int16_t *pcm, float floor_db) {
  float db = vad_dbfs(pcm, VAD_FRAME);
  if (db >= floor_db + 6) {  // só a voz conta para o nível
    float rms = 32768.0f * powf(10.0f, db / 20.0f);
    voice_rms = voice_rms > 0 ? 0.85f * voice_rms + 0.15f * rms : rms;
    float want = voice_rms > 30 ? 4000.0f / voice_rms : 1.0f;
    if (want > 12) want = 12;
    if (want < 1) want = 1;
    gain += 0.2f * (want - gain);
  }
  if (gain > 1.01f) audio_gain(pcm, VAD_FRAME, gain);
}

static void end_turn(bool send, call_ev_t ev) {
  bool ok = link_stream_end(send);
  turn_open = false;
  LOGI(TAG, "fala %s: ruído %.0f dBFS, ganho %.1f", ev == CALL_EV_NOISE ? "descartada (curta)" : "enviada",
       (double)vad.floor_db, (double)gain);
  post(send && !ok ? CALL_EV_FAILED : ev);
}

static void begin_turn(bool barge) {
  if (barge) {
    link_interrupt();  // antes do talk.start, nunca depois de já abrir o próximo turno
    post(CALL_EV_BARGE);
  }
  if (!link_stream_begin()) {
    post(CALL_EV_FAILED);
    vad_rearm(&vad);
    return;
  }
  turn_open = true;
  gain = 1, voice_rms = 0;
  // O que veio antes do começo, do mais velho ao mais novo (o quadro que fez começar é o último).
  int first = preroll_n < PREROLL_FRAMES ? 0 : preroll_at;
  // O ganho já parte do nível da voz que está na pré-gravação, e não de 1: subindo aos poucos, as primeiras sílabas
  // iam baixas ao reconhecimento.
  double voiced = 0;
  int voiced_n = 0;
  for (int i = 0; i < preroll_n; i++) {
    const int16_t *f = preroll[(first + i) % PREROLL_FRAMES];
    float db = vad_dbfs(f, VAD_FRAME);
    if (db >= vad.floor_db + 6) voiced += powf(10.0f, db / 10.0f), voiced_n++;
  }
  if (voiced_n) {
    voice_rms = 32768.0f * sqrtf((float)(voiced / voiced_n));
    float want = voice_rms > 30 ? 4000.0f / voice_rms : 1.0f;
    gain = want > 12 ? 12 : want < 1 ? 1 : want;
  }
  for (int i = 0; i < preroll_n; i++) {
    int16_t *f = preroll[(first + i) % PREROLL_FRAMES];
    agc_frame(f, vad.floor_db);
    if (!link_stream_write(f, VAD_FRAME)) {
      vad_rearm(&vad);
      end_turn(false, CALL_EV_FAILED);
      return;
    }
  }
  preroll_n = preroll_at = 0;
  post(CALL_EV_SPEECH);
}

// Um quadro de 20 ms já limpo (sem o eco, quando há).
static void frame_in(int16_t *f) {
  float l = (vad_dbfs(f, VAD_FRAME) + 60.0f) / 45.0f;
  level = l < 0 ? 0 : l > 1 ? 1 : l;
  vad.strict = mic_mode == CALL_MIC_BARGE || strict_left > 0;
  if (strict_left > 0) strict_left--;
  vad_event_t ev = vad_step(&vad, f);
  if (sink) {  // gravando: o VAD só mede o ruído (para o ganho); tudo o que o microfone ouve vai ao gravador
    agc_frame(f, vad.floor_db);
    sink(f, VAD_FRAME);
    return;
  }
  if (!turn_open) {
    memcpy(preroll[preroll_at], f, sizeof preroll[0]);
    preroll_at = (preroll_at + 1) % PREROLL_FRAMES;
    if (preroll_n < PREROLL_FRAMES) preroll_n++;
    if (ev == VAD_START) begin_turn(mic_mode == CALL_MIC_BARGE);
    return;
  }
  agc_frame(f, vad.floor_db);
  if (!link_stream_write(f, VAD_FRAME)) {
    vad_rearm(&vad);
    return end_turn(false, CALL_EV_FAILED);
  }
  if (send_now) {
    send_now = false;
    vad_rearm(&vad);
    return end_turn(true, CALL_EV_SENT);
  }
  if (ev == VAD_END) end_turn(true, CALL_EV_SENT);
  else if (ev == VAD_LONG) end_turn(true, CALL_EV_LONG);
  else if (ev == VAD_NOISE) end_turn(false, CALL_EV_NOISE);
}

static float power_db(double p) { return p < 1 ? -96.0f : (float)(10.0 * log10(p / (32768.0 * 32768.0))); }

// O atraso da referência: o deslocamento (em ms) em que o envelope do microfone mais se parece com o da referência.
// Com a referência capturada pelo codec junto com o microfone, deve dar perto de zero (só o caminho do som no ar).
static int echo_delay_ms(void) {
  int n = em.env_n;
  if (n < 128) return -1;
  float mm = 0, mr = 0;
  for (int i = 0; i < n; i++) mm += em.env_mic[i], mr += em.env_ref[i];
  mm /= n, mr /= n;
  int best = -1;
  float best_c = 0;
  for (int lag = 0; lag <= DELAY_MAX_MS; lag++) {
    float c = 0, a = 0, b = 0;
    for (int i = 0; i + lag < n; i++) {
      int ir = (em.env_at - n + i + ENV_POINTS) % ENV_POINTS, im = (ir + lag) % ENV_POINTS;
      float x = em.env_ref[ir] - mr, y = em.env_mic[im] - mm;
      c += x * y, a += x * x, b += y * y;
    }
    float r = a > 0 && b > 0 ? c / sqrtf(a * b) : 0;
    if (r > best_c) best_c = r, best = lag;
  }
  return best_c > 0.3f ? best : -1;
}

static void echo_measure(const int16_t *m, const int16_t *r, const int16_t *o, int n, int64_t us) {
  double pm = 0, pr = 0, po = 0;
  for (int i = 0; i < n; i++) pm += (double)m[i] * m[i], pr += (double)r[i] * r[i], po += (double)o[i] * o[i];
  pm /= n, pr /= n, po /= n;
  em.us += us;
  em.all++;
  if (power_db(pr) > -50) {  // só conta o eco quando o alto-falante toca
    em.mic += pm, em.ref += pr, em.out += po;
    em.blocks++;
    for (int i = 0; i + ENV_STEP <= n; i += ENV_STEP) {
      float a = 0, b = 0;
      for (int k = 0; k < ENV_STEP; k++) a += fabsf((float)m[i + k]), b += fabsf((float)r[i + k]);
      em.env_mic[em.env_at] = a, em.env_ref[em.env_at] = b;
      em.env_at = (em.env_at + 1) % ENV_POINTS;
      if (em.env_n < ENV_POINTS) em.env_n++;
    }
  }
  int64_t now = os_us();
  if (now - em.since < ECHO_LOG_MS * 1000LL) return;
  int block_ms = n * 1000 / AUDIO_RATE;
  int64_t per = em.all ? em.us / em.all : 0;
  if (em.blocks) {
    float dm = power_db(em.mic / em.blocks), dout = power_db(em.out / em.blocks), dr = power_db(em.ref / em.blocks);
    LOGI(TAG, "eco: microfone %.0f dBFS, depois do AEC %.0f dBFS (%.0f dB a menos), referência %.0f dBFS, atraso da "
         "referência %d ms; AEC %lld µs por bloco de %d ms (%d%% de um núcleo)",
         (double)dm, (double)dout, (double)(dm - dout), (double)dr, echo_delay_ms(), (long long)per, block_ms,
         (int)(per / (block_ms * 10)));
  }
  em.mic = em.out = em.ref = 0;
  em.blocks = em.all = 0, em.us = 0, em.env_n = 0;
  em.since = now;
}

// Junta os quadros de 20 ms nos blocos do eco e devolve os limpos, de 20 em 20 ms, ao VAD.
static void echo_in(void) {
  int block = echo_block(echo);
  memcpy(echo_mic + echo_fill, mic20, sizeof mic20);
  memcpy(echo_ref + echo_fill, ref20, sizeof ref20);
  echo_fill += VAD_FRAME;
  if (echo_fill < block) return;
  int64_t t = os_us();
  echo_run(echo, echo_mic, echo_ref, echo_out);
  echo_measure(echo_mic, echo_ref, echo_out, block, os_us() - t);
  memcpy(clean + clean_fill, echo_out, (size_t)block * sizeof *clean);
  clean_fill += block;
  echo_fill -= block;
  memmove(echo_mic, echo_mic + block, (size_t)echo_fill * sizeof *echo_mic);
  memmove(echo_ref, echo_ref + block, (size_t)echo_fill * sizeof *echo_ref);
}

static void voice_task(void *arg) {
  (void)arg;
  call_mic_t was = CALL_MIC_OFF;
  int skip = 0;
  em.since = os_us();
  while (!quit) {
    call_mic_t mic = mic_mode;
    if (mic == CALL_MIC_OFF) {
      if (turn_open) {  // fechou no meio de uma fala (mudo): nada vai ao agente
        vad_rearm(&vad);
        end_turn(false, CALL_EV_NOISE);
      }
      was = CALL_MIC_OFF;
      level = 0;
      os_delay_ms(20);
      continue;
    }
    if (was == CALL_MIC_OFF) {  // abriu agora: começa limpo
      skip = REOPEN_SKIP;
      strict_left = REOPEN_STRICT;
      vad_rearm(&vad);
      preroll_n = preroll_at = echo_fill = clean_fill = 0;
      send_now = false;
    }
    was = mic;
    audio_read_ref(mic20, echo ? ref20 : NULL, VAD_FRAME);
    if (quit || mic_mode == CALL_MIC_OFF) continue;
    if (skip > 0) {
      skip--;
      continue;
    }
    if (echo) {
      echo_in();
    } else {
      memcpy(clean + clean_fill, mic20, sizeof mic20);
      clean_fill += VAD_FRAME;
    }
    int at = 0;
    for (; clean_fill - at >= VAD_FRAME && !quit; at += VAD_FRAME) frame_in(clean + at);
    clean_fill -= at;
    memmove(clean, clean + at, (size_t)clean_fill * sizeof *clean);
  }
  if (turn_open) end_turn(false, CALL_EV_NOISE);
  running = false;
  os_give(done);
  os_task_exit();
}

static void memory_log(const char *when) {
  LOGI(TAG, "memória: %s: RAM interna livre %u KB, mínimo %u KB, maior bloco %u KB; PSRAM livre %u KB", when,
       (unsigned)os_free_internal_kb(), (unsigned)os_min_internal_kb(), (unsigned)os_largest_internal_kb(),
       (unsigned)os_free_big_kb());
}

bool call_audio_open(bool with_echo, char *why, size_t why_size) {
  why[0] = 0;
  if (running) return true;
  if (!done) done = os_signal_new();
  if (!events) events = os_queue_new(8, sizeof(call_ev_t));
  if (!done || !events) {
    snprintf(why, why_size, "Sem memória para a ligação");
    return false;
  }
  call_ev_t stale;
  while (os_queue_recv(events, &stale, 0)) {
  }
  memory_log("sem o eco");
  echo = NULL;
  if (with_echo) {
    echo = echo_new(why, why_size);
    if (echo && (echo_block(echo) < VAD_FRAME || echo_block(echo) > ECHO_MAX_BLOCK)) {
      echo_free(echo);
      echo = NULL;
      snprintf(why, why_size, "Bloco de eco incompatível · interrompa pelo toque");
    }
    if (echo) memory_log("com o eco");
    else LOGW(TAG, "sem o cancelamento de eco: %s", why);
  }
  vad_reset(&vad);
  mic_mode = CALL_MIC_OFF;
  quit = send_now = turn_open = false;
  memset(&em, 0, sizeof em);
  running = true;
  if (!os_task_start(voice_task, "ligacao", TALK_STREAM_STACK, 5, NULL, OS_TASK_BIG_STACK | OS_TASK_CORE1)) {
    running = false;
    echo_free(echo);
    echo = NULL;
    snprintf(why, why_size, "Sem memória para o microfone da ligação");
    return false;
  }
  return true;
}

bool call_audio_echo(void) { return echo != NULL; }

void call_audio_set_sink(void (*fn)(const int16_t *frame, int n)) {
  sink = fn;
  gain = 1, voice_rms = 0;
}

void call_audio_mic(call_mic_t mic) {
  if (mic == CALL_MIC_BARGE && !echo) mic = CALL_MIC_OFF;  // sem o eco, o microfone não fica aberto com o som
  mic_mode = mic;
}

void call_audio_send_now(void) {
  if (turn_open) send_now = true;
}

bool call_audio_event(call_ev_t *ev) { return events && os_queue_recv(events, ev, 0); }

float call_audio_level(void) { return level; }

bool call_audio_speaking(void) { return turn_open; }

void call_audio_close(void) {
  if (!running) return;
  quit = true;
  os_take(done, OS_FOREVER);
  if (echo) memory_log("com o eco, ao desligar");
  echo_free(echo);
  echo = NULL;
  memory_log("depois da ligação");
}
