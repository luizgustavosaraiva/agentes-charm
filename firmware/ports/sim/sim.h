// A porta do simulador por dentro: a ponte com o programa que o hospeda (sim/host.ts). O núcleo não vê nada daqui.
//
// O núcleo roda nas suas tarefas (pthreads). O que ele pede para fora (abrir o WebSocket, enviar, um pedido HTTP,
// som para o alto-falante, registros, eventos) vira um registro numa fila de saída, que o hospedeiro esvazia com
// agsim_next(). O que vem de fora (eventos do WebSocket, respostas HTTP, toque, botões, microfone) o hospedeiro
// entrega chamando as funções agsim_* de sim/agsim.h.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
  OUT_WS_OPEN = 1,   // texto: a URL
  OUT_WS_SEND = 2,   // op + bytes
  OUT_WS_CLOSE = 3,
  OUT_HTTP = 4,      // id + "MÉTODO\nURL\nNome: valor\n...\n\n" + corpo
  OUT_LOG = 5,       // texto
  OUT_EVENT = 6,     // texto: "restart", "power_off", "ota <bytes>"...
  OUT_SPEAKER = 7,   // PCM 16 kHz mono
};

void sim_out(int kind, int id, int op, const void *data, size_t len);
// A tela do perfil (agsim_display): board()->display.
void sim_display(int w, int h, bool round, bool oled, int width_um);
// O diretório de estado do aparelho simulado (armazenamento, atualização).
const char *sim_state_dir(void);
// Guarda os alvos de toque da tela que acabou de ir para o painel (os que o núcleo desenhou), para agsim_targets.
void sim_targets_shown(void);
