// Perfil de teste do Charm virtual, sem placa por trás: uma tela deitada de 240×135 e 1,14" (a do M5Stack Cardputer,
// onde um usuário pôs o agente à esquerda e o texto ao lado). Serve para testar as telas deitadas e pequenas; não há
// driver de placa para ela. Só os campos que o simulador lê.
#pragma once

#define BOARD_NAME "deitada-240x135"
#define BOARD_TITLE "Perfil de teste: deitada 240×135 (1,14\")"

#define BOARD_LCD_W 240
#define BOARD_LCD_H 135
#define BOARD_LCD_ROUND 0
#define BOARD_LCD_OLED 0
#define BOARD_LCD_WIDTH_UM 25240  // 1,14" na diagonal, em 16:9: 25,24 × 14,20 mm (9,5 px/mm)

// Toque completo e só o BOOT, como a muma.
#define BOARD_BTN_BOOT 0
#define BOARD_BTN_PLUS -1
#define BOARD_BTN_PWR -1
#define BOARD_PWR_USABLE 0
