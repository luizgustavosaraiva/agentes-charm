#include "link.h"

#include "audio.h"
#include "opus.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "config.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "server.h"
#include "display.h"
#include "board.h"

static const char *TAG = "conversa";

#define PATH "/api/gadgets/connect"
#define TEXT_MAX (16 * 1024)
#define REPLY_MAX_BYTES (4 * 1024 * 1024)  // ~2 min de fala
#define SEND_CHUNK 4096

static esp_websocket_client_handle_t client;
static SemaphoreHandle_t lock;
static QueueHandle_t events;
static agent_t agents[LINK_MAX_AGENTS];
static int agent_count, selected;
static bool online;
static bool server_opus;  // o servidor lê a fala em Opus ("listen" no ready)
static SemaphoreHandle_t send_lock;  // binário de um envio por vez (fala gravada, print da tela)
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
static int16_t opus_pcm[AUDIO_RATE * 120 / 1000];  // o maior quadro do Opus (120 ms)

static bool opus_ready(void) {
  if (opus) return opus_decoder_ctl(opus, OPUS_RESET_STATE) == OPUS_OK;
  int size = opus_decoder_get_size(1);
  opus = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (opus && opus_decoder_init(opus, AUDIO_RATE, 1) == OPUS_OK) return true;
  heap_caps_free(opus);
  opus = NULL;
  ESP_LOGE(TAG, "sem decodificador Opus");
  return false;
}

static void opus_feed(const uint8_t *packet, size_t len) {
  int n = opus_decode(opus, packet, (opus_int32)len, opus_pcm, sizeof opus_pcm / sizeof *opus_pcm, 0);
  if (n < 0) {
    ESP_LOGW(TAG, "pacote Opus de %u bytes: %s", (unsigned)len, opus_strerror(n));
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
  xQueueSend(events, &e, 0);
}

static void post(link_event_type_t type, const char *text) { post_from(type, NULL, text); }

static void send_json(cJSON *obj) {
  char *s = cJSON_PrintUnformatted(obj);
  if (s && client && esp_websocket_client_is_connected(client))
    esp_websocket_client_send_text(client, s, (int)strlen(s), pdMS_TO_TICKS(5000));
  free(s);
  cJSON_Delete(obj);
}

static void copy(const cJSON *o, const char *key, char *out, size_t size) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
  strlcpy(out, cJSON_IsString(v) ? v->valuestring : "", size);
}

static uint32_t hex_rgb(const cJSON *v) {
  return cJSON_IsString(v) && v->valuestring[0] == '#' ? (uint32_t)strtoul(v->valuestring + 1, NULL, 16) : 0;
}

static void saved_agent(char *out, size_t size) {
  out[0] = 0;
  nvs_handle_t h;
  if (nvs_open("gadget", NVS_READONLY, &h) != ESP_OK) return;
  nvs_get_str(h, "agent", out, &size);
  nvs_close(h);
}

static void save_agent(const char *id) {
  nvs_handle_t h;
  if (nvs_open("gadget", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_str(h, "agent", id);
  nvs_commit(h);
  nvs_close(h);
}

static void send_select(void) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "select");
  xSemaphoreTake(lock, portMAX_DELAY);
  cJSON_AddStringToObject(o, "agentId", agent_count ? agents[selected].id : "");
  xSemaphoreGive(lock);
  send_json(o);
}

// Lista nova: mantém o escolhido pelo id (ou o salvo, no primeiro "ready"); senão, o primeiro (o braço direito).
static void take_agents(const cJSON *list, bool first) {
  char keep[40];
  xSemaphoreTake(lock, portMAX_DELAY);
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
  xSemaphoreGive(lock);
  ESP_LOGI(TAG, "%d agentes; escolhido: %s", agent_count, agent_count ? agents[selected].name : "-");
}

static void reply_reset(void) {
  audio_stream_end(reply_stream);  // caiu no meio: toca o que chegou
  reply_stream = NULL;
  heap_caps_free(reply_pcm);
  free(reply_text);
  reply_pcm = NULL;
  reply_text = NULL;
  reply_len = reply_cap = 0;
}

static void screen_request(void);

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
    online = true;
    waiting_since = 0;
    last_error[0] = 0;
    send_select();
    post(LINK_ONLINE, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "org")));
  } else if (strcmp(type, "agents") == 0) {
    take_agents(cJSON_GetObjectItemCaseSensitive(o, "agents"), false);
    post(LINK_AGENTS, NULL);
  } else if (strcmp(type, "sent") == 0) {
    post_from(LINK_SENT, o, NULL);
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
    double bytes = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "audio"));
    const char *format = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "format"));
    reply_opus = format && strcmp(format, "opus") == 0 && opus_ready();
    if (bytes < 0) {
      // Em fluxo: o texto vai já para a tela e a fala toca enquanto chega.
      double est_ms = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "estMs"));
      audio_stream_t *st = audio_stream_new(est_ms > 0 ? (size_t)(est_ms * AUDIO_RATE / 1000) : 0);
      link_event_t e = {.type = LINK_REPLY, .ask = reply_ask};
      strlcpy(e.agent, reply_agent, sizeof e.agent);
      e.reply.text = reply_text;
      e.reply.stream = st;
      reply_text = NULL;
      reply_stream = st;
      if (xQueueSend(events, &e, pdMS_TO_TICKS(100)) != pdTRUE) link_event_free(&e);
    } else if (bytes > 0) {
      reply_cap = bytes > REPLY_MAX_BYTES ? REPLY_MAX_BYTES : (size_t)bytes;
      reply_pcm = heap_caps_malloc(reply_cap, MALLOC_CAP_SPIRAM);
      if (!reply_pcm) reply_cap = 0;
    }
  } else if (strcmp(type, "reply.end") == 0 && reply_stream) {
    audio_stream_end(reply_stream);
    reply_stream = NULL;
  } else if (strcmp(type, "reply.end") == 0) {
    link_event_t e = {.type = LINK_REPLY, .ask = reply_ask};
    strlcpy(e.agent, reply_agent, sizeof e.agent);
    e.reply.text = reply_text;
    e.reply.pcm = (int16_t *)reply_pcm;
    e.reply.frames = reply_len / 2;
    reply_text = NULL;
    reply_pcm = NULL;
    reply_len = reply_cap = 0;
    if (xQueueSend(events, &e, pdMS_TO_TICKS(100)) != pdTRUE) link_event_free(&e);
  } else if (strcmp(type, "failed") == 0) {
    // O agente não conseguiu responder: o servidor diz por quê, nas palavras do app (sem IA, computador fora…).
    link_event_t e = {.type = LINK_REPLY, .failed = true};
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId"));
    const char *title = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "title"));
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    strlcpy(e.agent, agent ? agent : "", sizeof e.agent);
    strlcpy(e.text, title ? title : "Não respondeu", sizeof e.text);
    e.reply.text = strdup(text ? text : "");
    if (xQueueSend(events, &e, pdMS_TO_TICKS(100)) != pdTRUE) link_event_free(&e);
  } else if (strcmp(type, "last") == 0) {
    link_event_t e = {.type = LINK_LAST};
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "agentId"));
    const char *heard = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "heard"));
    const char *reply = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "reply"));
    strlcpy(e.agent, agent ? agent : "", sizeof e.agent);
    strlcpy(e.text, heard ? heard : "", sizeof e.text);
    e.reply.text = strdup(reply ? reply : "");
    if (xQueueSend(events, &e, pdMS_TO_TICKS(100)) != pdTRUE) link_event_free(&e);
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
    if (xQueueSend(events, &e, pdMS_TO_TICKS(100)) != pdTRUE) link_event_free(&e);
  } else if (strcmp(type, "decided") == 0) {
    link_event_t e = {.type = LINK_DECIDED};
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "id"));
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "text"));
    strlcpy(e.id, id ? id : "", sizeof e.id);
    strlcpy(e.text, text ? text : "", sizeof e.text);
    e.live = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "ok"));
    if (xQueueSend(events, &e, pdMS_TO_TICKS(100)) != pdTRUE) link_event_free(&e);
  } else if (strcmp(type, "screen") == 0) {
    screen_request();
  } else if (strcmp(type, "update") == 0) {
    const char *version = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "version"));
    post(LINK_UPDATE, version ? version : "");
  } else if (strcmp(type, "error") == 0) {
    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "code"));
    if (code && strcmp(code, "unauthorized") == 0) post(LINK_UNAUTHORIZED, NULL);
    else post(LINK_ERROR, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "message")));
  }
  cJSON_Delete(o);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  esp_websocket_event_data_t *d = data;
  switch (id) {
    case WEBSOCKET_EVENT_CONNECTED: {
      ESP_LOGI(TAG, "conectado; apresentando o gadget");
      server_pairing_t p;
      server_pairing(&p);
      cJSON *o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "type", "hello");
      cJSON_AddStringToObject(o, "token", p.token);
      cJSON_AddStringToObject(o, "firmware", GADGET_FIRMWARE);
      cJSON_AddStringToObject(o, "model", GADGET_MODEL);
      cJSON_AddStringToObject(o, "board", BOARD_NAME);  // o servidor só oferece o firmware desta placa
      cJSON_AddBoolToObject(o, "speak", speak_on);
      cJSON_AddBoolToObject(o, "stream", true);  // toca a fala enquanto chega
      cJSON *formats = cJSON_AddArrayToObject(o, "formats");  // a fala pode vir em Opus (um décimo do PCM)
      cJSON_AddItemToArray(formats, cJSON_CreateString("pcm16"));
      cJSON_AddItemToArray(formats, cJSON_CreateString("opus"));
      send_json(o);
      break;
    }
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
      if (online) post(LINK_OFFLINE, NULL), ws_drops++;
      if (online || !waiting_since) waiting_since = esp_timer_get_time();
      online = false;
      reply_reset();
      break;
    case WEBSOCKET_EVENT_DATA:
      if (d->op_code == 0x08 && d->data_len >= 2) {  // fechamento: 4401 = gadget removido
        int code = ((uint8_t)d->data_ptr[0] << 8) | (uint8_t)d->data_ptr[1];
        ESP_LOGW(TAG, "servidor fechou: %d", code);
        if (code == 4401) post(LINK_UNAUTHORIZED, NULL);
      } else if (d->op_code == 0x01 || (d->op_code == 0x00 && text_len)) {
        if (d->payload_offset == 0) text_len = 0;
        if (text_len + d->data_len < TEXT_MAX) {
          memcpy(text_buf + text_len, d->data_ptr, d->data_len);
          text_len += d->data_len;
        }
        if (d->payload_offset + d->data_len >= d->payload_len) {
          text_buf[text_len] = 0;
          on_text(text_buf);
          text_len = 0;
        }
      } else if (d->op_code == 0x02 && reply_stream) {  // a fala em fluxo
        // Uma mensagem binária pequena chega inteira; um pacote Opus nunca passa de 1500 bytes.
        if (reply_opus) {
          if (d->payload_offset == 0 && d->data_len == d->payload_len) opus_feed((const uint8_t *)d->data_ptr, d->data_len);
        } else {
          audio_stream_write(reply_stream, (const uint8_t *)d->data_ptr, d->data_len);
        }
      } else if (d->op_code == 0x02 && reply_pcm) {  // áudio da resposta
        size_t n = d->data_len;
        if (reply_len + n > reply_cap) n = reply_cap - reply_len;
        memcpy(reply_pcm + reply_len, d->data_ptr, n);
        reply_len += n;
      }
      break;
    case WEBSOCKET_EVENT_ERROR:
      ESP_LOGW(TAG, "erro na conexão");
      if (d && d->error_handle.esp_ws_handshake_status_code)
        snprintf(last_error, sizeof last_error, "O servidor recusou (%d)", d->error_handle.esp_ws_handshake_status_code);
      else
        strlcpy(last_error, "Servidor fora de alcance", sizeof last_error);
      break;
  }
}

void link_start(void) {
  if (client) return;
  if (!lock) {
    lock = xSemaphoreCreateMutex();
    send_lock = xSemaphoreCreateMutex();
    events = xQueueCreate(16, sizeof(link_event_t));
    text_buf = heap_caps_malloc(TEXT_MAX + 1, MALLOC_CAP_SPIRAM);
  }
  char base[160], uri[200];
  config_server(base, sizeof base);
  // http → ws, https → wss
  snprintf(uri, sizeof uri, "ws%s%s", base + 4, PATH);
  ESP_LOGI(TAG, "conectando em %s", uri);
  esp_websocket_client_config_t c = {
      .uri = uri,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .buffer_size = SEND_CHUNK + 256,
      .task_stack = 16384,  // o Opus decodifica nesta tarefa
      .user_agent = "agentes-gadget/" GADGET_FIRMWARE,
      .reconnect_timeout_ms = 5000,
      .network_timeout_ms = 15000,
      .ping_interval_sec = 20,
      .pingpong_timeout_sec = 60,
  };
  client = esp_websocket_client_init(&c);
  waiting_since = esp_timer_get_time();
  esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, on_event, NULL);
  esp_websocket_client_start(client);
}

void link_stop(void) {
  if (!client) return;
  esp_websocket_client_stop(client);
  esp_websocket_client_destroy(client);
  client = NULL;
  online = false;
  waiting_since = 0;
}

bool link_online(void) { return online; }

int64_t link_waiting_ms(void) { return waiting_since ? (esp_timer_get_time() - waiting_since) / 1000 : 0; }

const char *link_last_error(void) { return last_error; }

bool link_wait(link_event_t *out, int ms) {
  return events && xQueueReceive(events, out, pdMS_TO_TICKS(ms)) == pdTRUE;
}

void link_event_free(link_event_t *e) {
  free(e->reply.text);
  heap_caps_free(e->reply.pcm);
  audio_stream_release(e->reply.stream);
  e->reply.stream = NULL;
  e->reply.text = NULL;
  e->reply.pcm = NULL;
}

int link_agents(agent_t *out, int max) {
  if (!lock) return 0;
  xSemaphoreTake(lock, portMAX_DELAY);
  int n = agent_count < max ? agent_count : max;
  memcpy(out, agents, n * sizeof(agent_t));
  xSemaphoreGive(lock);
  return n;
}

int link_selected(void) { return selected; }

int link_agent_index(const char *id) {
  if (!lock || !id || !id[0]) return -1;
  int found = -1;
  xSemaphoreTake(lock, portMAX_DELAY);
  for (int i = 0; i < agent_count; i++)
    if (strcmp(agents[i].id, id) == 0) found = i;
  xSemaphoreGive(lock);
  return found;
}

void link_select(int index) {
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (index < 0 || index >= agent_count) {
    xSemaphoreGive(lock);
    return;
  }
  selected = index;
  char id[40];
  strlcpy(id, agents[index].id, sizeof id);
  xSemaphoreGive(lock);
  save_agent(id);
  send_select();
}

// Print da tela pedido pelo servidor: numa tarefa curta, para não prender a conexão; nada roda sem pedido.
static volatile bool shooting;
static void screen_task(void *arg) {
  const size_t total = BOARD_LCD_W * BOARD_LCD_H * sizeof(uint16_t);
  uint16_t *shot = heap_caps_malloc(total, MALLOC_CAP_SPIRAM);
  bool asleep = false;
  bool ok = shot && display_snapshot(shot, &asleep);
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "screen");
  if (!ok) {
    cJSON_AddStringToObject(o, "error", shot ? "no_frame" : "no_memory");
    send_json(o);
  } else {
    cJSON_AddNumberToObject(o, "w", BOARD_LCD_W);
    cJSON_AddNumberToObject(o, "h", BOARD_LCD_H);
    cJSON_AddStringToObject(o, "format", "rgb565be");
    cJSON_AddNumberToObject(o, "bytes", (double)total);
    cJSON_AddBoolToObject(o, "asleep", asleep);
    xSemaphoreTake(send_lock, portMAX_DELAY);
    send_json(o);
    const uint8_t *bytes = (const uint8_t *)shot;
    for (size_t at = 0; at < total && online; at += SEND_CHUNK) {
      size_t n = total - at < SEND_CHUNK ? total - at : SEND_CHUNK;
      if (esp_websocket_client_send_bin(client, (const char *)bytes + at, (int)n, pdMS_TO_TICKS(5000)) < 0) break;
    }
    xSemaphoreGive(send_lock);
  }
  heap_caps_free(shot);
  shooting = false;
  vTaskDelete(NULL);
}

static void screen_request(void) {
  if (shooting || !send_lock) return;
  shooting = true;
  if (xTaskCreate(screen_task, "print", 4096, NULL, 3, NULL) != pdPASS) shooting = false;
}

// A fala em Opus: pacotes de 40 ms a 24 kbps, um décimo do PCM (256 kbps). O codificador usa bastante pilha
// (alloca), então roda numa tarefa própria com a pilha na PSRAM, e cada pacote sai assim que fica pronto.
#define TALK_FRAME (AUDIO_RATE * 40 / 1000)
#define TALK_STACK (48 * 1024)
static OpusEncoder *talk_enc;
static struct {
  const int16_t *pcm;
  size_t frames;
  bool ok;
  SemaphoreHandle_t done;
} talk_job;

static bool talk_encoder_ready(void) {
  if (talk_enc) return opus_encoder_ctl(talk_enc, OPUS_RESET_STATE) == OPUS_OK;
  talk_enc = heap_caps_malloc(opus_encoder_get_size(1), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (talk_enc && opus_encoder_init(talk_enc, AUDIO_RATE, 1, OPUS_APPLICATION_VOIP) == OPUS_OK) {
    opus_encoder_ctl(talk_enc, OPUS_SET_BITRATE(24000));
    opus_encoder_ctl(talk_enc, OPUS_SET_COMPLEXITY(3));
    opus_encoder_ctl(talk_enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    return true;
  }
  heap_caps_free(talk_enc);
  talk_enc = NULL;
  return false;
}

static void talk_opus_task(void *arg) {
  static int16_t frame[TALK_FRAME];
  static uint8_t packet[400];
  int64_t t0 = esp_timer_get_time();
  size_t sent = 0;
  talk_job.ok = true;
  for (size_t at = 0; at < talk_job.frames && talk_job.ok; at += TALK_FRAME) {
    size_t n = talk_job.frames - at < TALK_FRAME ? talk_job.frames - at : TALK_FRAME;
    memset(frame, 0, sizeof frame);
    memcpy(frame, talk_job.pcm + at, n * 2);
    int len = opus_encode(talk_enc, frame, TALK_FRAME, packet, sizeof packet);
    if (len <= 0 || esp_websocket_client_send_bin(client, (const char *)packet, len, pdMS_TO_TICKS(5000)) < 0)
      talk_job.ok = false;
    else
      sent += (size_t)len;
  }
  ESP_LOGI(TAG, "fala em Opus: %u bytes em vez de %u, %lld ms", (unsigned)sent, (unsigned)(talk_job.frames * 2),
           (long long)((esp_timer_get_time() - t0) / 1000));
  xSemaphoreGive(talk_job.done);
  vTaskDeleteWithCaps(NULL);
}

static bool talk_opus(const int16_t *pcm, size_t frames) {
  if (!talk_job.done) talk_job.done = xSemaphoreCreateBinary();
  talk_job.pcm = pcm;
  talk_job.frames = frames;
  talk_job.ok = false;
  if (xTaskCreatePinnedToCoreWithCaps(talk_opus_task, "fala", TALK_STACK, NULL, 5, NULL, 1,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
    return false;
  xSemaphoreTake(talk_job.done, portMAX_DELAY);
  return talk_job.ok;
}

bool link_talk(const int16_t *pcm, size_t frames) {
  if (!online) return false;
  xSemaphoreTake(send_lock, portMAX_DELAY);
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.start");
  bool opus_up = server_opus && talk_encoder_ready();
  if (opus_up) cJSON_AddStringToObject(o, "format", "opus");
  send_json(o);
  if (opus_up) {
    bool ok = talk_opus(pcm, frames);
    o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "type", ok ? "talk.end" : "talk.cancel");
    send_json(o);
    xSemaphoreGive(send_lock);
    return ok;
  }
  const uint8_t *bytes = (const uint8_t *)pcm;
  size_t total = frames * 2;
  for (size_t at = 0; at < total; at += SEND_CHUNK) {
    size_t n = total - at < SEND_CHUNK ? total - at : SEND_CHUNK;
    if (esp_websocket_client_send_bin(client, (const char *)bytes + at, (int)n, pdMS_TO_TICKS(5000)) < 0) {
      o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "type", "talk.cancel");
      send_json(o);
      xSemaphoreGive(send_lock);
      return false;
    }
  }
  o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "talk.end");
  send_json(o);
  xSemaphoreGive(send_lock);
  return true;
}

void link_set_speak(bool speak) {
  speak_on = speak;
  if (!online) return;
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "prefs");
  cJSON_AddBoolToObject(o, "speak", speak);
  send_json(o);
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

void link_decide(const char *id, bool yes) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "decide");
  cJSON_AddStringToObject(o, "id", id);
  cJSON_AddStringToObject(o, "answer", yes ? "yes" : "no");
  send_json(o);
}
