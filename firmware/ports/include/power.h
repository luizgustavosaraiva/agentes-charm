// Bateria e alimentação da Waveshare ESP32-S3-LCD-1.54: a tensão da célula no GPIO1 (divisor por 3),
// o carregador no GPIO3 (baixo enquanto carrega) e o USB (o carregador ou um computador na porta USB).
// A porcentagem é estimada pela curva de descarga de uma célula Li-ion (como o Hermes Gadget SDK):
// não é um medidor de carga, e lê alto enquanto carrega.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  bool battery;   // há uma célula ligada (a tensão faz sentido)
  uint16_t mv;    // tensão da célula, filtrada
  uint8_t percent;
  bool charging;  // o carregador está enchendo a célula
  bool usb;       // alimentado pelo USB (carregando, cheia ou num computador)
} power_t;

void power_init(void);
// Lê de novo (a cada poucos segundos basta; cada leitura junta 16 amostras).
void power_update(void);
power_t power_get(void);
