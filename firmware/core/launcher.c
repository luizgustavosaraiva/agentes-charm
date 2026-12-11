#include "launcher.h"

#include "ui_kit.h"

#define GRID_TOP 26
#define GRID_BOTTOM (UH - 24)  // 216 nas telas de 240
#define DOTS_Y (UH - 16)
#define TILE_MIN_PX 36  // o menor ladrilho: 3 pixels por pixel da arte de 12×12

void launcher_plan(launcher_plan_t *p) {
  // Uma célula é um alvo de toque (7 mm de lado) e precisa caber o nome mais comprido e o menor ladrilho: numa tela
  // maior cabem mais por página, numa menor elas viram mais páginas.
  int min = screen_touch_min(), area = GRID_BOTTOM - GRID_TOP, label = 0;
  for (int i = 0; i < ICON_COUNT; i++) {
    int w = text_w(F_SMALL, icon_label((icon_t)i));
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
  p->pages = (ICON_COUNT + p->per_page - 1) / p->per_page;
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

void ui_draw_launcher(uint16_t *fb, int page, int focus, const icon_state_t *states, const char *hint) {
  launcher_plan_t p;
  launcher_plan(&p);
  clear(fb);
  char line[96];
  int left, right;
  screen_band(6, 6 + lh(F_SMALL), 8, &left, &right);
  ui_fit(F_SMALL, hint, right - left, line, sizeof line);
  draw_text(fb, F_SMALL, UW / 2, 6, line, FAINT, ALIGN_CENTER);
  int label_h = lh(F_SMALL), block = p.tile + 4 + label_h;
  for (int slot = 0; slot < p.per_page; slot++) {
    int id = page * p.per_page + slot;
    if (id >= ICON_COUNT) break;
    int cx, cy;
    cell_of(&p, slot, &cx, &cy);
    int tx = cx + (p.cell_w - p.tile) / 2, ty = cy + (p.cell_h - block) / 2;
    if (id == focus) round_rect(fb, tx - 4, ty - 4, p.tile + 8, p.tile + 8, p.tile * 28 / 100 + 4, INK);
    icon_draw(fb, (icon_t)id, tx, ty, p.tile, &states[id]);
    ui_fit(F_SMALL, icon_label((icon_t)id), p.cell_w - 2, line, sizeof line);
    draw_text(fb, F_SMALL, cx + p.cell_w / 2, ty + p.tile + 4, line, id == focus ? INK : MUTED, ALIGN_CENTER);
    ui_target(id, icon_label((icon_t)id), cx, cy, p.cell_w, p.cell_h);
  }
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

int launcher_hit(int page, int x, int y) {
  (void)page;  // o toque é conferido nas células que o desenho desta página deixou
  return ui_target_at(x, y);
}
