#include "settings.h"
#include "board.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "server.h"
#include "update.h"
#include "wifi.h"

static const char *TAG = "ajustes";

settings_t settings = {
    .volume = 80,
    .brightness = 80,
    .screen_s = 30,
    .power_s = 0,  // nunca: desligado, o Lodi não consegue chamar o gadget
    .power_save = 1,
    .touch_talk = 0,
    .speak = 1,
};

static const uint16_t SCREEN_OPTS[] = {15, 30, 60, 120, 300, 0};
static const uint16_t POWER_OPTS[] = {5 * 60, 15 * 60, 30 * 60, 60 * 60, 0};
#define N(a) (int)(sizeof(a) / sizeof((a)[0]))

void settings_load(void) {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  nvs_handle_t h;
  if (nvs_open("ajustes", NVS_READONLY, &h) != ESP_OK) return;  // primeira vez: valores padrão
  settings_t s = settings;
  size_t len = sizeof s;
  // Versões novas acrescentam campos no fim: um registro mais curto mantém o padrão dos que faltam.
  if (nvs_get_blob(h, "v2", &s, &len) == ESP_OK && len <= sizeof s) memcpy(&settings, &s, len);
  nvs_close(h);
  ESP_LOGI(TAG, "volume %u%%, brilho %u%%, tela %us, desligar %us, economia %u", settings.volume,
           settings.brightness, settings.screen_s, settings.power_s, settings.power_save);
}

void settings_save(void) {
  nvs_handle_t h;
  if (nvs_open("ajustes", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_blob(h, "v2", &settings, sizeof settings);
  nvs_commit(h);
  nvs_close(h);
}

const char *settings_label(setting_id_t id) {
  static const char *labels[] = {"Wi-Fi", "agentes.chat", "Volume", "Brilho", "Tela acesa", "Desligar sozinho", "Poupar bateria", "Segurar tela fala", "Falar respostas", "Atualizar", "Desligar agora"};
  return id < SET_COUNT ? labels[id] : "";
}

static void duration(uint16_t s, char *out, int size) {
  if (s == 0) snprintf(out, size, "Nunca");
  else if (s < 60) snprintf(out, size, "%u s", s);
  else snprintf(out, size, "%u min", s / 60);
}

void settings_value_text(setting_id_t id, char *out, int size) {
  switch (id) {
    case SET_WIFI: {
      wifi_status_t w = wifi_status();
      snprintf(out, size, "%s", w.state == WIFI_CONNECTED ? w.ssid : w.state == WIFI_NO_NETWORKS ? "Configurar" : "Procurando");
      if (strlen(out) > 12) strcpy(out + 11, "…");  // nome longo de rede não invade o rótulo
      break;
    }
    case SET_SERVER: snprintf(out, size, "%s", server_paired() ? "Conectado" : "Conectar"); break;
    case SET_VOLUME: snprintf(out, size, "%u%%", settings.volume); break;
    case SET_BRIGHTNESS: snprintf(out, size, "%u%%", settings.brightness); break;
    case SET_SCREEN: duration(settings.screen_s, out, size); break;
    case SET_POWER: duration(settings.power_s, out, size); break;
    case SET_POWER_SAVE: snprintf(out, size, settings.power_save ? "Sim" : "Não"); break;
    case SET_TOUCH_TALK: snprintf(out, size, settings.touch_talk ? "Sim" : "Não"); break;
    case SET_SPEAK: snprintf(out, size, settings.speak ? "Sim" : "Só texto"); break;
    case SET_UPDATE:
      if (update_pending()) snprintf(out, size, "%s nova", update_pending());
      else snprintf(out, size, "versão " GADGET_FIRMWARE);
      break;
    case SET_SHUTDOWN: snprintf(out, size, "%s", BOARD_HAS_PWR ? "ou segure PWR" : ""); break;
    default: out[0] = 0;
  }
}

static uint16_t step_opt(const uint16_t *opts, int n, uint16_t cur, int dir) {
  int i = 0;
  while (i < n && opts[i] != cur) i++;
  if (i == n) return opts[0];
  i += dir;
  return opts[i < 0 ? 0 : (i >= n ? n - 1 : i)];
}

void settings_step(setting_id_t id, int dir) {
  switch (id) {
    case SET_VOLUME: {
      int v = settings.volume + dir * 10;
      settings.volume = v < 0 ? 0 : (v > 100 ? 100 : v);
      break;
    }
    case SET_BRIGHTNESS: {
      int v = settings.brightness + dir * 10;
      settings.brightness = v < 10 ? 10 : (v > 100 ? 100 : v);
      break;
    }
    case SET_SCREEN: settings.screen_s = step_opt(SCREEN_OPTS, N(SCREEN_OPTS), settings.screen_s, dir); break;
    case SET_POWER: settings.power_s = step_opt(POWER_OPTS, N(POWER_OPTS), settings.power_s, dir); break;
    case SET_POWER_SAVE: settings.power_save = dir > 0; break;
    case SET_TOUCH_TALK: settings.touch_talk = dir > 0; break;
    case SET_SPEAK: settings.speak = dir > 0; break;
    default: break;
  }
}
