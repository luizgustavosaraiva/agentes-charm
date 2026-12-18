#include "settings.h"

#include "board_info.h"

#include <stdio.h>
#include <string.h>

#include "gestures.h"
#include "kv.h"
#include "os.h"
#include "server.h"
#include "update.h"
#include "wifi.h"

static const char *TAG = "ajustes";

settings_t settings = {
    .volume = 80,
    .brightness = 80,
    .screen_s = 30,
    .power_s = 0,  // nunca: desligado, o Lodi não consegue chamar o Charm
    .power_save = 1,
    .touch_talk = 0,
    .speak = 1,
    .alarm_hour = 7,
    .alarm_minute = 0,
    .timer_s = 5 * 60,
};

static const uint16_t SCREEN_OPTS[] = {15, 30, 60, 120, 300, 0};
static const uint16_t POWER_OPTS[] = {5 * 60, 15 * 60, 30 * 60, 60 * 60, 0};
#define N(a) (int)(sizeof(a) / sizeof((a)[0]))

void settings_load(void) {
  if (!kv_init()) LOGE(TAG, "armazenamento indisponível: valores padrão");
  settings_t s = settings;
  size_t len = sizeof s;
  // Versões novas acrescentam campos no fim: um registro mais curto mantém o padrão dos que faltam. Sem registro
  // (primeira vez): os valores padrão.
  if (kv_get_blob("ajustes", "v2", &s, &len) && len <= sizeof s) memcpy(&settings, &s, len);
  if (settings.notices > NOTICES_ALL) settings.notices = NOTICES_OFF;
  LOGI(TAG, "volume %u%%, brilho %u%%, tela %us, desligar %us, economia %u", settings.volume,
           settings.brightness, settings.screen_s, settings.power_s, settings.power_save);
}

void settings_save(void) {
  kv_set_blob("ajustes", "v2", &settings, sizeof settings);
}

const char *settings_label(setting_id_t id) {
  static const char *labels[] = {"Wi-Fi", "agentes.chat", "Volume", "Brilho", "Tela acesa", "Tela principal", "Desligar sozinho", "Poupar bateria", "Segurar tela fala", "Acender ao pegar", "Falar respostas", "Interromper falando", "Avisos dos agentes", "Resumo ao acordar", "Atualizar", "Testar a placa", "Desligar agora"};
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
    case SET_HOME: snprintf(out, size, settings.home_info ? "Com relógio" : "Agente"); break;
    case SET_POWER: duration(settings.power_s, out, size); break;
    case SET_POWER_SAVE: snprintf(out, size, settings.power_save ? "Sim" : "Não"); break;
    case SET_TOUCH_TALK: snprintf(out, size, settings.touch_talk ? "Sim" : "Não"); break;
    case SET_LIFT_WAKE:
      snprintf(out, size, "%s", !gestures_present() ? "Sem sensor" : settings.lift_wake ? "Sim" : "Não");
      break;
    case SET_SPEAK: snprintf(out, size, settings.speak ? "Sim" : "Só texto"); break;
    case SET_BARGE: snprintf(out, size, settings.barge ? "Sim · teste" : "Não"); break;
    case SET_NOTICES:
      snprintf(out, size, "%s", settings.notices == NOTICES_ALL      ? "Todos"
                                : settings.notices == NOTICES_URGENT ? "Só urgentes"
                                                                     : "Desligado");
      break;
    case SET_MORNING: snprintf(out, size, settings.morning ? "Sim" : "Não"); break;
    case SET_UPDATE:
      if (update_pending()) snprintf(out, size, "%s nova", update_pending());
      else snprintf(out, size, "versão " CHARM_FIRMWARE);
      break;
    case SET_SELFTEST: snprintf(out, size, "%s", ""); break;
    case SET_SHUTDOWN: snprintf(out, size, "%s", board()->pwr ? "ou segure PWR" : ""); break;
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
    case SET_HOME: settings.home_info = dir > 0; break;
    case SET_LIFT_WAKE: settings.lift_wake = gestures_present() && dir > 0; break;
    case SET_SPEAK: settings.speak = dir > 0; break;
    case SET_BARGE: settings.barge = dir > 0; break;
    case SET_NOTICES: {
      int v = settings.notices + dir;
      settings.notices = v < NOTICES_OFF ? NOTICES_OFF : v > NOTICES_ALL ? NOTICES_ALL : v;
      break;
    }
    case SET_MORNING: settings.morning = dir > 0; break;
    default: break;
  }
}
