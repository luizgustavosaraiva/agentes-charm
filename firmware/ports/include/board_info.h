// O que o núcleo precisa saber da placa: nome, tela e controles. Os pinos ficam na porta (boards/<placa>/board.h).
#pragma once
#include <stdbool.h>

// A tela é fixa por compilação (a do perfil): todas as placas de hoje são 240x240.
#ifndef SCREEN_W
#define SCREEN_W 240
#endif
#ifndef SCREEN_H
#define SCREEN_H 240
#endif

typedef struct {
  const char *name;   // "waveshare-154": vai no hello e na atualização
  const char *title;  // o nome bonito
  bool touch;         // tela de toque
  bool plus;          // botão "+"
  bool pwr;           // um botão PWR que o firmware lê (na muma ele corta a energia direto)
} board_info_t;

const board_info_t *board(void);
// O nome que fica gravado no binário ("AGBOARD=<placa>"): a atualização recusa o binário de outra placa.
extern const char board_tag[];
