// A conta dos lugares, da primeira tela do dia, do foco, dos avisos e dos lembretes de lugar (core/places.c,
// wake.c, focus.c, notices.c, reminders.c), no computador: o relógio é o do teste, e a flash, uma tabela na memória.
#include <assert.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "focus.h"
#include "kv.h"
#include "notices.h"
#include "os.h"
#include "places.h"
#include "reminders.h"
#include "wake.h"

// ---- A flash e o registro, de mentira ----
static struct {
  char key[48];
  unsigned char data[4096];
  size_t len;
} flash[16];
static int writes;

static int slot(const char *space, const char *key, int make) {
  char k[48];
  snprintf(k, sizeof k, "%s/%s", space, key);
  for (int i = 0; i < 16; i++)
    if (strcmp(flash[i].key, k) == 0) return i;
  if (!make) return -1;
  for (int i = 0; i < 16; i++)
    if (!flash[i].key[0]) return snprintf(flash[i].key, sizeof flash[i].key, "%s", k), i;
  return -1;
}
bool kv_init(void) { return true; }
bool kv_get_blob(const char *space, const char *key, void *out, size_t *len) {
  int i = slot(space, key, 0);
  if (i < 0 || flash[i].len > *len) return false;
  memcpy(out, flash[i].data, flash[i].len);
  *len = flash[i].len;
  return true;
}
bool kv_set_blob(const char *space, const char *key, const void *data, size_t len) {
  int i = slot(space, key, 1);
  memcpy(flash[i].data, data, len);
  flash[i].len = len;
  writes++;
  return true;
}
void os_log(char level, const char *tag, const char *fmt, ...) { (void)level, (void)tag, (void)fmt; }

#define MIN (60 * 1000LL)

static place_event_t next_event(void) {
  place_event_t e;
  assert(places_peek(&e));
  places_pop();
  return e;
}

static void test_places(void) {
  places_init();
  assert(places_current() == PLACE_NONE && places_marked() == 0);
  // Marcar a rede de agora não é chegar: a pessoa já está lá.
  places_mark("CasaWifi", PLACE_HOME, true, 0);
  assert(places_of("CasaWifi") == PLACE_HOME && places_current() == PLACE_HOME);
  assert(places_marked() == 1u << PLACE_HOME);
  place_event_t e;
  assert(!places_peek(&e));
  assert(places_tick(PLACE_HOME, 1 * MIN, 1000) == PLACE_NONE);

  // O roteador cai por 5 min e volta: nem saída nem chegada.
  assert(places_tick(PLACE_NONE, 2 * MIN, 1060) == PLACE_NONE);
  assert(places_tick(PLACE_NONE, 7 * MIN, 1360) == PLACE_NONE);
  assert(places_tick(PLACE_HOME, 7 * MIN + 1, 1361) == PLACE_NONE);
  assert(!places_peek(&e));

  // Sai de casa: depois de 10 min sem a rede, a saída, na hora em que deixou de vê-la.
  assert(places_tick(PLACE_NONE, 8 * MIN, 2000) == PLACE_NONE);
  assert(places_tick(PLACE_NONE, 17 * MIN, 2540) == PLACE_NONE);
  assert(places_tick(PLACE_NONE, 18 * MIN, 2600) == PLACE_NONE);
  e = next_event();
  assert(e.place == PLACE_HOME && !e.arrived && e.at == 2000);
  assert(places_current() == PLACE_NONE);

  // Chega ao trabalho (uma rede marcada depois): chegada.
  places_mark("Escritorio", PLACE_WORK, false, 18 * MIN);
  assert(places_tick(PLACE_WORK, 30 * MIN, 3000) == PLACE_WORK);
  e = next_event();
  assert(e.place == PLACE_WORK && e.arrived && e.at == 3000);

  // Do trabalho direto para casa (sem intervalo sem rede): sai de um e chega ao outro.
  assert(places_tick(PLACE_WORK, 89 * MIN, 6540) == PLACE_NONE);
  assert(places_tick(PLACE_HOME, 90 * MIN, 6600) == PLACE_HOME);
  e = next_event();
  assert(e.place == PLACE_WORK && !e.arrived);
  e = next_event();
  assert(e.place == PLACE_HOME && e.arrived);
  // ... e de volta ao trabalho em 2 min: troca de lugar sem tocar nada (não ficou 10 min longe dele).
  assert(places_tick(PLACE_WORK, 92 * MIN, 6720) == PLACE_NONE);
  e = next_event();
  assert(e.place == PLACE_HOME && !e.arrived);
  assert(!places_peek(&e));

  // Guardado: depois de reiniciar, segue no mesmo lugar, e voltar à rede de lá não é chegar.
  places_init();
  assert(places_current() == PLACE_WORK && places_of("Escritorio") == PLACE_WORK);
  assert(places_tick(PLACE_WORK, 1000, 7000) == PLACE_NONE);

  // Sem conexão, os eventos esperam; passando de PLACE_EVENTS, sai o mais antigo.
  for (int i = 0; i < PLACE_EVENTS + 2; i++) {
    assert(places_tick(PLACE_HOME, (200 + i * 40) * MIN, 9000 + i) != PLACE_WORK);
    assert(places_tick(PLACE_WORK, (220 + i * 40) * MIN, 9500 + i) != PLACE_HOME);
  }
  int n = 0;
  while (places_peek(&e)) places_pop(), n++;
  assert(n == PLACE_EVENTS);

  // Esquecer a rede tira o lugar dela.
  places_forget("CasaWifi");
  assert(places_of("CasaWifi") == PLACE_NONE && places_marked() == 1u << PLACE_WORK);
  assert(place_of_key("casa") == PLACE_HOME && place_of_key("praia") == PLACE_NONE);
}

static void test_wake(void) {
  setenv("TZ", "UTC0", 1);
  tzset();
  wake_init();
  const int64_t day = 1797379200;  // 2026-12-15 00:00 UTC
  const int64_t H = 3600 * 1000LL;
  // Ligar não conta; apagar 8 h e acender às 07:00 é a primeira tela do dia, uma vez.
  assert(!wake_screen(true, 0, day + 22 * 3600 - 86400));
  assert(!wake_screen(false, 1 * H, day - 3600));
  assert(wake_screen(true, 9 * H, day + 7 * 3600));
  assert(!wake_screen(false, 9 * H + 1, day + 7 * 3600));
  assert(!wake_screen(true, 14 * H, day + 12 * 3600));
  // Apagada 3 h: não conta; antes das 05:00: não conta; sem hora certa: não conta.
  wake_init();
  assert(!wake_screen(false, 20 * H, day + 86400));
  assert(!wake_screen(true, 23 * H, day + 86400 + 6 * 3600));
  assert(!wake_screen(false, 23 * H, day + 86400 + 6 * 3600));
  assert(!wake_screen(true, 28 * H, day + 86400 + 4 * 3600));
  assert(!wake_screen(false, 28 * H, 0));
  assert(!wake_screen(true, 33 * H, 0));
  // O dia ficou guardado: reiniciar no mesmo dia não manda de novo.
  assert(!wake_screen(false, 33 * H, day + 7 * 3600 + 60));
  assert(wake_day(day + 23 * 3600) == wake_day(day));
  wake_init();
  assert(!wake_screen(false, 0, day + 8 * 3600));
  assert(!wake_screen(true, 5 * H, day + 13 * 3600));
}

static void test_focus(void) {
  char t[48];
  focus_count_text(3, 1, t, sizeof t);
  assert(strcmp(t, "3 avisos, 1 pedido") == 0);
  focus_count_text(1, 0, t, sizeof t);
  assert(strcmp(t, "1 aviso") == 0);
  focus_count_text(0, 2, t, sizeof t);
  assert(strcmp(t, "2 pedidos") == 0);
  focus_init();
  assert(!focus_active());
  focus_enter(1797379200 + 14 * 3600 + 5 * 60, true);
  assert(focus_active() && focus_by_face());
  focus_since_text(t, sizeof t);
  assert(strcmp(t, "14:05") == 0);
  focus_hold_decision();
  focus_init();  // reiniciou: continua em foco (a conta dos pedidos recomeça: eles voltam do servidor)
  assert(focus_active());
  focus_hold_decision();
  assert(focus_leave() == 1 && !focus_active());
}

static notice_t notice(const char *id, bool urgent, bool held) {
  notice_t n = {.urgent = urgent, .held = held};
  snprintf(n.id, sizeof n.id, "%s", id);
  snprintf(n.text, sizeof n.text, "aviso %s", id);
  return n;
}

static void test_notices(void) {
  notices_init();
  notice_t a = notice("a", false, true), b = notice("b", true, false);
  assert(notices_add(&a) && notices_add(&b) && !notices_add(&a));
  // Em foco, só o urgente aparece; o que esperou o foco só depois de liberado; fora, o mais antigo primeiro.
  assert(notices_next(true) == 1 && notices_next(false) == 1);
  assert(notices_held() == 1 && notices_release() == 1 && notices_held() == 0);
  assert(notices_next(false) == 0);
  // Apareceu sem ninguém ver: só de novo ao acender a tela.
  notices_shown("a");
  assert(notices_next(false) == 1);
  notices_wake();
  assert(notices_next(false) == 0);
  // Visto: sai, e o "visto" espera o servidor; o servidor manda de novo antes de saber: não volta, e o visto vai de
  // novo.
  notices_seen("a");
  assert(notices_count() == 1 && strcmp(notices_next_ack(), "a") == 0);
  notices_acked("a");
  assert(notices_next_ack() == NULL);
  assert(!notices_add(&a) && strcmp(notices_next_ack(), "a") == 0);
  // Cheio: o mais antigo sai.
  for (int i = 0; i < NOTICES_MAX + 1; i++) {
    char id[8];
    snprintf(id, sizeof id, "n%d", i);
    notice_t n = notice(id, false, false);
    assert(notices_add(&n));
  }
  assert(notices_count() == NOTICES_MAX && strcmp(notices_at(0)->id, "n1") == 0);
}

static void test_reminders(void) {
  setenv("TZ", "UTC0", 1);
  tzset();
  reminders_init();
  const int64_t now = 1797379200 + 10 * 3600;
  reminder_t home = {.place = PLACE_HOME};
  snprintf(home.id, sizeof home.id, "lixo");
  snprintf(home.text, sizeof home.text, "Tirar o lixo");
  reminder_t later = {.at = now + 3600, .set_at = now + 3600};
  snprintf(later.id, sizeof later.id, "medico");
  snprintf(later.text, sizeof later.text, "Ligar pro médico");
  // Um de lugar não passa da hora (não tem hora) e não toca sem chegar.
  assert(reminders_set(&home, REM_WHY_NONE, now) == REM_SET_ADDED);
  assert(reminders_set(&later, REM_WHY_NONE, now) == REM_SET_ADDED);
  assert(reminders_clock_known(now) == 0);
  assert(reminders_due(now) == -1 && reminders_due(0) == -1);
  char label[48];
  reminder_label(reminders_at(0), now, label, sizeof label);
  assert(strcmp(label, "ao chegar em Casa") == 0);
  // Chegar ao trabalho não toca o de casa; chegar em casa toca, mesmo sem hora certa.
  assert(reminders_arrived(PLACE_WORK) == 0);
  assert(reminders_arrived(PLACE_HOME) == 1);
  assert(reminders_due(0) == 0 && strcmp(reminders_at(0)->id, "lixo") == 0);
  // O sync de cada conexão manda de novo: segue esperando tocar.
  assert(reminders_set(&home, REM_WHY_NONE, now) == REM_SET_UPDATED);
  assert(reminders_due(0) == 0);
  // Adiado: vira um de hora.
  reminders_snooze("lixo", now);
  const reminder_t *r = reminders_at(0);
  assert(r->place == PLACE_NONE && r->at == now + REMINDER_SNOOZE_MIN * 60 && reminders_due(now) == -1);
  // Guardado na versão 2; um registro da versão 1 (sem lugar) é lido com o lugar zerado.
  reminders_init();
  assert(reminders_count() == 2);
  int i = slot("gadget", "reminders", 0);
  flash[i].data[0] = 1;  // a versão
  size_t items = flash[i].len - 2 * sizeof(reminder_t);  // onde começa a lista (depois da versão e da conta)
  for (int k = 0; k < 2; k++) flash[i].data[items + k * sizeof(reminder_t) + offsetof(reminder_t, place)] = 0xAA;
  reminders_init();
  assert(reminders_count() == 2 && reminders_at(0)->place == PLACE_NONE && reminders_at(1)->place == PLACE_NONE);
}

int main(void) {
  test_places();
  test_wake();
  test_focus();
  test_notices();
  test_reminders();
  printf("avisos: ok (%d gravações na flash)\n", writes);
  return 0;
}
