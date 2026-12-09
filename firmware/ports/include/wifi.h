#pragma once
#include <stdbool.h>
#include <stdint.h>

#define WIFI_MAX_NETWORKS 5

typedef struct {
  char ssid[33];
  char pass[65];
} wifi_network_t;

typedef enum {
  WIFI_NO_NETWORKS,  // nenhuma rede salva: precisa configurar
  WIFI_SEARCHING,    // procurando uma rede salva ou tentando entrar
  WIFI_CONNECTED,
  WIFI_SETUP,        // rede própria no ar para o celular configurar
} wifi_state_t;

typedef struct {
  wifi_state_t state;
  char ssid[33];     // rede atual (ou a do modo de configuração)
  char ip[16];
  int rssi;
  char why[64];      // por que caiu da última vez, em palavras ("" quando conectado)
} wifi_status_t;

void wifi_init(void);
wifi_status_t wifi_status(void);

// Redes salvas (NVS). wifi_save_network substitui a de mesmo nome; false se já há 5.
int wifi_networks(wifi_network_t out[WIFI_MAX_NETWORKS]);
bool wifi_save_network(const char *ssid, const char *pass);
void wifi_forget_network(const char *ssid);
// Procura de novo e entra na rede salva com melhor sinal.
void wifi_reconnect(void);

// Modo de configuração: rede "Charm-XXXX" com senha, portal no celular.
void wifi_setup_start(void);
void wifi_setup_stop(void);
const char *wifi_setup_ssid(void);
const char *wifi_setup_pass(void);
// O link de parear que a tela mostra agora: a configuração pelo USB (Improv Serial) o devolve à página de instalação.
void wifi_setup_next_url(const char *url);

// Redes à vista (para o assistente). Bloqueia alguns segundos.
typedef struct {
  char ssid[33];
  int8_t rssi;
  bool open;
} wifi_seen_t;
int wifi_scan(wifi_seen_t *out, int max);

// Economia de energia do rádio (modem sleep). Ver power.c.
typedef enum { WIFI_SLEEP_NONE, WIFI_SLEEP_MIN, WIFI_SLEEP_MAX } wifi_sleep_t;
void wifi_set_sleep(wifi_sleep_t mode);

// Sinal da rede atual em dBm (0 sem conexão).
int wifi_rssi(void);
// Entra nesta rede salva agora (se estiver à vista), em vez da de melhor sinal.
void wifi_connect_to(const char *ssid);
// Quantas vezes caiu de uma rede em que estava, e o último motivo (wifi_err_reason_t), para o diagnóstico.
int wifi_drops(void);
int wifi_last_reason(void);
