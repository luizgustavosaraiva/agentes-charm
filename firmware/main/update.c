#include "update.h"
#include "board.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "config.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"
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

static esp_http_client_handle_t open_get(const char *path, char *why, int why_size) {
  server_pairing_t p;
  server_pairing(&p);
  if (!p.token[0]) {
    snprintf(why, why_size, "Conecte o gadget ao agentes.chat");
    return NULL;
  }
  char url[192], auth[120];
  config_server(url, sizeof url - 40);
  strlcat(url, path, sizeof url);
  esp_http_client_config_t cfg = {.url = url, .timeout_ms = 15000, .buffer_size = 4096,
                                   .crt_bundle_attach = esp_crt_bundle_attach};
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  snprintf(auth, sizeof auth, "Bearer %s", p.token);
  esp_http_client_set_header(c, "Authorization", auth);
  esp_http_client_set_header(c, "User-Agent", "agentes-gadget/" GADGET_FIRMWARE);
  if (esp_http_client_open(c, 0) != ESP_OK) {
    snprintf(why, why_size, "Servidor fora do ar");
    esp_http_client_cleanup(c);
    return NULL;
  }
  esp_http_client_fetch_headers(c);
  return c;
}

update_check_t update_check(update_info_t *out, char *why, int why_size) {
  memset(out, 0, sizeof *out);
  esp_http_client_handle_t c = open_get("/api/gadgets/firmware?board=" BOARD_NAME, why, why_size);
  if (!c) return UPDATE_ERROR;
  int status = esp_http_client_get_status_code(c);
  char body[512];
  int n = esp_http_client_read_response(c, body, sizeof body - 1);
  body[n > 0 ? n : 0] = 0;
  esp_http_client_cleanup(c);
  if (status == 204) return UPDATE_NONE;
  if (status == 401) {
    snprintf(why, why_size, "O servidor não reconheceu o gadget");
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
  ESP_LOGI(TAG, "servidor oferece %s (esta é %s)", out->version, GADGET_FIRMWARE);
  return compare(out->version, GADGET_FIRMWARE) > 0 ? UPDATE_AVAILABLE : UPDATE_NONE;
}

bool update_apply(const update_info_t *info, void (*progress)(int), char *why, int why_size) {
  const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
  if (!slot || info->size > (int)slot->size) {
    snprintf(why, why_size, "O firmware não cabe no gadget");
    return false;
  }
  esp_http_client_handle_t c = open_get("/api/gadgets/firmware/file?board=" BOARD_NAME, why, why_size);
  if (!c) return false;
  if (esp_http_client_get_status_code(c) != 200) {
    snprintf(why, why_size, "O servidor respondeu %d", esp_http_client_get_status_code(c));
    esp_http_client_cleanup(c);
    return false;
  }
  esp_ota_handle_t ota;
  if (esp_ota_begin(slot, info->size, &ota) != ESP_OK) {
    snprintf(why, why_size, "Não deu para preparar a gravação");
    esp_http_client_cleanup(c);
    return false;
  }
  psa_crypto_init();
  psa_hash_operation_t sha = PSA_HASH_OPERATION_INIT;
  psa_hash_setup(&sha, PSA_ALG_SHA_256);
  static char buf[4096];
  int got = 0, shown = -1;
  bool ok = true;
  // O arquivo precisa dizer esta placa ("AGBOARD=<placa>\0"): o de outra deixaria o gadget sem tela nem som.
  // A busca atravessa os blocos: guarda o fim de cada um para achar o nome partido entre dois.
  static const char tag[] = "AGBOARD=" BOARD_NAME;
  const int tag_len = sizeof tag;  // com o \0: "waveshare-154" não casa com "waveshare-154-x"
  char tail[sizeof tag * 2] = {0};
  int tail_len = 0;
  bool ours = false;
  while (got < info->size) {
    int n = esp_http_client_read(c, buf, sizeof buf);
    if (n <= 0) {
      snprintf(why, why_size, "A conexão caiu no meio (%d%%)", got * 100 / info->size);
      ok = false;
      break;
    }
    psa_hash_update(&sha, (const uint8_t *)buf, n);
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
    if (esp_ota_write(ota, buf, n) != ESP_OK) {
      snprintf(why, why_size, "Erro ao gravar o firmware");
      ok = false;
      break;
    }
    got += n;
    int pct = got * 100 / info->size;
    if (pct != shown && progress) progress(shown = pct);
  }
  esp_http_client_cleanup(c);
  uint8_t digest[32];
  size_t digest_len = 0;
  if (ok && (psa_hash_finish(&sha, digest, sizeof digest, &digest_len) != PSA_SUCCESS || digest_len != 32)) {
    snprintf(why, why_size, "Não deu para conferir o arquivo");
    ok = false;
  } else if (!ok) {
    psa_hash_abort(&sha);
  }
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
    esp_ota_abort(ota);
    return false;
  }
  if (esp_ota_end(ota) != ESP_OK || esp_ota_set_boot_partition(slot) != ESP_OK) {
    snprintf(why, why_size, "O firmware não passou na verificação");
    return false;
  }
  ESP_LOGI(TAG, "%s gravado em %s; reiniciando", info->version, slot->label);
  vTaskDelay(pdMS_TO_TICKS(800));
  esp_restart();
  return true;
}

static char pending[24];
static bool (*is_online)(void);

const char *update_pending(void) { return pending[0] ? pending : NULL; }

static void watch_task(void *arg) {
  vTaskDelay(pdMS_TO_TICKS(20000));
  for (;;) {
    if (is_online && is_online()) {
      update_info_t info;
      char why[96];
      update_check_t r = update_check(&info, why, sizeof why);
      if (r == UPDATE_AVAILABLE) strlcpy(pending, info.version, sizeof pending);
      else if (r == UPDATE_NONE) pending[0] = 0;
      vTaskDelay(pdMS_TO_TICKS(6 * 3600 * 1000));
    } else {
      vTaskDelay(pdMS_TO_TICKS(30000));
    }
  }
}

void update_watch(bool (*online)(void)) {
  is_online = online;
  xTaskCreate(watch_task, "atualizacao", 12288, NULL, 2, NULL);
}
