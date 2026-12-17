#include "rec.h"

#include <opus.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "call.h"
#include "capture.h"
#include "cJSON.h"
#include "os.h"
#include "outbox.h"

static const char *TAG = "gravador";

#define FRAME (AUDIO_RATE * 40 / 1000)  // um pacote Opus de 40 ms
#define BITRATE 16000                   // fala de mesa: o bastante para transcrever, ~2 MB por 15 min
#define MIN_FREE_KB 160                 // abaixo disto, um pedaço não cabe mais (30 s ≈ 60 KB, com folga)

static OpusEncoder *enc;
BIG_STATIC static int16_t frame[FRAME];
BIG_STATIC static uint8_t packet[400];
static int frame_fill;

// O que a tarefa do microfone e a tela dividem.
static struct {
  volatile rec_state_t state;
  volatile bool cut;      // a tela pediu: fechar o pedaço de agora (pausa, fim)
  volatile bool cut_done;
  volatile bool failed;   // a caixa não aceitou (cheia): a tela termina
  char id[40];
  volatile int64_t ms;    // de áudio, contado na tarefa
  int64_t seg_ms;         // no pedaço aberto
  bool seg_open;
  volatile int segments;  // fechados
  int sent;               // pedaços que o servidor disse ter guardado
  char why[160];
  bool warn;
} r;

static bool control(const char *type, const char *agent) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", type);
  cJSON_AddStringToObject(o, "id", r.id);
  if (!strcmp(type, "rec.start")) {
    cJSON_AddNumberToObject(o, "at", (double)capture_wall());
    if (agent && agent[0]) cJSON_AddStringToObject(o, "agentId", agent);
  }
  if (!strcmp(type, "rec.stop")) cJSON_AddNumberToObject(o, "segments", r.segments);
  char *s = cJSON_PrintUnformatted(o);
  cJSON_Delete(o);
  bool ok = s && outbox_begin(OUTBOX_CTRL, s) && outbox_commit(NULL);
  if (!ok) outbox_abort();
  cJSON_free(s);
  return ok;
}

// Fecha o pedaço aberto (na tarefa do microfone).
static void close_segment(void) {
  if (!r.seg_open) return;
  r.seg_open = false;
  if (outbox_commit(NULL)) r.segments++;
  else r.failed = true;
  r.seg_ms = 0;
}

static bool open_segment(void) {
  char meta[160];
  snprintf(meta, sizeof meta, "{\"rec\":\"%s\",\"seq\":%d,\"at\":%lld,\"ms\":%lld}", r.id, r.segments + 1,
           (long long)capture_wall(), (long long)r.ms);
  if (outbox_free_kb() < MIN_FREE_KB || !outbox_begin(OUTBOX_REC, meta)) return false;
  r.seg_open = true;
  r.seg_ms = 0;
  return true;
}

// Cada quadro de 20 ms do microfone, na tarefa dele (call.c).
static void on_frame(const int16_t *f, int n) {
  if (r.cut) {
    close_segment();
    frame_fill = 0;
    r.cut = false;
    r.cut_done = true;
  }
  if (r.state != REC_LIVE || r.failed) return;
  for (int i = 0; i < n;) {
    int take = FRAME - frame_fill < n - i ? FRAME - frame_fill : n - i;
    memcpy(frame + frame_fill, f + i, (size_t)take * sizeof *f);
    frame_fill += take, i += take;
    if (frame_fill < FRAME) break;
    frame_fill = 0;
    if (!r.seg_open && !open_segment()) {
      r.failed = true;
      return;
    }
    int len = opus_encode(enc, frame, FRAME, packet, sizeof packet);
    if (len <= 0 || !outbox_packet(packet, (size_t)len)) {
      outbox_abort();
      r.seg_open = false;
      r.failed = true;
      return;
    }
    r.ms += 40;
    r.seg_ms += 40;
    if (r.seg_ms >= REC_SEGMENT_MS) close_segment();
  }
}

// Pede à tarefa do microfone para fechar o pedaço de agora e espera (o microfone entrega um quadro a cada 20 ms).
static void cut_now(void) {
  r.cut_done = false;
  r.cut = true;
  for (int i = 0; i < 25 && !r.cut_done; i++) os_delay_ms(20);
}

bool rec_start(const char *agent, char *why, size_t why_size) {
  if (r.state == REC_LIVE || r.state == REC_PAUSED) return true;
  if (!outbox_ready()) {
    snprintf(why, why_size, "Esta placa não tem onde guardar a gravação");
    return false;
  }
  if (outbox_free_kb() < MIN_FREE_KB) {
    snprintf(why, why_size, "Memória cheia: espere o que está guardado ir pela internet");
    return false;
  }
  if (!enc) {
    enc = os_big_alloc(opus_encoder_get_size(1));
    if (!enc || opus_encoder_init(enc, AUDIO_RATE, 1, OPUS_APPLICATION_VOIP) != OPUS_OK) {
      os_big_free(enc);
      enc = NULL;
      snprintf(why, why_size, "Sem memória para o gravador");
      return false;
    }
    opus_encoder_ctl(enc, OPUS_SET_BITRATE(BITRATE));
    opus_encoder_ctl(enc, OPUS_SET_COMPLEXITY(3));
    opus_encoder_ctl(enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
  } else {
    opus_encoder_ctl(enc, OPUS_RESET_STATE);
  }
  memset(&r, 0, sizeof r);
  frame_fill = 0;
  capture_new_id("rec", r.id, sizeof r.id);
  if (!control("rec.start", agent)) {
    snprintf(why, why_size, "Não deu para guardar o começo da gravação");
    return false;
  }
  char mic_why[96];
  call_audio_set_sink(on_frame);
  if (!call_audio_open(false, mic_why, sizeof mic_why)) {
    call_audio_set_sink(NULL);
    snprintf(why, why_size, "%s", mic_why[0] ? mic_why : "O microfone não abriu");
    control("rec.stop", NULL);
    return false;
  }
  r.state = REC_LIVE;
  call_audio_mic(CALL_MIC_TURN);
  LOGI(TAG, "gravando %s (%u KB livres)", r.id, (unsigned)outbox_free_kb());
  return true;
}

void rec_pause(bool paused) {
  if (r.state != REC_LIVE && r.state != REC_PAUSED) return;
  if (paused == (r.state == REC_PAUSED)) return;
  if (paused) {
    r.state = REC_PAUSED;
    cut_now();  // o pedaço até aqui vai já, sem esperar os 30 s
  }
  // Só um registro aberto por vez na caixa: o pedido entra antes de o microfone voltar a escrever.
  if (!control(paused ? "rec.pause" : "rec.resume", NULL)) LOGW(TAG, "a caixa não guardou o pedido de pausa");
  if (!paused) r.state = REC_LIVE;
}

void rec_stop(const char *why) {
  if (r.state != REC_LIVE && r.state != REC_PAUSED) return;
  r.state = REC_ENDED;
  cut_now();
  call_audio_mic(CALL_MIC_OFF);
  call_audio_close();
  call_audio_set_sink(NULL);
  control("rec.stop", NULL);
  strlcpy(r.why, why ? why : "", sizeof r.why);
  r.warn = why != NULL;
  LOGI(TAG, "gravação %s: %d pedaço(s), %lld s%s%s", r.id, r.segments, (long long)(r.ms / 1000), why ? ": " : "",
       why ? why : "");
}

void rec_status(rec_status_t *out) {
  // Os limites viram fim aqui, na tarefa da tela.
  if (r.state == REC_LIVE && r.failed) rec_stop("Memória cheia: a gravação parou aqui. O que foi gravado vai para a ata");
  if (r.state == REC_LIVE && r.ms >= REC_MAX_MS) rec_stop("Chegou a 2 horas, o máximo de uma gravação");
  memset(out, 0, sizeof *out);
  out->state = r.state;
  strlcpy(out->id, r.id, sizeof out->id);
  out->ms = r.ms;
  out->segments = r.segments;
  out->waiting = outbox_count(OUTBOX_REC);
  out->free_kb = outbox_free_kb();
  strlcpy(out->why, r.why, sizeof out->why);
  out->warn = r.warn;
}

void rec_clear(void) {
  if (r.state == REC_ENDED) r.state = REC_IDLE, r.why[0] = 0, r.warn = false, r.ms = 0, r.segments = 0;
}

void rec_server_state(const char *id, const char *state, const char *why) {
  if (strcmp(id, r.id) != 0) return;
  if (!strcmp(state, "refused")) {
    const char *line = why[0] ? why : "O servidor recusou a gravação";
    if (r.state == REC_ENDED) strlcpy(r.why, line, sizeof r.why), r.warn = true;
    else rec_stop(line);
    return;
  }
  if (why[0]) {  // um aviso: o limite de voz do dia (o áudio fica guardado no servidor), a 2 h
    strlcpy(r.why, why, sizeof r.why);
    r.warn = true;
  }
}

void rec_segment_sent(const char *id, int seq) {
  if (strcmp(id, r.id) == 0 && seq > r.sent) r.sent = seq;
}

int rec_minutes_left(void) {
  uint32_t kb = outbox_free_kb();
  // 16 kbps de Opus (120 KB por minuto), 2 bytes por pacote e a sobra do último setor de cada pedaço: ~138 KB.
  return kb > MIN_FREE_KB ? (int)((kb - MIN_FREE_KB) / 138) : 0;
}
