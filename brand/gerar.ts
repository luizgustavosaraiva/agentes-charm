// O avatar do Agentes Charm: o aparelho virou um agente. O corpo é o do Charm (46 mm, cantos de 5,8 mm, três botões
// no topo a cada 10 mm), pintado com o dither do agentes.chat, e a tela escura mostra os olhos dos agentes.
// Os números (cores, tons, matriz de Bayer, olhos) são os do desenho dos agentes no agentes.chat.
// Uso: bun brand/gerar.ts   (escreve em brand/avatar/; os PNGs precisam do rsvg-convert)
import { $ } from "bun";
import { mkdirSync } from "node:fs";

const OUT = `${import.meta.dir}/avatar`;
const COLORS: Record<string, [string, string]> = {
  sky: ["#8cc3ff", "#0063d1"],
  indigo: ["#7d8bff", "#3f4fd6"],
  violet: ["#ae8cf7", "#6e45d1"],
  rose: ["#f58aa6", "#c9406a"],
  amber: ["#f3c25c", "#c07d0b"],
  green: ["#5fcf8b", "#1f8a4c"],
  teal: ["#4cd0c0", "#0f8f86"],
  graphite: ["#9a9a95", "#4a4a47"],
};
const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5].map((v) => (v + 0.5) / 16);
const EYE = { x: [0.375, 0.625], w: 0.093, h: 0.27, cy: 0.465 };

const hex = (c: string) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16));
const mix = (a: string, b: string, k: number) =>
  "#" + hex(a).map((v, i) => Math.round(v + (hex(b)[i] - v) * k).toString(16).padStart(2, "0")).join("");
const f = (n: number) => Number(n.toFixed(2));

// Cinco tons, do mais fundo (0) ao mais claro (4), e o tom de cada célula: claro em cima à esquerda, fundo embaixo à direita.
const tones = ([top, bottom]: [string, string]) => [mix(bottom, "#000000", 0.38), bottom, mix(bottom, top, 0.5), top, mix(top, "#ffffff", 0.5)];
function toneAt(x: number, y: number, n: number) {
  const u = (x + 0.5) / n, v = (y + 0.5) / n;
  const k = Math.max(0, Math.min(4, (0.92 - 0.75 * v - 0.12 * u) * 4));
  const lo = Math.floor(k);
  return Math.min(4, k - lo > BAYER[(x & 3) + (y & 3) * 4] ? lo + 1 : lo);
}
// Células de dither por tamanho: poucas e grandes num ícone pequeno, para o padrão não virar borrão.
const cellsFor = (px: number) => (px <= 16 ? 8 : px <= 32 ? 12 : px <= 64 ? 16 : 26);

const V = 256;
const BEZEL = "#0a0a0a";

// A frente do Charm num quadrado de lado s em (x, y): a casca em dither (2,93 mm de 46), a moldura preta e a tela
// (28,12 mm de 46), com os olhos. As medidas são as do aparelho.
// `small`: num ícone de 32 px ou menos a moldura afina e a tela cresce, para os olhos não sumirem.
function front(color: [string, string], n: number, x: number, y: number, s: number, id: string, blink = false, small = false) {
  const t = tones(color);
  const mm = s / 46;
  const cell = s / n;
  const rects: string[] = [];
  for (let j = 0; j < n; j++) {
    let start = 0, run = -1;
    for (let i = 0; i <= n; i++) {
      const k = i < n ? toneAt(i, j, n) : -1;
      if (k === run) continue;
      if (run >= 0) rects.push(`<rect x="${f(x + start * cell)}" y="${f(y + j * cell)}" width="${f((i - start) * cell)}" height="${f(cell)}" fill="${t[run]}"/>`);
      start = i; run = k;
    }
  }
  const gs = 40.15 * mm, gx = x + (s - gs) / 2, gy = y + (s - gs) / 2;
  const ds = (small ? 35 : 28.12) * mm, dx = x + (s - ds) / 2, dy = y + (s - ds) / 2;
  const ey = dy + (EYE.cy - EYE.h / 2) * ds, eh = EYE.h * ds, ew = EYE.w * ds;
  const kt = `keyTimes="0;0.94;0.97;1" dur="4s" repeatCount="indefinite"`;
  const anim = blink
    ? `<animate attributeName="height" values="${f(eh)};${f(eh)};${f(eh * 0.12)};${f(eh)}" ${kt}/><animate attributeName="y" values="${f(ey)};${f(ey)};${f(ey + eh * 0.44)};${f(ey)}" ${kt}/>`
    : "";
  const eyes = EYE.x.map((cx) => `<rect x="${f(dx + cx * ds - ew / 2)}" y="${f(ey)}" width="${f(ew)}" height="${f(eh)}" rx="${f(ew / 2)}">${anim}</rect>`).join("");
  return `<clipPath id="${id}"><rect x="${f(x)}" y="${f(y)}" width="${f(s)}" height="${f(s)}" rx="${f(5.8 * mm)}"/></clipPath>` +
    `<g clip-path="url(#${id})" shape-rendering="crispEdges">${rects.join("")}</g>` +
    `<rect x="${f(gx)}" y="${f(gy)}" width="${f(gs)}" height="${f(gs)}" rx="${f(3.4 * mm)}" fill="${BEZEL}"/>` +
    `<rect x="${f(dx)}" y="${f(dy)}" width="${f(ds)}" height="${f(ds)}" rx="${f(1.2 * mm)}" fill="${mix(t[0], "#000000", 0.45)}"/>` +
    `<g fill="#ffffff">${eyes}</g>`;
}

const svg = (body: string) =>
  `<svg xmlns="http://www.w3.org/2000/svg" width="${V}" height="${V}" viewBox="0 0 ${V} ${V}"><title>Agentes Charm</title>${body}</svg>\n`;

// De frente: os três botões aparecem como ressaltos no topo.
function avatar(color: [string, string], n: number, blink = false, small = false) {
  const S = 220, X = (V - S) / 2, Y = 22, mm = S / 46;
  const buttons = [-10, 0, 10].map((d) => `<rect x="${f(V / 2 + (d - 3) * mm)}" y="${f(Y - 1.9 * mm)}" width="${f(6 * mm)}" height="${f(3.2 * mm)}" rx="${f(1.2 * mm)}"/>`).join("");
  return svg(`<g fill="${tones(color)[3]}">${buttons}</g>${front(color, n, X, Y, S, "corpo", blink, small)}`);
}

// Em perspectiva: visto um pouco de cima e da direita, com o topo, a lateral e os botões redondos em cima.
// O corpo tem 46 × 46 × 14 mm; a profundidade vai para trás em projeção oblíqua.
function perspective(color: [string, string], n: number, blink = false) {
  const t = tones(color);
  const S = 176, mm = S / 46, DEPTH = 14;
  const ox = 0.62 * mm, oy = -0.42 * mm; // um milímetro para trás, na tela
  const X = (V - S - DEPTH * ox) / 2, Y = (V - S - DEPTH * oy) / 2 + 10;
  const R = 5.8 * mm;
  // A casca: cópias do contorno de trás para a frente. O degradê de cada cópia deixa o topo claro e a lateral funda.
  const layers: string[] = [];
  for (let k = DEPTH * 4; k > 0; k--) {
    const d = k / 4;
    layers.push(`<rect x="${f(X + d * ox)}" y="${f(Y + d * oy)}" width="${S}" height="${S}" rx="${f(R)}"/>`);
  }
  const shell = `<linearGradient id="casca" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${t[4]}"/><stop offset="0.07" stop-color="${t[3]}"/><stop offset="0.07" stop-color="${t[1]}"/><stop offset="1" stop-color="${t[0]}"/></linearGradient>`;
  // Os botões: pílulas no topo, a meio caminho da profundidade, cada uma com 1,6 mm de altura.
  const buttons: string[] = [];
  for (const b of [-10, 0, 10]) {
    for (let h = 0; h <= 1.6; h += 0.2) {
      const top = h >= 1.6;
      const u = X + S / 2 + (b - 3) * mm, v = 4.5; // começo do botão e a distância da frente, em mm
      buttons.push(`<rect transform="matrix(1 0 ${f(ox / mm)} ${f(oy / mm)} ${f(u + v * ox)} ${f(Y + v * oy - h * mm)})" width="${f(6 * mm)}" height="${f(5 * mm)}" rx="${f(2.5 * mm)}" fill="${top ? t[4] : t[2]}"/>`);
    }
  }
  return svg(`<defs>${shell}</defs><g fill="url(#casca)">${layers.join("")}</g>${buttons.join("")}${front(color, n, X, Y, S, "frente", blink)}`);
}

mkdirSync(`${OUT}/png`, { recursive: true });
mkdirSync(`${OUT}/cores`, { recursive: true });
await Bun.write(`${OUT}/charm.svg`, avatar(COLORS.sky, 26));
await Bun.write(`${OUT}/charm-piscando.svg`, avatar(COLORS.sky, 22, true));
await Bun.write(`${OUT}/charm-3d.svg`, perspective(COLORS.sky, 26));
await Bun.write(`${OUT}/charm-3d-piscando.svg`, perspective(COLORS.sky, 26, true));
for (const [name, c] of Object.entries(COLORS)) await Bun.write(`${OUT}/cores/charm-${name}.svg`, avatar(c, 26));
for (const px of [16, 32, 48, 64, 128, 256, 512, 1024]) {
  const src = `${OUT}/png/.charm-${px}.svg`;
  await Bun.write(src, avatar(COLORS.sky, cellsFor(px), false, px <= 32));
  await $`rsvg-convert -w ${px} -h ${px} ${src} -o ${OUT}/png/charm-${px}.png && rm ${src}`;
}
await $`magick ${OUT}/png/charm-16.png ${OUT}/png/charm-32.png ${OUT}/png/charm-48.png ${OUT}/favicon.ico`;
for (const px of [256, 512, 1024]) await $`rsvg-convert -w ${px} -h ${px} ${OUT}/charm-3d.svg -o ${OUT}/png/charm-3d-${px}.png`;
console.log(`avatar em ${OUT}`);
