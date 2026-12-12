#include "vad.h"

#include <math.h>
#include <string.h>

#define WARM_FRAMES 10        // 200 ms aprendendo o ruído
#define START_DB 10.0f        // acima do ruído para contar como voz
#define START_FRAMES 3        // 60 ms seguidos: começou
#define STRICT_DB 14.0f       // o mesmo com o agente falando (o eco que sobra do AEC fica abaixo disto)
#define STRICT_FRAMES 5       // 100 ms
#define START_MIN_DB -52.0f   // nunca começa abaixo disto, por mais quieto que esteja o lugar
#define STRICT_MIN_DB -45.0f
#define END_DB 6.0f           // abaixo disto (acima do ruído) é silêncio, dentro de uma fala
#define MIN_VOICED 12         // 240 ms com voz: menos que isso é ruído
#define FLOOR_MIN -80.0f
#define FLOOR_MAX -30.0f

float vad_dbfs(const int16_t *pcm, int n) {
  double sum = 0;
  for (int i = 0; i < n; i++) sum += (double)pcm[i] * pcm[i];
  double ms = n ? sum / n : 0;
  return ms < 1 ? -96.0f : (float)(10.0 * log10(ms / (32768.0 * 32768.0)));
}

void vad_reset(vad_t *v) {
  memset(v, 0, sizeof *v);
  v->floor_db = -60.0f;
  v->warm = WARM_FRAMES;
}

void vad_rearm(vad_t *v) {
  v->above = v->quiet = v->frames = v->voiced = 0;
  v->speech = false;
}

// O ruído acompanha os quadros quietos: desce rápido (o lugar ficou quieto), sobe devagar (um ventilador ligou), e
// nunca com a voz.
static void track_floor(vad_t *v, float db) {
  float k = db < v->floor_db ? 0.3f : 0.02f;
  v->floor_db += k * (db - v->floor_db);
  if (v->floor_db < FLOOR_MIN) v->floor_db = FLOOR_MIN;
  if (v->floor_db > FLOOR_MAX) v->floor_db = FLOOR_MAX;
}

vad_event_t vad_step(vad_t *v, const int16_t *pcm) {
  float db = vad_dbfs(pcm, VAD_FRAME);
  v->level_db = db;
  if (v->warm > 0) {  // aprendendo: o ruído é a média dos primeiros quadros, nada começa
    v->floor_db = v->warm == WARM_FRAMES ? db : v->floor_db + (db - v->floor_db) / (WARM_FRAMES - v->warm + 1);
    if (v->floor_db < FLOOR_MIN) v->floor_db = FLOOR_MIN;
    if (v->floor_db > FLOOR_MAX) v->floor_db = FLOOR_MAX;
    v->warm--;
    return VAD_NONE;
  }
  if (!v->speech) {
    float rise = v->strict ? STRICT_DB : START_DB, min = v->strict ? STRICT_MIN_DB : START_MIN_DB;
    int need = v->strict ? STRICT_FRAMES : START_FRAMES;
    if (db >= v->floor_db + rise && db >= min) {
      if (++v->above >= need) {
        v->speech = true;
        v->frames = v->voiced = v->above;
        v->quiet = 0;
        return VAD_START;
      }
    } else {
      v->above = 0;
      track_floor(v, db);
    }
    return VAD_NONE;
  }
  v->frames++;
  if (db >= v->floor_db + END_DB) {
    v->voiced++;
    v->quiet = 0;
  } else {
    v->quiet++;
    track_floor(v, db);
  }
  if (v->quiet * 20 >= VAD_END_MS) {
    bool noise = v->voiced < MIN_VOICED;
    vad_rearm(v);
    return noise ? VAD_NOISE : VAD_END;
  }
  if (v->frames * 20 >= VAD_MAX_MS) {
    vad_rearm(v);
    return VAD_LONG;
  }
  return VAD_NONE;
}
