#include "ui.h"
#include "os.h"
#include "board_info.h"

// Dicas que citam só o que a placa tem: onde o PWR não chega ao processador, sai-se pelo toque.
#define HINT_CANCEL (board()->pwr ? "PWR cancela" : "Deslize para baixo para cancelar")
#define HINT_SETUP (board()->pwr ? "Leia com a câmera  ·  PWR cancela" : "Leia com a câmera  ·  deslize p/ sair")
#define HINT_UPDATE (board()->pwr ? "BOOT atualiza  ·  PWR cancela" : "Toque atualiza  ·  deslize p/ cancelar")
#define HINT_PAIR (board()->plus ? "BOOT pede  ·  PLUS QR  ·  PWR sai" : "Toque num botão  ·  deslize p/ sair")
#define HINT_PAIR_QR (board()->plus ? "PLUS volta ao código  ·  PWR sai" : "Toque para voltar ao código")
#define HINT_FIND (board()->plus ? "Toque na tela ou\naperte qualquer botão" : "Toque na tela ou\naperte o botão BOOT")
#define HINT_DECISION (board()->plus ? "BOOT sim · PLUS não · segure e fale" : "Toque sim ou não · segure e fale")

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "display.h"
#include "face.h"
#include "font.h"
#include "icons.h"
#include "screen.h"
#include "ui_kit.h"
#include "ui_call.h"
#include "settings.h"
#include "sticker.h"
#include "update.h"

// Cada tela tem um plano pela forma (screen.h). Nas quadradas as medidas são as das telas de 240×240, com o que fica
// embaixo preso ao pé do quadro (UH) e o que fica no meio, ao centro (UW / 2): numa tela maior sobra lugar para mais
// linhas, e nas de 240 o desenho é o mesmo de sempre. A deitada (WIDE) tem planos próprios, com o agente à esquerda e
// o texto ao lado.

// ---- Listas (Ajustes, Wi-Fi, Sobre, o relatório do autoteste) -----------------------------------------------------

#define MARGIN 10
#define ROW_H 26

// O título, as linhas que cabem entre o topo e a dica, e a dica embaixo.
typedef struct {
  int title_y, top, rows, hint_y;
} list_geom_t;

static list_geom_t list_geom(void) {
  if (WIDE) return (list_geom_t){6, 32, (UH - 22 - 32) / ROW_H, UH - 18};
  return (list_geom_t){11, 40, (UH - 80) / ROW_H, UH - 26};
}

void ui_draw_settings(uint16_t *fb, int selected, bool editing, bool touch) {
  const list_geom_t g = list_geom();
  clear(fb);
  draw_text(fb, F_TITLE, 14, g.title_y, "Ajustes", INK, ALIGN_LEFT);

  // A lista rola quando os itens não cabem; o selecionado fica sempre à vista.
  int first = selected >= g.rows ? selected - g.rows + 1 : 0;
  int rows = SET_COUNT - first < g.rows ? SET_COUNT - first : g.rows;
  round_rect(fb, MARGIN, g.top, UW - 2 * MARGIN, rows * ROW_H, 10, RAISED);

  for (int r = 0; r < rows; r++) {
    int i = first + r, y = g.top + r * ROW_H;
    bool sel = i == selected;
    if (r > 0) rect(fb, MARGIN + 12, y, UW - 2 * MARGIN - 24, 1, LINE);
    if (sel) round_rect(fb, MARGIN + 2, y + 2, UW - 2 * MARGIN - 4, ROW_H - 4, 8, AGENT_SOFT);
    int lw = draw_text(fb, F_BODY, MARGIN + 12, y + 5, settings_label(i), sel ? INK : MUTED, ALIGN_LEFT);
    if (i == SET_UPDATE && update_pending()) round_rect(fb, MARGIN + 18 + lw, y + 10, 8, 8, 4, OK);

    char value[24];
    settings_value_text(i, value, sizeof value);
    int right = UW - MARGIN - 12;
    if (sel && editing) {  // valor em edição: pílula na cor do agente
      int w = text_w(F_BODY, value) + 16;
      round_rect(fb, right - w + 6, y + 4, w, ROW_H - 8, 9, AGENT);
      draw_text(fb, F_BODY, right - 2, y + 5, value, ON_AGENT, ALIGN_RIGHT);
    } else {
      draw_text(fb, F_BODY, right, y + 5, value, sel ? AGENT : FAINT, ALIGN_RIGHT);
    }
  }

  draw_text(fb, F_SMALL, UW / 2, g.hint_y,
            touch ? (editing ? "Direita +  ·  esquerda -  ·  2 toques salva" : "Deslize · toque entra · direita sai")
                  : (editing ? "PLUS +  ·  BOOT -  ·  PWR ok" : "PLUS próximo · BOOT mudar · PWR sair"),
            FAINT,
            ALIGN_CENTER);
}

void ui_draw_menu(uint16_t *fb, const char *title, const char *const *labels, const char *const *values, int count,
                  int selected, const char *hint) {
  const list_geom_t g = list_geom();
  clear(fb);
  draw_text(fb, F_TITLE, 14, g.title_y, title, INK, ALIGN_LEFT);
  int first = selected >= g.rows ? selected - g.rows + 1 : 0;
  int rows = count - first < g.rows ? count - first : g.rows;
  if (rows > 0) round_rect(fb, MARGIN, g.top, UW - 2 * MARGIN, rows * ROW_H, 10, RAISED);
  for (int r = 0; r < rows; r++) {
    int i = first + r, y = g.top + r * ROW_H;
    bool sel = i == selected;
    if (r > 0) rect(fb, MARGIN + 12, y, UW - 2 * MARGIN - 24, 1, LINE);
    if (sel) round_rect(fb, MARGIN + 2, y + 2, UW - 2 * MARGIN - 4, ROW_H - 4, 8, AGENT_SOFT);
    char label[64];
    ui_fit(F_BODY, labels[i], values && values[i][0] ? UW - 110 : UW - 44, label, sizeof label);
    draw_text(fb, F_BODY, MARGIN + 12, y + 5, label, sel ? INK : MUTED, ALIGN_LEFT);
    if (values && values[i][0])
      draw_text(fb, F_SMALL, UW - MARGIN - 12, y + 7, values[i], sel ? AGENT : FAINT, ALIGN_RIGHT);
  }
  if (hint) draw_text(fb, F_SMALL, UW / 2, g.hint_y, hint, FAINT, ALIGN_CENTER);
}

void ui_draw_message(uint16_t *fb, const char *title, const char *detail) {
  clear(fb);
  draw_text(fb, F_TITLE, UW / 2, UH / 2 - 20, title, INK, ALIGN_CENTER);
  if (detail) draw_text(fb, F_SMALL, UW / 2, UH / 2 + 10, detail, MUTED, ALIGN_CENTER);
}

// ---- Wi-Fi --------------------------------------------------------------

#include "qrcodegen.h"
#include "wifi.h"

// O QR (qrcodegen, de Project Nayuki, MIT), centrado em `cx`, com 2 módulos de margem branca de cada lado, num
// quadrado de até `max` unidades a partir de `y`.
static void qr(uint16_t *fb, const char *text, int cx, int y, int max) {
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], temp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
  if (!qrcodegen_encodeText(text, temp, code, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, 10, qrcodegen_Mask_AUTO,
                            true))
    return;
  // Cada módulo tem um número inteiro de pixels (um QR com módulos tortos não lê bem): a conta é em pixels.
  int n = qrcodegen_getSize(code);
  int scale = su(max) / (n + 4);
  int side = scale * (n + 4), x0 = sx(cx) - (side + 1) / 2, y0 = sy(y);
  fill_round(fb, x0, y0, side, side, su(6), WHITE);
  for (int qy = 0; qy < n; qy++)
    for (int qx = 0; qx < n; qx++)
      if (qrcodegen_getModule(code, qx, qy))
        fill_rect(fb, x0 + (qx + 2) * scale, y0 + (qy + 2) * scale, scale, scale, BLACK);
}

void ui_draw_setup(uint16_t *fb) {
  clear(fb);
  // Texto padrão de rede Wi-Fi em QR: a câmera do celular oferece entrar nela.
  char text[96], line[48];
  snprintf(text, sizeof text, "WIFI:T:WPA;S:%s;P:%s;;", wifi_setup_ssid(), wifi_setup_pass());
  if (WIDE) {  // o QR à esquerda, do alto ao pé; a rede e a senha ao lado
    int side = UH - 8, tx = side + 12, cx = tx + (UW - tx) / 2, width = UW - tx - 6;
    qr(fb, text, 4 + side / 2, 4, side);
    int y = ui_draw_wrapped_center(fb, F_BODY, cx, 4, width, "Configurar Wi-Fi", INK, 2) * lh(F_BODY) + 8;
    snprintf(line, sizeof line, "Rede %s", wifi_setup_ssid());
    y += ui_draw_wrapped_center(fb, F_SMALL, cx, y, width, line, INK, 2) * lh(F_SMALL) + 4;
    snprintf(line, sizeof line, "Senha %s", wifi_setup_pass());
    ui_draw_wrapped_center(fb, F_SMALL, cx, y, width, line, AGENT, 2);
    // A dica em duas linhas, uma de cada lado do "·".
    const char *hint = HINT_SETUP, *dot = strstr(hint, "  ·  ");
    snprintf(line, sizeof line, "%.*s", dot ? (int)(dot - hint) : (int)strlen(hint), hint);
    draw_text(fb, F_SMALL, cx, UH - 2 * lh(F_SMALL) - 2, line, FAINT, ALIGN_CENTER);
    if (dot) {
      ui_fit(F_SMALL, dot + strlen("  ·  "), width, line, sizeof line);
      draw_text(fb, F_SMALL, cx, UH - lh(F_SMALL) - 2, line, FAINT, ALIGN_CENTER);
    }
    return;
  }
  draw_text(fb, F_BODY, UW / 2, 10, "Configurar Wi-Fi", INK, ALIGN_CENTER);
  qr(fb, text, UW / 2, 34, UH - 108);
  snprintf(line, sizeof line, "Rede  %s", wifi_setup_ssid());
  draw_text(fb, F_BODY, UW / 2, UH - 68, line, INK, ALIGN_CENTER);
  snprintf(line, sizeof line, "Senha  %s", wifi_setup_pass());
  draw_text(fb, F_BODY, UW / 2, UH - 48, line, AGENT, ALIGN_CENTER);
  draw_text(fb, F_SMALL, UW / 2, UH - 22, HINT_SETUP, FAINT, ALIGN_CENTER);
}

// Pontinho no canto superior direito: verde conectado, âmbar procurando, cinza sem rede.
void ui_draw_wifi_badge(uint16_t *fb) {
  wifi_status_t s = wifi_status();
  uint16_t c = s.state == WIFI_CONNECTED ? OK : s.state == WIFI_NO_NETWORKS ? FAINT : WARN;
  round_rect(fb, UW - 24, 14, 10, 10, 5, c);
}

static ui_status_t status;
void ui_set_status(const ui_status_t *s) { status = *s; }

// Uma bateria em (x, y) de `w`×`h`: contorno, ponta e a carga. Carregando, a carga sobe e recomeça.
static void draw_battery(uint16_t *fb, int x, int y, int w, int h, const power_t *p, float t) {
  int b = h >= 30 ? 3 : 1, nub = h >= 30 ? 6 : 2;
  uint16_t edge = p->charging ? OK : p->percent <= 10 ? BAD : p->percent <= 20 ? WARN : INK;
  round_rect(fb, x, y, w, h, h >= 30 ? 8 : 3, edge);
  round_rect(fb, x + b, y + b, w - 2 * b, h - 2 * b, h >= 30 ? 6 : 2, BG);
  round_rect(fb, x + w, y + h / 3, nub, h - 2 * (h / 3), 1, edge);
  int in = w - 4 * b, level = p->percent;
  if (p->charging) {  // a carga anima de onde está até cheia
    float k = t / 1.6f - (int)(t / 1.6f);
    level = p->percent + (int)((100 - p->percent) * k);
  }
  int fw = in * (level < 4 ? 4 : level) / 100;
  round_rect(fb, x + 2 * b, y + 2 * b, fw, h - 4 * b, h >= 30 ? 4 : 1, edge);
}

// Barras do Wi-Fi: quatro, de baixo para cima.
static void draw_wifi(uint16_t *fb, int x, int y, int bars, bool server) {
  uint16_t on = bars < 0 ? FAINT : server ? INK : WARN;
  for (int i = 0; i < 4; i++) {
    int h = 3 + i * 3;
    round_rect(fb, x + i * 5, y + 12 - h, 3, h, 1, i < bars ? on : LINE);
  }
  if (bars < 0) {  // sem rede: um traço por cima
    for (int i = 0; i < 16; i++) rect(fb, x + i, y + 11 - i * 11 / 15, 2, 2, BAD);
  }
}

// A barra de status mora numa faixa de STATUS_H unidades a partir de `y` (6 nas telas quadradas): a hora à esquerda,
// o resto à direita, até onde a faixa cabe na tela (screen_band: o painel inteiro na quadrada, a corda do círculo na
// redonda).
#define STATUS_H 14
static void draw_status(uint16_t *fb, int y, const char *lead, const char *lead_short) {
  const power_t *p = &status.power;
  int left, right;
  screen_band(y, y + STATUS_H, 14, &left, &right);
  if (p->battery) {
    draw_battery(fb, right - 22, y + 2, 22, 12, p, status.t);
    char pct[8];
    snprintf(pct, sizeof pct, "%u%%", p->percent);
    right -= 28;
    right -= draw_text(fb, F_SMALL, right, y, pct, p->charging ? OK : p->percent <= 20 ? WARN : MUTED, ALIGN_RIGHT);
  } else if (p->usb) {
    right -= draw_text(fb, F_SMALL, right, y, "USB", MUTED, ALIGN_RIGHT);
  }
  draw_wifi(fb, right - 26, y + 2, status.wifi_bars, status.server);
  if (status.update) {  // versão nova: um círculo verde com uma seta para cima
    int cx = right - 40, cy = y + 8;
    round_rect(fb, cx - 7, cy - 7, 14, 14, 7, OK);
    rect(fb, cx - 1, cy - 3, 2, 7, BG);
    for (int k = 0; k < 4; k++) rect(fb, cx - k, cy - 4 + k, 2 * k + 1, 1, BG);
    right -= 18;
  }
  // À esquerda, a hora (ou, com o relógio grande na tela, a data): com `lead_short`, a mais longa que couber antes do
  // Wi-Fi.
  char fit[48];
  if (lead_short && lead[0]) {
    int room = right - 40 - left;
    ui_fit(F_SMALL, text_w(F_SMALL, lead) <= room ? lead : lead_short, room, fit, sizeof fit);
    lead = fit;
  }
  // O "mudo" só se não encostar no relógio (no alto da redonda a faixa é curta: o relógio fica).
  int clock_end = lead[0] ? left + text_w(F_SMALL, lead) + 6 : left;
  if (status.muted && right - 34 - text_w(F_SMALL, "mudo") >= clock_end)
    draw_text(fb, F_SMALL, right - 34, y, "mudo", FAINT, ALIGN_RIGHT);
  if (lead[0]) draw_text(fb, F_SMALL, left, y, lead, MUTED, ALIGN_LEFT);
}

void ui_draw_charging(uint16_t *fb, const power_t *p, float t, const char *line) {
  clear(fb);
  int top = UH / 2 - 54;  // a bateria grande, a porcentagem e a linha, no meio da tela
  if (WIDE) top = UH / 2 - 50;
  draw_battery(fb, UW / 2 - 70, top, 132, WIDE ? 50 : 64, p, t);
  char pct[8];
  snprintf(pct, sizeof pct, "%u%%", p->percent);
  int y = top + (WIDE ? 56 : 84);
  draw_text(fb, F_TITLE, UW / 2, y, pct, INK, ALIGN_CENTER);
  if (line) draw_text(fb, F_SMALL, UW / 2, y + (WIDE ? 24 : 30), line, p->charging ? OK : MUTED, ALIGN_CENTER);
}

// ---- A tela principal ----------------------------------------------------------------------------------------------
// O plano: a barra de status, o agente e os textos (o nome, a legenda e os pontos do carrossel), pela forma da tela.
// O agente usa o maior passo inteiro da arte que couber (ui_avatar_scale): 1 nas telas de 240 px, 2 na redonda de
// 466, onde a coluna usa o círculo inteiro; sem lugar nem para a arte (a deitada), a miniatura. As duas funções da
// tela (inteira e só a animação) usam o mesmo plano.
//
// A tela principal com relógio (Ajustes › Tela principal): o agente menor (ui_avatar_fit, até HOME_SMALL_UM de lado),
// a hora grande, a data na barra de status no lugar da hora pequena e, só quando há um marcado, o próximo lembrete; o
// nome e a legenda vão ao lado do agente. Sem lembrete o cartão não aparece: a pilha fica centrada na tela, com mais ar,
// e a legenda ganha linhas. Pela forma:
//   - quadrada: a hora no alto, ao centro; o agente à esquerda, com o nome e a legenda ao lado; o cartão do próximo
//     lembrete e os pontos embaixo. Uma tela mais larga (320×240) lista os dois próximos lembretes, em vez de esticar;
//   - deitada: o agente à esquerda, sozinho na coluna dele; à direita, de cima para baixo, a hora, o nome, a legenda, o
//     lembrete numa linha e os pontos;
//   - redonda: a mesma pilha da quadrada, centrada no círculo, cada faixa na largura da corda dela.
// A legenda (o estado) vem antes do lembrete: quando não cabe nas linhas dela, ocupa o lugar do lembrete.
//
// Os botões redondos fazem parte do plano. Com o agente grande, como num relógio de pulso: "Ligar" (o verde com o
// telefone, só com um servidor que atende ligações, ui_set_home_call) no canto de baixo à esquerda e "Ajustes" no da
// direita; o nome, a legenda (duas linhas) e os pontos na coluna do meio, entre eles. Na redonda, os cantos sobem até a
// corda; na deitada, os dois ficam lado a lado no canto de baixo à direita. Com relógio, o "Ligar" fica na ponta
// direita da linha do agente, com a palavra embaixo (os Ajustes abrem segurando a hora). A área de toque tem 7 mm
// (ui_call_rect) e é a mesma no desenho e na pergunta "o toque caiu nele?" (ui_home_call_at, ui_home_settings_at), que
// sai do plano, nunca da lista da última tela.

typedef struct {
  int status_y;
  int ax, ay, as;      // o corpo do agente: canto e lado, em unidades
  int k;               // o passo da arte (0: a miniatura, de lado `as`)
  int clear_x1;        // a animação limpa de 0 a clear_x1 (até a coluna do texto, na deitada)
  int text_cx;         // o centro dos textos
  int name_y, caption_y, caption_lines, dots_y;
  bool fit_name;       // o nome cortado na largura (as telas de 240 px o deixam inteiro, como sempre)
  // Com relógio (o resto fica em zero na tela de sempre):
  bool info;
  int clear_x0, clear_top;           // a animação limpa de clear_x0 a clear_x1, de clear_top para baixo
  int clock_x, clock_y, clock_cell;  // a hora grande: `clock_x` é o centro (a esquerda, com clock_left)
  bool clock_left;
  int text_x, text_w;                // a coluna do nome e da legenda, alinhados à esquerda
  int dots_cx;
  int rem_x, rem_y, rem_w, rem_h;    // o lugar do lembrete
  int rem_cards;                     // quantos lembretes o cartão mostra (0: sem cartão, uma linha só, na deitada)
  bool reminders;                    // há um lembrete marcado: a tela mostra o lugar dele
  // O botão "Ligar": o centro e o diâmetro do desenho, e a palavra embaixo (call_label_y < 0: sem lugar para ela).
  bool call;
  int call_cx, call_cy, call_d, call_label_y;
  // O botão "Ajustes" (com o agente grande, no canto de baixo à direita; o "Ligar" fica no da esquerda).
  bool gear;
  int gear_cx, gear_cy, gear_d;
} home_plan_t;

// Quanto a coluna da tela principal ocupa acima e abaixo do corpo: a barra de status e o que o acessório e os pontos
// de "pensando" pedem em cima (52 unidades até o corpo, como nas telas de 240 px); o nome, a legenda e os pontos do
// carrossel embaixo (72).
#define HOME_ABOVE 52
// Abaixo do corpo: o nome, duas linhas de legenda e os pontos (home_below).

// O que a tela mostra com relógio (ui_set_home_info). Na PSRAM: a RAM interna fica para o Wi-Fi e o áudio.
BIG_STATIC static ui_home_info_t home_info;
// O servidor atende ligações (ui_set_home_call): a tela mostra o botão "Ligar".
static bool home_call;

void ui_set_home_info(const ui_home_info_t *info) {
  if (info && info->on) home_info = *info;
  else home_info.on = false;
}

// O agente menor da tela com relógio: até ~9 mm de lado (o grande tem 13 mm nas telas de 1,54"), no passo da pixel art
// que couber (64 px nas telas de 240 px, a arte de 116 px na redonda de 466).
#define HOME_SMALL_UM 8800
// Entre o agente e a coluna do texto: o fone, o virar da cabeça e os pontos de "pensando" passam do corpo.
#define HOME_GAP 20
// O cartão do lembrete: duas linhas (quando e o quê) ao lado do ícone.
#define HOME_CARD_H 40
#define HOME_CARD_LIST_W 280  // a partir desta largura o cartão lista os dois próximos, um por linha (a de 320×240)
#define HOME_CLOCK_ROOM 24   // quanto o alvo do relógio pode crescer para cima e para baixo até os 7 mm
#define HOME_CARD_ROOM 12   // quanto o alvo do cartão cresce para cima e para baixo (até o agente e os pontos)
#define HOME_FREE_BELOW 18   // sem o cartão do lembrete: do fim do agente até os pontos
#define HOME_CORNER_D 36     // os botões dos cantos com o agente grande ("Ligar" e "Ajustes")
#define HOME_CALL_D_INFO 34  // e na linha do agente menor
#define HOME_CALL_D_WIDE 28  // na deitada
#define HOME_CALL_LABEL "Ligar"

// O que o agente pede acima do corpo: o acessório mais alto (o chapéu de festa passa meio corpo) e os pontos de
// "pensando" (22 unidades acima, 7 de altura).
static int home_room_above(int as) { return as / 2 + 4 > 26 ? as / 2 + 4 : 26; }

// A altura da hora grande, com a sombra (um terço de célula abaixo).
static int clock_height(int cell) { return 7 * cell + cell / 3 + 1; }

// Os botões redondos nos cantos de baixo, com o agente grande: "Ligar" à esquerda (só com um servidor que atende) e
// "Ajustes" à direita, como no relógio de pulso. Na redonda, sobre a corda da altura deles. O nome, a legenda e os
// pontos ficam na coluna do meio, entre as duas áreas de toque (7 mm cada, ui_call_rect).
static int corner_y(int d) {
  if (screen()->form != SCREEN_ROUND) return UH - 6 - d / 2;
  int cx, cy, r;
  screen_circle(&cx, &cy, &r);
  return cy + r * 62 / 100 - d / 2;
}

static void plan_corners(home_plan_t *p) {
  const int d = HOME_CORNER_D, cy = corner_y(d);
  int l = 0, r = UW;
  screen_band(cy - d / 2, cy + d / 2, 4, &l, &r);
  p->gear = true, p->gear_d = d, p->gear_cy = cy, p->gear_cx = r - 4 - d / 2;
  if (home_call) {
    p->call = true, p->call_d = d, p->call_cy = cy, p->call_cx = l + 4 + d / 2, p->call_label_y = -1;
  }
  // A coluna do meio: entre as áreas de toque dos dois cantos (ou a mesma folga dos dois lados, sem o "Ligar").
  rect_t g = ui_call_rect(p->gear_cx, p->gear_cy, d);
  p->text_w = 2 * (g.x - 4 - p->text_cx);
  p->text_x = p->text_cx - p->text_w / 2;
}

// Com relógio, na ponta direita da linha do agente (`right` é onde a linha acaba), no meio da altura do corpo; a coluna
// do nome e da legenda termina antes dele.
static void plan_call_row(home_plan_t *p, int right) {
  const int d = HOME_CALL_D_INFO, label = lh(F_SMALL) + 2;
  int half = (text_w(F_SMALL, HOME_CALL_LABEL) + 1) / 2, column = half > d / 2 ? half : d / 2;
  p->call = true, p->call_d = d;
  p->call_cx = right - column;
  p->call_cy = p->ay + p->as / 2 - label / 2;
  p->call_label_y = p->call_cy + d / 2 + 2;
  p->text_w = p->call_cx - column - 8 - p->text_x;
}

static void home_plan_info(home_plan_t *p) {
  p->info = true;
  p->fit_name = true;
  p->status_y = 6;
  p->reminders = home_info.reminder_count > 0;
  int k, as;
  if (WIDE) {
    // O agente à esquerda, centrado na altura que sobra abaixo da barra de status (pela altura, não pela medida: a
    // tela é baixa). À direita, a hora, o nome, a legenda, o lembrete (havendo um) e os pontos.
    p->clear_top = p->status_y + STATUS_H + 2;
    int room = UH - p->clear_top;
    int want = screen_um_units(HOME_SMALL_UM), fit = room * 2 / 3 - 12;
    ui_avatar_fit(want < fit ? want : fit, want < fit ? want : fit, &k, &as);
    p->k = k, p->as = as;
    int above = home_room_above(as), column = above + as + 6;
    p->ax = 12;
    p->ay = p->clear_top + (room - column) / 2 + above;
    p->text_x = p->ax + as + HOME_GAP;
    p->text_w = UW - 6 - p->text_x;
    p->clear_x0 = 0, p->clear_x1 = p->text_x - 3;
    p->clock_left = true, p->clock_cell = 4;
    p->clock_x = p->text_x, p->clock_y = p->clear_top + 2;
    p->name_y = p->clock_y + clock_height(p->clock_cell) + 2;
    p->caption_y = p->name_y + lh(F_TITLE) + 1;
    p->rem_cards = 0;
    p->rem_x = p->text_x, p->rem_w = p->text_w, p->rem_h = lh(F_SMALL);
    p->rem_y = p->caption_y + lh(F_SMALL) + 3;
    // Sem lembrete, a linha dele fica para a legenda.
    p->caption_lines = p->reminders ? 1 : 2;
    p->dots_y = UH - 12, p->dots_cx = p->text_x + p->text_w / 2;
    if (home_call) {
      // No canto de baixo à direita, sem palavra embaixo: a tela é baixa. A área de toque dele começa onde a da hora
      // acaba (clock_target), e o nome, a legenda e o lembrete terminam antes dela.
      const int d = HOME_CALL_D_WIDE, side = screen_touch_min_ceil() > d ? screen_touch_min_ceil() : d;
      p->call = true, p->call_d = d, p->call_label_y = -1;
      p->call_cx = UW - side / 2, p->call_cy = UH - side / 2;
      p->text_w = UW - side - 4 - p->text_x;
      p->rem_w = p->text_w;
    }
    return;
  }
  // Quadrada e redonda: de cima para baixo, a barra de status, a hora, o agente com o nome e a legenda ao lado, o
  // lembrete (havendo um) e os pontos. A pilha fica centrada na tela; com o cartão, na quadrada, ela já a enche.
  bool round = screen()->form == SCREEN_ROUND;
  int cx, cy, r;
  screen_circle(&cx, &cy, &r);
  if (!round) cx = UW / 2, cy = UH / 2;
  int want = screen_um_units(HOME_SMALL_UM);
  ui_avatar_fit(want, want, &k, &as);
  p->k = k, p->as = as;
  p->clock_cell = round ? 6 : 5;
  int clock_y = STATUS_H + 6, clock_h = clock_height(p->clock_cell);
  int ay = clock_y + clock_h + home_room_above(as);
  int body_end = ay + as + (k > 1 ? as / 10 : 6);
  int rem_y = body_end + 4;
  // O cartão tem pelo menos a altura que, com a folga de cima e de baixo, dá os 7 mm do toque (a redonda é mais densa).
  int card_h = screen_touch_min() - 2 * HOME_CARD_ROOM > HOME_CARD_H ? screen_touch_min() - 2 * HOME_CARD_ROOM : HOME_CARD_H;
  int dots_y = p->reminders ? rem_y + card_h + 10 : body_end + HOME_FREE_BELOW;
  int top = cy - (dots_y + 6) / 2;
  if (top < 6) top = 6;
  p->status_y = top;
  p->clock_x = cx, p->clock_y = top + clock_y;
  p->clear_top = p->clock_y + clock_h;
  p->ay = top + ay;
  p->rem_y = top + rem_y, p->rem_h = card_h;
  p->dots_y = top + dots_y, p->dots_cx = cx;
  // O agente e a coluna: na quadrada, da margem esquerda até a direita; na redonda, o par centrado na corda mais curta
  // da faixa dele.
  int left = 14, right = UW - 12;
  if (round) {
    screen_band(p->clear_top, p->ay + as, 12, &left, &right);
    int column = right - left - as - HOME_GAP, most = 160 + (home_call ? HOME_CALL_D_INFO + 8 : 0);
    if (column > most) column = most;
    left = cx - (as + HOME_GAP + column) / 2;
    right = left + as + HOME_GAP + column;
  }
  p->ax = left;
  p->text_x = p->ax + as + HOME_GAP;
  p->text_w = right - p->text_x;
  if (home_call) plan_call_row(p, right);
  p->clear_x0 = p->ax - 10, p->clear_x1 = p->text_x - 3;
  p->name_y = p->ay;
  p->caption_y = p->name_y + lh(F_TITLE) + 2;
  // A legenda cabe ao lado do corpo (até o cartão); sem o cartão, desce até perto dos pontos.
  int bottom = p->reminders ? p->rem_y - 2 : p->dots_y - 6;
  p->caption_lines = (bottom - p->caption_y) / lh(F_SMALL);
  if (p->caption_lines > 4) p->caption_lines = 4;
  if (p->caption_lines < 1) p->caption_lines = 1;
  // O lembrete: na largura da tela (na redonda, da corda); numa tela larga, os dois próximos.
  int l = 12, rr = UW - 12;
  if (round) {
    screen_band(p->rem_y, p->rem_y + p->rem_h, 18, &l, &rr);
    if (rr - l > 220) l = cx - 110, rr = cx + 110;
  }
  p->rem_x = l, p->rem_w = rr - l;
  p->rem_cards = p->rem_w >= HOME_CARD_LIST_W ? UI_HOME_REMINDERS : 1;
}

// Se a coluna com o corpo de `as` unidades cabe no círculo com o topo da barra de status em `top`.
// As linhas da legenda com o agente grande: na redonda, três (a coluna entre os botões dos cantos é mais estreita).
static int big_caption_lines(void) { return screen()->form == SCREEN_ROUND ? 3 : 2; }
static int home_below(void) { return 8 + lh(F_TITLE) + 2 + big_caption_lines() * lh(F_SMALL) + 18; }

static bool home_fits_circle(int top, int as) {
  int cx, cy, r, l, rr;
  screen_circle(&cx, &cy, &r);
  int ay = top + HOME_ABOVE;
  if (top < cy - r + 4 || ay + as + home_below() > cy + r - 4) return false;
  screen_band(top, top + STATUS_H, 14, &l, &rr);
  if (rr - l < 150) return false;  // a hora, o Wi-Fi e a bateria
  screen_band(ay, ay + as, 0, &l, &rr);
  return rr - l >= as + 8;
}

static void home_plan(home_plan_t *p) {
  memset(p, 0, sizeof *p);
  if (home_info.on) return home_plan_info(p);
  p->clear_x1 = UW;
  p->status_y = 6;
  if (WIDE) {
    // O agente à esquerda, do tamanho que a altura deixa (a miniatura), e o nome e a legenda ao lado.
    p->as = (UH - 34) * 3 / 4;
    p->ax = 14, p->ay = 24 + (UH - 24 - p->as) / 3;
    p->k = ui_avatar_scale(p->as, p->as);
    if (p->k > 0) p->as = ui_avatar_units(p->k);
    int text_x = p->ax + p->as + 12, text_end = UW - 6;
    p->clear_x1 = text_x - 4;
    // "Ajustes" no canto de baixo à direita e "Ligar" ao lado dele, na faixa de baixo da coluna do texto (a tela é
    // baixa: o nome e a legenda ficam acima deles, e os pontos sob o agente).
    const int d = HOME_CALL_D_WIDE, side = screen_touch_min_ceil() > d ? screen_touch_min_ceil() : d;
    p->gear = true, p->gear_d = d;
    p->gear_cx = UW - side / 2, p->gear_cy = UH - side / 2;
    if (home_call) {
      p->call = true, p->call_d = d, p->call_label_y = -1;
      p->call_cx = p->gear_cx - side - (side & 1), p->call_cy = p->gear_cy;  // as duas áreas lado a lado, sem cruzar
    }
    p->text_x = text_x, p->text_w = text_end - text_x;
    p->text_cx = text_x + p->text_w / 2;
    p->name_y = 26;
    p->caption_y = p->name_y + lh(F_TITLE) + 2;
    // A legenda desce até o desenho dos botões (o alvo de 7 mm é mais alto que o disco e só sobra uma linha se ela
    // parar nele).
    p->caption_lines = (p->gear_cy - d / 2 - 2 - p->caption_y) / lh(F_SMALL);
    if (p->caption_lines < 1) p->caption_lines = 1;
    p->dots_y = UH - 10, p->dots_cx = p->ax + p->as / 2;
    p->fit_name = true;
    return;
  }
  p->text_cx = UW / 2;
  if (screen()->form == SCREEN_ROUND) {
    // No círculo: o maior passo cuja coluna inteira cabe nele, centrada no meio da tela.
    int cx, cy, r;
    screen_circle(&cx, &cy, &r);
    for (int k = ui_avatar_scale(2 * r, 2 * r); k >= 1; k--) {
      int as = ui_avatar_units(k), top = cy - (HOME_ABOVE + as + home_below()) / 2;
      if (!home_fits_circle(top, as)) continue;
      p->k = k, p->as = as;
      p->status_y = top;
      p->ax = cx - as / 2, p->ay = top + HOME_ABOVE;
      p->text_cx = cx;
      p->fit_name = true;
      break;
    }
  }
  if (!p->as) {  // no quadro: o corpo no espaço entre a barra e os textos
    int room = UH - HOME_ABOVE - home_below();
    p->k = ui_avatar_scale(UW - 40, room);
    p->as = p->k ? ui_avatar_units(p->k) : room;
    p->ax = (UW - p->as) / 2, p->ay = HOME_ABOVE + (room - p->as) / 2;
  }
  p->name_y = p->ay + p->as + 8;
  p->caption_y = p->name_y + lh(F_TITLE) + 2;
  p->caption_lines = big_caption_lines();
  p->dots_y = p->caption_y + p->caption_lines * lh(F_SMALL) + 6;
  plan_corners(p);
}

// ---- O botão "Ligar" -------------------------------------------------------------------------------------------------
#define HOME_CALL_TARGET 60
#define HOME_GEAR_TARGET 61

void ui_set_home_call(bool on) { home_call = on; }

// O botão, a palavra embaixo (onde coube) e, na tela inteira, o alvo.
static void draw_call_button(uint16_t *fb, const home_plan_t *p, bool target) {
  if (p->gear) {  // "Ajustes": o disco elevado com a engrenagem dos Ajustes
    const int d = p->gear_d, icon = d * 3 / 5;
    round_rect(fb, p->gear_cx - d / 2, p->gear_cy - d / 2, d, d, d / 2, RAISED);
    icon_draw(fb, ICON_SETTINGS, p->gear_cx - icon / 2, p->gear_cy - icon / 2, icon, NULL);
    if (target) ui_call_target(HOME_GEAR_TARGET, "Ajustes", p->gear_cx, p->gear_cy, d);
  }
  if (!p->call) return;
  ui_draw_phone_button(fb, p->call_cx, p->call_cy, p->call_d);
  if (p->call_label_y >= 0)
    draw_text(fb, F_SMALL, p->call_cx, p->call_label_y, HOME_CALL_LABEL, MUTED, ALIGN_CENTER);
  if (target) ui_call_target(HOME_CALL_TARGET, HOME_CALL_LABEL, p->call_cx, p->call_cy, p->call_d);
}

bool ui_home_settings_at(int x, int y) {
  home_plan_t p;
  home_plan(&p);
  if (!p.gear) return false;
  rect_t r = ui_call_rect(p.gear_cx, p.gear_cy, p.gear_d);
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

bool ui_home_call_at(int x, int y) {
  home_plan_t p;
  home_plan(&p);
  if (!p.call) return false;
  rect_t r = ui_call_rect(p.call_cx, p.call_cy, p.call_d);
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static void draw_agent_area(uint16_t *fb, const home_plan_t *p, const agent_t *a, bool done,
                            const agent_pose_t *pose) {
  if (p->k > 0) ui_draw_avatar(fb, a, p->ax, p->ay, p->k, pose);
  else draw_agent(fb, a, p->ax, p->ay, p->as, pose);
  (void)done;  // "terminou" do escolhido vai na legenda, em verde, e não por cima do rosto
  if (pose && pose->active && !pose->writing) {  // pensando: três pontos que acendem em sequência, acima da cabeça
    int x0 = p->ax + p->as - 14, y0 = p->ay - 22;
    for (int i = 0; i < 3; i++) {
      int lit = ((int)(pose->t * 4) % 3) == i;
      round_rect(fb, x0 + i * 11, y0 - (lit ? 2 : 0), 7, 7, 3, lit ? INK : MUTED);
    }
  }
}

void ui_draw_home_agent(uint16_t *fb, const agent_t *a, bool done, const agent_pose_t *pose, int *y0, int *y1) {
  home_plan_t p;
  home_plan(&p);
  // Um chapéu alto passa do topo da área (e o corpo flutua até 4% acima): a faixa limpa sobe até ele, e a barra de
  // status que ela cobrir é desenhada de novo, por cima, como na tela inteira.
  float left, top, right, bottom;
  agent_overhang(a, &left, &top, &right, &bottom);
  int from = p.ay - (int)ceilf((top + 0.05f) * p.as), agent_top = p.ay - 28, to = p.ay + p.as + 6;
  if (p.k > 1) to = p.ay + p.as + p.as / 10;  // a sombra e o flutuar crescem com o passo
  if (from > agent_top) from = agent_top;
  if (p.info) {  // com relógio, só a coluna do agente: a hora fica em cima, e o texto ao lado
    if (from < p.clear_top) from = p.clear_top;
    rect(fb, p.clear_x0, from, p.clear_x1 - p.clear_x0, to - from, BG);
    *y0 = sy(from), *y1 = sy(to);
    draw_agent_area(fb, &p, a, done, pose);
    return;
  }
  if (from < p.status_y - 6) from = p.status_y - 6;
  if (p.clear_x1 < UW) {  // na deitada, só a coluna do agente: o texto fica ao lado, nas mesmas linhas
    if (from < p.status_y + STATUS_H + 2) from = p.status_y + STATUS_H + 2;
    rect(fb, 0, from, p.clear_x1, to - from, BG);
    *y0 = sy(from), *y1 = sy(to);
  } else {
    clear_rows(fb, from, to, y0, y1);
  }
  draw_agent_area(fb, &p, a, done, pose);
  if (p.clear_x1 >= UW) draw_call_button(fb, &p, false);  // as linhas limpas passam por ele
  if (from < p.status_y + STATUS_H) draw_status(fb, p.status_y, status.clock, NULL);
}

int ui_home_band_top(void) {
  home_plan_t p;
  home_plan(&p);
  if (p.info) return sy(p.clear_top);  // com relógio, a hora fica parada: o agente e o texto mudam
  return sy(p.status_y + STATUS_H);
}

// O alvo da hora grande: a hora mais larga ("00:00"), com pelo menos 7 mm de altura.
static rect_t clock_target(const home_plan_t *p) {
  int w = ui_big_width("00:00", p->clock_cell), h = clock_height(p->clock_cell), y, th;
  ui_touch_band(p->clock_y, h, HOME_CLOCK_ROOM, &y, &th);
  if (p->clock_left && y < 0) y = 0;  // na deitada, desce do topo da tela, e não passa da hora para baixo à toa
  if (p->clock_left && th < screen_touch_min_ceil()) th = screen_touch_min_ceil();
  if (p->clock_left && y + th > p->clock_y + h) y = p->clock_y + h - th < 0 ? 0 : p->clock_y + h - th;
  int x = p->clock_left ? p->clock_x : p->clock_x - w / 2;
  return (rect_t){x, y, w, th};
}

// O alvo do cartão do lembrete: o cartão, crescido para cima e para baixo até os 7 mm (sem passar da metade do vão até
// o agente e os pontos). Só com o cartão (não na linha da deitada).
static bool reminders_target(const home_plan_t *p, rect_t *out) {
  if (!p->info || !p->reminders || p->rem_cards == 0) return false;
  int y, h;
  ui_touch_band(p->rem_y, p->rem_h, HOME_CARD_ROOM, &y, &h);
  *out = (rect_t){p->rem_x, y, p->rem_w, h};
  return true;
}

bool ui_home_reminders_at(int x, int y) {
  home_plan_t p;
  home_plan(&p);
  rect_t r;
  return reminders_target(&p, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

bool ui_home_clock_at(int x, int y) {
  if (!home_info.on) return x < 110 && y < 44;  // a hora pequena, no canto da barra de status
  home_plan_t p;
  home_plan(&p);
  rect_t r = clock_target(&p);
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

// Os pontos do carrossel, centrados em `cx`: um por agente, o escolhido mais largo e na cor dele; quem trabalha, em
// âmbar; quem terminou, em verde.
static void draw_dots(uint16_t *fb, int cx, int y, const agent_t *a, int index, int count, const uint8_t *marks) {
  if (count <= 1) return;
  int gap = count > 10 ? 9 : 12, w = (count - 1) * gap + 14;
  int x = cx - w / 2;
  for (int i = 0; i < count; i++) {
    if (i == index) {
      round_rect(fb, x, y, 14, 6, 3, agent_accent(a));
      x += 14 + gap - 6;
    } else {
      uint16_t c = !marks ? LINE : marks[i] == 1 ? WARN : marks[i] == 2 ? OK : LINE;
      round_rect(fb, x, y, 6, 6, 3, c);
      x += gap;
    }
  }
}

// `text` em até `max` linhas de `width` a partir de (x, y) (`x` é o centro, com ALIGN_CENTER); o que não couber
// termina em reticências na última.
static void draw_lines_fit(uint16_t *fb, const font_t *f, int x, int y, int width, const char *text, uint16_t color,
                           int max, text_align_t align) {
  enum { MAX = 4 };
  const char *starts[MAX + 1];
  int lens[MAX + 1];
  if (max > MAX) max = MAX;
  int n = ui_wrap(f, text, width, starts, lens, max + 1);
  char line[256];
  for (int i = 0; i < n && i < max; i++) {
    if (i == max - 1 && n > max) {
      ui_fit(f, starts[i], width, line, sizeof line);  // o resto do texto, cortado
    } else {
      int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
      memcpy(line, starts[i], len);
      line[len] = 0;
    }
    draw_text(fb, f, x, y + i * lh(f), line, color, align);
  }
}

// O cartão dos lembretes (só com um marcado): o ícone do app Lembretes e, ao lado, um lembrete em duas linhas (quando,
// menor, e o quê) ou, numa tela larga com mais de um, uma linha para cada (quando e o quê).
static void draw_reminder_card(uint16_t *fb, const home_plan_t *p) {
  const ui_home_info_t *h = &home_info;
  const int icon = 24;
  round_rect(fb, p->rem_x, p->rem_y, p->rem_w, p->rem_h, 10, RAISED);
  rect_t t;
  if (reminders_target(p, &t)) ui_target(1, "Lembretes", t.x, t.y, t.w, t.h);
  icon_draw(fb, ICON_REMINDERS, p->rem_x + 8, p->rem_y + (p->rem_h - icon) / 2, icon, NULL);
  int tx = p->rem_x + 8 + icon + 8, end = p->rem_x + p->rem_w - 10;
  char line[256];
  int n = h->reminder_count < p->rem_cards ? h->reminder_count : p->rem_cards;
  if (n >= 2) {
    int y = p->rem_y + (p->rem_h - n * lh(F_SMALL)) / 2, x = 0;
    for (int i = 0; i < n; i++) {  // o quê numa coluna só, depois do quando mais largo
      int w = text_w(F_SMALL, h->reminders[i].when);
      if (w > x) x = w;
    }
    x += tx + 8;
    for (int i = 0; i < n; i++, y += lh(F_SMALL)) {
      draw_text(fb, F_SMALL, tx, y, h->reminders[i].when, MUTED, ALIGN_LEFT);
      ui_fit(F_SMALL, h->reminders[i].text, end - x, line, sizeof line);
      draw_text(fb, F_SMALL, x, y, line, INK, ALIGN_LEFT);
    }
    return;
  }
  int ty = p->rem_y + (p->rem_h - lh(F_SMALL) - lh(F_BODY)) / 2;
  ui_fit(F_SMALL, h->reminders[0].when, end - tx, line, sizeof line);
  draw_text(fb, F_SMALL, tx, ty, line, MUTED, ALIGN_LEFT);
  ui_fit(F_BODY, h->reminders[0].text, end - tx, line, sizeof line);
  draw_text(fb, F_BODY, tx, ty + lh(F_SMALL), line, INK, ALIGN_LEFT);
}

static void draw_home_reminders(uint16_t *fb, const home_plan_t *p) {
  const ui_home_info_t *h = &home_info;
  if (p->rem_cards > 0) return draw_reminder_card(fb, p);
  // Uma linha só (a deitada): o ícone, quando e o quê.
  const int icon = lh(F_SMALL);
  icon_draw(fb, ICON_REMINDERS, p->rem_x, p->rem_y, icon, NULL);
  int x = p->rem_x + icon + 6, end = p->rem_x + p->rem_w;
  char line[256];
  ui_fit(F_SMALL, h->reminders[0].when, end - x, line, sizeof line);
  x += draw_text(fb, F_SMALL, x, p->rem_y, line, INK, ALIGN_LEFT) + 6;
  if (x >= end) return;
  ui_fit(F_SMALL, h->reminders[0].text, end - x, line, sizeof line);
  draw_text(fb, F_SMALL, x, p->rem_y, line, MUTED, ALIGN_LEFT);
}

static void draw_home_info(uint16_t *fb, const home_plan_t *p, const agent_t *a, int index, int count,
                           const uint8_t *marks, const char *caption, bool warn) {
  const ui_home_info_t *h = &home_info;
  // A hora grande; sem ela, no lugar, o motivo e como resolver.
  rect_t t = clock_target(p);
  if (h->clock[0]) {
    int w = ui_big_width(h->clock, p->clock_cell);
    ui_draw_big(fb, p->clock_left ? p->clock_x + w / 2 : p->clock_x, p->clock_y, p->clock_cell, h->clock, INK, RAISED);
  } else if (h->clock_why[0]) {
    int w = p->clock_left ? p->text_w : UW - 24, ch = clock_height(p->clock_cell);
    int lines = ui_count_lines(F_SMALL, h->clock_why, w, 2), y = p->clock_y + (ch - lines * lh(F_SMALL)) / 2;
    draw_lines_fit(fb, F_SMALL, p->clock_x, y, w, h->clock_why,
                   h->clock_warn ? WARN : MUTED, 2, p->clock_left ? ALIGN_LEFT : ALIGN_CENTER);
  }
  ui_target(0, "Relógio", t.x, t.y, t.w, t.h);
  // O nome e a legenda ao lado do agente (antes do "Ligar", quando há).
  char line[160];
  ui_fit(F_TITLE, a->name, p->text_w, line, sizeof line);
  draw_text(fb, F_TITLE, p->text_x, p->name_y, line, INK, ALIGN_LEFT);
  draw_call_button(fb, p, true);
  bool done = count > 0 && marks && marks[index] == 2;
  uint16_t color = warn ? WARN : done ? OK : MUTED;
  bool has_caption = caption && caption[0];
  if (has_caption && (!p->reminders || !warn || ui_count_lines(F_SMALL, caption, p->text_w, 8) <= p->caption_lines)) {
    // A legenda nas linhas dela, e o que não couber termina em reticências. Só um problema (âmbar) que não cabe toma o
    // lugar do lembrete: uma dica ou um estado longo não esconde o que está marcado.
    draw_lines_fit(fb, F_SMALL, p->text_x, p->caption_y, p->text_w, caption, color, p->caption_lines, ALIGN_LEFT);
    if (p->reminders) draw_home_reminders(fb, p);
  } else if (has_caption && p->rem_cards == 0) {  // na deitada, a legenda desce pela linha do lembrete
    int lines = (p->rem_y + p->rem_h - p->caption_y) / lh(F_SMALL);
    draw_lines_fit(fb, F_SMALL, p->text_x, p->caption_y, p->text_w, caption, color, lines, ALIGN_LEFT);
  } else if (has_caption) {  // a legenda longa vai para o lugar do lembrete, na largura dele
    int lines = ui_count_lines(F_SMALL, caption, p->rem_w, 2);
    int y = p->rem_y + (p->rem_h - lines * lh(F_SMALL)) / 2;
    draw_lines_fit(fb, F_SMALL, p->rem_x + p->rem_w / 2, y, p->rem_w, caption, color, 2, ALIGN_CENTER);
  } else if (p->reminders) {
    draw_home_reminders(fb, p);
  }
  draw_dots(fb, p->dots_cx, p->dots_y, a, index, count, marks);
  draw_status(fb, p->status_y, h->date, h->date_short);
}

void ui_draw_home(uint16_t *fb, const agent_t *a, int index, int count, const uint8_t *marks, const agent_pose_t *pose,
                  const char *caption, bool warn) {
  home_plan_t p;
  home_plan(&p);
  clear(fb);
  draw_agent_area(fb, &p, a, count > 0 && marks && marks[index] == 2, pose);
  if (p.info) return draw_home_info(fb, &p, a, index, count, marks, caption, warn);
  char line[160];
  int left, right;
  // O nome e a legenda na coluna do meio, entre os botões dos cantos (e, na redonda, dentro da corda).
  screen_band(p.name_y, p.name_y + lh(F_TITLE), 10, &left, &right);
  if (WIDE || right - left > p.text_w) left = p.text_x, right = p.text_x + p.text_w;
  ui_fit(F_TITLE, a->name, right - left, line, sizeof line);
  draw_text(fb, F_TITLE, p.text_cx, p.name_y, line, INK, ALIGN_CENTER);
  if (caption && caption[0]) {
    bool done = count > 0 && marks && marks[index] == 2;
    uint16_t color = warn ? WARN : done ? OK : MUTED;
    int width = p.text_w;
    if (!WIDE) {
      screen_band(p.caption_y, p.caption_y + p.caption_lines * lh(F_SMALL), 10, &left, &right);
      if (right - left < width) width = right - left;
    }
    ui_draw_wrapped_center(fb, F_SMALL, p.text_cx, p.caption_y, width, caption, color, p.caption_lines);
  }
  draw_dots(fb, p.dots_cx ? p.dots_cx : p.text_cx, p.dots_y, a, index, count, marks);
  draw_status(fb, p.status_y, status.clock, NULL);
  draw_call_button(fb, &p, true);
}

// ---- A resposta e a figurinha ---------------------------------------------------------------------------------------

#define REPLY_LINES 32

// O rosto pequeno da resposta: na deitada, menor, para o texto ter mais linhas.
#define REPLY_FACE (WIDE ? 28 : 40)
#define REPLY_TEXT_X (WIDE ? 46 : 66)

int ui_draw_reply(uint16_t *fb, const agent_t *a, const agent_pose_t *face, const char *subtitle, bool warn,
                  const char *text, int page, const char *hint) {
  clear(fb);
  ui_draw_reply_face(fb, a, face);
  char line[160];
  const int tx = REPLY_TEXT_X, top = WIDE ? 46 : 66, bottom = UH - 28, hint_y = UH - 20;
  ui_fit(F_TITLE, a->name, UW - tx - 24, line, sizeof line);
  draw_text(fb, F_TITLE, tx, WIDE ? 2 : 16, line, INK, ALIGN_LEFT);
  if (subtitle) {
    ui_fit(F_SMALL, subtitle, UW - tx - 10, line, sizeof line);
    draw_text(fb, F_SMALL, tx, WIDE ? 26 : 40, line, warn ? WARN : MUTED, ALIGN_LEFT);
  }
  BIG_STATIC static const char *starts[REPLY_LINES * 8];
  BIG_STATIC static int lens[REPLY_LINES * 8];
  int n = ui_wrap(F_BODY, text ? text : "", UW - 2 * 14, starts, lens, REPLY_LINES * 8);
  int per = (bottom - top) / lh(F_BODY);
  int pages = n ? (n + per - 1) / per : 1;
  if (page >= pages) page = pages - 1;
  for (int i = 0; i < per && page * per + i < n; i++) {
    int k = page * per + i, len = lens[k] < (int)sizeof line - 1 ? lens[k] : (int)sizeof line - 1;
    memcpy(line, starts[k], len);
    line[len] = 0;
    draw_text(fb, F_BODY, 14, top + i * lh(F_BODY), line, INK, ALIGN_LEFT);
  }
  if (hint) draw_text(fb, F_SMALL, 14, hint_y, hint, FAINT, ALIGN_LEFT);
  if (pages > 1) {
    snprintf(line, sizeof line, "%d/%d", page + 1, pages);
    draw_text(fb, F_SMALL, UW - 14, hint_y, line, FAINT, ALIGN_RIGHT);
  }
  ui_draw_wifi_badge(fb);
  return pages;
}

void ui_draw_reply_face(uint16_t *fb, const agent_t *a, const agent_pose_t *pose) {
  const int s = REPLY_FACE, x = WIDE ? 8 : 14, y = WIDE ? 8 : 16;
  rect(fb, 0, 0, x + s + 8, y + s + 6, BG);
  draw_agent(fb, a, x, y, s, pose);
}

// O quadrado da figurinha: no alto da tela (o nome e a legenda embaixo), ou à esquerda na deitada.
#define STICKER_SIDE (WIDE ? UH - 6 : UH - 68)
#define STICKER_X (WIDE ? 6 : (UW - STICKER_SIDE) / 2)
#define STICKER_Y (WIDE ? 3 : 0)

void ui_draw_sticker_frame(uint16_t *fb, const agent_t *a, const char *mood, float t, int *y1) {
  const int side = STICKER_SIDE;
  if (WIDE) {
    *y1 = screen()->h;
    rect(fb, 0, 0, STICKER_X + side + 2, UH, BG);
  } else {
    *y1 = sy(side);  // do alto do painel até o fim da figurinha
    fill_rect(fb, 0, 0, screen()->w, *y1, BG);
  }
  sticker_draw(fb, a, mood, t, sx(STICKER_X), sy(STICKER_Y), su(side));
  ui_draw_wifi_badge(fb);
}

void ui_draw_sticker(uint16_t *fb, const agent_t *a, const char *mood, float t, const char *caption, const char *hint) {
  clear(fb);
  int y1;
  ui_draw_sticker_frame(fb, a, mood, t, &y1);
  char line[160];
  const int side = STICKER_SIDE;
  if (WIDE) {  // o nome, a legenda e a dica ao lado da figurinha
    int x = STICKER_X + side + 8, w = UW - 6 - x, cx = x + w / 2, y = 30;
    ui_fit(F_TITLE, a->name, w, line, sizeof line);
    draw_text(fb, F_TITLE, cx, y, line, INK, ALIGN_CENTER);
    y += lh(F_TITLE) + 4;
    ui_draw_wrapped_center(fb, F_SMALL, cx, y, w, caption, MUTED, 2);
    if (hint) ui_draw_wrapped_center(fb, F_SMALL, cx, UH - 2 * lh(F_SMALL) - 2, w, hint, FAINT, 2);
    return;
  }
  ui_fit(F_TITLE, a->name, UW - 20, line, sizeof line);
  draw_text(fb, F_TITLE, UW / 2, side + 2, line, INK, ALIGN_CENTER);
  ui_fit(F_SMALL, caption, UW - 20, line, sizeof line);
  draw_text(fb, F_SMALL, UW / 2, side + 28, line, MUTED, ALIGN_CENTER);
  if (hint) draw_text(fb, F_SMALL, UW / 2, UH - 20, hint, FAINT, ALIGN_CENTER);
}

void fill_round_bar(uint16_t *fb, int percent) {
  int y = WIDE ? UH / 2 + 32 : UH - 80;
  round_rect(fb, 30, y, UW - 60, 10, 5, LINE);
  round_rect(fb, 30, y, (UW - 60) * (percent < 3 ? 3 : percent) / 100, 10, 5, AGENT);
}

void ui_draw_update_offer(uint16_t *fb, const char *title, const char *detail, const char *current) {
  clear(fb);
  int mid = WIDE ? UH / 2 + 6 : UH / 2;
  draw_text(fb, F_TITLE, UW / 2, mid - 50, title, INK, ALIGN_CENTER);
  char line[160];
  ui_fit(F_SMALL, detail, UW - 30, line, sizeof line);
  draw_text(fb, F_SMALL, UW / 2, mid - 16, line, MUTED, ALIGN_CENTER);
  char now[48];
  snprintf(now, sizeof now, "Agora: %s", current);
  draw_text(fb, F_SMALL, UW / 2, mid + 8, now, FAINT, ALIGN_CENTER);
  draw_text(fb, F_SMALL, UW / 2, WIDE ? UH - 20 : UH - 40, HINT_UPDATE, FAINT, ALIGN_CENTER);
}

// ---- Pedidos que esperam a pessoa ----------------------------------------------------------------------------------
// O desenho segue o app: o cabeçalho e o botão de aceitar levam o degradê do agente que pede. Embaixo do título cabe um
// só tipo de bloco (as opções, o `body` paginado, a mudança de aparência, a proposta de agente, o resumo em linhas ou
// só o motivo). O plano de onde cada coisa fica é calculado num lugar (dec_plan) e serve ao desenho, às páginas e ao
// toque: o que a pessoa vê é o que as páginas contam. Na deitada o título vai no cabeçalho, numa linha, e o bloco
// ganha a largura toda; as opções ficam em duas colunas.

#define DEC_BODY_MAX 1210  // um `body` tem até 1200 caracteres: no pior caso, uma linha por caractere
#define DEC_MINI_MAX 64

// As medidas do cartão nesta tela.
typedef struct {
  int hdr_x, hdr_y, hdr_w, hdr_h;
  int top;            // onde começa o texto debaixo do cabeçalho
  int text_x, text_w; // o texto solto
  int card_x, card_w; // os cartões (o bloco, o porquê)
  int btn_y, btn_h;   // os botões de baixo
  int block_end;      // até onde vai o bloco quando há botões
  int opt_end;        // até onde vão as opções (no lugar dos botões)
  int opt_cols;
  int hint_y;
  bool title_in_hdr;  // deitada: o título é a primeira linha do cabeçalho
} dec_geom_t;

static dec_geom_t dec_geom(void) {
  if (WIDE) {
    int btn_h = 28, hint_y = UH - 16, btn_y = hint_y - 2 - btn_h;
    return (dec_geom_t){4, 2, UW - 8, 34, 40, 10, UW - 20, 6, UW - 12, btn_y, btn_h, btn_y - 4, hint_y - 2, 2,
                        hint_y, true};
  }
  int btn_y = UH - 64;
  return (dec_geom_t){8, 4, UW - 16, 40, 50, 14, UW - 28, 10, UW - 20, btn_y, 34, btn_y - 6, UH - 26, 1, UH - 22,
                      false};
}

typedef enum { BLK_NONE, BLK_BODY, BLK_PROPOSAL, BLK_CHANGE, BLK_LINES, BLK_OPTIONS } dec_block_t;
typedef struct {
  dec_geom_t g;
  int title_y, title_n;  // o título debaixo do cabeçalho (0 linhas: ele está no cabeçalho)
  int where_y, where_n;
  int why_y, why_n;      // o motivo de ser no app (cartão com a barra âmbar)
  const font_t *why_font;  // a letra dele
  int detail_y, detail_n;
  dec_block_t block;
  int by, bh;            // o cartão do bloco (as opções: de by até opt_end)
  int per_page, pages;   // BLK_BODY
  int body_n;            // BLK_BODY: as linhas do `body` já quebradas, em dec_starts/dec_lens
  int opt_h, opt_w;      // BLK_OPTIONS: o tamanho de cada botão
} dec_plan_t;

BIG_STATIC static const char *dec_starts[DEC_BODY_MAX];
BIG_STATIC static int dec_lens[DEC_BODY_MAX];

// As opções em `cols` colunas a partir de `y` até `end`: o tamanho de cada botão (de até 34 de altura).
static void option_grid(const dec_geom_t *g, int n, int y, int end, int *w, int *h) {
  int cols = n < g->opt_cols ? n : g->opt_cols, rows = (n + cols - 1) / cols;
  *w = (UW - 24 - (cols - 1) * 6) / cols;
  *h = (end - y - (rows - 1) * 4) / rows;
  if (*h > 34) *h = 34;
}

// O canto do botão da opção `i`.
static void option_at(const dec_geom_t *g, int n, int by, int w, int h, int i, int *x, int *y) {
  int cols = n < g->opt_cols ? n : g->opt_cols;
  *x = 12 + (i % cols) * (w + 6);
  *y = by + (i / cols) * (h + 4);
}

static void dec_plan(const ui_decision_t *d, dec_plan_t *p) {
  const link_decision_t *x = d->x;
  memset(p, 0, sizeof *p);
  p->g = dec_geom();
  const dec_geom_t *g = &p->g;
  bool decide = !x || x->mode == LINK_DEC_DECIDE;
  bool options = x && x->option_count >= 2;
  bool body = x && x->body[0];
  bool change = x && x->has_look && x->has_look_from;
  bool proposal = x && x->has_look;
  bool lines = x && x->line_count > 0;
  bool plain = !options && !body && !proposal && !lines;
  int y = g->top;
  // Na deitada o título fica no cabeçalho; só sem bloco, e se não couber numa linha, ele vem inteiro aqui embaixo.
  // Num aviso (só abrir no app, só recusar) o porquê ocupa esse lugar: o título fica no cabeçalho.
  if (!g->title_in_hdr || (plain && decide && text_w(F_BODY, d->title) > g->hdr_w - 42)) {
    p->title_y = y;
    p->title_n = ui_count_lines(F_BODY, d->title, g->text_w, plain ? 3 : 2);
    y += p->title_n * lh(F_BODY) + 3;
  }
  if (x && x->where[0] && !(g->title_in_hdr && !plain)) {
    p->where_y = y;
    p->where_n = ui_count_lines(F_SMALL, x->where, g->text_w, 2);
    y += p->where_n * lh(F_SMALL) + 3;
  }
  if (!decide && x->why_app[0]) {
    p->why_y = y;
    p->why_font = g->title_in_hdr ? F_SMALL : F_BODY;  // na deitada, letra pequena: cabe o porquê inteiro
    int room = (g->block_end - y - 8) / lh(p->why_font);
    p->why_n = ui_count_lines(p->why_font, x->why_app, g->text_w - 16, room < 3 ? (room < 1 ? 1 : room) : 3);
    y += p->why_n * lh(p->why_font) + 12;
  }
  int end = options ? g->opt_end : g->block_end;
  if (options) {
    p->block = BLK_OPTIONS;
    int n = x->option_count, cols = n < g->opt_cols ? n : g->opt_cols, rows = (n + cols - 1) / cols;
    // Uma linha do porquê, se sobrar lugar para os botões com a altura cheia.
    if (d->detail && d->detail[0] && end - (y + lh(F_SMALL)) >= rows * 30 + (rows - 1) * 4) {
      p->detail_y = y;
      p->detail_n = 1;
      y += lh(F_SMALL) + 4;
    }
    p->by = y;
    option_grid(g, n, y, end, &p->opt_w, &p->opt_h);
  } else if (body && (decide || end - y >= 2 * lh(F_SMALL) + 10 + 12)) {
    p->block = BLK_BODY;
    int n = p->body_n = ui_wrap(F_SMALL, x->body, g->card_w - 30, dec_starts, dec_lens, DEC_BODY_MAX);
    // O porquê (uma linha) só entra se o texto ainda couber numa página com ele: não custa páginas a quem lê.
    int with_detail = (end - (y + lh(F_SMALL) + 3) - 10) / lh(F_SMALL);
    if (d->detail && d->detail[0] && decide && n <= with_detail) {
      p->detail_y = y;
      p->detail_n = 1;
      y += lh(F_SMALL) + 3;
    }
    p->by = y;
    p->bh = end - y;
    p->per_page = (p->bh - 10) / lh(F_SMALL);
    if (p->per_page < 1) p->per_page = 1;
    p->pages = n ? (n + p->per_page - 1) / p->per_page : 1;
  } else if (proposal) {
    p->block = change ? BLK_CHANGE : BLK_PROPOSAL;
    p->by = y;
    p->bh = end - y;
  } else if (lines) {
    p->block = BLK_LINES;
    p->by = y;
    int rows = x->line_count, room = (end - y - 10) / lh(F_SMALL);
    if (rows > room) rows = room > 1 ? room : 1;
    p->bh = 10 + rows * lh(F_SMALL);
    y += p->bh + 4;
  }
  if (p->block == BLK_LINES || plain) {  // o resto da tela é o porquê
    p->detail_y = y;
    p->detail_n = d->detail && d->detail[0] ? (end - y) / lh(F_SMALL) : 0;
    if (p->detail_n < 0) p->detail_n = 0;
  }
  if (p->pages < 1) p->pages = 1;
}

int ui_decision_pages(const ui_decision_t *d) {
  dec_plan_t p;
  dec_plan(d, &p);
  return p.pages;
}

// Os botões: dois (recusar à esquerda, aceitar à direita) ou um só, de ponta a ponta.
static void dec_buttons(const ui_decision_t *d, bool *two, bool *accept_only) {
  link_dec_mode_t mode = d->x ? d->x->mode : LINK_DEC_DECIDE;
  *two = mode == LINK_DEC_DECIDE;
  *accept_only = mode == LINK_DEC_OPEN_APP;
}

// Os alvos dos pedidos e das respostas rápidas: o tipo no byte de baixo e a opção acima.
#define HIT_ID(kind, i) ((kind) | ((i) << 8))

ui_decision_hit_t ui_decision_hit(const ui_decision_t *d, int x, int y, int *option) {
  (void)d;  // o toque é conferido nos alvos que o desenho deste pedido deixou
  int id = ui_target_at(x, y);
  if (id < 0) return DEC_HIT_NONE;
  if ((id & 255) == DEC_HIT_OPTION) *option = id >> 8;
  return (ui_decision_hit_t)(id & 255);
}

// Uma seta para a direita (antes → depois), com o centro em (cx, cy).
static void draw_arrow(uint16_t *fb, int cx, int cy, uint16_t c) {
  rect(fb, cx - 12, cy - 1, 18, 3, c);
  for (int i = 0; i < 7; i++) rect(fb, cx + 3 + i, cy - 7 + i, 1, 15 - 2 * i, c);
}

static const char *dec_hint(const ui_decision_t *d, const dec_plan_t *p) {
  link_dec_mode_t mode = d->x ? d->x->mode : LINK_DEC_DECIDE;
  bool plus = board()->plus;
  if (p->block == BLK_OPTIONS) return plus ? "PLUS troca · BOOT escolhe" : "Toque numa opção · segure e fale";
  if (mode == LINK_DEC_OPEN_APP) return plus ? "BOOT entendi · segure e fale" : "Toque em Entendi · segure e fale";
  if (mode == LINK_DEC_REFUSE_ONLY) return plus ? "BOOT recusa · segure e fale" : "Toque em Recusar · segure e fale";
  if (p->block == BLK_BODY && p->pages > 1) {
    if (d->locked) return plus ? "BOOT avança · PLUS recusa" : "Toque no texto p/ avançar";
    return plus ? "BOOT aceita · PLUS recusa" : "Toque aceita ou recusa";
  }
  return HINT_DECISION;
}

// Cabeçalho dos pedidos: o degradê do agente, o rosto num ladrilho escuro (o corpo tem a mesma cor da faixa) e duas
// linhas: `first` (o nome; na deitada, o título do pedido) e, embaixo, `second` ("Precisa de você"), com o selo de
// risco à direita.
static void dec_header(uint16_t *fb, const dec_geom_t *g, const agent_t *who, const char *first, const char *second,
                       bool risk_high, uint32_t top, uint32_t bottom) {
  char line[160];
  uint16_t on = ui_on_gradient(top, bottom);
  const int x = g->hdr_x, y = g->hdr_y, right = g->hdr_x + g->hdr_w;
  ui_round_grad(fb, x, y, g->hdr_w, g->hdr_h, 12, top, bottom);
  int tile = WIDE ? 26 : 32, tx = x + 5, text_x = tx + tile + 7;
  round_rect(fb, tx, y + (g->hdr_h - tile) / 2, tile, tile, tile * 9 / 32, BG);
  draw_agent(fb, who, tx + 3, y + (g->hdr_h - tile) / 2 + 3, tile - 6, NULL);
  int badge = risk_high ? text_w(F_SMALL, "Risco alto") + 14 : 0;
  ui_fit(F_BODY, first, right - text_x - 28, line, sizeof line);
  draw_text(fb, F_BODY, text_x, y + 2, line, on, ALIGN_LEFT);
  int sub_y = y + g->hdr_h - 19;
  ui_fit(F_SMALL, second, right - text_x - (badge ? badge + 10 : 6), line, sizeof line);
  draw_text(fb, F_SMALL, text_x, sub_y, line, on, ALIGN_LEFT);
  if (risk_high) {
    int w = badge, bx = right - 6;
    // Um selo discreto: fundo vinho e texto vermelho claro (claro de ver, sem gritar).
    round_rect(fb, bx - w, sub_y, w, 17, 8, BG);
    round_rect(fb, bx + 1 - w, sub_y + 1, w - 2, 15, 7, rgb565(0x3a, 0x16, 0x14));
    draw_text(fb, F_SMALL, bx - w / 2, sub_y, "Risco alto", rgb565(0xff, 0x8a, 0x78), ALIGN_CENTER);
  }
}

// Os botões de baixo dos pedidos (recusar e aceitar, ou um só). O alvo de cada um vai do botão até o pé da tela.
static void dec_draw_buttons(uint16_t *fb, const dec_geom_t *g, const char *no, const char *yes, bool locked,
                             bool two, bool accept_only, int no_id, int yes_id, uint32_t top, uint32_t bottom) {
  char line[160];
  uint16_t on = ui_on_gradient(top, bottom);
  const int y = g->btn_y, h = g->btn_h, half = (UW - 32) / 2, ty = y + (h - lh(F_BODY)) / 2 + 1;
  const int hit_y = y - 4, hit_h = UH - hit_y;
  if (two) {
    round_rect(fb, 12, y, half, h, 10, LINE);
    ui_fit(F_BODY, no, half - 8, line, sizeof line);
    draw_text(fb, F_BODY, 12 + half / 2, ty, line, INK, ALIGN_CENTER);
    ui_target(no_id, no, 0, hit_y, UW / 2, hit_h);
    int yx = 12 + half + 8;
    if (locked) {  // ainda há o que ler: o aceitar espera, e a tela diz por quê
      round_rect(fb, yx, y, half, h, 10, LINE);
      draw_text(fb, F_SMALL, yx + half / 2, y + (h - lh(F_SMALL)) / 2 + 1, "Leia até o fim", FAINT, ALIGN_CENTER);
    } else {
      ui_round_grad(fb, yx, y, half, h, 10, top, bottom);
      ui_fit(F_BODY, yes, half - 8, line, sizeof line);
      draw_text(fb, F_BODY, yx + half / 2, ty, line, on, ALIGN_CENTER);
    }
    ui_target(yes_id, yes, UW / 2, hit_y, UW - UW / 2, hit_h);
  } else if (accept_only) {
    ui_round_grad(fb, 12, y, UW - 24, h, 10, top, bottom);
    draw_text(fb, F_BODY, UW / 2, ty, yes, on, ALIGN_CENTER);
    ui_target(yes_id, yes, 0, hit_y, UW, hit_h);
  } else {
    round_rect(fb, 12, y, UW - 24, h, 10, LINE);
    ui_fit(F_BODY, no, UW - 40, line, sizeof line);
    draw_text(fb, F_BODY, UW / 2, ty, line, INK, ALIGN_CENTER);
    ui_target(no_id, no, 0, hit_y, UW, hit_h);
  }
}

// As opções empilhadas (ou em duas colunas, na deitada); a realçada leva o degradê do agente. O alvo de cada uma cobre
// a fileira inteira (empilhadas) ou a célula dela.
static void draw_options(uint16_t *fb, const dec_geom_t *g, const char (*labels)[40], int n, int by, int w, int h,
                         int selected, int kind, uint32_t top, uint32_t bottom) {
  char line[160];
  uint16_t on = ui_on_gradient(top, bottom);
  int cols = n < g->opt_cols ? n : g->opt_cols;
  for (int i = 0; i < n; i++) {
    int x, y;
    option_at(g, n, by, w, h, i, &x, &y);
    if (i == selected) ui_round_grad(fb, x, y, w, h, 10, top, bottom);
    else round_rect(fb, x, y, w, h, 10, LINE);
    ui_fit(F_BODY, labels[i], w - 20, line, sizeof line);
    draw_text(fb, F_BODY, x + w / 2, y + (h - lh(F_BODY)) / 2 + 1, line, i == selected ? on : INK, ALIGN_CENTER);
    if (cols == 1) ui_target(HIT_ID(kind, i), labels[i], 0, y - 2, UW, h + 4);
    else ui_target(HIT_ID(kind, i), labels[i], x - 3, y - 2, w + 6, h + 4);
  }
}

void ui_draw_decision(uint16_t *fb, const ui_decision_t *d) {
  const link_decision_t *x = d->x;
  dec_plan_t p;
  dec_plan(d, &p);
  const dec_geom_t *g = &p.g;
  clear(fb);
  char line[160];
  uint32_t top, bottom;
  agent_rgb(d->who, &top, &bottom);
  if (g->title_in_hdr) {
    snprintf(line, sizeof line, "%s · Precisa de você", d->who->name);
    dec_header(fb, g, d->who, p.title_n ? "Precisa de você" : d->title, p.title_n ? d->who->name : line,
               x && x->risk_high, top, bottom);
  } else {
    dec_header(fb, g, d->who, d->who->name, "Precisa de você", x && x->risk_high, top, bottom);
  }

  if (p.title_n) ui_draw_wrapped(fb, F_BODY, g->text_x, p.title_y, g->text_w, d->title, INK, p.title_n);
  if (p.where_n) ui_draw_wrapped(fb, F_SMALL, g->text_x, p.where_y, g->text_w, x->where, INK, p.where_n);
  if (p.why_n) {  // por que isto fica no app: o cartão com a barra âmbar
    int h = p.why_n * lh(p.why_font) + 8;
    round_rect(fb, g->card_x, p.why_y, g->card_w, h, 8, RAISED);
    rect(fb, g->card_x, p.why_y + 6, 3, h - 12, WARN);
    ui_draw_wrapped(fb, p.why_font, g->card_x + 10, p.why_y + 4, g->text_w - 16, x->why_app, INK, p.why_n);
  }
  if (p.detail_n) ui_draw_wrapped(fb, F_SMALL, g->text_x, p.detail_y, g->text_w, d->detail, MUTED, p.detail_n);

  const int cx = g->card_x, cw = g->card_w, mid = cx + cw / 2;
  switch (p.block) {
    case BLK_BODY: {
      round_rect(fb, cx, p.by, cw, p.bh, 10, RAISED);
      int n = p.body_n;
      int page = d->page < p.pages ? d->page : p.pages - 1;
      for (int i = 0; i < p.per_page && page * p.per_page + i < n; i++) {
        int k = page * p.per_page + i, len = dec_lens[k] < (int)sizeof line - 1 ? dec_lens[k] : (int)sizeof line - 1;
        memcpy(line, dec_starts[k], len);
        line[len] = 0;
        draw_text(fb, F_SMALL, cx + 8, p.by + 5 + i * lh(F_SMALL), line, INK, ALIGN_LEFT);
      }
      if (p.pages > 1) {  // a barra de progresso: onde está esta página entre todas
        int track = p.bh - 16, thumb = track / p.pages < 6 ? 6 : track / p.pages;
        round_rect(fb, cx + cw - 8, p.by + 8, 3, track, 1, LINE);
        round_rect(fb, cx + cw - 8, p.by + 8 + (track - thumb) * page / (p.pages - 1), 3, thumb, 1, AGENT);
      }
      ui_target(DEC_HIT_TEXT, "texto", 0, p.by, UW, p.bh);
      break;
    }
    case BLK_PROPOSAL: {
      // O cartão como no app: a miniatura e, ao lado, as linhas do servidor (@handle · papel, Pensa com…, canais).
      round_rect(fb, cx, p.by, cw, p.bh, 12, RAISED);
      int s = p.bh - 16 > 52 ? 52 : p.bh - 16;
      if (s < 40 && p.bh - 8 >= 40) s = 40;
      // A caixa da miniatura cobre o corpo e o que o acessório passa dele.
      ui_draw_mini(fb, &x->look, cx + 4, p.by + 4, s + 16, p.bh - 8, s, NULL);
      int tx = cx + 4 + s + 16 + 6, tw = cx + cw - 2 - tx, ty = p.by + 6, rows = (p.bh - 10) / lh(F_SMALL);
      // Cabendo tudo, cada linha quebra como precisar; senão, uma linha só cada uma (com reticências).
      int need = 0;
      for (int i = 0; i < x->line_count; i++) need += ui_count_lines(F_SMALL, x->lines[i], tw, 3);
      for (int i = 0; i < x->line_count && ty + lh(F_SMALL) <= p.by + p.bh - 4; i++) {
        uint16_t color = i == 0 ? INK : MUTED;
        if (need <= rows) {
          ty += ui_draw_wrapped(fb, F_SMALL, tx, ty, tw, x->lines[i], color, 3) * lh(F_SMALL);
        } else {
          ui_fit(F_SMALL, x->lines[i], tw, line, sizeof line);
          draw_text(fb, F_SMALL, tx, ty, line, color, ALIGN_LEFT);
          ty += lh(F_SMALL);
        }
      }
      break;
    }
    case BLK_CHANGE: {
      // Antes → depois, lado a lado, com a legenda embaixo de cada uma.
      round_rect(fb, cx, p.by, cw, p.bh, 12, RAISED);
      int bw = 80, gap = 36, bh = p.bh - 8 - lh(F_SMALL) - 2, y = p.by + 4;
      int x0 = mid - gap / 2 - bw, x1 = mid + gap / 2;
      ui_draw_mini(fb, &x->look_from, x0, y, bw, bh, DEC_MINI_MAX, NULL);
      ui_draw_mini(fb, &x->look, x1, y, bw, bh, DEC_MINI_MAX, NULL);
      draw_arrow(fb, mid, y + bh / 2, MUTED);
      int ly = y + bh + 1;
      draw_text(fb, F_SMALL, x0 + bw / 2, ly, "Antes", FAINT, ALIGN_CENTER);
      draw_text(fb, F_SMALL, x1 + bw / 2, ly, "Depois", INK, ALIGN_CENTER);
      break;
    }
    case BLK_LINES: {
      round_rect(fb, cx, p.by, cw, p.bh, 10, RAISED);
      for (int i = 0; i < x->line_count && 5 + (i + 1) * lh(F_SMALL) <= p.bh; i++) {
        ui_fit(F_SMALL, x->lines[i], g->text_w - 8, line, sizeof line);
        draw_text(fb, F_SMALL, cx + 8, p.by + 5 + i * lh(F_SMALL), line, i == 0 ? INK : MUTED, ALIGN_LEFT);
      }
      break;
    }
    case BLK_OPTIONS:
      // De 2 a 4 botões; o realçado leva o degradê do agente (BOOT confirma, PLUS troca).
      draw_options(fb, g, x->options, x->option_count, p.by, p.opt_w, p.opt_h, d->selected, DEC_HIT_OPTION, top,
                   bottom);
      break;
    case BLK_NONE:
      break;
  }

  if (p.block != BLK_OPTIONS) {
    bool two, accept_only;
    dec_buttons(d, &two, &accept_only);
    dec_draw_buttons(fb, g, d->no, accept_only ? "Entendi" : d->yes, d->locked, two, accept_only, DEC_HIT_NO,
                     DEC_HIT_YES, top, bottom);
  }
  bool shown_status = d->status && d->status[0], paged = p.block == BLK_BODY && p.pages > 1;
  char hint[160];  // na deitada a dica é cortada na largura; nas outras ela sempre coube
  const char *said = shown_status ? d->status : dec_hint(d, &p);
  if (WIDE) ui_fit(F_SMALL, said, paged ? UW - 60 : UW - 16, hint, sizeof hint);
  else strlcpy(hint, said, sizeof hint);
  draw_text(fb, F_SMALL, paged ? 14 : UW / 2, g->hint_y, hint, shown_status ? (d->warn ? WARN : MUTED) : FAINT,
            paged ? ALIGN_LEFT : ALIGN_CENTER);
  if (paged) {  // 1/N: a página do `body`
    snprintf(line, sizeof line, "%d/%d", (d->page < p.pages ? d->page : p.pages - 1) + 1, p.pages);
    draw_text(fb, F_SMALL, UW - 14, g->hint_y, line, INK, ALIGN_RIGHT);
  }
  if (!WIDE) ui_draw_wifi_badge(fb);
}

// ---- Respostas rápidas ---------------------------------------------------------------------------------------------
// Várias perguntas de escolha, uma por tela, com o cabeçalho dos pedidos (a cor de quem pergunta). Uma barra em
// segmentos diz em qual está; a última tela confere o que foi escolhido antes de mandar tudo de uma vez. O plano
// (qk_plan) serve ao desenho e ao toque, como o dos pedidos.

#define QK_OPT_MIN 28  // o botão de opção mais baixo que ainda é um alvo bom de toque

typedef struct {
  dec_geom_t g;
  int bar_y, top;   // a barra das etapas, logo abaixo do cabeçalho, e onde começa a pergunta
  bool review;      // a conferência: todas respondidas
  int title_n;      // linhas da pergunta (ou do título, na conferência)
  int by, opt_h, opt_w, n;  // as opções: a partir de `by`, `n` botões de opt_w × opt_h
  int rows_y, row_h, rows;  // a conferência: uma linha por pergunta
} qk_plan_t;

static void qk_plan(const ui_quick_t *q, qk_plan_t *p) {
  const link_decision_t *x = q->x;
  memset(p, 0, sizeof *p);
  p->g = dec_geom();
  const dec_geom_t *g = &p->g;
  p->g.title_in_hdr = false;  // nas respostas rápidas o cabeçalho diz quem pergunta e em qual pergunta está
  p->bar_y = g->hdr_y + g->hdr_h + 3;
  p->top = p->bar_y + 7;
  p->review = q->step >= x->step_count;
  if (p->review) {
    p->title_n = WIDE ? 0 : ui_count_lines(F_BODY, q->title, g->text_w, 2);  // na deitada o lugar é das respostas
    p->rows_y = p->top + p->title_n * lh(F_BODY) + (WIDE ? 4 : 8);
    p->row_h = lh(F_SMALL) + 3;
    p->rows = x->step_count;
    while (p->rows > 1 && p->rows_y + p->rows * p->row_h > g->block_end) p->rows--;
    return;
  }
  const link_dec_step_t *st = &x->steps[q->step];
  int n = p->n = st->option_count;
  int cols = n < g->opt_cols ? n : g->opt_cols, rows = (n + cols - 1) / cols;
  // A pergunta toma até 3 linhas enquanto os botões continuam bons de tocar; senão menos (o resto, com reticências).
  int lines = ui_count_lines(F_BODY, st->title, g->text_w, 3);
  while (lines > 1 && g->opt_end - (p->top + lines * lh(F_BODY) + 6) < rows * QK_OPT_MIN + (rows - 1) * 4) lines--;
  p->title_n = lines;
  p->by = p->top + lines * lh(F_BODY) + 6;
  option_grid(g, n, p->by, g->opt_end, &p->opt_w, &p->opt_h);
}

static const char *qk_hint(const qk_plan_t *p) {
  bool plus = board()->plus;
  if (p->review) return plus ? "BOOT envia · PLUS refaz · PWR volta" : "Toque em Enviar · deslize p/ baixo volta";
  return plus ? "PLUS troca · BOOT escolhe · PWR volta" : "Toque na opção · deslize p/ baixo volta";
}

void ui_draw_quick(uint16_t *fb, const ui_quick_t *q) {
  const link_decision_t *x = q->x;
  qk_plan_t p;
  qk_plan(q, &p);
  const dec_geom_t *g = &p.g;
  clear(fb);
  char line[160];
  uint32_t top, bottom;
  agent_rgb(q->who, &top, &bottom);
  int n = x->step_count;
  if (p.review) snprintf(line, sizeof line, "Confira e envie");
  else snprintf(line, sizeof line, "Pergunta %d de %d", q->step + 1, n);
  dec_header(fb, g, q->who, q->who->name, line, x->risk_high, top, bottom);

  // A barra das etapas: as respondidas na cor do agente, a da tela em tinta, as que faltam apagadas.
  int gap = 4, seg = (UW - 24 - (n - 1) * gap) / n;
  for (int i = 0; i < n; i++) {
    uint16_t c = i < q->step ? ui_mix(top, bottom, 1, 2) : i == q->step ? INK : LINE;
    round_rect(fb, 12 + i * (seg + gap), p.bar_y, seg, 3, 1, c);
  }

  if (p.review) {
    if (p.title_n) ui_draw_wrapped(fb, F_BODY, g->text_x, p.top, g->text_w, q->title, INK, p.title_n);
    round_rect(fb, g->card_x, p.rows_y - 4, g->card_w, p.rows * p.row_h + 6, 10, RAISED);
    const int right = g->card_x + g->card_w - 8;
    for (int i = 0; i < p.rows; i++) {
      const link_dec_step_t *st = &x->steps[i];
      int pick = q->picks[i], y = p.rows_y + i * p.row_h;
      char answer[48], question[160];
      ui_fit(F_SMALL, pick >= 0 && pick < st->option_count ? st->options[pick] : "—", (UW - 16) / 2, answer,
             sizeof answer);
      int aw = text_w(F_SMALL, answer);
      char numbered[sizeof st->title + 16];  // número, ". " e a pergunta inteira; o ui_fit corta para a linha
      snprintf(numbered, sizeof numbered, "%d. %s", i + 1, st->title);
      ui_fit(F_SMALL, numbered, g->text_w - 8 - aw - 10, question, sizeof question);
      draw_text(fb, F_SMALL, g->card_x + 8, y, question, MUTED, ALIGN_LEFT);
      draw_text(fb, F_SMALL, right, y, answer, INK, ALIGN_RIGHT);
    }
    if (p.rows < n) {  // não coube tudo: diz quantas ficaram de fora (todas vão juntas)
      snprintf(line, sizeof line, "+%d %s", n - p.rows, n - p.rows == 1 ? "resposta" : "respostas");
      draw_text(fb, F_SMALL, right, p.rows_y + p.rows * p.row_h, line, FAINT, ALIGN_RIGHT);
    }
    dec_draw_buttons(fb, g, "Refazer", "Enviar", false, true, false, QUICK_HIT_REDO, QUICK_HIT_SEND, top, bottom);
  } else {
    const link_dec_step_t *st = &x->steps[q->step];
    ui_draw_wrapped(fb, F_BODY, g->text_x, p.top, g->text_w, st->title, INK, p.title_n);
    draw_options(fb, g, st->options, p.n, p.by, p.opt_w, p.opt_h, q->selected, QUICK_HIT_OPTION, top, bottom);
  }
  bool shown_status = q->status && q->status[0];
  char hint[160];
  const char *said = shown_status ? q->status : qk_hint(&p);
  if (WIDE) ui_fit(F_SMALL, said, UW - 16, hint, sizeof hint);
  else strlcpy(hint, said, sizeof hint);
  draw_text(fb, F_SMALL, UW / 2, g->hint_y, hint, shown_status ? (q->warn ? WARN : MUTED) : FAINT, ALIGN_CENTER);
  if (!WIDE) ui_draw_wifi_badge(fb);
}

ui_quick_hit_t ui_quick_hit(const ui_quick_t *q, int x, int y, int *option) {
  (void)q;  // o toque é conferido nos alvos que o desenho desta pergunta deixou
  int id = ui_target_at(x, y);
  if (id < 0) return QUICK_HIT_NONE;
  if ((id & 255) == QUICK_HIT_OPTION) *option = id >> 8;
  return (ui_quick_hit_t)(id & 255);
}

// ---- Encontrar -----------------------------------------------------------------------------------------------------

// A cor entre o fundo e a do agente: `k` 0..255 (0 = fundo).
static uint16_t fade_to_agent(int k) {
  const bool black = screen()->oled;
  const int bg[3] = {black ? 0 : 0x0f, black ? 0 : 0x0f, black ? 0 : 0x0e}, fg[3] = {0x5a, 0xa8, 0xff};
  int c[3];
  for (int i = 0; i < 3; i++) c[i] = bg[i] + (fg[i] - bg[i]) * k / 255;
  return rgb565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
}

// Até `max` linhas de `text` centradas em `cx` a partir de `y`; devolve onde a última termina.
static int lines_center(uint16_t *fb, const font_t *f, int cx, int y, int width, const char *text, uint16_t color,
                        int max) {
  return y + ui_draw_wrapped_center(fb, f, cx, y, width, text, color, max) * lh(f);
}

void ui_draw_find(uint16_t *fb, const char *who, int seconds_left, float t) {
  clear(fb);
  // Três ondas saindo do centro, a mais nova forte e a mais velha quase apagada. Da maior para a menor: o miolo de
  // cada anel apaga o que está dentro dele, e as menores ficam por cima. Na deitada, à esquerda do texto.
  const int cx = WIDE ? 50 : UW / 2, cy = WIDE ? UH / 2 : 50, start = 13, reach = 38, thick = 3;
  float phase = t * 0.8f - (int)(t * 0.8f);
  int radius[3], fade[3];
  for (int i = 0; i < 3; i++) {
    float p = phase + i / 3.0f;
    if (p >= 1) p -= 1;
    radius[i] = start + (int)(p * reach);
    fade[i] = (int)((1 - p) * 255);
  }
  for (int done = 0; done < 3; done++) {
    int big = -1;
    for (int i = 0; i < 3; i++)
      if (radius[i] > 0 && (big < 0 || radius[i] > radius[big])) big = i;
    int r = radius[big];
    round_rect(fb, cx - r, cy - r, 2 * r, 2 * r, r, fade_to_agent(fade[big]));
    round_rect(fb, cx - r + thick, cy - r + thick, 2 * (r - thick), 2 * (r - thick), r - thick, BG);
    radius[big] = -1;
  }
  round_rect(fb, cx - 11, cy - 11, 22, 22, 11, AGENT);

  // O motivo: quem procura (ou "Alguém"), em até duas linhas; como parar, e quando para sozinho.
  char title[96], line[96];
  snprintf(title, sizeof title, "%.30s está procurando este Charm", who && who[0] ? who : "Alguém");
  snprintf(line, sizeof line, "Para sozinho em %d:%02d", seconds_left / 60, seconds_left % 60);
  if (WIDE) {
    int x = cx + reach + start + 6, w = UW - 6 - x, tcx = x + w / 2;
    int y = lines_center(fb, F_BODY, tcx, 8, w, title, INK, 3) + 4;
    lines_center(fb, F_SMALL, tcx, y, w, HINT_FIND, AGENT, 2);
    draw_text(fb, F_SMALL, tcx, UH - 18, line, FAINT, ALIGN_CENTER);
    return;
  }
  int y = lines_center(fb, F_TITLE, UW / 2, 104, UW - 28, title, INK, 2) + 6;
  lines_center(fb, F_SMALL, UW / 2, y, UW - 28, HINT_FIND, AGENT, 2);
  draw_text(fb, F_SMALL, UW / 2, UH - 26, line, FAINT, ALIGN_CENTER);
}

// ---- Conectar ao agentes.chat --------------------------------------------------------------------------------------
// Ainda não conectado, como uma TV que pede para ser ligada a uma conta: o código sempre na tela, o que fazer com ele
// e dois botões, "Pedir para conectar" (o pedido vai a quem está com o agentes.chat aberto nesta internet) e "Ver QR
// Code". Com `show_qr`, o QR do link de confirmação no lugar das instruções. `note` diz o que deu o último pedido
// (`warn`: não deu certo, e o que fazer). Na deitada, a instrução à esquerda e os botões empilhados à direita.

// Um botão com o texto em até duas linhas pequenas (os botões estreitos da deitada).
static void small_button(uint16_t *fb, int x, int y, int w, int h, const char *label, uint16_t bg, uint16_t ink) {
  round_rect(fb, x, y, w, h, 10, bg);
  int n = ui_count_lines(F_SMALL, label, w - 8, 2);
  ui_draw_wrapped_center(fb, F_SMALL, x + w / 2, y + (h - n * lh(F_SMALL)) / 2, w - 8, label, ink, 2);
}

void ui_draw_pairing(uint16_t *fb, const char *user_code, const char *url, bool show_qr, const char *note, bool warn) {
  clear(fb);
  char shown[16];
  snprintf(shown, sizeof shown, "%.3s·%s", user_code, user_code + 3);  // K7Q·4ZP, como o app mostra
  const char *text = note && note[0] ? note : "No agentes.chat, abra Dispositivos > Conectar > Agentes Charm e digite este código. Ou peça daqui:";
  uint16_t color = note && note[0] ? (warn ? WARN : OK) : MUTED;
  if (WIDE) {
    if (show_qr) {
      int side = UH - 8, x = side + 12, w = UW - 6 - x, cx = x + w / 2;
      qr(fb, url, 4 + side / 2, 4, side);
      int y = lines_center(fb, F_SMALL, cx, 6, w, "Leia com a câmera do celular", INK, 2) + 4;
      draw_text(fb, F_TITLE, cx, y, shown, AGENT, ALIGN_CENTER);
      lines_center(fb, F_SMALL, cx, y + lh(F_TITLE) + 2, w, "Confira este código no celular", MUTED, 2);
      lines_center(fb, F_SMALL, cx, UH - 2 * lh(F_SMALL) - 2, w, HINT_PAIR_QR, FAINT, 2);
      return;
    }
    draw_text(fb, F_SMALL, UW / 2, 2, "Não conectado ao agentes.chat", INK, ALIGN_CENTER);
    draw_text(fb, F_TITLE, UW / 2, 18, shown, AGENT, ALIGN_CENTER);
    const int top = 46, col = UW - 96, bh = (UH - 18 - top - 6) / 2;
    int room = (UH - 18 - top) / lh(F_SMALL);
    ui_draw_wrapped(fb, F_SMALL, 8, top, col - 16, text, color, room);
    small_button(fb, col, top, UW - 6 - col, bh, "Pedir para conectar", AGENT, ON_AGENT);
    small_button(fb, col, top + bh + 6, UW - 6 - col, bh, "Ver QR Code", LINE, INK);
    ui_target(PAIRING_HIT_ASK, "Pedir para conectar", col - 4, top - 4, UW - col + 4, bh + 7);
    ui_target(PAIRING_HIT_QR, "Ver QR Code", col - 4, top + bh + 3, UW - col + 4, UH - (top + bh + 3));
    draw_text(fb, F_SMALL, 8, UH - 17, HINT_PAIR, FAINT, ALIGN_LEFT);
    return;
  }
  if (show_qr) {
    draw_text(fb, F_BODY, UW / 2, 8, "Leia com a câmera do celular", INK, ALIGN_CENTER);
    qr(fb, url, UW / 2, 30, UH - 104);
    draw_text(fb, F_TITLE, UW / 2, UH - 68, shown, AGENT, ALIGN_CENTER);
    draw_text(fb, F_SMALL, UW / 2, UH - 40, "Confira este código no celular", MUTED, ALIGN_CENTER);
    draw_text(fb, F_SMALL, UW / 2, UH - 20, HINT_PAIR_QR, FAINT, ALIGN_CENTER);
    return;
  }
  draw_text(fb, F_BODY, UW / 2, 8, "Não conectado ao agentes.chat", INK, ALIGN_CENTER);
  draw_text(fb, F_TITLE, UW / 2, 32, shown, AGENT, ALIGN_CENTER);
  // A instrução, ou o que deu o pedido: as linhas pequenas que couberem acima dos botões.
  const int ask_y = UH - 92, qr_y = UH - 54;
  int room = (ask_y - 2 - 64) / lh(F_SMALL);
  ui_draw_wrapped_center(fb, F_SMALL, UW / 2, 64, UW - 24, text, color, room);
  // Dois botões, um sobre o outro (o toque acerta a faixa inteira de cada um).
  round_rect(fb, 12, ask_y, UW - 24, 32, 10, AGENT);
  draw_text(fb, F_BODY, UW / 2, ask_y + 7, "Pedir para conectar", ON_AGENT, ALIGN_CENTER);
  round_rect(fb, 12, qr_y, UW - 24, 30, 10, LINE);
  draw_text(fb, F_BODY, UW / 2, qr_y + 6, "Ver QR Code", INK, ALIGN_CENTER);
  ui_target(PAIRING_HIT_ASK, "Pedir para conectar", 4, ask_y - 6, UW - 8, qr_y - 3 - (ask_y - 6));
  ui_target(PAIRING_HIT_QR, "Ver QR Code", 4, qr_y - 3, UW - 8, UH - 20 - (qr_y - 3));
  draw_text(fb, F_SMALL, UW / 2, UH - 18, HINT_PAIR, FAINT, ALIGN_CENTER);
}

ui_pairing_hit_t ui_pairing_hit(int x, int y) {
  int id = ui_target_at(x, y);
  return id == PAIRING_HIT_ASK || id == PAIRING_HIT_QR ? (ui_pairing_hit_t)id : PAIRING_HIT_NONE;
}

// ---- Telas do menu de ícones ---------------------------------------------------------------------------------------

void ui_draw_hint(uint16_t *fb, const char *hint) {
  char line[96];
  ui_fit(F_SMALL, hint, UW - 20, line, sizeof line);
  draw_text(fb, F_SMALL, UW / 2, WIDE ? UH - 18 : UH - 26, line, FAINT, ALIGN_CENTER);
}

enum { VOLUME_DOWN = 1, VOLUME_UP };

void ui_draw_volume(uint16_t *fb, int volume, const char *hint) {
  clear(fb);
  char pct[8];
  snprintf(pct, sizeof pct, volume ? "%d%%" : "Mudo", volume);
  int base = UH - 84, hint_y = UH - 64, hint_lines = 3;
  if (WIDE) {  // o título e o nível numa linha só, em cima
    draw_text(fb, F_TITLE, 14, 6, "Volume", INK, ALIGN_LEFT);
    draw_text(fb, F_TITLE, UW - 14, 6, pct, volume ? AGENT : WARN, ALIGN_RIGHT);
    base = UH - 38, hint_y = UH - 35, hint_lines = 2;
  } else {
    draw_text(fb, F_TITLE, UW / 2, 34, "Volume", INK, ALIGN_CENTER);
    draw_text(fb, F_TITLE, UW / 2, 74, pct, volume ? AGENT : WARN, ALIGN_CENTER);
  }
  // Dez degraus, de 10 em 10, crescendo da esquerda para a direita (o "-" e o "+" nas pontas: onde tocar).
  const int steps = 10, x0 = 40, w = UW - 2 * x0, gap = 4, bar = (w - (steps - 1) * gap) / steps;
  for (int i = 0; i < steps; i++) {
    int h = 10 + i * 4, x = x0 + i * (bar + gap);
    round_rect(fb, x, base - h, bar, h, 2, volume >= (i + 1) * 10 ? AGENT : LINE);
  }
  draw_text(fb, F_TITLE, 20, base - 26, "-", MUTED, ALIGN_CENTER);
  draw_text(fb, F_TITLE, UW - 20, base - 26, "+", MUTED, ALIGN_CENTER);
  ui_draw_wrapped_center(fb, F_SMALL, UW / 2, hint_y, UW - 28, hint, FAINT, hint_lines);
  // O toque na metade esquerda abaixa e na direita aumenta.
  ui_target(VOLUME_DOWN, "-", 0, 0, UW / 2, UH);
  ui_target(VOLUME_UP, "+", UW / 2, 0, UW - UW / 2, UH);
}

int ui_volume_hit(int x, int y) {
  int id = ui_target_at(x, y);
  return id == VOLUME_DOWN ? -1 : id == VOLUME_UP ? 1 : 0;
}

void ui_draw_find_info(uint16_t *fb, const char *note, const char *hint) {
  clear(fb);
  static const char text[] = "Perdeu o Charm? No agentes.chat, abra Dispositivos e toque em Encontrar dispositivo: "
                             "ele toca alto até alguém tocar na tela.";
  int btn_y = UH - 90, btn_h = 32;
  if (WIDE) {
    btn_y = UH - 52;
    draw_text(fb, F_TITLE, UW / 2, 2, "Encontrar", INK, ALIGN_CENTER);
    int lines = note && note[0] ? 2 : 3;
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, 30, UW - 20, text, MUTED, lines);
    if (note && note[0]) draw_text(fb, F_SMALL, UW / 2, 30 + 2 * lh(F_SMALL), note, OK, ALIGN_CENTER);
  } else {
    draw_text(fb, F_TITLE, UW / 2, 22, "Encontrar", INK, ALIGN_CENTER);
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, 54, UW - 28, text, MUTED, 4);
    if (note && note[0]) draw_text(fb, F_SMALL, UW / 2, btn_y - 22, note, OK, ALIGN_CENTER);
  }
  round_rect(fb, 12, btn_y, UW - 24, btn_h, 10, AGENT);
  draw_text(fb, F_BODY, UW / 2, btn_y + 7, "Testar o som", ON_AGENT, ALIGN_CENTER);
  ui_target(1, "Testar o som", 4, btn_y - 6, UW - 8, btn_h + 12);
  if (WIDE) ui_draw_hint(fb, hint);
  else ui_draw_wrapped_center(fb, F_SMALL, UW / 2, UH - 44, UW - 28, hint, FAINT, 2);
}

bool ui_find_info_hit(int x, int y) { return ui_target_at(x, y) == 1; }
