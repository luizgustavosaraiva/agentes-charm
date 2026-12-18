// Os ícones do menu do Charm, no estilo do agentes.chat: um ladrilho de cantos redondos com o degradê pontilhado
// (Bayer 4×4) de uma cor dos agentes, e por cima o desenho em pixel art branco, com uma sombra curta. Os desenhos são
// grades de 12×12 guardadas na flash; o que muda com o aparelho (as barras do Wi-Fi, a carga, o volume) é desenhado
// por cima na hora.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  ICON_CLOCK,      // Relógio (hora e alarme)
  ICON_STOPWATCH,  // Cronômetro
  ICON_TIMER,      // Temporizador
  ICON_CALORIES,   // Calorias
  ICON_WIFI,
  ICON_BATTERY,
  ICON_VOLUME,
  ICON_UPDATE,
  ICON_FIND,       // Encontrar
  ICON_REMINDERS,  // Lembretes (os que os agentes marcaram)
  ICON_MURAL,      // Mural (as telas que os agentes mostraram: listas, cartões, passo a passo, timers)
  ICON_SETTINGS,   // Ajustes
  ICON_ABOUT,      // Sobre
  ICON_SHORTCUT_1,  // os atalhos de anotar (o desenho, a cor e o nome vêm do servidor: icon_set_shortcut)
  ICON_SHORTCUT_2,
  ICON_SHORTCUT_3,
  ICON_SHORTCUT_4,
  ICON_SHORTCUT_5,
  ICON_SHORTCUT_6,
  ICON_REC,  // Gravador (de conversas)
  ICON_FOCUS,      // Foco (os avisos esperam)
  ICON_COUNT
} icon_t;

// O que o ícone mostra do aparelho agora.
typedef struct {
  int level;   // Wi-Fi: barras 0..4 (-1 sem rede); bateria e volume: 0..100
  bool alert;  // algo pede atenção (bateria fraca, sem rede): o ladrilho fica âmbar
  bool badge;  // um ponto verde no canto (há uma versão nova)
} icon_state_t;

#define ICON_SHORTCUTS 6
const char *icon_label(icon_t id);
// O atalho `index` (0..ICON_SHORTCUTS-1): o desenho pelo nome do servidor ("coin", "cart"…; um desconhecido vira o
// microfone), a cor dos agentes ("green"…) e o nome no menu.
void icon_set_shortcut(int index, const char *glyph, const char *color, const char *label);
// O ícone num quadrado de lado `size` com o canto de cima à esquerda em (x, y), tudo em unidades (screen.h).
void icon_draw(uint16_t *fb, icon_t id, int x, int y, int size, const icon_state_t *state);
