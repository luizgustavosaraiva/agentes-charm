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
const cellsFor = (px: number) => (px <= 16 ? 6 : px <= 32 ? 10 : px <= 64 ? 14 : 22);

const V = 256, S = 220, X = (V - S) / 2, Y = 22, mm = S / 46;
const G = S * 0.68, GX = X + (S - G) / 2, GY = Y + (S - G) / 2;

function avatar(color: [string, string], n: number, blink = false) {
  const t = tones(color);
  const cell = S / n;
  const rects: string[] = [];
  for (let y = 0; y < n; y++) {
    let start = 0, run = -1;
    for (let x = 0; x <= n; x++) {
      const i = x < n ? toneAt(x, y, n) : -1;
      if (i === run) continue;
      if (run >= 0) rects.push(`<rect x="${f(X + start * cell)}" y="${f(Y + y * cell)}" width="${f((x - start) * cell)}" height="${f(cell)}" fill="${t[run]}"/>`);
      start = x; run = i;
    }
  }
  const buttons = [-10, 0, 10].map((d) => `<rect x="${f(V / 2 + (d - 3) * mm)}" y="${f(Y - 1.9 * mm)}" width="${f(6 * mm)}" height="${f(3.2 * mm)}" rx="${f(1.2 * mm)}"/>`).join("");
  const ey = GY + (EYE.cy - EYE.h / 2) * G, eh = EYE.h * G, ew = EYE.w * G;
  const anim = blink
    ? `<animate attributeName="height" values="${f(eh)};${f(eh)};${f(eh * 0.12)};${f(eh)}" keyTimes="0;0.94;0.97;1" dur="4s" repeatCount="indefinite"/><animate attributeName="y" values="${f(ey)};${f(ey)};${f(ey + eh * 0.44)};${f(ey)}" keyTimes="0;0.94;0.97;1" dur="4s" repeatCount="indefinite"/>`
    : "";
  const eyes = EYE.x.map((cx) => `<rect x="${f(GX + cx * G - ew / 2)}" y="${f(ey)}" width="${f(ew)}" height="${f(eh)}" rx="${f(ew / 2)}">${anim}</rect>`).join("");
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${V}" height="${V}" viewBox="0 0 ${V} ${V}"><title>Agentes Charm</title>` +
    `<defs><clipPath id="corpo"><rect x="${X}" y="${Y}" width="${S}" height="${S}" rx="${f(5.8 * mm)}"/></clipPath></defs>` +
    `<g fill="${t[3]}">${buttons}</g>` +
    `<g clip-path="url(#corpo)" shape-rendering="crispEdges">${rects.join("")}</g>` +
    `<rect x="${f(GX)}" y="${f(GY)}" width="${f(G)}" height="${f(G)}" rx="${f(G * 0.16)}" fill="${mix(t[0], "#000000", 0.55)}"/>` +
    `<g fill="#ffffff">${eyes}</g></svg>\n`;
}

mkdirSync(`${OUT}/png`, { recursive: true });
mkdirSync(`${OUT}/cores`, { recursive: true });
await Bun.write(`${OUT}/charm.svg`, avatar(COLORS.sky, 22));
await Bun.write(`${OUT}/charm-piscando.svg`, avatar(COLORS.sky, 22, true));
for (const [name, c] of Object.entries(COLORS)) await Bun.write(`${OUT}/cores/charm-${name}.svg`, avatar(c, 22));
for (const px of [16, 32, 48, 64, 128, 256, 512, 1024]) {
  const src = `${OUT}/png/.charm-${px}.svg`;
  await Bun.write(src, avatar(COLORS.sky, cellsFor(px)));
  await $`rsvg-convert -w ${px} -h ${px} ${src} -o ${OUT}/png/charm-${px}.png && rm ${src}`;
}
await $`magick ${OUT}/png/charm-16.png ${OUT}/png/charm-32.png ${OUT}/png/charm-48.png ${OUT}/favicon.ico`;
console.log(`avatar em ${OUT}`);
