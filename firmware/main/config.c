#include "config.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"

void config_server(char *out, int size) {
  nvs_handle_t h;
  size_t len = size;
  if (nvs_open("gadget", NVS_READONLY, &h) == ESP_OK) {
    esp_err_t err = nvs_get_str(h, "server", out, &len);
    nvs_close(h);
    if (err == ESP_OK) return;
  }
  strlcpy(out, CONFIG_DEFAULT_SERVER, size);
}

bool config_set_server(const char *url) {
  char clean[128];
  strlcpy(clean, url, sizeof clean);
  int n = strlen(clean);
  while (n && (clean[n - 1] == '/' || clean[n - 1] == ' ')) clean[--n] = 0;
  const char *host = strncmp(clean, "https://", 8) == 0 ? clean + 8 : strncmp(clean, "http://", 7) == 0 ? clean + 7 : NULL;
  if (!host || !host[0] || strchr(host, ' ')) return false;
  nvs_handle_t h;
  if (nvs_open("gadget", NVS_READWRITE, &h) != ESP_OK) return false;
  nvs_set_str(h, "server", clean);
  nvs_commit(h);
  nvs_close(h);
  ESP_LOGI("config", "servidor: %s", clean);
  return true;
}
