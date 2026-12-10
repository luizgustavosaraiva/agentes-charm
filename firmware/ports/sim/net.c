// net.h no simulador: o hospedeiro abre o WebSocket e faz os pedidos HTTP de verdade; aqui só passam os bytes.
#include "net.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agsim.h"
#include "os.h"
#include "sim.h"

static ws_handler_t handler;
static volatile bool open_now, started;

bool ws_open(const ws_config_t *c, ws_handler_t h) {
  handler = h;
  started = true;
  sim_out(OUT_WS_OPEN, 0, c->reconnect_ms, c->url, strlen(c->url));
  return true;
}

void ws_close(void) {
  started = false;
  open_now = false;
  sim_out(OUT_WS_CLOSE, 0, 0, NULL, 0);
}

bool ws_connected(void) { return open_now; }

int ws_send_text(const char *text, size_t len, int ms) {
  (void)ms;
  if (!open_now) return -1;
  sim_out(OUT_WS_SEND, 0, WS_OP_TEXT, text, len);
  return (int)len;
}

int ws_send_bin(const void *data, size_t len, int ms) {
  (void)ms;
  if (!open_now) return -1;
  sim_out(OUT_WS_SEND, 0, WS_OP_BINARY, data, len);
  return (int)len;
}

void agsim_ws_event(int kind, int op, const uint8_t *data, int len, int status) {
  if (!started || !handler) return;
  ws_event_t e = {.kind = (ws_kind_t)kind, .op = op, .data = data, .len = (size_t)len, .offset = 0,
                  .total = (size_t)len, .status = status};
  if (kind == WS_OPEN) open_now = true;
  if (kind == WS_CLOSED) open_now = false;
  handler(&e);
}

// ---- HTTP: o pedido sai pela fila; quem pediu espera a resposta -----------------------------------------

struct http_req {
  int id;
  os_lock_t done;
  int status;
  uint8_t *body;
  size_t len, at;
};

#define SLOTS 8
static pthread_mutex_t slots_lock = PTHREAD_MUTEX_INITIALIZER;
static http_t slots[SLOTS];
static int next_id = 1;

// O simulador sai pela rede do computador, que escolhe a família: uma só tentativa (o Charm virtual não tem IPv6
// próprio).
bool net_has_ipv6(void) { return false; }

http_t http_open_via(net_family_t family, const char *url, const char *method, const char *const *headers,
                     const void *body, size_t len, int timeout_ms) {
  (void)family;
  return http_open(url, method, headers, body, len, timeout_ms);
}

http_t http_open(const char *url, const char *method, const char *const *headers, const void *body, size_t len,
                 int timeout_ms) {
  http_t h = calloc(1, sizeof *h);
  h->done = os_signal_new();
  pthread_mutex_lock(&slots_lock);
  h->id = next_id++;
  int slot = -1;
  for (int i = 0; i < SLOTS; i++)
    if (!slots[i]) {
      slots[i] = h, slot = i;
      break;
    }
  pthread_mutex_unlock(&slots_lock);
  if (slot < 0) {
    os_lock_free(h->done);
    free(h);
    return NULL;
  }
  size_t cap = strlen(url) + 64 + len;
  for (int i = 0; headers && headers[i] && headers[i + 1]; i += 2) cap += strlen(headers[i]) + strlen(headers[i + 1]) + 4;
  char *req = malloc(cap);
  size_t n = (size_t)snprintf(req, cap, "%s\n%s\n", method, url);
  for (int i = 0; headers && headers[i] && headers[i + 1]; i += 2)
    n += (size_t)snprintf(req + n, cap - n, "%s: %s\n", headers[i], headers[i + 1]);
  req[n++] = '\n';
  if (body && len) memcpy(req + n, body, len), n += len;
  sim_out(OUT_HTTP, h->id, 0, req, n);
  free(req);
  bool got = os_take(h->done, timeout_ms);
  pthread_mutex_lock(&slots_lock);
  slots[slot] = NULL;
  pthread_mutex_unlock(&slots_lock);
  if (!got || h->status <= 0) {
    // Uma resposta atrasada não acha mais o pedido: pode liberar.
    os_lock_free(h->done);
    free(h->body);
    free(h);
    return NULL;
  }
  return h;
}

void agsim_http_reply(int id, int status, const uint8_t *body, int len) {
  pthread_mutex_lock(&slots_lock);
  for (int i = 0; i < SLOTS; i++) {
    http_t h = slots[i];
    if (!h || h->id != id) continue;
    h->status = status;
    h->body = malloc(len > 0 ? (size_t)len : 1);
    if (len > 0) memcpy(h->body, body, (size_t)len);
    h->len = len > 0 ? (size_t)len : 0;
    os_give(h->done);
    break;
  }
  pthread_mutex_unlock(&slots_lock);
}

int http_status(http_t h) { return h ? h->status : 0; }
long http_length(http_t h) { return h ? (long)h->len : -1; }

int http_read(http_t h, void *out, size_t size) {
  if (!h) return -1;
  size_t n = h->len - h->at < size ? h->len - h->at : size;
  memcpy(out, h->body + h->at, n);
  h->at += n;
  return (int)n;
}

void http_close(http_t h) {
  if (!h) return;
  os_lock_free(h->done);
  free(h->body);
  free(h);
}
