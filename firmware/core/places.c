#include "places.h"

#include <string.h>

#include "kv.h"
#include "os.h"
#include "wifi.h"

static const char *TAG = "lugares";

// O que vai à flash: as redes marcadas, o lugar onde o Charm está e os eventos que esperam o servidor. Gravado só
// quando algo muda (uma marca, uma chegada, uma saída, um evento enviado). Um registro de outra versão ou de outro
// tamanho é deixado de lado: as marcas recomeçam vazias.
#define STORE_VERSION 1
typedef struct {
  char ssid[33];
  uint8_t place;
} mark_t;
typedef struct {
  uint8_t version;
  uint8_t at;      // place_t: onde está
  uint8_t marks;   // quantas em `mark`
  uint8_t events;  // quantos em `queue`
  mark_t mark[WIFI_MAX_NETWORKS];
  place_event_t queue[PLACE_EVENTS];
} store_t;
BIG_STATIC static store_t store;

// Só desta partida: quando o Charm esteve pela última vez em cada lugar (para a volta depois de 10 min) e desde quando
// está longe de onde estava (para a saída).
static bool seen[PLACE_COUNT];
static int64_t last_here_ms[PLACE_COUNT];
static bool away;
static int64_t away_since_ms, away_wall;

const char *place_key(place_t p) { return p == PLACE_HOME ? "casa" : p == PLACE_WORK ? "trabalho" : NULL; }

const char *place_label(place_t p) { return p == PLACE_HOME ? "Casa" : p == PLACE_WORK ? "Trabalho" : "Nenhum"; }

place_t place_of_key(const char *key) {
  if (!key) return PLACE_NONE;
  if (strcmp(key, "casa") == 0) return PLACE_HOME;
  if (strcmp(key, "trabalho") == 0) return PLACE_WORK;
  return PLACE_NONE;
}

static void save(void) {
  if (!kv_set_blob("gadget", "places", &store, sizeof store)) LOGW(TAG, "não deu para guardar os lugares na flash");
}

void places_init(void) {
  size_t len = sizeof store;
  memset(&store, 0, sizeof store);
  if (!kv_get_blob("gadget", "places", &store, &len) || len != sizeof store || store.version != STORE_VERSION ||
      store.at >= PLACE_COUNT || store.marks > WIFI_MAX_NETWORKS || store.events > PLACE_EVENTS) {
    memset(&store, 0, sizeof store);
  }
  store.version = STORE_VERSION;
  for (int i = 0; i < store.marks; i++) store.mark[i].ssid[sizeof store.mark[i].ssid - 1] = 0;
  memset(seen, 0, sizeof seen);
  away = false;
  if (store.marks) LOGI(TAG, "%d rede(s) com lugar; agora em: %s", store.marks, place_label(store.at));
}

static int mark_of(const char *ssid) {
  for (int i = 0; i < store.marks; i++)
    if (strcmp(store.mark[i].ssid, ssid) == 0) return i;
  return -1;
}

place_t places_of(const char *ssid) {
  int i = ssid && ssid[0] ? mark_of(ssid) : -1;
  return i >= 0 ? (place_t)store.mark[i].place : PLACE_NONE;
}

static void unmark(int i) {
  memmove(&store.mark[i], &store.mark[i + 1], (store.marks - i - 1) * sizeof(mark_t));
  store.marks--;
}

void places_mark(const char *ssid, place_t p, bool connected, int64_t mono_ms) {
  if (!ssid || !ssid[0] || p >= PLACE_COUNT) return;
  int i = mark_of(ssid);
  if (p == PLACE_NONE) {
    if (i >= 0) unmark(i);
  } else if (i >= 0) {
    store.mark[i].place = p;
  } else if (store.marks < WIFI_MAX_NETWORKS) {
    i = store.marks++;
    memset(&store.mark[i], 0, sizeof store.mark[i]);
    strncpy(store.mark[i].ssid, ssid, sizeof store.mark[i].ssid - 1);
    store.mark[i].place = p;
  }
  // Marcar a rede de agora não é chegar: a pessoa já está lá (e não toca nada).
  if (connected && p != PLACE_NONE) {
    store.at = p;
    seen[p] = true;
    last_here_ms[p] = mono_ms;
    away = false;
  }
  LOGI(TAG, "uma rede agora é de: %s", place_label(p));
  save();
}

void places_forget(const char *ssid) {
  int i = ssid ? mark_of(ssid) : -1;
  if (i < 0) return;
  unmark(i);
  save();
}

unsigned places_marked(void) {
  unsigned bits = 0;
  for (int i = 0; i < store.marks; i++) bits |= 1u << store.mark[i].place;
  return bits;
}

place_t places_current(void) { return (place_t)store.at; }

static void push(place_t p, bool arrived, int64_t at) {
  if (store.events == PLACE_EVENTS) {  // cheio: o mais antigo sai
    memmove(&store.queue[0], &store.queue[1], (PLACE_EVENTS - 1) * sizeof(place_event_t));
    store.events--;
  }
  store.queue[store.events++] = (place_event_t){.place = p, .arrived = arrived, .at = at};
  LOGI(TAG, "%s: %s", arrived ? "chegou" : "saiu", place_label(p));
}

place_t places_tick(place_t here, int64_t mono_ms, int64_t wall) {
  place_t arrived = PLACE_NONE;
  bool changed = false;
  if (here != PLACE_NONE && here != store.at) {
    // Chegou a uma rede de outro lugar. Conta como chegada se esteve longe dele 10 min ou mais (ou se nesta partida
    // ainda não tinha estado lá); senão é a volta de um tropeço da rede, sem tocar nada. De onde estava, saiu.
    bool counted = !seen[here] || mono_ms - last_here_ms[here] >= PLACE_AWAY_S * 1000LL;
    if (store.at != PLACE_NONE) push((place_t)store.at, false, wall);
    if (counted) {
      push(here, true, wall);
      arrived = here;
    }
    store.at = here;
    changed = true;
  }
  if (here != PLACE_NONE) {
    seen[here] = true;
    last_here_ms[here] = mono_ms;
    away = false;
  } else if (store.at != PLACE_NONE) {
    // Longe de onde estava: depois de 10 min assim, saiu (na hora em que deixou de ver a rede).
    if (!away) {
      away = true;
      away_since_ms = mono_ms;
      away_wall = wall;
    } else if (mono_ms - away_since_ms >= PLACE_AWAY_S * 1000LL) {
      push((place_t)store.at, false, away_wall);
      store.at = PLACE_NONE;
      away = false;
      changed = true;
    }
  }
  if (changed) save();
  return arrived;
}

bool places_peek(place_event_t *out) {
  if (!store.events) return false;
  *out = store.queue[0];
  return true;
}

void places_pop(void) {
  if (!store.events) return;
  memmove(&store.queue[0], &store.queue[1], (store.events - 1) * sizeof(place_event_t));
  store.events--;
  save();
}
