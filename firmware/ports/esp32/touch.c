#include "touch_panel.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdlib.h>

#include "audio.h"
#include "audio_bus.h"
#include "board.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "toque";

#define CST816_ADDR 0x15
#define REG_GESTURE 0x01
#define REG_DIS_AUTO_SLEEP 0xFE


static i2c_master_dev_handle_t dev;

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

#define TOUCH_RST BOARD_TOUCH_RST  // reset do CST816 (cada placa diz o seu pino)

static int errors;          // leituras seguidas sem resposta
static int64_t last_reset;  // para não ficar resetando em laço

// Pulso de reset e sono automático desligado. Sem o pulso, o chip continua no estado de antes quando só o ESP32
// reinicia (gravar pelo cabo, OTA): se estava dormindo, o toque morre até tirar a bateria.
static bool wake_chip(void) {
  gpio_config_t rst = {.pin_bit_mask = 1ULL << TOUCH_RST, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&rst);
  gpio_set_level(TOUCH_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level(TOUCH_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(60));
  last_reset = now_ms();
  errors = 0;
  if (!dev) return false;
  uint8_t cmd[2] = {REG_DIS_AUTO_SLEEP, 1};
  for (int i = 0; i < 3; i++) {
    if (i2c_master_transmit(dev, cmd, 2, 50) == ESP_OK) return true;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

// Muitas leituras seguidas sem resposta com a tela acesa: reseta o chip de novo (no máximo a cada 5 s).
static void count_error(void) {
  if (++errors < 60 || now_ms() - last_reset < 5000) return;
  bool ok = wake_chip();
  ESP_LOGW(TAG, "toque sem resposta: chip reiniciado (%s)", ok ? "voltou" : "ainda calado");
}

// O barramento do toque: o dos codecs, ou um só dele nas placas em que o CST816 tem pinos próprios.
static i2c_master_bus_handle_t touch_bus(void) {
#if BOARD_TOUCH_OWN_BUS
  i2c_master_bus_config_t c = {
      .i2c_port = I2C_NUM_1,
      .sda_io_num = BOARD_TOUCH_SDA,
      .scl_io_num = BOARD_TOUCH_SCL,
      .clk_source = I2C_CLK_SRC_DEFAULT,
      .glitch_ignore_cnt = 7,
      .flags.enable_internal_pullup = true,
  };
  i2c_master_bus_handle_t bus;
  return i2c_new_master_bus(&c, &bus) == ESP_OK ? bus : NULL;
#else
  return audio_i2c_bus();
#endif
}

bool touch_panel_init(void) {
  i2c_master_bus_handle_t bus = touch_bus();
  if (!bus) return false;
  if (!bus || i2c_master_probe(bus, CST816_ADDR, 50) != ESP_OK) {
    ESP_LOGI(TAG, "sem toque (ou dormindo) em 0x%02x", CST816_ADDR);
    // Dormindo também não responde: tenta mesmo assim; um toque o acorda.
  }
  i2c_device_config_t c = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = CST816_ADDR, .scl_speed_hz = 100000};
  if (i2c_master_bus_add_device(bus, &c, &dev) != ESP_OK) return false;
  // Reset e sem sono automático: dormindo ele não responde à varredura.
  bool ok = wake_chip();
  ESP_LOGI(TAG, "CST816 %s", ok ? "pronto" : "não respondeu ainda");
  // Um chip adormecido não confirma cada leitura: sem isso o log enche.
  esp_log_level_set("i2c.master", ESP_LOG_NONE);
  return true;
}

int touch_panel_read(int *x, int *y) {
  if (!dev) return -1;
  uint8_t reg = REG_GESTURE, d[6];
  if (i2c_master_transmit_receive(dev, &reg, 1, d, sizeof d, 20) != ESP_OK) {
    count_error();
    return -1;
  }
  errors = 0;
  if (!(d[1] & 0x0F)) return 0;
  *x = ((d[2] & 0x0F) << 8) | d[3], *y = ((d[4] & 0x0F) << 8) | d[5];
  return 1;
}
