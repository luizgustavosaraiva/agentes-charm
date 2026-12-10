// Atualização do firmware pelo Wi-Fi, sempre confirmada pela pessoa no Charm. O servidor diz a versão mais nova
// (`GET /api/gadgets/firmware`, com o token do Charm) e entrega o arquivo; o Charm grava no outro espaço de
// firmware, confere o SHA-256 e só então troca. O firmware novo se confirma ao subir; se travar antes, a placa
// volta sozinha ao anterior no próximo boot (rollback).
#pragma once
#include <stdbool.h>

typedef struct {
  char version[24];
  char notes[200];
  char sha256[65];
  int size;
} update_info_t;

typedef enum { UPDATE_NONE, UPDATE_AVAILABLE, UPDATE_ERROR } update_check_t;

// Pergunta ao servidor. Em UPDATE_AVAILABLE, `out` tem a versão mais nova (maior que a que roda).
update_check_t update_check(update_info_t *out, char *why, int why_size);
// Baixa e grava; `progress(0..100)` a cada pedaço. Só volta em erro (com o motivo); em sucesso reinicia.
bool update_apply(const update_info_t *info, void (*progress)(int percent), char *why, int why_size);
// A versão nova que o servidor oferece, achada pela procura em segundo plano (NULL: nenhuma).
const char *update_pending(void);
// O servidor avisou de uma versão nova (frame `offer`): fica pendente como se o Charm tivesse perguntado.
void update_offered(const char *version);
// Procura em segundo plano: pouco depois de conectar e a cada 6 horas. Nunca instala.
void update_watch(bool (*online)(void));
// Chamada a cada volta da tarefa principal: começa a checagem de fundo quando é a hora.
void update_tick(void);
