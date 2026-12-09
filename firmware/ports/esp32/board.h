// A placa deste binário, escolhida na compilação (menu "Gadget agentes.chat" › Placa; boards/<placa>/sdkconfig.defaults).
// Só a porta lê os pinos daqui; o núcleo vê a placa por board() (board_info.h). Uma placa nova é uma pasta em
// boards/ com o board.h e o sdkconfig.defaults dela.
#pragma once
#include "sdkconfig.h"

#if CONFIG_AG_BOARD_SPOTPEAR_154_MUMA
#include "spotpear-154-muma/board.h"
#else
#include "waveshare-154/board.h"
#endif

#define BOARD_HAS_PLUS (BOARD_BTN_PLUS >= 0)
#define BOARD_HAS_PWR (BOARD_BTN_PWR >= 0 && BOARD_PWR_USABLE)
#define BOARD_TOUCH_OWN_BUS (BOARD_TOUCH_SDA >= 0)

#include "board_info.h"
