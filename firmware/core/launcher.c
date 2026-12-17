#include "launcher.h"

#include <string.h>

#include "os.h"
#include "ui_kit.h"

#define GRID_TOP 26
#define GRID_BOTTOM (UH - 24)  // 216 nas telas de 240
#define DOTS_Y (UH - 16)
#define TILE_MIN_PX 36  // o menor ladrilho: 3 pixels por pixel da arte de 12×12

// Os ícones na ordem da grade (por posição); sem launcher_set_order, todos na ordem de icons.h.
static icon_t order[ICON_COUNT];
static int order_n = -1;

void launcher_set_order(const icon_t *ids, int n) {
  order_n = n < 0 ? 0 : n > ICON_COUNT ? ICON_COUNT : n;
  memcpy(order, ids, (size_t)order_n * sizeof *ids);
}

int launcher_count(void) { return order_n < 0 ? ICON_COUNT : order_n; }

icon_t launcher_icon(int pos) { return order_n < 0 ? (icon_t)pos : order[pos]; }

void launcher_plan(launcher_plan_t *p) {
  // Uma célula é um alvo de toque (7 mm de lado) e precisa caber o nome mais comprido e o menor ladrilho: numa tela
  // maior cabem mais por página, numa menor elas viram mais páginas.
  int min = screen_touch_min(), area = GRID_BOTTOM - GRID_TOP, label = 0;
  for (int i = 0; i < launcher_count(); i++) {
    int w = text_w(F_SMALL, icon_label(launcher_icon(i)));
    if (w > label) label = w;
  }
  int min_w = label + 2 > min ? label + 2 : min;
  int min_h = us(TILE_MIN_PX) + 4 + lh(F_SMALL) + 6;
  if (min_h < min) min_h = min;
  p->cols = UW / min_w;
  p->rows = area / min_h;
  if (p->cols < 1) p->cols = 1;
  if (p->rows < 1) p->rows = 1;
  p->per_page = p->cols * p->rows;
  p->pages = (launcher_count() + p->per_page - 1) / p->per_page;
  if (p->pages < 1) p->pages = 1;
  p->top = GRID_TOP;
  p->cell_w = UW / p->cols;
  p->cell_h = area / p->rows;
  int by_w = p->cell_w - 18, by_h = p->cell_h - lh(F_SMALL) - 6;
  p->tile = by_w < by_h ? by_w : by_h;
}

// A célula do ícone `slot` (posição na página): o canto e o tamanho.
static void cell_of(const launcher_plan_t *p, int slot, int *x, int *y) {
  *x = (slot % p->cols) * p->cell_w;
  *y = p->top + (slot / p->cols) * p->cell_h;
}

// O ladrilho e o nome do ícone `id` na célula do canto (cx, cy): `lit` realçado pelos botões, `pressed` com o dedo em
// cima.
static void draw_cell(uint16_t *fb, const launcher_plan_t *p, icon_t id, int cx, int cy, bool lit, bool pressed,
                      const icon_state_t *st) {
  char line[96];
  int label_h = lh(F_SMALL), block = p->tile + 4 + label_h;
  int tx = cx + (p->cell_w - p->tile) / 2, ty = cy + (p->cell_h - block) / 2;
  if (pressed) round_rect(fb, cx + 2, cy + 2, p->cell_w - 4, p->cell_h - 4, 12, RAISED);
  if (lit) round_rect(fb, tx - 4, ty - 4, p->tile + 8, p->tile + 8, p->tile * 28 / 100 + 4, INK);
  icon_draw(fb, id, tx, ty, p->tile, st);
  ui_fit(F_SMALL, icon_label(id), p->cell_w - 2, line, sizeof line);
  draw_text(fb, F_SMALL, cx + p->cell_w / 2, ty + p->tile + 4, line, lit || pressed ? INK : MUTED, ALIGN_CENTER);
}

// As células da página `page`; com `targets`, cada uma vira um alvo de toque (o alvo é a posição na grade).
static void draw_grid(uint16_t *fb, const launcher_plan_t *p, int page, int focus, const icon_state_t *states,
                      bool targets) {
  for (int slot = 0; slot < p->per_page; slot++) {
    int pos = page * p->per_page + slot;
    if (pos >= launcher_count()) break;
    icon_t id = launcher_icon(pos);
    int cx, cy;
    cell_of(p, slot, &cx, &cy);
    draw_cell(fb, p, id, cx, cy, pos == focus, false, &states[id]);
    if (targets) ui_target(pos, icon_label(id), cx, cy, p->cell_w, p->cell_h);
  }
}

void ui_draw_launcher(uint16_t *fb, int page, int focus, const icon_state_t *states, const char *hint) {
  launcher_plan_t p;
  launcher_plan(&p);
  clear(fb);
  char line[96];
  int left, right;
  screen_band(6, 6 + lh(F_SMALL), 8, &left, &right);
  ui_fit(F_SMALL, hint, right - left, line, sizeof line);
  draw_text(fb, F_SMALL, UW / 2, 6, line, FAINT, ALIGN_CENTER);
  draw_grid(fb, &p, page, focus, states, true);
  if (p.pages > 1) {  // as páginas, como os pontos do carrossel da tela principal
    int gap = 12, w = (p.pages - 1) * gap + 14, x = UW / 2 - w / 2;
    for (int i = 0; i < p.pages; i++) {
      if (i == page) {
        round_rect(fb, x, DOTS_Y, 14, 6, 3, INK);
        x += 14 + gap - 6;
      } else {
        round_rect(fb, x, DOTS_Y, 6, 6, 3, LINE);
        x += gap;
      }
    }
  }
}

void launcher_band(int *y0, int *y1) {
  *y0 = sy(GRID_TOP);
  *y1 = sy(GRID_BOTTOM);
}

// O arrasto: a página do lugar (copiada do próprio quadro, que já a mostra) e a vizinha (desenhada uma vez) em quadros
// na PSRAM, e cada passo do dedo só as copia deslocadas. Desenhar a grade custa cerca de cinco quadros do agente (o
// pontilhado dos ladrilhos, pixel a pixel); copiar a faixa, uma fração disso.
static struct {
  uint16_t *at, *next;  // a página `page` e a `next`, desenhadas
  int page, next_page;
} drag = {.page = -1, .next_page = -1};

static void render_page(uint16_t *buf, const launcher_plan_t *p, int page, int focus, const icon_state_t *states,
                        int y0, int y1) {
  fill_rect(buf, 0, y0, screen()->w, y1 - y0, BG);
  draw_grid(buf, p, page, focus, states, false);
}

// As colunas do quadro (de desenho) da página em `src`, na linha `y`, `shift` pixels para o lado, em `dst`.
static void copy_shifted(uint16_t *dst, const uint16_t *src, int y, int shift) {
  const int W = screen()->w, fx = screen()->frame.x, fw = screen()->frame.w;
  int from = fx, to = fx + fw;  // colunas da origem
  if (from + shift < 0) from = -shift;
  if (to + shift > W) to = W - shift;
  if (to > from) memcpy(dst + y * W + from + shift, src + y * W + from, (size_t)(to - from) * sizeof(uint16_t));
}

bool ui_draw_launcher_drag(uint16_t *fb, int page, int offset_px, int focus, const icon_state_t *states, int *y0,
                           int *y1) {
  launcher_plan_t p;
  launcher_plan(&p);
  launcher_band(y0, y1);
  const int W = screen()->w, H = screen()->h;
  if (!drag.at) {
    drag.at = os_big_alloc((size_t)W * H * sizeof(uint16_t));
    drag.next = os_big_alloc((size_t)W * H * sizeof(uint16_t));
    drag.page = drag.next_page = -1;
    if (!drag.at || !drag.next) {
      launcher_drag_end();
      return false;  // sem memória: a página troca ao soltar, como antes
    }
  }
  if (drag.page != page) {  // o quadro mostra esta página, como ui_draw_launcher a deixou
    drag.page = page;
    memcpy(drag.at + *y0 * W, fb + *y0 * W, (size_t)(*y1 - *y0) * W * sizeof(uint16_t));
  }
  int next = offset_px < 0 ? (page + 1) % p.pages : (page + p.pages - 1) % p.pages;
  if (p.pages > 1 && offset_px && drag.next_page != next)
    drag.next_page = next, render_page(drag.next, &p, next, focus, states, *y0, *y1);
  const int step = screen()->frame.w;  // uma página inteira, em pixels
  // As duas páginas cobrem a linha inteira quando o quadro de desenho tem a largura do painel; senão, o fundo antes.
  const bool gaps = step < W || p.pages < 2 || !offset_px;
  for (int y = *y0; y < *y1; y++) {
    uint16_t *row = fb + y * W;
    if (gaps)
      for (int x = 0; x < W; x++) row[x] = BG;
    copy_shifted(fb, drag.at, y, offset_px);
    // A vizinha entra do lado de onde o dedo puxa (as páginas andam em roda).
    if (p.pages > 1 && offset_px) copy_shifted(fb, drag.next, y, offset_px < 0 ? offset_px + step : offset_px - step);
  }
  return true;
}

void launcher_drag_end(void) {
  os_big_free(drag.at);
  os_big_free(drag.next);
  drag.at = drag.next = NULL;
  drag.page = drag.next_page = -1;
}

bool ui_draw_launcher_press(uint16_t *fb, int page, int pos, bool pressed, const icon_state_t *states, rect_t *px) {
  launcher_plan_t p;
  launcher_plan(&p);
  int slot = pos - page * p.per_page;
  if (pos < 0 || pos >= launcher_count() || slot < 0 || slot >= p.per_page) return false;
  int cx, cy;
  cell_of(&p, slot, &cx, &cy);
  rect(fb, cx, cy, p.cell_w, p.cell_h, BG);
  icon_t id = launcher_icon(pos);
  draw_cell(fb, &p, id, cx, cy, false, pressed, &states[id]);
  *px = (rect_t){sx(cx), sy(cy), sx(cx + p.cell_w) - sx(cx), sy(cy + p.cell_h) - sy(cy)};
  return true;
}

int launcher_hit(int page, int x, int y) {
  (void)page;  // o toque é conferido nas células que o desenho desta página deixou
  return ui_target_at(x, y);
}
