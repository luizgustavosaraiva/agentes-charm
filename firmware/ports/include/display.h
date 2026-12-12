#pragma once
#include <stdbool.h>
#include <stdint.h>

// RGB565 na ordem que o painel espera (bytes trocados para o SPI).
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  return (uint16_t)((c >> 8) | (c << 8));
}

void display_init(void);
void display_backlight(uint8_t percent);
// Desenha o quadro inteiro a partir de um framebuffer RGB565 do tamanho do painel (board()->display).
void display_flush(const uint16_t *fb);
// Só o retângulo de x0..x1-1 e y0..y1-1 (a animação muda só o agente: menos dados no SPI).
void display_flush_rect(const uint16_t *fb, int x0, int y0, int x1, int y1);
// Um retângulo de `w`×`h` do quadro, de (src_x, src_y), mostrado em outro lugar do painel, (dst_x, dst_y): as
// transições deslizam a tela nova por cima da que está no painel sem desenhar de novo nem guardar outro quadro. O que
// cair fora do painel é cortado. Conta como uma mudança do painel (display_generation).
void display_blit(const uint16_t *fb, int src_x, int src_y, int dst_x, int dst_y, int w, int h);
// O painel dorme com a tela apagada.
void display_sleep(bool sleep);
// Quantas vezes a tela inteira foi enviada (ou o painel dormiu): uma cópia do que o painel mostra vale enquanto não muda.
uint32_t display_generation(void);
// O que o painel mostra agora, para o print pedido pelo servidor: copia o quadro RGB565 (bytes como no painel, w×h)
// em `out`. A cópia espelhada só existe enquanto alguém pede (some 2 min depois do último pedido): sem pedidos, nada
// custa. `asleep`: o painel está apagado (a imagem é a última desenhada). Falso sem memória.
bool display_snapshot(uint16_t *out, bool *asleep);
