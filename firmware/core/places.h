// Os lugares do Charm: cada rede salva pode ser de um lugar (Ajustes › Wi-Fi › a rede › Lugar: Casa, Trabalho ou
// Nenhum). O nome da rede nunca sai do Charm; ao servidor vai só o lugar ("casa", "trabalho"). Com isso o Charm sabe
// quando a pessoa chega e quando sai, sem GPS e sem internet:
//
//   - Chega a um lugar quando conecta a uma rede dele depois de 10 minutos ou mais longe dele (um roteador que cai e
//     volta não toca nada). Os lembretes "ao chegar em casa" tocam aí (reminders_arrived).
//   - Sai quando fica 10 minutos sem nenhuma rede do lugar, ou quando chega a outro.
//   - Marcar a rede em que está agora não é chegar: a pessoa já estava lá.
//   - Desligado e ligado de novo no mesmo lugar também não: o lugar fica guardado.
//
// Cada chegada e saída vira um evento para o servidor (o frame `event`), guardado até haver conexão (a saída costuma
// acontecer longe da rede). Só a conta e a guarda; o menu e os lembretes estão em avisos.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { PLACE_NONE, PLACE_HOME, PLACE_WORK, PLACE_COUNT } place_t;

// Quanto tempo longe (segundos) faz uma saída, e uma volta contar como chegada.
#define PLACE_AWAY_S 600
// Eventos guardados esperando conexão; passando disso, o mais antigo sai.
#define PLACE_EVENTS 6

// "casa" e "trabalho", como o servidor os conhece; NULL em PLACE_NONE.
const char *place_key(place_t p);
// "Casa", "Trabalho" ou "Nenhum", como a tela os mostra.
const char *place_label(place_t p);
// O lugar de "casa" ou "trabalho"; PLACE_NONE para outra coisa.
place_t place_of_key(const char *key);

typedef struct {
  uint8_t place;    // place_t
  uint8_t arrived;  // 1 chegou, 0 saiu
  int64_t at;       // quando, em segundos desde 1970; 0 se o Charm estava sem hora certa
} place_event_t;

// Lê o que está guardado (na partida).
void places_init(void);
// O lugar da rede `ssid` (PLACE_NONE se nenhum, ou se a rede não está marcada).
place_t places_of(const char *ssid);
// Marca a rede `ssid` com o lugar `p` (PLACE_NONE desmarca). `connected`: é a rede de agora, e a pessoa já está lá.
void places_mark(const char *ssid, place_t p, bool connected, int64_t mono_ms);
// A rede foi esquecida: o lugar dela sai junto.
void places_forget(const char *ssid);
// Os lugares com alguma rede marcada, um bit por lugar (1 << place_t).
unsigned places_marked(void);
// O lugar onde o Charm está agora (PLACE_NONE: em nenhum que conheça).
place_t places_current(void);

// Uma volta da conta: `here` é o lugar da rede conectada agora (PLACE_NONE sem rede ou numa rede sem lugar),
// `mono_ms` o relógio interno e `wall` a hora certa (0 sem ela). Devolve o lugar a que o Charm acabou de chegar (o que
// faz os lembretes dele tocarem), ou PLACE_NONE.
place_t places_tick(place_t here, int64_t mono_ms, int64_t wall);

// O evento mais antigo que espera ir ao servidor (false se nenhum), e tirá-lo depois de enviado.
bool places_peek(place_event_t *out);
void places_pop(void);
