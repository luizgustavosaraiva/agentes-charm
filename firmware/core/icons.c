#include "icons.h"

#include <string.h>

#include "agent_art.h"
#include "display.h"
#include "face.h"
#include "screen.h"

#define GRID 12  // cada desenho é uma grade de 12×12

// Os desenhos. '#' é o traço branco; as outras letras são partes que acendem conforme o aparelho:
//   '1' '2' '3'  as ondas do Wi-Fi (com 2, 3 e 4 barras) e do volume ('1' com som, '2' acima de 50%)
//   'f'          a carga da bateria, coluna a coluna
// O que não acende fica num tom escuro do ladrilho, para o desenho continuar inteiro. No "desligado" (sem rede, sem
// som) vem por cima o desenho de OFF.
static const char *const GLYPHS[ICON_COUNT][GRID] = {
    [ICON_CLOCK] = {"....####....",
                    "..##....##..",
                    ".#........#.",
                    ".#...#....#.",
                    "#....#.....#",
                    "#....#.....#",
                    "#....####..#",
                    "#..........#",
                    ".#........#.",
                    ".#........#.",
                    "..##....##..",
                    "....####...."},
    [ICON_STOPWATCH] = {"....####....",
                        ".....##.....",
                        "...######.#.",
                        "..#......#..",
                        ".#........#.",
                        ".#....#...#.",
                        ".#....#...#.",
                        ".#...##...#.",
                        ".#........#.",
                        "..#......#..",
                        "...######...",
                        "............"},
    [ICON_TIMER] = {"..########..",
                    "...#....#...",
                    "...#....#...",
                    "....#..#....",
                    ".....##.....",
                    ".....##.....",
                    "....#..#....",
                    "...#.##.#...",
                    "...#####....",
                    "..########..",
                    "............",
                    "............"},
    [ICON_CALORIES] = {"......##....",
                       ".....#......",
                       "..###.###...",
                       ".#########..",
                       "##########..",
                       "##########..",
                       "##########..",
                       "##########..",
                       ".########...",
                       ".########...",
                       "..###.###...",
                       "............"},
    [ICON_WIFI] = {"............",
                   "...333333...",
                   ".33......33.",
                   "3...2222...3",
                   "..22....22..",
                   ".2..1111..2.",
                   "...1....1...",
                   "............",
                   ".....##.....",
                   ".....##.....",
                   "............",
                   "............"},
    [ICON_BATTERY] = {"............",
                      "............",
                      "............",
                      "##########..",
                      "#ffffffff#..",
                      "#ffffffff###",
                      "#ffffffff###",
                      "#ffffffff#..",
                      "##########..",
                      "............",
                      "............",
                      "............"},
    [ICON_VOLUME] = {"............",
                     "....#.......",
                     "...##....2..",
                     "..###..1..2.",
                     "####....1..2",
                     "####....1..2",
                     "####....1..2",
                     "####....1..2",
                     "..###..1..2.",
                     "...##....2..",
                     "....#.......",
                     "............"},
    [ICON_UPDATE] = {".....##.....",
                     ".....##.....",
                     ".....##.....",
                     "..#..##..#..",
                     "...#.##.#...",
                     "....####....",
                     ".....##.....",
                     "............",
                     "#..........#",
                     "#..........#",
                     "############",
                     "............"},
    [ICON_FIND] = {"....####....",
                   "...#....#...",
                   "..#..##..#..",
                   "..#.#..#.#..",
                   "..#..##..#..",
                   "...#....#...",
                   "...#....#...",
                   "....#..#....",
                   ".....##.....",
                   "............",
                   "..########..",
                   "............"},
    // Um sino, com o badalo embaixo.
    [ICON_REMINDERS] = {".....##.....",
                        "....####....",
                        "...#....#...",
                        "..#......#..",
                        "..#......#..",
                        "..#......#..",
                        "..#......#..",
                        ".#........#.",
                        "############",
                        "............",
                        ".....##.....",
                        "............"},
    // Um quadro de avisos com uma lista marcada.
    [ICON_MURAL] = {"############",
                    "#..........#",
                    "#.##.#####.#",
                    "#.##.......#",
                    "#..........#",
                    "#.##.####..#",
                    "#.##.......#",
                    "#..........#",
                    "#.#..#####.#",
                    "#..........#",
                    "############",
                    "............"},
    [ICON_SETTINGS] = {".....##.....",
                       "..#.####.#..",
                       ".##########.",
                       "..###..###..",
                       ".###....###.",
                       "####....####",
                       "####....####",
                       ".###....###.",
                       "..###..###..",
                       ".##########.",
                       "..#.####.#..",
                       ".....##....."},
    // O Charm: o próprio aparelho, de olhos acesos.
    [ICON_ABOUT] = {"............",
                    "..########..",
                    ".#........#.",
                    ".#........#.",
                    ".#..#..#..#.",
                    ".#..#..#..#.",
                    ".#..#..#..#.",
                    ".#........#.",
                    ".#........#.",
                    "..########..",
                    "............",
                    "............"},
    // O gravador: o ponto de gravar.
    [ICON_REC] = {"............",
                 "....####....",
                 "..########..",
                 "..########..",
                 ".##########.",
                 ".##########.",
                 ".##########.",
                 ".##########.",
                 "..########..",
                 "..########..",
                 "....####....",
                 "............"},
    // Foco: uma lua crescente, o Charm quieto.
    [ICON_FOCUS] = {"............",
                    "....####....",
                    "...###......",
                    "..###.......",
                    ".###........",
                    ".###........",
                    ".###........",
                    ".###........",
                    "..###.......",
                    "...###......",
                    "....####....",
                    "............"},
};

// Os desenhos dos atalhos, pelo nome que o servidor manda (`icon` de ready.shortcuts); um nome que não está aqui é
// desenhado como o microfone.
static const char *const SHORTCUT_NAMES[] = {"coin", "cart", "dumbbell", "pencil", "book", "pot", "star", "mic"};
static const char *const SHORTCUT_GLYPHS[][GRID] = {
    // coin
    {"....####....",
     "..##....##..",
     ".#...##...#.",
     ".#..#..#..#.",
     "#...#......#",
     "#....##....#",
     "#......#...#",
     "#...#..#...#",
     ".#...##...#.",
     ".#........#.",
     "..##....##..",
     "....####...."},
    // cart
    {"............",
     "##..........",
     ".#..........",
     ".##########.",
     "..#.#..#.##.",
     "..#.#..#.#..",
     "..########..",
     "..#.........",
     "..#########.",
     "............",
     "...##...##..",
     "...##...##.."},
    // dumbbell
    {"............",
     "............",
     ".##......##.",
     ".##......##.",
     "###......###",
     "############",
     "############",
     "###......###",
     ".##......##.",
     ".##......##.",
     "............",
     "............"},
    // pencil
    {".........##.",
     "........####",
     ".......#.###",
     "......#.#.#.",
     ".....#.#.#..",
     "....#.#.#...",
     "...#.#.#....",
     "..#.#.#.....",
     ".##..#......",
     ".###.#......",
     ".####.......",
     "............"},
    // book
    {"............",
     ".####..####.",
     "#....##....#",
     "#.##.##.##.#",
     "#....##....#",
     "#.##.##.##.#",
     "#....##....#",
     "#.##.##.##.#",
     "#....##....#",
     ".####..####.",
     ".....##.....",
     "............"},
    // pot
    {"............",
     ".....##.....",
     "...######...",
     "............",
     "############",
     ".#........#.",
     ".#........#.",
     ".#........#.",
     ".#........#.",
     "..########..",
     "............",
     "............"},
    // star
    {".....##.....",
     ".....##.....",
     "....####....",
     "....####....",
     "############",
     ".##########.",
     "..########..",
     "...######...",
     "...######...",
     "..###..###..",
     "..##....##..",
     ".#........#."},
    // mic
    {"....####....",
     "...######...",
     "...######...",
     "...######...",
     "...######...",
     ".#.######.#.",
     ".#..####..#.",
     "..#......#..",
     "...######...",
     ".....##.....",
     "....####....",
     "............"},
};
#define SHORTCUT_KINDS ((int)(sizeof SHORTCUT_NAMES / sizeof SHORTCUT_NAMES[0]))

// O "desligado", por cima do desenho: o Wi-Fi riscado, o alto-falante com um X no lugar das ondas.
static const char *const OFF_WIFI[GRID] = {"#...........", ".#..........", "..#.........", "...#........",
                                           "....#.......", ".....#......", "......#.....", ".......#....",
                                           "........#...", ".........#..", "..........#.", "...........#"};
static const char *const OFF_VOLUME[GRID] = {"............", "............", "............", "............",
                                             "......#...#.", ".......#.#..", "........#...", ".......#.#..",
                                             "......#...#.", "............", "............", "............"};

static const char *const LABELS[ICON_COUNT] = {
    "Relógio",   "Cronômetro", "Temporizador", "Calorias", "Wi-Fi",  "Bateria", "Volume", "Atualizar",
    "Encontrar", "Lembretes",  "Mural",        "Ajustes",  "Sobre",  "Atalho",  "Atalho", "Atalho",
    "Atalho",    "Atalho",     "Atalho",       "Gravador", "Foco"};

// A cor de cada ladrilho, entre as dos agentes do agentes.chat.
static const char *const COLORS[ICON_COUNT] = {"indigo", "rose", "amber",  "green",    "sky",  "green", "violet",
                                               "teal",   "amber", "rose", "indigo",   "graphite", "sky", "teal",
                                               "teal",   "teal",  "teal", "teal",     "teal", "rose", "violet"};

// Os atalhos como o servidor os mandou.
static struct {
  int glyph;
  char color[12];
  char label[32];
} shortcut[ICON_SHORTCUTS];

static bool is_shortcut(icon_t id) { return id >= ICON_SHORTCUT_1 && id < ICON_SHORTCUT_1 + ICON_SHORTCUTS; }

void icon_set_shortcut(int index, const char *glyph, const char *color, const char *label) {
  if (index < 0 || index >= ICON_SHORTCUTS) return;
  int g = SHORTCUT_KINDS - 1;  // o microfone
  for (int i = 0; i < SHORTCUT_KINDS; i++)
    if (glyph && strcmp(glyph, SHORTCUT_NAMES[i]) == 0) g = i;
  shortcut[index].glyph = g;
  strlcpy(shortcut[index].color, color && color[0] ? color : COLORS[ICON_SHORTCUT_1], sizeof shortcut[index].color);
  strlcpy(shortcut[index].label, label && label[0] ? label : LABELS[ICON_SHORTCUT_1], sizeof shortcut[index].label);
}

const char *icon_label(icon_t id) {
  if (is_shortcut(id) && shortcut[id - ICON_SHORTCUT_1].label[0]) return shortcut[id - ICON_SHORTCUT_1].label;
  return id < ICON_COUNT ? LABELS[id] : "";
}

static const char *color_of(icon_t id) {
  if (is_shortcut(id) && shortcut[id - ICON_SHORTCUT_1].color[0]) return shortcut[id - ICON_SHORTCUT_1].color;
  return COLORS[id];
}

static const char *const *rows_of(icon_t id) {
  return is_shortcut(id) ? SHORTCUT_GLYPHS[shortcut[id - ICON_SHORTCUT_1].glyph] : GLYPHS[id];
}

static const float BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

static uint16_t mix(uint32_t a, uint32_t b, int k /*0..100*/) {
  int c[3];
  for (int i = 0; i < 3; i++) {
    int sh = 16 - 8 * i, ca = (a >> sh) & 255, cb = (b >> sh) & 255;
    c[i] = ca + (cb - ca) * k / 100;
  }
  return rgb565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
}

// Os cinco tons do degradê dos agentes (do mais fundo ao mais claro), como no corpo deles (agent.c).
static void tones_of(const char *name, uint16_t out[5]) {
  const agent_color_t *c = &AGENT_COLORS[0];
  for (int i = 0; i < AGENT_COLOR_COUNT; i++)
    if (strcmp(AGENT_COLORS[i].name, name) == 0) c = &AGENT_COLORS[i];
  out[0] = mix(c->bottom, 0x000000, 38);
  out[1] = mix(c->bottom, c->bottom, 0);
  out[2] = mix(c->bottom, c->top, 50);
  out[3] = mix(c->top, c->top, 0);
  out[4] = mix(c->top, 0xffffff, 50);
}

// O tom da célula (cx, cy) de uma grade n×n: claro em cima à esquerda, fundo embaixo à direita, pontilhado.
static int tone_at(int cx, int cy, int n) {
  float u = (cx + 0.5f) / n, v = (cy + 0.5f) / n;
  float k = (0.95f - 0.7f * v - 0.15f * u) * 4;
  if (k < 0) k = 0;
  if (k > 4) k = 4;
  int lo = (int)k;
  float t = (BAYER[(cx & 3) + (cy & 3) * 4] + 0.5f) / 16;
  int idx = k - lo > t ? lo + 1 : lo;
  return idx > 4 ? 4 : idx;
}

// Desligado: sem rede (Wi-Fi) ou sem som (volume).
static bool off(icon_t id, const icon_state_t *st) {
  return st && ((id == ICON_WIFI && st->level < 0) || (id == ICON_VOLUME && st->level == 0));
}

// Se a parte `ch` do desenho acende com este estado (`col`: a coluna, para a carga da bateria).
static bool lit(icon_t id, char ch, int col, const icon_state_t *st) {
  int level = st ? st->level : 100;
  if (id == ICON_WIFI && off(id, st)) return false;  // sem rede, o desenho todo apaga (sem som, só as ondas)
  switch (ch) {
    case '#':
      return true;
    case '1':
      return id == ICON_WIFI ? level >= 2 : level > 0;
    case '2':
      return id == ICON_WIFI ? level >= 3 : level > 50;
    case '3':
      return level >= 4;
    case 'f':  // 8 colunas de carga, da esquerda: a primeira acende com qualquer carga
      return col - 1 < (level * 8 + 99) / 100;
    default:
      return false;
  }
}

// Uma camada da grade: cada célula marcada vira um quadrado de `cell` pixels.
static void grid_pass(uint16_t *fb, icon_t id, const char *const *rows, int gx, int gy, int cell, int shift,
                      const icon_state_t *st, uint16_t on, uint16_t dim, bool shadow) {
  for (int r = 0; r < GRID; r++)
    for (int c = 0; c < GRID; c++) {
      char ch = rows[r][c];
      if (ch == '.') continue;
      bool now = rows != rows_of(id) || lit(id, ch, c, st);  // o desenho de OFF sempre acende
      if (id == ICON_VOLUME && off(id, st) && (ch == '1' || ch == '2')) continue;  // sem som, sem ondas
      if (shadow && !now) continue;  // só o que acende faz sombra
      fill_rect(fb, gx + c * cell + shift, gy + r * cell + shift, cell, cell, shadow ? dim : now ? on : dim);
    }
}

void icon_draw(uint16_t *fb, icon_t id, int x, int y, int size, const icon_state_t *st) {
  if (id >= ICON_COUNT) return;
  const int W = screen()->w, H = screen()->h;
  int px = sx(x), py = sy(y), side = sx(x + size) - px;
  // A grade do desenho tem um número inteiro de pixels por célula (pixel art não se estica torta), cerca de 60% do
  // ladrilho; o pontilhado do fundo usa células do dobro, alinhadas com ela.
  int cell = (side * 58 / 100 + GRID / 2) / GRID;
  if (cell < 1) cell = 1;
  int dither = 2 * cell, n = (side + dither - 1) / dither;
  uint16_t tones[5];
  tones_of(st && st->alert ? "amber" : color_of(id), tones);
  int r = side * 28 / 100;
  for (int j = 0; j < side; j++) {
    int yy = py + j;
    if (yy < 0 || yy >= H) continue;
    for (int i = 0; i < side; i++) {
      int xx = px + i;
      if (xx < 0 || xx >= W) continue;
      int dx = i < r ? r - i : (i >= side - r ? i - (side - r - 1) : 0);
      int dy = j < r ? r - j : (j >= side - r ? j - (side - r - 1) : 0);
      if (dx * dx + dy * dy > r * r) continue;
      fb[yy * W + xx] = tones[tone_at(i / dither, j / dither, n)];
    }
  }
  int gx = px + (side - GRID * cell) / 2, gy = py + (side - GRID * cell) / 2;
  int shift = cell / 2 > 0 ? cell / 2 : 1;
  const char *const *over = !off(id, st) ? NULL : id == ICON_WIFI ? OFF_WIFI : OFF_VOLUME;
  // Primeiro a sombra (meia célula abaixo e à direita, no tom mais fundo), depois o desenho e o que vem por cima.
  const char *const *rows = rows_of(id);
  grid_pass(fb, id, rows, gx, gy, cell, shift, st, 0, tones[0], true);
  if (over) grid_pass(fb, id, over, gx, gy, cell, shift, st, 0, tones[0], true);
  grid_pass(fb, id, rows, gx, gy, cell, 0, st, rgb565(255, 255, 255), tones[1], false);
  if (over) grid_pass(fb, id, over, gx, gy, cell, 0, st, rgb565(255, 255, 255), tones[1], false);
  if (st && st->badge) {  // versão nova: o ponto verde do app, no canto de cima
    int b = side / 4;
    fill_round(fb, px + side - b * 3 / 4, py - b / 4, b, b, b / 2, rgb565(0x0f, 0x0f, 0x0e));
    fill_round(fb, px + side - b * 3 / 4 + 1, py - b / 4 + 1, b - 2, b - 2, (b - 2) / 2, rgb565(0x5f, 0xc4, 0x8a));
  }
}
