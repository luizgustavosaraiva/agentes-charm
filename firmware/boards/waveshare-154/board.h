// Waveshare ESP32-S3-LCD-1.54 (esquemático da Waveshare). ESP32-S3R8, 8 MB de PSRAM octal, 16 MB de flash.
#pragma once

#define BOARD_NAME "waveshare-154"
#define BOARD_TITLE "Waveshare ESP32-S3-LCD-1.54"

// Tela ST7789 240x240, SPI modo 0, cores invertidas, sem deslocamento.
#define BOARD_LCD_W 240
#define BOARD_LCD_H 240
#define BOARD_LCD_ROUND 0
#define BOARD_LCD_OLED 0
#define BOARD_LCD_WIDTH_UM 27720  // área ativa de 27,72 mm (1,54")
#define BOARD_LCD_SCLK 38
#define BOARD_LCD_MOSI 39
#define BOARD_LCD_CS 21
#define BOARD_LCD_DC 45
#define BOARD_LCD_RST 40
#define BOARD_LCD_BL 46        // luz de fundo (PWM)
#define BOARD_LCD_BL_INVERT 0  // acende em nível alto
#define BOARD_LCD_HZ (40 * 1000 * 1000)

// Energia: o GPIO2 mantém o caminho da bateria ligado e precisa subir no boot.
#define BOARD_PWR_LATCH 2
#define BOARD_BAT_ADC 1
#define BOARD_BAT_DIVIDER 3      // R27/R32 dividem a tensão da célula por 3
#define BOARD_CHG_STAT 3
#define BOARD_CHG_ACTIVE_LEVEL 0  // baixo enquanto carrega

// Botões (vão ao GND quando apertados). -1 = a placa não tem.
#define BOARD_BTN_BOOT 0  // falar
#define BOARD_BTN_PLUS 4  // cancelar, próximo
#define BOARD_BTN_PWR 5   // sair; segurado desliga
#define BOARD_PWR_USABLE 1  // o firmware lê o PWR (em outras placas ele só corta a energia)

// I2C dos codecs e do toque (mesmo barramento) e I2S do áudio.
#define BOARD_I2C_SDA 42
#define BOARD_I2C_SCL 41
#define BOARD_I2S_MCLK 8
#define BOARD_I2S_BCLK 9
#define BOARD_I2S_WS 10
#define BOARD_I2S_DOUT 12  // para o ES8311 (alto-falante)
#define BOARD_I2S_DIN 11   // do ES7210 (microfones)
#define BOARD_PA_EN 7      // amplificador NS4150B
#define BOARD_MIC_ES7210 1  // dois microfones num ES7210; sem ele, o microfone é o do ES8311
// Sem referência do cancelamento de eco: ela volta pelo MIC3 do ES7210, que só chega em TDM, e o TDM na entrada
// estragava o relógio do I2S (veja open_codecs em ports/esp32/audio.c). A ligação interrompe pelo toque.
#define BOARD_AEC_REF 0

// Acelerômetro e giroscópio QMI8658 no mesmo I2C (só o acelerômetro é usado: os gestos, em core/gestures.h).
#define BOARD_IMU_ADDR 0x6B
// Os eixos da tela a partir dos do chip (1 x, 2 y, 3 z; negativo inverte). O z do chip sai pelas costas da placa: com
// o z do chip, o Charm deitado na mesa com a tela para cima entrava em foco em 1 s, e virado para baixo não entrava.
// A tela para cima tem de dar z perto de +1 (o registro "gestos" mostra o z de cada gesto). Só o z decide algum gesto.
#define BOARD_IMU_X 1
#define BOARD_IMU_Y 2
#define BOARD_IMU_Z -3

// Toque CST816: no mesmo I2C dos codecs (-1 nos pinos próprios).
#define BOARD_TOUCH_SDA -1
#define BOARD_TOUCH_SCL -1
#define BOARD_TOUCH_RST 47
#define BOARD_TOUCH_INT -1
