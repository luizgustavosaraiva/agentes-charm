// O que as telas do núcleo têm em comum: as cores do tema, o desenho em unidades (screen.h), os alvos de toque e o
// tamanho do agente. Cada medida aqui é em unidades do quadro (UW × UH); estas funções a levam para os pixels da tela.
// Uma borda vai para o pixel dela, e não o tamanho, para dois blocos vizinhos continuarem colados em qualquer escala.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "agent.h"
#include "display.h"
#include "face.h"
#include "font.h"
#include "screen.h"

// Cores do tema escuro do agentes.chat (packages/ui/src/styles/tokens.css).
#define BG_LCD rgb565(0x0f, 0x0f, 0x0e)      // --bg
#define BG (screen()->oled ? BLACK : BG_LCD)  // no AMOLED, preto de verdade: o pixel apaga e não gasta
#define RAISED rgb565(0x1c, 0x1c, 0x1b)      // --raised
#define LINE rgb565(0x2b, 0x2b, 0x2a)        // --line sobre --raised
#define INK rgb565(0xef, 0xef, 0xec)         // --ink
#define MUTED rgb565(0xa3, 0xa3, 0x9e)       // --muted
#define FAINT rgb565(0x8f, 0x8f, 0x89)       // --faint
#define AGENT rgb565(0x5a, 0xa8, 0xff)       // --agent
#define AGENT_SOFT rgb565(0x11, 0x25, 0x3f)  // --agent-soft
#define ON_AGENT rgb565(0x00, 0x20, 0x3f)    // --on-agent
#define OK rgb565(0x5f, 0xc4, 0x8a)          // --ok
#define WARN rgb565(0xe0, 0xa8, 0x4a)        // --warn
#define BAD rgb565(0xe0, 0x5f, 0x4f)         // --danger
#define WHITE rgb565(0xff, 0xff, 0xff)
#define BLACK rgb565(0x00, 0x00, 0x00)

static inline void rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c) {
  int x0 = sx(x), y0 = sy(y);
  fill_rect(fb, x0, y0, sx(x + w) - x0, sy(y + h) - y0, c);
}

static inline void round_rect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c) {
  int x0 = sx(x), y0 = sy(y);
  fill_round(fb, x0, y0, sx(x + w) - x0, sy(y + h) - y0, su(r), c);
}

// O texto em (x, y) unidades; devolve a largura em unidades.
static inline int draw_text(uint16_t *fb, const font_t *f, int x, int y, const char *s, uint16_t c,
                            text_align_t align) {
  return us(text_draw(fb, f, sx(x), sy(y), s, c, align));
}
static inline int text_w(const font_t *f, const char *s) { return us(text_width(f, s)); }
// A altura de uma linha da fonte, em unidades.
static inline int lh(const font_t *f) { return us(f->line_height); }

static inline void draw_agent(uint16_t *fb, const agent_t *a, int x, int y, int s, const agent_pose_t *pose) {
  agent_draw(fb, a, sx(x), sy(y), su(s), pose);
}

// ---- Os alvos de toque --------------------------------------------------------------------------------------------
// O que se pode tocar na tela desenhada por último. Cada tela diz onde ficam os seus botões (em unidades) ao
// desenhá-los, e o toque é conferido nessa mesma lista: o que a pessoa vê é o que responde. O simulador mostra a lista
// (os testes tocam pelo nome, em qualquer tela). clear() começa uma lista nova.
#define UI_TARGETS 24
typedef struct {
  int x, y, w, h;  // a área que responde ao toque (pode ser maior que o desenho)
  int id;          // o que a tela quer saber (o botão, a opção…)
  char label[32];  // o nome que a pessoa lê nele
} ui_target_t;
void ui_targets_reset(void);
void ui_target(int id, const char *label, int x, int y, int w, int h);
// O id do alvo no ponto (x, y) unidades, ou -1.
int ui_target_at(int x, int y);
// A lista da tela de agora (para o simulador).
const ui_target_t *ui_targets(int *count);
// A faixa de toque de um botão de `h` unidades de altura em `y`: cresce para cima e para baixo até o lado mínimo de um
// alvo (7 mm), sem passar de `room` unidades de cada lado (o espaço até o vizinho). Devolve o topo e a altura.
void ui_touch_band(int y, int h, int room, int *top, int *height);

// A tela inteira no fundo (também o que fica fora do quadro, nos cantos da redonda), e uma lista nova de alvos.
static inline void clear(uint16_t *fb) {
  fill_rect(fb, 0, 0, screen()->w, screen()->h, BG);
  ui_targets_reset();
}

// Uma faixa da tela de ponta a ponta (de y0 a y1 unidades) no fundo; devolve as linhas em pixels, para enviar só elas.
static inline void clear_rows(uint16_t *fb, int y0, int y1, int *py0, int *py1) {
  *py0 = sy(y0), *py1 = sy(y1);
  fill_rect(fb, 0, *py0, screen()->w, *py1 - *py0, BG);
}

// ---- O agente da tela principal ------------------------------------------------------------------------------------
// O agente é pixel art: o desenho de AGENT_ART_PX pixels (o das telas de 240 px) é a arte, e numa tela com mais lugar
// cada pixel dela vira um quadrado de k×k pixels, k inteiro, nunca uma escala quebrada (que borra o pontilhado). Se nem
// a arte inteira cabe (k = 0), vai a miniatura: o agente desenhado do tamanho que couber, como nos cartões.
#define AGENT_ART_PX 116
// O maior k cujo corpo (k × AGENT_ART_PX pixels) cabe em `w`×`h` unidades; 0 se nem k = 1 cabe.
int ui_avatar_scale(int w, int h);
// O lado do corpo com o passo `k`, em unidades.
int ui_avatar_units(int k);
// O agente com o corpo de canto em (x, y) unidades e o passo `k` (1 ou mais). O que o acessório, a sombra e o
// flutuar ocupam em volta é redesenhado junto.
void ui_draw_avatar(uint16_t *fb, const agent_t *a, int x, int y, int k, const agent_pose_t *pose);
// O agente menor da tela principal com informações, no espaço de `w`×`h` unidades, sem perder a pixel art: com lugar
// para a arte, o maior passo inteiro dela (`*k` ≥ 1, de lado ui_avatar_units(k)); sem lugar nem para a arte (as telas
// de 240 px), o desenho do tamanho (*k = 0) em que cada pixel da grade do agente (AGENT_GRID) vira o mesmo número
// inteiro de pixels da tela. `*side` é o lado do corpo, em unidades.
void ui_avatar_fit(int w, int h, int *k, int *side);
// A miniatura: o agente inteiro (com o acessório) dentro da caixa (bx, by, bw, bh) unidades, com o corpo de até `max`
// unidades, centrado nela.
void ui_draw_mini(uint16_t *fb, const agent_t *a, int bx, int by, int bw, int bh, int max, const agent_pose_t *pose);

// ---- Texto --------------------------------------------------------------------------------------------------------
// Corta o texto para caber em `width` unidades, com reticências.
void ui_fit(const font_t *f, const char *in, int width, char *out, size_t size);
// Quebra `text` em linhas de até `width` unidades, por palavra. Devolve quantas linhas (até `max`).
int ui_wrap(const font_t *f, const char *text, int width, const char **starts, int *lens, int max);
// Quantas linhas `text` ocupa em `width` (no máximo `max`, até 24).
int ui_count_lines(const font_t *f, const char *text, int width, int max);
// Desenha `text` quebrado em até `max` linhas (até 24) a partir de (x, y). Devolve quantas desenhou.
int ui_draw_wrapped(uint16_t *fb, const font_t *f, int x, int y, int width, const char *text, uint16_t color, int max);
// O mesmo, cada linha centrada em `cx`.
int ui_draw_wrapped_center(uint16_t *fb, const font_t *f, int cx, int y, int width, const char *text, uint16_t color,
                           int max);

// A cor `k`/`of` do caminho entre `a` e `b` (0xRRGGBB), no formato do painel.
uint16_t ui_mix(uint32_t a, uint32_t b, int k, int of);
// Retângulo arredondado em degradê vertical, do alto à base.
void ui_round_grad(uint16_t *fb, int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom);
// O texto sobre um degradê: escuro nas cores claras, branco nas escuras.
uint16_t ui_on_gradient(uint32_t top, uint32_t bottom);

// Os números grandes (hora, tempos): uma fonte de 5×7 em pixel art, com células de `cell` unidades, centrada em `cx`
// a partir de `y`, com uma sombra curta. Sabe os algarismos, ':', ',' e '-'. A altura é 7 células.
void ui_draw_big(uint16_t *fb, int cx, int y, int cell, const char *s, uint16_t color, uint16_t shadow);
// A largura que ui_draw_big ocupa, em unidades.
int ui_big_width(const char *s, int cell);
