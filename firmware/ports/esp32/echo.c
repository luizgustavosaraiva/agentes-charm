// echo.h na placa: o AEC do esp-sr sozinho (aec_create_from_config), sem o AFE inteiro. O AFE traria a separação de
// fontes, o VAD de rede neural e os modelos (de 49 a 60 KB de RAM interna e ~800 KB de PSRAM); o AEC pede ~9 KB de
// RAM interna, e o VAD da ligação é o do núcleo (core/vad.c), por energia, depois dele.
#include "echo.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "esp_aec.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "eco";

// O estado do AEC fica na RAM interna (o filtro roda a cada 32 ms, e na PSRAM cada bloco custaria várias vezes mais).
// Antes de criar, o maior bloco livre precisa ter folga: o Wi-Fi e o TLS pedem RAM interna o tempo todo.
#define ECHO_NEEDS_KB 16

struct echo {
  aec_handle_t *aec;
  int block;
  int16_t *mic, *ref, *out;  // alinhados, como o esp-sr pede (na PSRAM: só a CPU os lê)
};

static void say(char *why, size_t size, const char *text) { snprintf(why, size, "%s", text); }

echo_t *echo_new(char *why, size_t why_size) {
  if (!BOARD_AEC_REF) {
    say(why, why_size, "Esta placa não devolve o som do alto-falante · interrompa pelo toque");
    return NULL;
  }
  size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024;
  if (largest < ECHO_NEEDS_KB) {
    snprintf(why, why_size, "Sem RAM interna para o eco (%u KB livres juntos) · interrompa pelo toque",
             (unsigned)largest);
    return NULL;
  }
  echo_t *e = heap_caps_calloc(1, sizeof *e, MALLOC_CAP_SPIRAM);
  if (!e) {
    say(why, why_size, "Sem memória para o eco · interrompa pelo toque");
    return NULL;
  }
  aec_config_t config = {
      .mic_num = 1,
      .ref_num = 1,
      .out_num = 1,
      .filter_length = 4,
      .sample_rate = 16000,
      .caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT,
      .mode = AEC_MODE_FD_LOW_COST,  // feito para conversa com os dois lados falando
      .nlp_level = AEC_NLP_LEVEL_AGGR,
  };
  e->aec = aec_create_from_config(&config);
  if (!e->aec) {
    heap_caps_free(e);
    say(why, why_size, "O eco não começou (RAM interna) · interrompa pelo toque");
    return NULL;
  }
  e->block = aec_get_chunksize(e->aec);
  size_t bytes = (size_t)e->block * sizeof(int16_t);
  e->mic = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM);
  e->ref = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM);
  e->out = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM);
  if (!e->mic || !e->ref || !e->out) {
    echo_free(e);
    say(why, why_size, "Sem memória para o eco · interrompa pelo toque");
    return NULL;
  }
  ESP_LOGI(TAG, "AEC pronto: %s, blocos de %d amostras", aec_get_mode_string(config.mode), e->block);
  return e;
}

int echo_block(const echo_t *e) { return e->block; }

void echo_run(echo_t *e, const int16_t *mic, const int16_t *ref, int16_t *out) {
  size_t bytes = (size_t)e->block * sizeof(int16_t);
  memcpy(e->mic, mic, bytes);
  memcpy(e->ref, ref, bytes);
  aec_process(e->aec, e->mic, e->ref, e->out);
  memcpy(out, e->out, bytes);
}

void echo_free(echo_t *e) {
  if (!e) return;
  if (e->aec) aec_destroy(e->aec);
  heap_caps_free(e->mic);
  heap_caps_free(e->ref);
  heap_caps_free(e->out);
  heap_caps_free(e);
}
