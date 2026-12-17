#include "capture.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "kv.h"
#include "os.h"
#include "outbox.h"
#include "rec.h"

static const char *TAG = "captura";

#define SPACE "capture"
#define ACK_MS 60000           // sem resposta do servidor nisto, o registro vai de novo (ele não repete o que já tem)
#define RETRY_LATER_MS (20 * 60000)  // o servidor pediu para mandar mais tarde (limite de voz do dia, voz desligada)
#define META_MAX 2048

BIG_STATIC static link_shortcut_t cached[LINK_MAX_SHORTCUTS];
static int cached_count;
static bool can_queue;  // o último servidor recebe falas guardadas ("queue")
static bool can_rec;    // ... e gravações ("rec")

// O registro que foi e espera a resposta.
static struct {
  uint32_t seq;  // 0: nenhum
  outbox_kind_t kind;
  char id[44];
  int rec_seq;
  int64_t at;
} flight;
static int64_t later_until;  // o servidor pediu para esperar até aqui (ms)
// As gravações que o servidor recusou: o que sobrou delas na caixa sai sem ir (senão esperaria para sempre).
#define REFUSED_MAX 4
static char refused[REFUSED_MAX][44];
static int refused_at;
static char held_why[160];  // por que as falas guardadas esperam (o que o servidor disse)
static char note[160];
static bool note_warn, note_new;
static int64_t now_ms(void) { return os_us() / 1000; }

static void say(const char *text, bool warn) {
  strlcpy(note, text, sizeof note);
  note_warn = warn;
  note_new = true;
  LOGI(TAG, "%s", text);
}

void capture_init(void) {
  outbox_init();
  size_t len = sizeof cached;
  if (kv_get_blob(SPACE, "shortcuts", cached, &len) && len % sizeof cached[0] == 0)
    cached_count = (int)(len / sizeof cached[0]);
  char flag[4];
  can_queue = kv_get_str(SPACE, "queue", flag, sizeof flag) && flag[0] == '1';
  can_rec = kv_get_str(SPACE, "rec", flag, sizeof flag) && flag[0] == '1';
}

void capture_online(void) {
  flight.seq = 0;  // o que estava no ar pode não ter chegado: vai de novo (o servidor reconhece o que já tem)
  later_until = 0;
  link_shortcut_t now[LINK_MAX_SHORTCUTS];
  int n = link_shortcuts(now, LINK_MAX_SHORTCUTS);
  if (n < 0) n = 0;  // o servidor não sabe atalhos: o menu fica sem eles
  if (n != cached_count || memcmp(now, cached, (size_t)n * sizeof now[0]) != 0) {
    memcpy(cached, now, (size_t)n * sizeof now[0]);
    cached_count = n;
    if (n) kv_set_blob(SPACE, "shortcuts", cached, (size_t)n * sizeof cached[0]);
    else kv_erase(SPACE, "shortcuts");
    LOGI(TAG, "%d atalho(s) do servidor", n);
  }
  bool queue = link_server_has("queue"), rec = link_server_has("rec");
  if (queue != can_queue) {
    can_queue = queue;
    kv_set_str(SPACE, "queue", queue ? "1" : "0");
  }
  if (rec != can_rec) {
    can_rec = rec;
    kv_set_str(SPACE, "rec", rec ? "1" : "0");
  }
}

int capture_shortcuts(link_shortcut_t *out, int max) {
  int n = cached_count < max ? cached_count : max;
  memcpy(out, cached, (size_t)n * sizeof *out);
  return n;
}

bool capture_shortcut(const char *id, link_shortcut_t *out) {
  for (int i = 0; i < cached_count; i++)
    if (strcmp(cached[i].id, id) == 0) {
      *out = cached[i];
      return true;
    }
  return false;
}

int64_t capture_wall(void) {
  time_t t = time(NULL);
  return t > 1735689600 ? (int64_t)t : 0;  // antes de 2025: o relógio ainda não acertou
}

void capture_new_id(const char *prefix, char *out, size_t size) {
  uint32_t n = 0;
  size_t len = sizeof n;
  if (!kv_get_blob(SPACE, "n", &n, &len) || len != sizeof n) n = 0;
  n++;
  kv_set_blob(SPACE, "n", &n, sizeof n);
  snprintf(out, size, "%s-%08lx-%08lx", prefix, (unsigned long)n, (unsigned long)(os_us() & 0xffffffffu));
}

bool capture_recorder(void) { return outbox_ready() && can_rec; }

bool capture_can_keep(char *why, size_t why_size) {
  if (!outbox_ready()) {
    snprintf(why, why_size, "Sem espaço de guardar nesta placa");
    return false;
  }
  if (!can_queue) {
    snprintf(why, why_size, "O servidor não recebe falas guardadas");
    return false;
  }
  if (outbox_free_kb() < 64) {
    snprintf(why, why_size, "Memória de guardar cheia · espere a internet");
    return false;
  }
  return true;
}

static bool to_outbox(const uint8_t *packet, size_t len, void *ctx) {
  (void)ctx;
  return outbox_packet(packet, len);
}

bool capture_keep_talk(const int16_t *pcm, size_t frames, const char *app, const char *agent) {
  char id[40];
  capture_new_id("q", id, sizeof id);
  cJSON *m = cJSON_CreateObject();
  cJSON_AddBoolToObject(m, "queued", true);
  cJSON_AddStringToObject(m, "id", id);
  cJSON_AddNumberToObject(m, "at", (double)capture_wall());
  if (app) cJSON_AddStringToObject(m, "app", app);
  if (agent && agent[0]) cJSON_AddStringToObject(m, "agentId", agent);
  char *meta = cJSON_PrintUnformatted(m);
  cJSON_Delete(m);
  bool ok = meta && outbox_begin(OUTBOX_TALK, meta);
  cJSON_free(meta);
  if (ok && link_encode(pcm, frames, to_outbox, NULL) && outbox_commit(NULL)) {
    LOGI(TAG, "fala guardada (%s): %u KB livres", id, (unsigned)outbox_free_kb());
    return true;
  }
  outbox_abort();
  return false;
}

int capture_waiting(void) { return outbox_count(OUTBOX_TALK); }

const char *capture_holding(void) {
  return later_until && now_ms() < later_until && capture_waiting() ? held_why : NULL;
}

bool capture_note(char *out, size_t size, bool *warn) {
  if (!note_new) return false;
  note_new = false;
  strlcpy(out, note, size);
  *warn = note_warn;
  return true;
}

// ---- A vez da caixa ----

static void answered(const link_capture_t *c) {
  switch (c->type) {
    case LINK_CAP_SENT:
      if (c->seq) rec_segment_sent(c->id, c->seq);
      if (!flight.seq || strcmp(flight.id, c->id) != 0 || flight.rec_seq != c->seq) break;
      outbox_done(flight.seq);
      if (flight.kind == OUTBOX_TALK) {
        int left = capture_waiting();
        char line[96];
        if (left) snprintf(line, sizeof line, "Entregue · faltam %d", left);
        else snprintf(line, sizeof line, "Falas guardadas entregues");
        say(line, false);
      }
      flight.seq = 0;
      break;
    case LINK_CAP_REFUSED:
      if (!flight.seq || strcmp(flight.id, c->id) != 0) break;
      if (c->retry) {
        later_until = now_ms() + RETRY_LATER_MS;  // fica guardada; a caixa espera
        strlcpy(held_why, c->text[0] ? c->text : "O servidor pediu para mandar mais tarde", sizeof held_why);
      } else {
        outbox_done(flight.seq);  // recusada de vez: guardá-la não adianta
      }
      say(c->text[0] ? c->text : "Uma fala guardada não foi aceita", true);
      flight.seq = 0;
      break;
    case LINK_CAP_REC_STATE:
      if (!strcmp(c->state, "refused")) {
        strlcpy(refused[refused_at], c->id, sizeof refused[0]);
        refused_at = (refused_at + 1) % REFUSED_MAX;
        if (flight.seq && flight.kind == OUTBOX_REC && !strcmp(flight.id, c->id)) {
          outbox_done(flight.seq);
          flight.seq = 0;
        }
      }
      rec_server_state(c->id, c->state, c->text);
      break;
  }
}

static bool relay_packet(const uint8_t *data, size_t len, void *ctx) {
  bool *sent_ok = ctx;
  if (!link_relay_packet(data, len)) *sent_ok = false;
  return *sent_ok;
}

// Manda o registro `it`; false se não deu agora (fica para a próxima volta).
static bool send_item(const outbox_item_t *it) {
  BIG_STATIC static char meta[META_MAX + 1];
  if (!outbox_meta(it, meta, sizeof meta)) {
    LOGW(TAG, "registro %u ilegível: apagado", (unsigned)it->seq);
    outbox_done(it->seq);
    return true;
  }
  if (it->kind == OUTBOX_CTRL) {  // um pedido do gravador: vai como está
    if (!link_server_has("rec")) return false;
    if (!link_send_frame(meta)) return false;
    outbox_done(it->seq);
    return true;
  }
  if (!link_server_has(it->kind == OUTBOX_TALK ? "queue" : "rec")) return false;  // um servidor antigo: espera
  cJSON *m = cJSON_Parse(meta);
  if (!cJSON_IsObject(m)) {
    cJSON_Delete(m);
    outbox_done(it->seq);
    return true;
  }
  char agent[40] = "";
  const char *a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(m, "agentId"));
  if (a) strlcpy(agent, a, sizeof agent);
  cJSON_DeleteItemFromObjectCaseSensitive(m, "agentId");  // vai no `select`, não no talk.start
  const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(m, it->kind == OUTBOX_TALK ? "id" : "rec"));
  for (int i = 0; it->kind == OUTBOX_REC && id && i < REFUSED_MAX; i++)
    if (!strcmp(refused[i], id)) {  // a gravação foi recusada: este pedaço não tem para onde ir
      cJSON_Delete(m);
      outbox_done(it->seq);
      return true;
    }
  memset(&flight, 0, sizeof flight);
  strlcpy(flight.id, id ? id : "", sizeof flight.id);
  flight.rec_seq = it->kind == OUTBOX_REC ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(m, "seq")) : 0;
  char *fields = cJSON_PrintUnformatted(m);
  cJSON_Delete(m);
  bool began = fields && link_relay_begin(fields, agent[0] ? agent : NULL);
  cJSON_free(fields);
  if (!began) return false;
  bool sent_ok = true;
  bool read_ok = outbox_packets(it, relay_packet, &sent_ok);
  bool ok = link_relay_end(read_ok && sent_ok);
  if (!read_ok && sent_ok) {  // estragou na flash: não há o que mandar de novo
    outbox_done(it->seq);
    say(it->kind == OUTBOX_TALK ? "Uma fala guardada estragou e foi apagada" : "Um pedaço da gravação estragou",
        true);
    return true;
  }
  if (!ok) return false;
  flight.seq = it->seq;
  flight.kind = it->kind;
  flight.at = now_ms();
  return true;
}

void capture_tick(void) {
  link_capture_t c;
  while (link_capture_wait(&c)) answered(&c);
  if (!link_online() || !outbox_ready()) return;
  if (flight.seq && now_ms() - flight.at < ACK_MS) return;
  flight.seq = 0;
  if (later_until && now_ms() < later_until) return;
  later_until = 0;
  // Os pedidos sem áudio vão em seguida; um registro com áudio por volta, esperando a resposta dele.
  for (int i = 0; i < 8; i++) {
    outbox_item_t it;
    if (!outbox_oldest(&it) || !send_item(&it)) return;
    if (flight.seq) return;
  }
}
