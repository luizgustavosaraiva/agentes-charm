#include "wake.h"

#include <time.h>

#include "kv.h"

static bool off;            // a tela está apagada desde `off_since_ms` (nesta partida)
static int64_t off_since_ms;
static int32_t last_day;    // o dia da última primeira tela (guardado: uma vez por dia, mesmo depois de reiniciar)

void wake_init(void) {
  size_t len = sizeof last_day;
  if (!kv_get_blob("gadget", "wake", &last_day, &len) || len != sizeof last_day) last_day = 0;
  off = false;
}

long wake_day(int64_t wall) {
  time_t t = (time_t)wall;
  struct tm tm;
  localtime_r(&t, &tm);
  // Os dias pelo calendário local, como em reminders.c: sem depender do horário de verão.
  int y = tm.tm_year + 1900, m = tm.tm_mon + 1, d = tm.tm_mday;
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (long)era * 146097 + doe - 719468;
}

bool wake_screen(bool on, int64_t mono_ms, int64_t wall) {
  if (!on) {
    if (!off) off = true, off_since_ms = mono_ms;
    return false;
  }
  bool long_off = off && mono_ms - off_since_ms >= WAKE_OFF_S * 1000LL;
  off = false;
  if (!long_off || !wall) return false;
  time_t t = (time_t)wall;
  struct tm tm;
  localtime_r(&t, &tm);
  long day = wake_day(wall);
  if (tm.tm_hour < WAKE_FROM_HOUR || day == last_day) return false;
  last_day = (int32_t)day;
  kv_set_blob("gadget", "wake", &last_day, sizeof last_day);
  return true;
}
