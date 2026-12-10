// net.h no ESP32: esp_websocket_client e esp_http_client, com o pacote de certificados do IDF para wss e https.
#include "net.h"

#include <stdlib.h>

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_websocket_client.h"

static esp_websocket_client_handle_t client;
static ws_handler_t on_ws;

static void ws_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  esp_websocket_event_data_t *d = data;
  ws_event_t e = {0};
  switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
      e.kind = WS_OPEN;
      break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
      e.kind = WS_CLOSED;
      break;
    case WEBSOCKET_EVENT_DATA:
      e.kind = WS_DATA;
      e.op = d->op_code;
      e.data = (const uint8_t *)d->data_ptr;
      e.len = (size_t)d->data_len;
      e.offset = (size_t)d->payload_offset;
      e.total = (size_t)d->payload_len;
      break;
    case WEBSOCKET_EVENT_ERROR:
      e.kind = WS_ERROR;
      e.status = d ? d->error_handle.esp_ws_handshake_status_code : 0;
      break;
    default:
      return;
  }
  if (on_ws) on_ws(&e);
}

bool ws_open(const ws_config_t *c, ws_handler_t handler) {
  if (client) return true;
  on_ws = handler;
  esp_websocket_client_config_t cfg = {
      .uri = c->url,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .buffer_size = (int)c->buffer,
      .task_stack = c->task_stack,
      .user_agent = c->agent,
      .reconnect_timeout_ms = c->reconnect_ms,
      .network_timeout_ms = c->timeout_ms,
      .ping_interval_sec = c->ping_s,
      .pingpong_timeout_sec = c->pong_timeout_s,
  };
  client = esp_websocket_client_init(&cfg);
  if (!client) return false;
  esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, ws_event, NULL);
  return esp_websocket_client_start(client) == ESP_OK;
}

void ws_close(void) {
  if (!client) return;
  esp_websocket_client_stop(client);
  esp_websocket_client_destroy(client);
  client = NULL;
}

bool ws_connected(void) { return client && esp_websocket_client_is_connected(client); }

int ws_send_text(const char *text, size_t len, int ms) {
  if (!ws_connected()) return -1;
  return esp_websocket_client_send_text(client, text, (int)len, pdMS_TO_TICKS(ms));
}

int ws_send_bin(const void *data, size_t len, int ms) {
  if (!client) return -1;
  return esp_websocket_client_send_bin(client, (const char *)data, (int)len, pdMS_TO_TICKS(ms));
}

struct http_req {
  esp_http_client_handle_t c;
  int status;
  long length;
};

http_t http_open(const char *url, const char *method, const char *const *headers, const void *body, size_t len,
                 int timeout_ms) {
  return http_open_via(NET_ANY, url, method, headers, body, len, timeout_ms);
}

bool net_has_ipv6(void) {
  esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_ip6_addr_t ip6[LWIP_IPV6_NUM_ADDRESSES];
  int n = sta ? esp_netif_get_all_ip6(sta, ip6) : 0;
  for (int i = 0; i < n; i++)
    if (esp_netif_ip6_get_addr_type(&ip6[i]) == ESP_IP6_ADDR_IS_GLOBAL) return true;
  return false;
}

http_t http_open_via(net_family_t family, const char *url, const char *method, const char *const *headers,
                     const void *body, size_t len, int timeout_ms) {
  esp_http_client_config_t cfg = {
      .url = url,
      .addr_type = family == NET_IPV6 ? HTTP_ADDR_TYPE_INET6 : family == NET_IPV4 ? HTTP_ADDR_TYPE_INET : HTTP_ADDR_TYPE_UNSPEC,
      .timeout_ms = timeout_ms,
      .buffer_size = 4096,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .method = method && method[0] == 'P' ? HTTP_METHOD_POST : HTTP_METHOD_GET,
  };
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (!c) return NULL;
  for (int i = 0; headers && headers[i] && headers[i + 1]; i += 2) esp_http_client_set_header(c, headers[i], headers[i + 1]);
  esp_err_t err = esp_http_client_open(c, body ? (int)len : 0);
  if (err != ESP_OK) {
    ESP_LOGW("http", "não abriu %s: %s (RAM interna livre: %u KB)", method ? method : "GET", esp_err_to_name(err),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    esp_http_client_cleanup(c);
    return NULL;
  }
  if (body && len && esp_http_client_write(c, body, (int)len) < 0) {
    esp_http_client_cleanup(c);
    return NULL;
  }
  http_t h = calloc(1, sizeof *h);
  if (!h) {
    esp_http_client_cleanup(c);
    return NULL;
  }
  h->c = c;
  h->length = esp_http_client_fetch_headers(c);
  h->status = esp_http_client_get_status_code(c);
  return h;
}

int http_status(http_t h) { return h ? h->status : 0; }
long http_length(http_t h) { return h && h->length > 0 ? h->length : -1; }
int http_read(http_t h, void *out, size_t size) { return h ? esp_http_client_read(h->c, out, (int)size) : -1; }

void http_close(http_t h) {
  if (!h) return;
  esp_http_client_cleanup(h->c);
  free(h);
}
