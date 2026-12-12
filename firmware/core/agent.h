#pragma once
#include <stdbool.h>
#include <stdint.h>

// Um agente como o servidor o descreve: nome e aparência (cor, olhos, acessório).
typedef struct {
  char id[40];
  char name[40];
  char color[16];      // nome da paleta ("sky", "teal"…) ou "#rrggbb"
  char eyes[16];       // "round", "happy"…
  char accessory[16];  // "none", "headset"…
  uint32_t top, bottom;  // degradê que o servidor resolveu (0xRRGGBB); 0 e 0 = pela paleta
  bool right_hand;     // o braço direito (Lodi): sempre o primeiro da lista
  char no_ai[64];      // por que não responde agora ("Sem IA · conecte no app"); vazio: tem IA
} agent_t;

// Como o rosto está agora. `eyes` troca o estilo dos olhos (NULL = o do agente).
typedef struct {
  const char *eyes;
  float look_x, look_y;  // frações do corpo
  bool writing;          // olhos em traço, como quando o agente escreve
  bool blink;
  float turn_x, turn_y;  // -1..1: para onde a cabeça vira (a luz do corpo e os olhos acompanham)
  float squash;          // respiração: -1..1 (o corpo achata e alarga)
  const char *expression;  // "happy", "closed", "wink", "surprised", "dizzy", "heart", "star" ou NULL
  bool active;           // trabalhando: a antena pisca
  float t;               // segundos, para o que pisca
  // Profundidade (0 = plano, como nos cartões e na resposta; 1 = em camadas, na tela principal): o corpo flutua sobre
  // a própria sombra, e os planos (sombra, corpo, acessório, olhos) se deslocam em quantidades diferentes quando a
  // cabeça vira, como um 3D feito de planos.
  float depth;
  float lift;  // 0..1: quanto o corpo flutua acima do chão (a sombra encolhe e clareia)
} agent_pose_t;

// A vida de um agente parado no instante `t` (segundos), como idlePose do app: vira o olhar, pisca, respira, flutua e
// às vezes faz uma expressão. `seed` tira vários agentes do passo; `active` acelera tudo (trabalhando). A pose sai
// plana (`depth` 0): quem quer as camadas liga.
void agent_idle_pose(float t, float seed, bool active, agent_pose_t *out);

// A grade da pixel art do agente: os acessórios são desenhados em 16 × 16 pixels da arte por lado do corpo
// (agent_art.h). Um corpo de lado múltiplo de AGENT_GRID dá a cada pixel da arte o mesmo número de pixels da tela.
#define AGENT_GRID 16

// Desenha o corpo de lado `s` com o canto de cima à esquerda em (x, y).
void agent_draw(uint16_t *fb, const agent_t *a, int x, int y, int s, const agent_pose_t *pose);
// Cor de destaque do agente (base do degradê), em RGB565 do painel.
uint16_t agent_accent(const agent_t *a);
// As duas pontas do degradê do corpo (a de cima e a de baixo), em RGB565 do painel.
void agent_tones(const agent_t *a, uint16_t *top, uint16_t *bottom);
// As mesmas duas pontas do degradê, em 0xRRGGBB (para quem mistura as cores, como os cabeçalhos e botões).
void agent_rgb(const agent_t *a, uint32_t *top, uint32_t *bottom);
// Quanto o acessório passa do corpo de lado `s`, em frações de `s` (cada lado; 0 sem acessório): para caber um
// agente num cartão sem o chapéu ou o fone sair dele.
void agent_overhang(const agent_t *a, float *left, float *top, float *right, float *bottom);
