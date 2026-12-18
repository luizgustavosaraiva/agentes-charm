// Os aparelhos da placa simulada: tela, toque, botões, bateria, Wi-Fi, portal, energia e atualização.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agsim.h"
#include "board_info.h"
#include "buttons.h"
#include "display.h"
#include "os.h"
#include "ota.h"
#include "portal.h"
#include "imu.h"
#include "power.h"
#include "server.h"
#include "sim.h"
#include "simstate.h"
#include "sys.h"
#include "touch_panel.h"
#include "wifi.h"

simstate_t sim = {.wifi_up = false, .mv = 4000, .percent = 80, .usb = true};

// ---- tela ----------------------------------------------------------------

// O quadro do painel, do tamanho do perfil (agsim_display); 240×240 se o hospedeiro não disser.
static uint16_t *frame;
static int frame_w = 240, frame_h = 240;
static volatile uint32_t generation;

void agsim_display(int w, int h, int round, int oled, int width_um) {
  frame_w = w, frame_h = h;
  sim_display(w, h, round != 0, oled != 0, width_um);
}

static size_t frame_bytes(void) { return (size_t)frame_w * frame_h * sizeof(uint16_t); }
static volatile int backlight = 100;
static volatile bool asleep;

void display_init(void) {
  if (!frame) frame = calloc(1, frame_bytes());
}
void display_backlight(uint8_t percent) { backlight = percent; }
void display_flush(const uint16_t *fb) {
  memcpy(frame, fb, frame_bytes());
  sim_targets_shown();
  generation++;
}
void display_flush_rect(const uint16_t *fb, int x0, int y0, int x1, int y1) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > frame_w) x1 = frame_w;
  if (y1 > frame_h) y1 = frame_h;
  for (int y = y0; x1 > x0 && y < y1; y++)
    memcpy(frame + y * frame_w + x0, fb + y * frame_w + x0, (size_t)(x1 - x0) * 2);
  sim_targets_shown();
  generation++;
}
void display_blit(const uint16_t *fb, int src_x, int src_y, int dst_x, int dst_y, int w, int h) {
  // O corte vale para a origem e o destino ao mesmo tempo, como na placa.
  int cut_x = -(src_x < dst_x ? src_x : dst_x), cut_y = -(src_y < dst_y ? src_y : dst_y);
  if (cut_x < 0) cut_x = 0;
  if (cut_y < 0) cut_y = 0;
  src_x += cut_x, dst_x += cut_x, w -= cut_x;
  src_y += cut_y, dst_y += cut_y, h -= cut_y;
  int right = src_x > dst_x ? src_x : dst_x, bottom = src_y > dst_y ? src_y : dst_y;
  if (right + w > frame_w) w = frame_w - right;
  if (bottom + h > frame_h) h = frame_h - bottom;
  for (int r = 0; w > 0 && r < h; r++)
    memcpy(frame + (dst_y + r) * frame_w + dst_x, fb + (src_y + r) * frame_w + src_x, (size_t)w * 2);
  sim_targets_shown();
  generation++;
}
void display_sleep(bool sleep) {
  asleep = sleep;
  generation++;
}
uint32_t display_generation(void) { return generation; }
bool display_snapshot(uint16_t *out, bool *sleeping) {
  if (!frame) return false;
  memcpy(out, frame, frame_bytes());
  *sleeping = asleep;
  return true;
}

uint32_t agsim_frame(uint8_t *out) {
  if (frame) memcpy(out, frame, frame_bytes());
  else memset(out, 0, frame_bytes());
  return generation;
}
int agsim_screen_w(void) { return frame_w; }
int agsim_screen_h(void) { return frame_h; }
int agsim_backlight(void) { return asleep ? 0 : backlight; }

// ---- toque ---------------------------------------------------------------

bool touch_panel_init(void) { return board()->touch; }
int touch_panel_read(int *x, int *y) {
  if (!sim.touch_down) return 0;
  *x = sim.touch_x, *y = sim.touch_y;
  return 1;
}
void agsim_touch(int down, int x, int y) { sim.touch_x = x, sim.touch_y = y, sim.touch_down = down; }

// ---- botões --------------------------------------------------------------

static os_queue_t presses;
void buttons_init(void) {
  if (!presses) presses = os_queue_new(16, sizeof(button_event_t));
}
bool buttons_wait(button_event_t *out, int ms) { return presses && os_queue_recv(presses, out, ms); }
const char *button_name(button_t b) {
  static const char *names[] = {"BOOT", "PLUS", "PWR"};
  return b < BTN_COUNT ? names[b] : "?";
}
void buttons_slow(bool on) { (void)on; }
void agsim_button(int button, int pressed) {
  if (!presses || button < 0 || button >= BTN_COUNT) return;
  if (button == BTN_PLUS && !board()->plus) return;  // a placa não tem
  if (button == BTN_PWR && !board()->pwr) return;
  button_event_t e = {.button = (button_t)button, .pressed = pressed != 0};
  os_queue_send(presses, &e, 0);
}

// ---- bateria ---------------------------------------------------------------

void power_init(void) {}
void power_update(void) {}
power_t power_get(void) {
  return (power_t){.battery = true, .mv = (uint16_t)sim.mv, .percent = (uint8_t)sim.percent, .charging = sim.charging,
                   .usb = sim.usb};
}
void agsim_power(int mv, int percent, int charging, int usb) {
  sim.mv = mv, sim.percent = percent, sim.charging = charging, sim.usb = usb;
}

// ---- acelerômetro -----------------------------------------------------------

static bool imu_present;
static volatile int accel_mg[3] = {0, 0, 1000};  // na mesa, tela para cima
static bool imu_on;
bool imu_init(void) { return imu_present; }
void imu_power(bool on) { imu_on = on; }
bool imu_read(float a[3]) {
  if (!imu_present || !imu_on) return false;
  for (int i = 0; i < 3; i++) a[i] = accel_mg[i] / 1000.0f;
  return true;
}
void agsim_imu_present(int present) { imu_present = present != 0; }
void agsim_accel(int x_mg, int y_mg, int z_mg) { accel_mg[0] = x_mg, accel_mg[1] = y_mg, accel_mg[2] = z_mg; }

// ---- Wi-Fi: a rede "Simulador" salva de fábrica; o hospedeiro liga e desliga, e pode levar o Charm a outra rede ---
// (agsim_wifi_ssid: a casa, o trabalho), que fica salva como numa placa.

static int drops;
static volatile bool wifi_off_by_host;
static char saved[WIFI_MAX_NETWORKS][33] = {"Simulador"};
static int saved_count = 1;
static char current[33] = "Simulador";
// Como na placa: o rádio entra na rede um instante depois do boot (é essa mudança que o núcleo acompanha).
static void join_task(void *arg) {
  (void)arg;
  os_delay_ms(900);
  if (!wifi_off_by_host) sim.wifi_up = true;
  os_task_exit();
}
void wifi_init(void) { os_task_start(join_task, "wifi", 4096, 3, NULL, 0); }
wifi_status_t wifi_status(void) {
  wifi_status_t s = {.state = sim.wifi_up ? WIFI_CONNECTED : WIFI_SEARCHING, .rssi = sim.wifi_up ? -50 : 0};
  strcpy(s.ssid, current);
  strcpy(s.ip, sim.wifi_up ? "127.0.0.1" : "");
  if (!sim.wifi_up) strcpy(s.why, "Wi-Fi desligado no simulador");
  return s;
}
int wifi_networks(wifi_network_t out[WIFI_MAX_NETWORKS]) {
  memset(out, 0, WIFI_MAX_NETWORKS * sizeof(wifi_network_t));
  for (int i = 0; i < saved_count; i++) strcpy(out[i].ssid, saved[i]);
  return saved_count;
}
static int saved_index(const char *ssid) {
  for (int i = 0; i < saved_count; i++)
    if (strcmp(saved[i], ssid) == 0) return i;
  return -1;
}
bool wifi_save_network(const char *ssid, const char *pass) {
  (void)pass;
  if (saved_index(ssid) >= 0) return true;
  if (saved_count == WIFI_MAX_NETWORKS) return false;
  snprintf(saved[saved_count++], sizeof saved[0], "%s", ssid);
  return true;
}
void wifi_forget_network(const char *ssid) {
  int i = saved_index(ssid);
  if (i < 0) return;
  memmove(saved[i], saved[i + 1], (size_t)(saved_count - i - 1) * sizeof saved[0]);
  saved_count--;
}
void wifi_reconnect(void) {}
void wifi_setup_start(void) {}
void wifi_setup_stop(void) {}
const char *wifi_setup_ssid(void) { return "Charm-SIM"; }
void wifi_setup_next_url(const char *url) { (void)url; }
const char *wifi_setup_pass(void) { return "simulador"; }
int wifi_scan(wifi_seen_t *out, int max) {
  if (max < 1) return 0;
  memset(out, 0, sizeof *out);
  strcpy(out->ssid, "Simulador");
  out->rssi = -50;
  return 1;
}
void wifi_set_sleep(wifi_sleep_t mode) { (void)mode; }
int wifi_rssi(void) { return sim.wifi_up ? -50 : 0; }
void wifi_connect_to(const char *ssid) { (void)ssid; }
int wifi_drops(void) { return drops; }
int wifi_last_reason(void) { return 0; }
void agsim_wifi_ssid(const char *ssid) {
  if (!ssid || !ssid[0]) return;
  wifi_save_network(ssid, "");
  snprintf(current, sizeof current, "%s", ssid);
}
void agsim_wifi(int up) {
  if (sim.wifi_up && !up) drops++;
  wifi_off_by_host = !up;
  sim.wifi_up = up != 0;
}

// ---- portal de configuração: no simulador, o Wi-Fi já está pronto ----------------------------------------

void portal_start(void) {}
void portal_stop(void) {}
bool portal_done(void) { return true; }

// ---- energia ---------------------------------------------------------------

void sys_power_latch(bool on) { (void)on; }
bool sys_pm_init(void) { return false; }
void sys_fast(bool on) { (void)on; }
void sys_doze(bool on) { (void)on; }
void sys_power_off(void) {
  sim_out(OUT_EVENT, 0, 0, "power_off", 9);
  for (;;) os_delay_ms(1000);
}
void sys_clock_sync(void) {}

// ---- atualização: a imagem vai para <estado>/update.bin ------------------------------------------------

struct ota_job {
  FILE *f;
  size_t size, got;
};

ota_t ota_begin(size_t size) {
  if (size > 4 * 1024 * 1024) return NULL;  // as partições ota_0/ota_1 têm 4 MB
  char p[512];
  snprintf(p, sizeof p, "%s/update.bin.part", sim_state_dir());
  ota_t o = calloc(1, sizeof *o);
  o->f = fopen(p, "wb");
  if (!o->f) {
    free(o);
    return NULL;
  }
  o->size = size;
  return o;
}
bool ota_write(ota_t o, const void *data, size_t len) {
  o->got += len;
  return fwrite(data, 1, len, o->f) == len;
}
bool ota_finish(ota_t o) {
  bool ok = fclose(o->f) == 0 && o->got == o->size;
  char a[512], b[512];
  snprintf(a, sizeof a, "%s/update.bin.part", sim_state_dir());
  snprintf(b, sizeof b, "%s/update.bin", sim_state_dir());
  ok = ok && rename(a, b) == 0;
  char note[64];
  snprintf(note, sizeof note, "ota %zu", o->got);
  if (ok) sim_out(OUT_EVENT, 0, 0, note, strlen(note));
  free(o);
  return ok;
}
void ota_abort(ota_t o) {
  if (!o) return;
  fclose(o->f);
  free(o);
}
const char *ota_running_version(void) { return CHARM_FIRMWARE; }
bool ota_pending_verify(void) { return false; }
void ota_mark_good(void) {}
void ota_mark_bad_and_reboot(void) { os_restart(); }
bool ota_failed_version(char *out, size_t size) { return (void)out, (void)size, false; }
