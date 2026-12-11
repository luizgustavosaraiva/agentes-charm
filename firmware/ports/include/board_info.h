// O que o núcleo precisa saber da placa: nome, tela e controles. Os pinos ficam na porta (boards/<placa>/board.h).
#pragma once
#include <stdbool.h>
#include <stdint.h>

// A tela, como a porta a conhece: o núcleo monta o plano de desenho a partir disto (core/screen.h).
typedef struct {
  uint16_t w, h;      // pixels do painel
  bool round;         // redonda: só o círculo inscrito aparece
  bool oled;          // AMOLED (o preto apaga o pixel; uma imagem parada por muito tempo pode marcar)
  uint32_t width_um;  // a largura da área ativa, em micrômetros: a densidade, para medir toques em milímetros
} board_display_t;

typedef struct {
  const char *name;   // "waveshare-154": vai no hello e na atualização
  const char *title;  // o nome bonito
  bool touch;         // tela de toque
  bool plus;          // botão "+"
  bool pwr;           // um botão PWR que o firmware lê (na muma ele corta a energia direto)
  board_display_t display;
} board_info_t;

const board_info_t *board(void);

// Uma porta de uma tela só (a do ESP32: um binário por placa) diz a tela também na compilação, com -D:
//   PORT_DISPLAY_W         a largura do painel, em pixels (a mesma de display.w)
//   PORT_DISPLAY_WIDTH_UM  a largura da área ativa, em micrômetros (a mesma de display.width_um)
// Com elas, o núcleo escolhe as letras pela densidade na compilação (font.h), e o binário leva só as que a tela usa.
// Sem elas (o simulador, que faz qualquer tela), a mesma escolha é feita na partida.
// O nome que fica gravado no binário ("AGBOARD=<placa>"): a atualização recusa o binário de outra placa.
extern const char board_tag[];
