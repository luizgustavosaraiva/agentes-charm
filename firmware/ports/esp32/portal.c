// Portal de configuração: o celular entra na rede do Charm, o sistema abre esta
// página sozinho (todo nome de domínio responde com o IP do Charm) e a pessoa
// escolhe as redes Wi-Fi e o endereço do agentes.chat.
#include "portal.h"

#include <string.h>
#include <sys/socket.h>

#include "config.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "os.h"
#include "wifi.h"

static const char *TAG = "portal";
static httpd_handle_t server;
static TaskHandle_t dns_task;
static int dns_sock = -1;
static volatile bool done;

// A página já minificada e em gzip (tools/minify_portal.py, na compilação).
extern const char page_start[] asm("_binary_portal_html_gz_start");
extern const char page_end[] asm("_binary_portal_html_gz_end");

// ---- DNS: toda pergunta do tipo A recebe 192.168.4.1 --------------------

static void dns_loop(void *arg) {
  uint8_t buf[512];
  for (;;) {
    struct sockaddr_in from;
    socklen_t flen = sizeof from;
    int n = recvfrom(dns_sock, buf, sizeof buf - 16, 0, (struct sockaddr *)&from, &flen);
    if (n < 0) break;  // socket fechado em portal_stop
    if (n < 12 || (buf[2] & 0x80)) continue;
    // Pula o nome da primeira pergunta para achar tipo e classe.
    int p = 12;
    while (p < n && buf[p]) p += buf[p] + 1;
    if (p + 5 > n) continue;
    uint16_t qtype = (buf[p + 1] << 8) | buf[p + 2];
    int end = p + 5;
    buf[2] = 0x81;  // resposta, recursão desejada
    buf[3] = 0x80;  // recursão disponível, sem erro
    buf[6] = buf[7] = buf[8] = buf[9] = buf[10] = buf[11] = 0;
    buf[5] = 1;
    if (qtype == 1) {
      buf[7] = 1;
      static const uint8_t answer[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
      memcpy(buf + end, answer, sizeof answer);
      end += sizeof answer;
    }
    sendto(dns_sock, buf, end, 0, (struct sockaddr *)&from, flen);
  }
  vTaskDelete(NULL);
}

// ---- utilitários HTTP ---------------------------------------------------

static void url_decode(char *s) {
  char *o = s;
  for (; *s; s++) {
    if (*s == '+') *o++ = ' ';
    else if (*s == '%' && s[1] && s[2]) {
      char hex[3] = {s[1], s[2], 0};
      *o++ = (char)strtol(hex, NULL, 16);
      s += 2;
    } else *o++ = *s;
  }
  *o = 0;
}

static bool form_field(const char *body, const char *key, char *out, int size) {
  if (httpd_query_key_value(body, key, out, size) != ESP_OK) return false;
  url_decode(out);
  return true;
}

static int read_body(httpd_req_t *req, char *buf, int size) {
  int total = 0;
  while (total < req->content_len && total < size - 1) {
    int n = httpd_req_recv(req, buf + total, size - 1 - total);
    if (n <= 0) return -1;
    total += n;
  }
  buf[total] = 0;
  return total;
}

// Escreve uma string JSON com escapes.
static void json_str(httpd_req_t *req, const char *s) {
  char out[160];
  int o = 0;
  out[o++] = '"';
  for (; *s && o < (int)sizeof out - 8; s++) {
    unsigned char c = *s;
    if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = c; }
    else if (c < 0x20) o += snprintf(out + o, 8, "\\u%04x", c);
    else out[o++] = c;
  }
  out[o++] = '"';
  httpd_resp_send_chunk(req, out, o);
}

static esp_err_t send_json_end(httpd_req_t *req) { return httpd_resp_send_chunk(req, NULL, 0); }

static esp_err_t reply(httpd_req_t *req, const char *status, const char *json) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, json);
}

// ---- rotas --------------------------------------------------------------

static esp_err_t get_page(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, page_start, page_end - page_start);
}

static esp_err_t get_state(httpd_req_t *req) {
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  wifi_network_t nets[WIFI_MAX_NETWORKS];
  int n = wifi_networks(nets);
  wifi_status_t st = wifi_status();
  char server_url[128];
  config_server(server_url, sizeof server_url);

  httpd_resp_send_chunk(req, "{\"device\":", HTTPD_RESP_USE_STRLEN);
  json_str(req, wifi_setup_ssid());
  httpd_resp_send_chunk(req, ",\"max\":" "5" ",\"networks\":[", HTTPD_RESP_USE_STRLEN);
  for (int i = 0; i < n; i++) {
    if (i) httpd_resp_send_chunk(req, ",", 1);
    json_str(req, nets[i].ssid);
  }
  httpd_resp_send_chunk(req, "],\"server\":", HTTPD_RESP_USE_STRLEN);
  json_str(req, server_url);
  httpd_resp_send_chunk(req, ",\"connected\":", HTTPD_RESP_USE_STRLEN);
  if (st.ip[0]) json_str(req, st.ssid);
  else httpd_resp_send_chunk(req, "null", 4);
  httpd_resp_send_chunk(req, "}", 1);
  return send_json_end(req);
}

static esp_err_t get_scan(httpd_req_t *req) {
  BIG_STATIC static wifi_seen_t seen[20];
  int n = wifi_scan(seen, 20);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_send_chunk(req, "[", 1);
  for (int i = 0; i < n; i++) {
    char head[48];
    int len = snprintf(head, sizeof head, "%s{\"rssi\":%d,\"open\":%s,\"ssid\":", i ? "," : "", seen[i].rssi,
                       seen[i].open ? "true" : "false");
    httpd_resp_send_chunk(req, head, len);
    json_str(req, seen[i].ssid);
    httpd_resp_send_chunk(req, "}", 1);
  }
  httpd_resp_send_chunk(req, "]", 1);
  return send_json_end(req);
}

static esp_err_t post_network(httpd_req_t *req) {
  char body[512], ssid[33] = "", pass[65] = "";
  if (read_body(req, body, sizeof body) < 0) return reply(req, "400 Bad Request", "{\"error\":\"corpo inválido\"}");
  form_field(body, "ssid", ssid, sizeof ssid);
  form_field(body, "pass", pass, sizeof pass);
  if (!ssid[0]) return reply(req, "400 Bad Request", "{\"error\":\"Escolha uma rede.\"}");
  if (pass[0] && strlen(pass) < 8)
    return reply(req, "400 Bad Request", "{\"error\":\"A senha do Wi-Fi tem pelo menos 8 caracteres.\"}");
  if (!wifi_save_network(ssid, pass))
    return reply(req, "409 Conflict", "{\"error\":\"Já há 5 redes salvas. Remova uma antes.\"}");
  wifi_reconnect();
  return reply(req, "200 OK", "{\"ok\":true}");
}

static esp_err_t post_forget(httpd_req_t *req) {
  char body[256], ssid[33] = "";
  if (read_body(req, body, sizeof body) >= 0 && form_field(body, "ssid", ssid, sizeof ssid)) wifi_forget_network(ssid);
  return reply(req, "200 OK", "{\"ok\":true}");
}

static esp_err_t post_server(httpd_req_t *req) {
  char body[512], url[128] = "";
  if (read_body(req, body, sizeof body) < 0 || !form_field(body, "url", url, sizeof url) || !config_set_server(url))
    return reply(req, "400 Bad Request", "{\"error\":\"Use um endereço que comece com https:// ou http://\"}");
  return reply(req, "200 OK", "{\"ok\":true}");
}

static esp_err_t post_done(httpd_req_t *req) {
  done = true;
  return reply(req, "200 OK", "{\"ok\":true}");
}

// Qualquer outro endereço (testes de portal do Android, iOS, Windows) cai na página.
static esp_err_t redirect(httpd_req_t *req, httpd_err_code_t err) {
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
  return httpd_resp_send(req, NULL, 0);
}

void portal_start(void) {
  if (server) return;
  done = false;
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.max_uri_handlers = 10;
  cfg.stack_size = 8192;
  cfg.lru_purge_enable = true;
  ESP_ERROR_CHECK(httpd_start(&server, &cfg));
  const httpd_uri_t routes[] = {
      {.uri = "/", .method = HTTP_GET, .handler = get_page},
      {.uri = "/api/state", .method = HTTP_GET, .handler = get_state},
      {.uri = "/api/scan", .method = HTTP_GET, .handler = get_scan},
      {.uri = "/api/network", .method = HTTP_POST, .handler = post_network},
      {.uri = "/api/forget", .method = HTTP_POST, .handler = post_forget},
      {.uri = "/api/server", .method = HTTP_POST, .handler = post_server},
      {.uri = "/api/done", .method = HTTP_POST, .handler = post_done},
  };
  for (int i = 0; i < (int)(sizeof routes / sizeof routes[0]); i++) httpd_register_uri_handler(server, &routes[i]);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, redirect);

  dns_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
  bind(dns_sock, (struct sockaddr *)&addr, sizeof addr);
  xTaskCreate(dns_loop, "dns", 4096, NULL, 4, &dns_task);
  ESP_LOGI(TAG, "assistente no ar em http://192.168.4.1/");
}

void portal_stop(void) {
  if (!server) return;
  httpd_stop(server);
  server = NULL;
  shutdown(dns_sock, SHUT_RDWR);
  close(dns_sock);
  dns_sock = -1;
}

bool portal_done(void) { return done; }

// O Wi-Fi chegou pelo USB (improv.c): termina o modo de configuração como o "Concluir" da página.
void portal_finish(void) { done = true; }
