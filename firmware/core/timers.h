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

// Os timers com nome que um agente põe no Charm (uma tela de timers, ou o timer de um passo): até NAMED_TIMERS ao
// mesmo tempo, ao lado do temporizador do app, sem mexer nele. Cada um é de uma tela (`owner`, o id dela) e tem a sua
// chave nela (`key`). Contam pelo relógio monotônico: desligado, o Charm os esquece (a tela continua no Mural).
#define NAMED_TIMERS 4
typedef struct {
  char owner[40];   // a tela que o criou; vazio: lugar livre
  char key[16];
  char label[128];  // o nome que toca (até 24 caracteres, ou "Passo 3 · " e o título da tela)
  int set_s;
  int64_t due;      // quando acaba (ms), 0 se parado
  int64_t left;     // o que falta, enquanto pausado
  bool ended;       // tocou: fica "acabou" até recomeçar
} named_timer_t;

extern named_timer_t named_timers[NAMED_TIMERS];

// O timer `key` da tela `owner`, ou -1.
int named_timer_find(const char *owner, const char *key);
// Começa (ou recomeça do início) o timer `key` de `owner` com `seconds`. Sem lugar livre, sai o que acabaria primeiro
// entre os de outras telas (ou desta). Devolve o lugar.
int named_timer_start(const char *owner, const char *key, const char *label, int seconds, int64_t now);
// Pausa ou continua; um que acabou recomeça.
void named_timer_toggle(int i, int64_t now);
// O que falta (ms): o tempo todo se parado sem pausa, 0 quando acabou.
int64_t named_timer_left(int i, int64_t now);
bool named_timer_running(int i);
// Quantos contam agora (para o ponto no ícone).
int named_timers_running(void);
// O primeiro que acabou agora (e para de contar), ou -1.
int named_timer_fired(int64_t now);
// Os timers de `owner` saem (a tela foi fechada ou saiu do Mural).
void named_timers_drop(const char *owner);

// Se o alarme deve tocar na hora `tm` (uma vez por minuto marcado): `on`, `hour`, `minute` vêm dos Ajustes.
bool alarm_due(bool on, int hour, int minute, const struct tm *tm);
// Minutos até o próximo alarme a partir de `tm` (para dizer "toca em 7 h 20 min").
int alarm_minutes_until(int hour, int minute, const struct tm *tm);

// "12:34,5" (com décimos), "1:02:03" (com horas) ou "05:00".
void format_duration(int64_t ms, bool tenths, char *out, int size);
