// O acelerômetro QMI8658 (imu.h), no I2C dos codecs. Só o acelerômetro, a ±4 g e 31,25 Hz no modo normal (~130 µA,
// nada perto do que o ESP32 gasta), lido pela tarefa dos gestos; o giroscópio nunca liga. Desligado, o chip fica em
// power-down (~6 µA) com os registros guardados. Os números são do datasheet do QMI8658A (rev. A).
#include "imu.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "audio_bus.h"
#include "board.h"
#include "esp_log.h"

static const char *TAG = "imu";

#if BOARD_IMU_ADDR >= 0

#define REG_WHO_AM_I 0x00  // 0x05
#define REG_CTRL1 0x02     // interface: 0x40 = endereço que avança sozinho, little-endian, sem pinos de interrupção
#define REG_CTRL2 0x03     // acelerômetro: escala e ritmo
#define REG_CTRL5 0x06     // filtros
#define REG_CTRL7 0x08     // quais sensores ligam
#define REG_AX_L 0x35      // seis bytes: x, y, z (int16, o byte baixo primeiro)
#define REG_RESET 0x60
#define REG_RESET_DONE 0x4D  // 0x80 logo depois de um reset que deu certo

#define WHO_AM_I 0x05
#define CTRL1_BASE 0x40
#define CTRL1_SENSOR_DISABLE 0x01  // power-down (com CTRL7 = 0)
#define CTRL2_4G_31HZ 0x18         // ±4 g, 31,25 Hz, sem autoteste
#define CTRL7_ACCEL 0x01
#define LSB_PER_G 8192.0f          // a ±4 g
#define TURN_ON_MS 15              // o chip depois do reset ou de sair do power-down

// Os eixos da tela a partir dos do chip (imu.h quer x para a direita, y para cima, z saindo da tela): cada placa diz
// qual eixo do chip (1 x, 2 y, 3 z) e o sinal. Sem isso, os do chip.
#ifndef BOARD_IMU_X
#define BOARD_IMU_X 1
#define BOARD_IMU_Y 2
#define BOARD_IMU_Z 3
#endif

static i2c_master_dev_handle_t dev;

static bool put(uint8_t reg, uint8_t value) {
  uint8_t b[2] = {reg, value};
  return i2c_master_transmit(dev, b, 2, 50) == ESP_OK;
}

static bool get(uint8_t reg, uint8_t *out, size_t n) {
  return i2c_master_transmit_receive(dev, &reg, 1, out, n, 50) == ESP_OK;
}

bool imu_init(void) {
  i2c_master_bus_handle_t bus = audio_i2c_bus();
  if (!bus || i2c_master_probe(bus, BOARD_IMU_ADDR, 50) != ESP_OK) {
    ESP_LOGW(TAG, "QMI8658 não respondeu em 0x%02x", BOARD_IMU_ADDR);
    return false;
  }
  i2c_device_config_t c = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = BOARD_IMU_ADDR, .scl_speed_hz = 400000};
  if (i2c_master_bus_add_device(bus, &c, &dev) != ESP_OK) return false;
  uint8_t who = 0;
  if (!get(REG_WHO_AM_I, &who, 1) || who != WHO_AM_I) {
    ESP_LOGW(TAG, "em 0x%02x não é um QMI8658 (WHO_AM_I 0x%02x)", BOARD_IMU_ADDR, who);
    i2c_master_bus_rm_device(dev);
    dev = NULL;
    return false;
  }
  // Do zero: o ESP32 pode ter reiniciado com o chip ainda ligado (gravar pelo cabo, atualização).
  put(REG_RESET, 0xB0);
  uint8_t done = 0;
  for (int i = 0; i < 10 && done != 0x80; i++) {
    vTaskDelay(pdMS_TO_TICKS(10));
    get(REG_RESET_DONE, &done, 1);
  }
  if (done != 0x80) ESP_LOGW(TAG, "o reset não confirmou (0x%02x): seguindo", done);
  bool ok = put(REG_CTRL1, CTRL1_BASE | CTRL1_SENSOR_DISABLE) && put(REG_CTRL2, CTRL2_4G_31HZ) && put(REG_CTRL5, 0x00) &&
            put(REG_CTRL7, 0);
  ESP_LOGI(TAG, "QMI8658 %s", ok ? "pronto (dormindo até alguém precisar)" : "não aceitou a configuração");
  return ok;
}

void imu_power(bool on) {
  if (!dev) return;
  if (on) {
    put(REG_CTRL1, CTRL1_BASE);
    vTaskDelay(pdMS_TO_TICKS(TURN_ON_MS));
    put(REG_CTRL7, CTRL7_ACCEL);
  } else {
    put(REG_CTRL7, 0);
    put(REG_CTRL1, CTRL1_BASE | CTRL1_SENSOR_DISABLE);
  }
}

static float axis(const float chip[3], int which) {
  return which < 0 ? -chip[-which - 1] : chip[which - 1];
}

bool imu_read(float a[3]) {
  uint8_t b[6];
  if (!dev || !get(REG_AX_L, b, sizeof b)) return false;
  float chip[3];
  for (int i = 0; i < 3; i++) chip[i] = (int16_t)(b[2 * i] | b[2 * i + 1] << 8) / LSB_PER_G;
  a[0] = axis(chip, BOARD_IMU_X);
  a[1] = axis(chip, BOARD_IMU_Y);
  a[2] = axis(chip, BOARD_IMU_Z);
  return true;
}

#else  // a placa não tem

bool imu_init(void) {
  ESP_LOGI(TAG, "a placa não tem acelerômetro");
  return false;
}
void imu_power(bool on) { (void)on; }
bool imu_read(float a[3]) {
  (void)a;
  return false;
}

#endif
