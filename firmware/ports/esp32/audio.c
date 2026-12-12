#include "audio.h"
#include "audio_bus.h"

#include <math.h>
#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "os.h"
#include <stdlib.h>

static const char *TAG = "audio";
static esp_codec_dev_handle_t speaker, mic;

// Blocos de até 20 ms em estéreo. Um para ler e outro para tocar: na ligação o microfone e o alto-falante andam ao
// mesmo tempo, em tarefas diferentes, e um bloco dividido misturava os dois. Ficam na PSRAM: o driver do I2S copia
// entre eles e os buffers de DMA dele (que são os da RAM interna), então estes não precisam de DMA.
#define CHUNK_FRAMES (AUDIO_RATE / 50)
BIG_STATIC static int16_t rx_stereo[CHUNK_FRAMES * 2], tx_stereo[CHUNK_FRAMES * 2];

static i2c_master_bus_handle_t bus_handle;
static esp_codec_dev_vol_curve_t vol_curve;
static int volume_percent = 80;
// Os codecs, o amplificador e o I2S ficam desligados sem som: ligados, o I2S prende o processador a 240 MHz e o
// amplificador e os codecs gastam alguns mA mesmo em silêncio. Religar leva poucos ms. A trava protege o liga e
// desliga: o microfone (a ligação) e o tocador podem pedir ao mesmo tempo.
static volatile bool powered;
static volatile int64_t last_use_us;
static SemaphoreHandle_t power_lock;
// Na ligação, as partes paradas descansam (audio_amp_rest, audio_mic_rest): o amplificador enquanto só se ouve, e o
// ES7210 (onde é um chip à parte) enquanto o agente fala sem ninguém ouvir por cima. Voltam sozinhas ao tocar e ao ler.
static volatile bool amp_resting, mic_resting;

// Os dois codecs abrem no mesmo formato, 16 bits em estéreo, e o microfone a 30 dB: o caminho da fala é o da 0.24.0.
// O esquerdo é o microfone (o MIC1 do ES7210, ou o do ES8311); no ES8311 sozinho, o direito é o DAC de volta, a
// referência do eco.
//
// Na Waveshare não há referência: o MIC3 do ES7210 (a saída de volta) só chega em TDM de 4 canais, e o TDM na entrada
// com o padrão de 2 canais na saída não forma o duplex no ESP-IDF 6 (o quadro de 64 bits não bate com o de 32,
// i2s_channel_try_to_constitute_duplex). Os dois lados ficavam mestres nos mesmos pinos de BCLK e WS, e o relógio
// que chegava aos codecs era o do último a configurar: a 0.25.0 piorou a fala por isso. A ligação lá interrompe pelo
// toque, como em toda placa sem referência.
static bool open_codecs(void) {
  esp_codec_dev_sample_info_t fmt = {.bits_per_sample = 16, .channel = 2, .sample_rate = AUDIO_RATE};
  bool ok = esp_codec_dev_open(speaker, &fmt) == ESP_CODEC_DEV_OK;
  // Um ES8311 sozinho é um aparelho só (entrada e saída).
  if (mic != speaker) ok &= esp_codec_dev_open(mic, &fmt) == ESP_CODEC_DEV_OK;
  esp_codec_dev_set_in_gain(mic, 30.0);
  amp_resting = mic_resting = false;
  return ok;
}

static void power_up(void) {
  last_use_us = esp_timer_get_time();
  if (powered) return;
  xSemaphoreTake(power_lock, portMAX_DELAY);
  if (!powered) {
    if (!open_codecs()) ESP_LOGW(TAG, "um codec não abriu ao religar");
    esp_codec_dev_set_vol_curve(speaker, &vol_curve);
    esp_codec_dev_set_out_mute(speaker, volume_percent <= 0);
    if (volume_percent > 0) esp_codec_dev_set_out_vol(speaker, volume_percent);
    powered = true;
  }
  xSemaphoreGive(power_lock);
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

// Um barramento I2S em duplex: o ES8311 recebe pelo DOUT e o microfone envia pelo DIN, no mesmo formato (veja
// open_codecs).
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
  power_lock = xSemaphoreCreateMutex();
  assert(power_lock);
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
      // Sem ES7210 o microfone também é o do ES8311: ele faz as duas direções (e devolve o DAC no canal direito,
      // a referência do eco: no_dac_ref fica falso).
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
  // Microfones: ES7210 no endereço 0x40 (0x80 na notação de 8 bits), MIC1 e MIC2 (o MIC1 é o que se lê).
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

  ESP_ERROR_CHECK(open_codecs() ? ESP_OK : ESP_FAIL);
  powered = true;
  last_use_us = esp_timer_get_time();
  // Curva perceptual: 10% = -40 dB, 50% = -12 dB, 80% = -4 dB, 100% = 0 dB; 0% = mudo.
  static esp_codec_dev_vol_map_t points[] = {
      {1, -60.0}, {10, -40.0}, {20, -28.0}, {30, -21.0}, {40, -16.0}, {50, -12.0},
      {60, -8.9}, {70, -6.2},  {80, -3.9},  {90, -1.8},  {100, 0.0},
  };
  vol_curve = (esp_codec_dev_vol_curve_t){.vol_map = points, .count = sizeof points / sizeof points[0]};
  esp_codec_dev_set_vol_curve(speaker, &vol_curve);

  ESP_LOGI(TAG, "codecs prontos: alto-falante ES8311, %s (%d Hz), referência do eco %s",
           BOARD_MIC_ES7210 ? "microfones ES7210" : "microfone ES8311", AUDIO_RATE,
           BOARD_AEC_REF ? "no canal direito" : "nenhuma");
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

bool audio_has_ref(void) { return BOARD_AEC_REF; }

void audio_amp_rest(void) {
  xSemaphoreTake(power_lock, portMAX_DELAY);
  if (powered && !amp_resting && BOARD_PA_EN >= 0) {
    gpio_set_level(BOARD_PA_EN, 0);
    amp_resting = true;
  }
  xSemaphoreGive(power_lock);
}

void audio_mic_rest(void) {
  xSemaphoreTake(power_lock, portMAX_DELAY);
  if (powered && !mic_resting && mic != speaker) {
    esp_codec_dev_close(mic);
    mic_resting = true;
  }
  xSemaphoreGive(power_lock);
}

// O que descansou volta antes de ler ou tocar.
static void wake_parts(bool want_mic, bool want_amp) {
  if (!(want_mic && mic_resting) && !(want_amp && amp_resting)) return;
  xSemaphoreTake(power_lock, portMAX_DELAY);
  if (powered && want_mic && mic_resting) {
    esp_codec_dev_sample_info_t fmt = {.bits_per_sample = 16, .channel = 2, .sample_rate = AUDIO_RATE};
    if (esp_codec_dev_open(mic, &fmt) != ESP_CODEC_DEV_OK) ESP_LOGW(TAG, "o microfone não reabriu");
    esp_codec_dev_set_in_gain(mic, 30.0);
    mic_resting = false;
  }
  if (powered && want_amp && amp_resting) {
    gpio_set_level(BOARD_PA_EN, 1);
    amp_resting = false;
  }
  xSemaphoreGive(power_lock);
}

void audio_read_ref(int16_t *mono, int16_t *ref, size_t frames) {
  power_up();
  wake_parts(true, false);
  while (frames > 0) {
    size_t n = frames < CHUNK_FRAMES ? frames : CHUNK_FRAMES;
    esp_codec_dev_read(mic, rx_stereo, n * 2 * sizeof(int16_t));
    for (size_t i = 0; i < n; i++) mono[i] = rx_stereo[2 * i];  // o microfone (MIC1, ou o esquerdo do ES8311)
    if (ref) {
      for (size_t i = 0; i < n; i++) ref[i] = BOARD_AEC_REF ? rx_stereo[2 * i + 1] : 0;
      ref += n;
    }
    mono += n;
    frames -= n;
  }
}

void audio_read(int16_t *mono, size_t frames) { audio_read_ref(mono, NULL, frames); }

void audio_write(const int16_t *mono, size_t frames) {
  power_up();
  wake_parts(false, true);
  while (frames > 0) {
    size_t n = frames < CHUNK_FRAMES ? frames : CHUNK_FRAMES;
    for (size_t i = 0; i < n; i++) tx_stereo[2 * i] = tx_stereo[2 * i + 1] = mono[i];
    esp_codec_dev_write(speaker, tx_stereo, n * 2 * sizeof(int16_t));
    mono += n;
    frames -= n;
  }
}

void audio_touch(void) { last_use_us = esp_timer_get_time(); }

void audio_idle_tick(void) {
  if (!powered || esp_timer_get_time() - last_use_us < 3000000) return;
  xSemaphoreTake(power_lock, portMAX_DELAY);
  if (powered && esp_timer_get_time() - last_use_us >= 3000000) {
    esp_codec_dev_close(speaker);
    if (mic != speaker && !mic_resting) esp_codec_dev_close(mic);
    powered = false;
    ESP_LOGI(TAG, "áudio desligado (sem som há 3 s)");
  }
  xSemaphoreGive(power_lock);
}

bool audio_powered(void) { return powered; }
