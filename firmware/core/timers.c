#include "timers.h"

#include <stdio.h>
#include <string.h>

#include "os.h"

// Na PSRAM: a RAM interna é pouca, e isto só é lido algumas vezes por segundo.
BIG_STATIC stopwatch_t stopwatch;
BIG_STATIC countdown_t countdown;  // o tempo escolhido vem dos Ajustes ao abrir o app

int64_t stopwatch_total(int64_t now) { return stopwatch.banked + (stopwatch.running ? now - stopwatch.since : 0); }

void stopwatch_toggle(int64_t now) {
  if (stopwatch.running) stopwatch.banked += now - stopwatch.since;
  else stopwatch.since = now;
  stopwatch.running = !stopwatch.running;
}

void stopwatch_lap(int64_t now) {
  memmove(&stopwatch.lap_at[1], &stopwatch.lap_at[0], sizeof stopwatch.lap_at - sizeof stopwatch.lap_at[0]);
  stopwatch.lap_at[0] = stopwatch_total(now);
  stopwatch.laps++;
}

void stopwatch_reset(void) { stopwatch = (stopwatch_t){0}; }

void countdown_start(int64_t now) {
  countdown.due = now + countdown.set_s * 1000LL;
  countdown.left = 0;
}

void countdown_toggle(int64_t now) {
  if (countdown.due) {
    countdown.left = countdown.due - now;
    countdown.due = 0;
  } else if (countdown.left > 0) {
    countdown.due = now + countdown.left;
    countdown.left = 0;
  } else {
    countdown_start(now);
  }
}

void countdown_stop(void) { countdown.due = countdown.left = 0; }

bool countdown_running(void) { return countdown.due != 0; }
bool countdown_paused(void) { return !countdown.due && countdown.left > 0; }

int64_t countdown_left(int64_t now) {
  if (countdown.due) return countdown.due > now ? countdown.due - now : 0;
  return countdown.left > 0 ? countdown.left : countdown.set_s * 1000LL;
}

bool countdown_fired(int64_t now) {
  if (!countdown.due || now < countdown.due) return false;
  countdown.due = 0;
  return true;
}

BIG_STATIC named_timer_t named_timers[NAMED_TIMERS];

int named_timer_find(const char *owner, const char *key) {
  for (int i = 0; i < NAMED_TIMERS; i++)
    if (named_timers[i].owner[0] && strcmp(named_timers[i].owner, owner) == 0 && strcmp(named_timers[i].key, key) == 0)
      return i;
  return -1;
}

int named_timer_start(const char *owner, const char *key, const char *label, int seconds, int64_t now) {
  int at = named_timer_find(owner, key);
  for (int i = 0; at < 0 && i < NAMED_TIMERS; i++)
    if (!named_timers[i].owner[0]) at = i;
  // Cheio: sai o que acabaria primeiro, de preferência de outra tela (um parado conta como já acabado).
  for (int pass = 0; at < 0 && pass < 2; pass++) {
    int64_t soonest = 0;
    for (int i = 0; i < NAMED_TIMERS; i++) {
      const named_timer_t *t = &named_timers[i];
      if (pass == 0 && strcmp(t->owner, owner) == 0) continue;
      int64_t ends = t->due ? t->due : 0;
      if (at < 0 || ends < soonest) at = i, soonest = ends;
    }
  }
  named_timer_t *t = &named_timers[at];
  *t = (named_timer_t){.set_s = seconds, .due = now + seconds * 1000LL};
  strlcpy(t->owner, owner, sizeof t->owner);
  strlcpy(t->key, key, sizeof t->key);
  strlcpy(t->label, label, sizeof t->label);
  return at;
}

void named_timer_toggle(int i, int64_t now) {
  named_timer_t *t = &named_timers[i];
  if (t->due) {
    t->left = t->due > now ? t->due - now : 0;
    t->due = 0;
  } else if (t->left > 0) {
    t->due = now + t->left;
    t->left = 0;
  } else {
    t->due = now + t->set_s * 1000LL;
    t->ended = false;
  }
}

int64_t named_timer_left(int i, int64_t now) {
  const named_timer_t *t = &named_timers[i];
  if (t->due) return t->due > now ? t->due - now : 0;
  if (t->left > 0) return t->left;
  return t->ended ? 0 : t->set_s * 1000LL;
}

bool named_timer_running(int i) { return named_timers[i].due != 0; }

int named_timers_running(void) {
  int n = 0;
  for (int i = 0; i < NAMED_TIMERS; i++) n += named_timers[i].owner[0] && named_timers[i].due;
  return n;
}

int named_timer_fired(int64_t now) {
  for (int i = 0; i < NAMED_TIMERS; i++) {
    named_timer_t *t = &named_timers[i];
    if (!t->owner[0] || !t->due || now < t->due) continue;
    t->due = t->left = 0;
    t->ended = true;
    return i;
  }
  return -1;
}

void named_timers_drop(const char *owner) {
  for (int i = 0; i < NAMED_TIMERS; i++)
    if (strcmp(named_timers[i].owner, owner) == 0) named_timers[i] = (named_timer_t){0};
}

bool alarm_due(bool on, int hour, int minute, const struct tm *tm) {
  static int last = -1;  // o minuto do dia em que já tocou, para não tocar de novo no mesmo minuto
  int at = tm->tm_yday * 1440 + tm->tm_hour * 60 + tm->tm_min;
  if (!on || tm->tm_hour != hour || tm->tm_min != minute || at == last) return false;
  last = at;
  return true;
}

int alarm_minutes_until(int hour, int minute, const struct tm *tm) {
  int now = tm->tm_hour * 60 + tm->tm_min, then = hour * 60 + minute;
  return then > now ? then - now : then + 1440 - now;
}

void format_duration(int64_t ms, bool tenths, char *out, int size) {
  if (ms < 0) ms = 0;
  int64_t s = ms / 1000;
  int h = (int)(s / 3600), m = (int)(s / 60 % 60), sec = (int)(s % 60);
  if (h) snprintf(out, size, "%d:%02d:%02d", h, m, sec);
  else if (tenths) snprintf(out, size, "%02d:%02d,%d", m, sec, (int)(ms / 100 % 10));
  else snprintf(out, size, "%02d:%02d", m, sec);
}
