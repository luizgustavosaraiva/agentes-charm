#include "screen.h"

#include <math.h>

#include "board_info.h"
#include "font.h"
#include "os.h"

// Na tela redonda o quadro é um quadrado de 69% do diâmetro: o inscrito seria 70,7%, e a diferença é a folga que
// afasta os cantos do quadro da borda (o vidro e a moldura cobrem um pouco do círculo). Os cantos do quadro ficam
// quase sempre vazios (os cartões e botões têm cantos redondos), e 69% ainda dá as 240 unidades do desenho com as
// letras --hd na redonda de 466 (com 68%, 237: uma linha a menos por página nos pedidos).
#define ROUND_FILL_PCT 69

static screen_t now;
static int width_um;

const screen_t *screen(void) { return &now; }

void screen_init(void) {
  const board_display_t *d = &board()->display;
  now.w = d->w, now.h = d->h;
  now.round = d->round, now.oled = d->oled;
  width_um = d->width_um > 0 ? d->width_um : 27720;  // sem a medida, a de uma tela de 1,54"
  now.px_per_mm = (int)((int64_t)d->w * 100000 / width_um);
  const font_jogo_t *jogo = font_jogo(now.px_per_mm);
  now.unit_q8 = jogo->unit_q8;
  if (d->round) {
    int side = (d->w < d->h ? d->w : d->h) * ROUND_FILL_PCT / 100;
    now.frame = (rect_t){(d->w - side) / 2, (d->h - side) / 2, side, side};
  } else {
    now.frame = (rect_t){0, 0, d->w, d->h};
  }
  now.uw = now.frame.w * 256 / now.unit_q8;
  now.uh = now.frame.h * 256 / now.unit_q8;
  // A forma: redonda; deitada quando é mais larga que alta (5:4 ou mais) E baixa demais para as telas em coluna
  // (menos de SCREEN_COLUMN_UH unidades: o agente vai para a esquerda); quadrada no resto, inclusive uma deitada alta
  // (320×240), que só ganha largura.
  now.form = d->round                                                  ? SCREEN_ROUND
             : d->w * 4 >= d->h * 5 && now.uh < SCREEN_COLUMN_UH ? SCREEN_WIDE
                                                                  : SCREEN_SQUARE;
  if (jogo->set.body->line_height != (jogo->unit_q8 > 256 ? FONT_BODY_LINE_HD : FONT_BODY_LINE))
    LOGE("tela", "FONT_BODY_LINE (font.h) não confere com as letras geradas: a escolha pela densidade erra");
  static const char *const FORMS[] = {"quadrada", "deitada", "redonda"};
  LOGI("tela", "%dx%d %s%s, %d,%02d px/mm; quadro de %dx%d unidades em (%d, %d), %d,%02d px por unidade", now.w,
       now.h, FORMS[now.form], now.oled ? " AMOLED" : "", now.px_per_mm / 100, now.px_per_mm % 100, now.uw, now.uh,
       now.frame.x, now.frame.y, now.unit_q8 / 256, now.unit_q8 % 256 * 100 / 256);
}

// Arredonda para o mais perto, nos dois sentidos (um deslocamento negativo vale o mesmo que o positivo).
static int div_round(int64_t a, int b) { return (int)(a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b)); }

int su(int units) { return div_round((int64_t)units * now.unit_q8, 256); }
int sx(int ux) { return now.frame.x + su(ux); }
int sy(int uy) { return now.frame.y + su(uy); }
int us(int px) { return div_round((int64_t)px * 256, now.unit_q8); }

void screen_to_units(int *x, int *y) {
  *x = us(*x - now.frame.x);
  *y = us(*y - now.frame.y);
}

int screen_um_px(int um) { return div_round((int64_t)um * now.w, width_um); }
int screen_um_units(int um) { return us(screen_um_px(um)); }

int screen_touch_min(void) { return screen_um_units(TOUCH_MIN_UM); }

int screen_touch_min_ceil(void) {
  int px = (TOUCH_MIN_UM * now.w + width_um - 1) / width_um;
  return (px * 256 + now.unit_q8 - 1) / now.unit_q8;
}

void screen_circle(int *cx, int *cy, int *r) {
  *cx = us(now.w / 2 - now.frame.x);
  *cy = us(now.h / 2 - now.frame.y);
  *r = us((now.w < now.h ? now.w : now.h) / 2);
}

void screen_band(int y0, int y1, int inset, int *x0, int *x1) {
  int left = us(-now.frame.x), right = us(now.w - now.frame.x);
  if (now.round) {
    int cx = (left + right) / 2, cy = us(now.h / 2 - now.frame.y), r = us((now.w < now.h ? now.w : now.h) / 2);
    int dy0 = y0 - cy < 0 ? cy - y0 : y0 - cy, dy1 = y1 - cy < 0 ? cy - y1 : y1 - cy;
    int dy = dy0 > dy1 ? dy0 : dy1;
    int half = dy >= r ? 0 : (int)sqrtf((float)(r * r - dy * dy));
    left = cx - half, right = cx + half;
  }
  *x0 = left + inset;
  *x1 = right - inset;
  if (*x1 < *x0) *x0 = *x1 = (left + right) / 2;
}
