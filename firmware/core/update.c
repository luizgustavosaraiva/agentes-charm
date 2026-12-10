#include "update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "config.h"
#include "board_info.h"
#include "net.h"
#include "os.h"
#include "ota.h"
#include "sha256.h"
#include "server.h"

static const char *TAG = "atualização";

// "0.10.2" > "0.9.9": compara número a número.
static int compare(const char *a, const char *b) {
  while (*a || *b) {
    long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
    if (x != y) return x < y ? -1 : 1;
    if (*a == '.') a++;
    if (*b == '.') b++;
    if (!*a && !*b) break;
    if ((*a && *a != '.' && (*a < '0' || *a > '9')) || (*b && *b != '.' && (*b < '0' || *b > '9'))) break;
  }
  return 0;
}

// GET <servidor><path>?board=<placa> com o token do Charm.
static http_t open_get(const char *path, char *why, int why_size) {
  server_pairing_t p;
  server_pairing(&p);
  if (!p.token[0]) {
    snprintf(why, why_size, "Conecte o Charm ao agentes.chat");
    return NULL;
  }
  char url[224], auth[120];
  config_server(url, sizeof url - 80);
  strlcat(url, path, sizeof url);
  strlcat(url, "?board=", sizeof url);
  strlcat(url, board()->name, sizeof url);
  snprintf(auth, sizeof auth, "Bearer %s", p.token);
  const char *const headers[] = {"Authorization", auth, "User-Agent", "agentes-charm/" CHARM_FIRMWARE, NULL};
  http_t c = http_open(url, "GET", headers, NULL, 0, 15000);
  if (!c) snprintf(why, why_size, "Não consegui conectar ao servidor para baixar");
  return c;
}

update_check_t update_check(update_info_t *out, char *why, int why_size) {
  memset(out, 0, sizeof *out);
  http_t c = open_get("/api/gadgets/firmware", why, why_size);
  if (!c) return UPDATE_ERROR;
  int status = http_status(c);
  char body[512];
  http_read_all(c, body, sizeof body);
  http_close(c);
  if (status == 204) return UPDATE_NONE;
  if (status == 401) {
    snprintf(why, why_size, "O servidor não reconheceu o Charm");
    return UPDATE_ERROR;
  }
  if (status != 200) {
    snprintf(why, why_size, "O servidor respondeu %d", status);
    return UPDATE_ERROR;
  }
  cJSON *j = cJSON_Parse(body);
  const cJSON *v = cJSON_GetObjectItem(j, "version"), *s = cJSON_GetObjectItem(j, "sha256"),
              *z = cJSON_GetObjectItem(j, "size"), *t = cJSON_GetObjectItem(j, "notes");
  if (cJSON_IsString(v)) strlcpy(out->version, v->valuestring, sizeof out->version);
  if (cJSON_IsString(s)) strlcpy(out->sha256, s->valuestring, sizeof out->sha256);
  if (cJSON_IsString(t)) strlcpy(out->notes, t->valuestring, sizeof out->notes);
  out->size = cJSON_IsNumber(z) ? z->valueint : 0;
  cJSON_Delete(j);
  if (!out->version[0] || strlen(out->sha256) != 64 || out->size <= 0) {
    snprintf(why, why_size, "Resposta estranha do servidor");
    return UPDATE_ERROR;
  }
  LOGI(TAG, "servidor oferece %s (esta é %s)", out->version, CHARM_FIRMWARE);
  return compare(out->version, CHARM_FIRMWARE) > 0 ? UPDATE_AVAILABLE : UPDATE_NONE;
}

bool update_apply(const update_info_t *info, void (*progress)(int), char *why, int why_size) {
  http_t c = open_get("/api/gadgets/firmware/file", why, why_size);
  if (!c) return false;
  if (http_status(c) != 200) {
    snprintf(why, why_size, "O servidor respondeu %d", http_status(c));
    http_close(c);
    return false;
  }
  ota_t ota = ota_begin((size_t)info->size);
  if (!ota) {
    snprintf(why, why_size, "O firmware não cabe no Charm");
    http_close(c);
    return false;
  }
  sha256_t sha;
  sha256_init(&sha);
  BIG_STATIC static char buf[4096];  // o ESP-IDF grava na flash a partir da PSRAM, em pedaços
  int got = 0, shown = -1;
  bool ok = true;
  // O arquivo precisa dizer esta placa ("AGBOARD=<placa>\0"): o de outra deixaria o Charm sem tela nem som.
  // A busca atravessa os blocos: guarda o fim de cada um para achar o nome partido entre dois.
  char tag[64];
  snprintf(tag, sizeof tag, "AGBOARD=%s", board()->name);
  const int tag_len = (int)strlen(tag) + 1;  // com o \0: "waveshare-154" não casa com "waveshare-154-x"
  char tail[sizeof tag * 2] = {0};
  int tail_len = 0;
  bool ours = false;
  while (got < info->size) {
    int n = http_read(c, buf, sizeof buf);
    if (n <= 0) {
      snprintf(why, why_size, "A conexão caiu no meio (%d%%)", got * 100 / info->size);
      ok = false;
      break;
    }
    sha256_update(&sha, buf, (size_t)n);
    if (!ours) {
      // A emenda do bloco anterior com o começo deste, e depois o bloco inteiro.
      char seam[sizeof tail + sizeof tag];
      int head = n < tag_len ? n : tag_len;
      memcpy(seam, tail, tail_len);
      memcpy(seam + tail_len, buf, head);
      ours = memmem(seam, tail_len + head, tag, tag_len) || memmem(buf, n, tag, tag_len);
      tail_len = n < tag_len ? n : tag_len - 1;
      memcpy(tail, buf + n - tail_len, tail_len);
    }
    if (!ota_write(ota, buf, (size_t)n)) {
      snprintf(why, why_size, "Erro ao gravar o firmware");
      ok = false;
      break;
    }
    got += n;
    int pct = got * 100 / info->size;
    if (pct != shown && progress) progress(shown = pct);
  }
  http_close(c);
  uint8_t digest[32];
  sha256_finish(&sha, digest);
  if (ok && !ours) {
    snprintf(why, why_size, "Firmware de outra placa: nada foi trocado");
    ok = false;
  }
  if (ok) {
    char hex[65];
    for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", digest[i]);
    if (strcmp(hex, info->sha256) != 0) {
      snprintf(why, why_size, "O arquivo chegou diferente: nada foi trocado");
      ok = false;
    }
  }
  if (!ok) {
    ota_abort(ota);
    return false;
  }
  if (!ota_finish(ota)) {
    snprintf(why, why_size, "O firmware não passou na verificação");
    return false;
  }
  LOGI(TAG, "%s gravado; reiniciando", info->version);
  os_delay_ms(800);
  os_restart();
  return true;
}

static char pending[24];
static bool (*is_online)(void);

const char *update_pending(void) { return pending[0] ? pending : NULL; }

void update_offered(const char *version) {
  if (version && version[0] && strcmp(version, CHARM_FIRMWARE) != 0) strlcpy(pending, version, sizeof pending);
}

// A checagem de fundo dura segundos a cada 6 horas: a tarefa (12 KB de RAM interna, pois lê a flash e abre HTTPS)
// existe só enquanto checa. Antes ela ficava parada o tempo todo, segurando a pilha.
static volatile bool checking;
static int64_t next_check_us;

static void check_task(void *arg) {
  update_info_t info;
  char why[96];
  update_check_t r = update_check(&info, why, sizeof why);
  if (r == UPDATE_AVAILABLE) strlcpy(pending, info.version, sizeof pending);
  else if (r == UPDATE_NONE) pending[0] = 0;
  // Deu erro: tenta de novo em 30 min, não em 6 horas.
  next_check_us = os_us() + (r == UPDATE_ERROR ? 30LL * 60 : 6LL * 3600) * 1000000;
  checking = false;
  os_task_exit();
}

void update_watch(bool (*online)(void)) {
  is_online = online;
  next_check_us = os_us() + 20LL * 1000000;
}

void update_tick(void) {
  if (checking || !is_online || os_us() < next_check_us) return;
  if (!is_online()) {
    next_check_us = os_us() + 30LL * 1000000;
    return;
  }
  checking = true;
  if (!os_task_start(check_task, "atualizacao", 12288, 2, NULL, 0)) {
    checking = false;
    next_check_us = os_us() + 60LL * 1000000;
  }
}
