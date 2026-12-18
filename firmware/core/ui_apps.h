// As telas dos apps do Charm (Relógio, Cronômetro, Temporizador, Calorias) e a do alarme tocando. Desenham o que
// recebem; a conta fica em timers.c e o que cada toque faz, em app.c. Cada tela devolve os botões que desenhou, para o
// toque ser conferido no mesmo lugar.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"
#include "icons.h"
#include "screen.h"

#define APP_MAX_BUTTONS 4
// O pé dos apps: a linha da dica (214 nas telas de 240), e a altura dos botões.
#define APP_HINT_Y (WIDE ? UH - 17 : UH - 26)
#define APP_BUTTON_H (WIDE ? 28 : 34)

// Um botão de tela de app, em unidades. O alvo de toque é maior que o desenho (pelo menos 7 mm de altura).
typedef struct {
  int x, y, w, h;
  int hit_y0, hit_y1;
  const char *label;
  bool primary;  // o botão cheio, na cor do app
} app_button_t;

typedef struct {
  app_button_t b[APP_MAX_BUTTONS];
  int count;
} app_buttons_t;

// O botão no ponto (x, y), ou -1.
int app_button_hit(const app_buttons_t *bs, int x, int y);

// O que as telas de app têm em comum: o título no alto; a dica no pé (`shorter`: a mesma, mais curta, usada quando
// `hint` não cabe; NULL: corta `hint`); uma fileira de até 3 botões lado a lado em `y` (`primary` o cheio, `focus` o
// realçado pelos botões físicos), com o alvo de toque crescendo para cima e para baixo até 7 mm.
void ui_app_title(uint16_t *fb, const char *title);
void ui_app_hint(uint16_t *fb, const char *hint, const char *shorter);
void ui_app_buttons(uint16_t *fb, int y, const char *const *labels, int count, int primary, int focus,
                    app_buttons_t *out);

// Relógio: a hora grande (`clock` "14:32", vazio sem hora certa), a data, o cartão do alarme (`alarm`: "07:30 ·
// ligado" ou "Desligado") e o aviso (`warn`, vazio sem aviso). `focus`: o botão realçado pelos botões físicos, -1.
void ui_draw_clock_app(uint16_t *fb, const char *clock, const char *date, const char *alarm, const char *warn,
                       int focus, const char *hint, app_buttons_t *out);
// Editar o alarme: hora e minuto com − e + acima e abaixo, e ligar ou desligar. `field`: o campo realçado pelos
// botões físicos (0 hora, 1 minuto, 2 ligado), -1 sem realce. Os botões devolvidos: 0 hora+, 1 hora−, 2 min+,
// 3 min−; o liga/desliga é ui_alarm_toggle_hit.
void ui_draw_alarm_edit(uint16_t *fb, int hour, int minute, bool on, int field, const char *hint, app_buttons_t *out);
bool ui_alarm_toggle_hit(int x, int y);

// Cronômetro: o tempo grande, as últimas voltas e os botões (`labels`, até 3). `note`: a linha de baixo (o que a
// anotação fez, ou por que não deu, se `warn`).
void ui_draw_stopwatch(uint16_t *fb, const char *elapsed, const char *const *laps, int lap_count,
                       const char *const *labels, int label_count, int focus, const char *note, bool warn,
                       const char *hint, app_buttons_t *out);

// Temporizador: o que falta, uma barra do quanto já passou (`done_pct`), − e + (só parado) e os botões.
void ui_draw_timer(uint16_t *fb, const char *left, int done_pct, bool adjustable, const char *const *labels,
                   int label_count, int focus, const char *hint, app_buttons_t *out);

// O − (-1) ou o + (1) do Temporizador no ponto (x, y), ou 0.
int ui_timer_adjust_hit(int x, int y);

// Calorias: com quem fala (o agente, `who`), como usar e, se não der agora, o motivo (`warn`).
void ui_draw_calories(uint16_t *fb, const agent_t *agent, const char *who, const char *warn, const char *hint);

// Anotar na conversa sem o servidor saber anotações: o que dizer (`say`) segurando BOOT, e o motivo.
void ui_draw_say_instead(uint16_t *fb, const char *title, const char *why, const char *say, const char *hint);

// Um atalho de anotar: o ícone dele, o nome, como usar, um exemplo do que dizer (`example`) e, embaixo, o que vai
// acontecer com a fala agora (`line`: sem internet ela fica guardada; `warn`: não dá para falar, e por quê).
void ui_draw_shortcut(uint16_t *fb, icon_t icon, const char *name, const char *example, const char *line, bool warn,
                      const char *hint);
// O gravador: o tempo gravado grande (`elapsed`), a situação (`status`, com o ponto vermelho se `live`; `warn`: um
// problema), até duas linhas do que acontece por baixo (`info`) e os botões (`labels`, até 2; o primeiro cheio).
void ui_draw_recorder(uint16_t *fb, const char *elapsed, const char *status, bool live, bool warn,
                      const char *const *info, int info_count, const char *const *labels, int label_count, int focus,
                      const char *hint, app_buttons_t *out);
// Tocando: o alarme ou o fim do temporizador. `t`: segundos desde o começo (o ícone balança).
void ui_draw_ringing(uint16_t *fb, icon_t icon, const char *title, const char *detail, float t);

// Um lembrete que um agente marcou: quem marcou (o rosto pequeno e o nome), para quando (`when`, "15:00"), o texto e
// os botões "Adiar 10 min" (0) e "Ok" (1). `missed`: passou sem tocar, com o motivo (`why`) e "Era às …" no lugar de
// "Lembrete · …". `status`: uma linha sobre o que a escolha fez (`warn`: não deu certo), ou vazio. `ringing`: tocando
// agora (o agente pula, no instante `t`). `focus`: o botão realçado pelos botões físicos, -1. `why_short`,
// `status_short` e `hint_short`: o mesmo dito mais curto, para a tela onde o longo não cabe (NULL: não há). `place`:
// um lembrete de lugar ("Casa"), que diz "Ao chegar em Casa" no lugar de "Lembrete · …" (NULL: de hora).
typedef struct {
  const agent_t *who;
  const char *when, *text, *why, *status, *hint, *place;
  const char *why_short, *status_short, *hint_short;
  bool missed, warn, ringing;
  float t;
  int focus;
} ui_reminder_t;
void ui_draw_reminder(uint16_t *fb, const ui_reminder_t *r, app_buttons_t *out);

// Uma linha da lista de lembretes: quando, quem marcou, o texto; `missed`: passou sem tocar.
typedef struct {
  const char *when, *who, *text;
  bool missed;
} ui_reminder_row_t;
// A lista dos lembretes guardados no Charm: "N de M guardados", as linhas a partir de `first` (as que couberem; quantas
// em `*shown`, cada uma um alvo de toque com o índice dela) e o aviso (`warn`: por que podem não tocar, ou vazio). Sem
// nenhum, como pedir um.
void ui_draw_reminder_list(uint16_t *fb, const ui_reminder_row_t *rows, int count, int max, int first, const char *warn,
                           const char *hint, int *shown);
// A linha da lista no ponto (x, y) unidades (o índice que ela recebeu), ou -1.
int ui_reminder_list_hit(int x, int y);
