// kv.h no ESP32: a NVS (os mesmos espaços e chaves de antes: um aparelho atualizado guarda o que tinha).
#include "kv.h"

#include "nvs.h"
#include "nvs_flash.h"

bool kv_init(void) {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    err = nvs_flash_init();
  }
  return err == ESP_OK;
}

bool kv_get_blob(const char *space, const char *key, void *out, size_t *len) {
  nvs_handle_t h;
  if (nvs_open(space, NVS_READONLY, &h) != ESP_OK) return false;
  bool ok = nvs_get_blob(h, key, out, len) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool kv_set_blob(const char *space, const char *key, const void *data, size_t len) {
  nvs_handle_t h;
  if (nvs_open(space, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_blob(h, key, data, len) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool kv_get_str(const char *space, const char *key, char *out, size_t size) {
  nvs_handle_t h;
  if (nvs_open(space, NVS_READONLY, &h) != ESP_OK) return false;
  size_t len = size;
  bool ok = nvs_get_str(h, key, out, &len) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool kv_set_str(const char *space, const char *key, const char *value) {
  nvs_handle_t h;
  if (nvs_open(space, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_str(h, key, value) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool kv_erase(const char *space, const char *key) {
  nvs_handle_t h;
  if (nvs_open(space, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_erase_key(h, key) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

void kv_erase_all(void) {
  nvs_flash_erase();
  nvs_flash_init();
}
