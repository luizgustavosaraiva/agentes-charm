// A interface do simulador para o hospedeiro (sim/host.ts, por bun:ffi). Tudo em tipos simples.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Antes de começar: onde guardar o estado e o perfil da placa (boards/<placa>/board.h lido pelo hospedeiro).
void agsim_setup(const char *state_dir, const char *board, const char *title, int touch, int plus, int pwr);
// A tela do perfil, antes de ligar: pixels, redonda, AMOLED e a largura da área ativa (micrômetros). Sem esta chamada,
// a de 240×240 das placas de 1,54".
void agsim_display(int w, int h, int round, int oled, int width_um);
// Liga o aparelho: o núcleo (app_run) numa tarefa própria.
void agsim_start(void);

// O próximo registro de saída: devolve o tamanho (0 se não há) e preenche tipo, id e op. `buf` precisa de `cap`
// bytes; um registro maior que `cap` é cortado.
int agsim_next(uint8_t *buf, int cap, int32_t *kind, int32_t *id, int32_t *op);

// Rede (do hospedeiro para o núcleo). kind: 0 aberto, 1 fechado, 2 dados, 3 erro.
void agsim_ws_event(int kind, int op, const uint8_t *data, int len, int status);
void agsim_http_reply(int id, int status, const uint8_t *body, int len);

// A tela: copia o quadro (RGB565 com os bytes trocados, como no painel) e devolve a geração (muda a cada quadro).
uint32_t agsim_frame(uint8_t *out);
int agsim_screen_w(void);
int agsim_screen_h(void);
int agsim_backlight(void);

// Entradas.
void agsim_touch(int down, int x, int y);
void agsim_button(int button, int pressed);  // 0 BOOT, 1 PLUS, 2 PWR
void agsim_mic(const int16_t *pcm, int frames);  // entra na fila do microfone
void agsim_wifi(int connected);
void agsim_power(int mv, int percent, int charging, int usb);
// O cabo da página de instalação (o comando Improv 0x20): o servidor. 0 se inválido.
int agsim_connect(const char *server);
// O que o pedido de código deu, como "estado\tcódigo" em `out`; 0 enquanto não aconteceu.
int agsim_connect_result(char *out, int cap);
