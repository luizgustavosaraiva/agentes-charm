#include "mural.h"

#include <stdio.h>
#include <string.h>

#include "app_ui.h"
#include "board_info.h"
#include "gestures.h"
#include "motion.h"
#include "os.h"
#include "screen.h"
#include "timers.h"
#include "ui_views.h"
#include "views.h"

static const char *TAG = "mural";

#define BANNER_MS 4000   // o aviso do que chegou com a tela aberta
#define STATUS_MS 2500   // o que um toque fez, no pé

static bool showing;

void mural_init(void) { views_init(); }
bool mural_showing(void) { return showing; }
int mural_count(void) { return views_count(); }

// Os timers de uma tela que saiu do Charm (fechada pelo agente, ou a mais velha, para caber outra) param.
static void drop_orphan_timers(void) {
  for (int i = 0; i < NAMED_TIMERS; i++) {
    const char *owner = named_timers[i].owner;
    if (owner[0] && !views_find(owner)) named_timers_drop(owner);
  }
}

// Os timers de uma tela de timers começam quando ela chega: todos numa nova; numa mudada, só os que não estavam
// contando (o agente mandar a mesma tela de novo não zera o que já conta).
static void start_timers(const view_t *v, bool all) {
  for (int i = 0; i < v->count; i++) {
    const view_entry_t *e = &v->e[i];
    if (!all && named_timer_find(v->id, e->key) >= 0) continue;
    named_timer_start(v->id, e->key, view_text(v, i), e->seconds, now_ms());
  }
}

// Guarda o que o evento traz. `*out`: a tela (NULL se fechou ou não deu para ler).
static views_put_t take(const link_event_t *e, view_t **out) {
  *out = NULL;
  if (e->type == LINK_VIEW_CLOSE) {
    views_close(e->id);
    drop_orphan_timers();
    return VIEWS_SAME;
  }
  views_put_t r = views_put(e->view, now_ms(), out);
  drop_orphan_timers();
  if (r == VIEWS_BAD) return r;
  const view_t *v = *out;
  if (v->kind == VIEW_TIMERS_KIND && (r == VIEWS_ADDED || r == VIEWS_UPDATED)) start_timers(v, r == VIEWS_ADDED);
  static const char *const WHAT[] = {"nova", "mudada", "mostrada de novo", "confirmada pelo servidor"};
  LOGI(TAG, "«%s» de %s: %s", v->title, v->agent_name, WHAT[r]);
  return r;
}

// O timer do passo `step` de `v`: a chave dele na tela e o nome com que toca.
static void step_timer(const view_t *v, int step, char *key, size_t key_size, char *label, size_t label_size) {
  snprintf(key, key_size, "p%d", step + 1);
  snprintf(label, label_size, "Passo %d · %s", step + 1, v->title);
}

static void timer_view(int k, int seconds, ui_view_timer_t *out) {
  int64_t left = k >= 0 ? named_timer_left(k, now_ms()) : seconds * 1000LL;
  // Arredondado para cima: "00:01" até acabar, nunca "00:00" ainda contando.
  format_duration(left > 0 ? left + 999 : 0, false, out->clock, sizeof out->clock);
  if (k < 0) out->state = UI_TIMER_READY;
  else if (named_timer_running(k)) out->state = UI_TIMER_RUNNING;
  else if (named_timers[k].ended) out->state = UI_TIMER_ENDED;
  else if (named_timers[k].left > 0) out->state = UI_TIMER_PAUSED;
  else out->state = UI_TIMER_READY;
}

// O timer `key` de `v` (o de um passo, ou um da tela de timers): começa, pausa, continua ou recomeça.
static void timer_touch(const view_t *v, const char *key, const char *label, int seconds) {
  int k = named_timer_find(v->id, key);
  if (k < 0) {
    named_timer_start(v->id, key, label, seconds, now_ms());
    LOGI(TAG, "timer «%s»: começou (%d s)", label, seconds);
  } else {
    named_timer_toggle(k, now_ms());
    LOGI(TAG, "timer «%s»: %s", label, named_timer_running(k) ? "contando" : "pausado");
  }
}

static bool any_running(const view_t *v) {
  for (int i = 0; i < NAMED_TIMERS; i++)
    if (strcmp(named_timers[i].owner, v->id) == 0 && named_timer_running(i)) return true;
  return false;
}

// A página da lista com o primeiro item por marcar (a pessoa volta para onde parou).
static int first_open_page(const view_t *v) {
  if (v->kind != VIEW_LIST || !v->check) return 0;
  for (int i = 0; i < v->count; i++)
    if (!v->e[i].done) return i / ui_view_rows();
  return 0;
}

// Como usar, e a mesma mais curta (com a página na frente, numa lista longa, a longa não cabe).
static void hint_of(const view_t *v, const char **hint, const char **shorter) {
  bool plus = board()->plus, shake = gestures_present();
  switch (v->kind) {
    case VIEW_LIST:
      if (!v->check) *hint = plus ? "PLUS rola · PWR volta" : "P/ cima: mais · p/ baixo volta", *shorter = *hint;
      else if (plus) *hint = "PLUS desce · BOOT marca · PWR volta", *shorter = "PLUS desce · BOOT marca";
      else *hint = "Toque marca · p/ baixo volta", *shorter = "Toque marca · p/ cima: mais";
      return;
    case VIEW_STEPS:
      if (plus) *hint = shake ? "PLUS ou chacoalhe: próximo" : "PLUS próximo · PWR volta";
      else *hint = shake ? "Deslize ou chacoalhe: próximo" : "Deslize p/ esquerda: próximo";
      *shorter = *hint;
      return;
    case VIEW_TIMERS_KIND:
      *hint = plus ? "BOOT começa/pausa · PWR volta" : "Toque começa/pausa · p/ baixo volta";
      *shorter = plus ? "BOOT começa/pausa" : "Toque começa/pausa";
      return;
    default: *hint = *shorter = plus ? "PWR volta" : "Deslize p/ baixo volta"; return;
  }
}

// Ao sair: o que a pessoa mudou vai ao agente (ou fica para quando a conexão voltar), e a tela principal diz qual.
static void leave(view_t *v, bool changed) {
  if (!changed) return;
  views_save(v);
  if (!views_owed(v)) return;  // desfez o que tinha feito: nada a contar
  bool sent = views_report(v, now_ms());
  show_note(sent ? "Anotado · o agente fica sabendo" : "Sem conexão · o agente fica sabendo ao voltar", !sent, 3000);
}

// Uma tela de agente aberta, até a pessoa sair, a tela apagar parada ou o agente fechá-la. O que chega do servidor
// enquanto isso segue para app.c (que só guarda: a resposta e o pedido esperam a tela fechar), com um aviso no alto;
// a procura do Charm fecha a tela e toca. `arrived`: abriu sozinha, ao chegar (ao fechar, a tela principal volta
// com o que esperava). Devolve se algo espera na tela principal (uma resposta, um pedido, a procura).
static bool view_screen(const char *id_in, bool arrived) {
  char id[sizeof ((view_t *)0)->id];
  strlcpy(id, id_in, sizeof id);
  view_t *v = views_find(id);
  if (!v) return false;
  LOGI(TAG, "«%s» aberta", v->title);
  showing = true;
  set_screen(true);
  last_activity = now_ms();
  if (arrived) cue(SND_REPLY);
  int page = first_open_page(v), pages = 1;
  int focus = !board()->plus ? -1 : v->kind == VIEW_LIST && v->check ? page * ui_view_rows()
                                  : v->kind == VIEW_TIMERS_KIND        ? 0
                                  : v->kind == VIEW_STEPS              ? UI_VIEW_HIT_TIMER
                                                                       : -1;
  char banner[128] = "", status[96] = "";
  bool status_warn = false;
  int64_t banner_until = 0, status_until = 0;
  bool changed = false, closed = false, first = true, news = false;
  link_event_t deferred = {0};
  bool has_deferred = false;
  motion_next(MOTION_FROM_BOTTOM);
  for (;;) {
    // O que chegou do servidor.
    link_event_t le;
    while (!has_deferred && link_wait(&le, 0)) {
      if (le.type == LINK_VIEW || le.type == LINK_VIEW_CLOSE) {
        view_t *got;
        views_put_t r = take(&le, &got);
        if (strcmp(le.id, id) != 0 && got && r != VIEWS_ECHO && r != VIEWS_BAD) {
          snprintf(banner, sizeof banner, "No Mural: «%s»", got->title);
          banner_until = now_ms() + BANNER_MS;
          cue(SND_REPLY);
        } else if (got && r == VIEWS_UPDATED) {
          snprintf(status, sizeof status, "%s mudou esta tela", got->agent_name[0] ? got->agent_name : "O agente");
          status_warn = false, status_until = now_ms() + STATUS_MS;
        }
        link_event_free(&le);
      } else if (le.type == LINK_FIND || le.type == LINK_UNAUTHORIZED) {
        deferred = le, has_deferred = true;  // a procura toca (e o Charm removido avisa) com a tela fechada
      } else {
        if (le.type == LINK_REPLY && !le.history) {
          const char *who = strcmp(le.agent, v->agent) == 0 && v->agent_name[0] ? v->agent_name : "Um agente";
          snprintf(banner, sizeof banner, "%s respondeu · p/ baixo lê", who);
          banner_until = now_ms() + BANNER_MS;
          news = true;
        } else if (le.type == LINK_DECISION) {
          strlcpy(banner, "Um pedido espera você · p/ baixo", sizeof banner);
          banner_until = now_ms() + BANNER_MS;
          news = true;
        }
        handle_link(&le);
        link_event_free(&le);
      }
      v = views_find(id);
      if (!v) break;
    }
    if (has_deferred) break;
    if (!(v = views_find(id))) {
      closed = true;
      break;
    }
    if (page >= pages) page = 0;
    // A tela.
    ui_view_t s = {.v = v, .page = page, .focus = focus};
    hint_of(v, &s.hint, &s.hint_short);
    if (now_ms() < banner_until) s.banner = banner;
    if (now_ms() < status_until) s.status = status, s.status_warn = status_warn;
    else if (!link_online() && (v->kind == VIEW_LIST ? v->check : v->kind == VIEW_STEPS))
      s.status = "Sem conexão · o agente sabe depois", s.status_warn = true;
    char key[16], label[128];
    if (v->kind == VIEW_TIMERS_KIND) {
      for (int i = 0; i < v->count; i++) timer_view(named_timer_find(v->id, v->e[i].key), v->e[i].seconds, &s.timers[i]);
    } else if (v->kind == VIEW_STEPS && v->step < v->count) {
      step_timer(v, v->step, key, sizeof key, label, sizeof label);
      timer_view(named_timer_find(v->id, key), v->e[v->step].seconds, &s.timers[0]);
    }
    pages = ui_draw_view(fb, &s);
    if (first) present(fb);
    else flush_changed(0, screen()->h);
    first = false;
    // Chacoalhar passa o passo (as mãos ocupadas na receita, no treino).
    gesture_t ge;
    bool shaken = false;
    while (gestures_poll(&ge)) shaken |= ge == GESTURE_SHAKE;
    if (shaken && v->kind == VIEW_STEPS && v->step < v->count) {
      views_go(v, v->step + 1);
      changed = true;
      LOGI(TAG, "«%s»: chacoalhado, passo %d de %d", v->title, v->step + 1, v->count);
      continue;
    }
    // A pessoa. Com um timer contando, a tela anda a cada segundo; sem, espera mais.
    button_event_t e;
    touch_gesture_t g;
    bool timed = any_running(v) || now_ms() < banner_until || now_ms() < status_until;
    if (!input_wait(&e, &g, timed ? 250 : 1000)) {
      if (screen_idle()) break;
      continue;
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    bool plus = pressed && e.button == BTN_PLUS, boot = pressed && e.button == BTN_BOOT;
    int hit = -1;
    if (g == TOUCH_TAP) {
      int x, y;
      touch_where(&x, &y);
      hit = ui_view_hit(x, y);
    }
    if (v->kind == VIEW_STEPS) {
      bool finished = v->step >= v->count;
      if (g == TOUCH_DOWN || (pressed && e.button == BTN_PWR)) break;
      int to = v->step;
      if (g == TOUCH_LEFT || g == TOUCH_UP || plus) to = finished ? v->step : v->step + 1;
      else if (g == TOUCH_RIGHT) to = v->step > 0 ? v->step - 1 : 0;
      else if (hit == UI_VIEW_HIT_RESTART || (boot && finished)) to = 0;
      else if ((hit == UI_VIEW_HIT_TIMER || boot) && !finished && v->e[v->step].seconds) {
        step_timer(v, v->step, key, sizeof key, label, sizeof label);
        timer_touch(v, key, label, v->e[v->step].seconds);
      }
      if (to != v->step) {
        motion_next(to > v->step ? MOTION_FROM_RIGHT : MOTION_FROM_LEFT);
        views_go(v, to);
        changed = true;
        first = true;
      }
      continue;
    }
    if (app_back(&e, g)) break;
    if (v->kind == VIEW_LIST) {
      const int per = ui_view_rows();
      if (hit >= 0 && hit < v->count) {
        views_toggle(v, hit);
        changed = true;
        LOGI(TAG, "«%s»: %s %s", v->title, view_text(v, hit), v->e[hit].done ? "marcado" : "desmarcado");
      } else if (boot && focus >= 0 && focus < v->count && v->check) {
        views_toggle(v, focus);
        changed = true;
      } else if (plus) {
        focus = focus + 1 < v->count ? focus + 1 : 0;  // o realce desce, e a página vai junto
        page = focus / per;
      } else if (g == TOUCH_UP || g == TOUCH_LEFT || (plus && !v->check)) {
        page = page + 1 < pages ? page + 1 : 0;  // o dedo sobe a lista: os de baixo aparecem
        motion_next(MOTION_FROM_RIGHT);
        first = true;
      }
    } else if (v->kind == VIEW_TIMERS_KIND) {
      if (plus) focus = focus + 1 < v->count ? focus + 1 : 0;
      int t = hit >= 0 && hit < v->count ? hit : boot ? focus : -1;
      if (t >= 0) timer_touch(v, v->e[t].key, view_text(v, t), v->e[t].seconds);
    }
  }
  showing = false;
  if (v) leave(v, changed);
  if (closed) show_note("O agente fechou a tela", false, 2500);
  LOGI(TAG, "«%s» fechada", id);
  while (has_touch && touch_down_now()) os_delay_ms(30);  // o dedo que saiu não vira outro gesto
  if (has_deferred) {
    handle_link(&deferred);
    link_event_free(&deferred);
    news = true;
  }
  if (arrived) {
    motion_next(MOTION_FROM_TOP);
    app_overlay_closed();
  }
  return news;
}

void mural_event(link_event_t *e, bool can_open) {
  view_t *v;
  views_put_t r = take(e, &v);
  if (r == VIEWS_BAD) {
    show_note("Uma tela do agente não coube no Charm", true, 3000);
    return;
  }
  if (!v || r == VIEWS_ECHO) return;
  if (can_open) {
    view_screen(v->id, true);
    return;
  }
  char line[128];
  snprintf(line, sizeof line, "No Mural: «%s»", v->title);
  show_note(line, false, 3000);
}

void mural_online(void) {
  int left = views_report_all(now_ms());
  if (left) LOGI(TAG, "%d tela(s) ainda com o que contar ao servidor", left);
}

bool mural_app(void) {
  int focus = board()->plus ? 0 : -1, page = 0, pages = 1;
  const char *hint = board()->plus ? "PLUS próximo · BOOT abre · PWR volta" : "Toque abre · deslize p/ baixo volta";
  for (;;) {
    view_t *list[VIEWS_MAX];
    int n = views_count();
    for (int i = 0; i < n; i++) list[i] = views_at(i);
    if (board()->plus) focus = n ? (focus >= 0 && focus < n ? focus : 0) : -1;
    const char *warn = !link_online()                     ? "Sem conexão: as telas abrem assim mesmo"
                       : !link_server_has("views")         ? "Este servidor ainda não manda telas · atualize o agentes.chat"
                                                           : "";
    if (focus >= 0) page = focus / ui_view_rows();  // o realce dos botões leva a página junto
    pages = ui_draw_mural(fb, list, n, page, focus, warn, hint);
    if (page >= pages) page = 0;
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 5000)) {
      if (screen_idle()) return false;
      continue;
    }
    if (app_back(&e, g)) return false;
    bool pressed = g == TOUCH_NONE && e.pressed;
    int open = -1;
    if (g == TOUCH_TAP) {
      int x, y;
      touch_where(&x, &y);
      open = ui_view_hit(x, y);
    } else if (pressed && e.button == BTN_BOOT) {
      open = focus;
    } else if (pressed && e.button == BTN_PLUS && n) {
      focus = (focus + 1) % n;
    } else if ((g == TOUCH_UP || g == TOUCH_LEFT) && pages > 1) {
      page = page + 1 < pages ? page + 1 : 0;  // o dedo sobe a lista: as de baixo aparecem
      motion_next(MOTION_FROM_RIGHT);
    }
    if (open >= 0 && open < n) {
      motion_next(MOTION_FROM_RIGHT);
      if (view_screen(list[open]->id, false)) {  // chegou uma resposta (ou a procura): o menu fecha e ela abre
        app_overlay_closed();
        return true;
      }
      motion_next(MOTION_FROM_LEFT);
    }
  }
}
