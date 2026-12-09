// A atualização do firmware: gravar a imagem nova, escolher a partida e o retorno automático (rollback).
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct ota_job *ota_t;
// NULL se não há onde gravar ou se `size` bytes não cabem.
ota_t ota_begin(size_t size);
bool ota_write(ota_t o, const void *data, size_t len);
// Confere a imagem e a escolhe para a próxima partida.
bool ota_finish(ota_t o);
void ota_abort(ota_t o);

// A versão que roda agora.
const char *ota_running_version(void);
// A versão nova ainda não foi confirmada (a primeira partida depois de atualizar).
bool ota_pending_verify(void);
void ota_mark_good(void);
void ota_mark_bad_and_reboot(void);
// A versão que falhou e voltou à anterior, se houver (e se não é a que roda).
bool ota_failed_version(char *out, size_t size);
