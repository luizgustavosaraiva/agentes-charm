// Os avisos que os agentes mandam sozinhos ("terminei o relatório", "o servidor caiu"), só para quem ligou "Avisos
// dos agentes" nos Ajustes. Chegam do servidor (o frame `notice`) e ficam aqui, na RAM, até a pessoa vê-los (Ok): aí
// o Charm diz `notice.seen` e o servidor para de mandá-los. Sem conexão, o "visto" espera e vai na volta; o servidor
// manda de novo o que não soube visto, e o que já foi visto aqui é deixado de lado. Num reinício, o que não foi visto
// volta do servidor.
//
// Só a conta; a tela, o som e o foco estão em avisos.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// O servidor guarda até 10 por pessoa: o Charm guarda o mesmo tanto.
#define NOTICES_MAX 10
#define NOTICE_TEXT_CHARS 200

typedef struct {
  char id[40];
  char agent[40];
  char text[NOTICE_TEXT_CHARS * 2 + 4];  // folga para o UTF-8
  bool urgent;
  bool held;   // chegou durante o foco e esperou em silêncio (entra no resumo ao sair)
  bool shown;  // já apareceu e a tela apagou sem ninguém: espera a pessoa acender a tela de novo
  int64_t at;  // quando o agente mandou, em segundos desde 1970 (0: não veio)
} notice_t;

void notices_init(void);
// Guarda um aviso que chegou. false se já estava aqui ou se a pessoa já o viu (o servidor mandou de novo): nesse
// caso, se o "visto" ainda não foi ao servidor, notices_next_ack o devolve.
bool notices_add(const notice_t *n);
int notices_count(void);
const notice_t *notices_at(int i);
// O primeiro que a pessoa ainda não viu e pode aparecer agora (não apareceu ainda nem espera o fim do foco): com
// `focus`, só os urgentes; -1 se nenhum.
int notices_next(bool focus);
// Apareceu e ninguém viu (a tela apagou sozinha): só aparece de novo depois de notices_wake.
void notices_shown(const char *id);
// A pessoa acendeu a tela: o que apareceu sem ninguém ver pode aparecer de novo.
void notices_wake(void);
// Quantos esperaram em silêncio durante o foco (e não foram vistos).
int notices_held(void);
// O foco acabou: devolve quantos esperaram, e eles passam a aparecer como os outros.
int notices_release(void);
// A pessoa viu (Ok): sai da lista, e o "visto" espera ir ao servidor.
void notices_seen(const char *id);
// O próximo "visto" que ainda não foi ao servidor (NULL se nenhum), e marcá-lo como enviado.
const char *notices_next_ack(void);
void notices_acked(const char *id);
