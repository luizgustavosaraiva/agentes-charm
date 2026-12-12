#include "power.h"

#include "audio.h"
#include "board.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

static const char *TAG = "energia";
#define DIVIDER BOARD_BAT_DIVIDER  // o divisor de tensão da célula na placa

static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cali;
static adc_channel_t channel;
static power_t now;
static float filtered;  // mV, média móvel

// Curva de repouso típica de uma célula Li-ion: quase toda a carga fica entre 3,7 e 4,0 V.
static uint8_t percent_of(uint16_t mv) {
  static const uint16_t MV[] = {3300, 3610, 3690, 3730, 3770, 3800, 3840, 3870, 3950, 4020, 4110, 4200};
  static const uint8_t PCT[] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  if (mv <= MV[0]) return 0;
  for (int i = 1; i < 12; i++)
    if (mv < MV[i]) return PCT[i - 1] + (uint32_t)(mv - MV[i - 1]) * (PCT[i] - PCT[i - 1]) / (MV[i] - MV[i - 1]);
  return 100;
}

static int read_mv(void) {
  int total = 0, n = 0;
  for (int i = 0; i < 16; i++) {
    int raw;
    if (adc_oneshot_read(adc, channel, &raw) == ESP_OK) total += raw, n++;
  }
  if (!n) return -1;
  int mv;
  if (!cali || adc_cali_raw_to_voltage(cali, total / n, &mv) != ESP_OK) return -1;
  return mv * DIVIDER;
}

void power_init(void) {
  // Solto, o pino fica no nível de "não carregando" (puxado para o lado oposto ao ativo).
  gpio_config_t in = {.pin_bit_mask = 1ULL << BOARD_CHG_STAT,
                      .mode = GPIO_MODE_INPUT,
                      .pull_up_en = BOARD_CHG_ACTIVE_LEVEL == 0,
                      .pull_down_en = BOARD_CHG_ACTIVE_LEVEL == 1};
  gpio_config(&in);
  adc_unit_t unit;
  adc_oneshot_io_to_channel(BOARD_BAT_ADC, &unit, &channel);
  adc_oneshot_unit_init_cfg_t init = {.unit_id = unit};
  adc_oneshot_new_unit(&init, &adc);
  adc_oneshot_chan_cfg_t ch = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
  adc_oneshot_config_channel(adc, channel, &ch);
  adc_cali_curve_fitting_config_t cc = {.unit_id = unit, .chan = channel, .atten = ch.atten, .bitwidth = ADC_BITWIDTH_DEFAULT};
  if (adc_cali_create_scheme_curve_fitting(&cc, &cali) != ESP_OK) cali = NULL;
  filtered = 0;
  power_update();
}

#define REST_MS 60000
static int64_t loaded_until_us;

void power_update(void) {
  int mv = read_mv();
  now.charging = gpio_get_level(BOARD_CHG_STAT) == BOARD_CHG_ACTIVE_LEVEL;
  now.usb = now.charging || usb_serial_jtag_is_connected();
  // Sem célula, a entrada flutua: abaixo de 2,8 V ou acima de 4,5 V não é uma bateria.
  bool sane = mv >= 2800 && mv <= 4500;
  if (sane) {
    filtered = filtered < 1 ? mv : filtered * 0.8f + mv * 0.2f;
    now.mv = (uint16_t)filtered;
    // A porcentagem sai da tensão em repouso. Com o som ligado (o amplificador e os codecs: a fala, a ligação) a
    // tensão cai, e volta em até um minuto depois. Então, na bateria, ela só desce com uma leitura tirada com o som
    // desligado há pelo menos REST_MS. Uma leitura sob carga não trava um número baixo que a célula não tem. No USB,
    // só sobe. Para a segurança, quem desliga com a bateria acabando olha a tensão, e não a porcentagem.
    int64_t t_us = esp_timer_get_time();
    if (audio_powered()) loaded_until_us = t_us + REST_MS * 1000LL;
    bool rested = t_us >= loaded_until_us;
    uint8_t p = percent_of(now.mv);
    if (!now.battery) now.percent = p;
    else if (now.usb ? p > now.percent : rested && p < now.percent) now.percent = p;
  }
  now.battery = sane;
  static int64_t logged;
  int64_t t = esp_log_timestamp();
  if (t - logged > 60000 || !logged) {
    logged = t ? t : 1;
    ESP_LOGI(TAG, "célula %d mV (%u%%), %s%s", mv, now.percent, now.charging ? "carregando" : "sem carregar",
             now.usb ? ", no USB" : ", na bateria");
  }
}

power_t power_get(void) { return now; }
