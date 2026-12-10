// O sistema por baixo do núcleo: tempo, registro, tarefas, travas, filas e memória. O núcleo não conhece o
// FreeRTOS nem o ESP-IDF: cada porta (ports/esp32, ports/sim) implementa estas funções.
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Uma variável estática grande que só a CPU lê e escreve (sem DMA, sem interrupção) mora na PSRAM: a RAM interna
// fica para o que só funciona nela (rádio, DMA, pilhas). Só para variáveis sem valor inicial (zeradas na partida).
#if defined(ESP_PLATFORM)
#include "esp_attr.h"
#define BIG_STATIC EXT_RAM_BSS_ATTR
#else
#define BIG_STATIC
#endif

// Tempo desde a partida.
int64_t os_us(void);
void os_delay_ms(int ms);

// Registro (o monitor serial no aparelho, a saída padrão no simulador). `level`: 'E', 'W' ou 'I'.
void os_log(char level, const char *tag, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#define LOGE(tag, ...) os_log('E', tag, __VA_ARGS__)
#define LOGW(tag, ...) os_log('W', tag, __VA_ARGS__)
#define LOGI(tag, ...) os_log('I', tag, __VA_ARGS__)

// Esperar para sempre.
#define OS_FOREVER (-1)

// Uma trava (mutex) ou um sinal (semáforo binário, nasce vazio).
typedef struct os_lock *os_lock_t;
os_lock_t os_mutex_new(void);
os_lock_t os_signal_new(void);
bool os_take(os_lock_t l, int ms);
void os_give(os_lock_t l);
void os_lock_free(os_lock_t l);

// Uma fila de itens do mesmo tamanho.
typedef struct os_queue *os_queue_t;
os_queue_t os_queue_new(int length, size_t item);
bool os_queue_send(os_queue_t q, const void *item, int ms);
bool os_queue_recv(os_queue_t q, void *item, int ms);

// Uma tarefa. `OS_TASK_BIG_STACK`: a pilha vai para a memória grande (PSRAM), para quem usa muita pilha (o Opus).
// `OS_TASK_CORE1`: no segundo núcleo, onde houver. A tarefa termina com os_task_exit().
#define OS_TASK_BIG_STACK 1
#define OS_TASK_CORE1 2
bool os_task_start(void (*fn)(void *), const char *name, int stack, int priority, void *arg, int flags);
void os_task_exit(void);

// Memória grande (PSRAM no aparelho): quadros, áudio, textos longos.
void *os_big_alloc(size_t size);
void *os_big_calloc(size_t n, size_t size);
void os_big_free(void *p);
// Quanto sobra (KB, para o registro): a memória interna e a grande.
size_t os_free_internal_kb(void);
// O menor valor de RAM interna livre desde a partida e o maior bloco contínuo livre agora, em KB: a folga de verdade.
size_t os_min_internal_kb(void);
size_t os_largest_internal_kb(void);
// O menor espaço livre que a pilha de uma tarefa já teve, em bytes (NULL: a tarefa que chama); -1 se ela não existe
// agora. Para dimensionar cada pilha pelo uso de verdade.
int os_stack_left(const char *task);
// A folga da pilha de todas as tarefas de uma vez, "nome=bytes nome=bytes ..." (as ociosas ficam de fora), para o
// registro. Vazio onde a porta não mede.
void os_stack_report(char *out, size_t size);
size_t os_free_big_kb(void);

// Quanto da CPU foi usado desde a última pergunta (0..100), ou -1 se a porta não mede.
int os_cpu_percent(void);

// Reinicia o aparelho (no simulador, reinicia o núcleo).
void os_restart(void);
