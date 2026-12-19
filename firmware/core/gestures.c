#include "gestures.h"

#include "imu.h"
#include "os.h"

static const char *TAG = "gestos";

#define GESTURES_STACK 3072
#define OFF_WAIT_MS 250  // dormindo, de quanto em quanto tempo a tarefa olha se voltaram a precisar dela

static bool present;
static volatile gestures_need_t need = GESTURES_OFF;
static os_queue_t events;

static void gestures_task(void *arg) {
  (void)arg;
  gesture_state_t state;
  gesture_reset(&state);
  bool on = false;
  int period = 1000 / GESTURE_HZ;
  for (;;) {
    gestures_need_t now = need;
    if (now == GESTURES_OFF) {
      if (on) {
        imu_power(false);
        on = false;
      }
      os_delay_ms(OFF_WAIT_MS);
      continue;
    }
    if (!on) {
      imu_power(true);
      on = true;
      gesture_reset(&state);  // o que ficou de antes de dormir não vale (o Charm pode ter mudado de lugar)
    }
    float a[3];
    if (imu_read(a)) {
      gesture_t g = gesture_step(&state, a);
      // Com a tela apagada, só o que acende interessa: virar para baixo e para cima ficam para a tela acesa.
      if (g != GESTURE_NONE && (now == GESTURES_ALL || g == GESTURE_PICKUP || g == GESTURE_SHAKE)) {
        LOGI(TAG, "%s (z %.2f g)", gesture_name(g), (double)a[2]);  // a tela para cima dá z perto de +1
        os_queue_send(events, &g, 0);
      }
    }
    os_delay_ms(period);
  }
}

bool gestures_start(void) {
  if (!imu_init()) {
    LOGI(TAG, "sem sensor de movimento: sem gestos");
    return false;
  }
  imu_power(false);
  events = os_queue_new(4, sizeof(gesture_t));
  if (!events || !os_task_start(gestures_task, "gestos", GESTURES_STACK, 2, NULL, 0)) {
    LOGE(TAG, "a tarefa dos gestos não começou");
    return false;
  }
  present = true;
  return true;
}

bool gestures_present(void) {
  return present;
}

void gestures_need(gestures_need_t n) {
  need = present ? n : GESTURES_OFF;
}

bool gestures_poll(gesture_t *out) {
  return present && os_queue_recv(events, out, 0);
}
