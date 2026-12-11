// Os relógios do Charm: cronômetro, temporizador e alarme. Contam no próprio aparelho, sem rede, pelo relógio
// monotônico (`now`, em ms); só o alarme precisa da hora certa. Aqui fica só a conta; as telas estão em ui_apps.c e
// quem toca o som é app.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#define STOPWATCH_LAPS 20

typedef struct {
  bool running;
  int64_t since;    // quando voltou a contar (ms), se `running`
  int64_t banked;   // o que já contou antes da última pausa
  int laps;         // quantas voltas marcadas (as mais antigas saem depois de STOPWATCH_LAPS)
  int64_t lap_at[STOPWATCH_LAPS];  // o total em cada volta, da mais nova para a mais antiga
} stopwatch_t;

typedef struct {
  int set_s;        // o tempo escolhido
  int64_t due;      // quando acaba (ms), 0 se parado
  int64_t left;     // o que falta, enquanto pausado
} countdown_t;

extern stopwatch_t stopwatch;
extern countdown_t countdown;

int64_t stopwatch_total(int64_t now);
void stopwatch_toggle(int64_t now);  // começa ou pausa
void stopwatch_lap(int64_t now);
void stopwatch_reset(void);

// Começa (ou recomeça do início) com `set_s`.
void countdown_start(int64_t now);
// Pausa ou continua.
void countdown_toggle(int64_t now);
void countdown_stop(void);
// O que falta (ms): o tempo escolhido se parado, 0 quando acabou.
int64_t countdown_left(int64_t now);
bool countdown_running(void);
bool countdown_paused(void);
// Se acabou agora; depois disso, para.
bool countdown_fired(int64_t now);

// Se o alarme deve tocar na hora `tm` (uma vez por minuto marcado): `on`, `hour`, `minute` vêm dos Ajustes.
bool alarm_due(bool on, int hour, int minute, const struct tm *tm);
// Minutos até o próximo alarme a partir de `tm` (para dizer "toca em 7 h 20 min").
int alarm_minutes_until(int hour, int minute, const struct tm *tm);

// "12:34,5" (com décimos), "1:02:03" (com horas) ou "05:00".
void format_duration(int64_t ms, bool tenths, char *out, int size);
