// sys.h no ESP32: a trava de energia, a gerência de energia (DFS e sono leve), o desligar (sono profundo) e o SNTP.
#include "sys.h"

#include "board.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sys";
static esp_pm_lock_handle_t awake_lock, fast_lock;

void sys_power_latch(bool on) {
  // A trava (GPIO2 na Waveshare, GPIO3 na muma) segura o caminho da bateria: sem ela a placa desliga fora do USB.
  gpio_hold_dis(BOARD_PWR_LATCH);  // preso durante o sono no USB (sys_power_off)
  gpio_config_t c = {.pin_bit_mask = 1ULL << BOARD_PWR_LATCH, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&c);
  gpio_set_level(BOARD_PWR_LATCH, on);
}

// O processador fica entre 80 e 240 MHz (sobe só para desenhar, gravar ou tocar). Na bateria, com a tela apagada e
// sem conversa, o chip cochila (light sleep): o Wi-Fi acorda a cada poucos beacons para receber o servidor, e
// qualquer botão acorda na hora. Os pinos da trava de energia, da tela, do amplificador e do I2C ficam presos.
bool sys_pm_init(void) {
  esp_pm_config_t pm = {.max_freq_mhz = 240, .min_freq_mhz = 80, .light_sleep_enable = true};
  if (esp_pm_configure(&pm) != ESP_OK) {
    ESP_LOGW(TAG, "sem gerenciamento de energia: o processador fica a 240 MHz");
    return false;
  }
  esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "acordado", &awake_lock);
  esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "rapido", &fast_lock);
  esp_pm_lock_acquire(awake_lock);  // só solta ao cochilar
  // -1 = a placa não tem o pino.
  static const int keep[] = {BOARD_PWR_LATCH, BOARD_LCD_CS,   BOARD_LCD_DC,    BOARD_LCD_RST,   BOARD_LCD_BL,
                             BOARD_PA_EN,     BOARD_I2C_SDA,  BOARD_I2C_SCL,   BOARD_TOUCH_RST, BOARD_TOUCH_SDA,
                             BOARD_TOUCH_SCL, BOARD_TOUCH_INT,
                             // Os botões e o carregador mantêm o pull-up no sono: é por eles que o chip acorda.
                             BOARD_BTN_BOOT,  BOARD_BTN_PLUS, BOARD_HAS_PWR ? BOARD_BTN_PWR : -1, BOARD_CHG_STAT};
  for (int i = 0; i < (int)(sizeof keep / sizeof *keep); i++)
    if (keep[i] >= 0) gpio_sleep_sel_dis(keep[i]);
  static const int keys[] = {BOARD_BTN_BOOT, BOARD_BTN_PLUS, BOARD_HAS_PWR ? BOARD_BTN_PWR : -1};
  for (int i = 0; i < 3; i++)
    if (keys[i] >= 0) gpio_wakeup_enable(keys[i], GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  ESP_LOGI(TAG, "energia: 80–240 MHz, cochilo na bateria com a tela apagada");
  return true;
}

void sys_fast(bool on) {
  if (!fast_lock) return;
  if (on) esp_pm_lock_acquire(fast_lock);
  else esp_pm_lock_release(fast_lock);
}

void sys_doze(bool on) {
  if (!awake_lock) return;
  if (on) esp_pm_lock_release(awake_lock);
  else esp_pm_lock_acquire(awake_lock);
}

void sys_power_off(void) {
  const int wake = BOARD_HAS_PWR ? BOARD_BTN_PWR : BOARD_BTN_BOOT;
  while (gpio_get_level(wake) == 0) vTaskDelay(pdMS_TO_TICKS(20));  // solto, senão acorda na hora
  gpio_hold_en(BOARD_PWR_LATCH);  // a trava fica alta durante o sono
  rtc_gpio_pullup_en(wake);
  esp_sleep_enable_ext0_wakeup(wake, 0);
  esp_deep_sleep_start();
}

void sys_clock_sync(void) {
  static bool started;
  if (started) return;
  esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  esp_netif_sntp_init(&c);
  started = true;
}
