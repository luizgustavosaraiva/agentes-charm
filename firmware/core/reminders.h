// Os lembretes que um agente marca para a pessoa ("me lembra às 15h de ligar pro médico"). Chegam do servidor (o
// frame `reminder`), ficam guardados no Charm, na flash, e tocam na hora certa pelo relógio do próprio Charm, mesmo que
// o Wi-Fi caia ou o servidor saia do ar depois de marcados. O que a pessoa escolhe na tela (Ok, Adiar 10 min) e o que
// não tocou (o Charm estava desligado, ninguém parou) vão ao servidor assim que houver conexão, e ficam pendentes aqui
// até ele confirmar (mandando o lembrete de volta, ou o cancelamento).
//
// Só a conta e a guarda; a tela e o som estão em app.c e ui_apps.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// O limite do que o Charm guarda: os REMINDERS_MAX mais próximos (o servidor guarda os outros e manda cada um quando
// couber), cada um com até REMINDER_TEXT_CHARS caracteres.
#define REMINDERS_MAX 8
#define REMINDER_TEXT_CHARS 120
// Adiar: quanto, em minutos.
#define REMINDER_SNOOZE_MIN 10
// Até quanto atrasado (segundos) um lembrete ainda toca; mais que isso, ele é perdido e a tela diz por quê.
#define REMINDER_GRACE_S 120

typedef enum {
  REM_WAITING,  // espera a hora
  REM_MISSED,   // passou sem tocar (ou tocou e ninguém parou): espera a pessoa ver
  REM_DONE,     // a pessoa deu Ok: some da tela, espera só o servidor confirmar
} reminder_state_t;

// Por que um lembrete foi perdido.
typedef enum {
  REM_WHY_NONE,
  REM_WHY_OFF,         // a hora passou com o Charm desligado (ou ainda sem hora certa)
  REM_WHY_LATE,        // chegou do servidor depois da hora: o Charm estava desligado ou sem conexão
  REM_WHY_UNANSWERED,  // tocou e ninguém parou
} reminder_why_t;

// O que falta contar ao servidor.
typedef enum { REM_REPORT_NONE, REM_REPORT_OK, REM_REPORT_SNOOZE, REM_REPORT_MISSED } reminder_report_t;

typedef struct {
  char id[40];
  char agent[40];       // o id do agente que marcou
  char agent_name[40];  // e como ele se chama, para a tela sem a lista de agentes (o Charm ligou sem conexão)
  char color[16], eyes[16], accessory[16];  // a aparência dele, pelo mesmo motivo
  uint32_t top, bottom;
  char text[REMINDER_TEXT_CHARS * 2 + 4];  // folga para o UTF-8
  int64_t at;       // quando toca, em segundos desde 1970 (UTC)
  int64_t set_at;   // a hora que o agente marcou (adiar muda `at`, não esta)
  uint8_t state;    // reminder_state_t
  uint8_t why;      // reminder_why_t
  uint8_t report;   // reminder_report_t
  uint8_t snoozes;  // quantas vezes foi adiado
  uint8_t place;    // place_t: toca ao chegar a este lugar (places.h), sem hora (`at` 0); PLACE_NONE: na hora `at`
  uint8_t due;      // o de lugar: o Charm chegou lá e ele espera tocar
} reminder_t;

// Lê o que está guardado (na partida).
void reminders_init(void);
// Quantos há (perdidos e pendentes de confirmação incluídos) e o `i`-ésimo, do mais cedo para o mais tarde.
int reminders_count(void);
const reminder_t *reminders_at(int i);
// Os que a pessoa ainda verá (os que esperam a hora e os perdidos), sem os já dados por vistos.
int reminders_visible(void);

typedef enum {
  REM_SET_ADDED,
  REM_SET_UPDATED,
  REM_SET_CONFIRMED,  // o servidor confirmou o que a pessoa escolheu aqui (o adiamento, o perdido)
  REM_SET_KEPT,       // a escolha da pessoa ainda não chegou ao servidor: vale a daqui
  REM_SET_LATE,       // chegou depois da hora: guardado como perdido
  REM_SET_FULL,       // não coube (os REMINDERS_MAX guardados são todos mais cedo, ou esperam o servidor)
} reminder_set_t;
// Um lembrete do servidor (novo ou mudado). `missed`: o servidor já o sabe perdido (o motivo; REM_WHY_NONE se não).
// `now`: a hora certa agora, ou 0 sem hora certa.
reminder_set_t reminders_set(const reminder_t *r, reminder_why_t missed, int64_t now);
// O servidor cancelou (ou confirmou o Ok): sai daqui. false se não estava.
bool reminders_cancel(const char *id);
// O que o servidor tem aberto agora: sai daqui o que não está na lista (e não espera ele confirmar algo).
void reminders_sync(const char (*ids)[40], int count);

// O relógio ficou certo pela primeira vez desde que ligou (`now`): o que passou com o Charm desligado vira perdido.
// Devolve quantos.
int reminders_clock_known(int64_t now);
// O primeiro que chegou à hora (`now`; 0 sem hora certa: só os de lugar) ou ao lugar, e deve tocar, ou -1.
int reminders_due(int64_t now);
// O Charm chegou ao lugar `place`: os lembretes dele vão tocar. Devolve quantos.
int reminders_arrived(uint8_t place);
// O primeiro perdido que a pessoa ainda não viu, ou -1.
int reminders_missed(void);
// A pessoa deu Ok (some), adiou (toca de novo em REMINDER_SNOOZE_MIN) ou ninguém parou (perdido): `id`, em `now`.
void reminders_ok(const char *id);
void reminders_snooze(const char *id, int64_t now);
void reminders_unanswered(const char *id);
// O próximo que tem algo a contar ao servidor depois de `after` (-1: do começo), ou -1.
int reminders_next_report(int after);

// "15:00" hoje, "amanhã 9:30", "ontem 15:00" ou "sex 12/12 15:00", na hora local (o fuso do Charm), vista de `now`.
void reminder_when(int64_t at, int64_t now, char *out, int size);
// Para quando é o lembrete: reminder_when da hora dele, ou "ao chegar em Casa" num de lugar. `now` 0: sem hora certa.
void reminder_label(const reminder_t *r, int64_t now, char *out, int size);
