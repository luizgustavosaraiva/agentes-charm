#include "reminders.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "kv.h"
#include "os.h"
#include "places.h"

static const char *TAG = "lembretes";

// O que vai à flash: a versão do registro e a lista, do mais cedo para o mais tarde. Um registro de outra versão (ou de
// outro tamanho) é deixado de lado: os lembretes voltam do servidor na próxima conexão. A versão 2 trouxe o lugar
// (`place`, `due`), no espaço que sobrava no fim de cada lembrete: um registro da 1 vale, com eles zerados.
#define STORE_VERSION 2
typedef struct {
  uint8_t version, count;
  reminder_t items[REMINDERS_MAX];
} store_t;
BIG_STATIC static store_t store;  // ~3 KB, na PSRAM

static void save(void) {
  size_t len = offsetof(store_t, items) + store.count * sizeof(reminder_t);
  if (!kv_set_blob("gadget", "reminders", &store, len)) LOGW(TAG, "não deu para guardar os lembretes na flash");
}

void reminders_init(void) {
  size_t len = sizeof store;
  memset(&store, 0, sizeof store);
  if (!kv_get_blob("gadget", "reminders", &store, &len) || (store.version != STORE_VERSION && store.version != 1) ||
      store.count > REMINDERS_MAX || len != offsetof(store_t, items) + store.count * sizeof(reminder_t)) {
    memset(&store, 0, sizeof store);
  }
  if (store.version == 1)  // o fim de cada lembrete era só preenchimento: lugar nenhum
    for (int i = 0; i < store.count; i++) store.items[i].place = store.items[i].due = 0;
  store.version = STORE_VERSION;
  if (store.count) LOGI(TAG, "%d guardados", store.count);
}

int reminders_count(void) { return store.count; }
const reminder_t *reminders_at(int i) { return i >= 0 && i < store.count ? &store.items[i] : NULL; }

int reminders_visible(void) {
  int n = 0;
  for (int i = 0; i < store.count; i++) n += store.items[i].state != REM_DONE;
  return n;
}

static int find(const char *id) {
  for (int i = 0; i < store.count; i++)
    if (strcmp(store.items[i].id, id) == 0) return i;
  return -1;
}

static void remove_at(int i) {
  memmove(&store.items[i], &store.items[i + 1], (store.count - i - 1) * sizeof(reminder_t));
  store.count--;
}

// Põe `r` no lugar pela hora (a lista fica do mais cedo para o mais tarde). Há lugar.
static void insert_sorted(const reminder_t *r) {
  int at = store.count;
  while (at > 0 && store.items[at - 1].at > r->at) at--;
  memmove(&store.items[at + 1], &store.items[at], (store.count - at) * sizeof(reminder_t));
  store.items[at] = *r;
  store.count++;
}

// Tira e põe de novo, para a lista seguir em ordem depois de a hora mudar.
static void resort(int i) {
  reminder_t r = store.items[i];
  remove_at(i);
  insert_sorted(&r);
}

reminder_set_t reminders_set(const reminder_t *in, reminder_why_t missed, int64_t now) {
  int i = find(in->id);
  if (i >= 0 && store.items[i].report != REM_REPORT_NONE) {
    reminder_t *r = &store.items[i];
    // A escolha da pessoa vale até o servidor confirmar: ele confirma mandando o lembrete como ela deixou.
    bool confirmed = (r->report == REM_REPORT_SNOOZE && in->at == r->at && missed == REM_WHY_NONE) ||
                     (r->report == REM_REPORT_MISSED && missed != REM_WHY_NONE);
    if (!confirmed) return REM_SET_KEPT;
    r->report = REM_REPORT_NONE;
    save();
    return REM_SET_CONFIRMED;
  }
  reminder_t r = *in;
  r.state = REM_WAITING, r.why = REM_WHY_NONE, r.report = REM_REPORT_NONE;
  if (i >= 0) r.snoozes = store.items[i].snoozes;
  // Mandado de novo (o sync de cada conexão) depois de o Charm chegar ao lugar: segue esperando tocar.
  if (i >= 0 && r.place && r.place == store.items[i].place) r.due = store.items[i].due;
  if (missed != REM_WHY_NONE) {
    r.state = REM_MISSED, r.why = (uint8_t)missed;
  } else if (now && !r.place && r.at < now - REMINDER_GRACE_S) {
    // Passou da hora antes de chegar: o Charm estava desligado ou sem conexão. A pessoa vê, e o servidor fica sabendo.
    r.state = REM_MISSED, r.why = REM_WHY_LATE, r.report = REM_REPORT_MISSED;
  }
  if (i >= 0) {
    if (memcmp(&store.items[i], &r, sizeof r) == 0) return REM_SET_UPDATED;  // o mesmo de novo (o sync): sem gravar
    store.items[i] = r;
    resort(i);
    save();
    return r.state == REM_MISSED && r.report ? REM_SET_LATE : REM_SET_UPDATED;
  }
  if (store.count == REMINDERS_MAX) {
    // Cheio: sai o mais tarde dos que só esperam a hora, se este vem antes dele. Ele segue no servidor, que o manda de
    // novo quando houver lugar.
    int last = -1;
    for (int k = store.count - 1; k >= 0 && last < 0; k--)
      if (store.items[k].state == REM_WAITING && store.items[k].report == REM_REPORT_NONE) last = k;
    if (last < 0 || store.items[last].at <= r.at) {
      LOGW(TAG, "sem lugar para \"%s\": já há %d guardados", r.text, REMINDERS_MAX);
      return REM_SET_FULL;
    }
    LOGI(TAG, "cheio: \"%s\" sai (segue no servidor)", store.items[last].text);
    remove_at(last);
  }
  insert_sorted(&r);
  save();
  return r.state == REM_MISSED && r.report ? REM_SET_LATE : REM_SET_ADDED;
}

bool reminders_cancel(const char *id) {
  int i = find(id);
  if (i < 0) return false;
  remove_at(i);
  save();
  return true;
}

void reminders_sync(const char (*ids)[40], int count) {
  bool changed = false;
  for (int i = store.count - 1; i >= 0; i--) {
    if (store.items[i].report != REM_REPORT_NONE) continue;  // espera o servidor ouvir a pessoa
    bool open = false;
    for (int k = 0; k < count && !open; k++) open = strcmp(store.items[i].id, ids[k]) == 0;
    if (open) continue;
    LOGI(TAG, "o servidor já não tem \"%s\": sai", store.items[i].text);
    remove_at(i);
    changed = true;
  }
  if (changed) save();
}

int reminders_clock_known(int64_t now) {
  int n = 0;
  for (int i = 0; i < store.count; i++) {
    reminder_t *r = &store.items[i];
    if (r->state != REM_WAITING || r->place || r->at >= now - REMINDER_GRACE_S) continue;
    r->state = REM_MISSED, r->why = REM_WHY_OFF, r->report = REM_REPORT_MISSED;
    n++;
  }
  if (n) save();
  return n;
}

int reminders_due(int64_t now) {
  for (int i = 0; i < store.count; i++) {
    const reminder_t *r = &store.items[i];
    if (r->state == REM_WAITING && (r->place ? r->due : now && r->at <= now)) return i;
  }
  return -1;
}

int reminders_arrived(uint8_t place) {
  int n = 0;
  for (int i = 0; i < store.count; i++) {
    reminder_t *r = &store.items[i];
    if (r->state != REM_WAITING || r->place != place || r->due) continue;
    r->due = 1;
    n++;
  }
  if (n) save();
  return n;
}

int reminders_missed(void) {
  for (int i = 0; i < store.count; i++)
    if (store.items[i].state == REM_MISSED) return i;
  return -1;
}

void reminders_ok(const char *id) {
  int i = find(id);
  if (i < 0) return;
  store.items[i].state = REM_DONE;
  store.items[i].report = REM_REPORT_OK;
  save();
}

void reminders_snooze(const char *id, int64_t now) {
  int i = find(id);
  if (i < 0) return;
  reminder_t *r = &store.items[i];
  r->at = now + REMINDER_SNOOZE_MIN * 60;
  r->place = r->due = 0;  // o de lugar, adiado, vira um de hora (o servidor confirma mandando-o com a hora)
  r->state = REM_WAITING, r->why = REM_WHY_NONE, r->report = REM_REPORT_SNOOZE;
  if (r->snoozes < 255) r->snoozes++;
  resort(i);
  save();
}

void reminders_unanswered(const char *id) {
  int i = find(id);
  if (i < 0) return;
  reminder_t *r = &store.items[i];
  r->state = REM_MISSED, r->why = REM_WHY_UNANSWERED, r->report = REM_REPORT_MISSED;
  save();
}

int reminders_next_report(int after) {
  for (int i = after + 1; i < store.count; i++)
    if (store.items[i].report != REM_REPORT_NONE) return i;
  return -1;
}

// O número do dia da data local de `t` (dias desde 1970, pelo calendário gregoriano), para contar dias de calendário
// sem depender da hora nem do horário de verão.
static long day_number(const struct tm *t) {
  int y = t->tm_year + 1900, m = t->tm_mon + 1, d = t->tm_mday;
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (long)era * 146097 + doe - 719468;
}

void reminder_when(int64_t at, int64_t now, char *out, int size) {
  static const char *const DAYS[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
  time_t a = (time_t)at, n = (time_t)now;
  struct tm ta, tn;
  localtime_r(&a, &ta);
  localtime_r(&n, &tn);
  long days = day_number(&ta) - day_number(&tn);
  char hm[8];
  snprintf(hm, sizeof hm, "%d:%02d", ta.tm_hour, ta.tm_min);
  if (days == 0) snprintf(out, size, "%s", hm);
  else if (days == 1) snprintf(out, size, "amanhã %s", hm);
  else if (days == -1) snprintf(out, size, "ontem %s", hm);
  else snprintf(out, size, "%s %02d/%02d %s", DAYS[ta.tm_wday], ta.tm_mday, ta.tm_mon + 1, hm);
}

void reminder_label(const reminder_t *r, int64_t now, char *out, int size) {
  if (r->place) snprintf(out, size, "ao chegar em %s", place_label((place_t)r->place));
  else reminder_when(r->at, now ? now : r->at, out, size);
}
