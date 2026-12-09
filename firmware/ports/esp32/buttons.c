#include "buttons.h"

#include "board.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static QueueHandle_t events;
static volatile bool slow;  // cochilando: lê a cada 50 ms (o botão também acorda o chip)
// -1: a placa não tem o botão (ou, como o PWR da muma, ele só corta a energia e o firmware não o lê).
static const int pins[BTN_COUNT] = {BOARD_BTN_BOOT, BOARD_BTN_PLUS, BOARD_HAS_PWR ? BOARD_BTN_PWR : -1};
static const char *names[BTN_COUNT] = {"BOOT", "PLUS", "PWR"};

const char *button_name(button_t b) { return b < BTN_COUNT ? names[b] : "?"; }

// Leitura a cada 10 ms com 3 leituras iguais para firmar (sem interrupção: simples e sem repique).
static void poll_task(void *arg) {
  bool stable[BTN_COUNT] = {0};
  int same[BTN_COUNT] = {0};
  for (;;) {
    for (int i = 0; i < BTN_COUNT; i++) {
      if (pins[i] < 0) continue;  // a placa não tem este botão
      bool down = gpio_get_level(pins[i]) == 0;
      if (down == stable[i]) {
        same[i] = 0;
        continue;
      }
      if (++same[i] >= (slow ? 2 : 3)) {
        stable[i] = down;
        same[i] = 0;
        button_event_t e = {.button = (button_t)i, .pressed = down};
        xQueueSend(events, &e, 0);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(slow ? 50 : 10));
  }
}

void buttons_init(void) {
  events = xQueueCreate(16, sizeof(button_event_t));
  for (int i = 0; i < BTN_COUNT; i++) {
    if (pins[i] < 0) continue;
    gpio_config_t c = {
        .pin_bit_mask = 1ULL << pins[i],
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&c);
  }
  xTaskCreate(poll_task, "buttons", 2048, NULL, 5, NULL);
}

bool buttons_wait(button_event_t *out, int ms) {
  return xQueueReceive(events, out, pdMS_TO_TICKS(ms)) == pdTRUE;
}

void buttons_slow(bool on) { slow = on; }
