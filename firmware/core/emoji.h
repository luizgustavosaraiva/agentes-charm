#pragma once
#include <stdint.h>

// Emoji coloridos em bitmap (tools/gen_emoji.py), em ordem de código: o firmware acha cada um por busca binária.
typedef struct {
  uint32_t code;
  uint32_t offset;  // em emoji_set_t.bits: px*px pixels de 3 bytes (RGB565 alto, baixo, alfa 0..15)
} emoji_t;

typedef struct {
  const emoji_t *list;
  uint16_t count;
  const uint8_t *bits;
  uint8_t px;
} emoji_set_t;

extern const emoji_set_t emoji_set;
