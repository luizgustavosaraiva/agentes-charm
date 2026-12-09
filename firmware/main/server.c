#include "server.h"

#include <string.h>

#include "cJSON.h"
#include "config.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "servidor";

// ---- pareamento guardado --------------------------------------------------

void server_pairing(server_pairing_t *out) {
  memset(out, 0, sizeof *out);
  nvs_handle_t h;
  if (nvs_open("pairing", NVS_READONLY, &h) != ESP_OK) return;
  size_t len = sizeof *out;
  if (nvs_get_blob(h, "v1", out, &len) != ESP_OK || len != sizeof *out) memset(out, 0, sizeof *out);
  nvs_close(h);
}

bool server_paired(void) {
  server_pairing_t p;
  server_pairing(&p);
  return p.token[0] != 0;
}

static void save_pairing(const server_pairing_t *p) {
  nvs_handle_t h;
  if (nvs_open("pairing", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_blob(h, "v1", p, sizeof *p);
  nvs_commit(h);
  nvs_close(h);
}

void server_forget_pairing(void) {
  nvs_handle_t h;
  if (nvs_open("pairing", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_erase_key(h, "v1");
  nvs_commit(h);
  nvs_close(h);
}

// ---- HTTP ----------------------------------------------------------------

// POST JSON em <servidor><path>. Devolve o status HTTP (ou -1) e a resposta em `out`.
static int post_json(const char *path, const char *body, char *out, int out_size) {
  char url[192];
  config_server(url, sizeof url - 40);
  strlcat(url, path, sizeof url);
  esp_http_client_config_t cfg = {
      .url = url,
      .method = HTTP_METHOD_POST,
      .timeout_ms = 10000,
      .crt_bundle_attach = esp_crt_bundle_attach,  // HTTPS com as CAs públicas (Cloud)
  };
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  esp_http_client_set_header(c, "Content-Type", "application/json");
  esp_http_client_set_header(c, "User-Agent", "agentes-gadget/" GADGET_FIRMWARE);
  int status = -1;
  if (esp_http_client_open(c, strlen(body)) == ESP_OK) {
    esp_http_client_write(c, body, strlen(body));
    esp_http_client_fetch_headers(c);
    status = esp_http_client_get_status_code(c);
    int n = esp_http_client_read_response(c, out, out_size - 1);
    out[n > 0 ? n : 0] = 0;
  } else {
    ESP_LOGW(TAG, "sem resposta de %s", url);
  }
  esp_http_client_cleanup(c);
  return status;
}

static void copy_str(const cJSON *obj, const char *key, char *out, size_t size) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
  strlcpy(out, cJSON_IsString(v) ? v->valuestring : "", size);
}

// ---- pareamento -----------------------------------------------------------

bool server_pair_start(pair_code_t *code) {
  char resp[512];
  int status = post_json("/api/gadgets/pair", "{\"model\":\"" GADGET_MODEL "\",\"firmware\":\"" GADGET_FIRMWARE "\"}",
                         resp, sizeof resp);
  if (status != 200) {
    ESP_LOGW(TAG, "pedido de código falhou (HTTP %d)", status);
    return false;
  }
  cJSON *j = cJSON_Parse(resp);
  if (!j) return false;
  copy_str(j, "userCode", code->user_code, sizeof code->user_code);
  copy_str(j, "verificationUrl", code->url, sizeof code->url);
  copy_str(j, "deviceCode", code->device_code, sizeof code->device_code);
  const cJSON *iv = cJSON_GetObjectItemCaseSensitive(j, "interval");
  code->interval_s = cJSON_IsNumber(iv) && iv->valueint > 0 ? iv->valueint : 3;
  cJSON_Delete(j);
  bool ok = code->user_code[0] && code->device_code[0];
  if (ok) ESP_LOGI(TAG, "código de pareamento recebido");
  return ok;
}

pair_state_t server_pair_poll(const pair_code_t *code) {
  char body[160], resp[512];
  snprintf(body, sizeof body, "{\"deviceCode\":\"%s\"}", code->device_code);
  int status = post_json("/api/gadgets/pair/token", body, resp, sizeof resp);
  if (status < 0) return PAIR_ERROR;
  cJSON *j = cJSON_Parse(resp);
  if (!j) return PAIR_ERROR;
  pair_state_t st = PAIR_ERROR;
  if (status == 200) {
    server_pairing_t p = {0};
    copy_str(j, "token", p.token, sizeof p.token);
    const cJSON *org = cJSON_GetObjectItemCaseSensitive(j, "org");
    if (org) copy_str(org, "name", p.org, sizeof p.org);
    copy_str(j, "person", p.person, sizeof p.person);
    if (p.token[0]) {
      save_pairing(&p);
      ESP_LOGI(TAG, "pareado com o workspace %s", p.org);
      st = PAIR_DONE;
    }
  } else {
    char err[32];
    copy_str(j, "error", err, sizeof err);
    if (!strcmp(err, "authorization_pending") || !strcmp(err, "slow_down")) st = PAIR_WAITING;
    else if (!strcmp(err, "access_denied")) st = PAIR_DENIED;
    else if (!strcmp(err, "expired_token")) st = PAIR_EXPIRED;
  }
  cJSON_Delete(j);
  return st;
}
