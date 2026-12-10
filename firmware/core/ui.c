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

void ui_draw_decision(uint16_t *fb, const agent_t *a, const char *title, const char *detail, const char *yes,
                      const char *no, const char *status, bool warn) {
  fill_rect(fb, 0, 0, 240, 240, BG);
  ui_draw_reply_face(fb, a, NULL);
  char line[160];
  fit(&font_title, a->name, 240 - 66 - 24, line, sizeof line);
  text_draw(fb, &font_title, 66, 16, line, INK, ALIGN_LEFT);
  text_draw(fb, &font_small, 66, 40, "Precisa de você", WARN, ALIGN_LEFT);
  // O pedido (até 3 linhas) e, menor, o porquê (o que couber até os botões).
  static const char *starts[16];
  static int lens[16];
  int y = 70;
  int n = wrap(&font_body, title ? title : "", 240 - 28, starts, lens, 16);
  for (int i = 0; i < n && i < 3; i++, y += font_body.line_height) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    text_draw(fb, &font_body, 14, y, line, INK, ALIGN_LEFT);
  }
  y += 4;
  n = wrap(&font_small, detail ? detail : "", 240 - 28, starts, lens, 16);
  for (int i = 0; i < n && y + font_small.line_height <= 168; i++, y += font_small.line_height) {
    int len = lens[i] < (int)sizeof line - 1 ? lens[i] : (int)sizeof line - 1;
    memcpy(line, starts[i], len);
    line[len] = 0;
    text_draw(fb, &font_small, 14, y, line, MUTED, ALIGN_LEFT);
  }
  // Dois botões: recusar à esquerda, aceitar à direita (o toque acerta qualquer ponto da metade).
  fill_round(fb, 12, 174, 104, 34, 10, LINE);
  fill_round(fb, 124, 174, 104, 34, 10, OK);
  text_draw(fb, &font_body, 64, 180, no, INK, ALIGN_CENTER);
  text_draw(fb, &font_body, 176, 180, yes, BG, ALIGN_CENTER);
  text_draw(fb, &font_small, 120, 218, status && status[0] ? status : HINT_DECISION,
            status && status[0] ? (warn ? WARN : MUTED) : FAINT, ALIGN_CENTER);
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
