#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"

// As figurinhas dos agentes (ADR 0091 do agentes.chat): cada agente tem uma por humor, desenhada da própria
// aparência. É a porta de packages/ui/src/agent/stickers.ts.

// Se `mood` é um humor que o Charm sabe desenhar ("celebrate", "love", "deal", "thinking", "wow", "dizzy", "wave").
bool sticker_known(const char *mood);

// Um quadro da figurinha no instante `t` (segundos), num quadrado de lado `size` com o canto de cima à esquerda em
// (x, y). Desenha por cima do que já está no quadro (sombra e adereços se misturam com o fundo): quem chama limpa o
// quadrado antes.
void sticker_draw(uint16_t *fb, const agent_t *a, const char *mood, float t, int x, int y, int size);

// O quadro parado (movimento reduzido): um instante em que todo humor se lê de relance.
#define STICKER_STILL_T 0.6f
