// O chip: energia, sono e relógio de verdade.
#pragma once
#include <stdbool.h>

// A trava que mantém a placa ligada na bateria (onde houver).
void sys_power_latch(bool on);
// Gerência de energia: frequência e sono leve automático. Falso se a porta não tem.
bool sys_pm_init(void);
// Frequência máxima enquanto `on` (animação, fala).
void sys_fast(bool on);
// Cochilar: o chip pode dormir entre os eventos (tela apagada).
void sys_doze(bool on);
// Desliga até o botão de acordar (ou apaga, onde a placa só corta a energia).
void sys_power_off(void);
// Acerta o relógio pela rede (uma vez).
void sys_clock_sync(void);
