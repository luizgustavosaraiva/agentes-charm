#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "agent.h"

// A conversa com o servidor agentes.chat por WebSocket (/api/gadgets/connect): a lista de agentes com quem a pessoa
// fala, a fala dela indo para a DM do agente escolhido e a resposta voltando em texto e em áudio.

#define LINK_MAX_AGENTS 16

typedef enum {
  LINK_ONLINE,        // conectado e autenticado: a lista de agentes chegou
  LINK_OFFLINE,       // caiu; tenta de novo sozinho
  LINK_AGENTS,        // a lista ou a aparência de um agente mudou
  LINK_SENT,          // a fala chegou ao servidor
  LINK_HEARD,         // o que a pessoa disse, em texto (vazio: não deu para entender)
  LINK_THINKING,      // o agente escolhido está pensando
  LINK_TYPING,        // ... escrevendo
  LINK_IDLE,          // ... parou
  LINK_STATUS,        // frase de trabalho do agente (`text`; vazia: parou)
  LINK_WORK,          // trabalho em segundo plano: `text` o título, `live`, `next_s` até o próximo update
  LINK_REPLY,         // resposta completa: texto e áudio em `reply` (`ask`: espera a pessoa)
  LINK_ERROR,         // `text` diz o quê
  LINK_UNAUTHORIZED,  // o Charm foi removido: precisa parear de novo
  LINK_LAST,          // a última conversa com um agente: `text` o que a pessoa disse, `reply.text` a resposta
  LINK_DECISION,      // um pedido que espera a pessoa: `id`, `text` o pedido, `reply.text` o porquê, `yes`/`no`
  LINK_DECIDED,       // a decisão `id` foi tomada (`live` = fechou; senão `text` diz por que não deu)
  LINK_UPDATE,        // a pessoa tocou em Atualizar no app (Dispositivos): `text` a versão
  LINK_OFFER,         // saiu uma versão nova para esta placa: `text` a versão, `live` = importante (min-version)
  LINK_FIND,          // a pessoa tocou em Encontrar dispositivo no app: `text` quem pede (pode ser vazio), `next_s` o limite
  LINK_FIND_STOP,     // ... e tocou em Parar no app
  LINK_REMINDER,      // um lembrete que um agente marcou (ou cancelou): `rem`
  LINK_CALL_READY,    // o servidor atendeu a ligação com o agente `agent`
  LINK_CALL_END,      // o servidor encerrou a ligação: `text` o motivo, nas palavras da tela; `live` = foi o agente
  LINK_REC_DONE,      // a ata de uma gravação ficou pronta: `id` a gravação, `text` o título, `reply.text` o resumo
  LINK_VIEW,          // uma tela que um agente mostra (lista, cartão, passo a passo, timers): `view` o frame, `agent`
  LINK_VIEW_CLOSE,    // o agente fechou a tela `id`
  LINK_NOTICE,        // um aviso que um agente mandou sozinho: `notice` (só com "notices" no hello)
} link_event_type_t;

// Um lembrete do servidor (o frame `reminder`, só para quem anuncia "reminder" no hello): marcar ou mudar (`set`),
// cancelar (`cancel`) ou a lista do que ele tem aberto agora (`sync`, ao conectar: o que não está nela saiu).
#define LINK_REM_TEXT 244   // até 120 caracteres, com folga para o UTF-8
#define LINK_REM_SYNC 16    // ids de um `sync` (o servidor manda os 8 mais próximos)
typedef enum { LINK_REM_SET, LINK_REM_CANCEL, LINK_REM_SYNC_IDS } link_rem_op_t;
typedef struct {
  link_rem_op_t op;
  char id[40];
  char agent[40], agent_name[40];  // quem marcou (o nome, para quando o agente não está na lista do Charm)
  char text[LINK_REM_TEXT];
  int64_t at;      // quando toca (segundos desde 1970, UTC); 0 se não veio (um de lugar)
  uint8_t place;   // ou o lugar onde toca (place_t de places.h), sem hora: só com "places" no hello
  char missed[12];  // o servidor já o sabe perdido: "off", "late" ou "unanswered"; vazio se não
  char ids[LINK_REM_SYNC][40];
  int id_count;
} link_reminder_t;

// O que um pedido (LINK_DECISION) traz além do básico: os campos de "decisions2" do servidor. Tudo opcional; um
// servidor antigo manda só título, motivo e os dois botões, e aqui fica o padrão (decidir sim ou não, sem mais nada).
// As strings têm folga para o UTF-8 (os limites do contrato são em caracteres, não em bytes).
#define LINK_DEC_LINES 4
#define LINK_DEC_OPTIONS 4
#define LINK_DEC_BODY 1536
#define LINK_DEC_STEPS 5
// Uma pergunta das respostas rápidas: o texto e as suas 2 a 4 opções.
typedef struct {
  char title[200];
  char options[LINK_DEC_OPTIONS][40];
  int option_count;
} link_dec_step_t;
typedef enum {
  LINK_DEC_DECIDE,       // aceitar ou recusar aqui
  LINK_DEC_REFUSE_ONLY,  // só recusar aqui: aceitar é no app
  LINK_DEC_OPEN_APP,     // só avisa: a pessoa decide no app
} link_dec_mode_t;
typedef struct {
  link_dec_mode_t mode;
  bool risk_high;           // o selo "Risco alto"
  char why_app[160];        // mode ≠ decide: por que é no app
  char where[112];          // onde roda ou para quem vai
  char lines[LINK_DEC_LINES][88];
  int line_count;
  bool has_look, has_look_from;
  agent_t look, look_from;  // a aparência proposta e a de antes (só cor, olhos e acessório valem)
  char options[LINK_DEC_OPTIONS][40];
  int option_count;         // 0 ou 2..4: com opções, a resposta é uma delas
  int64_t expires_at;       // segundos desde 1970; 0 = sem prazo
  char body[LINK_DEC_BODY]; // o conteúdo literal (comando, e-mail…)
  // Respostas rápidas ("steps", só para quem anuncia "steps" no hello): perguntas respondidas uma depois da outra,
  // mandadas juntas no fim com link_decide_steps. 0: não é uma resposta rápida.
  link_dec_step_t steps[LINK_DEC_STEPS];
  int step_count;
} link_decision_t;

typedef struct {
  char *text;   // resposta em texto (malloc; quem recebe libera com link_event_free)
  int16_t *pcm; // fala da resposta, mono 16 kHz (pode ser NULL)
  size_t frames;
  struct audio_stream *stream;  // ou a fala chegando aos pedaços (toque com audio_play_stream)
} link_reply_t;

// As respostas do servidor ao que a caixa de saída manda (outbox.h): vão a uma fila só delas (link_capture_wait), para
// a caixa andar em qualquer tela, sem passar pela tela principal.
typedef enum {
  LINK_CAP_SENT,       // guardado: `id` a fala guardada, ou a gravação com o pedaço `seq`
  LINK_CAP_REFUSED,    // a fala guardada `id` não foi aceita: `text` por quê; `retry`: mandar de novo mais tarde
  LINK_CAP_REC_STATE,  // a gravação `id` está `state` (live, paused, ended, refused); `text` o porquê, se veio
} link_cap_type_t;
typedef struct {
  link_cap_type_t type;
  char id[44];
  int seq;
  bool retry;
  char state[12];
  char text[160];
} link_capture_t;

// Um atalho de anotar (ready.shortcuts): o nome do app da fala (`id`), o nome no menu, o desenho e a cor.
#define LINK_MAX_SHORTCUTS 6
typedef struct {
  char id[16];
  char name[32];
  char icon[12];
  char color[12];
} link_shortcut_t;

typedef struct {
  link_event_type_t type;
  char agent[40];  // de qual agente (id); vazio quando não é de um agente
  char text[200];
  bool live;       // LINK_WORK
  int next_s;      // LINK_WORK: segundos até o próximo update (-1: sem data)
  bool ask;        // LINK_REPLY: um pedido que espera a pessoa (aprovar, ir ao computador)
  bool history;    // LINK_REPLY montado da última conversa (não é uma resposta nova)
  char sticker[12];  // LINK_REPLY: o humor da figurinha que o agente mandou ("celebrate"…); vazio: não é figurinha
  bool failed;     // LINK_REPLY de um agente que não conseguiu responder: `text` o título, `reply.text` o motivo
  char id[40];     // LINK_DECISION/LINK_DECIDED
  char yes[24], no[24];
  link_reply_t reply;
  link_decision_t *dec;  // LINK_DECISION: os campos de decisions2 (os_big_alloc; link_event_free libera; pode ser NULL)
  link_reminder_t *rem;  // LINK_REMINDER (os_big_alloc; link_event_free libera)
  char *view;            // LINK_VIEW: o frame inteiro, em JSON (os_big_alloc; link_event_free libera)
  struct link_notice *notice;  // LINK_NOTICE (os_big_alloc; link_event_free libera)
} link_event_t;

void link_start(void);
void link_stop(void);
bool link_online(void);
// Há quanto tempo (ms) a conexão foi pedida e ainda não está pronta; 0 quando está pronta ou parada.
int64_t link_waiting_ms(void);
// O último erro de conexão, em palavras ("" se nenhum desde a última vez online).
const char *link_last_error(void);
// Espera um evento até `ms`; false se nada chegou.
bool link_wait(link_event_t *out, int ms);
void link_event_free(link_event_t *e);

// Posição do agente `id` na lista, ou -1.
int link_agent_index(const char *id);
// Lista atual (cópia) e o escolhido.
int link_agents(agent_t *out, int max);
int link_selected(void);
// Escolhe o agente: o próximo áudio vai para a DM dele. Fica salvo para o próximo boot.
void link_select(int index);

// Avisa que a pessoa começou a falar: o servidor já prepara o agente que vai responder (um servidor antigo ignora).
void link_talk_begin(void);

// Manda uma fala gravada (mono 16 kHz) ao agente escolhido. `app`: o app do Charm de onde ela veio ("calorias",
// "cronometro"), para o servidor dar contexto ao agente; NULL na conversa comum. Um servidor que não conhece o campo
// manda a fala como sempre.
bool link_talk(const int16_t *pcm, size_t frames, const char *app);

// ---- A ligação (só com um servidor que anuncia "call" no `ready`) ----
// Liga para o agente escolhido: o servidor responde LINK_CALL_READY (atendeu: o agente já está sendo preparado) ou
// LINK_CALL_END com o motivo (sem IA, não atende esta pessoa). false sem conexão.
bool link_call_start(void);
// Desliga: `why` é como acabou ("hangup" a pessoa desligou, "idle" ninguém falou, "ptt" voltou a segurar para falar).
void link_call_end(const char *why);
// A pessoa interrompeu o agente (o som já parou aqui): o servidor para a fala e esvazia o que ia dizer.
void link_interrupt(void);
// A fala em fluxo: começa (talk.start, com "call" durante uma ligação), cada pedaço vai codificado em Opus assim que
// completa um pacote de 40 ms (ou em PCM, num servidor sem Opus), e termina com talk.end (`send`) ou talk.cancel.
// Uma fala por vez; chamadas da mesma tarefa, que precisa de pilha grande para o Opus (TALK_STREAM_STACK).
#define TALK_STREAM_STACK (48 * 1024)
bool link_stream_begin(void);
bool link_stream_write(const int16_t *pcm, size_t frames);
bool link_stream_end(bool send);

// Se o servidor disse no `ready` que sabe `feature` (em `features`; um servidor antigo não diz nada).
bool link_server_has(const char *feature);

// O fuso que o servidor mandou no `ready` (`tz`: o da pessoa no workspace, ou o do workspace): o nome IANA
// ("America/Sao_Paulo") e a regra POSIX que a libc entende ("<-03>3"). false se não veio (servidor antigo) ou veio
// num formato que este firmware não aceita.
bool link_server_tz(char *zone, size_t zone_size, char *posix, size_t posix_size);

// O que a pessoa fez com um lembrete, para o servidor: "ok", "snooze" (com a hora nova, `at`) ou "missed" (com o
// motivo, `why`: "off", "late", "unanswered"). false sem conexão (quem chama tenta de novo ao voltar).
bool link_reminder_answer(const char *id, const char *answer, int64_t at, const char *why);

// Uma anotação de um app do Charm na conversa com o agente escolhido, como uma mensagem escrita (`text`), para ele
// guardar e responder. Só com um servidor que tem "note"; false sem conexão ou sem isso.
bool link_note(const char *app, const char *text);
// O que a pessoa mudou numa tela de agente (`view.done`): cada item `items[k]` como ela deixou (`done[k]`) e, num
// passo a passo, o passo onde parou (`step`; o número de passos: terminou; -1: não é passo a passo). Valores
// absolutos: mandar de novo não muda nada. false sem conexão ou num servidor sem telas (fica para a próxima).
bool link_view_done(const char *id, const char *const *items, const bool *done, int count, int step);

// Falar as respostas (true) ou só mostrar o texto: vale já e nas próximas conexões.
void link_set_speak(bool speak);
// Pede a última conversa com o agente `index`; chega como LINK_LAST.
void link_last(int index);
// Números de energia e desempenho, para o diagnóstico de bateria (só números).
void link_stats(const int *values, const char *const *keys, int count);
// Quantas vezes a conexão pronta com o servidor caiu (diagnóstico).
int link_drops(void);
// Como a pessoa respondeu a um pedido: sim, não, a opção `choice` (de 0) ou "entendi" (só avisa o servidor que
// o pedido chegou ao Charm; ele segue aberto no app).
typedef enum { LINK_ANSWER_YES, LINK_ANSWER_NO, LINK_ANSWER_CHOICE, LINK_ANSWER_SEEN } link_answer_t;
// Responde um pedido (LINK_DECISION); o resultado volta como LINK_DECIDED. `choice` só vale em LINK_ANSWER_CHOICE.
void link_decide(const char *id, link_answer_t answer, int choice);
// Responde uma resposta rápida: a opção escolhida em cada uma das `count` perguntas, de uma vez (o servidor confere
// e responde com LINK_DECIDED).
void link_decide_steps(const char *id, const int *picks, int count);
// Diz ao app como vai a atualização pedida por ele: `state` "installing", "failed" ou "busy"; `text` o motivo.
void link_update_status(const char *state, const char *text);
// Diz ao app como vai o Encontrar dispositivo: `state` "ringing" (começou a tocar) ou "stopped" (`by`: "touch",
// "button", "timeout" ou "app"). Devolve false se não deu para dizer (sem conexão): quem chama tenta de novo ao voltar.
bool link_find_status(const char *state, const char *by);

// ---- A captura (atalhos, a fala guardada sem internet, o gravador) ----

// Os atalhos que o servidor mandou no último `ready`; -1 se ele não sabe atalhos (ou ainda não conectou).
int link_shortcuts(link_shortcut_t *out, int max);
// Codifica a fala em Opus (o mesmo codificador e a mesma tarefa da fala enviada), entregando cada pacote a `sink`.
bool link_encode(const int16_t *pcm, size_t frames, bool (*sink)(const uint8_t *packet, size_t len, void *ctx),
                 void *ctx);
// Manda o que a caixa guardou: um talk.start com os campos de `fields` (JSON) em Opus, os pacotes e o fim. `agent`:
// para quem foi dito (o escolhido volta depois); NULL: o de agora. false sem conexão ou num servidor sem Opus.
bool link_relay_begin(const char *fields, const char *agent);
bool link_relay_packet(const uint8_t *data, size_t len);
bool link_relay_end(bool send);
// Um frame pronto (JSON), como veio da caixa.
bool link_send_frame(const char *json);
// A próxima resposta à caixa, sem esperar; false se não há.
bool link_capture_wait(link_capture_t *out);
// ---- Avisos, foco e lugares (só com um servidor que anuncia "notices" e "places" no `ready`) ----
// Um aviso que um agente mandou sozinho (o frame `notice`), para quem ligou "Avisos dos agentes" nos Ajustes.
#define LINK_NOTICE_TEXT 404  // até 200 caracteres, com folga para o UTF-8
typedef struct link_notice {
  char id[40];
  char agent[40];
  char text[LINK_NOTICE_TEXT];
  bool urgent;
  int64_t at;  // quando o agente mandou (segundos desde 1970); 0 se não veio
} link_notice_t;

// O que os Ajustes dizem ao servidor no `prefs`, além de falar as respostas: quais avisos tocam, se está em foco, se
// quer o resumo ao acordar e os lugares com alguma rede marcada (um bit por lugar, places.h). Vai ao conectar e
// sempre que muda; um servidor sem "notices" recebe só o `speak`, e sem "places" fica sem os lugares.
typedef struct {
  uint8_t notices;  // settings_notices_t: 0 desligado, 1 só urgentes, 2 todos
  bool focus, morning;
  unsigned places;
} link_prefs_t;
void link_set_prefs(const link_prefs_t *p);
// A pessoa viu o aviso `id` (Ok). false sem conexão (quem chama tenta de novo ao voltar).
bool link_notice_seen(const char *id);
// Chegou a um lugar ou saiu dele ("casa", "trabalho"), em `at` (segundos desde 1970; 0: agora). false sem conexão ou
// num servidor sem "places" (quem chama guarda e tenta de novo).
bool link_place_event(const char *place, bool arrived, int64_t at);
// A primeira tela do dia, em `at`. false sem conexão ou num servidor sem "notices".
bool link_wake_event(int64_t at);
