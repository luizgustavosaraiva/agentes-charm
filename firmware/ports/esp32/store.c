// A área crua de core/outbox.c: a partição `storage` (partitions.csv), lida e gravada direto, sem sistema de arquivos.
#include "store.h"

#include "esp_partition.h"

static const esp_partition_t *part;

bool store_init(void) {
  if (!part)
    part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "storage");
  return part != NULL;
}

uint32_t store_size(void) { return part ? (uint32_t)(part->size / STORE_SECTOR * STORE_SECTOR) : 0; }

bool store_read(uint32_t off, void *out, size_t len) {
  return part && esp_partition_read(part, off, out, len) == ESP_OK;
}

bool store_write(uint32_t off, const void *data, size_t len) {
  return part && esp_partition_write(part, off, data, len) == ESP_OK;
}

bool store_erase(uint32_t off) { return part && esp_partition_erase_range(part, off, STORE_SECTOR) == ESP_OK; }
