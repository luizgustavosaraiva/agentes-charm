#include "ui_avisos.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui_apps.h"
#include "ui_kit.h"

// A fileira de botões no pé, como nos lembretes (ui_draw_reminder).
#define ROW_Y (WIDE ? APP_HINT_Y - 3 - APP_BUTTON_H : 172)

void ui_draw_notice(uint16_t *fb, const ui_notice_t *v, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  // Quem mandou em cima (o rosto pequeno pula no primeiro segundo), o texto no meio e o Ok embaixo.
  const int face = WIDE ? 30 : 46, top = WIDE ? 2 : 8, name_x = 12 + face + 8;
  agent_pose_t pose = {0};
  bool hop_now = v->t < 1.2f;
  agent_idle_pose(v->t, 3, hop_now, &pose);
  if (hop_now) pose.expression = v->urgent ? "surprised" : NULL;
  int hop = hop_now ? (int)lroundf(fabsf(sinf(v->t * 7)) * (WIDE ? 3 : 5)) : 0;
  ui_draw_mini(fb, v->who, 12, top - hop + (WIDE ? 0 : 2), face, face, face - (WIDE ? 6 : 8), &pose);
  char line[96], sub[80];
  ui_fit(WIDE ? F_BODY : F_TITLE, v->who->name, UW - name_x - 10, line, sizeof line);
  int name_y = top + (WIDE ? 1 : 4);
  draw_text(fb, WIDE ? F_BODY : F_TITLE, name_x, name_y, line, INK, ALIGN_LEFT);
  snprintf(sub, sizeof sub, "%s%s%s", v->urgent ? "Urgente" : "Aviso", v->when && v->when[0] ? " · " : "",
           v->when ? v->when : "");
  int sub_y = name_y + lh(WIDE ? F_BODY : F_TITLE);
  ui_fit(F_SMALL, sub, UW - name_x - 10, line, sizeof line);
  draw_text(fb, F_SMALL, name_x, sub_y, line, v->urgent ? WARN : MUTED, ALIGN_LEFT);
  int text_y = sub_y + lh(F_SMALL) + (WIDE ? 4 : 12);
  int lines = (ROW_Y - 6 - text_y) / lh(F_BODY);
  ui_draw_wrapped(fb, F_BODY, 16, text_y, UW - 32, v->text, INK, lines < 1 ? 1 : lines);
  static const char *const LABELS[] = {"Ok"};
  ui_app_buttons(fb, ROW_Y, LABELS, 1, 0, v->focus, out);
  ui_app_hint(fb, v->hint, NULL);
}

void ui_draw_focus(uint16_t *fb, const ui_focus_t *v, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  ui_app_title(fb, "Foco");
  int y = WIDE ? 4 + lh(F_BODY) : 40;
  draw_text(fb, F_TITLE, UW / 2, y, "Em foco", INK, ALIGN_CENTER);
  y += lh(F_TITLE);
  char line[64];
  if (v->since && v->since[0]) {
    snprintf(line, sizeof line, "desde %s", v->since);
    draw_text(fb, F_BODY, UW / 2, y, line, MUTED, ALIGN_CENTER);
    y += lh(F_BODY);
  }
  y += WIDE ? 2 : 10;
  // O que espera, numa faixa: o número que a pessoa vai ver ao sair.
  const int card_h = lh(F_BODY) + (WIDE ? 6 : 12);
  round_rect(fb, 16, y, UW - 32, card_h, 10, RAISED);
  if (v->waiting && v->waiting[0]) snprintf(line, sizeof line, "%s esperando", v->waiting);
  else snprintf(line, sizeof line, "Nada esperando");
  char fit[64];
  ui_fit(F_BODY, line, UW - 48, fit, sizeof fit);
  draw_text(fb, F_BODY, UW / 2, y + (card_h - lh(F_BODY)) / 2, fit, v->waiting && v->waiting[0] ? OK : MUTED,
            ALIGN_CENTER);
  y += card_h + (WIDE ? 2 : 8);
  int room = (ROW_Y - 4 - y) / lh(F_SMALL);
  if (room > 0)
    ui_draw_wrapped_center(fb, F_SMALL, UW / 2, y, UW - 28,
                           "Só avisos urgentes tocam. Lembretes e alarmes, como sempre.", FAINT,
                           room > 2 ? 2 : room);
  static const char *const LABELS[] = {"Sair do foco"};
  ui_app_buttons(fb, ROW_Y, LABELS, 1, 0, v->focus, out);
  ui_app_hint(fb, v->hint, NULL);
}

void ui_draw_focus_left(uint16_t *fb, const char *counts, const char *hint, int focus, app_buttons_t *out) {
  clear(fb);
  out->count = 0;
  ui_app_title(fb, "Saiu do foco");
  bool any = counts && counts[0];
  int y = WIDE ? 6 + lh(F_BODY) : 56;
  y += lh(F_BODY) * ui_draw_wrapped_center(fb, F_BODY, UW / 2, y, UW - 28,
                                           any ? "Enquanto você estava em foco:" : "Nada esperou enquanto você estava em foco.",
                                           MUTED, 2);
  if (any) {
    char fit[64];
    ui_fit(F_TITLE, counts, UW - 28, fit, sizeof fit);
    draw_text(fb, F_TITLE, UW / 2, y + (WIDE ? 2 : 8), fit, INK, ALIGN_CENTER);
  }
  static const char *const SEE[] = {"Ver"}, *const OK_LABEL[] = {"Ok"};
  ui_app_buttons(fb, ROW_Y, any ? SEE : OK_LABEL, 1, 0, focus, out);
  ui_app_hint(fb, hint, NULL);
}
