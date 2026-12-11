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
#include "screen.h"
#include "ui_kit.h"
#include "settings.h"
#include "sticker.h"
#include "update.h"

#define MARGIN 10
#define ROW_H 26
#define LIST_TOP 40
#define LIST_BOTTOM 200
#define VISIBLE ((LIST_BOTTOM - LIST_TOP) / ROW_H)

void ui_draw_settings(uint16_t *fb, int selected, bool editing, bool touch) {
  clear(fb);
  draw_text(fb, F_TITLE, 14, 11, "Ajustes", INK, ALIGN_LEFT);

  // A lista rola quando os itens não cabem; o selecionado fica sempre à vista.
  int first = selected >= VISIBLE ? selected - VISIBLE + 1 : 0;
  int rows = SET_COUNT - first < VISIBLE ? SET_COUNT - first : VISIBLE;
  round_rect(fb, MARGIN, LIST_TOP, 240 - 2 * MARGIN, rows * ROW_H, 10, RAISED);

  for (int r = 0; r < rows; r++) {
    int i = first + r, y = LIST_TOP + r * ROW_H;
    bool sel = i == selected;
    if (r > 0) rect(fb, MARGIN + 12, y, 240 - 2 * MARGIN - 24, 1, LINE);
    if (sel) round_rect(fb, MARGIN + 2, y + 2, 240 - 2 * MARGIN - 4, ROW_H - 4, 8, AGENT_SOFT);
    int lw = draw_text(fb, F_BODY, MARGIN + 12, y + 5, settings_label(i), sel ? INK : MUTED, ALIGN_LEFT);
    if (i == SET_UPDATE && update_pending()) round_rect(fb, MARGIN + 18 + lw, y + 10, 8, 8, 4, OK);

    char value[24];
    settings_value_text(i, value, sizeof value);
    int right = 240 - MARGIN - 12;
    if (sel && editing) {  // valor em edição: pílula na cor do agente
      int w = text_w(F_BODY, value) + 16;
      round_rect(fb, right - w + 6, y + 4, w, ROW_H - 8, 9, AGENT);
      draw_text(fb, F_BODY, right - 2, y + 5, value, ON_AGENT, ALIGN_RIGHT);
    } else {
      draw_text(fb, F_BODY, right, y + 5, value, sel ? AGENT : FAINT, ALIGN_RIGHT);
    }
  }

  draw_text(fb, F_SMALL, 120, 214,
            touch ? (editing ? "Direita +  ·  esquerda -  ·  2 toques salva" : "Deslize · toque entra · direita sai")
                  : (editing ? "PLUS +  ·  BOOT -  ·  PWR ok" : "PLUS próximo · BOOT mudar · PWR sair"),
            FAINT,
            ALIGN_CENTER);
}

void ui_draw_menu(uint16_t *fb, const char *title, const char *const *labels, const char *const *values, int count,
                  int selected, const char *hint) {
  clear(fb);
  draw_text(fb, F_TITLE, 14, 11, title, INK, ALIGN_LEFT);
  int first = selected >= VISIBLE ? selected - VISIBLE + 1 : 0;
  int rows = count - first < VISIBLE ? count - first : VISIBLE;
  if (rows > 0) round_rect(fb, MARGIN, LIST_TOP, 240 - 2 * MARGIN, rows * ROW_H, 10, RAISED);
  for (int r = 0; r < rows; r++) {
    int i = first + r, y = LIST_TOP + r * ROW_H;
    bool sel = i == selected;
    if (r > 0) rect(fb, MARGIN + 12, y, 240 - 2 * MARGIN - 24, 1, LINE);
    if (sel) round_rect(fb, MARGIN + 2, y + 2, 240 - 2 * MARGIN - 4, ROW_H - 4, 8, AGENT_SOFT);
    char label[64];
    ui_fit(F_BODY, labels[i], values && values[i][0] ? 130 : 196, label, sizeof label);
    draw_text(fb, F_BODY, MARGIN + 12, y + 5, label, sel ? INK : MUTED, ALIGN_LEFT);
    if (values && values[i][0])
      draw_text(fb, F_SMALL, 240 - MARGIN - 12, y + 7, values[i], sel ? AGENT : FAINT, ALIGN_RIGHT);
  }
  if (hint) draw_text(fb, F_SMALL, 120, 214, hint, FAINT, ALIGN_CENTER);
}

void ui_draw_message(uint16_t *fb, const char *title, const char *detail) {
  clear(fb);
  draw_text(fb, F_TITLE, 120, 100, title, INK, ALIGN_CENTER);
  if (detail) draw_text(fb, F_SMALL, 120, 130, detail, MUTED, ALIGN_CENTER);
}

// ---- Wi-Fi --------------------------------------------------------------

#include <math.h>
#include <stdio.h>

#include "qrcodegen.h"
#include "wifi.h"

// O QR (qrcodegen, de Project Nayuki, MIT), centralizado com 2 módulos de margem branca de cada lado.
static void qr(uint16_t *fb, const char *text, int y, int max) {
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], temp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
  if (!qrcodegen_encodeText(text, temp, code, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, 10, qrcodegen_Mask_AUTO,
                            true))
    return;
  // Cada módulo tem um número inteiro de pixels (um QR com módulos tortos não lê bem): a conta é em pixels.
  int n = qrcodegen_getSize(code);
  int scale = su(max) / (n + 4);
  int side = scale * (n + 4), x0 = sx(0) + (su(SCREEN_UNITS) - side) / 2, y0 = sy(y);
  fill_round(fb, x0, y0, side, side, su(6), WHITE);
  for (int qy = 0; qy < n; qy++)
    for (int qx = 0; qx < n; qx++)
      if (qrcodegen_getModule(code, qx, qy))
        fill_rect(fb, x0 + (qx + 2) * scale, y0 + (qy + 2) * scale, scale, scale, BLACK);
}

void ui_draw_setup(uint16_t *fb) {
  clear(fb);
  draw_text(fb, F_BODY, 120, 10, "Configurar Wi-Fi", INK, ALIGN_CENTER);
  // Texto padrão de rede Wi-Fi em QR: a câmera do celular oferece entrar nela.
  char text[96];
  snprintf(text, sizeof text, "WIFI:T:WPA;S:%s;P:%s;;", wifi_setup_ssid(), wifi_setup_pass());
  qr(fb, text, 34, 132);
  char line[48];
  snprintf(line, sizeof line, "Rede  %s", wifi_setup_ssid());
  draw_text(fb, F_BODY, 120, 172, line, INK, ALIGN_CENTER);
  snprintf(line, sizeof line, "Senha  %s", wifi_setup_pass());
  draw_text(fb, F_BODY, 120, 192, line, AGENT, ALIGN_CENTER);
  draw_text(fb, F_SMALL, 120, 218, HINT_SETUP, FAINT, ALIGN_CENTER);
}

// Pontinho no canto superior direito: verde conectado, âmbar procurando, cinza sem rede.
void ui_draw_wifi_badge(uint16_t *fb) {
  wifi_status_t s = wifi_status();
  uint16_t c = s.state == WIFI_CONNECTED ? OK : s.state == WIFI_NO_NETWORKS ? FAINT : WARN;
  round_rect(fb, 216, 14, 10, 10, 5, c);
}

#define BODY 116
#define BODY_Y 52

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

// A barra de status mora na faixa de cima (y de 6 a STATUS_BOTTOM): a hora à esquerda, o resto à direita, até onde a
// faixa cabe na tela (screen_band: o painel inteiro na quadrada, a corda do círculo na redonda).
#define STATUS_BOTTOM 20
static void draw_status(uint16_t *fb) {
  const power_t *p = &status.power;
  int left, right;
  screen_band(6, STATUS_BOTTOM, 14, &left, &right);
  if (p->battery) {
    draw_battery(fb, right - 22, 8, 22, 12, p, status.t);
    char pct[8];
    snprintf(pct, sizeof pct, "%u%%", p->percent);
    right -= 28;
    right -= draw_text(fb, F_SMALL, right, 6, pct, p->charging ? OK : p->percent <= 20 ? WARN : MUTED, ALIGN_RIGHT);
  } else if (p->usb) {
    right -= draw_text(fb, F_SMALL, right, 6, "USB", MUTED, ALIGN_RIGHT);
  }
  draw_wifi(fb, right - 26, 8, status.wifi_bars, status.server);
  if (status.update) {  // versão nova: um círculo verde com uma seta para cima
    int cx = right - 40, cy = 14;
    round_rect(fb, cx - 7, cy - 7, 14, 14, 7, OK);
    rect(fb, cx - 1, cy - 3, 2, 7, BG);
    for (int k = 0; k < 4; k++) rect(fb, cx - k, cy - 4 + k, 2 * k + 1, 1, BG);
    right -= 18;
  }
  if (status.muted) draw_text(fb, F_SMALL, right - 34, 6, "mudo", FAINT, ALIGN_RIGHT);
  if (status.clock[0]) draw_text(fb, F_SMALL, left, 6, status.clock, MUTED, ALIGN_LEFT);
}

void ui_draw_charging(uint16_t *fb, const power_t *p, float t, const char *line) {
  clear(fb);
  draw_battery(fb, 50, 66, 132, 64, p, t);
  char pct[8];
  snprintf(pct, sizeof pct, "%u%%", p->percent);
  draw_text(fb, F_TITLE, 120, 150, pct, INK, ALIGN_CENTER);
  if (line) draw_text(fb, F_SMALL, 120, 180, line, p->charging ? OK : MUTED, ALIGN_CENTER);
}

#define AGENT_TOP (BODY_Y - 28)
#define AGENT_BOTTOM (BODY_Y + BODY + 6)

static void draw_agent_area(uint16_t *fb, const agent_t *a, bool done, const agent_pose_t *pose) {
  draw_agent(fb, a, (240 - BODY) / 2, BODY_Y, BODY, pose);
  (void)done;  // "terminou" do escolhido vai na legenda, em verde, e não por cima do rosto
  if (pose && pose->active && !pose->writing) {  // pensando: três pontos que acendem em sequência, acima da cabeça
    int x0 = (240 + BODY) / 2 - 14, y0 = BODY_Y - 22;
    for (int i = 0; i < 3; i++) {
      int lit = ((int)(pose->t * 4) % 3) == i;
      round_rect(fb, x0 + i * 11, y0 - (lit ? 2 : 0), 7, 7, 3, lit ? INK : MUTED);
    }
  }
}

void ui_draw_home_agent(uint16_t *fb, const agent_t *a, bool done, const agent_pose_t *pose, int *y0, int *y1) {
  // Um chapéu alto passa de AGENT_TOP (e o corpo flutua até 4% acima): a faixa limpa sobe até ele, e a barra de status
  // que ela cobrir é desenhada de novo, por cima, como na tela inteira.
  float left, top, right, bottom;
  agent_overhang(a, &left, &top, &right, &bottom);
  int from = BODY_Y - (int)ceilf((top + 0.05f) * BODY);
  if (from > AGENT_TOP) from = AGENT_TOP;
  if (from < 0) from = 0;
  clear_rows(fb, from, AGENT_BOTTOM, y0, y1);
  draw_agent_area(fb, a, done, pose);
  if (from < STATUS_BOTTOM) draw_status(fb);
}

void ui_draw_home(uint16_t *fb, const agent_t *a, int index, int count, const uint8_t *marks, const agent_pose_t *pose,
                  const char *caption, bool warn) {
  clear(fb);
  draw_agent_area(fb, a, count > 0 && marks && marks[index] == 2, pose);
  draw_text(fb, F_TITLE, 120, BODY_Y + BODY + 10, a->name, INK, ALIGN_CENTER);
  if (caption && caption[0]) {
    char line[160];
    ui_fit(F_SMALL, caption, 220, line, sizeof line);
    bool done = count > 0 && marks && marks[index] == 2;
    draw_text(fb, F_SMALL, 120, BODY_Y + BODY + 34, line, warn ? WARN : done ? OK : MUTED, ALIGN_CENTER);
  }
  if (count > 1) {  // carrossel: um ponto por agente, o escolhido mais largo e na cor dele; quem trabalha, em âmbar
    int gap = count > 10 ? 9 : 12, w = (count - 1) * gap + 14;
    int x = 120 - w / 2;
    for (int i = 0; i < count; i++) {
      if (i == index) {
        round_rect(fb, x, 226, 14, 6, 3, agent_accent(a));
        x += 14 + gap - 6;
      } else {
        uint16_t c = !marks ? LINE : marks[i] == 1 ? WARN : marks[i] == 2 ? OK : LINE;
        round_rect(fb, x, 226, 6, 6, 3, c);
        x += gap;
      }
    }
  }
  draw_status(fb);
}

#define REPLY_TOP 66
#define REPLY_BOTTOM 212
#define REPLY_LINES 32

int ui_draw_reply(uint16_t *fb, const agent_t *a, const agent_pose_t *face, const char *subtitle, bool warn,
                  const char *text, int page, const char *hint) {
  clear(fb);
  ui_draw_reply_face(fb, a, face);
  char line[160];
  ui_fit(F_TITLE, a->name, 240 - 66 - 24, line, sizeof line);
  draw_text(fb, F_TITLE, 66, 16, line, INK, ALIGN_LEFT);
  if (subtitle) {
    ui_fit(F_SMALL, subtitle, 240 - 66 - 10, line, sizeof line);
    draw_text(fb, F_SMALL, 66, 40, line, warn ? WARN : MUTED, ALIGN_LEFT);
  }
  BIG_STATIC static const char *starts[REPLY_LINES * 8];
  BIG_STATIC static int lens[REPLY_LINES * 8];
  int n = ui_wrap(F_BODY, text ? text : "", 240 - 2 * 14, starts, lens, REPLY_LINES * 8);
  int per = (REPLY_BOTTOM - REPLY_TOP) / lh(F_BODY);
  int pages = n ? (n + per - 1) / per : 1;
  if (page >= pages) page = pages - 1;
  for (int i = 0; i < per && page * per + i < n; i++) {
    int k = page * per + i, len = lens[k] < (int)sizeof line - 1 ? lens[k] : (int)sizeof line - 1;
    memcpy(line, starts[k], len);
    line[len] = 0;
    draw_text(fb, F_BODY, 14, REPLY_TOP + i * lh(F_BODY), line, INK, ALIGN_LEFT);
  }
  if (hint) draw_text(fb, F_SMALL, 14, 220, hint, FAINT, ALIGN_LEFT);
  if (pages > 1) {
    snprintf(line, sizeof line, "%d/%d", page + 1, pages);
    draw_text(fb, F_SMALL, 226, 220, line, FAINT, ALIGN_RIGHT);
  }
  ui_draw_wifi_badge(fb);
  return pages;
}

#define STICKER_SIDE 172  // o quadrado da figurinha, no alto da tela

void ui_draw_sticker_frame(uint16_t *fb, const agent_t *a, const char *mood, float t, int *y1) {
  *y1 = sy(STICKER_SIDE);  // do alto do painel até o fim da figurinha
  fill_rect(fb, 0, 0, screen()->w, *y1, BG);
  sticker_draw(fb, a, mood, t, sx((SCREEN_UNITS - STICKER_SIDE) / 2), sy(0), su(STICKER_SIDE));
  ui_draw_wifi_badge(fb);
}

void ui_draw_sticker(uint16_t *fb, const agent_t *a, const char *mood, float t, const char *caption, const char *hint) {
  clear(fb);
  int y1;
  ui_draw_sticker_frame(fb, a, mood, t, &y1);
  char line[160];
  ui_fit(F_TITLE, a->name, 220, line, sizeof line);
  draw_text(fb, F_TITLE, 120, STICKER_SIDE + 2, line, INK, ALIGN_CENTER);
  ui_fit(F_SMALL, caption, 220, line, sizeof line);
  draw_text(fb, F_SMALL, 120, STICKER_SIDE + 28, line, MUTED, ALIGN_CENTER);
  if (hint) draw_text(fb, F_SMALL, 120, 220, hint, FAINT, ALIGN_CENTER);
}

void ui_draw_reply_face(uint16_t *fb, const agent_t *a, const agent_pose_t *pose) {
  rect(fb, 0, 0, 62, 62, BG);
  draw_agent(fb, a, 14, 16, 40, pose);
}

void fill_round_bar(uint16_t *fb, int percent) {
  round_rect(fb, 30, 160, 180, 10, 5, LINE);
  round_rect(fb, 30, 160, 180 * (percent < 3 ? 3 : percent) / 100, 10, 5, AGENT);
}

void ui_draw_update_offer(uint16_t *fb, const char *title, const char *detail, const char *current) {
  clear(fb);
  draw_text(fb, F_TITLE, 120, 70, title, INK, ALIGN_CENTER);
  char line[160];
  ui_fit(F_SMALL, detail, 210, line, sizeof line);
  draw_text(fb, F_SMALL, 120, 104, line, MUTED, ALIGN_CENTER);
  char now[48];
  snprintf(now, sizeof now, "Agora: %s", current);
  draw_text(fb, F_SMALL, 120, 128, now, FAINT, ALIGN_CENTER);
  draw_text(fb, F_SMALL, 120, 200, HINT_UPDATE, FAINT, ALIGN_CENTER);
}

// ---- Pedidos que esperam a pessoa ----------------------------------------------------------------------------------
// O desenho segue o app: o cabeçalho e o botão de aceitar levam o degradê do agente que pede. Embaixo do título cabe um
// só tipo de bloco (as opções, o `body` paginado, a mudança de aparência, a proposta de agente, o resumo em linhas ou
// só o motivo). O plano de onde cada coisa fica é calculado num lugar (dec_plan) e serve ao desenho, às páginas e ao
// toque: o que a pessoa vê é o que as páginas contam.

#define DEC_HDR_Y 4
#define DEC_HDR_H 40
#define DEC_TOP 50       // onde começa o título
#define DEC_BLOCK_END 170
#define DEC_BTN_Y 176
#define DEC_BTN_H 34
#define DEC_OPT_END 214  // as opções vão mais para baixo: no lugar dos botões
#define DEC_TEXT_W 212   // largura do texto solto
#define DEC_BODY_W 190   // do texto dentro do cartão do `body` (sobra a barra de progresso)
#define DEC_BODY_MAX 1210  // um `body` tem até 1200 caracteres: no pior caso, uma linha por caractere
#define DEC_MINI_MAX 64

typedef enum { BLK_NONE, BLK_BODY, BLK_PROPOSAL, BLK_CHANGE, BLK_LINES, BLK_OPTIONS } dec_block_t;
typedef struct {
  int title_y, title_n;
  int where_y, where_n;
  int why_y, why_n;      // o motivo de ser no app (cartão com a barra âmbar)
  int detail_y, detail_n;
  dec_block_t block;
  int by, bh;            // o cartão do bloco (as opções: de by até DEC_OPT_END)
  int per_page, pages;   // BLK_BODY
  int body_n;            // BLK_BODY: as linhas do `body` já quebradas, em dec_starts/dec_lens
  int opt_h;             // BLK_OPTIONS: altura de cada botão
} dec_plan_t;

BIG_STATIC static const char *dec_starts[DEC_BODY_MAX];
BIG_STATIC static int dec_lens[DEC_BODY_MAX];

static void dec_plan(const ui_decision_t *d, dec_plan_t *p) {
  const link_decision_t *x = d->x;
  memset(p, 0, sizeof *p);
  bool decide = !x || x->mode == LINK_DEC_DECIDE;
  bool options = x && x->option_count >= 2;
  bool body = x && x->body[0];
  bool change = x && x->has_look && x->has_look_from;
  bool proposal = x && x->has_look;
  bool lines = x && x->line_count > 0;
  bool plain = !options && !body && !proposal && !lines;
  int y = DEC_TOP;
  p->title_y = y;
  p->title_n = ui_count_lines(F_BODY, d->title, DEC_TEXT_W, plain ? 3 : 2);
  y += p->title_n * lh(F_BODY) + 3;
  if (x && x->where[0]) {
    p->where_y = y;
    p->where_n = ui_count_lines(F_SMALL, x->where, DEC_TEXT_W, 2);
    y += p->where_n * lh(F_SMALL) + 3;
  }
  if (!decide && x->why_app[0]) {
    p->why_y = y;
    p->why_n = ui_count_lines(F_BODY, x->why_app, DEC_TEXT_W - 16, 3);
    y += p->why_n * lh(F_BODY) + 12;
  }
  int end = options ? DEC_OPT_END : DEC_BLOCK_END;
  if (options) {
    p->block = BLK_OPTIONS;
    int n = x->option_count;
    // Uma linha do porquê, se sobrar lugar para os botões com a altura cheia.
    if (d->detail && d->detail[0] && end - (y + lh(F_SMALL)) >= n * 30 + (n - 1) * 4) {
      p->detail_y = y;
      p->detail_n = 1;
      y += lh(F_SMALL) + 4;
    }
    p->by = y;
    p->opt_h = (end - y - (n - 1) * 4) / n;
    if (p->opt_h > 34) p->opt_h = 34;
  } else if (body && (decide || end - y >= 2 * lh(F_SMALL) + 10 + 12)) {
    p->block = BLK_BODY;
    int n = p->body_n = ui_wrap(F_SMALL, x->body, DEC_BODY_W, dec_starts, dec_lens, DEC_BODY_MAX);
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
    p->pages = n ? (n + p->per_page - 1) / p->per_page : 1;
  } else if (proposal) {
    p->block = change ? BLK_CHANGE : BLK_PROPOSAL;
    p->by = y;
    p->bh = end - y;
  } else if (lines) {
    p->block = BLK_LINES;
    p->by = y;
    p->bh = 10 + x->line_count * lh(F_SMALL);
    y += p->bh + 4;
  }
  if (p->block == BLK_LINES || plain) {  // o resto da tela é o porquê
    p->detail_y = y;
    p->detail_n = d->detail && d->detail[0] ? (end - y) / lh(F_SMALL) : 0;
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

ui_decision_hit_t ui_decision_hit(const ui_decision_t *d, int x, int y, int *option) {
  dec_plan_t p;
  dec_plan(d, &p);
  if (p.block == BLK_OPTIONS) {
    int n = d->x->option_count;
    for (int i = 0; i < n; i++) {
      int top = p.by + i * (p.opt_h + 4);
      if (y >= top - 2 && y < top + p.opt_h + 2) {
        *option = i;
        return DEC_HIT_OPTION;
      }
    }
    return DEC_HIT_NONE;
  }
  if (y >= DEC_BTN_Y - 4 && y < DEC_BTN_Y + DEC_BTN_H + 6) {
    bool two, accept_only;
    dec_buttons(d, &two, &accept_only);
    if (two) return x >= 120 ? DEC_HIT_YES : DEC_HIT_NO;
    return accept_only ? DEC_HIT_YES : DEC_HIT_NO;
  }
  if (p.block == BLK_BODY && y >= p.by && y < p.by + p.bh) return DEC_HIT_TEXT;
  return DEC_HIT_NONE;
}

// Desenha o agente dentro da caixa (bx, by, bw, bh) com o corpo de até `max` px, encolhendo até o acessório (coroa,
// chapéu, antena, fone…) caber inteiro nela. Fica centrado na caixa.
static void draw_mini(uint16_t *fb, const agent_t *a, int bx, int by, int bw, int bh, int max) {
  float l, t, r, b;
  agent_overhang(a, &l, &t, &r, &b);
  int s = max;
  if (bw < s * (1 + l + r)) s = (int)(bw / (1 + l + r));
  if (bh < s * (1 + t + b)) s = (int)(bh / (1 + t + b));
  int x = bx + (bw - (int)(s * (1 + l + r))) / 2 + (int)(s * l);
  int y = by + (bh - (int)(s * (1 + t + b))) / 2 + (int)(s * t);
  draw_agent(fb, a, x, y, s, NULL);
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

// Cabeçalho dos pedidos: o degradê do agente, o rosto num ladrilho escuro (o corpo tem a mesma cor da faixa), o nome
// e, embaixo, `subtitle` ("Precisa de você") e o selo de risco.
static void dec_header(uint16_t *fb, const agent_t *who, const char *subtitle, bool risk_high, uint32_t top,
                       uint32_t bottom) {
  char line[160];
  uint16_t on = ui_on_gradient(top, bottom);
  ui_round_grad(fb, 8, DEC_HDR_Y, 224, DEC_HDR_H, 12, top, bottom);
  round_rect(fb, 13, DEC_HDR_Y + 4, 32, 32, 9, BG);
  draw_agent(fb, who, 16, DEC_HDR_Y + 7, 26, NULL);
  ui_fit(F_BODY, who->name, 232 - 52 - 28, line, sizeof line);
  draw_text(fb, F_BODY, 52, DEC_HDR_Y + 2, line, on, ALIGN_LEFT);
  draw_text(fb, F_SMALL, 52, DEC_HDR_Y + 21, subtitle, on, ALIGN_LEFT);
  if (risk_high) {
    int w = text_w(F_SMALL, "Risco alto") + 14;
    // Um selo discreto: fundo vinho e texto vermelho claro (claro de ver, sem gritar).
    round_rect(fb, 226 - w, DEC_HDR_Y + 21, w, 17, 8, BG);
    round_rect(fb, 227 - w, DEC_HDR_Y + 22, w - 2, 15, 7, rgb565(0x3a, 0x16, 0x14));
    draw_text(fb, F_SMALL, 226 - w / 2, DEC_HDR_Y + 21, "Risco alto", rgb565(0xff, 0x8a, 0x78), ALIGN_CENTER);
  }
}

void ui_draw_decision(uint16_t *fb, const ui_decision_t *d) {
  const link_decision_t *x = d->x;
  dec_plan_t p;
  dec_plan(d, &p);
  clear(fb);
  char line[160];
  uint32_t top, bottom;
  agent_rgb(d->who, &top, &bottom);
  uint16_t on = ui_on_gradient(top, bottom);
  dec_header(fb, d->who, "Precisa de você", x && x->risk_high, top, bottom);

  ui_draw_wrapped(fb, F_BODY, 14, p.title_y, DEC_TEXT_W, d->title, INK, p.title_n);
  if (p.where_n) ui_draw_wrapped(fb, F_SMALL, 14, p.where_y, DEC_TEXT_W, x->where, INK, p.where_n);
  if (p.why_n) {  // por que isto fica no app: o cartão com a barra âmbar
    int h = p.why_n * lh(F_BODY) + 8;
    round_rect(fb, 10, p.why_y, 220, h, 8, RAISED);
    rect(fb, 10, p.why_y + 6, 3, h - 12, WARN);
    ui_draw_wrapped(fb, F_BODY, 20, p.why_y + 4, DEC_TEXT_W - 16, x->why_app, INK, p.why_n);
  }
  if (p.detail_n) ui_draw_wrapped(fb, F_SMALL, 14, p.detail_y, DEC_TEXT_W, d->detail, MUTED, p.detail_n);

  switch (p.block) {
    case BLK_BODY: {
      round_rect(fb, 10, p.by, 220, p.bh, 10, RAISED);
      int n = p.body_n;
      int page = d->page < p.pages ? d->page : p.pages - 1;
      for (int i = 0; i < p.per_page && page * p.per_page + i < n; i++) {
        int k = page * p.per_page + i, len = dec_lens[k] < (int)sizeof line - 1 ? dec_lens[k] : (int)sizeof line - 1;
        memcpy(line, dec_starts[k], len);
        line[len] = 0;
        draw_text(fb, F_SMALL, 18, p.by + 5 + i * lh(F_SMALL), line, INK, ALIGN_LEFT);
      }
      if (p.pages > 1) {  // a barra de progresso: onde está esta página entre todas
        int track = p.bh - 16, thumb = track / p.pages < 6 ? 6 : track / p.pages;
        round_rect(fb, 222, p.by + 8, 3, track, 1, LINE);
        round_rect(fb, 222, p.by + 8 + (track - thumb) * page / (p.pages - 1), 3, thumb, 1, AGENT);
      }
      break;
    }
    case BLK_PROPOSAL: {
      // O cartão como no app: a miniatura e, ao lado, as linhas do servidor (@handle · papel, Pensa com…, canais).
      round_rect(fb, 10, p.by, 220, p.bh, 12, RAISED);
      int s = p.bh - 16 > 52 ? 52 : p.bh - 16;
      if (s < 40) s = 40;
      // A caixa da miniatura cobre o corpo e o que o acessório passa dele.
      draw_mini(fb, &x->look, 14, p.by + 4, s + 16, p.bh - 8, s);
      int tx = 14 + s + 16 + 6, tw = 228 - tx, ty = p.by + 6, rows = (p.bh - 10) / lh(F_SMALL);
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
      round_rect(fb, 10, p.by, 220, p.bh, 12, RAISED);
      int bw = 80, gap = 36, bh = p.bh - 8 - lh(F_SMALL) - 2, y = p.by + 4;
      int x0 = 120 - gap / 2 - bw, x1 = 120 + gap / 2;
      draw_mini(fb, &x->look_from, x0, y, bw, bh, DEC_MINI_MAX);
      draw_mini(fb, &x->look, x1, y, bw, bh, DEC_MINI_MAX);
      draw_arrow(fb, 120, y + bh / 2, MUTED);
      int ly = y + bh + 1;
      draw_text(fb, F_SMALL, x0 + bw / 2, ly, "Antes", FAINT, ALIGN_CENTER);
      draw_text(fb, F_SMALL, x1 + bw / 2, ly, "Depois", INK, ALIGN_CENTER);
      break;
    }
    case BLK_LINES: {
      round_rect(fb, 10, p.by, 220, p.bh, 10, RAISED);
      for (int i = 0; i < x->line_count; i++) {
        ui_fit(F_SMALL, x->lines[i], DEC_TEXT_W - 8, line, sizeof line);
        draw_text(fb, F_SMALL, 18, p.by + 5 + i * lh(F_SMALL), line, i == 0 ? INK : MUTED, ALIGN_LEFT);
      }
      break;
    }
    case BLK_OPTIONS: {
      // De 2 a 4 botões empilhados; o realçado leva o degradê do agente (BOOT confirma, PLUS troca).
      for (int i = 0; i < x->option_count; i++) {
        int y = p.by + i * (p.opt_h + 4);
        if (i == d->selected) {
          ui_round_grad(fb, 12, y, 216, p.opt_h, 10, top, bottom);
        } else {
          round_rect(fb, 12, y, 216, p.opt_h, 10, LINE);
        }
        ui_fit(F_BODY, x->options[i], 196, line, sizeof line);
        draw_text(fb, F_BODY, 120, y + (p.opt_h - lh(F_BODY)) / 2 + 1, line, i == d->selected ? on : INK,
                  ALIGN_CENTER);
      }
      break;
    }
    case BLK_NONE:
      break;
  }

  if (p.block != BLK_OPTIONS) {
    bool two, accept_only;
    dec_buttons(d, &two, &accept_only);
    int ty = DEC_BTN_Y + (DEC_BTN_H - lh(F_BODY)) / 2 + 1;
    if (two) {
      round_rect(fb, 12, DEC_BTN_Y, 104, DEC_BTN_H, 10, LINE);
      ui_fit(F_BODY, d->no, 96, line, sizeof line);
      draw_text(fb, F_BODY, 64, ty, line, INK, ALIGN_CENTER);
      if (d->locked) {  // ainda há o que ler: o aceitar espera, e a tela diz por quê
        round_rect(fb, 124, DEC_BTN_Y, 104, DEC_BTN_H, 10, LINE);
        draw_text(fb, F_SMALL, 176, DEC_BTN_Y + (DEC_BTN_H - lh(F_SMALL)) / 2 + 1, "Leia até o fim", FAINT,
                  ALIGN_CENTER);
      } else {
        ui_round_grad(fb, 124, DEC_BTN_Y, 104, DEC_BTN_H, 10, top, bottom);
        ui_fit(F_BODY, d->yes, 96, line, sizeof line);
        draw_text(fb, F_BODY, 176, ty, line, on, ALIGN_CENTER);
      }
    } else if (accept_only) {
      ui_round_grad(fb, 12, DEC_BTN_Y, 216, DEC_BTN_H, 10, top, bottom);
      draw_text(fb, F_BODY, 120, ty, "Entendi", on, ALIGN_CENTER);
    } else {
      round_rect(fb, 12, DEC_BTN_Y, 216, DEC_BTN_H, 10, LINE);
      ui_fit(F_BODY, d->no, 200, line, sizeof line);
      draw_text(fb, F_BODY, 120, ty, line, INK, ALIGN_CENTER);
    }
  }
  bool shown_status = d->status && d->status[0];
  draw_text(fb, F_SMALL, p.block == BLK_BODY && p.pages > 1 ? 14 : 120, 218, shown_status ? d->status : dec_hint(d, &p),
            shown_status ? (d->warn ? WARN : MUTED) : FAINT, p.block == BLK_BODY && p.pages > 1 ? ALIGN_LEFT : ALIGN_CENTER);
  if (p.block == BLK_BODY && p.pages > 1) {  // 1/N: a página do `body`
    snprintf(line, sizeof line, "%d/%d", (d->page < p.pages ? d->page : p.pages - 1) + 1, p.pages);
    draw_text(fb, F_SMALL, 226, 218, line, INK, ALIGN_RIGHT);
  }
  ui_draw_wifi_badge(fb);
}

// ---- Respostas rápidas ---------------------------------------------------------------------------------------------
// Várias perguntas de escolha, uma por tela, com o cabeçalho dos pedidos (a cor de quem pergunta). Uma barra em
// segmentos diz em qual está; a última tela confere o que foi escolhido antes de mandar tudo de uma vez. O plano
// (qk_plan) serve ao desenho e ao toque, como o dos pedidos.

#define QK_BAR_Y 47    // a barra das etapas, logo abaixo do cabeçalho
#define QK_TOP 54      // onde começa a pergunta
#define QK_OPT_MIN 28  // o botão de opção mais baixo que ainda é um alvo bom de toque

typedef struct {
  bool review;      // a conferência: todas respondidas
  int title_n;      // linhas da pergunta (ou do título, na conferência)
  int by, opt_h, n; // as opções: a partir de `by`, `n` botões de `opt_h`
  int rows_y, row_h, rows;  // a conferência: uma linha por pergunta
} qk_plan_t;

static void qk_plan(const ui_quick_t *q, qk_plan_t *p) {
  const link_decision_t *x = q->x;
  memset(p, 0, sizeof *p);
  p->review = q->step >= x->step_count;
  if (p->review) {
    p->title_n = ui_count_lines(F_BODY, q->title, DEC_TEXT_W, 2);
    p->rows_y = QK_TOP + p->title_n * lh(F_BODY) + 8;
    p->row_h = lh(F_SMALL) + 3;
    p->rows = x->step_count;
    while (p->rows > 1 && p->rows_y + p->rows * p->row_h > DEC_BLOCK_END) p->rows--;
    return;
  }
  const link_dec_step_t *st = &x->steps[q->step];
  int n = p->n = st->option_count;
  // A pergunta toma até 3 linhas enquanto os botões continuam bons de tocar; senão 2 (o resto, com reticências).
  int lines = ui_count_lines(F_BODY, st->title, DEC_TEXT_W, 3);
  while (lines > 1 && DEC_OPT_END - (QK_TOP + lines * lh(F_BODY) + 6) < n * QK_OPT_MIN + (n - 1) * 4) lines--;
  p->title_n = lines;
  p->by = QK_TOP + lines * lh(F_BODY) + 6;
  p->opt_h = (DEC_OPT_END - p->by - (n - 1) * 4) / n;
  if (p->opt_h > 34) p->opt_h = 34;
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
  clear(fb);
  char line[160];
  uint32_t top, bottom;
  agent_rgb(q->who, &top, &bottom);
  uint16_t on = ui_on_gradient(top, bottom);
  int n = x->step_count;
  if (p.review) snprintf(line, sizeof line, "Confira e envie");
  else snprintf(line, sizeof line, "Pergunta %d de %d", q->step + 1, n);
  dec_header(fb, q->who, line, x->risk_high, top, bottom);

  // A barra das etapas: as respondidas na cor do agente, a da tela em tinta, as que faltam apagadas.
  int gap = 4, seg = (216 - (n - 1) * gap) / n;
  for (int i = 0; i < n; i++) {
    uint16_t c = i < q->step ? ui_mix(top, bottom, 1, 2) : i == q->step ? INK : LINE;
    round_rect(fb, 12 + i * (seg + gap), QK_BAR_Y, seg, 3, 1, c);
  }

  if (p.review) {
    ui_draw_wrapped(fb, F_BODY, 14, QK_TOP, DEC_TEXT_W, q->title, INK, p.title_n);
    round_rect(fb, 10, p.rows_y - 4, 220, p.rows * p.row_h + 6, 10, RAISED);
    for (int i = 0; i < p.rows; i++) {
      const link_dec_step_t *st = &x->steps[i];
      int pick = q->picks[i], y = p.rows_y + i * p.row_h;
      char answer[48], question[160];
      ui_fit(F_SMALL, pick >= 0 && pick < st->option_count ? st->options[pick] : "—", 112, answer, sizeof answer);
      int aw = text_w(F_SMALL, answer);
      char numbered[sizeof st->title + 16];  // número, ". " e a pergunta inteira; o ui_fit corta para a linha
      snprintf(numbered, sizeof numbered, "%d. %s", i + 1, st->title);
      ui_fit(F_SMALL, numbered, 212 - 8 - aw - 10, question, sizeof question);
      draw_text(fb, F_SMALL, 18, y, question, MUTED, ALIGN_LEFT);
      draw_text(fb, F_SMALL, 222, y, answer, INK, ALIGN_RIGHT);
    }
    if (p.rows < n) {  // não coube tudo: diz quantas ficaram de fora (todas vão juntas)
      snprintf(line, sizeof line, "+%d %s", n - p.rows, n - p.rows == 1 ? "resposta" : "respostas");
      draw_text(fb, F_SMALL, 222, p.rows_y + p.rows * p.row_h, line, FAINT, ALIGN_RIGHT);
    }
    int ty = DEC_BTN_Y + (DEC_BTN_H - lh(F_BODY)) / 2 + 1;
    round_rect(fb, 12, DEC_BTN_Y, 104, DEC_BTN_H, 10, LINE);
    draw_text(fb, F_BODY, 64, ty, "Refazer", INK, ALIGN_CENTER);
    ui_round_grad(fb, 124, DEC_BTN_Y, 104, DEC_BTN_H, 10, top, bottom);
    draw_text(fb, F_BODY, 176, ty, "Enviar", on, ALIGN_CENTER);
  } else {
    const link_dec_step_t *st = &x->steps[q->step];
    ui_draw_wrapped(fb, F_BODY, 14, QK_TOP, DEC_TEXT_W, st->title, INK, p.title_n);
    // As opções empilhadas; a realçada (a escolhida antes, ao voltar) leva o degradê do agente.
    for (int i = 0; i < p.n; i++) {
      int y = p.by + i * (p.opt_h + 4);
      if (i == q->selected) ui_round_grad(fb, 12, y, 216, p.opt_h, 10, top, bottom);
      else round_rect(fb, 12, y, 216, p.opt_h, 10, LINE);
      ui_fit(F_BODY, st->options[i], 196, line, sizeof line);
      draw_text(fb, F_BODY, 120, y + (p.opt_h - lh(F_BODY)) / 2 + 1, line, i == q->selected ? on : INK, ALIGN_CENTER);
    }
  }
  bool shown_status = q->status && q->status[0];
  draw_text(fb, F_SMALL, 120, 218, shown_status ? q->status : qk_hint(&p),
            shown_status ? (q->warn ? WARN : MUTED) : FAINT, ALIGN_CENTER);
  ui_draw_wifi_badge(fb);
}

ui_quick_hit_t ui_quick_hit(const ui_quick_t *q, int x, int y, int *option) {
  qk_plan_t p;
  qk_plan(q, &p);
  if (p.review) {
    if (y >= DEC_BTN_Y - 4 && y < DEC_BTN_Y + DEC_BTN_H + 6) return x >= 120 ? QUICK_HIT_SEND : QUICK_HIT_REDO;
    return QUICK_HIT_NONE;
  }
  for (int i = 0; i < p.n; i++) {
    int top = p.by + i * (p.opt_h + 4);
    if (y >= top - 2 && y < top + p.opt_h + 2) {
      *option = i;
      return QUICK_HIT_OPTION;
    }
  }
  return QUICK_HIT_NONE;
}

// A cor entre o fundo e a do agente: `k` 0..255 (0 = fundo).
static uint16_t fade_to_agent(int k) {
  const bool black = screen()->oled;
  const int bg[3] = {black ? 0 : 0x0f, black ? 0 : 0x0f, black ? 0 : 0x0e}, fg[3] = {0x5a, 0xa8, 0xff};
  int c[3];
  for (int i = 0; i < 3; i++) c[i] = bg[i] + (fg[i] - bg[i]) * k / 255;
  return rgb565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
}

void ui_draw_find(uint16_t *fb, const char *who, int seconds_left, float t) {
  clear(fb);
  // Três ondas saindo do centro, a mais nova forte e a mais velha quase apagada. Da maior para a menor: o miolo de
  // cada anel apaga o que está dentro dele, e as menores ficam por cima.
  const int cx = 120, cy = 50, start = 13, reach = 38, thick = 3;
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

  // O motivo: quem procura (ou "Alguém"), em até duas linhas.
  char title[96], line[96];
  snprintf(title, sizeof title, "%.30s está procurando este Charm", who && who[0] ? who : "Alguém");
  static const char *starts[8];
  static int lens[8];
  int n = ui_wrap(F_TITLE, title, 240 - 28, starts, lens, 8);
  int y = 104;
  for (int i = 0; i < n && i < 2; i++, y += lh(F_TITLE)) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    draw_text(fb, F_TITLE, 120, y, line, INK, ALIGN_CENTER);
  }
  // Como parar, e quando para sozinho.
  y += 6;
  n = ui_wrap(F_SMALL, HINT_FIND, 240 - 28, starts, lens, 8);
  for (int i = 0; i < n && i < 2; i++, y += lh(F_SMALL)) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    draw_text(fb, F_SMALL, 120, y, line, AGENT, ALIGN_CENTER);
  }
  snprintf(line, sizeof line, "Para sozinho em %d:%02d", seconds_left / 60, seconds_left % 60);
  draw_text(fb, F_SMALL, 120, 214, line, FAINT, ALIGN_CENTER);
}

// Ainda não conectado, como uma TV que pede para ser ligada a uma conta: o código sempre na tela, o que fazer com ele
// e dois botões, "Pedir para conectar" (o pedido vai a quem está com o agentes.chat aberto nesta internet) e "Ver QR
// Code". Com `show_qr`, o QR do link de confirmação no lugar das instruções. `note` diz o que deu o último pedido
// (`warn`: não deu certo, e o que fazer).
void ui_draw_pairing(uint16_t *fb, const char *user_code, const char *url, bool show_qr, const char *note, bool warn) {
  clear(fb);
  char shown[16], line[160];
  snprintf(shown, sizeof shown, "%.3s·%s", user_code, user_code + 3);  // K7Q·4ZP, como o app mostra
  if (show_qr) {
    draw_text(fb, F_BODY, 120, 8, "Leia com a câmera do celular", INK, ALIGN_CENTER);
    qr(fb, url, 30, 136);
    draw_text(fb, F_TITLE, 120, 172, shown, AGENT, ALIGN_CENTER);
    draw_text(fb, F_SMALL, 120, 200, "Confira este código no celular", MUTED, ALIGN_CENTER);
    draw_text(fb, F_SMALL, 120, 220, HINT_PAIR_QR, FAINT, ALIGN_CENTER);
    return;
  }
  draw_text(fb, F_BODY, 120, 8, "Não conectado ao agentes.chat", INK, ALIGN_CENTER);
  draw_text(fb, F_TITLE, 120, 32, shown, AGENT, ALIGN_CENTER);
  // A instrução, ou o que deu o pedido: até 5 linhas pequenas, acima dos botões.
  static const char *starts[16];
  static int lens[16];
  const char *text = note && note[0] ? note : "No agentes.chat, abra Dispositivos > Conectar > Agentes Charm e digite este código. Ou peça daqui:";
  uint16_t color = note && note[0] ? (warn ? WARN : OK) : MUTED;
  int n = ui_wrap(F_SMALL, text, 240 - 24, starts, lens, 16);
  int y = 64;
  for (int i = 0; i < n && y + lh(F_SMALL) <= 146; i++, y += lh(F_SMALL)) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    draw_text(fb, F_SMALL, 120, y, line, color, ALIGN_CENTER);
  }
  // Dois botões, um sobre o outro (o toque acerta a faixa inteira de cada um): ui_pairing_hit.
  round_rect(fb, 12, 148, 216, 32, 10, AGENT);
  draw_text(fb, F_BODY, 120, 155, "Pedir para conectar", ON_AGENT, ALIGN_CENTER);
  round_rect(fb, 12, 186, 216, 30, 10, LINE);
  draw_text(fb, F_BODY, 120, 192, "Ver QR Code", INK, ALIGN_CENTER);
  draw_text(fb, F_SMALL, 120, 222, HINT_PAIR, FAINT, ALIGN_CENTER);
}

ui_pairing_hit_t ui_pairing_hit(int x, int y) {
  if (x < 4 || x > 236) return PAIRING_HIT_NONE;
  if (y >= 142 && y < 183) return PAIRING_HIT_ASK;
  if (y >= 183 && y < 220) return PAIRING_HIT_QR;
  return PAIRING_HIT_NONE;
}

// ---- Telas do menu de ícones ---------------------------------------------------------------------------------------

void ui_draw_hint(uint16_t *fb, const char *hint) {
  char line[96];
  ui_fit(F_SMALL, hint, 220, line, sizeof line);
  draw_text(fb, F_SMALL, SCREEN_UNITS / 2, 214, line, FAINT, ALIGN_CENTER);
}

void ui_draw_volume(uint16_t *fb, int volume, const char *hint) {
  clear(fb);
  draw_text(fb, F_TITLE, SCREEN_UNITS / 2, 34, "Volume", INK, ALIGN_CENTER);
  char pct[8];
  snprintf(pct, sizeof pct, volume ? "%d%%" : "Mudo", volume);
  draw_text(fb, F_TITLE, SCREEN_UNITS / 2, 74, pct, volume ? AGENT : WARN, ALIGN_CENTER);
  // Dez degraus, de 10 em 10, crescendo da esquerda para a direita (o "-" e o "+" nas pontas: onde tocar).
  const int steps = 10, x0 = 40, w = SCREEN_UNITS - 2 * x0, gap = 4, bar = (w - (steps - 1) * gap) / steps, base = 156;
  for (int i = 0; i < steps; i++) {
    int h = 10 + i * 4, x = x0 + i * (bar + gap);
    round_rect(fb, x, base - h, bar, h, 2, volume >= (i + 1) * 10 ? AGENT : LINE);
  }
  draw_text(fb, F_TITLE, 20, base - 26, "-", MUTED, ALIGN_CENTER);
  draw_text(fb, F_TITLE, SCREEN_UNITS - 20, base - 26, "+", MUTED, ALIGN_CENTER);
  ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, 176, 212, hint, FAINT, 3);
}

void ui_draw_find_info(uint16_t *fb, const char *note, const char *hint) {
  clear(fb);
  draw_text(fb, F_TITLE, SCREEN_UNITS / 2, 22, "Encontrar", INK, ALIGN_CENTER);
  ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, 54, 212,
                         "Perdeu o Charm? No agentes.chat, abra Dispositivos e toque em Encontrar dispositivo: ele "
                         "toca alto até alguém tocar na tela.",
                         MUTED, 4);
  round_rect(fb, 12, 150, 216, 32, 10, AGENT);
  draw_text(fb, F_BODY, SCREEN_UNITS / 2, 157, "Testar o som", ON_AGENT, ALIGN_CENTER);
  if (note && note[0]) draw_text(fb, F_SMALL, SCREEN_UNITS / 2, 128, note, OK, ALIGN_CENTER);
  ui_draw_wrapped_center(fb, F_SMALL, SCREEN_UNITS / 2, 196, 212, hint, FAINT, 2);
}

bool ui_find_info_hit(int x, int y) { return x >= 4 && x < SCREEN_UNITS - 4 && y >= 144 && y < 188; }
