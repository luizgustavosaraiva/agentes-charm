// A rede do núcleo: um WebSocket com o servidor e pedidos HTTP. O TLS (wss, https), a reconexão e o ping são da
// porta.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum { WS_OPEN, WS_CLOSED, WS_DATA, WS_ERROR } ws_kind_t;
// Tipos de quadro (RFC 6455): continuação, texto, binário, fechamento.
enum { WS_OP_CONT = 0x0, WS_OP_TEXT = 0x1, WS_OP_BINARY = 0x2, WS_OP_CLOSE = 0x8 };

typedef struct {
  ws_kind_t kind;
  int op;                // WS_DATA: o tipo do quadro
  const uint8_t *data;   // WS_DATA: este pedaço
  size_t len;
  size_t offset, total;  // WS_DATA: onde o pedaço começa na mensagem e o tamanho dela
  int status;            // WS_ERROR: o código HTTP de um aperto de mão recusado (0: fora de alcance)
} ws_event_t;

typedef void (*ws_handler_t)(const ws_event_t *e);

typedef struct {
  const char *url;      // ws:// ou wss://
  const char *agent;    // User-Agent
  size_t buffer;        // o maior pedaço de uma vez
  int task_stack;       // a tarefa que entrega os eventos (o Opus decodifica nela)
  int reconnect_ms;
  int timeout_ms;
  int ping_s, pong_timeout_s;
} ws_config_t;

bool ws_open(const ws_config_t *c, ws_handler_t handler);
void ws_close(void);
bool ws_connected(void);
// Negativo se não deu para enviar em `ms`.
int ws_send_text(const char *text, size_t len, int ms);
int ws_send_bin(const void *data, size_t len, int ms);

// Um pedido HTTP. `headers`: pares nome, valor, terminados em NULL.
typedef struct http_req *http_t;
http_t http_open(const char *url, const char *method, const char *const *headers, const void *body, size_t len,
                 int timeout_ms);

// Por qual família de endereço um pedido sai: a que o nome do servidor der primeiro, só IPv4 ou só IPv6. O servidor
// vê o Charm pelo endereço de onde o pedido veio: em casa com IPv6, o computador chega a ele por IPv6, e "Pedir para
// conectar" precisa sair pela mesma família para os dois parecerem da mesma internet.
typedef enum { NET_ANY, NET_IPV4, NET_IPV6 } net_family_t;
http_t http_open_via(net_family_t family, const char *url, const char *method, const char *const *headers,
                     const void *body, size_t len, int timeout_ms);
// O Charm tem um endereço IPv6 global (dado pela rede de casa) para sair por ele.
bool net_has_ipv6(void);
int http_status(http_t h);
// O tamanho anunciado (Content-Length), ou -1.
long http_length(http_t h);
// Lê até `size` bytes; 0 no fim, negativo em erro.
int http_read(http_t h, void *out, size_t size);
void http_close(http_t h);

// Lê a resposta inteira (até `size - 1` bytes) e termina com zero. Devolve quantos bytes leu.
static inline int http_read_all(http_t h, char *out, size_t size) {
  size_t got = 0;
  while (got + 1 < size) {
    int n = http_read(h, out + got, size - 1 - got);
    if (n <= 0) break;
    got += (size_t)n;
  }
  out[got] = 0;
  return (int)got;
}
