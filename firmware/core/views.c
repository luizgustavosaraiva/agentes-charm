#include "views.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "kv.h"
#include "link.h"
#include "os.h"

static const char *TAG = "mural";

// O que vai à flash, uma chave por lugar ("mural"/"v0".."v2"): o começo da tela até a lista, só os itens que ela tem
// e só os textos ocupados. Um registro de outra versão (ou de outro tamanho) é deixado de lado.
#define STORE_VERSION 1
#define NO_FOOTER 0xFFFF
#define HEAD offsetof(view_t, e)
// Até quando (ms) uma tela igual que chega é a resposta ao `view.done` mandado.
#define ECHO_MS 15000

BIG_STATIC static view_t slots[VIEWS_MAX];  // ~18 KB, na PSRAM
BIG_STATIC static view_t incoming;          // a que chega, antes de ir para um lugar
BIG_STATIC static uint8_t record[sizeof(view_t)];
static int64_t echo_until[VIEWS_MAX];
static uint32_t last_seq;

static const char *const KINDS[] = {"list", "card", "steps", "timers"};
static const char *const ICONS[VIEW_ICON_COUNT] = {"", "calendar", "clock", "check", "alert", "sun", "rain", "cloud",
                                                   "agent"};

static size_t stored_size(const view_t *v) { return HEAD + v->count * sizeof(view_entry_t) + v->used; }

static void key_of(int slot, char *out, size_t size) { snprintf(out, size, "v%d", slot); }

static bool save_slot(int slot) {
  char key[12];  // "v" e qualquer int: o -O2 confere que o nome sempre cabe
  key_of(slot, key, sizeof key);
  const view_t *v = &slots[slot];
  if (!v->version) return kv_erase("mural", key);
  memcpy(record, v, HEAD);
  memcpy(record + HEAD, v->e, v->count * sizeof(view_entry_t));
  memcpy(record + HEAD + v->count * sizeof(view_entry_t), v->texts, v->used);
  if (kv_set_blob("mural", key, record, stored_size(v))) return true;
  LOGW(TAG, "não deu para guardar «%s» na flash: fica só até desligar", v->title);
  return false;
}

static bool valid(const view_t *v, size_t len) {
  if (v->version != STORE_VERSION || v->kind > VIEW_TIMERS_KIND || v->count > VIEW_ENTRIES || v->used > VIEW_TEXTS ||
      len != stored_size(v) || !memchr(v->id, 0, sizeof v->id) || !memchr(v->title, 0, sizeof v->title) ||
      !memchr(v->agent, 0, sizeof v->agent) || !memchr(v->agent_name, 0, sizeof v->agent_name))
    return false;
  if (v->used == 0 || v->texts[v->used - 1] != 0) return v->count == 0 && v->footer == NO_FOOTER;
  for (int i = 0; i < v->count; i++)
    if (v->e[i].text >= v->used || !memchr(v->e[i].key, 0, sizeof v->e[i].key)) return false;
  return v->footer == NO_FOOTER || v->footer < v->used;
}

void views_init(void) {
  memset(slots, 0, sizeof slots);
  for (int s = 0; s < VIEWS_MAX; s++) {
    char key[12];
    key_of(s, key, sizeof key);
    size_t len = sizeof record;
    view_t *v = &slots[s];
    if (!kv_get_blob("mural", key, record, &len) || len < HEAD) continue;
    memcpy(v, record, HEAD);
    size_t entries = v->count <= VIEW_ENTRIES ? v->count * sizeof(view_entry_t) : 0;
    if (v->count > VIEW_ENTRIES || v->used > VIEW_TEXTS || len != HEAD + entries + v->used) {
      memset(v, 0, sizeof *v);
      continue;
    }
    memcpy(v->e, record + HEAD, entries);
    memcpy(v->texts, record + HEAD + entries, v->used);
    if (!valid(v, len)) {
      LOGW(TAG, "tela guardada em %s não deu para ler: fica de fora", key);
      memset(v, 0, sizeof *v);
      continue;
    }
    if (v->seq > last_seq) last_seq = v->seq;
  }
  if (views_count()) LOGI(TAG, "%d tela(s) guardada(s)", views_count());
}

int views_count(void) {
  int n = 0;
  for (int s = 0; s < VIEWS_MAX; s++) n += slots[s].version != 0;
  return n;
}

// O lugar da `i`-ésima mais nova.
static int slot_at(int i) {
  int order[VIEWS_MAX], n = 0;
  for (int s = 0; s < VIEWS_MAX; s++) {
    if (!slots[s].version) continue;
    int at = n++;
    while (at > 0 && slots[order[at - 1]].seq < slots[s].seq) order[at] = order[at - 1], at--;
    order[at] = s;
  }
  return i >= 0 && i < n ? order[i] : -1;
}

view_t *views_at(int i) {
  int s = slot_at(i);
  return s >= 0 ? &slots[s] : NULL;
}

static int find_slot(const char *id) {
  for (int s = 0; s < VIEWS_MAX; s++)
    if (slots[s].version && strcmp(slots[s].id, id) == 0) return s;
  return -1;
}

view_t *views_find(const char *id) {
  int s = find_slot(id);
  return s >= 0 ? &slots[s] : NULL;
}

// Copia o texto para `texts` (sem cortar um caractere UTF-8 ao meio, até `max` bytes); devolve onde começa, ou -1
// se não coube.
static int add_text(view_t *v, const char *in, size_t max) {
  size_t n = strlen(in);
  if (n > max) {
    n = max;
    while (n > 0 && (in[n] & 0xC0) == 0x80) n--;
  }
  if (v->used + n + 1 > VIEW_TEXTS) return -1;
  int at = v->used;
  memcpy(v->texts + at, in, n);
  v->texts[at + n] = 0;
  v->used += (uint16_t)(n + 1);
  return at;
}

static const char *str(const cJSON *o, const char *key) {
  const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, key));
  return s ? s : "";
}

static int num(const cJSON *o, const char *key) {
  const cJSON *n = cJSON_GetObjectItemCaseSensitive(o, key);
  return cJSON_IsNumber(n) ? (int)n->valuedouble : 0;
}

// O frame numa tela. Os limites são os do servidor; um texto maior que o esperado é cortado, não recusado.
static bool parse(const cJSON *o, view_t *v) {
  memset(v, 0, HEAD);
  v->version = STORE_VERSION;
  v->footer = NO_FOOTER;
  const char *kind = str(o, "kind");
  v->kind = 0xFF;
  for (int k = 0; k < 4; k++)
    if (strcmp(kind, KINDS[k]) == 0) v->kind = (uint8_t)k;
  strlcpy(v->id, str(o, "id"), sizeof v->id);
  strlcpy(v->agent, str(o, "agentId"), sizeof v->agent);
  strlcpy(v->agent_name, str(o, "agentName"), sizeof v->agent_name);
  strlcpy(v->title, str(o, "title"), sizeof v->title);
  if (v->kind == 0xFF || !v->id[0] || !v->title[0]) return false;
  static const char *const LISTS[] = {"items", "lines", "steps", "timers"};
  static const char *const TEXTS[] = {"text", "text", "text", "label"};
  static const int MAX[] = {VIEW_ENTRIES, 6, 20, VIEW_TIMERS};
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(o, LISTS[v->kind])) {
    if (v->count == MAX[v->kind] || !cJSON_IsObject(item)) break;
    view_entry_t *e = &v->e[v->count];
    memset(e, 0, sizeof *e);
    int at = add_text(v, str(item, TEXTS[v->kind]), v->kind == VIEW_STEPS ? 640 : 240);
    if (at < 0) return false;
    e->text = (uint16_t)at;
    strlcpy(e->key, str(item, "id"), sizeof e->key);
    e->done = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item, "done"));
    const char *icon = str(item, "icon");
    for (int k = 1; k < VIEW_ICON_COUNT; k++)
      if (strcmp(icon, ICONS[k]) == 0) e->icon = (uint8_t)k;
    e->seconds = num(item, v->kind == VIEW_STEPS ? "timer_s" : "seconds");
    if (e->seconds < 0 || e->seconds > 86400) e->seconds = 0;
    if (v->kind == VIEW_TIMERS_KIND && !e->seconds) continue;  // um timer sem tempo não conta
    v->count++;
  }
  if (!v->count) return false;
  v->check = v->kind == VIEW_LIST && !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(o, "check"));
  int current = num(o, "current");
  v->step = (uint8_t)(v->kind == VIEW_STEPS ? (current < 0 ? 0 : current > v->count ? v->count : current) : 0);
  const char *footer = str(o, "footer");
  if (v->kind == VIEW_CARD && footer[0]) {
    int at = add_text(v, footer, 240);
    if (at < 0) return false;
    v->footer = (uint16_t)at;
  }
  return true;
}

// O que a tela mostra, sem o que a pessoa marca: o agente mudou se isso mudou.
static bool same_content(const view_t *a, const view_t *b) {
  if (a->kind != b->kind || a->count != b->count || a->check != b->check || strcmp(a->title, b->title) != 0 ||
      (a->footer == NO_FOOTER) != (b->footer == NO_FOOTER) ||
      (a->footer != NO_FOOTER && strcmp(a->texts + a->footer, b->texts + b->footer) != 0))
    return false;
  for (int i = 0; i < a->count; i++) {
    const view_entry_t *x = &a->e[i], *y = &b->e[i];
    if (strcmp(x->key, y->key) != 0 || x->icon != y->icon || x->seconds != y->seconds ||
        strcmp(view_text(a, i), view_text(b, i)) != 0)
      return false;
  }
  return true;
}

// O que a pessoa mudou aqui vale até uma tela com o mesmo id dizer o mesmo (ADR 0309 §5).
static void keep_choices(const view_t *before, view_t *v) {
  for (int i = 0; i < v->count; i++) {
    for (int k = 0; k < before->count; k++) {
      const view_entry_t *b = &before->e[k];
      if (!b->touched || strcmp(b->key, v->e[i].key) != 0) continue;
      if (b->done != v->e[i].done) v->e[i].done = b->done, v->e[i].touched = 1;
      break;
    }
  }
  if (before->step_touched && v->kind == VIEW_STEPS && before->step != v->step && before->step <= v->count)
    v->step = before->step, v->step_touched = 1;
}

static bool marks_differ(const view_t *a, const view_t *b) {
  for (int i = 0; i < a->count; i++)
    if (a->e[i].done != b->e[i].done) return true;
  return a->step != b->step;
}

// Um lugar para uma tela nova de `size` bytes: o livre, ou o da mais velha (e as mais velhas saem até caber).
static int make_room(size_t size) {
  for (;;) {
    size_t total = size;
    int free_slot = -1, oldest = -1;
    for (int s = 0; s < VIEWS_MAX; s++) {
      if (!slots[s].version) {
        if (free_slot < 0) free_slot = s;
        continue;
      }
      total += stored_size(&slots[s]);
      if (oldest < 0 || slots[s].seq < slots[oldest].seq) oldest = s;
    }
    if (free_slot >= 0 && total <= VIEWS_BUDGET) return free_slot;
    if (oldest < 0) return -1;
    LOGI(TAG, "«%s» sai do mural para caber a nova", slots[oldest].title);
    memset(&slots[oldest], 0, HEAD);
    save_slot(oldest);
  }
}

views_put_t views_put(const char *json, int64_t now, view_t **out) {
  *out = NULL;
  cJSON *o = cJSON_Parse(json);
  bool ok = o && parse(o, &incoming);
  cJSON_Delete(o);
  if (!ok) {
    LOGW(TAG, "tela de agente que não deu para ler");
    return VIEWS_BAD;
  }
  if (stored_size(&incoming) > VIEWS_BUDGET) {
    LOGW(TAG, "«%s» não cabe no Charm (%u bytes)", incoming.title, (unsigned)stored_size(&incoming));
    return VIEWS_BAD;
  }
  int s = find_slot(incoming.id);
  views_put_t result = VIEWS_ADDED;
  if (s >= 0) {
    view_t *before = &slots[s];
    bool same = same_content(before, &incoming);
    bool echo = same && now < echo_until[s];
    keep_choices(before, &incoming);
    result = echo ? VIEWS_ECHO : same ? VIEWS_SAME : VIEWS_UPDATED;
    if (echo && !views_owed(&incoming)) echo_until[s] = 0;
    // Só o que mudou vai à flash: uma resposta igual ao que já está guardado não grava de novo.
    bool changed = !same || marks_differ(before, &incoming) || views_owed(before) != views_owed(&incoming);
    incoming.seq = echo ? before->seq : ++last_seq;  // mostrada de novo, ela é a mais nova
    changed = changed || incoming.seq != before->seq;
    size_t others = 0;
    for (int k = 0; k < VIEWS_MAX; k++)
      if (k != s && slots[k].version) others += stored_size(&slots[k]);
    if (others + stored_size(&incoming) > VIEWS_BUDGET) {  // cresceu: as outras, da mais velha, saem até caber
      int was = s;
      int64_t echo = echo_until[was];
      memset(before, 0, HEAD);
      s = make_room(stored_size(&incoming));
      if (s != was) save_slot(was);  // o lugar antigo fica vazio também na flash
      if (s >= 0) echo_until[s] = echo;
      changed = true;
    }
    if (s < 0) return VIEWS_BAD;
    memcpy(&slots[s], &incoming, HEAD + incoming.count * sizeof(view_entry_t));
    memcpy(slots[s].texts, incoming.texts, incoming.used);
    if (changed) save_slot(s);
  } else {
    incoming.seq = ++last_seq;
    s = make_room(stored_size(&incoming));
    if (s < 0) return VIEWS_BAD;
    echo_until[s] = 0;
    memcpy(&slots[s], &incoming, HEAD + incoming.count * sizeof(view_entry_t));
    memcpy(slots[s].texts, incoming.texts, incoming.used);
    save_slot(s);
  }
  *out = &slots[s];
  return result;
}

bool views_close(const char *id) {
  int s = find_slot(id);
  if (s < 0) return false;
  LOGI(TAG, "«%s» fechada pelo agente", slots[s].title);
  memset(&slots[s], 0, HEAD);
  echo_until[s] = 0;
  save_slot(s);
  return true;
}

void views_toggle(view_t *v, int i) {
  if (i < 0 || i >= v->count || !v->check) return;
  v->e[i].done = !v->e[i].done;
  v->e[i].touched = 1;
}

void views_go(view_t *v, int step) {
  if (step < 0 || step > v->count || step == v->step) return;
  v->step = (uint8_t)step;
  v->step_touched = 1;
}

bool views_owed(const view_t *v) {
  if (v->step_touched) return true;
  for (int i = 0; i < v->count; i++)
    if (v->e[i].touched) return true;
  return false;
}

bool views_report(view_t *v, int64_t now) {
  if (!views_owed(v)) return true;
  const char *items[VIEW_ENTRIES];
  bool done[VIEW_ENTRIES];
  int n = 0;
  for (int i = 0; i < v->count; i++) {
    if (!v->e[i].touched) continue;
    items[n] = v->e[i].key;
    done[n++] = v->e[i].done;
  }
  if (!link_view_done(v->id, items, done, n, v->kind == VIEW_STEPS && v->step_touched ? v->step : -1)) return false;
  echo_until[v - slots] = now + ECHO_MS;
  LOGI(TAG, "«%s»: o que a pessoa mudou foi ao servidor (%d item(ns)%s)", v->title, n,
       v->step_touched ? ", e o passo" : "");
  return true;
}

int views_report_all(int64_t now) {
  int left = 0;
  for (int s = 0; s < VIEWS_MAX; s++)
    if (slots[s].version && !views_report(&slots[s], now)) left++;
  return left;
}

void views_save(const view_t *v) { save_slot((int)(v - slots)); }

int views_checked(const view_t *v) {
  int n = 0;
  for (int i = 0; i < v->count; i++) n += v->e[i].done;
  return n;
}
