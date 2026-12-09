#pragma once
#include <stdbool.h>

// Servidor do assistente (HTTP em 192.168.4.1) e DNS que leva tudo até ele.
void portal_start(void);
void portal_stop(void);
// A pessoa tocou em "Concluir" no assistente.
bool portal_done(void);
