#include "audio.h"
#include "audio_bus.h"

#include <math.h>
#include <string.h>

#include "board.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdlib.h>

static const char *TAG = "audio";
static esp_codec_dev_handle_t speaker, mic;

// Blocos de até 20 ms em estéreo, na RAM interna (DMA do I2S).
#define CHUNK_FRAMES (AUDIO_RATE / 50)
static int16_t *stereo;

static i2c_master_bus_handle_t bus_handle;
static esp_codec_dev_vol_curve_t vol_curve;
static int volume_percent = 80;
// Os codecs, o amplificador e o I2S ficam desligados sem som: ligados, o I2S prende o processador a 240 MHz e o
// amplificador e os codecs gastam alguns mA mesmo em silêncio. Religar leva poucos ms.
static volatile bool powered;
static volatile int64_t last_use_us;
#include "esp_timer.h"

static void power_up(void) {
  last_use_us = esp_timer_get_time();
  if (powered) return;
  esp_codec_dev_sample_info_t fmt = {.bits_per_sample = 16, .channel = 2, .sample_rate = AUDIO_RATE};
  esp_codec_dev_open(speaker, &fmt);
  if (mic != speaker) esp_codec_dev_open(mic, &fmt);  // um ES8311 sozinho é um aparelho só (entrada e saída)
  esp_codec_dev_set_in_gain(mic, 30.0);
  esp_codec_dev_set_vol_curve(speaker, &vol_curve);
  esp_codec_dev_set_out_mute(speaker, volume_percent <= 0);
  if (volume_percent > 0) esp_codec_dev_set_out_vol(speaker, volume_percent);
  powered = true;
}
i2c_master_bus_handle_t audio_i2c_bus(void) { return bus_handle; }

static i2c_master_bus_handle_t i2c_init(void) {
  i2c_master_bus_config_t c = {
      .i2c_port = I2C_NUM_0,
      .sda_io_num = BOARD_I2C_SDA,
      .scl_io_num = BOARD_I2C_SCL,
      .clk_source = I2C_CLK_SRC_DEFAULT,
      .glitch_ignore_cnt = 7,
      .flags.enable_internal_pullup = true,
  };
  i2c_master_bus_handle_t bus;
  ESP_ERROR_CHECK(i2c_new_master_bus(&c, &bus));
  return bus;
}

// Um barramento I2S em duplex: o ES8311 recebe pelo DOUT e o ES7210 envia pelo DIN.
static void i2s_init(i2s_chan_handle_t *tx, i2s_chan_handle_t *rx) {
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan.auto_clear = true;
  ESP_ERROR_CHECK(i2s_new_channel(&chan, tx, rx));
  i2s_std_config_t std = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg =
          {
              .mclk = BOARD_I2S_MCLK,
              .bclk = BOARD_I2S_BCLK,
              .ws = BOARD_I2S_WS,
              .dout = BOARD_I2S_DOUT,
              .din = BOARD_I2S_DIN,
          },
  };
  std.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(*tx, &std));
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(*rx, &std));
  // Os canais são ligados ao abrir os codecs (esp_codec_dev_open) e desligados ao fechar (audio_idle_tick).
}

void audio_init(void) {
  i2c_master_bus_handle_t bus = i2c_init();
  bus_handle = bus;
  i2s_chan_handle_t tx, rx;
  i2s_init(&tx, &rx);

  audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_NUM_0, .rx_handle = rx, .tx_handle = tx};
  const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
  const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();

  // Alto-falante: ES8311 no endereço 0x18 (0x30 na notação de 8 bits do componente).
  audio_codec_i2c_cfg_t out_i2c = {.port = I2C_NUM_0, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = bus};
  es8311_codec_cfg_t es8311 = {
      .ctrl_if = audio_codec_new_i2c_ctrl(&out_i2c),
      .gpio_if = gpio_if,
      // Sem ES7210 o microfone também é o do ES8311: ele faz as duas direções.
      .codec_mode = BOARD_MIC_ES7210 ? ESP_CODEC_DEV_WORK_MODE_DAC : ESP_CODEC_DEV_WORK_MODE_BOTH,
      .pa_pin = BOARD_PA_EN,
      .use_mclk = true,
      // Sem compensação do amplificador: 100% = DAC em 0 dB (o máximo limpo).
      .hw_gain = {.pa_voltage = 3.3, .codec_dac_voltage = 3.3},
  };
  esp_codec_dev_cfg_t out_cfg = {
      .dev_type = BOARD_MIC_ES7210 ? ESP_CODEC_DEV_TYPE_OUT : ESP_CODEC_DEV_TYPE_IN_OUT,
      .codec_if = es8311_codec_new(&es8311),
      .data_if = data_if,
  };
  speaker = esp_codec_dev_new(&out_cfg);

#if BOARD_MIC_ES7210
  // Microfones: ES7210 no endereço 0x40 (0x80 na notação de 8 bits), MIC1 e MIC2.
  audio_codec_i2c_cfg_t in_i2c = {.port = I2C_NUM_0, .addr = ES7210_CODEC_DEFAULT_ADDR, .bus_handle = bus};
  es7210_codec_cfg_t es7210 = {
      .ctrl_if = audio_codec_new_i2c_ctrl(&in_i2c),
      .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2,
  };
  esp_codec_dev_cfg_t in_cfg = {
      .dev_type = ESP_CODEC_DEV_TYPE_IN,
      .codec_if = es7210_codec_new(&es7210),
      .data_if = data_if,
  };
  mic = esp_codec_dev_new(&in_cfg);
#else
  mic = speaker;
#endif

  esp_codec_dev_sample_info_t fmt = {.bits_per_sample = 16, .channel = 2, .sample_rate = AUDIO_RATE};
  ESP_ERROR_CHECK(esp_codec_dev_open(speaker, &fmt) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL);
  if (mic != speaker) ESP_ERROR_CHECK(esp_codec_dev_open(mic, &fmt) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL);
  powered = true;
  last_use_us = esp_timer_get_time();
  esp_codec_dev_set_in_gain(mic, 30.0);
  // Curva perceptual: 10% = -40 dB, 50% = -12 dB, 80% = -4 dB, 100% = 0 dB; 0% = mudo.
  static esp_codec_dev_vol_map_t points[] = {
      {1, -60.0}, {10, -40.0}, {20, -28.0}, {30, -21.0}, {40, -16.0}, {50, -12.0},
      {60, -8.9}, {70, -6.2},  {80, -3.9},  {90, -1.8},  {100, 0.0},
  };
  vol_curve = (esp_codec_dev_vol_curve_t){.vol_map = points, .count = sizeof points / sizeof points[0]};
  esp_codec_dev_set_vol_curve(speaker, &vol_curve);

  stereo = heap_caps_malloc(CHUNK_FRAMES * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  assert(stereo);
  ESP_LOGI(TAG, "codecs prontos: alto-falante ES8311, %s (%d Hz)", BOARD_MIC_ES7210 ? "microfones ES7210" : "microfone ES8311", AUDIO_RATE);
}

void audio_volume(int percent) {
  volume_percent = percent;
  if (!powered) return;  // vale ao religar
  esp_codec_dev_set_out_mute(speaker, percent <= 0);
  if (percent > 0) esp_codec_dev_set_out_vol(speaker, percent);
}

void audio_speaker(int on) {
  if (powered) esp_codec_dev_set_out_mute(speaker, !on);
}

void audio_read(int16_t *mono, size_t frames) {
  power_up();
  while (frames > 0) {
    size_t n = frames < CHUNK_FRAMES ? frames : CHUNK_FRAMES;
    esp_codec_dev_read(mic, stereo, n * 2 * sizeof(int16_t));
    for (size_t i = 0; i < n; i++) mono[i] = stereo[2 * i];  // MIC1, canal esquerdo
    mono += n;
    frames -= n;
  }
}

void audio_write(const int16_t *mono, size_t frames) {
  power_up();
  while (frames > 0) {
    size_t n = frames < CHUNK_FRAMES ? frames : CHUNK_FRAMES;
    for (size_t i = 0; i < n; i++) stereo[2 * i] = stereo[2 * i + 1] = mono[i];
    esp_codec_dev_write(speaker, stereo, n * 2 * sizeof(int16_t));
    mono += n;
    frames -= n;
  }
}

void audio_touch(void) { last_use_us = esp_timer_get_time(); }

void audio_idle_tick(void) {
  if (!powered || esp_timer_get_time() - last_use_us < 3000000) return;
  esp_codec_dev_close(speaker);
  if (mic != speaker) esp_codec_dev_close(mic);
  powered = false;
  ESP_LOGI(TAG, "áudio desligado (sem som há 3 s)");
}

bool audio_powered(void) { return powered; }
