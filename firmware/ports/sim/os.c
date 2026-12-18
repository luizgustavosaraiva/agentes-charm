// os.h no simulador: pthreads e o relógio do sistema.
#include "os.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "sim.h"

static int64_t start_us;
static volatile int64_t advanced_us;  // o tempo que o hospedeiro fez passar (agsim_advance)

int64_t os_us(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  int64_t us = (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
  if (!start_us) start_us = us;
  return us - start_us + advanced_us;
}

void agsim_advance(int seconds) { advanced_us += (int64_t)seconds * 1000000; }

void os_delay_ms(int ms) {
  struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000};
  while (nanosleep(&t, &t) == -1 && errno == EINTR) {
  }
}

void os_log(char level, const char *tag, const char *fmt, ...) {
  char line[512];
  int n = snprintf(line, sizeof line, "%c (%lld) %s: ", level, (long long)(os_us() / 1000), tag);
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line + n, sizeof line - (size_t)n, fmt, ap);
  va_end(ap);
  sim_out(OUT_LOG, 0, 0, line, strlen(line));
}

// Travas e sinais: um contador de 0 a 1 sob um mutex e uma condição (sem dono, como um semáforo binário).
struct os_lock {
  pthread_mutex_t m;
  pthread_cond_t c;
  int count;
};

static struct timespec deadline(int ms) {
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  t.tv_sec += ms / 1000;
  t.tv_nsec += (long)(ms % 1000) * 1000000;
  if (t.tv_nsec >= 1000000000) t.tv_sec++, t.tv_nsec -= 1000000000;
  return t;
}

static os_lock_t lock_new(int count) {
  os_lock_t l = calloc(1, sizeof *l);
  pthread_mutex_init(&l->m, NULL);
  pthread_cond_init(&l->c, NULL);
  l->count = count;
  return l;
}

os_lock_t os_mutex_new(void) { return lock_new(1); }
os_lock_t os_signal_new(void) { return lock_new(0); }

bool os_take(os_lock_t l, int ms) {
  struct timespec until = deadline(ms < 0 ? 0 : ms);
  pthread_mutex_lock(&l->m);
  while (l->count == 0) {
    if (ms < 0) pthread_cond_wait(&l->c, &l->m);
    else if (pthread_cond_timedwait(&l->c, &l->m, &until) == ETIMEDOUT) break;
  }
  bool got = l->count > 0;
  if (got) l->count--;
  pthread_mutex_unlock(&l->m);
  return got;
}

void os_give(os_lock_t l) {
  pthread_mutex_lock(&l->m);
  l->count = 1;
  pthread_cond_signal(&l->c);
  pthread_mutex_unlock(&l->m);
}

void os_lock_free(os_lock_t l) {
  if (!l) return;
  pthread_mutex_destroy(&l->m);
  pthread_cond_destroy(&l->c);
  free(l);
}

struct os_queue {
  pthread_mutex_t m;
  pthread_cond_t c;
  uint8_t *items;
  size_t item;
  int length, head, count;
};

os_queue_t os_queue_new(int length, size_t item) {
  os_queue_t q = calloc(1, sizeof *q);
  pthread_mutex_init(&q->m, NULL);
  pthread_cond_init(&q->c, NULL);
  q->items = calloc((size_t)length, item);
  q->item = item;
  q->length = length;
  return q;
}

bool os_queue_send(os_queue_t q, const void *item, int ms) {
  struct timespec until = deadline(ms < 0 ? 0 : ms);
  pthread_mutex_lock(&q->m);
  while (q->count == q->length) {
    if (ms < 0) pthread_cond_wait(&q->c, &q->m);
    else if (pthread_cond_timedwait(&q->c, &q->m, &until) == ETIMEDOUT) break;
  }
  bool ok = q->count < q->length;
  if (ok) {
    memcpy(q->items + ((size_t)((q->head + q->count) % q->length)) * q->item, item, q->item);
    q->count++;
    pthread_cond_broadcast(&q->c);
  }
  pthread_mutex_unlock(&q->m);
  return ok;
}

bool os_queue_recv(os_queue_t q, void *item, int ms) {
  struct timespec until = deadline(ms < 0 ? 0 : ms);
  pthread_mutex_lock(&q->m);
  while (q->count == 0) {
    if (ms < 0) pthread_cond_wait(&q->c, &q->m);
    else if (pthread_cond_timedwait(&q->c, &q->m, &until) == ETIMEDOUT) break;
  }
  bool ok = q->count > 0;
  if (ok) {
    memcpy(item, q->items + (size_t)q->head * q->item, q->item);
    q->head = (q->head + 1) % q->length;
    q->count--;
    pthread_cond_broadcast(&q->c);
  }
  pthread_mutex_unlock(&q->m);
  return ok;
}

typedef struct {
  void (*fn)(void *);
  void *arg;
  char name[16];
} task_t;

static void *trampoline(void *p) {
  task_t t = *(task_t *)p;
  free(p);
  pthread_setname_np(pthread_self(), t.name);
  t.fn(t.arg);
  return NULL;
}

bool os_task_start(void (*fn)(void *), const char *name, int stack, int priority, void *arg, int flags) {
  (void)priority, (void)flags;
  task_t *t = malloc(sizeof *t);
  t->fn = fn, t->arg = arg;
  snprintf(t->name, sizeof t->name, "%s", name);
  pthread_attr_t a;
  pthread_attr_init(&a);
  pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
  // Pilha folgada: no computador sobra memória, e o Opus usa bastante (alloca).
  pthread_attr_setstacksize(&a, (size_t)(stack < 65536 ? 262144 : stack * 4));
  pthread_t th;
  bool ok = pthread_create(&th, &a, trampoline, t) == 0;
  pthread_attr_destroy(&a);
  if (!ok) free(t);
  return ok;
}

void os_task_exit(void) { pthread_exit(NULL); }

void *os_big_alloc(size_t size) { return malloc(size); }
void *os_big_calloc(size_t n, size_t size) { return calloc(n, size); }
void os_big_free(void *p) { free(p); }
size_t os_free_internal_kb(void) { return 300; }
size_t os_free_big_kb(void) { return 8000; }
size_t os_min_internal_kb(void) { return 280; }
size_t os_largest_internal_kb(void) { return 200; }
int os_stack_left(const char *task) {
  (void)task;
  return -1;
}
void os_stack_report(char *out, size_t size) {
  if (size) out[0] = '\0';
}
int os_cpu_percent(void) { return -1; }

void os_restart(void) {
  sim_out(OUT_EVENT, 0, 0, "restart", 7);
  for (;;) os_delay_ms(1000);  // o hospedeiro recomeça o processo
}
