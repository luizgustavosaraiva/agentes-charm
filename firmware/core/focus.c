#include "focus.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "kv.h"
#include "os.h"

static const char *TAG = "foco";

// O que vai à flash (só ao entrar e ao sair).
typedef struct {
  uint8_t on, by_face;
  int64_t since;  // segundos desde 1970; 0 sem hora certa
} store_t;
static store_t store;
static int held_decisions;

void focus_init(void) {
  size_t len = sizeof store;
  if (!kv_get_blob("gadget", "focus", &store, &len) || len != sizeof store) memset(&store, 0, sizeof store);
  store.on = store.on != 0, store.by_face = store.by_face != 0;
  held_decisions = 0;
  if (store.on) LOGI(TAG, "continua em foco");
}

static void save(void) {
  if (!kv_set_blob("gadget", "focus", &store, sizeof store)) LOGW(TAG, "não deu para guardar o foco na flash");
}

bool focus_active(void) { return store.on; }
bool focus_by_face(void) { return store.on && store.by_face; }

void focus_enter(int64_t wall, bool by_face) {
  if (store.on) return;
  store = (store_t){.on = 1, .by_face = by_face, .since = wall};
  held_decisions = 0;
  save();
  LOGI(TAG, "em foco (%s)", by_face ? "virado para baixo" : "pelo app");
}

int focus_leave(void) {
  int held = held_decisions;
  if (!store.on) return 0;
  memset(&store, 0, sizeof store);
  held_decisions = 0;
  save();
  LOGI(TAG, "saiu do foco");
  return held;
}

void focus_since_text(char *out, int size) {
  out[0] = 0;
  if (!store.on || !store.since) return;
  time_t t = (time_t)store.since;
  struct tm tm;
  localtime_r(&t, &tm);
  snprintf(out, size, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

void focus_hold_decision(void) { held_decisions++; }
int focus_held_decisions(void) { return held_decisions; }

void focus_count_text(int notices, int decisions, char *out, int size) {
  char a[24] = "", d[24] = "";
  if (notices) snprintf(a, sizeof a, "%d aviso%s", notices, notices == 1 ? "" : "s");
  if (decisions) snprintf(d, sizeof d, "%d pedido%s", decisions, decisions == 1 ? "" : "s");
  if (notices && decisions) snprintf(out, size, "%s, %s", a, d);
  else if (notices || decisions) snprintf(out, size, "%s", notices ? a : d);
  else snprintf(out, size, "nada");
}
