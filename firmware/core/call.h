// A voz da ligação: o microfone aberto numa tarefa própria, o VAD por energia (vad.h) achando o começo e o fim de
// cada fala, e a fala indo ao servidor em Opus enquanto a pessoa fala (link_stream_*), com os ~300 ms de antes do
// começo guardados. Com "Interromper falando" (Ajustes), o cancelamento de eco (echo.h) limpa o microfone antes do VAD,
// e o microfone fica aberto também enquanto o agente fala: falar por cima o interrompe.
//
// Quem decide quando o microfone abre é a tela da ligação (app.c): este módulo só ouve, separa as falas e avisa.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
  CALL_MIC_OFF,    // fechado (o agente pensa ou fala, sem o eco; ou mudo)
  CALL_MIC_TURN,   // aberto, esperando a pessoa falar
  CALL_MIC_BARGE,  // aberto com o agente falando (só com o eco): uma fala por cima o interrompe
} call_mic_t;

typedef enum {
  CALL_EV_SPEECH,  // a pessoa começou a falar: a fala já está indo ao servidor
  CALL_EV_SENT,    // terminou (o silêncio, ou o BOOT): talk.end foi enviado
  CALL_EV_LONG,    // chegou ao teto de uma fala (30 s): enviada até ali
  CALL_EV_NOISE,   // era curto demais para ser fala: cancelado, nada vai ao agente
  CALL_EV_BARGE,   // servidor já avisado: quem chama para o som; a fala segue como um turno
  CALL_EV_FAILED,  // a fala não foi (a conexão caiu)
} call_ev_t;

// Abre a voz da ligação. `echo`: com o cancelamento de eco (Interromper falando). Se ele não começar, a ligação segue
// sem ele (meio-duplex) e `why` diz por quê, nas palavras da tela (vazio quando deu certo ou não foi pedido).
// false se nem a tarefa começou (sem memória).
bool call_audio_open(bool echo, char *why, size_t why_size);
// O cancelamento de eco está ligado nesta ligação.
bool call_audio_echo(void);
void call_audio_mic(call_mic_t mic);
// Termina a fala de agora já (BOOT), sem esperar o silêncio.
void call_audio_send_now(void);
bool call_audio_event(call_ev_t *ev);
// 0..1: a voz agora, para o desenho.
float call_audio_level(void);
// A pessoa está no meio de uma fala (o VAD a abriu e ainda não fechou).
bool call_audio_speaking(void);
void call_audio_close(void);
// O gravador de conversas usa o mesmo microfone: com `fn`, cada quadro de 20 ms (já com o ganho) vai para ele, na
// tarefa do microfone, e não há turnos nem eventos. NULL volta ao normal. Chame com o microfone aberto ou antes.
void call_audio_set_sink(void (*fn)(const int16_t *frame, int n));
