#include "avisos.h"

#include <stdio.h>
#include <string.h>

#include "app_ui.h"
#include "board_info.h"
#include "focus.h"
#include "motion.h"
#include "notices.h"
#include "os.h"
#include "places.h"
#include "reminders.h"
#include "settings.h"
#include "ui.h"
#include "ui_avisos.h"
#include "wake.h"
#include "wifi.h"

static const char *TAG = "avisos";

static int64_t mono_ms(void) { return os_us() / 1000; }

// A primeira tela do dia que ainda não foi ao servidor (sem conexão, ou em foco: vai ao sair, se ainda for o mesmo
// dia); 0 se nenhuma.
static int64_t wake_pending;

void avisos_init(void) {
  notices_init();
  focus_init();
  places_init();
  wake_init();
  avisos_prefs();
}

void avisos_prefs(void) {
  link_prefs_t p = {.notices = settings.notices, .focus = focus_active(), .morning = settings.morning != 0,
                    .places = places_marked()};
  link_set_prefs(&p);
}

// O que espera ir ao servidor: os "vistos", as chegadas e saídas e a primeira tela do dia. Cada um sai da fila só
// depois de enviado; sem conexão, todos ficam para a próxima.
static void send_waiting(void) {
  for (const char *id = notices_next_ack(); id && link_notice_seen(id); id = notices_next_ack()) notices_acked(id);
  place_event_t ev;
  while (places_peek(&ev) && link_place_event(place_key((place_t)ev.place), ev.arrived, ev.at)) places_pop();
  if (wake_pending && !focus_active()) {
    int64_t wall = wall_now();
    if (wall && wake_day(wall) != wake_day(wake_pending)) wake_pending = 0;  // de outro dia: não é mais o acordar
    else if (link_wake_event(wake_pending)) {
      LOGI(TAG, "primeira tela do dia: avisado o servidor");
      wake_pending = 0;
    }
  }
}

void avisos_online(void) { send_waiting(); }

void avisos_notice(const link_notice_t *in) {
  if (!in) return;
  // Os Ajustes mudaram no caminho (o servidor ainda não sabia): o que eles não querem não aparece.
  if (settings.notices == NOTICES_OFF || (settings.notices == NOTICES_URGENT && !in->urgent)) return;
  notice_t n = {0};
  strlcpy(n.id, in->id, sizeof n.id);
  strlcpy(n.agent, in->agent, sizeof n.agent);
  strlcpy(n.text, in->text, sizeof n.text);
  n.urgent = in->urgent;
  n.at = in->at;
  n.held = focus_active() && !in->urgent;
  if (!notices_add(&n)) {
    send_waiting();  // já visto aqui: o servidor ainda não sabia
    return;
  }
  LOGI(TAG, "aviso%s%s: %s", n.urgent ? " urgente" : "", n.held ? " (espera o fim do foco)" : "", n.text);
}

bool avisos_hold_decision(void) {
  if (!focus_active()) return false;
  focus_hold_decision();
  LOGI(TAG, "pedido em foco: espera em silêncio");
  return true;
}

// Quem mandou: o agente da lista, ou o padrão se ele já não está nela.
static void notice_agent(const char *id, agent_t *out) {
  BIG_STATIC static agent_t all[LINK_MAX_AGENTS];
  int i = link_agent_index(id);
  *out = PLACEHOLDER;
  if (i >= 0 && link_agents(all, LINK_MAX_AGENTS) > i) *out = all[i];
}

// A tela de um aviso: Ok (ou fechar: deslizar para baixo, PWR, BOOT) é visto. Se a tela apagar sem ninguém, fica
// esperando a pessoa acender a tela de novo.
static void notice_screen(int index) {
  notice_t n = *notices_at(index);  // a lista pode mudar enquanto a tela está aberta
  agent_t who;
  notice_agent(n.agent, &who);
  char when[32] = "";
  int64_t wall = wall_now();
  if (n.at) reminder_when(n.at, wall ? wall : n.at, when, sizeof when);
  LOGI(TAG, "aviso na tela: %s", n.text);
  set_screen(true);
  last_activity = mono_ms();
  cue(n.urgent ? SND_ATTENTION : SND_REPLY);
  const char *hint = board()->plus ? "BOOT Ok · PWR fecha" : "Toque em Ok · deslize p/ baixo fecha";
  motion_next(MOTION_FROM_BOTTOM);
  bool seen = false;
  const int64_t shown_at = mono_ms();
  for (;;) {
    // O agente pula no primeiro segundo (um quadro a cada 60 ms); depois a tela fica parada.
    float t = (float)(mono_ms() - shown_at) / 1000.0f;
    ui_notice_t v = {.who = &who, .when = when, .text = n.text, .hint = hint, .urgent = n.urgent, .t = t,
                     .focus = board()->plus ? 0 : -1};
    app_buttons_t bs;
    ui_draw_notice(fb, &v, &bs);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, t < 1.3f ? 60 : 1000)) {
      if (screen_idle()) break;
      continue;
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (tapped(g, &bs) == 0 || app_back(&e, g) || (pressed && e.button == BTN_BOOT)) {
      seen = true;
      break;
    }
  }
  last_activity = mono_ms();
  if (seen) {
    notices_seen(n.id);
    send_waiting();
  } else {
    notices_shown(n.id);
    LOGI(TAG, "aviso sem ninguém ver: aparece de novo ao acender a tela");
  }
  while (board()->touch && touch_down_now()) os_delay_ms(30);  // o dedo que fechou não vira outro gesto
}

// O que espera agora (avisos que esperaram e pedidos), em palavras; vazio se nada.
static void waiting_text(char *out, int size) {
  int notices = notices_held(), decisions = focus_held_decisions();
  if (notices || decisions) focus_count_text(notices, decisions, out, size);
  else out[0] = 0;
}

// A tela do foco. true se a pessoa escolheu sair.
static bool focus_screen(void) {
  const char *hint = board()->plus ? "BOOT sai do foco · PWR volta" : "Deslize p/ baixo volta";
  motion_next(MOTION_FROM_RIGHT);
  for (;;) {
    char since[8], waiting[48];
    focus_since_text(since, sizeof since);
    waiting_text(waiting, sizeof waiting);
    ui_focus_t v = {.since = since, .waiting = waiting, .hint = hint, .focus = board()->plus ? 0 : -1};
    app_buttons_t bs;
    ui_draw_focus(fb, &v, &bs);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) return false;
      continue;  // redesenha: um pedido ou um aviso pode ter chegado
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (tapped(g, &bs) == 0 || (pressed && e.button == BTN_BOOT)) return true;
    if (app_back(&e, g)) return false;
  }
}

// Sai do foco: o resumo do que esperou, e os avisos aparecem em seguida. true se um pedido ficou aberto na tela.
static bool leave_focus(void) {
  int notices = notices_held(), decisions = focus_leave();
  avisos_prefs();
  send_waiting();  // a primeira tela do dia que esperou o foco
  char counts[48] = "";
  if (notices || decisions) focus_count_text(notices, decisions, counts, sizeof counts);
  LOGI(TAG, "saiu do foco: %s", counts[0] ? counts : "nada esperou");
  const char *hint = board()->plus ? "BOOT continua" : "Toque continua";
  ui_draw_focus_left(fb, counts, hint, board()->plus ? 0 : -1, &(app_buttons_t){0});
  present(fb);
  int64_t until = mono_ms() + 8000;
  while (mono_ms() < until) {  // qualquer toque ou botão segue; sem ninguém, segue sozinho
    button_event_t e;
    touch_gesture_t g;
    if (input_wait(&e, &g, 500) && (g != TOUCH_NONE || e.pressed)) break;
  }
  while (board()->touch && touch_down_now()) os_delay_ms(30);
  // Só agora (o resumo ficou na tela) os avisos que esperaram aparecem, pela volta do relógio, um por vez; o pedido
  // mais antigo abre já.
  notices_release();
  return decisions && decisions_show_waiting();
}

bool avisos_focus_app(void) {
  if (!focus_active()) {
    focus_enter(wall_now(), false);
    avisos_prefs();
    cue(SND_DONE);
  }
  return focus_screen() && leave_focus();
}

bool avisos_turned(bool down) {
  if (down) {
    if (!focus_active()) {
      focus_enter(wall_now(), true);
      avisos_prefs();
      cue(SND_DONE);
    }
  } else if (!focus_by_face()) {
    return false;  // desvirar só mostra a saída de quem entrou virando
  }
  if (focus_screen()) leave_focus();
  return true;
}

void avisos_place_menu(const char *ssid, bool connected) {
  static const place_t ORDER[] = {PLACE_HOME, PLACE_WORK, PLACE_NONE};
  const char *labels[3], *values[3];
  place_t now = places_of(ssid);
  int sel = 0;
  for (int i = 0; i < 3; i++) {
    labels[i] = place_label(ORDER[i]);
    values[i] = ORDER[i] == now ? "atual" : "";
    if (ORDER[i] == now) sel = i;
  }
  // A mesma dica do menu do Wi-Fi, de onde se chega aqui.
  const char *hint = board()->touch ? "Deslize · toque escolhe · direita volta" : "PLUS próximo · BOOT escolhe · PWR volta";
  for (;;) {
    ui_draw_menu(fb, "Lugar da rede", labels, values, 3, sel, hint);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 30000)) return;
    bool pressed = g == TOUCH_NONE && e.pressed;
    if ((pressed && e.button == BTN_PWR) || g == TOUCH_RIGHT) return;
    if (pressed && e.button == BTN_PLUS) sel = (sel + 1) % 3;
    else if (g == TOUCH_DOWN) sel = sel < 2 ? sel + 1 : sel;
    else if (g == TOUCH_UP) sel = sel > 0 ? sel - 1 : 0;
    else if ((pressed && e.button == BTN_BOOT) || g == TOUCH_TAP) break;
  }
  place_t p = ORDER[sel];
  places_mark(ssid, p, connected, mono_ms());
  avisos_prefs();
  // Numa linha só (ui_draw_message não quebra; a mais longa tem 193 px): o que a escolha faz.
  const char *line = p == PLACE_HOME   ? "Lembretes de casa tocam aqui"
                     : p == PLACE_WORK ? "Lembretes do trabalho tocam aqui"
                                       : "Esta rede não marca lugar";
  ui_draw_message(fb, place_label(p), line);
  present(fb);
  os_delay_ms(2500);
}

const char *avisos_caption(char *buf, size_t size) {
  if (!focus_active()) return NULL;
  char since[8], waiting[48];
  focus_since_text(since, sizeof since);
  waiting_text(waiting, sizeof waiting);
  // Numa linha: o que espera, se algo espera (o "desde" fica na tela do Foco); senão, desde quando.
  if (waiting[0]) snprintf(buf, size, "Em foco · %s", waiting);
  else snprintf(buf, size, "Em foco%s%s", since[0] ? " desde " : "", since);
  return buf;
}

bool avisos_tick(bool screen_on, bool can_show) {
  int64_t now = mono_ms(), wall = wall_now();
  // Os lugares: a rede de agora diz onde o Charm está; chegar a um lugar faz os lembretes dele tocarem (clocks_tick
  // os toca logo depois, pela fila de sempre).
  wifi_status_t w = wifi_status();
  place_t arrived = places_tick(w.state == WIFI_CONNECTED ? places_of(w.ssid) : PLACE_NONE, now, wall);
  if (arrived != PLACE_NONE) {
    int n = reminders_arrived(arrived);
    LOGI(TAG, "chegou em %s: %d lembrete(s) para tocar", place_label(arrived), n);
  }
  // A tela: acender conta para a primeira tela do dia e traz de volta os avisos que ninguém viu.
  static bool was_on = true;  // a partida acende a tela, e ela não conta como acordar
  bool drew = false;
  if (screen_on != was_on) {
    was_on = screen_on;
    if (screen_on) notices_wake();
    if (wake_screen(screen_on, now, wall) && settings.morning) {
      LOGI(TAG, "primeira tela do dia%s", focus_active() ? " (vai ao servidor ao sair do foco)" : "");
      wake_pending = wall;
    }
    // Quem entrou em foco virando o Charm e o pegou de volta vê a saída.
    if (screen_on && can_show && focus_by_face()) {
      if (focus_screen()) leave_focus();
      drew = true;
    }
  }
  send_waiting();
  if (can_show) {
    int i = notices_next(focus_active());
    if (i >= 0) {
      notice_screen(i);
      drew = true;
    }
  }
  return drew;
}
