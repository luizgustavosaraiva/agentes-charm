#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "agent.h"
#include "link.h"
#include "power.h"
#include "reminders.h"

// Tela de Ajustes: `selected` é o item realçado; `editing` muda a cor e as dicas.
void ui_draw_settings(uint16_t *fb, int selected, bool editing, bool touch);
// Uma lista com título: `labels[i]` à esquerda, `values[i]` (pode ser vazio) à direita, `hint` embaixo.
void ui_draw_menu(uint16_t *fb, const char *title, const char *const *labels, const char *const *values, int count,
                  int selected, const char *hint);
// Tela de aviso simples, com título e uma linha opcional.
void ui_draw_message(uint16_t *fb, const char *title, const char *detail);
// Modo de configuração: QR code da rede do Charm, nome e senha.
void ui_draw_setup(uint16_t *fb);
// Indicador de Wi-Fi sobre o rosto.
void ui_draw_wifi_badge(uint16_t *fb);
// Encontrar dispositivo: alguém procura este Charm e ele toca até ser achado. Ondas que saem do centro (`t`, em
// segundos), quem procura (`who`, pode ser vazio), como parar e quanto falta para parar sozinho (`seconds_left`).
void ui_draw_find(uint16_t *fb, const char *who, int seconds_left, float t);
// Ainda não conectado: o código de 6 letras, o que fazer com ele e os botões "Pedir para conectar" e "Ver QR Code"
// (`show_qr`: o QR do link no lugar). `note`: o que deu o último pedido, no lugar da instrução (`warn`: não deu certo).
void ui_draw_pairing(uint16_t *fb, const char *user_code, const char *url, bool show_qr, const char *note, bool warn);
// Onde um toque caiu na tela de conectar (sem o QR): num dos dois botões, ou fora deles.
typedef enum { PAIRING_HIT_NONE, PAIRING_HIT_ASK, PAIRING_HIT_QR } ui_pairing_hit_t;
ui_pairing_hit_t ui_pairing_hit(int x, int y);
// Tela principal: o agente escolhido, o nome, uma legenda e os pontos do carrossel (qual dos `count`). `busy[i]`
// marca os agentes que estão trabalhando agora.
// `marks[i]`: 0 nada, 1 trabalhando (âmbar), 2 terminou e há o que ler (verde).
void ui_draw_home(uint16_t *fb, const agent_t *a, int index, int count, const uint8_t *marks, const agent_pose_t *pose,
                  const char *caption, bool warn);
// O botão "Ligar" na tela principal (só com um servidor que atende ligações) e se o toque caiu nele. A pergunta sai do
// plano da tela de agora, como o desenho, e não da lista de alvos da última tela desenhada.
void ui_set_home_call(bool on);
bool ui_home_call_at(int x, int y);
// O botão "Ajustes" no canto de baixo à direita da tela com o agente grande, e se o toque caiu nele.
bool ui_home_settings_at(int x, int y);
// A primeira linha (pixels) da tela principal abaixo da barra de status: o que muda ao trocar de agente.
int ui_home_band_top(void);

// A tela principal com o agente menor e as informações em volta (Ajustes › Tela principal: "Com relógio"): a hora
// grande, a data na barra de status, o próximo lembrete (só quando há um marcado) e, como sempre, o nome, a legenda e os
// pontos do carrossel. A
// organização sai da forma e do tamanho da tela, como as outras (veja "A tela principal com relógio" em ui.c).
#define UI_HOME_REMINDERS 2  // quantos lembretes a tela mostra, no máximo (a de 320×240 mostra 2; as outras, 1)
typedef struct {
  bool on;            // false: o agente grande, a tela de sempre (o resto é ignorado)
  char clock[8];      // "14:32"; vazio antes de o relógio acertar
  char clock_why[48]; // sem a hora: o motivo e como resolver, no lugar dela
  bool clock_warn;    // o motivo é um problema (sem Wi-Fi), e não uma espera (acertando)
  char date[40];      // "sexta, 12 de dezembro"
  char date_short[24];  // "sex, 12 dez": onde a longa não cabe
  int reminder_count;   // os próximos que esperam a hora (0: sem cartão, o espaço fica para o resto)
  struct {
    char when[32];  // "15:00", "amanhã 9:30" (reminder_when)
    char text[REMINDER_TEXT_CHARS * 2 + 4];
  } reminders[UI_HOME_REMINDERS];
} ui_home_info_t;
// O que a tela principal mostra a partir de agora (copiado): vale para ui_draw_home, ui_draw_home_agent,
// ui_home_band_top e ui_home_clock_at. NULL, ou `on` false: o agente grande.
void ui_set_home_info(const ui_home_info_t *info);
// Se o ponto (unidades) está no relógio da tela principal, que segurado abre os Ajustes: a hora da barra de status, no
// canto de cima à esquerda, ou a hora grande com o relógio (com o alvo de pelo menos 7 mm).
bool ui_home_clock_at(int x, int y);
// Se o ponto está no cartão do próximo lembrete da tela com relógio (que abre o app Lembretes). A deitada mostra o
// lembrete numa linha só, baixa demais para um alvo de 7 mm: lá não há alvo.
bool ui_home_reminders_at(int x, int y);
// Tela de uma resposta: quem respondeu (rosto pequeno e nome), uma linha abaixo do nome e o texto, página `page`.
// Devolve quantas páginas o texto tem.
// `face` é o rosto pequeno (NULL: parado).
int ui_draw_reply(uint16_t *fb, const agent_t *a, const agent_pose_t *face, const char *subtitle, bool warn,
                  const char *text, int page, const char *hint);
// Tela de uma figurinha que o agente mandou: ela em cima, o nome de quem mandou e uma linha embaixo (`caption`),
// no quadro do instante `t` (segundos).
void ui_draw_sticker(uint16_t *fb, const agent_t *a, const char *mood, float t, const char *caption, const char *hint);
// Só o quadro da figurinha (para animar sem redesenhar os textos); `*y1` é onde ele termina.
void ui_draw_sticker_frame(uint16_t *fb, const agent_t *a, const char *mood, float t, int *y1);
// Só o rosto pequeno da tela de resposta (para animar sem redesenhar o texto).
void ui_draw_reply_face(uint16_t *fb, const agent_t *a, const agent_pose_t *pose);

// Barra de status da tela principal: hora, Wi-Fi (as barras ficam âmbar quando o Wi-Fi está bem mas o
// agentes.chat não responde) e bateria.
typedef struct {
  char clock[8];     // "14:32", vazio antes do relógio acertar
  int wifi_bars;     // 0..4; -1 sem Wi-Fi
  bool server;       // conectado ao agentes.chat
  bool muted;        // volume 0
  bool update;       // há uma versão nova do firmware
  power_t power;
  float t;           // segundos, para a carga animada
} ui_status_t;
void ui_set_status(const ui_status_t *s);
// Tela cheia de carregamento: a bateria grande enchendo, a porcentagem e uma linha.
void ui_draw_charging(uint16_t *fb, const power_t *p, float t, const char *line);
// Barra de progresso sob a mensagem (0..100).
void fill_round_bar(uint16_t *fb, int percent);
// Oferta de atualização: título, uma linha e a versão atual, com as teclas.
void ui_draw_update_offer(uint16_t *fb, const char *title, const char *detail, const char *current);
// Só a área do agente na tela principal (corpo, pontos de "pensando" e o de "terminou"): para a animação.
// Devolve as linhas que mudaram em *y0..*y1.
void ui_draw_home_agent(uint16_t *fb, const agent_t *a, bool done, const agent_pose_t *pose, int *y0, int *y1);
// Um pedido que espera a pessoa (aprovar uma ação, criar um agente, escolher uma opção…): quem pede (a cor do
// cabeçalho e do botão de aceitar), o pedido, o porquê e os botões. `x` traz os campos de decisions2 (NULL: só o básico).
typedef struct {
  const agent_t *who;
  const char *title, *detail, *yes, *no;
  const link_decision_t *x;
  int page;        // página do `body` na tela
  int selected;    // a opção realçada (com `x->options`)
  bool locked;     // o aceitar espera a pessoa ler o `body` até o fim
  const char *status;  // substitui a dica embaixo ("Enviando…", ou o motivo de não ter dado certo, em `warn`)
  bool warn;
} ui_decision_t;
void ui_draw_decision(uint16_t *fb, const ui_decision_t *d);
// Quantas páginas o `body` tem nesta tela (1 sem `body`).
int ui_decision_pages(const ui_decision_t *d);
// Onde um toque caiu: no texto paginado, num botão (sim, não, o único de "Entendi"/"Recusar", uma opção) ou fora.
typedef enum { DEC_HIT_NONE, DEC_HIT_TEXT, DEC_HIT_NO, DEC_HIT_YES, DEC_HIT_OPTION } ui_decision_hit_t;
ui_decision_hit_t ui_decision_hit(const ui_decision_t *d, int x, int y, int *option);

// Respostas rápidas: várias perguntas de escolha, uma por tela, e no fim a conferência com "Refazer" e "Enviar".
// `step` é a pergunta na tela (== x->step_count: a conferência); `picks[i]` o que foi escolhido em cada uma (-1: ainda
// não); `selected` a opção realçada (a escolhida antes, ao voltar, ou a que o PLUS trocou).
typedef struct {
  const agent_t *who;
  const char *title;  // o título do cartão (na conferência)
  const link_decision_t *x;
  int step;
  const int *picks;
  int selected;
  const char *status;  // no lugar da dica ("Enviando…", ou o motivo de não ter dado certo, em `warn`)
  bool warn;
} ui_quick_t;
void ui_draw_quick(uint16_t *fb, const ui_quick_t *q);
// Onde um toque caiu: numa opção (`option`), em Enviar ou Refazer (na conferência), ou fora.
typedef enum { QUICK_HIT_NONE, QUICK_HIT_OPTION, QUICK_HIT_SEND, QUICK_HIT_REDO } ui_quick_hit_t;
ui_quick_hit_t ui_quick_hit(const ui_quick_t *q, int x, int y, int *option);

// Uma linha de dica embaixo da tela (como voltar), por cima do que já está desenhado.
void ui_draw_hint(uint16_t *fb, const char *hint);
// Menu de ícones › Volume: o nível (0..100) em degraus e como mudar (`hint`).
void ui_draw_volume(uint16_t *fb, int volume, const char *hint);
// O toque no Volume: -1 na metade do "-", 1 na do "+", 0 fora.
int ui_volume_hit(int x, int y);
// Menu de ícones › Encontrar: como achar o Charm pelo app e o botão "Testar o som" (`note`: o que o teste fez).
void ui_draw_find_info(uint16_t *fb, const char *note, const char *hint);
// Se o toque caiu no botão "Testar o som".
bool ui_find_info_hit(int x, int y);
