#include "touch.h"

#include <stdlib.h>

#include "os.h"
#include "touch_panel.h"

#define SWIPE_MIN 40     // pixels
#define STILL_PX 14      // até aqui o dedo ainda está parado (segurar)
#define DOUBLE_MS 350    // entre dois toques
#define TAP_MAX_MS 400   // mais que isso parado não é toque

static bool ready, down, held;
static int x0, y0, x1, y1;
static int64_t t0, last_tap;
static int last_tap_x, last_tap_y;
static int hold_ms = 700;

static int64_t now_ms(void) { return os_us() / 1000; }
void touch_where(int *x, int *y) { *x = x0, *y = y0; }
void touch_set_hold_ms(int ms) { hold_ms = ms; }

bool touch_init(void) { return ready = touch_panel_init(); }

touch_gesture_t touch_poll(void) {
  if (!ready) return TOUCH_NONE;
  int x = 0, y = 0;
  int on = touch_panel_read(&x, &y);
  if (on < 0) return TOUCH_NONE;
  int64_t t = now_ms();
  if (on) {
    if (!down) x0 = x, y0 = y, t0 = t, held = false;
    down = true;
    x1 = x, y1 = y;
    if (!held && abs(x1 - x0) < STILL_PX && abs(y1 - y0) < STILL_PX && t - t0 >= hold_ms) {
      held = true;
      return TOUCH_HOLD;
    }
    return TOUCH_NONE;
  }
  if (!down) return TOUCH_NONE;
  down = false;
  if (held) return TOUCH_NONE;  // já contou como segurar
  int dx = x1 - x0, dy = y1 - y0;
  if (abs(dx) >= SWIPE_MIN && abs(dx) > abs(dy)) return dx < 0 ? TOUCH_LEFT : TOUCH_RIGHT;
  if (abs(dy) >= SWIPE_MIN) return dy < 0 ? TOUCH_UP : TOUCH_DOWN;
  if (t - t0 > TAP_MAX_MS) return TOUCH_NONE;
  bool twice = t - last_tap < DOUBLE_MS && abs(x0 - last_tap_x) < 40 && abs(y0 - last_tap_y) < 40;
  last_tap = twice ? 0 : t, last_tap_x = x0, last_tap_y = y0;
  return twice ? TOUCH_DOUBLE : TOUCH_TAP;
}

bool touch_down_now(void) {
  if (!ready) return false;
  int x, y;
  int on = touch_panel_read(&x, &y);
  if (on < 0) return down;
  if (!on) down = false, held = true;  // o soltar já foi consumido aqui: não vira um toque depois
  return on == 1;
}

bool touch_position_now(int *x, int *y) {
  if (!ready) return false;
  int on = touch_panel_read(x, y);
  if (on < 0) return down;
  if (!on) {
    down = false, held = true;
    return false;
  }
  return true;
}
