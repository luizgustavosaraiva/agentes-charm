#include "display.h"

#include <string.h>

#include "board.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "display";
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t sent;

static bool on_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx) {
  BaseType_t woke = pdFALSE;
  xSemaphoreGiveFromISR(sent, &woke);
  return woke == pdTRUE;
}

// Faixas de 24 linhas em RAM interna com DMA: o framebuffer completo fica na PSRAM.
#define BAND_ROWS 24
static uint16_t *band;

void display_backlight(uint8_t percent) {
  if (percent > 100) percent = 100;
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (1023u * percent) / 100u);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static void backlight_init(void) {
  ledc_timer_config_t t = {
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .duty_resolution = LEDC_TIMER_10_BIT,
      .timer_num = LEDC_TIMER_0,
      .freq_hz = 5000,
      .clk_cfg = LEDC_AUTO_CLK,
  };
  ESP_ERROR_CHECK(ledc_timer_config(&t));
  ledc_channel_config_t c = {
      .gpio_num = BOARD_LCD_BL,
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .channel = LEDC_CHANNEL_0,
      .timer_sel = LEDC_TIMER_0,
      .duty = 0,
      .flags.output_invert = BOARD_LCD_BL_INVERT,  // em placas que acendem a luz em nível baixo
  };
  ESP_ERROR_CHECK(ledc_channel_config(&c));
}

void display_init(void) {
  backlight_init();

  spi_bus_config_t bus = {
      .sclk_io_num = BOARD_LCD_SCLK,
      .mosi_io_num = BOARD_LCD_MOSI,
      .miso_io_num = -1,
      .quadwp_io_num = -1,
      .quadhd_io_num = -1,
      .max_transfer_sz = BOARD_LCD_W * BAND_ROWS * sizeof(uint16_t),
  };
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

  esp_lcd_panel_io_handle_t io;
  esp_lcd_panel_io_spi_config_t io_cfg = {
      .dc_gpio_num = BOARD_LCD_DC,
      .cs_gpio_num = BOARD_LCD_CS,
      .pclk_hz = BOARD_LCD_HZ,
      .lcd_cmd_bits = 8,
      .lcd_param_bits = 8,
      .spi_mode = 0,
      .trans_queue_depth = 4,
      .on_color_trans_done = on_sent,
  };
  sent = xSemaphoreCreateBinary();
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io));

  esp_lcd_panel_dev_config_t dev = {
      .reset_gpio_num = BOARD_LCD_RST,
      .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
      .bits_per_pixel = 16,
  };
  ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &dev, &panel));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));
  ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

  band = heap_caps_malloc(BOARD_LCD_W * BAND_ROWS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  assert(band);
  ESP_LOGI(TAG, "ST7789 %dx%d pronto", BOARD_LCD_W, BOARD_LCD_H);
}

static bool asleep;  // painel dormindo: nada vai pelo SPI (a imagem segue no fb e é enviada ao acordar)

static uint32_t generation;
uint32_t display_generation(void) { return generation; }

// Espelho do painel para o print: ligado no primeiro pedido, desligado 2 min depois do último.
#define MIRROR_IDLE_US (120LL * 1000 * 1000)
static uint16_t *mirror;
static int64_t mirror_until;
static const uint16_t *last_fb;
static SemaphoreHandle_t mirror_lock;

// Copia para o espelho o retângulo de `w`×`h` do quadro em (sx, sy), que o painel passa a mostrar em (dx, dy). Sem
// pedidos há 2 min, o espelho sai.
static void mirror_copy(const uint16_t *fb, int sx, int sy, int dx, int dy, int w, int h) {
  last_fb = fb;
  if (!mirror) return;
  xSemaphoreTake(mirror_lock, portMAX_DELAY);
  if (esp_timer_get_time() > mirror_until) {
    heap_caps_free(mirror);
    mirror = NULL;
  } else {
    for (int r = 0; r < h; r++)
      memcpy(mirror + (dy + r) * BOARD_LCD_W + dx, fb + (sy + r) * BOARD_LCD_W + sx, w * sizeof(uint16_t));
  }
  xSemaphoreGive(mirror_lock);
}

bool display_snapshot(uint16_t *out, bool *sleeping) {
  if (!mirror_lock) mirror_lock = xSemaphoreCreateMutex();
  if (!mirror_lock || !last_fb) return false;
  xSemaphoreTake(mirror_lock, portMAX_DELAY);
  if (!mirror) {
    // Primeiro pedido: começa do framebuffer (pode pegar um quadro no meio do desenho; os seguintes são exatos).
    mirror = heap_caps_malloc(BOARD_LCD_W * BOARD_LCD_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (mirror) memcpy(mirror, last_fb, BOARD_LCD_W * BOARD_LCD_H * sizeof(uint16_t));
  }
  bool ok = mirror != NULL;
  if (ok) {
    mirror_until = esp_timer_get_time() + MIRROR_IDLE_US;
    memcpy(out, mirror, BOARD_LCD_W * BOARD_LCD_H * sizeof(uint16_t));
  }
  xSemaphoreGive(mirror_lock);
  if (sleeping) *sleeping = asleep;
  return ok;
}

void display_flush(const uint16_t *fb) {
  generation++;
  mirror_copy(fb, 0, 0, 0, 0, BOARD_LCD_W, BOARD_LCD_H);
  if (asleep) return;
  for (int y = 0; y < BOARD_LCD_H; y += BAND_ROWS) {
    int rows = BOARD_LCD_H - y < BAND_ROWS ? BOARD_LCD_H - y : BAND_ROWS;
    memcpy(band, fb + y * BOARD_LCD_W, BOARD_LCD_W * rows * sizeof(uint16_t));
    // draw_bitmap é assíncrono (DMA): a faixa só é reaproveitada depois de enviada.
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, BOARD_LCD_W, y + rows, band));
    xSemaphoreTake(sent, portMAX_DELAY);
  }
}

// Envia o retângulo de `w`×`h` do quadro que começa em (sx, sy) para (dx, dy) do painel, em faixas da DMA. O espelho
// do print acompanha o que o painel mostra.
static void send_rect(const uint16_t *fb, int sx, int sy, int dx, int dy, int w, int h) {
  mirror_copy(fb, sx, sy, dx, dy, w, h);
  if (asleep) return;
  // A faixa de DMA leva BAND_ROWS linhas inteiras; um retângulo estreito cabe em mais linhas por envio.
  const int per_band = BOARD_LCD_W * BAND_ROWS / w;
  for (int y = 0; y < h; y += per_band) {
    int rows = h - y < per_band ? h - y : per_band;
    for (int r = 0; r < rows; r++) memcpy(band + r * w, fb + (sy + y + r) * BOARD_LCD_W + sx, w * sizeof(uint16_t));
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, dx, dy + y, dx + w, dy + y + rows, band));
    xSemaphoreTake(sent, portMAX_DELAY);
  }
}

void display_flush_rect(const uint16_t *fb, int x0, int y0, int x1, int y1) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > BOARD_LCD_W) x1 = BOARD_LCD_W;
  if (y1 > BOARD_LCD_H) y1 = BOARD_LCD_H;
  if (x1 <= x0 || y1 <= y0) return;
  send_rect(fb, x0, y0, x0, y0, x1 - x0, y1 - y0);
}

void display_blit(const uint16_t *fb, int src_x, int src_y, int dst_x, int dst_y, int w, int h) {
  // O corte vale para a origem e o destino ao mesmo tempo.
  int cut_x = -(src_x < dst_x ? src_x : dst_x), cut_y = -(src_y < dst_y ? src_y : dst_y);
  if (cut_x < 0) cut_x = 0;
  if (cut_y < 0) cut_y = 0;
  src_x += cut_x, dst_x += cut_x, w -= cut_x;
  src_y += cut_y, dst_y += cut_y, h -= cut_y;
  int right = src_x > dst_x ? src_x : dst_x, bottom = src_y > dst_y ? src_y : dst_y;
  if (right + w > BOARD_LCD_W) w = BOARD_LCD_W - right;
  if (bottom + h > BOARD_LCD_H) h = BOARD_LCD_H - bottom;
  if (w <= 0 || h <= 0) return;
  generation++;
  send_rect(fb, src_x, src_y, dst_x, dst_y, w, h);
}

void display_sleep(bool sleep) {
  generation++;
  // O ST7789 dormindo gasta microampères; acordar pede 120 ms antes de desenhar de novo.
  esp_lcd_panel_disp_sleep(panel, sleep);
  asleep = sleep;
  if (!sleep) vTaskDelay(pdMS_TO_TICKS(120));
}
