// Uma área de flash crua que sobrevive ao desligar: a partição `storage` no aparelho, um arquivo no simulador.
// Tem as regras da flash NOR: apagar põe um setor inteiro em 0xFF, e gravar só troca bits de 1 para 0. Quem a usa
// (core/outbox.c) organiza os dados em cima disso; aqui não há arquivos nem cache.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STORE_SECTOR 4096u

// Abre a área; false sem ela (a tabela de partições não tem `storage`).
bool store_init(void);
// O tamanho da área em bytes (múltiplo de STORE_SECTOR), 0 sem ela.
uint32_t store_size(void);
bool store_read(uint32_t off, void *out, size_t len);
bool store_write(uint32_t off, const void *data, size_t len);
// Apaga o setor que começa em `off` (múltiplo de STORE_SECTOR).
bool store_erase(uint32_t off);
