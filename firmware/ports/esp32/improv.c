// Improv Serial (https://www.improv-wifi.com/serial/, protocolo aberto): a página de instalação (ESP Web Tools) passa o
// Wi-Fi pelo cabo USB logo depois de gravar, sem a pessoa trocar de rede no celular. Funciona a qualquer momento: no
// modo de configuração termina o portal como se a pessoa tocasse em "Concluir"; fora dele salva a rede e entra nela.
// Depois de conectar, devolve o link de parear (o mesmo do QR na tela), e a página oferece abrir esse link.
//
// Um comando nosso, fora dos do protocolo (0x20, que o ESP Web Tools não usa): o servidor agentes.chat e o convite
// da pessoa, na etapa "Conectar ao agentes.chat" da página. O Charm pede um código com eles e responde com o que deu
// (app_connect_outcome_t): para quem o pedido foi, convite vencido, sem Wi-Fi ou servidor fora do ar.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "board_info.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "wifi.h"

static const char *TAG = "improv";

enum { T_STATE = 1, T_ERROR = 2, T_RPC = 3, T_RESULT = 4 };
enum { S_READY = 2, S_PROVISIONING = 3, S_PROVISIONED = 4 };
enum { E_NONE = 0, E_BAD_PACKET = 1, E_UNKNOWN_RPC = 2, E_NO_CONNECT = 3 };
enum { C_WIFI = 1, C_STATE = 2, C_INFO = 3, C_SCAN = 4, C_CONNECT = 0x20 };

void portal_finish(void);  // portal.c: o mesmo efeito de "Concluir" na página

static char next_url[160];
static int state = S_READY;

void wifi_setup_next_url(const char *url) { strlcpy(next_url, url ? url : "", sizeof next_url); }

static void send_packet(uint8_t type, const uint8_t *data, uint8_t len) {
  uint8_t p[6 + 3 + 255 + 2] = {'I', 'M', 'P', 'R', 'O', 'V', 1, type, len};
  memcpy(p + 9, data, len);
  uint8_t sum = 0;
  for (int i = 0; i < 9 + len; i++) sum += p[i];
  p[9 + len] = sum;
  p[10 + len] = '\n';
  usb_serial_jtag_write_bytes(p, 11 + len, pdMS_TO_TICKS(100));
}

static void send_state(int s) {
  state = s;
  uint8_t b = (uint8_t)s;
  send_packet(T_STATE, &b, 1);
}

static void send_error(int e) {
  uint8_t b = (uint8_t)e;
  send_packet(T_ERROR, &b, 1);
}

// Um resultado de RPC: o comando e uma lista de textos, cada um com o seu tamanho na frente.
static void send_result(uint8_t cmd, const char *const *texts, int n) {
  uint8_t d[255];
  int at = 2;
  for (int i = 0; i < n; i++) {
    size_t l = strlen(texts[i]);
    if (at + 1 + l > sizeof d) break;
    d[at++] = (uint8_t)l;
    memcpy(d + at, texts[i], l);
    at += (int)l;
  }
  d[0] = cmd;
  d[1] = (uint8_t)(at - 2);
  send_packet(T_RESULT, d, (uint8_t)at);
}

static void send_url(uint8_t cmd) {
  // O link de parear chega quando o Charm pede o código ao servidor: espera um pouco por ele.
  for (int i = 0; i < 30 && !next_url[0]; i++) vTaskDelay(pdMS_TO_TICKS(500));
  const char *texts[] = {next_url};
  send_result(cmd, texts, next_url[0] ? 1 : 0);
}

static void provision(const uint8_t *d, int len) {
  int sl = d[0];
  if (1 + sl + 1 > len) return send_error(E_BAD_PACKET);
  int pl = d[1 + sl];
  if (2 + sl + pl > len || sl > 32 || pl > 64) return send_error(E_BAD_PACKET);
  char ssid[33] = "", pass[65] = "";
  memcpy(ssid, d + 1, sl);
  memcpy(pass, d + 2 + sl, pl);
  ESP_LOGI(TAG, "Wi-Fi recebido pelo USB");
  send_state(S_PROVISIONING);
  if (!wifi_save_network(ssid, pass)) {
    ESP_LOGW(TAG, "já há 5 redes salvas: remova uma nos Ajustes > Wi-Fi");
    send_state(S_READY);
    return send_error(E_NO_CONNECT);
  }
  if (wifi_status().state == WIFI_SETUP) portal_finish();
  else wifi_connect_to(ssid);
  for (int i = 0; i < 60 && wifi_status().state != WIFI_CONNECTED; i++) vTaskDelay(pdMS_TO_TICKS(500));
  if (wifi_status().state != WIFI_CONNECTED) {
    ESP_LOGW(TAG, "não entrou em %s: confira a senha", ssid);
    send_state(S_READY);
    return send_error(E_NO_CONNECT);
  }
  send_state(S_PROVISIONED);
  send_url(C_WIFI);
}

// Textos com o tamanho na frente, como no Wi-Fi: o endereço do servidor e o convite (pode vir vazio).
static void connect_server(const uint8_t *d, int len) {
  char server[128] = "", invite[20] = "";
  int at = 0;
  char *outs[] = {server, invite};
  const int caps[] = {sizeof server, sizeof invite};
  for (int i = 0; i < 2; i++) {
    if (at >= len) return send_error(E_BAD_PACKET);
    int l = d[at++];
    if (at + l > len || l >= caps[i]) return send_error(E_BAD_PACKET);
    memcpy(outs[i], d + at, l);
    outs[i][l] = 0;
    at += l;
  }
  if (!app_connect(server, invite)) {
    const char *texts[] = {"invalid_input"};
    return send_result(C_CONNECT, texts, 1);
  }
  app_connect_outcome_t got;
  app_connect_wait(&got, 25000);
  const char *texts[] = {got.state, got.name, got.code};
  send_result(C_CONNECT, texts, 3);
}

static void rpc(const uint8_t *d, int len) {
  if (len < 2 || d[1] + 2 > len) return send_error(E_BAD_PACKET);
  send_error(E_NONE);
  switch (d[0]) {
    case C_WIFI:
      provision(d + 2, d[1]);
      break;
    case C_STATE:
      send_state(wifi_status().state == WIFI_CONNECTED ? S_PROVISIONED : S_READY);
      if (state == S_PROVISIONED) send_url(C_STATE);
      break;
    case C_INFO: {
      const char *texts[] = {"Agentes Charm", esp_app_get_description()->version, "ESP32-S3", board()->title};
      send_result(C_INFO, texts, 4);
      break;
    }
    case C_SCAN: {
      static wifi_seen_t seen[16];
      int n = wifi_scan(seen, 16);
      for (int i = 0; i < n; i++) {
        char rssi[8];
        snprintf(rssi, sizeof rssi, "%d", seen[i].rssi);
        const char *texts[] = {seen[i].ssid, rssi, seen[i].open ? "NO" : "YES"};
        send_result(C_SCAN, texts, 3);
      }
      send_result(C_SCAN, NULL, 0);  // a lista acabou
      break;
    }
    case C_CONNECT:
      connect_server(d + 2, d[1]);
      break;
    default:
      send_error(E_UNKNOWN_RPC);
  }
}

// Lê pacotes "IMPROV" no meio de qualquer outra coisa que chegue pela serial.
static void improv_task(void *arg) {
  static uint8_t buf[6 + 3 + 255 + 1];
  int have = 0;
  for (;;) {
    uint8_t c;
    if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) continue;
    if (have < 6 && c != (uint8_t) "IMPROV"[have]) {
      have = c == 'I' ? 1 : 0;
      if (have) buf[0] = c;
      continue;
    }
    buf[have++] = c;
    if (have < 9) continue;
    int len = buf[8];
    if (have < 9 + len + 1) continue;
    uint8_t sum = 0;
    for (int i = 0; i < 9 + len; i++) sum += buf[i];
    have = 0;
    if (buf[6] != 1) continue;
    if (sum != buf[9 + len]) {
      send_error(E_BAD_PACKET);
      continue;
    }
    if (buf[7] == T_RPC) rpc(buf + 9, len);
  }
}

void improv_start(void) {
  usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 512, .tx_buffer_size = 512};
  if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) return;
  usb_serial_jtag_vfs_use_driver();  // o log e os pacotes saem pelo mesmo caminho, sem se misturar no meio
  xTaskCreate(improv_task, "improv", 4096, NULL, 3, NULL);
}
