#pragma once
#include <stdint.h>

// A arte dos agentes do agentes.chat, gerada de packages/ui/src/agent/engine.js.
typedef struct {
  const char *name;
  uint32_t top, bottom;  // degradê do corpo, 0xRRGGBB
} agent_color_t;

typedef enum { EYE_PILL, EYE_ARC, EYE_LID, EYE_CUP, EYE_RING, EYE_CROSS, EYE_SLANT, EYE_SPIRAL, EYE_HEART, EYE_STAR } eye_kind_t;

typedef struct {
  const char *name;
  float w, h, cy;  // frações do lado do corpo
  int kind;        // eye_kind_t
} eye_style_t;

typedef struct {
  char ch;
  uint32_t rgb;
} accessory_color_t;

// Pixel art numa grade de 16 por lado do corpo; (ox, oy) é onde a linha 0 começa.
typedef struct {
  const char *name;
  int ox, oy, count;
  const char *const *rows;
} accessory_t;

extern const agent_color_t AGENT_COLORS[];
extern const int AGENT_COLOR_COUNT;
extern const eye_style_t EYE_STYLE_LIST[];
extern const int EYE_STYLE_COUNT;
extern const accessory_color_t ACCESSORY_COLORS[];
extern const int ACCESSORY_COLOR_COUNT;
extern const accessory_t ACCESSORY_LIST[];
extern const int ACCESSORY_COUNT;
