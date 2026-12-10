// os.h no ESP32: FreeRTOS, esp_timer, esp_log e heap_caps (PSRAM).
#include "os.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

int64_t os_us(void) { return esp_timer_get_time(); }

void os_delay_ms(int ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

void os_log(char level, const char *tag, const char *fmt, ...) {
  char line[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);
  if (level == 'E') ESP_LOGE(tag, "%s", line);
  else if (level == 'W') ESP_LOGW(tag, "%s", line);
  else ESP_LOGI(tag, "%s", line);
}

static TickType_t ticks(int ms) { return ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(ms); }

os_lock_t os_mutex_new(void) { return (os_lock_t)xSemaphoreCreateMutex(); }
os_lock_t os_signal_new(void) { return (os_lock_t)xSemaphoreCreateBinary(); }
bool os_take(os_lock_t l, int ms) { return xSemaphoreTake((SemaphoreHandle_t)l, ticks(ms)) == pdTRUE; }
void os_give(os_lock_t l) { xSemaphoreGive((SemaphoreHandle_t)l); }
void os_lock_free(os_lock_t l) {
  if (l) vSemaphoreDelete((SemaphoreHandle_t)l);
}

os_queue_t os_queue_new(int length, size_t item) { return (os_queue_t)xQueueCreate(length, item); }
bool os_queue_send(os_queue_t q, const void *item, int ms) {
  return xQueueSend((QueueHandle_t)q, item, ticks(ms)) == pdTRUE;
}
bool os_queue_recv(os_queue_t q, void *item, int ms) {
  return xQueueReceive((QueueHandle_t)q, item, ticks(ms)) == pdTRUE;
}

// As tarefas com pilha na PSRAM terminam com vTaskDeleteWithCaps: guardamos qual é qual.
static TaskHandle_t big_tasks[4];

bool os_task_start(void (*fn)(void *), const char *name, int stack, int priority, void *arg, int flags) {
  BaseType_t core = (flags & OS_TASK_CORE1) ? 1 : tskNO_AFFINITY;
  if (flags & OS_TASK_BIG_STACK) {
    TaskHandle_t h = NULL;
    if (xTaskCreatePinnedToCoreWithCaps(fn, name, stack, arg, priority, &h, core,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
      return false;
    for (int i = 0; i < 4; i++)
      if (!big_tasks[i]) {
        big_tasks[i] = h;
        break;
      }
    return true;
  }
  return xTaskCreatePinnedToCore(fn, name, stack, arg, priority, NULL, core) == pdPASS;
}

void os_task_exit(void) {
  TaskHandle_t me = xTaskGetCurrentTaskHandle();
  for (int i = 0; i < 4; i++)
    if (big_tasks[i] == me) {
      big_tasks[i] = NULL;
      vTaskDeleteWithCaps(NULL);
      return;
    }
  vTaskDelete(NULL);
}

void *os_big_alloc(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void *os_big_calloc(size_t n, size_t size) { return heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void os_big_free(void *p) { heap_caps_free(p); }
size_t os_free_internal_kb(void) { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024; }
size_t os_min_internal_kb(void) { return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024; }
size_t os_largest_internal_kb(void) { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024; }
int os_stack_left(const char *task) {
  TaskHandle_t h = task ? xTaskGetHandle(task) : NULL;
  if (task && !h) return -1;
  return (int)uxTaskGetStackHighWaterMark(h);
}
size_t os_free_big_kb(void) { return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024; }

// O retrato das tarefas para as duas medidas abaixo; só a tarefa principal chama, uma vez por minuto.
#define MAX_TASKS 40
BIG_STATIC static TaskStatus_t tasks[MAX_TASKS];

// A folga da pilha de cada tarefa (o IDF conta a pilha em bytes), sem as ociosas, o quanto couber em `out`.
void os_stack_report(char *out, size_t size) {
  size_t at = 0;
  if (size) out[0] = '\0';
  UBaseType_t n = uxTaskGetSystemState(tasks, MAX_TASKS, NULL);
  for (UBaseType_t i = 0; i < n && size; i++) {
    if (strncmp(tasks[i].pcTaskName, "IDLE", 4) == 0) continue;
    int w = snprintf(out + at, size - at, "%s%s=%u", at ? " " : "", tasks[i].pcTaskName,
                     (unsigned)tasks[i].usStackHighWaterMark);
    if (w < 0 || (size_t)w >= size - at) {
      out[at] = '\0';  // o que não coube fica de fora inteiro
      break;
    }
    at += (size_t)w;
  }
}

// O tempo das tarefas ociosas (uma por núcleo) contra o total, entre duas perguntas.
int os_cpu_percent(void) {
  static uint32_t idle_was, total_was;
  uint32_t total = 0;
  UBaseType_t n = uxTaskGetSystemState(tasks, MAX_TASKS, &total);
  uint32_t idle = 0;
  for (UBaseType_t i = 0; i < n; i++)
    if (strncmp(tasks[i].pcTaskName, "IDLE", 4) == 0) idle += tasks[i].ulRunTimeCounter;
  int cpu = -1;
  if (total_was && total > total_was) {
    uint32_t dt = total - total_was, di = idle - idle_was;
    cpu = 100 - (int)(di * 100ULL / ((uint64_t)portNUM_PROCESSORS * dt));
  }
  idle_was = idle, total_was = total;
  return cpu;
}

void os_restart(void) { esp_restart(); }
