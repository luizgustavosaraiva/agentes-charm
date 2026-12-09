// Armazenamento de chave e valor que sobrevive ao desligar (a NVS no aparelho, um arquivo no simulador).
// Textos e blocos são tipos diferentes: um valor gravado como texto se lê como texto.
#pragma once
#include <stdbool.h>
#include <stddef.h>

bool kv_init(void);
// `len`: o tamanho do espaço na entrada, o tamanho lido na saída.
bool kv_get_blob(const char *space, const char *key, void *out, size_t *len);
bool kv_set_blob(const char *space, const char *key, const void *data, size_t len);
bool kv_get_str(const char *space, const char *key, char *out, size_t size);
bool kv_set_str(const char *space, const char *key, const char *value);
bool kv_erase(const char *space, const char *key);
// Apaga tudo (voltar ao de fábrica).
void kv_erase_all(void);
