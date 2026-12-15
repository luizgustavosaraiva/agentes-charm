// Spotpear ESP32-S3-1.54 "muma". ESP32-S3 com 8 MB de PSRAM octal, 16 MB de flash. Pinos conferidos com a
// definição pública da placa (projeto xiaozhi-esp32, placa sp-esp32-s3-1.54-muma) e com o firmware que veio nela.
#pragma once

#define BOARD_NAME "spotpear-154-muma"
#define BOARD_TITLE "Spotpear ESP32-S3-1.54 muma"

// Tela ST7789 240x240, cores invertidas, sem deslocamento.
#define BOARD_LCD_W 240
#define BOARD_LCD_H 240
#define BOARD_LCD_ROUND 0
#define BOARD_LCD_OLED 0
#define BOARD_LCD_WIDTH_UM 27720  // área ativa de 27,72 mm (1,54")
#define BOARD_LCD_SCLK 4
#define BOARD_LCD_MOSI 2
#define BOARD_LCD_CS 5
#define BOARD_LCD_DC 47
#define BOARD_LCD_RST 38
#define BOARD_LCD_BL 42
#define BOARD_LCD_BL_INVERT 1  // acende em nível baixo
#define BOARD_LCD_HZ (40 * 1000 * 1000)

// Energia: o GPIO3 mantém a placa ligada na bateria.
#define BOARD_PWR_LATCH 3
#define BOARD_BAT_ADC 1
#define BOARD_BAT_DIVIDER 2  // pelas leituras de referência da placa (cheia ≈ 2,07 V no pino)
#define BOARD_CHG_STAT 41
#define BOARD_CHG_ACTIVE_LEVEL 1  // alto enquanto carrega

// Só o BOOT chega ao processador. O PWR da placa corta a energia direto: o firmware não o usa, e nenhuma tela
// depende dele (o toque faz tudo).
#define BOARD_BTN_BOOT 0
#define BOARD_BTN_PLUS -1
#define BOARD_BTN_PWR -1
#define BOARD_PWR_USABLE 0

// I2C do codec e I2S do áudio: um ES8311 faz o alto-falante e o microfone.
#define BOARD_I2C_SDA 15
#define BOARD_I2C_SCL 14
#define BOARD_I2S_MCLK 16
#define BOARD_I2S_BCLK 9
#define BOARD_I2S_WS 45
#define BOARD_I2S_DOUT 8   // para o ES8311
#define BOARD_I2S_DIN 10   // do ES8311
#define BOARD_PA_EN 46
#define BOARD_MIC_ES7210 0
// A referência do cancelamento de eco: o ES8311 devolve o próprio DAC no canal direito do I2S (registro 0x44 = 0x58,
// o padrão do driver), ao lado do microfone no esquerdo.
#define BOARD_AEC_REF 1
// Sem acelerômetro.
#define BOARD_IMU_ADDR -1

// Toque CST816 num I2C só dele.
#define BOARD_TOUCH_SDA 11
#define BOARD_TOUCH_SCL 7
#define BOARD_TOUCH_RST 6
#define BOARD_TOUCH_INT 12
