// Os sons do agentes.chat no Charm: os mesmos que o app toca (packages/ui/src/sfx/synth.ts), já renderizados em
// 16 kHz e guardados em flash (core/sounds_data.c, gerado por tools/gen_sounds.ts).
#pragma once
#include <stddef.h>
#include <stdint.h>

// A ordem é a de NAMES em tools/gen_sounds.ts. Os nomes são os do app.
typedef enum {
  SND_SEND,       // uma fala enviada
  SND_REPLY,      // uma resposta de agente que chegou (sem voz para dizê-la)
  SND_DONE,       // deu certo: conectado, carregado
  SND_ATTENTION,  // algo espera pela pessoa: pedido de aprovação, pergunta do agente, bateria fraca
  SND_APPROVED,   // a pessoa aprovou
  SND_ERROR,      // não deu
  SND_STOP,       // a pessoa interrompeu
  SND_DISCARD,    // a pessoa jogou fora (fala cancelada, "não" num pedido)
  SND_RECORD,     // a gravação vai começar
  SND_COUNT,
} sound_id_t;

typedef struct {
  const char *name;
  const int16_t *pcm;  // em flash
  size_t frames;
} sound_clip_t;

extern const sound_clip_t SOUND_CLIPS[SND_COUNT];
