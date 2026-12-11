#include "launcher.h"

#include "ui_kit.h"

#define MIN_TOUCH_UM 7000  // o lado mínimo de um alvo de toque
#define GRID_TOP 26
#define GRID_BOTTOM 216
#define DOTS_Y 224

void launcher_plan(launcher_plan_t *p) {
  int min = screen_um_units(MIN_TOUCH_UM), area = GRID_BOTTOM - GRID_TOP;
  p->cols = SCREEN_UNITS / min;
  p->rows = area / min;
  if (p->cols > 3) p->cols = 3;  // mais que 3 por linha os nomes não cabem
  if (p->cols < 2) p->cols = 2;
  if (p->rows > 3) p->rows = 3;
  if (p->rows < 1) p->rows = 1;
  p->per_page = p->cols * p->rows;
  p->pages = (ICON_COUNT + p->per_page - 1) / p->per_page;
  p->top = GRID_TOP;
  p->cell_w = SCREEN_UNITS / p->cols;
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
  draw_text(fb, F_SMALL, SCREEN_UNITS / 2, 6, line, FAINT, ALIGN_CENTER);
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
  }
  if (p.pages > 1) {  // as páginas, como os pontos do carrossel da tela principal
    int gap = 12, w = (p.pages - 1) * gap + 14, x = SCREEN_UNITS / 2 - w / 2;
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
  launcher_plan_t p;
  launcher_plan(&p);
  if (x < 0 || x >= SCREEN_UNITS || y < p.top || y >= p.top + p.rows * p.cell_h) return -1;
  int id = page * p.per_page + ((y - p.top) / p.cell_h) * p.cols + x / p.cell_w;
  return id < ICON_COUNT ? id : -1;
}
