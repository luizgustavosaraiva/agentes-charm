// O modo foco: só os avisos urgentes tocam; os outros avisos e os pedidos que chegariam ao Charm esperam em silêncio,
// e ao sair a tela diz o que esperou ("Enquanto você estava em foco: 3 avisos, 1 pedido"). Os lembretes, o alarme e o
// temporizador tocam como sempre: a pessoa os marcou para aquela hora. Entra e sai pelo app Foco (as duas placas) e,
// na Waveshare, virando o Charm de tela para baixo na tela principal com a tela acesa. Fica guardado: um reinício no
// meio do foco continua em foco.
//
// Só o estado e as palavras; a tela está em avisos.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

void focus_init(void);
bool focus_active(void);
// Entra em foco agora (`wall`: a hora certa, 0 sem ela). `by_face`: virando para baixo (desvirar mostra a saída).
void focus_enter(int64_t wall, bool by_face);
// Sai do foco. Devolve quantos pedidos esperaram (e zera a conta).
int focus_leave(void);
bool focus_by_face(void);
// Desde quando, "14:05" na hora local; vazio se entrou sem hora certa.
void focus_since_text(char *out, int size);
// Um pedido chegou durante o foco e esperou.
void focus_hold_decision(void);
int focus_held_decisions(void);
// "3 avisos, 1 pedido", "1 aviso", "2 pedidos"; "nada" sem nenhum.
void focus_count_text(int notices, int decisions, char *out, int size);
