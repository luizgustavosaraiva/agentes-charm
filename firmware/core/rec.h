// O gravador de conversas (ADR 0308 do agentes.chat): o microfone da ligação (call.h) aberto sem turnos, a voz em Opus
// em pedaços de 30 s na caixa de saída (outbox.h) e, por ela, ao servidor, que transcreve sem postar nada e, no fim,
// faz a ata na DM. Com ou sem internet o caminho é o mesmo: o que não foi ainda espera na caixa.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define REC_SEGMENT_MS 30000
#define REC_MAX_MS (2 * 3600 * 1000)  // o servidor não guarda mais que isto de uma gravação

typedef enum {
  REC_IDLE,
  REC_LIVE,
  REC_PAUSED,
  REC_ENDED,  // terminou (pela pessoa, pelo limite, pela memória ou pelo servidor): `why` diz por quê
} rec_state_t;

typedef struct {
  rec_state_t state;
  char id[40];
  int64_t ms;        // de áudio gravado (sem as pausas)
  int segments;      // pedaços fechados
  int waiting;       // ...que ainda esperam a vez de ir
  uint32_t free_kb;  // o espaço da caixa
  char why[160];     // o porquê do fim, ou o aviso do servidor
  bool warn;         // `why` é um problema
} rec_status_t;

// Começa para o agente `agent` (NULL: o da conversa); false com `why` se não deu.
bool rec_start(const char *agent, char *why, size_t why_size);
void rec_pause(bool paused);
// Termina: fecha o último pedaço e pede a ata. `why`: por quê, quando não foi a pessoa (NULL: foi).
void rec_stop(const char *why);
void rec_status(rec_status_t *out);
// Uma gravação terminada já foi vista: volta a REC_IDLE (gravando, nada muda).
void rec_clear(void);
// O que o servidor disse da gravação `id` (rec.state).
void rec_server_state(const char *id, const char *state, const char *why);
// Um pedaço `seq` da gravação `id` chegou ao servidor.
void rec_segment_sent(const char *id, int seq);
// Mais pedaços do que cabem no espaço que sobra: quantos minutos ainda dá para gravar sem internet.
int rec_minutes_left(void);
