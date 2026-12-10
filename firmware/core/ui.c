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

#include <stdio.h>
#include <string.h>

#include "display.h"
#include "face.h"
#include "font.h"
#include "settings.h"
#include "sticker.h"
#include "update.h"

// Cores do tema escuro do agentes.chat (packages/ui/src/styles/tokens.css).
#define BG rgb565(0x0f, 0x0f, 0x0e)         // --bg
#define RAISED rgb565(0x1c, 0x1c, 0x1b)     // --raised
#define LINE rgb565(0x2b, 0x2b, 0x2a)       // --line sobre --raised
#define INK rgb565(0xef, 0xef, 0xec)        // --ink
#define MUTED rgb565(0xa3, 0xa3, 0x9e)      // --muted
#define FAINT rgb565(0x8f, 0x8f, 0x89)      // --faint
#define AGENT rgb565(0x5a, 0xa8, 0xff)      // --agent
#define AGENT_SOFT rgb565(0x11, 0x25, 0x3f) // --agent-soft
#define ON_AGENT rgb565(0x00, 0x20, 0x3f)   // --on-agent
#define OK rgb565(0x5f, 0xc4, 0x8a)         // --ok
#define WARN rgb565(0xe0, 0xa8, 0x4a)       // --warn
#define BAD rgb565(0xe0, 0x5f, 0x4f)        // --danger

#define MARGIN 10
#define ROW_H 26
#define LIST_TOP 40
#define LIST_BOTTOM 200
#define VISIBLE ((LIST_BOTTOM - LIST_TOP) / ROW_H)

void ui_draw_settings(uint16_t *fb, int selected, bool editing, bool touch) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  text_draw(fb, &font_title, 14, 11, "Ajustes", INK, ALIGN_LEFT);

  // A lista rola quando os itens não cabem; o selecionado fica sempre à vista.
  int first = selected >= VISIBLE ? selected - VISIBLE + 1 : 0;
  int rows = SET_COUNT - first < VISIBLE ? SET_COUNT - first : VISIBLE;
  fill_round(fb, MARGIN, LIST_TOP, 240 - 2 * MARGIN, rows * ROW_H, 10, RAISED);

  for (int r = 0; r < rows; r++) {
    int i = first + r, y = LIST_TOP + r * ROW_H;
    bool sel = i == selected;
    if (r > 0) fill_rect(fb, MARGIN + 12, y, 240 - 2 * MARGIN - 24, 1, LINE);
    if (sel) fill_round(fb, MARGIN + 2, y + 2, 240 - 2 * MARGIN - 4, ROW_H - 4, 8, AGENT_SOFT);
    int lw = text_draw(fb, &font_body, MARGIN + 12, y + 5, settings_label(i), sel ? INK : MUTED, ALIGN_LEFT);
    if (i == SET_UPDATE && update_pending()) fill_round(fb, MARGIN + 18 + lw, y + 10, 8, 8, 4, OK);

    char value[24];
    settings_value_text(i, value, sizeof value);
    int right = 240 - MARGIN - 12;
    if (sel && editing) {  // valor em edição: pílula na cor do agente
      int w = text_width(&font_body, value) + 16;
      fill_round(fb, right - w + 6, y + 4, w, ROW_H - 8, 9, AGENT);
      text_draw(fb, &font_body, right - 2, y + 5, value, ON_AGENT, ALIGN_RIGHT);
    } else {
      text_draw(fb, &font_body, right, y + 5, value, sel ? AGENT : FAINT, ALIGN_RIGHT);
    }
  }

  text_draw(fb, &font_small, 120, 214,
            touch ? (editing ? "Direita +  ·  esquerda -  ·  2 toques salva" : "Deslize · toque entra · direita sai")
                  : (editing ? "PLUS +  ·  BOOT -  ·  PWR ok" : "PLUS próximo · BOOT mudar · PWR sair"),
            FAINT,
            ALIGN_CENTER);
}

static void fit(const font_t *f, const char *in, int width, char *out, size_t size);

void ui_draw_menu(uint16_t *fb, const char *title, const char *const *labels, const char *const *values, int count,
                  int selected, const char *hint) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  text_draw(fb, &font_title, 14, 11, title, INK, ALIGN_LEFT);
  int first = selected >= VISIBLE ? selected - VISIBLE + 1 : 0;
  int rows = count - first < VISIBLE ? count - first : VISIBLE;
  if (rows > 0) fill_round(fb, MARGIN, LIST_TOP, 240 - 2 * MARGIN, rows * ROW_H, 10, RAISED);
  for (int r = 0; r < rows; r++) {
    int i = first + r, y = LIST_TOP + r * ROW_H;
    bool sel = i == selected;
    if (r > 0) fill_rect(fb, MARGIN + 12, y, 240 - 2 * MARGIN - 24, 1, LINE);
    if (sel) fill_round(fb, MARGIN + 2, y + 2, 240 - 2 * MARGIN - 4, ROW_H - 4, 8, AGENT_SOFT);
    char label[64];
    fit(&font_body, labels[i], values && values[i][0] ? 130 : 196, label, sizeof label);
    text_draw(fb, &font_body, MARGIN + 12, y + 5, label, sel ? INK : MUTED, ALIGN_LEFT);
    if (values && values[i][0])
      text_draw(fb, &font_small, 240 - MARGIN - 12, y + 7, values[i], sel ? AGENT : FAINT, ALIGN_RIGHT);
  }
  if (hint) text_draw(fb, &font_small, 120, 214, hint, FAINT, ALIGN_CENTER);
}

void ui_draw_message(uint16_t *fb, const char *title, const char *detail) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  text_draw(fb, &font_title, 120, 100, title, INK, ALIGN_CENTER);
  if (detail) text_draw(fb, &font_small, 120, 130, detail, MUTED, ALIGN_CENTER);
}

// ---- Wi-Fi --------------------------------------------------------------

#include <stdio.h>

#include "qrcodegen.h"
#include "wifi.h"

#define WHITE rgb565(0xff, 0xff, 0xff)
#define BLACK rgb565(0x00, 0x00, 0x00)


// O QR (qrcodegen, de Project Nayuki, MIT), centralizado com 2 módulos de margem branca de cada lado.
static void qr(uint16_t *fb, const char *text, int y, int max) {
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], temp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
  if (!qrcodegen_encodeText(text, temp, code, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, 10, qrcodegen_Mask_AUTO,
                            true))
    return;
  int n = qrcodegen_getSize(code);
  int scale = max / (n + 4);
  int side = scale * (n + 4), x0 = (SCREEN_W - side) / 2;
  fill_round(fb, x0, y, side, side, 6, WHITE);
  for (int qy = 0; qy < n; qy++)
    for (int qx = 0; qx < n; qx++)
      if (qrcodegen_getModule(code, qx, qy)) fill_rect(fb, x0 + (qx + 2) * scale, y + (qy + 2) * scale, scale, scale, BLACK);
}

void ui_draw_setup(uint16_t *fb) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  text_draw(fb, &font_body, 120, 10, "Configurar Wi-Fi", INK, ALIGN_CENTER);
  // Texto padrão de rede Wi-Fi em QR: a câmera do celular oferece entrar nela.
  char text[96];
  snprintf(text, sizeof text, "WIFI:T:WPA;S:%s;P:%s;;", wifi_setup_ssid(), wifi_setup_pass());
  qr(fb, text, 34, 132);
  char line[48];
  snprintf(line, sizeof line, "Rede  %s", wifi_setup_ssid());
  text_draw(fb, &font_body, 120, 172, line, INK, ALIGN_CENTER);
  snprintf(line, sizeof line, "Senha  %s", wifi_setup_pass());
  text_draw(fb, &font_body, 120, 192, line, AGENT, ALIGN_CENTER);
  text_draw(fb, &font_small, 120, 218, HINT_SETUP, FAINT, ALIGN_CENTER);
}

// Pontinho no canto superior direito: verde conectado, âmbar procurando, cinza sem rede.
void ui_draw_wifi_badge(uint16_t *fb) {
  wifi_status_t s = wifi_status();
  uint16_t c = s.state == WIFI_CONNECTED ? OK : s.state == WIFI_NO_NETWORKS ? FAINT : WARN;
  fill_round(fb, 216, 14, 10, 10, 5, c);
}

#define BODY 116
#define BODY_Y 52

// Corta o texto para caber em `width`, com reticências.
static void fit(const font_t *f, const char *in, int width, char *out, size_t size) {
  strlcpy(out, in, size);
  if (text_width(f, out) <= width) return;
  size_t n = strlen(out);
  while (n > 0) {
    do n--; while (n > 0 && (out[n] & 0xC0) == 0x80);  // volta um caractere UTF-8 inteiro
    out[n] = 0;
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s…", out);
    if (text_width(f, tmp) <= width) {
      strlcpy(out, tmp, size);
      return;
    }
  }
}

static ui_status_t status;
void ui_set_status(const ui_status_t *s) { status = *s; }

// Uma bateria em (x, y) de `w`×`h`: contorno, ponta e a carga. Carregando, a carga sobe e recomeça.
static void draw_battery(uint16_t *fb, int x, int y, int w, int h, const power_t *p, float t) {
  int b = h >= 30 ? 3 : 1, nub = h >= 30 ? 6 : 2;
  uint16_t edge = p->charging ? OK : p->percent <= 10 ? BAD : p->percent <= 20 ? WARN : INK;
  fill_round(fb, x, y, w, h, h >= 30 ? 8 : 3, edge);
  fill_round(fb, x + b, y + b, w - 2 * b, h - 2 * b, h >= 30 ? 6 : 2, BG);
  fill_round(fb, x + w, y + h / 3, nub, h - 2 * (h / 3), 1, edge);
  int in = w - 4 * b, level = p->percent;
  if (p->charging) {  // a carga anima de onde está até cheia
    float k = t / 1.6f - (int)(t / 1.6f);
    level = p->percent + (int)((100 - p->percent) * k);
  }
  int fw = in * (level < 4 ? 4 : level) / 100;
  fill_round(fb, x + 2 * b, y + 2 * b, fw, h - 4 * b, h >= 30 ? 4 : 1, edge);
}

// Barras do Wi-Fi: quatro, de baixo para cima.
static void draw_wifi(uint16_t *fb, int x, int y, int bars, bool server) {
  uint16_t on = bars < 0 ? FAINT : server ? INK : WARN;
  for (int i = 0; i < 4; i++) {
    int h = 3 + i * 3;
    fill_round(fb, x + i * 5, y + 12 - h, 3, h, 1, i < bars ? on : LINE);
  }
  if (bars < 0) {  // sem rede: um traço por cima
    for (int i = 0; i < 16; i++) fill_rect(fb, x + i, y + 11 - i * 11 / 15, 2, 2, BAD);
  }
}

static void draw_status(uint16_t *fb) {
  const power_t *p = &status.power;
  int right = 226;
  if (p->battery) {
    draw_battery(fb, right - 22, 8, 22, 12, p, status.t);
    char pct[8];
    snprintf(pct, sizeof pct, "%u%%", p->percent);
    right -= 28;
    right -= text_draw(fb, &font_small, right, 6, pct, p->charging ? OK : p->percent <= 20 ? WARN : MUTED, ALIGN_RIGHT);
  } else if (p->usb) {
    right -= text_draw(fb, &font_small, right, 6, "USB", MUTED, ALIGN_RIGHT);
  }
  draw_wifi(fb, right - 26, 8, status.wifi_bars, status.server);
  if (status.update) {  // versão nova: um círculo verde com uma seta para cima
    int cx = right - 40, cy = 14;
    fill_round(fb, cx - 7, cy - 7, 14, 14, 7, OK);
    fill_rect(fb, cx - 1, cy - 3, 2, 7, BG);
    for (int k = 0; k < 4; k++) fill_rect(fb, cx - k, cy - 4 + k, 2 * k + 1, 1, BG);
    right -= 18;
  }
  if (status.muted) text_draw(fb, &font_small, right - 34, 6, "mudo", FAINT, ALIGN_RIGHT);
  if (status.clock[0]) text_draw(fb, &font_small, 14, 6, status.clock, MUTED, ALIGN_LEFT);
}

void ui_draw_charging(uint16_t *fb, const power_t *p, float t, const char *line) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  draw_battery(fb, 50, 66, 132, 64, p, t);
  char pct[8];
  snprintf(pct, sizeof pct, "%u%%", p->percent);
  text_draw(fb, &font_title, 120, 150, pct, INK, ALIGN_CENTER);
  if (line) text_draw(fb, &font_small, 120, 180, line, p->charging ? OK : MUTED, ALIGN_CENTER);
}

#define AGENT_TOP (BODY_Y - 28)
#define AGENT_BOTTOM (BODY_Y + BODY + 6)

static void draw_agent_area(uint16_t *fb, const agent_t *a, bool done, const agent_pose_t *pose) {
  agent_draw(fb, a, (240 - BODY) / 2, BODY_Y, BODY, pose);
  (void)done;  // "terminou" do escolhido vai na legenda, em verde, e não por cima do rosto
  if (pose && pose->active && !pose->writing) {  // pensando: três pontos que acendem em sequência, acima da cabeça
    int x0 = (240 + BODY) / 2 - 14, y0 = BODY_Y - 22;
    for (int i = 0; i < 3; i++) {
      int lit = ((int)(pose->t * 4) % 3) == i;
      fill_round(fb, x0 + i * 11, y0 - (lit ? 2 : 0), 7, 7, 3, lit ? INK : MUTED);
    }
  }
}

void ui_draw_home_agent(uint16_t *fb, const agent_t *a, bool done, const agent_pose_t *pose, int *y0, int *y1) {
  fill_rect(fb, 0, AGENT_TOP, 240, AGENT_BOTTOM - AGENT_TOP, BG);
  draw_agent_area(fb, a, done, pose);
  *y0 = AGENT_TOP, *y1 = AGENT_BOTTOM;
}

void ui_draw_home(uint16_t *fb, const agent_t *a, int index, int count, const uint8_t *marks, const agent_pose_t *pose,
                  const char *caption, bool warn) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  draw_agent_area(fb, a, count > 0 && marks && marks[index] == 2, pose);
  text_draw(fb, &font_title, 120, BODY_Y + BODY + 10, a->name, INK, ALIGN_CENTER);
  if (caption && caption[0]) {
    char line[160];
    fit(&font_small, caption, 220, line, sizeof line);
    bool done = count > 0 && marks && marks[index] == 2;
    text_draw(fb, &font_small, 120, BODY_Y + BODY + 34, line, warn ? WARN : done ? OK : MUTED, ALIGN_CENTER);
  }
  if (count > 1) {  // carrossel: um ponto por agente, o escolhido mais largo e na cor dele; quem trabalha, em âmbar
    int gap = count > 10 ? 9 : 12, w = (count - 1) * gap + 14;
    int x = 120 - w / 2;
    for (int i = 0; i < count; i++) {
      if (i == index) {
        fill_round(fb, x, 226, 14, 6, 3, agent_accent(a));
        x += 14 + gap - 6;
      } else {
        uint16_t c = !marks ? LINE : marks[i] == 1 ? WARN : marks[i] == 2 ? OK : LINE;
        fill_round(fb, x, 226, 6, 6, 3, c);
        x += gap;
      }
    }
  }
  draw_status(fb);
}

#define REPLY_TOP 66
#define REPLY_BOTTOM 212
#define REPLY_LINES 32

// Quebra `text` em linhas de até `width` pixels, por palavra. Devolve quantas linhas.
static int wrap(const font_t *f, const char *text, int width, const char **starts, int *lens, int max) {
  int count = 0;
  const char *p = text;
  char buf[256];
  while (*p && count < max) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *line = p, *end = p, *best = NULL;
    for (;;) {
      const char *q = end;
      while (*q && *q != ' ' && *q != '\n') q++;  // fim da próxima palavra
      int n = (int)(q - line);
      if (n >= (int)sizeof buf) n = sizeof buf - 1;
      memcpy(buf, line, n);
      buf[n] = 0;
      if (text_width(f, buf) > width) break;
      best = q;
      if (!*q || *q == '\n') break;
      end = q + 1;
    }
    if (!best) {  // uma palavra maior que a linha: corta pelos caracteres
      best = line;
      do {
        const char *next = best + 1;
        while ((*next & 0xC0) == 0x80) next++;
        int n = (int)(next - line);
        memcpy(buf, line, n);
        buf[n] = 0;
        if (text_width(f, buf) > width && best > line) break;
        best = next;
      } while (*best && *best != ' ');
    }
    starts[count] = line;
    lens[count] = (int)(best - line);
    count++;
    p = best;
    if (*p == '\n') p++;
  }
  return count;
}

int ui_draw_reply(uint16_t *fb, const agent_t *a, const agent_pose_t *face, const char *subtitle, bool warn,
                  const char *text, int page, const char *hint) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  ui_draw_reply_face(fb, a, face);
  char line[160];
  fit(&font_title, a->name, 240 - 66 - 24, line, sizeof line);
  text_draw(fb, &font_title, 66, 16, line, INK, ALIGN_LEFT);
  if (subtitle) {
    fit(&font_small, subtitle, 240 - 66 - 10, line, sizeof line);
    text_draw(fb, &font_small, 66, 40, line, warn ? WARN : MUTED, ALIGN_LEFT);
  }
  BIG_STATIC static const char *starts[REPLY_LINES * 8];
  BIG_STATIC static int lens[REPLY_LINES * 8];
  int n = wrap(&font_body, text ? text : "", 240 - 2 * 14, starts, lens, REPLY_LINES * 8);
  int per = (REPLY_BOTTOM - REPLY_TOP) / font_body.line_height;
  int pages = n ? (n + per - 1) / per : 1;
  if (page >= pages) page = pages - 1;
  for (int i = 0; i < per && page * per + i < n; i++) {
    int k = page * per + i, len = lens[k] < (int)sizeof line - 1 ? lens[k] : (int)sizeof line - 1;
    memcpy(line, starts[k], len);
    line[len] = 0;
    text_draw(fb, &font_body, 14, REPLY_TOP + i * font_body.line_height, line, INK, ALIGN_LEFT);
  }
  if (hint) text_draw(fb, &font_small, 14, 220, hint, FAINT, ALIGN_LEFT);
  if (pages > 1) {
    snprintf(line, sizeof line, "%d/%d", page + 1, pages);
    text_draw(fb, &font_small, 226, 220, line, FAINT, ALIGN_RIGHT);
  }
  ui_draw_wifi_badge(fb);
  return pages;
}

#define STICKER_SIDE 172  // o quadrado da figurinha, no alto da tela

void ui_draw_sticker_frame(uint16_t *fb, const agent_t *a, const char *mood, float t, int *y1) {
  fill_rect(fb, 0, 0, 240, STICKER_SIDE, BG);
  sticker_draw(fb, a, mood, t, (240 - STICKER_SIDE) / 2, 0, STICKER_SIDE);
  ui_draw_wifi_badge(fb);
  *y1 = STICKER_SIDE;
}

void ui_draw_sticker(uint16_t *fb, const agent_t *a, const char *mood, float t, const char *caption, const char *hint) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  int y1;
  ui_draw_sticker_frame(fb, a, mood, t, &y1);
  char line[160];
  fit(&font_title, a->name, 220, line, sizeof line);
  text_draw(fb, &font_title, 120, STICKER_SIDE + 2, line, INK, ALIGN_CENTER);
  fit(&font_small, caption, 220, line, sizeof line);
  text_draw(fb, &font_small, 120, STICKER_SIDE + 28, line, MUTED, ALIGN_CENTER);
  if (hint) text_draw(fb, &font_small, 120, 220, hint, FAINT, ALIGN_CENTER);
}

void ui_draw_reply_face(uint16_t *fb, const agent_t *a, const agent_pose_t *pose) {
  fill_rect(fb, 0, 0, 62, 62, BG);
  agent_draw(fb, a, 14, 16, 40, pose);
}

void fill_round_bar(uint16_t *fb, int percent) {
  fill_round(fb, 30, 160, 180, 10, 5, LINE);
  fill_round(fb, 30, 160, 180 * (percent < 3 ? 3 : percent) / 100, 10, 5, AGENT);
}

void ui_draw_update_offer(uint16_t *fb, const char *title, const char *detail, const char *current) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  text_draw(fb, &font_title, 120, 70, title, INK, ALIGN_CENTER);
  char line[160];
  fit(&font_small, detail, 210, line, sizeof line);
  text_draw(fb, &font_small, 120, 104, line, MUTED, ALIGN_CENTER);
  char now[48];
  snprintf(now, sizeof now, "Agora: %s", current);
  text_draw(fb, &font_small, 120, 128, now, FAINT, ALIGN_CENTER);
  text_draw(fb, &font_small, 120, 200, HINT_UPDATE, FAINT, ALIGN_CENTER);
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

// Quantas linhas `text` ocupa em `width` (no máximo `max`).
static int count_lines(const font_t *f, const char *text, int width, int max) {
  static const char *starts[24];
  static int lens[24];
  int n = wrap(f, text ? text : "", width, starts, lens, max < 24 ? max : 24);
  return n;
}

// Desenha `text` quebrado em até `max` linhas. Devolve quantas desenhou.
static int draw_wrapped(uint16_t *fb, const font_t *f, int x, int y, int width, const char *text, uint16_t color,
                        int max) {
  static const char *starts[24];
  static int lens[24];
  char line[160];
  int n = wrap(f, text ? text : "", width, starts, lens, max < 24 ? max : 24);
  for (int i = 0; i < n; i++) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    text_draw(fb, f, x, y + i * f->line_height, line, color, ALIGN_LEFT);
  }
  return n;
}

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
  p->title_n = count_lines(&font_body, d->title, DEC_TEXT_W, plain ? 3 : 2);
  y += p->title_n * font_body.line_height + 3;
  if (x && x->where[0]) {
    p->where_y = y;
    p->where_n = count_lines(&font_small, x->where, DEC_TEXT_W, 2);
    y += p->where_n * font_small.line_height + 3;
  }
  if (!decide && x->why_app[0]) {
    p->why_y = y;
    p->why_n = count_lines(&font_body, x->why_app, DEC_TEXT_W - 16, 3);
    y += p->why_n * font_body.line_height + 12;
  }
  int end = options ? DEC_OPT_END : DEC_BLOCK_END;
  if (options) {
    p->block = BLK_OPTIONS;
    int n = x->option_count;
    // Uma linha do porquê, se sobrar lugar para os botões com a altura cheia.
    if (d->detail && d->detail[0] && end - (y + font_small.line_height) >= n * 30 + (n - 1) * 4) {
      p->detail_y = y;
      p->detail_n = 1;
      y += font_small.line_height + 4;
    }
    p->by = y;
    p->opt_h = (end - y - (n - 1) * 4) / n;
    if (p->opt_h > 34) p->opt_h = 34;
  } else if (body && (decide || end - y >= 2 * font_small.line_height + 10 + 12)) {
    p->block = BLK_BODY;
    int n = p->body_n = wrap(&font_small, x->body, DEC_BODY_W, dec_starts, dec_lens, DEC_BODY_MAX);
    // O porquê (uma linha) só entra se o texto ainda couber numa página com ele: não custa páginas a quem lê.
    int with_detail = (end - (y + font_small.line_height + 3) - 10) / font_small.line_height;
    if (d->detail && d->detail[0] && decide && n <= with_detail) {
      p->detail_y = y;
      p->detail_n = 1;
      y += font_small.line_height + 3;
    }
    p->by = y;
    p->bh = end - y;
    p->per_page = (p->bh - 10) / font_small.line_height;
    p->pages = n ? (n + p->per_page - 1) / p->per_page : 1;
  } else if (proposal) {
    p->block = change ? BLK_CHANGE : BLK_PROPOSAL;
    p->by = y;
    p->bh = end - y;
  } else if (lines) {
    p->block = BLK_LINES;
    p->by = y;
    p->bh = 10 + x->line_count * font_small.line_height;
    y += p->bh + 4;
  }
  if (p->block == BLK_LINES || plain) {  // o resto da tela é o porquê
    p->detail_y = y;
    p->detail_n = d->detail && d->detail[0] ? (end - y) / font_small.line_height : 0;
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

// Misturas de cores em 0xRRGGBB, para o degradê.
static uint16_t mix565(uint32_t a, uint32_t b, int k, int of) {
  int c[3];
  for (int i = 0; i < 3; i++) {
    int sh = 16 - 8 * i, ca = (a >> sh) & 255, cb = (b >> sh) & 255;
    c[i] = ca + (cb - ca) * k / of;
  }
  return rgb565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
}

// Retângulo arredondado em degradê vertical, do alto à base.
static void fill_round_grad(uint16_t *fb, int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom) {
  for (int j = 0; j < h; j++) {
    uint16_t c = mix565(top, bottom, j, h > 1 ? h - 1 : 1);
    for (int i = 0; i < w; i++) {
      int dx = i < r ? r - i : (i >= w - r ? i - (w - r - 1) : 0);
      int dy = j < r ? r - j : (j >= h - r ? j - (h - r - 1) : 0);
      int px = x + i, py = y + j;
      if (dx * dx + dy * dy <= r * r && px >= 0 && px < 240 && py >= 0 && py < 240) fb[py * 240 + px] = c;
    }
  }
}

// O texto sobre o degradê: escuro nas cores claras, branco nas escuras.
static uint16_t on_gradient(uint32_t top, uint32_t bottom) {
  static const int weight[3] = {299, 587, 114};  // luminosidade de R, G e B
  int sum = 0;
  for (int i = 0; i < 3; i++) {
    int sh = 16 - 8 * i;
    sum += weight[i] * (int)(((top >> sh) & 255) + ((bottom >> sh) & 255)) / 2;
  }
  return sum / 1000 > 150 ? rgb565(0x10, 0x16, 0x1d) : rgb565(0xff, 0xff, 0xff);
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
  agent_draw(fb, a, x, y, s, NULL);
}

// Uma seta para a direita (antes → depois), com o centro em (cx, cy).
static void draw_arrow(uint16_t *fb, int cx, int cy, uint16_t c) {
  fill_rect(fb, cx - 12, cy - 1, 18, 3, c);
  for (int i = 0; i < 7; i++) fill_rect(fb, cx + 3 + i, cy - 7 + i, 1, 15 - 2 * i, c);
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

void ui_draw_decision(uint16_t *fb, const ui_decision_t *d) {
  const link_decision_t *x = d->x;
  dec_plan_t p;
  dec_plan(d, &p);
  fill_rect(fb, 0, 0, 240, 240, BG);
  char line[160];
  uint32_t top, bottom;
  agent_rgb(d->who, &top, &bottom);
  uint16_t on = on_gradient(top, bottom);

  // Cabeçalho: o degradê do agente, o rosto num ladrilho escuro (o corpo tem a mesma cor da faixa), o nome e, embaixo,
  // "Precisa de você" e o selo de risco.
  fill_round_grad(fb, 8, DEC_HDR_Y, 224, DEC_HDR_H, 12, top, bottom);
  fill_round(fb, 13, DEC_HDR_Y + 4, 32, 32, 9, BG);
  agent_draw(fb, d->who, 16, DEC_HDR_Y + 7, 26, NULL);
  fit(&font_body, d->who->name, 232 - 52 - 28, line, sizeof line);
  text_draw(fb, &font_body, 52, DEC_HDR_Y + 2, line, on, ALIGN_LEFT);
  text_draw(fb, &font_small, 52, DEC_HDR_Y + 21, "Precisa de você", on, ALIGN_LEFT);
  if (x && x->risk_high) {
    int w = text_width(&font_small, "Risco alto") + 14;
    // Um selo discreto: fundo vinho e texto vermelho claro (claro de ver, sem gritar).
    fill_round(fb, 226 - w, DEC_HDR_Y + 21, w, 17, 8, BG);
    fill_round(fb, 227 - w, DEC_HDR_Y + 22, w - 2, 15, 7, rgb565(0x3a, 0x16, 0x14));
    text_draw(fb, &font_small, 226 - w / 2, DEC_HDR_Y + 21, "Risco alto", rgb565(0xff, 0x8a, 0x78), ALIGN_CENTER);
  }

  draw_wrapped(fb, &font_body, 14, p.title_y, DEC_TEXT_W, d->title, INK, p.title_n);
  if (p.where_n) draw_wrapped(fb, &font_small, 14, p.where_y, DEC_TEXT_W, x->where, INK, p.where_n);
  if (p.why_n) {  // por que isto fica no app: o cartão com a barra âmbar
    int h = p.why_n * font_body.line_height + 8;
    fill_round(fb, 10, p.why_y, 220, h, 8, RAISED);
    fill_rect(fb, 10, p.why_y + 6, 3, h - 12, WARN);
    draw_wrapped(fb, &font_body, 20, p.why_y + 4, DEC_TEXT_W - 16, x->why_app, INK, p.why_n);
  }
  if (p.detail_n) draw_wrapped(fb, &font_small, 14, p.detail_y, DEC_TEXT_W, d->detail, MUTED, p.detail_n);

  switch (p.block) {
    case BLK_BODY: {
      fill_round(fb, 10, p.by, 220, p.bh, 10, RAISED);
      int n = p.body_n;
      int page = d->page < p.pages ? d->page : p.pages - 1;
      for (int i = 0; i < p.per_page && page * p.per_page + i < n; i++) {
        int k = page * p.per_page + i, len = dec_lens[k] < (int)sizeof line - 1 ? dec_lens[k] : (int)sizeof line - 1;
        memcpy(line, dec_starts[k], len);
        line[len] = 0;
        text_draw(fb, &font_small, 18, p.by + 5 + i * font_small.line_height, line, INK, ALIGN_LEFT);
      }
      if (p.pages > 1) {  // a barra de progresso: onde está esta página entre todas
        int track = p.bh - 16, thumb = track / p.pages < 6 ? 6 : track / p.pages;
        fill_round(fb, 222, p.by + 8, 3, track, 1, LINE);
        fill_round(fb, 222, p.by + 8 + (track - thumb) * page / (p.pages - 1), 3, thumb, 1, AGENT);
      }
      break;
    }
    case BLK_PROPOSAL: {
      // O cartão como no app: a miniatura e, ao lado, as linhas do servidor (@handle · papel, Pensa com…, canais).
      fill_round(fb, 10, p.by, 220, p.bh, 12, RAISED);
      int s = p.bh - 16 > 52 ? 52 : p.bh - 16;
      if (s < 40) s = 40;
      // A caixa da miniatura cobre o corpo e o que o acessório passa dele.
      draw_mini(fb, &x->look, 14, p.by + 4, s + 16, p.bh - 8, s);
      int tx = 14 + s + 16 + 6, tw = 228 - tx, ty = p.by + 6, rows = (p.bh - 10) / font_small.line_height;
      // Cabendo tudo, cada linha quebra como precisar; senão, uma linha só cada uma (com reticências).
      int need = 0;
      for (int i = 0; i < x->line_count; i++) need += count_lines(&font_small, x->lines[i], tw, 3);
      for (int i = 0; i < x->line_count && ty + font_small.line_height <= p.by + p.bh - 4; i++) {
        uint16_t color = i == 0 ? INK : MUTED;
        if (need <= rows) {
          ty += draw_wrapped(fb, &font_small, tx, ty, tw, x->lines[i], color, 3) * font_small.line_height;
        } else {
          fit(&font_small, x->lines[i], tw, line, sizeof line);
          text_draw(fb, &font_small, tx, ty, line, color, ALIGN_LEFT);
          ty += font_small.line_height;
        }
      }
      break;
    }
    case BLK_CHANGE: {
      // Antes → depois, lado a lado, com a legenda embaixo de cada uma.
      fill_round(fb, 10, p.by, 220, p.bh, 12, RAISED);
      int bw = 80, gap = 36, bh = p.bh - 8 - font_small.line_height - 2, y = p.by + 4;
      int x0 = 120 - gap / 2 - bw, x1 = 120 + gap / 2;
      draw_mini(fb, &x->look_from, x0, y, bw, bh, DEC_MINI_MAX);
      draw_mini(fb, &x->look, x1, y, bw, bh, DEC_MINI_MAX);
      draw_arrow(fb, 120, y + bh / 2, MUTED);
      int ly = y + bh + 1;
      text_draw(fb, &font_small, x0 + bw / 2, ly, "Antes", FAINT, ALIGN_CENTER);
      text_draw(fb, &font_small, x1 + bw / 2, ly, "Depois", INK, ALIGN_CENTER);
      break;
    }
    case BLK_LINES: {
      fill_round(fb, 10, p.by, 220, p.bh, 10, RAISED);
      for (int i = 0; i < x->line_count; i++) {
        fit(&font_small, x->lines[i], DEC_TEXT_W - 8, line, sizeof line);
        text_draw(fb, &font_small, 18, p.by + 5 + i * font_small.line_height, line, i == 0 ? INK : MUTED, ALIGN_LEFT);
      }
      break;
    }
    case BLK_OPTIONS: {
      // De 2 a 4 botões empilhados; o realçado leva o degradê do agente (BOOT confirma, PLUS troca).
      for (int i = 0; i < x->option_count; i++) {
        int y = p.by + i * (p.opt_h + 4);
        if (i == d->selected) {
          fill_round_grad(fb, 12, y, 216, p.opt_h, 10, top, bottom);
        } else {
          fill_round(fb, 12, y, 216, p.opt_h, 10, LINE);
        }
        fit(&font_body, x->options[i], 196, line, sizeof line);
        text_draw(fb, &font_body, 120, y + (p.opt_h - font_body.line_height) / 2 + 1, line, i == d->selected ? on : INK,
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
    int ty = DEC_BTN_Y + (DEC_BTN_H - font_body.line_height) / 2 + 1;
    if (two) {
      fill_round(fb, 12, DEC_BTN_Y, 104, DEC_BTN_H, 10, LINE);
      fit(&font_body, d->no, 96, line, sizeof line);
      text_draw(fb, &font_body, 64, ty, line, INK, ALIGN_CENTER);
      if (d->locked) {  // ainda há o que ler: o aceitar espera, e a tela diz por quê
        fill_round(fb, 124, DEC_BTN_Y, 104, DEC_BTN_H, 10, LINE);
        text_draw(fb, &font_small, 176, DEC_BTN_Y + (DEC_BTN_H - font_small.line_height) / 2 + 1, "Leia até o fim", FAINT,
                  ALIGN_CENTER);
      } else {
        fill_round_grad(fb, 124, DEC_BTN_Y, 104, DEC_BTN_H, 10, top, bottom);
        fit(&font_body, d->yes, 96, line, sizeof line);
        text_draw(fb, &font_body, 176, ty, line, on, ALIGN_CENTER);
      }
    } else if (accept_only) {
      fill_round_grad(fb, 12, DEC_BTN_Y, 216, DEC_BTN_H, 10, top, bottom);
      text_draw(fb, &font_body, 120, ty, "Entendi", on, ALIGN_CENTER);
    } else {
      fill_round(fb, 12, DEC_BTN_Y, 216, DEC_BTN_H, 10, LINE);
      fit(&font_body, d->no, 200, line, sizeof line);
      text_draw(fb, &font_body, 120, ty, line, INK, ALIGN_CENTER);
    }
  }
  bool shown_status = d->status && d->status[0];
  text_draw(fb, &font_small, p.block == BLK_BODY && p.pages > 1 ? 14 : 120, 218, shown_status ? d->status : dec_hint(d, &p),
            shown_status ? (d->warn ? WARN : MUTED) : FAINT, p.block == BLK_BODY && p.pages > 1 ? ALIGN_LEFT : ALIGN_CENTER);
  if (p.block == BLK_BODY && p.pages > 1) {  // 1/N: a página do `body`
    snprintf(line, sizeof line, "%d/%d", (d->page < p.pages ? d->page : p.pages - 1) + 1, p.pages);
    text_draw(fb, &font_small, 226, 218, line, INK, ALIGN_RIGHT);
  }
  ui_draw_wifi_badge(fb);
}

// A cor entre o fundo e a do agente: `k` 0..255 (0 = fundo).
static uint16_t fade_to_agent(int k) {
  const int bg[3] = {0x0f, 0x0f, 0x0e}, fg[3] = {0x5a, 0xa8, 0xff};
  int c[3];
  for (int i = 0; i < 3; i++) c[i] = bg[i] + (fg[i] - bg[i]) * k / 255;
  return rgb565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
}

void ui_draw_find(uint16_t *fb, const char *who, int seconds_left, float t) {
  fill_rect(fb, 0, 0, 240, 240, BG);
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
    fill_round(fb, cx - r, cy - r, 2 * r, 2 * r, r, fade_to_agent(fade[big]));
    fill_round(fb, cx - r + thick, cy - r + thick, 2 * (r - thick), 2 * (r - thick), r - thick, BG);
    radius[big] = -1;
  }
  fill_round(fb, cx - 11, cy - 11, 22, 22, 11, AGENT);

  // O motivo: quem procura (ou "Alguém"), em até duas linhas.
  char title[96], line[96];
  snprintf(title, sizeof title, "%.30s está procurando este Charm", who && who[0] ? who : "Alguém");
  static const char *starts[8];
  static int lens[8];
  int n = wrap(&font_title, title, 240 - 28, starts, lens, 8);
  int y = 104;
  for (int i = 0; i < n && i < 2; i++, y += font_title.line_height) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    text_draw(fb, &font_title, 120, y, line, INK, ALIGN_CENTER);
  }
  // Como parar, e quando para sozinho.
  y += 6;
  n = wrap(&font_small, HINT_FIND, 240 - 28, starts, lens, 8);
  for (int i = 0; i < n && i < 2; i++, y += font_small.line_height) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    text_draw(fb, &font_small, 120, y, line, AGENT, ALIGN_CENTER);
  }
  snprintf(line, sizeof line, "Para sozinho em %d:%02d", seconds_left / 60, seconds_left % 60);
  text_draw(fb, &font_small, 120, 214, line, FAINT, ALIGN_CENTER);
}

// Ainda não conectado, como uma TV que pede para ser ligada a uma conta: o código sempre na tela, o que fazer com ele
// e dois botões, "Pedir para conectar" (o pedido vai a quem está com o agentes.chat aberto nesta internet) e "Ver QR
// Code". Com `show_qr`, o QR do link de confirmação no lugar das instruções. `note` diz o que deu o último pedido
// (`warn`: não deu certo, e o que fazer).
void ui_draw_pairing(uint16_t *fb, const char *user_code, const char *url, bool show_qr, const char *note, bool warn) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  char shown[16], line[160];
  snprintf(shown, sizeof shown, "%.3s·%s", user_code, user_code + 3);  // K7Q·4ZP, como o app mostra
  if (show_qr) {
    text_draw(fb, &font_body, 120, 8, "Leia com a câmera do celular", INK, ALIGN_CENTER);
    qr(fb, url, 30, 136);
    text_draw(fb, &font_title, 120, 172, shown, AGENT, ALIGN_CENTER);
    text_draw(fb, &font_small, 120, 200, "Confira este código no celular", MUTED, ALIGN_CENTER);
    text_draw(fb, &font_small, 120, 220, HINT_PAIR_QR, FAINT, ALIGN_CENTER);
    return;
  }
  text_draw(fb, &font_body, 120, 8, "Não conectado ao agentes.chat", INK, ALIGN_CENTER);
  text_draw(fb, &font_title, 120, 32, shown, AGENT, ALIGN_CENTER);
  // A instrução, ou o que deu o pedido: até 5 linhas pequenas, acima dos botões.
  static const char *starts[16];
  static int lens[16];
  const char *text = note && note[0] ? note : "No agentes.chat, abra Dispositivos > Conectar > Agentes Charm e digite este código. Ou peça daqui:";
  uint16_t color = note && note[0] ? (warn ? WARN : OK) : MUTED;
  int n = wrap(&font_small, text, 240 - 24, starts, lens, 16);
  int y = 64;
  for (int i = 0; i < n && y + font_small.line_height <= 146; i++, y += font_small.line_height) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    text_draw(fb, &font_small, 120, y, line, color, ALIGN_CENTER);
  }
  // Dois botões, um sobre o outro (o toque acerta a faixa inteira de cada um): ui_pairing_hit.
  fill_round(fb, 12, 148, 216, 32, 10, AGENT);
  text_draw(fb, &font_body, 120, 155, "Pedir para conectar", ON_AGENT, ALIGN_CENTER);
  fill_round(fb, 12, 186, 216, 30, 10, LINE);
  text_draw(fb, &font_body, 120, 192, "Ver QR Code", INK, ALIGN_CENTER);
  text_draw(fb, &font_small, 120, 222, HINT_PAIR, FAINT, ALIGN_CENTER);
}

ui_pairing_hit_t ui_pairing_hit(int x, int y) {
  if (x < 4 || x > 236) return PAIRING_HIT_NONE;
  if (y >= 142 && y < 183) return PAIRING_HIT_ASK;
  if (y >= 183 && y < 220) return PAIRING_HIT_QR;
  return PAIRING_HIT_NONE;
}
