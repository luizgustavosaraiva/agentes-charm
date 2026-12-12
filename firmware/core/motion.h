// As transições entre telas: a tela nova entra deslizando por cima da que está no painel, do lado de onde o gesto
// veio (o menu sobe de baixo, um app entra pela direita, voltar vem da esquerda). Servem para a pessoa saber de onde
// veio e para onde vai; não há quadro extra: a tela nova já está desenhada inteira no framebuffer, e cada passo só
// manda ao painel a parte dela que já entrou, no lugar onde ela está (display_blit). A tela de baixo fica parada no
// painel, sem ser desenhada de novo.
//
// Desligadas com a tela apagada e com a bateria fraca (motion_allow): a tela nova vai inteira de uma vez, como antes.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  MOTION_NONE,
  MOTION_FROM_BOTTOM,  // sobe de baixo (abrir o menu, uma tela por cima)
  MOTION_FROM_TOP,     // desce de cima (fechar o menu ou uma tela por cima, voltando à de baixo)
  MOTION_FROM_RIGHT,   // entra pela direita (abrir um app, o próximo agente, a próxima página)
  MOTION_FROM_LEFT,    // entra pela esquerda (voltar, o agente anterior, a página anterior)
} motion_t;

// Liga ou desliga as transições (desligadas, present() manda a tela inteira de uma vez).
void motion_allow(bool on);
bool motion_allowed(void);

// O próximo present() traz a tela nova deslizando. `motion_next_band` desliza só as linhas de y0 a y1-1 (pixels);
// as outras vão como estão (a barra de status da tela principal, por exemplo, fica no lugar).
void motion_next(motion_t m);
void motion_next_band(motion_t m, int y0, int y1);
// Esquece a transição pedida (a tela mudou de ideia antes de mostrar).
void motion_cancel(void);
// Se há uma transição pedida esperando o próximo present().
bool motion_pending(void);

// Mostra o framebuffer inteiro: com a transição pedida (e permitida), deslizando; senão, de uma vez (display_flush).
void present(const uint16_t *fb);

// O custo da última transição, para o diagnóstico e os testes: quantos passos, quanto tempo e quantos pixels foram
// ao painel.
typedef struct {
  int frames;
  int64_t first_us;  // até o primeiro passo estar no painel (o tempo de resposta que a pessoa vê)
  int64_t us;        // a transição inteira
  int64_t px;
} motion_stats_t;
void motion_last(motion_stats_t *out);
