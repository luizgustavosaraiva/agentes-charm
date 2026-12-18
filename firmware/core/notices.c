#include "notices.h"

#include <string.h>

#include "os.h"

static const char *TAG = "avisos";

// Os que esperam a pessoa, do mais antigo ao mais novo.
BIG_STATIC static notice_t list[NOTICES_MAX];
static int count;

// Os últimos vistos aqui: para não mostrar de novo o que o servidor mandou antes de saber (e mandar o "visto" outra
// vez). `acked`: o "visto" já foi ao servidor.
#define SEEN_RING 16
BIG_STATIC static struct {
  char id[40];
  bool acked;
} seen[SEEN_RING];
static int seen_next;

void notices_init(void) {
  count = 0;
  memset(seen, 0, sizeof seen);
  seen_next = 0;
}

static int find(const char *id) {
  for (int i = 0; i < count; i++)
    if (strcmp(list[i].id, id) == 0) return i;
  return -1;
}

static int seen_of(const char *id) {
  for (int i = 0; i < SEEN_RING; i++)
    if (seen[i].id[0] && strcmp(seen[i].id, id) == 0) return i;
  return -1;
}

bool notices_add(const notice_t *n) {
  if (!n->id[0] || find(n->id) >= 0) return false;
  int s = seen_of(n->id);
  if (s >= 0) {
    // Já visto aqui: o servidor ainda não sabe (o "visto" se perdeu, ou cruzou com este envio). Vai de novo.
    seen[s].acked = false;
    return false;
  }
  if (count == NOTICES_MAX) {  // cheio: o mais antigo sai (o servidor também só guarda 10)
    LOGI(TAG, "cheio: sai \"%s\"", list[0].text);
    memmove(&list[0], &list[1], (NOTICES_MAX - 1) * sizeof(notice_t));
    count--;
  }
  list[count++] = *n;
  return true;
}

int notices_count(void) { return count; }
const notice_t *notices_at(int i) { return i >= 0 && i < count ? &list[i] : NULL; }

int notices_next(bool focus) {
  for (int i = 0; i < count; i++)
    if (!list[i].shown && !list[i].held && (!focus || list[i].urgent)) return i;
  return -1;
}

void notices_shown(const char *id) {
  int i = find(id);
  if (i >= 0) list[i].shown = true;
}

void notices_wake(void) {
  for (int i = 0; i < count; i++) list[i].shown = false;
}

int notices_held(void) {
  int n = 0;
  for (int i = 0; i < count; i++) n += list[i].held;
  return n;
}

int notices_release(void) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    n += list[i].held;
    list[i].held = false;
  }
  return n;
}

void notices_seen(const char *id) {
  int i = find(id);
  if (i < 0) return;
  memmove(&list[i], &list[i + 1], (count - i - 1) * sizeof(notice_t));
  count--;
  if (seen_of(id) >= 0) return;
  strncpy(seen[seen_next].id, id, sizeof seen[seen_next].id - 1);
  seen[seen_next].id[sizeof seen[seen_next].id - 1] = 0;
  seen[seen_next].acked = false;
  seen_next = (seen_next + 1) % SEEN_RING;
}

const char *notices_next_ack(void) {
  for (int i = 0; i < SEEN_RING; i++)
    if (seen[i].id[0] && !seen[i].acked) return seen[i].id;
  return NULL;
}

void notices_acked(const char *id) {
  int s = seen_of(id);
  if (s >= 0) seen[s].acked = true;
}
