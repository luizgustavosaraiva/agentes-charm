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
// O nome que fica gravado no binário ("AGBOARD=<placa>"): a atualização recusa o binário de outra placa.
extern const char board_tag[];
