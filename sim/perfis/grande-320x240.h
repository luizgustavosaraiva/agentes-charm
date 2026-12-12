// Perfil de teste do Charm virtual, sem placa por trás: uma tela de 320×240 e 2" (4:3, como a de muitas placas
// ESP32-S3 com tela maior). Serve para testar as telas maiores e mais largas que altas; não há driver de placa para
// ela. Só os campos que o simulador lê.
#pragma once

#define BOARD_NAME "grande-320x240"
#define BOARD_TITLE "Perfil de teste: 320×240 (2\")"

#define BOARD_LCD_W 320
#define BOARD_LCD_H 240
#define BOARD_LCD_ROUND 0
#define BOARD_LCD_OLED 0
#define BOARD_LCD_WIDTH_UM 40640  // 2" na diagonal, em 4:3: 40,64 × 30,48 mm (7,9 px/mm)

// Toque completo e os três botões, como a Waveshare.
#define BOARD_BTN_BOOT 0
#define BOARD_BTN_PLUS 1
#define BOARD_BTN_PWR 2
#define BOARD_PWR_USABLE 1
