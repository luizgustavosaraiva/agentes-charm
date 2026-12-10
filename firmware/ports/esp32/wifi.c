#include "os.h"
#include "wifi.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "wifi";

BIG_STATIC static wifi_network_t saved[WIFI_MAX_NETWORKS];
static int saved_count;
static wifi_status_t status = {.state = WIFI_NO_NETWORKS};
static SemaphoreHandle_t lock;
static int drops, last_reason;  // para o diagnóstico (stats): quedas e o último motivo
static TaskHandle_t worker;
static char setup_ssid[33], setup_pass[16];
static bool setup_on;
static char prefer[33];  // a rede que a pessoa escolheu no menu, tentada primeiro uma vez

#define KICK 1  // notificação para a tarefa procurar e conectar

// ---- redes salvas ---------------------------------------------------------

static void load(void) {
  nvs_handle_t h;
  saved_count = 0;
  if (nvs_open("wifi", NVS_READONLY, &h) != ESP_OK) return;
  size_t len = sizeof saved;
  if (nvs_get_blob(h, "nets", saved, &len) == ESP_OK) saved_count = len / sizeof saved[0];
  nvs_close(h);
}

static void store(void) {
  nvs_handle_t h;
  if (nvs_open("wifi", NVS_READWRITE, &h) != ESP_OK) return;
  if (saved_count) nvs_set_blob(h, "nets", saved, saved_count * sizeof saved[0]);
  else nvs_erase_key(h, "nets");
  nvs_commit(h);
  nvs_close(h);
}

int wifi_networks(wifi_network_t out[WIFI_MAX_NETWORKS]) {
  xSemaphoreTake(lock, portMAX_DELAY);
  memcpy(out, saved, sizeof saved);
  int n = saved_count;
  xSemaphoreGive(lock);
  return n;
}

bool wifi_save_network(const char *ssid, const char *pass) {
  if (!ssid[0] || strlen(ssid) > 32 || strlen(pass) > 64) return false;
  xSemaphoreTake(lock, portMAX_DELAY);
  int i = 0;
  while (i < saved_count && strcmp(saved[i].ssid, ssid) != 0) i++;
  bool ok = i < WIFI_MAX_NETWORKS;
  if (ok) {
    strlcpy(saved[i].ssid, ssid, sizeof saved[i].ssid);
    strlcpy(saved[i].pass, pass, sizeof saved[i].pass);
    if (i == saved_count) saved_count++;
    store();
  }
  xSemaphoreGive(lock);
  if (ok) ESP_LOGI(TAG, "rede salva: %s (%d de %d)", ssid, saved_count, WIFI_MAX_NETWORKS);
  return ok;
}

void wifi_forget_network(const char *ssid) {
  xSemaphoreTake(lock, portMAX_DELAY);
  for (int i = 0; i < saved_count; i++)
    if (strcmp(saved[i].ssid, ssid) == 0) {
      memmove(&saved[i], &saved[i + 1], (saved_count - i - 1) * sizeof saved[0]);
      saved_count--;
      store();
      break;
    }
  xSemaphoreGive(lock);
}

// ---- conexão ------------------------------------------------------------

wifi_status_t wifi_status(void) {
  xSemaphoreTake(lock, portMAX_DELAY);
  wifi_status_t s = status;
  xSemaphoreGive(lock);
  return s;
}

static void set_state(wifi_state_t st, const char *ssid) {
  xSemaphoreTake(lock, portMAX_DELAY);
  status.state = st;
  if (ssid) strlcpy(status.ssid, ssid, sizeof status.ssid);
  if (st != WIFI_CONNECTED) status.ip[0] = 0;
  xSemaphoreGive(lock);
}

int wifi_scan(wifi_seen_t *out, int max) {
  wifi_scan_config_t cfg = {.show_hidden = false};
  if (esp_wifi_scan_start(&cfg, true) != ESP_OK) return 0;
  uint16_t n = 0;
  esp_wifi_scan_get_ap_num(&n);
  if (n > 30) n = 30;
  wifi_ap_record_t *aps = calloc(n ? n : 1, sizeof *aps);
  esp_wifi_scan_get_ap_records(&n, aps);
  int count = 0;
  for (int i = 0; i < n && count < max; i++) {  // já vêm do sinal mais forte para o mais fraco
    if (!aps[i].ssid[0]) continue;
    bool dup = false;
    for (int j = 0; j < count; j++) dup |= strcmp(out[j].ssid, (char *)aps[i].ssid) == 0;
    if (dup) continue;
    strlcpy(out[count].ssid, (char *)aps[i].ssid, sizeof out[count].ssid);
    out[count].rssi = aps[i].rssi;
    out[count].open = aps[i].authmode == WIFI_AUTH_OPEN;
    count++;
  }
  free(aps);
  return count;
}

// Procura as redes à vista e tenta a salva de sinal mais forte.
static bool try_best(void) {
  BIG_STATIC static wifi_seen_t seen[20];
  int n = wifi_scan(seen, 20);
  if (prefer[0]) {  // a escolhida vai para a frente da fila
    for (int i = 1; i < n; i++)
      if (strcmp(seen[i].ssid, prefer) == 0) {
        wifi_seen_t chosen = seen[i];
        memmove(&seen[1], &seen[0], i * sizeof seen[0]);
        seen[0] = chosen;
      }
    prefer[0] = 0;
  }
  for (int i = 0; i < n; i++) {  // em ordem de sinal
    wifi_network_t net;
    bool known = false;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (int j = 0; j < saved_count && !known; j++)
      if (strcmp(saved[j].ssid, seen[i].ssid) == 0) {
        net = saved[j];
        known = true;
      }
    xSemaphoreGive(lock);
    if (!known) continue;
    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.sta.ssid, net.ssid, sizeof cfg.sta.ssid);
    strlcpy((char *)cfg.sta.password, net.pass, sizeof cfg.sta.password);
    cfg.sta.threshold.authmode = net.pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    cfg.sta.pmf_cfg.capable = true;
    cfg.sta.listen_interval = 3;  // só o sono máximo usa (cerca de 300 ms entre despertares)
    ESP_LOGI(TAG, "entrando em %s (%d dBm)", net.ssid, seen[i].rssi);
    if (!setup_on) set_state(WIFI_SEARCHING, net.ssid);
    // Sai de qualquer associação antes (o chip recusa conectar "por cima" e o Charm ficaria preso).
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) ESP_LOGW(TAG, "não deu para entrar em %s: %s", net.ssid, esp_err_to_name(err));
    return true;
  }
  return false;
}

// Tarefa que procura rede quando pedem (KICK) e, desconectado, a cada tentativa.
static void worker_task(void *arg) {
  int backoff_s = 2;
  for (;;) {
    uint32_t got = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(backoff_s * 1000));
    wifi_status_t s = wifi_status();
    bool online = s.ip[0] != 0;  // vale também durante o modo de configuração
    if (online && !got) {
      backoff_s = 2;
      continue;
    }
    // Associado, mas sem IP: o roteador não deu endereço (DHCP). Diz na tela e tenta de novo do zero.
    wifi_ap_record_t ap;
    if (!online && !got && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      ESP_LOGW(TAG, "em %s sem endereço IP; saindo para tentar de novo", (char *)ap.ssid);
      xSemaphoreTake(lock, portMAX_DELAY);
      snprintf(status.why, sizeof status.why, "%s não deu endereço ao Charm", (char *)ap.ssid);
      xSemaphoreGive(lock);
    }
    if (saved_count == 0) {
      if (!setup_on) set_state(WIFI_NO_NETWORKS, "");
      backoff_s = 30;
      continue;
    }
    if (online) esp_wifi_disconnect();
    if (!try_best()) {
      if (!setup_on) set_state(WIFI_SEARCHING, "");
      backoff_s = backoff_s < 60 ? backoff_s * 2 : 60;
    } else {
      backoff_s = 15;  // tempo para entrar antes de tentar de novo
    }
  }
}

void wifi_reconnect(void) { xTaskNotifyGive(worker); }

void wifi_connect_to(const char *ssid) {
  strlcpy(prefer, ssid, sizeof prefer);
  wifi_reconnect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
    // IPv6 da rede de casa (SLAAC), além do IPv4: "Pedir para conectar" sai por ele quando há (net_has_ipv6).
    esp_netif_create_ip6_linklocal(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"));
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    wifi_event_sta_disconnected_t *d = data;
    ESP_LOGW(TAG, "fora da rede (motivo %d, %d dBm)", d->reason, d->rssi);
    if (status.state == WIFI_CONNECTED) drops++, last_reason = d->reason;  // caiu de uma rede em que estava
    char ssid[33];
    strlcpy(ssid, (const char *)d->ssid, sizeof ssid);
    xSemaphoreTake(lock, portMAX_DELAY);
    switch (d->reason) {  // o motivo em palavras, para a tela (wifi_err_reason_t)
      case WIFI_REASON_NO_AP_FOUND:
        snprintf(status.why, sizeof status.why, "A rede %s sumiu", ssid);
        break;
      case WIFI_REASON_BEACON_TIMEOUT:
        snprintf(status.why, sizeof status.why, "Sinal de %s perdido", ssid);
        break;
      case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
      case WIFI_REASON_HANDSHAKE_TIMEOUT:
      case WIFI_REASON_AUTH_FAIL:
      case WIFI_REASON_CONNECTION_FAIL:
        snprintf(status.why, sizeof status.why, "%s recusou a senha", ssid);
        break;
      case WIFI_REASON_ASSOC_LEAVE:
        status.why[0] = 0;  // fomos nós que saímos (trocando de rede)
        break;
      default:
        snprintf(status.why, sizeof status.why, "%s derrubou a conexão", ssid);
    }
    xSemaphoreGive(lock);
    if (!setup_on) set_state(saved_count ? WIFI_SEARCHING : WIFI_NO_NETWORKS, NULL);
    else {
      xSemaphoreTake(lock, portMAX_DELAY);
      status.ip[0] = 0;
      xSemaphoreGive(lock);
    }
  } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
    ESP_LOGW(TAG, "perdeu o endereço IP");
    xSemaphoreTake(lock, portMAX_DELAY);
    status.ip[0] = 0;
    if (!setup_on) status.state = WIFI_SEARCHING;
    xSemaphoreGive(lock);
    wifi_reconnect();
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *e = data;
    wifi_ap_record_t ap;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!setup_on) status.state = WIFI_CONNECTED;
    status.why[0] = 0;
    snprintf(status.ip, sizeof status.ip, IPSTR, IP2STR(&e->ip_info.ip));
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      strlcpy(status.ssid, (char *)ap.ssid, sizeof status.ssid);
      status.rssi = ap.rssi;
    }
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "conectado a %s, IP %s", status.ssid, status.ip);
  }
}

void improv_start(void);

void wifi_init(void) {
  lock = xSemaphoreCreateMutex();
  load();
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));  // as redes ficam na nossa NVS
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_event, NULL));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());

  // Nome e senha da rede de configuração: os 4 últimos dígitos do MAC e 8 letras/dígitos sorteados.
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  snprintf(setup_ssid, sizeof setup_ssid, "Charm-%02X%02X", mac[4], mac[5]);
  static const char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";  // sem 0/o, 1/l/i
  for (int i = 0; i < 8; i++) setup_pass[i] = alphabet[esp_random() % (sizeof alphabet - 1)];
  setup_pass[8] = 0;

  set_state(saved_count ? WIFI_SEARCHING : WIFI_NO_NETWORKS, "");
  ESP_LOGI(TAG, "%d rede(s) salva(s)", saved_count);
  for (int i = 0; i < saved_count; i++) ESP_LOGI(TAG, "  salva: %s", saved[i].ssid);
  xTaskCreate(worker_task, "wifi", 4096, NULL, 4, &worker);
  wifi_reconnect();
  improv_start();  // o Wi-Fi também pode chegar pelo cabo USB (improv.c)
}

// ---- modo de configuração -------------------------------------------------

const char *wifi_setup_ssid(void) { return setup_ssid; }
const char *wifi_setup_pass(void) { return setup_pass; }

void wifi_setup_start(void) {
  if (setup_on) return;
  setup_on = true;
  wifi_config_t ap = {0};
  strlcpy((char *)ap.ap.ssid, setup_ssid, sizeof ap.ap.ssid);
  strlcpy((char *)ap.ap.password, setup_pass, sizeof ap.ap.password);
  ap.ap.ssid_len = strlen(setup_ssid);
  ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
  ap.ap.max_connection = 2;
  ap.ap.channel = 6;
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  esp_wifi_set_config(WIFI_IF_AP, &ap);
  set_state(WIFI_SETUP, setup_ssid);
  ESP_LOGI(TAG, "modo de configuração: rede %s", setup_ssid);
}

void wifi_setup_stop(void) {
  if (!setup_on) return;
  setup_on = false;
  esp_wifi_set_mode(WIFI_MODE_STA);
  bool online = wifi_status().ip[0] != 0;
  set_state(online ? WIFI_CONNECTED : (saved_count ? WIFI_SEARCHING : WIFI_NO_NETWORKS), NULL);
  ESP_LOGI(TAG, "fim do modo de configuração");
  if (!online) wifi_reconnect();
}

void wifi_set_sleep(wifi_sleep_t mode) {
  static const wifi_ps_type_t ps[] = {WIFI_PS_NONE, WIFI_PS_MIN_MODEM, WIFI_PS_MAX_MODEM};
  if (esp_wifi_set_ps(ps[mode]) == ESP_OK) ESP_LOGI(TAG, "economia do rádio: %s", (const char *[]){"desligada", "mínima", "máxima"}[mode]);
}

int wifi_rssi(void) {
  wifi_ap_record_t ap;
  return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

int wifi_drops(void) { return drops; }
int wifi_last_reason(void) { return last_reason; }
