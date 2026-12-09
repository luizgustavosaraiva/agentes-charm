// ota.h no ESP32: as partições ota_0/ota_1 e o retorno automático do bootloader.
#include "ota.h"

#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_ota_ops.h"

struct ota_job {
  const esp_partition_t *slot;
  esp_ota_handle_t handle;
};

ota_t ota_begin(size_t size) {
  const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
  if (!slot || size > slot->size) return NULL;
  ota_t o = calloc(1, sizeof *o);
  if (!o) return NULL;
  o->slot = slot;
  if (esp_ota_begin(slot, size, &o->handle) != ESP_OK) {
    free(o);
    return NULL;
  }
  return o;
}

bool ota_write(ota_t o, const void *data, size_t len) { return esp_ota_write(o->handle, data, len) == ESP_OK; }

bool ota_finish(ota_t o) {
  bool ok = esp_ota_end(o->handle) == ESP_OK && esp_ota_set_boot_partition(o->slot) == ESP_OK;
  free(o);
  return ok;
}

void ota_abort(ota_t o) {
  if (!o) return;
  esp_ota_abort(o->handle);
  free(o);
}

const char *ota_running_version(void) { return esp_app_get_description()->version; }

bool ota_pending_verify(void) {
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
         state == ESP_OTA_IMG_PENDING_VERIFY;
}

void ota_mark_good(void) { esp_ota_mark_app_valid_cancel_rollback(); }
void ota_mark_bad_and_reboot(void) { esp_ota_mark_app_invalid_rollback_and_reboot(); }

bool ota_failed_version(char *out, size_t size) {
  const esp_partition_t *bad = esp_ota_get_last_invalid_partition();
  esp_app_desc_t desc;
  if (!bad || esp_ota_get_partition_description(bad, &desc) != ESP_OK) return false;
  if (strcmp(desc.version, ota_running_version()) == 0) return false;
  strlcpy(out, desc.version, size);
  return true;
}
