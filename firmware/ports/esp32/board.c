#include "board.h"

// Lido pela atualização (update.c) e pelo servidor ao publicar: "AGBOARD=<placa>".
__attribute__((used)) const char board_tag[] = "AGBOARD=" BOARD_NAME;

static const board_info_t info = {
    .name = board_tag + 8,  // o nome dentro da marca: usar a marca a mantém no binário
    .title = BOARD_TITLE,
    .touch = true,  // as duas placas de hoje têm toque; touch_init() confirma na partida
    .plus = BOARD_HAS_PLUS,
    .pwr = BOARD_HAS_PWR,
    .display = {.w = BOARD_LCD_W, .h = BOARD_LCD_H, .round = BOARD_LCD_ROUND, .oled = BOARD_LCD_OLED,
                .width_um = BOARD_LCD_WIDTH_UM},
};

const board_info_t *board(void) { return &info; }
