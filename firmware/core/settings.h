#pragma once
#include <stdint.h>

// Ajustes do Charm, guardados na NVS. Os tempos ficam em segundos; 0 = nunca.
typedef struct {
  uint8_t volume;      // 0..100
  uint8_t brightness;  // 10..100
  uint16_t screen_s;   // tela acesa sem uso
  uint16_t power_s;    // desligar sozinho na bateria
  uint8_t power_save;  // economia de bateria: Wi-Fi em modem sleep e cochilo do chip
                       // com a tela apagada, como no Hermes Gadget SDK (aplicado com o Wi-Fi)
  uint8_t touch_talk;  // segurar o dedo na tela fala (além do BOOT)
  uint8_t speak;       // falar as respostas; sem isso, só o texto na tela
  uint8_t unused_anim;  // era a escolha da animação (0.15.0): fica para não mudar o tamanho do registro na NVS
  uint8_t alarm_on;     // o alarme do app Relógio
  uint8_t alarm_hour, alarm_minute;
  uint16_t timer_s;     // o último tempo do Temporizador
  uint8_t home_info;    // a tela principal com o agente menor e a hora, a data e o próximo lembrete em volta; 0 (o
                        // padrão, e o de quem atualiza): o agente grande, como sempre
  uint8_t reserved;     // preenchimento final da v0.24: não interpretar como consentimento para abrir o microfone
  uint8_t barge;        // na ligação, falar por cima do agente o interrompe (o cancelamento de eco); 0, o padrão:
                        // o microfone fecha enquanto o agente fala, e interromper é pelo toque ou pelo BOOT
  uint8_t lift_wake;    // pegar ou chacoalhar o Charm acende a tela (só com o acelerômetro); 0, o padrão: o sensor
                        // dorme com a tela apagada
  uint8_t notices;      // os avisos que os agentes mandam sozinhos (settings_notices_t); 0, o padrão: nenhum
  uint8_t morning;      // o resumo ao acordar: o Charm conta ao servidor a primeira tela do dia; 0, o padrão: não
} settings_t;

typedef enum { NOTICES_OFF, NOTICES_URGENT, NOTICES_ALL } settings_notices_t;

typedef enum { SET_WIFI, SET_SERVER, SET_VOLUME, SET_BRIGHTNESS, SET_SCREEN, SET_HOME, SET_POWER, SET_POWER_SAVE, SET_TOUCH_TALK, SET_LIFT_WAKE, SET_SPEAK, SET_BARGE, SET_NOTICES, SET_MORNING, SET_UPDATE, SET_SELFTEST, SET_SHUTDOWN, SET_COUNT } setting_id_t;

extern settings_t settings;

void settings_load(void);
void settings_save(void);
const char *settings_label(setting_id_t id);
// Texto do valor atual, como "80%" ou "30 s".
void settings_value_text(setting_id_t id, char *out, int size);
// SET_WIFI, SET_SERVER, SET_UPDATE, SET_SELFTEST e SET_SHUTDOWN são ações (abre o modo de configuração), não um valor.
// Passo para cima (+1) ou para baixo (-1), dentro dos limites.
void settings_step(setting_id_t id, int dir);
