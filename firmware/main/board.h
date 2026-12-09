// A placa deste binário, escolhida na compilação (menu "Gadget agentes.chat" › Placa; boards/<placa>/sdkconfig.defaults).
// O núcleo só lê os nomes daqui: pinos, chips e o que cada placa tem. Uma placa nova é um arquivo em main/boards/.
#pragma once
#include "sdkconfig.h"

#if CONFIG_AG_BOARD_SPOTPEAR_154_MUMA
#include "boards/spotpear-154-muma.h"
#else
#include "boards/waveshare-154.h"
#endif

#define BOARD_HAS_PLUS (BOARD_BTN_PLUS >= 0)
#define BOARD_HAS_PWR (BOARD_BTN_PWR >= 0 && BOARD_PWR_USABLE)
#define BOARD_TOUCH_OWN_BUS (BOARD_TOUCH_SDA >= 0)

// O nome da placa fica gravado no binário: a atualização lê "AGBOARD=<placa>" e recusa o binário de outra placa.
extern const char board_tag[];
