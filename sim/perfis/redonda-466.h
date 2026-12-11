// Perfil de teste do Charm virtual, sem placa por trás: uma tela redonda AMOLED de 466×466 (o tamanho das redondas de
// 1,43" que vêm por aí). Serve para testar o núcleo numa tela redonda e densa antes de a placa chegar; o modelo e os
// pinos de verdade virão num boards/<placa>/board.h, com o driver dela na porta. Só os campos que o simulador lê.
#pragma once

#define BOARD_NAME "redonda-466"
#define BOARD_TITLE "Perfil de teste: redonda AMOLED 466×466"

#define BOARD_LCD_W 466
#define BOARD_LCD_H 466
#define BOARD_LCD_ROUND 1
#define BOARD_LCD_OLED 1
#define BOARD_LCD_WIDTH_UM 35000  // diâmetro estimado (~35 mm): confira na placa quando ela chegar

// Toque completo e só o BOOT, como a muma: o caso com menos botões.
#define BOARD_BTN_BOOT 0
#define BOARD_BTN_PLUS -1
#define BOARD_BTN_PWR -1
#define BOARD_PWR_USABLE 0
