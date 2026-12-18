#include "link.h"

#include "sound.h"
#include "opus.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "config.h"
#include "os.h"
#include "server.h"
#include "display.h"
#include "board_info.h"
#include "kv.h"
#include "screen.h"
#include "net.h"
#include "places.h"

static const char *TAG = "conversa";

#define PATH "/api/gadgets/connect"
#define TEXT_MAX (16 * 1024)
#define REPLY_MAX_BYTES (4 * 1024 * 1024)  // ~2 min de fala
#define SEND_CHUNK 4096

static bool started;  // a conexão foi aberta (ws_open) e ainda não fechada
static os_lock_t lock;
static os_queue_t events;
BIG_STATIC static agent_t agents[LINK_MAX_AGENTS];
static int agent_count, selected;
static bool online;
static bool server_opus;  // o servidor lê a fala em Opus ("listen" no ready)
static volatile bool in_call;  // numa ligação: cada fala vai marcada com "call"
BIG_STATIC static char server_features[160];  // o que o servidor sabe além do básico ("features" no ready), separado por espaços
BIG_STATIC static char server_zone[48], server_posix[48];  // o fuso do `ready` (`tz`); vazio: não veio
static os_queue_t captures;  // o que responde à caixa de saída (link_capture_wait)
BIG_STATIC static link_shortcut_t shortcuts[LINK_MAX_SHORTCUTS];
static int shortcut_count = -1;  // -1: o servidor não sabe atalhos
static os_lock_t send_lock;  // binário de um envio por vez (fala gravada, print da tela)
static int64_t waiting_since;  // µs; 0: online ou parado
static char last_error[64];

static char *text_buf;  // frame de texto sendo montado
static size_t text_len;
static uint8_t *reply_pcm;  // fala da resposta sendo recebida
static size_t reply_len, reply_cap;
static char *reply_text;
static bool speak_on = true;
static char reply_agent[40];
static int ws_drops;  // conexões com o servidor que caíram
static audio_stream_t *reply_stream;  // a fala em fluxo da resposta aberta (quem escreve é esta conexão)
// Opus: cada mensagem binária é um pacote de 40 ms. O decodificador (~18 KB) fica na PSRAM, criado uma vez.
static OpusDecoder *opus;
static bool reply_opus;
BIG_STATIC static int16_t opus_pcm[AUDIO_RATE * 120 / 1000];  // o maior quadro do Opus (120 ms)

static bool opus_ready(void) {
  if (opus) return opus_decoder_ctl(opus, OPUS_RESET_STATE) == OPUS_OK;
  int size = opus_decoder_get_size(1);
  opus = os_big_alloc(size);
  if (opus && opus_decoder_init(opus, AUDIO_RATE, 1) == OPUS_OK) return true;
  os_big_free(opus);
  opus = NULL;
  LOGE(TAG, "sem decodificador Opus");
  return false;
}

static void opus_feed(const uint8_t *packet, size_t len) {
  int n = opus_decode(opus, packet, (opus_int32)len, opus_pcm, sizeof opus_pcm / sizeof *opus_pcm, 0);
  if (n < 0) {
    LOGW(TAG, "pacote Opus de %u bytes: %s", (unsigned)len, opus_strerror(n));
    return;
  }
  audio_stream_write(reply_stream, (const uint8_t *)opus_pcm, (size_t)n * 2);
}
static bool reply_ask;

static void post_from(link_event_type_t type, const cJSON *o, const char *text) {
  link_event_t e = {.type = type};
  if (text) strlcpy(e.text, text, sizeof e.text);
  const char *agent = o ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId")) : NULL;
  if (agent) strlcpy(e.agent, agent, sizeof e.agent);
  if (type == LINK_WORK) {
    e.live = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "live"));
    e.next_s = -1;
    const char *next = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "next"));
    struct tm tm = {0};
    if (next && strptime(next, "%Y-%m-%dT%H:%M:%S", &tm)) {
      time_t now = time(NULL);
      // Sem relógio acertado (antes de 2025) não dá para contar o tempo até lá.
      if (now > 1735689600) e.next_s = (int)(mktime(&tm) - now);
    }
  }
  os_queue_send(events, &e, 0);
}

static void post(link_event_type_t type, const char *text) { post_from(type, NULL, text); }

static bool send_json(cJSON *obj) {
  char *s = cJSON_PrintUnformatted(obj);
  size_t len = s ? strlen(s) : 0;
  bool ok = len && ws_send_text(s, len, 5000) == (int)len;
  free(s);
  cJSON_Delete(obj);
  return ok;
}

static void copy(const cJSON *o, const char *key, char *out, size_t size) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
  strlcpy(out, cJSON_IsString(v) ? v->valuestring : "", size);
}

static uint32_t hex_rgb(const cJSON *v) {
  return cJSON_IsString(v) && v->valuestring[0] == '#' ? (uint32_t)strtoul(v->valuestring + 1, NULL, 16) : 0;
}

// Copia `in` sem cortar um caractere UTF-8 ao meio. Devolve false se não coube inteiro.
static bool copy_utf8(char *out, size_t size, const char *in) {
  size_t n = strlen(in);
  if (n < size) {
    memcpy(out, in, n + 1);
    return true;
  }
  n = size - 1;
  while (n > 0 && (in[n] & 0xC0) == 0x80) n--;  // o corte cai no começo de um caractere
  memcpy(out, in, n);
  out[n] = 0;
  return false;
}

// "2026-12-10T14:30:00.000Z" em segundos desde 1970 (UTC); 0 se não der para ler.
static int64_t iso_epoch(const char *s) {
  int y, mo, d, h, mi, sec;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &sec) != 6) return 0;
  // Dias desde 1970 pelo calendário gregoriano (sem depender do timegm da libc).
  y -= mo <= 2;
  int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = (int64_t)era * 146097 + doe - 719468;
  return days * 86400 + h * 3600 + mi * 60 + sec;
}

// A aparência de `key` ({color, gradient, eyes, accessory}), como o frame `agents` descreve um agente.
static bool take_look(const cJSON *o, const char *key, agent_t *out) {
  const cJSON *l = cJSON_GetObjectItemCaseSensitive(o, key);
  if (!cJSON_IsObject(l)) return false;
  memset(out, 0, sizeof *out);
  copy(l, "color", out->color, sizeof out->color);
  copy(l, "eyes", out->eyes, sizeof out->eyes);
  copy(l, "accessory", out->accessory, sizeof out->accessory);
  const cJSON *g = cJSON_GetObjectItemCaseSensitive(l, "gradient");
  if (cJSON_GetArraySize(g) == 2) {
    out->top = hex_rgb(cJSON_GetArrayItem(g, 0));
    out->bottom = hex_rgb(cJSON_GetArrayItem(g, 1));
  }
  return true;
}

// Os campos de decisions2 do frame `decision`. NULL se o servidor não mandou nenhum (ou faltou memória: o pedido
// segue com o básico).
static link_decision_t *take_decision(const cJSON *o) {
  static const char *const keys[] = {"mode",     "why_app", "risk",    "where",     "body", "lines",
                                     "look",     "lookFrom", "options", "expiresAt", "steps"};
  bool any = false;
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) any |= cJSON_GetObjectItemCaseSensitive(o, keys[i]) != NULL;
  if (!any) return NULL;
  link_decision_t *d = os_big_alloc(sizeof *d);
  if (!d) return NULL;
  memset(d, 0, sizeof *d);
  const char *mode = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "mode"));
  // Um modo que este firmware não conhece nunca vira "decidir aqui": só avisa e manda para o app.
  d->mode = !mode || strcmp(mode, "decide") == 0 ? LINK_DEC_DECIDE
            : strcmp(mode, "refuse_only") == 0   ? LINK_DEC_REFUSE_ONLY
                                                 : LINK_DEC_OPEN_APP;
  copy(o, "why_app", d->why_app, sizeof d->why_app);
  copy(o, "where", d->where, sizeof d->where);
  const char *risk = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "risk"));
  d->risk_high = risk && strcmp(risk, "high") == 0;
  // O conteúdo: sem tabs nem retornos de carro (a tela não os desenha). Se não couber inteiro, a pessoa não pode
  // aprovar o que não viu: vira "só no app".
  const char *body = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "body"));
  if (body && body[0]) {
    char *tmp = strdup(body);
    if (tmp) {
      char *w = tmp;
      for (const char *r = body; *r; r++) {
        if (*r == '\r') continue;
        *w++ = *r == '\t' ? ' ' : *r;
      }
      *w = 0;
      if (!copy_utf8(d->body, sizeof d->body, tmp) && d->mode == LINK_DEC_DECIDE) {
        d->mode = LINK_DEC_OPEN_APP;
        strlcpy(d->why_app, "Grande demais para ver aqui. Abra o app.", sizeof d->why_app);
      }
      free(tmp);
    }
  }
  const cJSON *l;
  cJSON_ArrayForEach(l, cJSON_GetObjectItemCaseSensitive(o, "lines")) {
    if (d->line_count == LINK_DEC_LINES) break;
    if (cJSON_IsString(l) && l->valuestring[0]) copy_utf8(d->lines[d->line_count++], sizeof d->lines[0], l->valuestring);
  }
  d->has_look = take_look(o, "look", &d->look);
  d->has_look_from = take_look(o, "lookFrom", &d->look_from);
  cJSON_ArrayForEach(l, cJSON_GetObjectItemCaseSensitive(o, "options")) {
    if (d->option_count == LINK_DEC_OPTIONS) break;
    if (cJSON_IsString(l) && l->valuestring[0]) copy_utf8(d->options[d->option_count++], sizeof d->options[0], l->valuestring);
  }
  if (d->option_count < 2) d->option_count = 0;  // uma opção só não é uma escolha
  // Respostas rápidas: cada pergunta com 2 a 4 opções. Uma que não veio assim não é respondida pela metade: o pedido
  // inteiro vira "só no app", com o motivo.
  cJSON_ArrayForEach(l, cJSON_GetObjectItemCaseSensitive(o, "steps")) {
    if (d->step_count == LINK_DEC_STEPS) {
      d->step_count = -1;
      break;
    }
    link_dec_step_t *st = &d->steps[d->step_count++];
    const char *title = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(l, "title"));
    copy_utf8(st->title, sizeof st->title, title ? title : "");
    const cJSON *opt;
    cJSON_ArrayForEach(opt, cJSON_GetObjectItemCaseSensitive(l, "options")) {
      if (st->option_count == LINK_DEC_OPTIONS) break;
      if (cJSON_IsString(opt) && opt->valuestring[0])
        copy_utf8(st->options[st->option_count++], sizeof st->options[0], opt->valuestring);
    }
    if (!st->title[0] || st->option_count < 2) {
      d->step_count = -1;
      break;
    }
  }
  if (d->step_count < 0) {
    d->step_count = 0;
    d->mode = LINK_DEC_OPEN_APP;
    strlcpy(d->why_app, "Perguntas que o Charm não sabe mostrar. Responda no app.", sizeof d->why_app);
  }
  d->expires_at = iso_epoch(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "expiresAt")));
  return d;
}

// Uma regra de fuso POSIX que a libc entende ("<-03>3", "EST5EDT,M3.2.0,M11.1.0"): só letras, algarismos e os
// sinais da regra. Outra coisa (ou grande demais) não é aplicada: o relógio fica no fuso de antes.
static bool posix_tz_ok(const char *s) {
  size_t n = strlen(s);
  if (n == 0 || n >= sizeof server_posix) return false;
  for (const char *c = s; *c; c++)
    if (!((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || strchr("<>+-:,./", *c)))
      return false;
  return true;
}

static void take_tz(const cJSON *o) {
  server_zone[0] = server_posix[0] = 0;
  const cJSON *tz = cJSON_GetObjectItemCaseSensitive(o, "tz");
  const char *zone = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(tz, "zone"));
  const char *posix = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(tz, "posix"));
  if (!zone || !posix || !posix_tz_ok(posix)) {
    if (tz) LOGW(TAG, "fuso do servidor num formato que não sei aplicar");
    return;
  }
  copy_utf8(server_zone, sizeof server_zone, zone);
  strlcpy(server_posix, posix, sizeof server_posix);
}

// O frame `reminder`. NULL se não der para ler (ou faltar memória): o lembrete volta no próximo `sync`.
static link_reminder_t *take_reminder(const cJSON *o) {
  const char *op = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "op"));
  if (!op) return NULL;
  link_reminder_t *r = os_big_alloc(sizeof *r);
  if (!r) return NULL;
  memset(r, 0, sizeof *r);
  if (strcmp(op, "sync") == 0) {
    r->op = LINK_REM_SYNC_IDS;
    const cJSON *id;
    cJSON_ArrayForEach(id, cJSON_GetObjectItemCaseSensitive(o, "ids")) {
      if (r->id_count == LINK_REM_SYNC) break;
      if (cJSON_IsString(id)) strlcpy(r->ids[r->id_count++], id->valuestring, sizeof r->ids[0]);
    }
    return r;
  }
  copy(o, "id", r->id, sizeof r->id);
  if (!r->id[0] || (strcmp(op, "set") != 0 && strcmp(op, "cancel") != 0)) {
    os_big_free(r);
    return NULL;
  }
  r->op = strcmp(op, "set") == 0 ? LINK_REM_SET : LINK_REM_CANCEL;
  if (r->op == LINK_REM_CANCEL) return r;
  copy(o, "agentId", r->agent, sizeof r->agent);
  const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentName"));
  copy_utf8(r->agent_name, sizeof r->agent_name, name ? name : "");
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
  copy_utf8(r->text, sizeof r->text, text ? text : "");
  copy(o, "missed", r->missed, sizeof r->missed);
  r->at = iso_epoch(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "at")));
  if (!r->at) r->place = place_of_key(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "place")));
  if ((!r->at && !r->place) || !r->text[0]) {  // sem hora (nem lugar) ou sem texto não há o que tocar
    os_big_free(r);
    return NULL;
  }
  return r;
}

// O frame `notice`. NULL se não der para ler (ou faltar memória): o servidor manda de novo na próxima conexão.
static link_notice_t *take_notice(const cJSON *o) {
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
  const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
  if (!text || !text[0] || !id || !id[0]) return NULL;
  link_notice_t *n = os_big_alloc(sizeof *n);
  if (!n) return NULL;
  memset(n, 0, sizeof *n);
  strlcpy(n->id, id, sizeof n->id);
  copy(o, "agentId", n->agent, sizeof n->agent);
  copy_utf8(n->text, sizeof n->text, text);
  n->urgent = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "urgent"));
  const cJSON *at = cJSON_GetObjectItemCaseSensitive(o, "at");
  n->at = cJSON_IsNumber(at) && at->valuedouble > 0 ? (int64_t)at->valuedouble : 0;
  return n;
}

static void send_prefs(void);

static void saved_agent(char *out, size_t size) {
  out[0] = 0;
  if (!kv_get_str("gadget", "agent", out, size)) out[0] = 0;
}

static void save_agent(const char *id) {
  kv_set_str("gadget", "agent", id);
}

static void send_select(void) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "select");
  os_take(lock, OS_FOREVER);
  cJSON_AddStringToObject(o, "agentId", agent_count ? agents[selected].id : "");
  os_give(lock);
  send_json(o);
}

// Lista nova: mantém o escolhido pelo id (ou o salvo, no primeiro "ready"); senão, o primeiro (o braço direito).
static void take_agents(const cJSON *list, bool first) {
  char keep[40];
  os_take(lock, OS_FOREVER);
  if (first || !agent_count) saved_agent(keep, sizeof keep);
  else strlcpy(keep, agents[selected].id, sizeof keep);
  agent_count = 0;
  selected = 0;
  const cJSON *a;
  cJSON_ArrayForEach(a, list) {
    if (agent_count == LINK_MAX_AGENTS) break;
    agent_t *t = &agents[agent_count];
    memset(t, 0, sizeof *t);
    copy(a, "id", t->id, sizeof t->id);
    copy(a, "name", t->name, sizeof t->name);
    copy(a, "color", t->color, sizeof t->color);
    copy(a, "eyes", t->eyes, sizeof t->eyes);
    copy(a, "accessory", t->accessory, sizeof t->accessory);
    copy(a, "noAi", t->no_ai, sizeof t->no_ai);
    const cJSON *g = cJSON_GetObjectItemCaseSensitive(a, "gradient");
    if (cJSON_GetArraySize(g) == 2) {
      t->top = hex_rgb(cJSON_GetArrayItem(g, 0));
      t->bottom = hex_rgb(cJSON_GetArrayItem(g, 1));
    }
    t->right_hand = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(a, "rightHand"));
    if (strcmp(t->id, keep) == 0) selected = agent_count;
    agent_count++;
  }
  os_give(lock);
  LOGI(TAG, "%d agentes; escolhido: %s", agent_count, agent_count ? agents[selected].name : "-");
}

static char reply_sticker[12];  // o humor da figurinha da resposta que chega (vazio: nenhuma)

static void reply_reset(void) {
  audio_stream_end(reply_stream);  // caiu no meio: toca o que chegou
  reply_stream = NULL;
  os_big_free(reply_pcm);
  free(reply_text);
  reply_pcm = NULL;
  reply_text = NULL;
  reply_len = reply_cap = 0;
  reply_sticker[0] = 0;
}

static void screen_request(void);

// Os atalhos do `ready` (só com "shortcuts" nas features do servidor; sem ela, -1: ele não os conhece).
static void take_shortcuts(const cJSON *o) {
  os_take(lock, OS_FOREVER);
  shortcut_count = -1;
  const cJSON *list = cJSON_GetObjectItemCaseSensitive(o, "shortcuts");
  if (link_server_has("shortcuts") && cJSON_IsArray(list)) {
    shortcut_count = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, list) {
      if (shortcut_count == LINK_MAX_SHORTCUTS) break;
      link_shortcut_t *sc = &shortcuts[shortcut_count];
      memset(sc, 0, sizeof *sc);
      const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "id"));
      const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "name"));
      if (!id || !id[0] || !name || strlen(id) >= sizeof sc->id) continue;
      strlcpy(sc->id, id, sizeof sc->id);
      copy_utf8(sc->name, sizeof sc->name, name);
      copy(it, "icon", sc->icon, sizeof sc->icon);
      copy(it, "color", sc->color, sizeof sc->color);
      shortcut_count++;
    }
  }
  os_give(lock);
}

// O texto do campo `key`, ou "" sem ele.
static const char *str_of(const cJSON *o, const char *key) {
  const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, key));
  return v ? v : "";
}

// Uma resposta à caixa de saída: vai à fila dela, não à da tela.
static void post_capture(const link_capture_t *c) { os_queue_send(captures, c, 100); }

static void on_text(const char *s) {
  cJSON *o = cJSON_Parse(s);
  if (!o) return;
  const char *type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "type"));
  if (!type) type = "";
  if (strcmp(type, "ready") == 0) {
    take_agents(cJSON_GetObjectItemCaseSensitive(o, "agents"), true);
    server_opus = false;
    cJSON *listen = cJSON_GetObjectItemCaseSensitive(o, "listen");
    cJSON *f;
    cJSON_ArrayForEach(f, listen) if (cJSON_IsString(f) && strcmp(f->valuestring, "opus") == 0) server_opus = true;
    server_features[0] = 0;
    cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(o, "features")) {
      if (!cJSON_IsString(f) || strlen(server_features) + strlen(f->valuestring) + 2 > sizeof server_features) continue;
      strcat(server_features, " ");
      strcat(server_features, f->valuestring);
    }
    if (server_features[0]) LOGI(TAG, "o servidor sabe:%s", server_features);
    take_shortcuts(o);
    take_tz(o);
    online = true;
    waiting_since = 0;
    last_error[0] = 0;
    send_select();
    if (link_server_has("notices")) send_prefs();  // o que os Ajustes dizem dos avisos, antes de eles chegarem
    post(LINK_ONLINE, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "org")));
  } else if (strcmp(type, "agents") == 0) {
    take_agents(cJSON_GetObjectItemCaseSensitive(o, "agents"), false);
    post(LINK_AGENTS, NULL);
  } else if (strcmp(type, "sent") == 0) {
    // Com `id` (uma fala guardada) ou `rec` e `seq` (um pedaço do gravador): o servidor guardou, a caixa apaga.
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
    const char *rec = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "rec"));
    if (id || rec) {
      link_capture_t c = {.type = LINK_CAP_SENT};
      strlcpy(c.id, rec ? rec : id, sizeof c.id);
      c.seq = rec ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "seq")) : 0;
      post_capture(&c);
    }
    if (!rec && !id) post_from(LINK_SENT, o, NULL);
  } else if (strcmp(type, "heard") == 0) {
    post_from(LINK_HEARD, o, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text")));
  } else if (strcmp(type, "agent") == 0) {
    const char *state = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "state"));
    if (state && strcmp(state, "thinking") == 0) post_from(LINK_THINKING, o, NULL);
    else if (state && strcmp(state, "typing") == 0) post_from(LINK_TYPING, o, NULL);
    else post_from(LINK_IDLE, o, NULL);
  } else if (strcmp(type, "status") == 0) {
    post_from(LINK_STATUS, o, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text")));
  } else if (strcmp(type, "work") == 0) {
    post_from(LINK_WORK, o, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "title")));
  } else if (strcmp(type, "reply") == 0) {
    reply_reset();
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId"));
    strlcpy(reply_agent, agent ? agent : "", sizeof reply_agent);
    const char *kind = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "kind"));
    reply_ask = kind && strcmp(kind, "ask") == 0;
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    reply_text = strdup(text ? text : "");
    // Uma figurinha do agente (campo novo e opcional: sem ele, ou num servidor antigo, é só o texto).
    const char *sticker = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "sticker"));
    strlcpy(reply_sticker, sticker ? sticker : "", sizeof reply_sticker);
    double bytes = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "audio"));
    const char *format = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "format"));
    reply_opus = format && strcmp(format, "opus") == 0 && opus_ready();
    if (bytes < 0) {
      // Em fluxo: o texto vai já para a tela e a fala toca enquanto chega.
      double est_ms = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "estMs"));
      audio_stream_t *st = audio_stream_new(est_ms > 0 ? (size_t)(est_ms * AUDIO_RATE / 1000) : 0);
      link_event_t e = {.type = LINK_REPLY, .ask = reply_ask};
      strlcpy(e.agent, reply_agent, sizeof e.agent);
      strlcpy(e.sticker, reply_sticker, sizeof e.sticker);
      e.reply.text = reply_text;
      e.reply.stream = st;
      reply_text = NULL;
      reply_stream = st;
      if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
    } else if (bytes > 0) {
      reply_cap = bytes > REPLY_MAX_BYTES ? REPLY_MAX_BYTES : (size_t)bytes;
      reply_pcm = os_big_alloc(reply_cap);
      if (!reply_pcm) reply_cap = 0;
    }
  } else if (strcmp(type, "reply.end") == 0 && reply_stream) {
    audio_stream_end(reply_stream);
    reply_stream = NULL;
  } else if (strcmp(type, "reply.end") == 0) {
    link_event_t e = {.type = LINK_REPLY, .ask = reply_ask};
    strlcpy(e.agent, reply_agent, sizeof e.agent);
    strlcpy(e.sticker, reply_sticker, sizeof e.sticker);
    e.reply.text = reply_text;
    e.reply.pcm = (int16_t *)reply_pcm;
    e.reply.frames = reply_len / 2;
    reply_text = NULL;
    reply_pcm = NULL;
    reply_len = reply_cap = 0;
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "failed") == 0) {
    // O agente não conseguiu responder: o servidor diz por quê, nas palavras do app (sem IA, computador fora…).
    link_event_t e = {.type = LINK_REPLY, .failed = true};
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId"));
    const char *title = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "title"));
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    strlcpy(e.agent, agent ? agent : "", sizeof e.agent);
    strlcpy(e.text, title ? title : "Não respondeu", sizeof e.text);
    e.reply.text = strdup(text ? text : "");
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "last") == 0) {
    link_event_t e = {.type = LINK_LAST};
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId"));
    const char *heard = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "heard"));
    const char *reply = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "reply"));
    strlcpy(e.agent, agent ? agent : "", sizeof e.agent);
    strlcpy(e.text, heard ? heard : "", sizeof e.text);
    e.reply.text = strdup(reply ? reply : "");
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "decision") == 0) {
    link_event_t e = {.type = LINK_DECISION};
    const char *v;
#define FIELD(name, dst)                                                         \
  v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, name));           \
  strlcpy(dst, v ? v : "", sizeof dst);
    FIELD("agentId", e.agent);
    FIELD("id", e.id);
    FIELD("title", e.text);
    FIELD("yes", e.yes);
    FIELD("no", e.no);
#undef FIELD
    v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "detail"));
    e.reply.text = strdup(v ? v : "");
    e.dec = take_decision(o);
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "decided") == 0) {
    link_event_t e = {.type = LINK_DECIDED};
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    strlcpy(e.id, id ? id : "", sizeof e.id);
    strlcpy(e.text, text ? text : "", sizeof e.text);
    e.live = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "ok"));
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "screen") == 0) {
    screen_request();
  } else if (strcmp(type, "update") == 0) {
    const char *version = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "version"));
    post(LINK_UPDATE, version ? version : "");
  } else if (strcmp(type, "offer") == 0) {
    // O servidor avisa ao conectar e assim que sai uma versão nova: a instalação continua sendo da pessoa.
    link_event_t e = {.type = LINK_OFFER};
    const char *version = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "version"));
    strlcpy(e.text, version ? version : "", sizeof e.text);
    e.live = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "important"));
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "find") == 0) {
    // "Encontrar dispositivo": soa até a pessoa achar. `who` é o primeiro nome de quem pede, `seconds` o limite.
    link_event_t e = {.type = LINK_FIND, .next_s = 0};
    const char *who = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "who"));
    const cJSON *seconds = cJSON_GetObjectItemCaseSensitive(o, "seconds");
    strlcpy(e.text, who ? who : "", sizeof e.text);
    if (cJSON_IsNumber(seconds)) e.next_s = (int)seconds->valuedouble;
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "find.stop") == 0) {
    post(LINK_FIND_STOP, NULL);
  } else if (strcmp(type, "reminder") == 0) {
    link_event_t e = {.type = LINK_REMINDER, .rem = take_reminder(o)};
    if (!e.rem) LOGW(TAG, "lembrete que não deu para ler");
    else if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "view") == 0) {
    // A tela vai inteira para quem a guarda e desenha (views.c): aqui só a cópia, fora da RAM interna.
    link_event_t e = {.type = LINK_VIEW};
    size_t len = strlen(s) + 1;
    copy(o, "agentId", e.agent, sizeof e.agent);
    copy(o, "id", e.id, sizeof e.id);
    if ((e.view = os_big_alloc(len))) memcpy(e.view, s, len);
    if (!e.view || !e.id[0]) {
      LOGW(TAG, "tela de agente que não deu para ler");
      link_event_free(&e);
    } else if (os_queue_send(events, &e, 100) != true) {
      link_event_free(&e);
    }
  } else if (strcmp(type, "view.close") == 0) {
    link_event_t e = {.type = LINK_VIEW_CLOSE};
    copy(o, "id", e.id, sizeof e.id);
    if (e.id[0]) os_queue_send(events, &e, 100);
  } else if (strcmp(type, "notice") == 0) {
    link_event_t e = {.type = LINK_NOTICE, .notice = take_notice(o)};
    if (!e.notice) LOGW(TAG, "aviso que não deu para ler");
    else if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "call.ready") == 0) {
    post_from(LINK_CALL_READY, o, NULL);
  } else if (strcmp(type, "call.end") == 0) {
    // O servidor encerrou: o motivo em palavras (o agente se despediu, ou não pode atender), e quem foi.
    link_event_t e = {.type = LINK_CALL_END};
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId"));
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    const char *by = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "by"));
    strlcpy(e.agent, agent ? agent : "", sizeof e.agent);
    copy_utf8(e.text, sizeof e.text, text ? text : "");
    e.live = by && strcmp(by, "agent") == 0;
    in_call = false;
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "rec.state") == 0) {
    link_capture_t c = {.type = LINK_CAP_REC_STATE};
    copy(o, "id", c.id, sizeof c.id);
    copy(o, "state", c.state, sizeof c.state);
    copy_utf8(c.text, sizeof c.text, str_of(o, "why"));
    post_capture(&c);
  } else if (strcmp(type, "rec.done") == 0) {
    // A ata de uma gravação ficou pronta: o título na tela, o resumo para ler.
    link_event_t e = {.type = LINK_REC_DONE};
    copy(o, "id", e.id, sizeof e.id);
    copy_utf8(e.text, sizeof e.text, str_of(o, "title"));
    const char *summary = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "summary"));
    e.reply.text = strdup(summary ? summary : "");
    if (os_queue_send(events, &e, 100) != true) link_event_free(&e);
  } else if (strcmp(type, "error") == 0) {
    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "code"));
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
    if (code && strcmp(code, "unauthorized") == 0) post(LINK_UNAUTHORIZED, NULL);
    else if (code && strcmp(code, "voice_refused") == 0 && id) {  // uma fala guardada que o servidor não aceitou
      link_capture_t c = {.type = LINK_CAP_REFUSED};
      strlcpy(c.id, id, sizeof c.id);
      c.retry = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "retry"));
      copy_utf8(c.text, sizeof c.text, str_of(o, "message"));
      post_capture(&c);
    } else post(LINK_ERROR, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "message")));
  }
  cJSON_Delete(o);
}

static void on_event(const ws_event_t *d) {
  switch (d->kind) {
    case WS_OPEN: {
      LOGI(TAG, "conectado; apresentando o Charm");
      server_pairing_t p;
      server_pairing(&p);
      cJSON *o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "type", "hello");
      cJSON_AddStringToObject(o, "token", p.token);
      cJSON_AddStringToObject(o, "firmware", CHARM_FIRMWARE);
      cJSON_AddStringToObject(o, "model", board()->title);
      cJSON_AddStringToObject(o, "board", board()->name);  // o servidor só oferece o firmware desta placa
      cJSON_AddBoolToObject(o, "speak", speak_on);
      cJSON_AddBoolToObject(o, "stream", true);  // toca a fala enquanto chega
      cJSON *formats = cJSON_AddArrayToObject(o, "formats");  // a fala pode vir em Opus (um décimo do PCM)
      cJSON_AddItemToArray(formats, cJSON_CreateString("pcm16"));
      cJSON_AddItemToArray(formats, cJSON_CreateString("opus"));
      cJSON *features = cJSON_AddArrayToObject(o, "features");  // o que este firmware sabe além do básico
      cJSON_AddItemToArray(features, cJSON_CreateString("find"));  // Encontrar dispositivo
      cJSON_AddItemToArray(features, cJSON_CreateString("decisions2"));  // pedidos com corpo, opções, miniatura…
      cJSON_AddItemToArray(features, cJSON_CreateString("steps"));  // respostas rápidas: várias perguntas em sequência
      cJSON_AddItemToArray(features, cJSON_CreateString("reminder"));  // lembretes que os agentes marcam
      cJSON_AddItemToArray(features, cJSON_CreateString("call"));  // ligação: turnos falados sem segurar botão
      cJSON_AddItemToArray(features, cJSON_CreateString("shortcuts"));  // atalhos de anotar no menu
      cJSON_AddItemToArray(features, cJSON_CreateString("queue"));  // a fala dita sem internet vai depois
      cJSON_AddItemToArray(features, cJSON_CreateString("rec"));  // o gravador de conversas
      cJSON_AddItemToArray(features, cJSON_CreateString("views"));  // telas que os agentes mostram (o Mural)
      cJSON_AddItemToArray(features, cJSON_CreateString("notices"));  // avisos dos agentes, com os Ajustes no `prefs`
      cJSON_AddItemToArray(features, cJSON_CreateString("focus"));  // o modo foco segura os avisos e os pedidos
      cJSON_AddItemToArray(features, cJSON_CreateString("places"));  // lembretes de lugar e os eventos de chegada
      send_json(o);
      break;
    }
    case WS_CLOSED:
      in_call = false;  // a ligação não sobrevive à conexão: quem liga vê LINK_OFFLINE
      if (online) post(LINK_OFFLINE, NULL), ws_drops++;
      if (online || !waiting_since) waiting_since = os_us();
      online = false;
      reply_reset();
      break;
    case WS_DATA:
      if (d->op == WS_OP_CLOSE && d->len >= 2) {  // fechamento: 4401 = Charm removido
        int code = (d->data[0] << 8) | d->data[1];
        LOGW(TAG, "servidor fechou: %d", code);
        if (code == 4401) post(LINK_UNAUTHORIZED, NULL);
      } else if (d->op == WS_OP_TEXT || (d->op == WS_OP_CONT && text_len)) {
        if (d->offset == 0) text_len = 0;
        if (text_len + d->len < TEXT_MAX) {
          memcpy(text_buf + text_len, d->data, d->len);
          text_len += d->len;
        }
        if (d->offset + d->len >= d->total) {
          text_buf[text_len] = 0;
          on_text(text_buf);
          text_len = 0;
        }
      } else if (d->op == WS_OP_BINARY && reply_stream) {  // a fala em fluxo
        // Uma mensagem binária pequena chega inteira; um pacote Opus nunca passa de 1500 bytes.
        if (reply_opus) {
          if (d->offset == 0 && d->len == d->total) opus_feed(d->data, d->len);
        } else {
          audio_stream_write(reply_stream, d->data, d->len);
        }
      } else if (d->op == WS_OP_BINARY && reply_pcm) {  // áudio da resposta
        size_t n = d->len;
        if (reply_len + n > reply_cap) n = reply_cap - reply_len;
        memcpy(reply_pcm + reply_len, d->data, n);
        reply_len += n;
      }
      break;
    case WS_ERROR:
      LOGW(TAG, "erro na conexão");
      if (d->status)
        snprintf(last_error, sizeof last_error, "O servidor recusou (%d)", d->status);
      else
        strlcpy(last_error, "Servidor fora de alcance", sizeof last_error);
      break;
  }
}

void link_start(void) {
  if (started) return;
  if (!lock) {
    lock = os_mutex_new();
    send_lock = os_mutex_new();
    events = os_queue_new(16, sizeof(link_event_t));
    captures = os_queue_new(8, sizeof(link_capture_t));
    text_buf = os_big_alloc(TEXT_MAX + 1);
  }
  char base[160], uri[200];
  config_server(base, sizeof base);
  // http → ws, https → wss
  snprintf(uri, sizeof uri, "ws%s%s", base + 4, PATH);
  LOGI(TAG, "conectando em %s", uri);
  ws_config_t c = {
      .url = uri,
      .agent = "agentes-charm/" CHARM_FIRMWARE,
      .buffer = SEND_CHUNK + 256,
      .task_stack = 16384,  // o Opus decodifica nesta tarefa
      .reconnect_ms = 5000,
      .timeout_ms = 15000,
      .ping_s = 20,
      .pong_timeout_s = 60,
  };
  waiting_since = os_us();
  started = ws_open(&c, on_event);
}

void link_stop(void) {
  if (!started) return;
  ws_close();
  started = false;
  online = false;
  waiting_since = 0;
}

bool link_online(void) { return online; }

int64_t link_waiting_ms(void) { return waiting_since ? (os_us() - waiting_since) / 1000 : 0; }

const char *link_last_error(void) { return last_error; }

bool link_wait(link_event_t *out, int ms) {
  return events && os_queue_recv(events, out, ms);
}

void link_event_free(link_event_t *e) {
  free(e->reply.text);
  os_big_free(e->dec);
  e->dec = NULL;
  os_big_free(e->rem);
  e->rem = NULL;
  os_big_free(e->view);
  e->view = NULL;
  os_big_free(e->notice);
  e->notice = NULL;
  os_big_free(e->reply.pcm);
  audio_stream_release(e->reply.stream);
  e->reply.stream = NULL;
  e->reply.text = NULL;
  e->reply.pcm = NULL;
}

int link_agents(agent_t *out, int max) {
  if (!lock) return 0;
  os_take(lock, OS_FOREVER);
  int n = agent_count < max ? agent_count : max;
  memcpy(out, agents, n * sizeof(agent_t));
  os_give(lock);
  return n;
}

int link_selected(void) { return selected; }

int link_agent_index(const char *id) {
  if (!lock || !id || !id[0]) return -1;
  int found = -1;
  os_take(lock, OS_FOREVER);
  for (int i = 0; i < agent_count; i++)
    if (strcmp(agents[i].id, id) == 0) found = i;
  os_give(lock);
  return found;
}

void link_select(int index) {
  if (!lock) return;
  os_take(lock, OS_FOREVER);
  if (index < 0 || index >= agent_count) {
    os_give(lock);
    return;
  }
  selected = index;
  char id[40];
  strlcpy(id, agents[index].id, sizeof id);
  os_give(lock);
  save_agent(id);
  send_select();
}

// Print da tela pedido pelo servidor: numa tarefa curta, para não prender a conexão; nada roda sem pedido.
static volatile bool shooting;
static void screen_task(void *arg) {
  const screen_t *scr = screen();
  const size_t total = (size_t)scr->w * scr->h * sizeof(uint16_t);
  uint16_t *shot = os_big_alloc(total);
  bool asleep = false;
  bool ok = shot && display_snapshot(shot, &asleep);
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "screen");
  if (!ok) {
    cJSON_AddStringToObject(o, "error", shot ? "no_frame" : "no_memory");
    send_json(o);
  } else {
    cJSON_AddNumberToObject(o, "w", scr->w);
    cJSON_AddNumberToObject(o, "h", scr->h);
    cJSON_AddStringToObject(o, "format", "rgb565be");
    cJSON_AddNumberToObject(o, "bytes", (double)total);
    cJSON_AddBoolToObject(o, "asleep", asleep);
    os_take(send_lock, OS_FOREVER);
    send_json(o);
    const uint8_t *bytes = (const uint8_t *)shot;
    for (size_t at = 0; at < total && online; at += SEND_CHUNK) {
      size_t n = total - at < SEND_CHUNK ? total - at : SEND_CHUNK;
      if (ws_send_bin(bytes + at, n, 5000) < 0) break;
    }
    os_give(send_lock);
  }
  os_big_free(shot);
  shooting = false;
  os_task_exit();
}

static void screen_request(void) {
  if (shooting || !send_lock) return;
  shooting = true;
  if (!os_task_start(screen_task, "print", 4096, 3, NULL, 0)) shooting = false;
}

// A fala em Opus: pacotes de 40 ms a 24 kbps, um décimo do PCM (256 kbps). O codificador usa bastante pilha
// (alloca), então roda numa tarefa própria com a pilha na PSRAM, e cada pacote sai assim que fica pronto.
#define TALK_FRAME (AUDIO_RATE * 40 / 1000)
#define TALK_STACK TALK_STREAM_STACK
static OpusEncoder *talk_enc;
static struct {
  const int16_t *pcm;
  size_t frames;
  bool ok;
  os_lock_t done;
  bool (*sink)(const uint8_t *packet, size_t len, void *ctx);  // para onde vai cada pacote
  void *ctx;
} talk_job;

static bool sink_ws(const uint8_t *packet, size_t len, void *ctx) {
  (void)ctx;
  return ws_send_bin(packet, len, 5000) >= 0;
}

static bool talk_encoder_ready(void) {
  if (talk_enc) return opus_encoder_ctl(talk_enc, OPUS_RESET_STATE) == OPUS_OK;
  talk_enc = os_big_alloc(opus_encoder_get_size(1));
  if (talk_enc && opus_encoder_init(talk_enc, AUDIO_RATE, 1, OPUS_APPLICATION_VOIP) == OPUS_OK) {
    opus_encoder_ctl(talk_enc, OPUS_SET_BITRATE(24000));
    opus_encoder_ctl(talk_enc, OPUS_SET_COMPLEXITY(3));
    opus_encoder_ctl(talk_enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    return true;
  }
  os_big_free(talk_enc);
  talk_enc = NULL;
  return false;
}

static void talk_opus_task(void *arg) {
  BIG_STATIC static int16_t frame[TALK_FRAME];
  BIG_STATIC static uint8_t packet[400];
  int64_t t0 = os_us();
  size_t sent = 0;
  talk_job.ok = true;
  for (size_t at = 0; at < talk_job.frames && talk_job.ok; at += TALK_FRAME) {
    size_t n = talk_job.frames - at < TALK_FRAME ? talk_job.frames - at : TALK_FRAME;
    memset(frame, 0, sizeof frame);
    memcpy(frame, talk_job.pcm + at, n * 2);
    int len = opus_encode(talk_enc, frame, TALK_FRAME, packet, sizeof packet);
    if (len <= 0 || !talk_job.sink(packet, (size_t)len, talk_job.ctx))
      talk_job.ok = false;
    else
      sent += (size_t)len;
  }
  LOGI(TAG, "fala em Opus: %u bytes em vez de %u, %lld ms", (unsigned)sent, (unsigned)(talk_job.frames * 2),
           (long long)((os_us() - t0) / 1000));
  os_give(talk_job.done);
  os_task_exit();
}

static bool talk_opus(const int16_t *pcm, size_t frames, bool (*sink)(const uint8_t *, size_t, void *), void *ctx) {
  if (!talk_job.done) talk_job.done = os_signal_new();
  talk_job.sink = sink;
  talk_job.ctx = ctx;
  talk_job.pcm = pcm;
  talk_job.frames = frames;
  talk_job.ok = false;
  if (!os_task_start(talk_opus_task, "fala", TALK_STACK, 5, NULL, OS_TASK_BIG_STACK | OS_TASK_CORE1))
    return false;
  os_take(talk_job.done, OS_FOREVER);
  return talk_job.ok;
}

void link_talk_begin(void) {
  if (!online) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.begin");
  send_json(o);
}

bool link_talk(const int16_t *pcm, size_t frames, const char *app) {
  if (!online) return false;
  os_take(send_lock, OS_FOREVER);
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.start");
  if (app) cJSON_AddStringToObject(o, "app", app);
  bool opus_up = server_opus && talk_encoder_ready();
  if (opus_up) cJSON_AddStringToObject(o, "format", "opus");
  send_json(o);
  if (opus_up) {
    bool ok = talk_opus(pcm, frames, sink_ws, NULL);
    o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "type", ok ? "talk.end" : "talk.cancel");
    send_json(o);
    os_give(send_lock);
    return ok;
  }
  const uint8_t *bytes = (const uint8_t *)pcm;
  size_t total = frames * 2;
  for (size_t at = 0; at < total; at += SEND_CHUNK) {
    size_t n = total - at < SEND_CHUNK ? total - at : SEND_CHUNK;
    if (ws_send_bin(bytes + at, n, 5000) < 0) {
      o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "type", "talk.cancel");
      send_json(o);
      os_give(send_lock);
      return false;
    }
  }
  o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.end");
  send_json(o);
  os_give(send_lock);
  return true;
}

bool link_encode(const int16_t *pcm, size_t frames, bool (*sink)(const uint8_t *, size_t, void *), void *ctx) {
  os_take(send_lock, OS_FOREVER);  // o codificador é o mesmo da fala enviada
  bool ok = talk_encoder_ready() && talk_opus(pcm, frames, sink, ctx);
  os_give(send_lock);
  return ok;
}

// ---- O que a caixa de saída manda ----

static bool relay_open, relay_ok;
static char relay_restore[40];  // o agente escolhido antes de uma fala guardada para outro

bool link_relay_begin(const char *fields, const char *agent) {
  if (!online || !server_opus || relay_open) return false;
  cJSON *o = cJSON_Parse(fields ? fields : "{}");
  if (!cJSON_IsObject(o)) {
    cJSON_Delete(o);
    return false;
  }
  os_take(send_lock, OS_FOREVER);
  relay_restore[0] = 0;
  os_take(lock, OS_FOREVER);
  const char *now = selected >= 0 && selected < agent_count ? agents[selected].id : "";
  if (agent && agent[0] && strcmp(agent, now) != 0) strlcpy(relay_restore, now, sizeof relay_restore);
  os_give(lock);
  if (relay_restore[0]) {  // a fala vai para quem a pessoa escolheu quando falou
    cJSON *sel = cJSON_CreateObject();
    cJSON_AddStringToObject(sel, "type", "select");
    cJSON_AddStringToObject(sel, "agentId", agent);
    send_json(sel);
  }
  cJSON_DeleteItemFromObjectCaseSensitive(o, "type");
  cJSON_DeleteItemFromObjectCaseSensitive(o, "format");
  cJSON_AddStringToObject(o, "type", "talk.start");
  cJSON_AddStringToObject(o, "format", "opus");
  relay_open = relay_ok = send_json(o);
  if (!relay_ok) os_give(send_lock);
  return relay_ok;
}

bool link_relay_packet(const uint8_t *data, size_t len) {
  if (!relay_open || !relay_ok) return false;
  if (!online || ws_send_bin(data, len, 5000) < 0) relay_ok = false;
  return relay_ok;
}

bool link_relay_end(bool send) {
  if (!relay_open) return false;
  bool ok = send && relay_ok && online;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", ok ? "talk.end" : "talk.cancel");
  if (!send_json(o)) ok = false;
  if (relay_restore[0]) {
    cJSON *sel = cJSON_CreateObject();
    cJSON_AddStringToObject(sel, "type", "select");
    cJSON_AddStringToObject(sel, "agentId", relay_restore);
    send_json(sel);
  }
  relay_open = false;
  os_give(send_lock);
  return ok;
}

bool link_send_frame(const char *json) {
  if (!online) return false;
  cJSON *o = cJSON_Parse(json);
  if (!cJSON_IsObject(o)) {
    cJSON_Delete(o);
    return false;
  }
  return send_json(o);
}

bool link_capture_wait(link_capture_t *out) { return captures && os_queue_recv(captures, out, 0); }

int link_shortcuts(link_shortcut_t *out, int max) {
  os_take(lock, OS_FOREVER);
  int n = shortcut_count < max ? shortcut_count : max;
  if (n > 0) memcpy(out, shortcuts, (size_t)n * sizeof *out);
  os_give(lock);
  return n;
}

// ---- A ligação ----

bool link_call_start(void) {
  if (!online || !link_server_has("call") || selected < 0 || selected >= agent_count) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "call.start");
  os_take(lock, OS_FOREVER);
  cJSON_AddStringToObject(o, "agentId", agents[selected].id);
  os_give(lock);
  in_call = true;
  if (send_json(o)) return true;
  in_call = false;
  return false;
}

void link_call_end(const char *why) {
  bool was = in_call;
  in_call = false;
  if (!online || !was) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "call.end");
  cJSON_AddStringToObject(o, "reason", why);
  send_json(o);
}

void link_interrupt(void) {
  if (!online) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.interrupt");
  send_json(o);
}

// A fala em fluxo: o pacote de 40 ms vai assim que completa. O codificador é o mesmo da fala gravada (uma de cada
// vez); o tempo de codificar fica no registro ao fim, para medir a CPU na placa.
static struct {
  bool open, opus, ok;
  size_t have;  // amostras esperando completar um pacote
  int packets;
  size_t bytes, frames;
  int64_t encode_us, t0;
} stream;
BIG_STATIC static int16_t stream_frame[TALK_FRAME];
BIG_STATIC static uint8_t stream_packet[400];

static bool stream_send_frame(void) {
  int64_t t = os_us();
  int len = opus_encode(talk_enc, stream_frame, TALK_FRAME, stream_packet, sizeof stream_packet);
  stream.encode_us += os_us() - t;
  if (len <= 0 || ws_send_bin(stream_packet, (size_t)len, 5000) < 0) return false;
  stream.packets++;
  stream.bytes += (size_t)len;
  return true;
}

bool link_stream_begin(void) {
  if (!online || !in_call || stream.open) return false;
  os_take(send_lock, OS_FOREVER);
  if (!online || !in_call) {
    os_give(send_lock);
    return false;
  }
  memset(&stream, 0, sizeof stream);
  stream.open = stream.ok = true;
  stream.opus = server_opus && talk_encoder_ready();
  stream.t0 = os_us();
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.start");
  cJSON_AddBoolToObject(o, "call", true);
  if (stream.opus) cJSON_AddStringToObject(o, "format", "opus");
  if (send_json(o)) return true;
  stream.open = false;
  os_give(send_lock);
  return false;
}

bool link_stream_write(const int16_t *pcm, size_t frames) {
  if (!stream.open || !stream.ok || !in_call) return false;
  stream.frames += frames;
  if (!stream.opus) {  // um servidor sem Opus: o PCM como chega
    if (ws_send_bin((const uint8_t *)pcm, frames * 2, 5000) < 0) stream.ok = false;
    else stream.bytes += frames * 2;
    return stream.ok;
  }
  while (frames > 0 && stream.ok) {
    size_t n = TALK_FRAME - stream.have < frames ? TALK_FRAME - stream.have : frames;
    memcpy(stream_frame + stream.have, pcm, n * 2);
    stream.have += n, pcm += n, frames -= n;
    if (stream.have == TALK_FRAME) {
      stream.have = 0;
      stream.ok = stream_send_frame();
    }
  }
  return stream.ok;
}

bool link_stream_end(bool send) {
  if (!stream.open) return false;
  if (send && stream.ok && stream.opus && stream.have) {  // o último pacote, completado com silêncio
    memset(stream_frame + stream.have, 0, (TALK_FRAME - stream.have) * 2);
    stream.ok = stream_send_frame();
  }
  bool ok = send && stream.ok && in_call;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", ok ? "talk.end" : "talk.cancel");
  if (!send_json(o)) ok = false;
  stream.open = false;
  os_give(send_lock);
  int64_t audio_ms = (int64_t)stream.frames * 1000 / AUDIO_RATE;
  if (stream.opus)
    LOGI(TAG, "fala em Opus ao vivo: %d pacotes, %u bytes em vez de %u, %lld ms de fala; codificar: %lld ms no total, "
         "%lld µs por pacote de 40 ms (%d%% de um núcleo)",
         stream.packets, (unsigned)stream.bytes, (unsigned)(stream.frames * 2), (long long)audio_ms,
         (long long)(stream.encode_us / 1000), (long long)(stream.packets ? stream.encode_us / stream.packets : 0),
         audio_ms ? (int)(stream.encode_us / 10 / audio_ms) : 0);
  else
    LOGI(TAG, "fala em PCM ao vivo: %u bytes, %lld ms de fala", (unsigned)stream.bytes, (long long)audio_ms);
  return ok;
}

static link_prefs_t prefs;

// O `prefs` inteiro: o que o servidor sabe ler dele.
static void send_prefs(void) {
  if (!online) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "prefs");
  cJSON_AddBoolToObject(o, "speak", speak_on);
  if (link_server_has("notices")) {
    static const char *const NOTICES[] = {"off", "urgent", "all"};
    cJSON_AddStringToObject(o, "notices", NOTICES[prefs.notices <= 2 ? prefs.notices : 0]);
    cJSON_AddBoolToObject(o, "focus", prefs.focus);
    cJSON_AddBoolToObject(o, "morning", prefs.morning);
  }
  if (link_server_has("places")) {
    cJSON *list = cJSON_AddArrayToObject(o, "places");
    for (int p = PLACE_NONE + 1; p < PLACE_COUNT; p++)
      if (prefs.places & (1u << p)) cJSON_AddItemToArray(list, cJSON_CreateString(place_key((place_t)p)));
  }
  send_json(o);
}

void link_set_speak(bool speak) {
  speak_on = speak;
  send_prefs();
}

void link_set_prefs(const link_prefs_t *p) {
  bool same = memcmp(&prefs, p, sizeof prefs) == 0;
  prefs = *p;
  if (!same && link_server_has("notices")) send_prefs();
}

bool link_notice_seen(const char *id) {
  if (!online || !link_server_has("notices")) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "notice.seen");
  cJSON_AddStringToObject(o, "id", id);
  return send_json(o);
}

bool link_place_event(const char *place, bool arrived, int64_t at) {
  if (!online || !link_server_has("places")) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "event");
  cJSON_AddStringToObject(o, "kind", "place");
  cJSON_AddStringToObject(o, "place", place);
  cJSON_AddBoolToObject(o, "arrived", arrived);
  cJSON_AddNumberToObject(o, "at", (double)at);
  return send_json(o);
}

bool link_wake_event(int64_t at) {
  if (!online || !link_server_has("notices")) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "event");
  cJSON_AddStringToObject(o, "kind", "wake");
  cJSON_AddBoolToObject(o, "first", true);
  cJSON_AddNumberToObject(o, "at", (double)at);
  return send_json(o);
}

void link_last(int index) {
  if (!online || index < 0 || index >= agent_count) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "last");
  cJSON_AddStringToObject(o, "agentId", agents[index].id);
  send_json(o);
}

void link_stats(const int *values, const char *const *keys, int count) {
  if (!online) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "stats");
  for (int i = 0; i < count; i++) cJSON_AddNumberToObject(o, keys[i], values[i]);
  send_json(o);
}

int link_drops(void) { return ws_drops; }

void link_update_status(const char *state, const char *text) {
  if (!online) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "update.status");
  cJSON_AddStringToObject(o, "state", state);
  cJSON_AddStringToObject(o, "text", text ? text : "");
  send_json(o);
}

bool link_server_has(const char *feature) {
  size_t n = strlen(feature);
  for (const char *at = strstr(server_features, feature); at; at = strstr(at + 1, feature))
    if (at[-1] == ' ' && (at[n] == ' ' || at[n] == 0)) return true;  // a palavra inteira (sempre há um espaço antes)
  return false;
}

bool link_server_tz(char *zone, size_t zone_size, char *posix, size_t posix_size) {
  if (!server_posix[0]) return false;
  strlcpy(zone, server_zone, zone_size);
  strlcpy(posix, server_posix, posix_size);
  return true;
}

bool link_reminder_answer(const char *id, const char *answer, int64_t at, const char *why) {
  if (!online) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "reminder.answer");
  cJSON_AddStringToObject(o, "id", id);
  cJSON_AddStringToObject(o, "answer", answer);
  if (at) {
    char iso[24];
    time_t t = (time_t)at;
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(iso, sizeof iso, "%Y-%m-%dT%H:%M:%SZ", &tm);
    cJSON_AddStringToObject(o, "at", iso);
  }
  if (why) cJSON_AddStringToObject(o, "why", why);
  send_json(o);
  return true;
}

bool link_note(const char *app, const char *text) {
  if (!online || !link_server_has("note") || selected < 0 || selected >= agent_count) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "note");
  cJSON_AddStringToObject(o, "agentId", agents[selected].id);
  cJSON_AddStringToObject(o, "app", app);
  cJSON_AddStringToObject(o, "text", text);
  send_json(o);
  return true;
}

bool link_view_done(const char *id, const char *const *items, const bool *done, int count, int step) {
  if (!online || !link_server_has("views")) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "view.done");
  cJSON_AddStringToObject(o, "id", id);
  cJSON *changes = cJSON_AddArrayToObject(o, "changes");
  for (int k = 0; k < count; k++) {
    cJSON *c = cJSON_CreateObject();
    cJSON_AddStringToObject(c, "item", items[k]);
    cJSON_AddBoolToObject(c, "done", done[k]);
    cJSON_AddItemToArray(changes, c);
  }
  if (step >= 0) cJSON_AddNumberToObject(o, "step", step);
  return send_json(o);
}

void link_decide_steps(const char *id, const int *picks, int count) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "decide");
  cJSON_AddStringToObject(o, "id", id);
  cJSON_AddItemToObject(o, "choices", cJSON_CreateIntArray(picks, count));
  send_json(o);
}

bool link_find_status(const char *state, const char *by) {
  if (!online) return false;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "find.status");
  cJSON_AddStringToObject(o, "state", state);
  if (by) cJSON_AddStringToObject(o, "by", by);
  send_json(o);
  return true;
}

void link_decide(const char *id, link_answer_t answer, int choice) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "decide");
  cJSON_AddStringToObject(o, "id", id);
  if (answer == LINK_ANSWER_CHOICE) cJSON_AddNumberToObject(o, "choice", choice);
  else cJSON_AddStringToObject(o, "answer", answer == LINK_ANSWER_YES ? "yes" : answer == LINK_ANSWER_NO ? "no" : "seen");
  send_json(o);
}
