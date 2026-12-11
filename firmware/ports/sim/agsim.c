#include "agsim.h"

#include <pthread.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "board_info.h"
#include "os.h"
#include "sim.h"
#include "simstate.h"

// ---- fila de saída --------------------------------------------------------

typedef struct out {
  struct out *next;
  int kind, id, op;
  size_t len;
  uint8_t data[];
} out_t;

static pthread_mutex_t out_lock = PTHREAD_MUTEX_INITIALIZER;
static out_t *out_head, *out_tail;
static size_t out_bytes;

void sim_out(int kind, int id, int op, const void *data, size_t len) {
  out_t *o = malloc(sizeof *o + len);
  if (!o) return;
  o->next = NULL, o->kind = kind, o->id = id, o->op = op, o->len = len;
  if (len) memcpy(o->data, data, len);
  pthread_mutex_lock(&out_lock);
  // Um hospedeiro que não lê não pode encher a memória: os registros e o som mais antigos caem.
  while (out_bytes > 64 * 1024 * 1024 && out_head) {
    out_t *old = out_head;
    out_head = old->next;
    out_bytes -= old->len;
    free(old);
  }
  if (!out_head) out_tail = NULL;
  if (out_tail) out_tail->next = o;
  else out_head = o;
  out_tail = o;
  out_bytes += len;
  pthread_mutex_unlock(&out_lock);
}

int agsim_next(uint8_t *buf, int cap, int32_t *kind, int32_t *id, int32_t *op) {
  pthread_mutex_lock(&out_lock);
  out_t *o = out_head;
  if (o) {
    out_head = o->next;
    if (!out_head) out_tail = NULL;
    out_bytes -= o->len;
  }
  pthread_mutex_unlock(&out_lock);
  if (!o) return 0;
  size_t n = o->len < (size_t)cap ? o->len : (size_t)cap;
  memcpy(buf, o->data, n);
  *kind = o->kind, *id = o->id, *op = o->op;
  free(o);
  return (int)n > 0 ? (int)n : -1;  // -1: um registro vazio (só o tipo)
}

// ---- o aparelho ------------------------------------------------------------

static char state_dir[400] = "/tmp/agsim";
static char board_name[48] = "sim", board_title[80] = "Simulador";
static board_info_t info = {.name = board_name, .title = board_title, .touch = true,
                            .display = {.w = 240, .h = 240, .width_um = 27720}};
const char board_tag[] = "AGBOARD=sim";

const char *sim_state_dir(void) { return state_dir; }
const board_info_t *board(void) { return &info; }

void sim_display(int w, int h, bool round, bool oled, int width_um) {
  info.display = (board_display_t){.w = (uint16_t)w, .h = (uint16_t)h, .round = round, .oled = oled,
                                   .width_um = (uint32_t)width_um};
}

void agsim_setup(const char *dir, const char *name, const char *title, int touch, int plus, int pwr) {
  strncpy(state_dir, dir, sizeof state_dir - 1);
  strncpy(board_name, name, sizeof board_name - 1);
  strncpy(board_title, title, sizeof board_title - 1);
  info.touch = touch, info.plus = plus, info.pwr = pwr;
}

static void core_task(void *arg) {
  (void)arg;
  app_run();
}

void agsim_start(void) { os_task_start(core_task, "nucleo", 65536, 5, NULL, 0); }

int agsim_connect(const char *server) { return app_connect(server) ? 1 : 0; }

int agsim_connect_result(char *out, int cap) {
  app_connect_outcome_t o;
  if (!app_connect_result(&o)) return 0;
  snprintf(out, (size_t)cap, "%s\t%s", o.state, o.code);
  return 1;
}
