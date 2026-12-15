#include "gesture.h"

#include <math.h>
#include <string.h>

// Os limites, em amostras de GESTURE_HZ e em g.
#define SHAKE_G 1.2f          // um pico forte: a força se afasta de 1 g mais que isto (2,2 g, ou quase sem peso)
#define SHAKE_PEAKS 4         // picos fortes na janela para ser um chacoalhar
#define SHAKE_WINDOW (GESTURE_HZ)  // 1 s
#define STILL_G 0.06f         // parado: a força e a direção mudam menos que isto entre amostras
#define STILL_FOR (GESTURE_HZ)     // 1 s parado antes de valer um "pegar"
#define MOVE_G 0.18f          // em movimento: muda mais que isto entre amostras
#define MOVE_FOR 3            // amostras em movimento para confirmar (uma batida é uma só)
#define MOVE_WINDOW 6         // ... dentro de 240 ms: um gesto de verdade pode hesitar uma amostra
#define DOWN_Z -0.8f          // a tela para baixo: o peso sai pela frente (z perto de -1 g)
#define DOWN_FOR (GESTURE_HZ)      // 1 s assim
#define UP_Z -0.3f            // voltou: z passa disto
#define QUIET_FOR (GESTURE_HZ * 2) // 2 s sem outro gesto (um chacoalhar não vira também um "pegar")

void gesture_reset(gesture_state_t *g) {
  memset(g, 0, sizeof *g);
}

const char *gesture_name(gesture_t g) {
  switch (g) {
    case GESTURE_SHAKE: return "chacoalhou";
    case GESTURE_PICKUP: return "pegou";
    case GESTURE_FACE_DOWN: return "virou para baixo";
    case GESTURE_FACE_UP: return "virou para cima";
    default: return "nada";
  }
}

gesture_t gesture_step(gesture_state_t *g, const float a[3]) {
  float m = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  float dx = a[0] - g->last[0], dy = a[1] - g->last[1], dz = a[2] - g->last[2];
  float change = g->primed ? sqrtf(dx * dx + dy * dy + dz * dz) : 0;
  memcpy(g->last, a, sizeof g->last);
  g->primed = true;
  if (g->quiet > 0) g->quiet--;

  // Virar para baixo e voltar: só com o Charm parado de lado nenhum (a força perto de 1 g).
  bool resting = fabsf(m - 1.0f) < 0.15f;
  if (!g->face_down) {
    g->down = resting && a[2] < DOWN_Z ? g->down + 1 : 0;
    if (g->down >= DOWN_FOR) {
      g->face_down = true;
      g->down = 0;
      return GESTURE_FACE_DOWN;
    }
  } else if (a[2] > UP_Z) {
    g->face_down = false;
    g->still = g->moving = g->move_window = 0;
    return GESTURE_FACE_UP;
  }

  // Chacoalhar: picos fortes dentro de uma janela que abre no primeiro.
  if (fabsf(m - 1.0f) > SHAKE_G) {
    if (g->window == 0) {
      g->window = SHAKE_WINDOW;
      g->peaks = 0;
    }
    g->peaks++;
  }
  if (g->window > 0) {
    g->window--;
    if (g->peaks >= SHAKE_PEAKS) {
      g->window = g->peaks = 0;
      g->still = g->moving = g->move_window = 0;
      if (g->quiet == 0) {
        g->quiet = QUIET_FOR;
        return GESTURE_SHAKE;
      }
    }
  }

  // Pegar: parado por um tempo, depois movimento em algumas amostras de uma janela curta.
  if (g->move_window > 0 && --g->move_window == 0) g->moving = 0;  // a janela fechou sem confirmar: era uma batida
  if (change < STILL_G) {
    if (g->still < STILL_FOR && g->move_window == 0) g->still++;
  } else if (change > MOVE_G && g->still >= STILL_FOR) {
    if (g->move_window == 0) g->move_window = MOVE_WINDOW;
    // Com picos fortes na janela, ainda pode ser um chacoalhar: o "pegar" espera a janela dele fechar.
    if (++g->moving >= MOVE_FOR && g->window == 0) {
      g->still = g->moving = g->move_window = 0;
      if (g->quiet == 0 && !g->face_down) {
        g->quiet = QUIET_FOR;
        return GESTURE_PICKUP;
      }
    }
  }
  // No meio-termo (nem parado nem claramente em movimento) o "parado" guardado continua valendo: um tremor leve
  // não apaga 1 s de quietude.
  return GESTURE_NONE;
}
