#include "server.h"

#include <string.h>
#include <stdio.h>

#include "cJSON.h"
#include "config.h"
#include "kv.h"
#include "net.h"
#include "os.h"

static const char *TAG = "servidor";

// ---- pareamento guardado --------------------------------------------------

void server_pairing(server_pairing_t *out) {
  memset(out, 0, sizeof *out);
  size_t len = sizeof *out;
  if (!kv_get_blob("pairing", "v1", out, &len) || len != sizeof *out) memset(out, 0, sizeof *out);
}

bool server_paired(void) {
  server_pairing_t p;
  server_pairing(&p);
  return p.token[0] != 0;
}

static void save_pairing(const server_pairing_t *p) {
  kv_set_blob("pairing", "v1", p, sizeof *p);
}

void server_forget_pairing(void) {
  kv_erase("pairing", "v1");
}

// ---- HTTP ----------------------------------------------------------------

// POST JSON em <servidor><path>, pela família pedida. Devolve o status HTTP (ou -1) e a resposta em `out`.
static int post_json_via(net_family_t family, const char *path, const char *body, char *out, int out_size) {
  char url[192];
  config_server(url, sizeof url - 40);
  strlcat(url, path, sizeof url);
  static const char *const headers[] = {"Content-Type", "application/json", "User-Agent",
                                        "agentes-charm/" CHARM_FIRMWARE, NULL};
  out[0] = 0;
  http_t c = http_open_via(family, url, "POST", headers, body, strlen(body), 10000);
  if (!c) {
    LOGW(TAG, "sem resposta de %s", url);
    return -1;
  }
  int status = http_status(c);
  http_read_all(c, out, (size_t)out_size);
  http_close(c);
  return status;
}

static int post_json(const char *path, const char *body, char *out, int out_size) {
  return post_json_via(NET_ANY, path, body, out, out_size);
}

static void copy_str(const cJSON *obj, const char *key, char *out, size_t size) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
  strlcpy(out, cJSON_IsString(v) ? v->valuestring : "", size);
}

// ---- pareamento -----------------------------------------------------------

bool server_pair_start(pair_code_t *code) {
  char resp[640];
  char body[160];
  snprintf(body, sizeof body, "{\"model\":\"%s\",\"firmware\":\"" CHARM_FIRMWARE "\"}", board()->title);
  memset(code, 0, sizeof *code);
  int status = post_json("/api/gadgets/pair", body, resp, sizeof resp);
  if (status != 200) {
    LOGW(TAG, "pedido de código falhou (HTTP %d)", status);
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
  if (ok) LOGI(TAG, "código de pareamento recebido");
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
      LOGI(TAG, "pareado com o workspace %s", p.org);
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

static ask_result_t ask_via(net_family_t family, const pair_code_t *code, char *name, int name_size) {
  char body[160], resp[256];
  name[0] = 0;
  snprintf(body, sizeof body, "{\"deviceCode\":\"%s\"}", code->device_code);
  int status = post_json_via(family, "/api/gadgets/pair/ask", body, resp, sizeof resp);
  if (status == 404) return ASK_GONE;
  if (status == 429) return ASK_LIMIT;
  if (status != 200) {
    LOGW(TAG, "pedir para conectar falhou (HTTP %d)", status);
    return ASK_ERROR;
  }
  cJSON *j = cJSON_Parse(resp);
  if (!j) return ASK_ERROR;
  const cJSON *asked = cJSON_GetObjectItemCaseSensitive(j, "asked");
  ask_result_t r = ASK_ERROR;
  if (cJSON_IsString(asked)) {
    strlcpy(name, asked->valuestring, name_size);
    r = ASK_SENT;
  } else if (cJSON_IsNull(asked)) r = ASK_NOBODY;
  cJSON_Delete(j);
  LOGI(TAG, "pedir para conectar (%s): %s", family == NET_IPV6 ? "IPv6" : family == NET_IPV4 ? "IPv4" : "rede",
       r == ASK_SENT ? "pedido enviado" : r == ASK_NOBODY ? "ninguém esperando nesta rede" : "resposta estranha");
  return r;
}

// O computador de quem espera chega ao servidor por IPv6 ou por IPv4, conforme a casa e o servidor: o pedido sai pelo
// IPv6 do Charm, quando ele tem um, e pelo IPv4 se lá não achou ninguém. O servidor compara o IPv6 pela rede (/64).
ask_result_t server_pair_ask(const pair_code_t *code, char *name, int name_size) {
  ask_result_t v6 = ASK_ERROR;
  if (net_has_ipv6()) {
    v6 = ask_via(NET_IPV6, code, name, name_size);
    if (v6 == ASK_SENT || v6 == ASK_GONE || v6 == ASK_LIMIT) return v6;
  }
  ask_result_t v4 = ask_via(net_has_ipv6() ? NET_IPV4 : NET_ANY, code, name, name_size);
  return v4 == ASK_ERROR && v6 != ASK_ERROR ? v6 : v4;
}
