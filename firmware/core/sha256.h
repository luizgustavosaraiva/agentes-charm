// SHA-256 (FIPS 180-4), para conferir o firmware baixado. Pequeno e sem dependências: o núcleo roda igual no
// aparelho e no simulador.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
  uint32_t h[8];
  uint64_t bytes;
  uint8_t block[64];
  size_t used;
} sha256_t;

void sha256_init(sha256_t *s);
void sha256_update(sha256_t *s, const void *data, size_t len);
void sha256_finish(sha256_t *s, uint8_t out[32]);
