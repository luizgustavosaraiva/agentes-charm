// A primeira tela do dia, para o resumo ao acordar: a primeira vez que a tela acende depois de 4 horas ou mais
// apagada, depois das 05:00 (hora local), uma vez por dia. Ligar o Charm não conta (não se sabe há quanto tempo estava
// desligado). Precisa da hora certa. Só a conta; quem manda o evento ao servidor é avisos.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define WAKE_OFF_S (4 * 3600)
#define WAKE_FROM_HOUR 5

void wake_init(void);
// A tela acendeu (`on`) ou apagou, no relógio interno `mono_ms`, com a hora certa `wall` (0 sem ela). true: esta é a
// primeira tela do dia (o dia fica marcado).
bool wake_screen(bool on, int64_t mono_ms, int64_t wall);
// O dia local de `wall` (dias desde 1970), para conferir se um evento guardado ainda é de hoje.
long wake_day(int64_t wall);
