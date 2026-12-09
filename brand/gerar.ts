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
const cellsFor = (px: number) => (px <= 16 ? 8 : px <= 32 ? 12 : px <= 64 ? 20 : px <= 128 ? 30 : 44);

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
      if (run >= 0) rects.push(`<rect x="${f(x + start * cell)}" y="${f(y + j * cell)}" width="${f((i - start) * cell + 0.04)}" height="${f(cell + 0.04)}" fill="${t[run]}"/>`); // um fio de sobra: sem emendas ao girar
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

// Em perspectiva, como na foto do aparelho: visto um pouco de cima e da esquerda, com o topo, os três botões redondos e a
// lateral esquerda (a USB-C e o furo do microfone). O corpo tem 46 × 46 × 16 mm; a profundidade vai para trás e para a
// esquerda, em projeção oblíqua.
function perspective(color: [string, string], n: number, blink = false) {
  const t = tones(color);
  const S = 168, mm = S / 46, DEPTH = 16;
  const ox = -0.5 * mm, oy = -0.42 * mm; // um milímetro para trás, na tela
  const X = (V - S - DEPTH * ox) / 2 + 2, Y = (V - S - DEPTH * oy) / 2 + 6;
  const R = 5.8 * mm;
  // A silhueta do corpo: o contorno da frente repetido de trás para a frente.
  const layers: string[] = [];
  for (let k = DEPTH * 3; k >= 0; k--) {
    const d = k / 3;
    layers.push(`<rect x="${f(X + d * ox)}" y="${f(Y + d * oy)}" width="${S}" height="${S}" rx="${f(R)}"/>`);
  }
  // O topo e a lateral em dither, como a frente: em cada célula da tela, a cópia mais à frente que a cobre diz se ali é
  // topo (claro, escurecendo para trás) ou lateral (escurecendo para baixo).
  const inside = (px: number, py: number) => {
    const qx = Math.min(Math.max(px, R), S - R), qy = Math.min(Math.max(py, R), S - R);
    return px >= 0 && px <= S && py >= 0 && py <= S && (px - qx) ** 2 + (py - qy) ** 2 <= R * R;
  };
  const cell = S / n, cells: string[] = [];
  const x0 = X + DEPTH * ox, y0 = Y + DEPTH * oy;
  for (let j = 0; y0 + j * cell < Y + S; j++)
    for (let i = 0; x0 + i * cell < X + S; i++) {
      const cx = x0 + (i + 0.5) * cell, cy = y0 + (j + 0.5) * cell;
      let d = -1;
      for (let k = 0; k <= DEPTH * 3; k++) if (inside(cx - X - (k / 3) * ox, cy - Y - (k / 3) * oy)) { d = k / 3; break; }
      if (d <= 0) continue; // fora do corpo, ou na frente (que tem o seu próprio desenho)
      const u = cx - X - d * ox, y = cy - Y - d * oy;
      const onTop = y < R * 0.9 && u > R * 0.3;
      const level = onTop ? 0.98 - 0.22 * (d / DEPTH) : 0.72 - 0.5 * (y / S) - 0.08 * (d / DEPTH);
      const k = Math.max(0, Math.min(4, level * 4)), lo = Math.floor(k);
      const tone = Math.min(4, k - lo > BAYER[(i & 3) + (j & 3) * 4] ? lo + 1 : lo);
      cells.push(`<rect x="${f(x0 + i * cell)}" y="${f(y0 + j * cell)}" width="${f(cell + 0.05)}" height="${f(cell + 0.05)}" fill="${t[tone]}"/>`);
    }
  const shell = `<clipPath id="corpo">${layers.join("")}</clipPath>`;
  const body = `<g clip-path="url(#corpo)" shape-rendering="crispEdges"><g fill="${t[2]}">${layers.join("")}</g>${cells.join("")}</g>`;
  // Um ponto (u mm da esquerda da frente, v mm para trás, h mm acima do topo) na tela.
  const at = (u: number, v: number, h: number) => [X + u * mm + v * ox, Y + v * oy - h * mm];
  // Os botões: discos de 7 mm, 1,8 mm acima do topo, no meio da profundidade, a cada 11 mm.
  const buttons: string[] = [];
  const brx = 3.5 * mm, bry = 3.5 * mm * 0.42, bh = 1.8 * mm;
  for (const b of [-11, 0, 11]) {
    const [ex, ey] = at(23 + b, DEPTH / 2, 0);
    buttons.push(
      `<ellipse cx="${f(ex)}" cy="${f(ey)}" rx="${f(brx)}" ry="${f(bry)}" fill="${t[1]}"/>` +
      `<rect x="${f(ex - brx)}" y="${f(ey - bh)}" width="${f(2 * brx)}" height="${f(bh)}" fill="${t[1]}"/>` +
      `<ellipse cx="${f(ex)}" cy="${f(ey - bh)}" rx="${f(brx)}" ry="${f(bry)}" fill="${t[4]}"/>`,
    );
  }
  // A lateral esquerda: o plano (v para trás, y para baixo) em u = 0.
  const side = (v: number, y: number) => `matrix(${f(ox)} ${f(oy)} 0 ${mm} ${f(X + v * ox)} ${f(Y + y * mm + v * oy)})`;
  const port =
    `<rect transform="${side(DEPTH * 0.42, 24)}" width="3" height="10" rx="1.5" fill="${t[0]}"/>` +
    `<rect transform="${side(DEPTH * 0.42 + 0.6, 17.5)}" width="1.6" height="1.6" rx="0.8" fill="${t[0]}"/>`;
  // Um brilho fino na quina de cima da frente, onde a casca arredonda.
  const edge = `<rect x="${f(X + R)}" y="${f(Y - 0.6)}" width="${f(S - 2 * R)}" height="1.6" fill="${t[4]}" opacity="0.8"/>`;
  return svg(`<defs>${shell}</defs>${body}${port}${buttons.join("")}${front(color, n, X, Y, S, "frente", blink)}${edge}`);
}

// ---------- O agente dentro do Charm ----------
// A casca lisa, numa cor do agentes.chat (degradê do tom claro ao fundo, sem dither), e na tela o agente inteiro em
// dither, como o firmware mostra: o corpo de canto cortado e os olhos, sobre o fundo escuro da tela.

// O corpo do agente (raio 29 % em três cantos, o canto de baixo à esquerda cortado), como contorno SVG.
function agentPath(x: number, y: number, s: number) {
  const r = 0.29 * s, c = 0.054 * s;
  return `M${f(x + r)} ${f(y)}H${f(x + s - r)}A${f(r)} ${f(r)} 0 0 1 ${f(x + s)} ${f(y + r)}V${f(y + s - r)}` +
    `A${f(r)} ${f(r)} 0 0 1 ${f(x + s - r)} ${f(y + s)}H${f(x + c)}A${f(c)} ${f(c)} 0 0 1 ${f(x)} ${f(y + s - c)}` +
    `V${f(y + r)}A${f(r)} ${f(r)} 0 0 1 ${f(x + r)} ${f(y)}Z`;
}

function agentInside(agent: [string, string], n: number, x: number, y: number, s: number, id: string, blink: boolean) {
  const t = tones(agent);
  const cell = s / n;
  const rects: string[] = [];
  for (let j = 0; j < n; j++) {
    let start = 0, run = -1;
    for (let i = 0; i <= n; i++) {
      const k = i < n ? toneAt(i, j, n) : -1;
      if (k === run) continue;
      if (run >= 0) rects.push(`<rect x="${f(x + start * cell)}" y="${f(y + j * cell)}" width="${f((i - start) * cell + 0.04)}" height="${f(cell + 0.04)}" fill="${t[run]}"/>`); // um fio de sobra: sem emendas ao girar
      start = i; run = k;
    }
  }
  const ey = y + (EYE.cy - EYE.h / 2) * s, eh = EYE.h * s, ew = EYE.w * s;
  const kt = `keyTimes="0;0.94;0.97;1" dur="4s" repeatCount="indefinite"`;
  const anim = blink
    ? `<animate attributeName="height" values="${f(eh)};${f(eh)};${f(eh * 0.12)};${f(eh)}" ${kt}/><animate attributeName="y" values="${f(ey)};${f(ey)};${f(ey + eh * 0.44)};${f(ey)}" ${kt}/>`
    : "";
  const eyes = EYE.x.map((cx) => `<rect x="${f(x + cx * s - ew / 2)}" y="${f(ey)}" width="${f(ew)}" height="${f(eh)}" rx="${f(ew / 2)}">${anim}</rect>`).join("");
  return `<clipPath id="${id}"><path d="${agentPath(x, y, s)}"/></clipPath>` +
    `<g clip-path="url(#${id})" shape-rendering="crispEdges">${rects.join("")}</g><g fill="#ffffff">${eyes}</g>`;
}

const SCREEN = "#0b1626"; // o fundo da tela do firmware: um azul quase preto

// A frente lisa: casca em degradê, moldura preta, tela e o agente nela.
function frontInside(shell: [string, string], agent: [string, string], n: number, x: number, y: number, s: number, id: string, blink: boolean) {
  const mm = s / 46;
  const gs = 40.15 * mm, gx = x + (s - gs) / 2, gy = y + (s - gs) / 2;
  const ds = 28.12 * mm, dx = x + (s - ds) / 2, dy = y + (s - ds) / 2;
  const as = ds * 0.66, ax = dx + (ds - as) / 2, ay = dy + (ds - as) / 2;
  return `<linearGradient id="${id}-casca" x1="0" y1="0" x2="0.35" y2="1"><stop offset="0" stop-color="${shell[0]}"/><stop offset="1" stop-color="${shell[1]}"/></linearGradient>` +
    `<rect x="${f(x)}" y="${f(y)}" width="${f(s)}" height="${f(s)}" rx="${f(5.8 * mm)}" fill="url(#${id}-casca)"/>` +
    `<rect x="${f(gx)}" y="${f(gy)}" width="${f(gs)}" height="${f(gs)}" rx="${f(3.4 * mm)}" fill="${BEZEL}"/>` +
    `<rect x="${f(dx)}" y="${f(dy)}" width="${f(ds)}" height="${f(ds)}" rx="${f(1.2 * mm)}" fill="${SCREEN}"/>` +
    agentInside(agent, n, ax, ay, as, `${id}-agente`, blink);
}

function inside(shell: [string, string], agent: [string, string], n: number, blink = false) {
  const S = 220, X = (V - S) / 2, Y = 22, mm = S / 46;
  const buttons = [-10, 0, 10].map((d) => `<rect x="${f(V / 2 + (d - 3) * mm)}" y="${f(Y - 1.9 * mm)}" width="${f(6 * mm)}" height="${f(3.2 * mm)}" rx="${f(1.2 * mm)}"/>`).join("");
  return svg(`<g fill="${shell[0]}">${buttons}</g>${frontInside(shell, agent, n, X, Y, S, "f", blink)}`);
}

// Em perspectiva, como a do dither, com a casca lisa: o topo no tom claro, a lateral escurecendo para baixo.
function insidePerspective(shell: [string, string], agent: [string, string], n: number, blink = false) {
  const S = 168, mm = S / 46, DEPTH = 16;
  const ox = -0.5 * mm, oy = -0.42 * mm;
  const X = (V - S - DEPTH * ox) / 2 + 2, Y = (V - S - DEPTH * oy) / 2 + 6;
  const R = 5.8 * mm;
  const layers: string[] = [];
  for (let k = DEPTH * 3; k > 0; k--) {
    const d = k / 3;
    layers.push(`<rect x="${f(X + d * ox)}" y="${f(Y + d * oy)}" width="${S}" height="${S}" rx="${f(R)}"/>`);
  }
  const top = mix(shell[0], "#ffffff", 0.25);
  const grad = `<linearGradient id="lado" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${top}"/><stop offset="0.055" stop-color="${top}"/>` +
    `<stop offset="0.055" stop-color="${mix(shell[0], shell[1], 0.55)}"/><stop offset="1" stop-color="${mix(shell[1], "#000000", 0.25)}"/></linearGradient>`;
  const at = (u: number, v: number, h: number) => [X + u * mm + v * ox, Y + v * oy - h * mm];
  const buttons: string[] = [];
  const brx = 3.5 * mm, bry = 3.5 * mm * 0.42, bh = 1.8 * mm;
  for (const b of [-11, 0, 11]) {
    const [ex, ey] = at(23 + b, DEPTH / 2, 0);
    buttons.push(
      `<ellipse cx="${f(ex)}" cy="${f(ey)}" rx="${f(brx)}" ry="${f(bry)}" fill="${shell[1]}"/>` +
      `<rect x="${f(ex - brx)}" y="${f(ey - bh)}" width="${f(2 * brx)}" height="${f(bh)}" fill="${shell[1]}"/>` +
      `<ellipse cx="${f(ex)}" cy="${f(ey - bh)}" rx="${f(brx)}" ry="${f(bry)}" fill="${top}"/>`,
    );
  }
  const side = (v: number, y: number) => `matrix(${f(ox)} ${f(oy)} 0 ${mm} ${f(X + v * ox)} ${f(Y + y * mm + v * oy)})`;
  const dark = mix(shell[1], "#000000", 0.45);
  const port = `<rect transform="${side(DEPTH * 0.42, 24)}" width="3" height="10" rx="1.5" fill="${dark}"/>` +
    `<rect transform="${side(DEPTH * 0.42 + 0.6, 17.5)}" width="1.6" height="1.6" rx="0.8" fill="${dark}"/>`;
  return svg(`<defs>${grad}</defs><g fill="url(#lado)">${layers.join("")}</g>${port}${buttons.join("")}${frontInside(shell, agent, n, X, Y, S, "f", blink)}`);
}

// ---------- O Charm em 3D, em qualquer posição ----------
// Um modelo simples em projeção ortográfica: a casca é o contorno da frente (46 mm, cantos de 5,8 mm) puxado 16 mm
// para trás, em faixas iluminadas uma a uma; os botões são cilindros no topo; a frente (moldura, tela e agente) e a
// USB-C são desenhos planos levados para o seu plano por uma matriz. Como o corpo é convexo, basta desenhar as faces
// que olham para quem vê. Eixos do aparelho: x para a direita, y para baixo, z saindo da tela.
type P3 = [number, number, number];
type Pose = { yaw: number; pitch: number; roll: number };
const rad = (d: number) => (d * Math.PI) / 180;
function rotation({ yaw, pitch, roll }: Pose) {
  const [cy, sy, cx, sx, cz, sz] = [Math.cos(rad(yaw)), Math.sin(rad(yaw)), Math.cos(rad(pitch)), Math.sin(rad(pitch)), Math.cos(rad(roll)), Math.sin(rad(roll))];
  return (p: P3): P3 => {
    let [x, y, z] = p;
    [x, z] = [x * cy + z * sy, -x * sy + z * cy]; // yaw: gira em volta do eixo vertical
    [y, z] = [y * cx - z * sx, y * sx + z * cx]; // pitch: inclina para a frente ou para trás
    [x, y] = [x * cz - y * sz, x * sz + y * cz]; // roll: gira no plano da tela
    return [x, y, z];
  };
}
const LIGHT: P3 = (() => { const l: P3 = [-0.35, -0.8, 0.5]; const m = Math.hypot(...l); return l.map((v) => v / m) as P3; })();

function charm3d(shell: [string, string], agent: [string, string], pose: Pose, cx: number, cy: number, k: number, id: string, n = 18) {
  const D = 16, W = 46, R = 5.8;
  const rot = rotation(pose);
  const local = (p: P3): P3 => [p[0] - W / 2, p[1] - W / 2, p[2] + D / 2]; // gira em volta do centro do corpo
  const proj = (p: P3) => { const r = rot(local(p)); return [cx + r[0] * k, cy + r[1] * k, r[2]] as const; };
  const facing = (nrm: P3) => rot(nrm)[2] > 1e-3;
  const lit = (nrm: P3) => { const r = rot(nrm); return Math.max(0, r[0] * LIGHT[0] + r[1] * LIGHT[1] + r[2] * LIGHT[2]); };
  const shade = (nrm: P3) => { const l = lit(nrm); return l > 0.5 ? mix(shell[0], "#ffffff", (l - 0.5) * 0.5) : mix(mix(shell[1], "#000000", 0.35), shell[0], l * 2); };
  // Um plano: a origem e os dois eixos (em mm do aparelho) viram uma matriz SVG.
  const plane = (o: P3, ex: P3, ey: P3) => {
    const [ox, oy] = proj(o);
    const a = proj([o[0] + ex[0], o[1] + ex[1], o[2] + ex[2]]), b = proj([o[0] + ey[0], o[1] + ey[1], o[2] + ey[2]]);
    return `matrix(${f(a[0] - ox)} ${f(a[1] - oy)} ${f(b[0] - ox)} ${f(b[1] - oy)} ${f(ox)} ${f(oy)})`;
  };
  // O contorno da frente, com a normal de cada trecho.
  const outline: { p: [number, number]; n: [number, number] }[] = [];
  const corners: [number, number, number][] = [[W - R, R, -90], [W - R, W - R, 0], [R, W - R, 90], [R, R, 180]];
  for (const [ccx, ccy, start] of corners)
    for (let i = 0; i <= 10; i++) {
      const a = rad(start + 9 * i);
      outline.push({ p: [ccx + R * Math.cos(a), ccy + R * Math.sin(a)], n: [Math.cos(a), Math.sin(a)] });
    }
  const parts: string[] = [];
  for (let i = 0; i < outline.length; i++) {
    const A = outline[i], B = outline[(i + 1) % outline.length];
    const nrm: P3 = [(A.n[0] + B.n[0]) / 2, (A.n[1] + B.n[1]) / 2, 0];
    if (!facing(nrm)) continue;
    const pts = [[A.p[0], A.p[1], 0], [B.p[0], B.p[1], 0], [B.p[0], B.p[1], -D], [A.p[0], A.p[1], -D]].map((q) => proj(q as P3));
    const c = shade(nrm);
    parts.push(`<path d="M${pts.map((q) => `${f(q[0])} ${f(q[1])}`).join("L")}Z" fill="${c}" stroke="${c}" stroke-width="0.8" stroke-linejoin="round"/>`);
  }
  // A USB-C e o furo do microfone, na lateral esquerda.
  if (facing([-1, 0, 0])) {
    const dark = mix(shell[1], "#000000", 0.5);
    parts.push(`<g transform="${plane([0, 24, -5.2], [0, 0, -1], [0, 1, 0])}" fill="${dark}"><rect width="3" height="10" rx="1.5"/><rect x="0.7" y="-6.5" width="1.6" height="1.6" rx="0.8"/></g>`);
  }
  // A traseira, quando aparece.
  if (facing([0, 0, -1])) parts.push(`<rect transform="${plane([0, 0, -D], [1, 0, 0], [0, 1, 0])}" width="${W}" height="${W}" rx="${R}" fill="${shade([0, 0, -1])}"/>`);
  // Os botões, quando o topo aparece: cilindros de 7 mm, 1,8 mm acima do topo, no meio da profundidade.
  if (facing([0, -1, 0])) {
    for (const bx of [12, 23, 34]) {
      for (let i = 0; i < 24; i++) {
        const a0 = rad(i * 15), a1 = rad((i + 1) * 15), am = (a0 + a1) / 2;
        const nrm: P3 = [Math.cos(am), 0, Math.sin(am)];
        if (!facing(nrm)) continue;
        const ring = (a: number, h: number) => proj([bx + 3.5 * Math.cos(a), -h, -D / 2 + 3.5 * Math.sin(a)]);
        const pts = [ring(a0, 0), ring(a1, 0), ring(a1, 1.8), ring(a0, 1.8)];
        const c = shade(nrm);
        parts.push(`<path d="M${pts.map((q) => `${f(q[0])} ${f(q[1])}`).join("L")}Z" fill="${c}" stroke="${c}" stroke-width="0.6"/>`);
      }
      parts.push(`<circle transform="${plane([bx, -1.8, -D / 2], [1, 0, 0], [0, 0, 1])}" r="3.5" fill="${mix(shade([0, -1, 0]), "#ffffff", 0.15)}"/>`);
    }
  }
  // A frente: casca, moldura, tela e o agente, no plano da tela.
  if (facing([0, 0, 1])) parts.push(`<g transform="${plane([0, 0, 0], [1, 0, 0], [0, 1, 0])}">${frontInside(shell, agent, n, 0, 0, W, id, false)}</g>`);
  return parts.join("");
}

// O banner do README (1280 × 400, e o PNG em 2×): vários Charms, cada um numa posição e na cor de um agente.
function banner() {
  const Wb = 1280, Hb = 400;
  const scene: [keyof typeof COLORS, Pose, number, number, number][] = [
    ["teal", { yaw: -55, pitch: -16, roll: 0 }, 150, 215, 3.0],
    ["violet", { yaw: 0, pitch: 62, roll: -14 }, 360, 250, 3.1],
    ["sky", { yaw: 28, pitch: -18, roll: 0 }, 640, 195, 4.4],
    ["amber", { yaw: -26, pitch: -20, roll: 8 }, 935, 230, 3.2],
    ["rose", { yaw: 62, pitch: -14, roll: -4 }, 1135, 215, 3.0],
  ];
  const shadows = scene.map(([, , x, y, k]) => `<ellipse cx="${x}" cy="${f(y + 33 * k)}" rx="${f(26 * k)}" ry="${f(4.5 * k)}" fill="#000" opacity="0.35" filter="url(#sombra)"/>`).join("");
  const things = scene.map(([c, pose, x, y, k], i) => charm3d(COLORS[c], COLORS[c], pose, x, y, k, `b${i}`)).join("");
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${Wb}" height="${Hb}" viewBox="0 0 ${Wb} ${Hb}"><title>Agentes Charm</title>` +
    `<defs><radialGradient id="ceu" cx="0.5" cy="0.35" r="0.75"><stop offset="0" stop-color="#16253a"/><stop offset="1" stop-color="#0f0f0e"/></radialGradient>` +
    `<filter id="sombra" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="6"/></filter></defs>` +
    `<rect width="${Wb}" height="${Hb}" rx="16" fill="url(#ceu)"/>${shadows}${things}</svg>\n`;
}

// A imagem de quando alguém compartilha o link do repositório (social preview do GitHub, 1280 × 640): o nome, uma
// frase e três Charms. O texto usa a Onest do repositório; o PNG sai do navegador (ver README desta pasta).
function social() {
  const Wb = 1280, Hb = 640;
  const scene: [keyof typeof COLORS, Pose, number, number, number][] = [
    ["violet", { yaw: 0, pitch: 62, roll: 12 }, 1105, 470, 3.0],
    ["amber", { yaw: -30, pitch: -18, roll: 10 }, 1110, 215, 2.7],
    ["sky", { yaw: 28, pitch: -18, roll: 0 }, 875, 335, 4.6],
  ];
  const shadows = scene.map(([, , x, y, k]) => `<ellipse cx="${x}" cy="${f(y + 33 * k)}" rx="${f(26 * k)}" ry="${f(4.5 * k)}" fill="#000" opacity="0.35" filter="url(#sombra)"/>`).join("");
  const things = scene.map(([c, pose, x, y, k], i) => charm3d(COLORS[c], COLORS[c], pose, x, y, k, `s${i}`)).join("");
  const fonts = "../firmware/tools/fonts";
  const mark = `<g transform="translate(80 92) scale(1.25)"><path fill="url(#marca)" d="M10.12 2H21.88A8.12 8.12 0 0 1 30 10.12V21.88A8.12 8.12 0 0 1 21.88 30H3.51A1.51 1.51 0 0 1 2 28.49V10.12A8.12 8.12 0 0 1 10.12 2Z"/><rect x="11.2" y="11.24" width="2.6" height="7.56" rx="1.3" fill="#fff"/><rect x="18.2" y="11.24" width="2.6" height="7.56" rx="1.3" fill="#fff"/></g>`;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${Wb}" height="${Hb}" viewBox="0 0 ${Wb} ${Hb}"><title>Agentes Charm</title>` +
    `<style>@font-face{font-family:Onest;src:url(${fonts}/onest-latin-wght-normal.woff2) format("woff2");font-weight:100 900}` +
    `@font-face{font-family:Onest;src:url(${fonts}/onest-latin-ext-wght-normal.woff2) format("woff2");font-weight:100 900;unicode-range:U+0100-024F}` +
    `text{font-family:Onest,system-ui,sans-serif}</style>` +
    `<defs><radialGradient id="ceu" cx="0.72" cy="0.45" r="0.7"><stop offset="0" stop-color="#17283f"/><stop offset="1" stop-color="#0f0f0e"/></radialGradient>` +
    `<linearGradient id="marca" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8cc3ff"/><stop offset="1" stop-color="#0063d1"/></linearGradient>` +
    `<filter id="sombra" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="6"/></filter></defs>` +
    `<rect width="${Wb}" height="${Hb}" fill="url(#ceu)"/>${mark}` +
    `<text x="132" y="122" font-size="26" font-weight="600" fill="#a3a39e">agentes.chat</text>` +
    `<text x="76" y="300" font-size="92" font-weight="700" fill="#efefec" letter-spacing="-2.5">Agentes</text>` +
    `<text x="76" y="396" font-size="92" font-weight="700" fill="#efefec" letter-spacing="-2.5">Charm</text>` +
    `<text font-size="30" font-weight="500" fill="#a3a39e"><tspan x="80" y="462">Converse por voz com os seus agentes,</tspan><tspan x="80" y="502">num aparelhinho de mesa.</tspan></text>` +
    `<text x="80" y="568" font-size="22" font-weight="500" fill="#8f8f89">ESP32-S3 · firmware aberto · MIT</text>` +
    `${shadows}${things}</svg>\n`;
}

mkdirSync(`${OUT}/png`, { recursive: true });
mkdirSync(`${OUT}/cores`, { recursive: true });
await Bun.write(`${OUT}/charm.svg`, avatar(COLORS.sky, 44));
await Bun.write(`${OUT}/charm-piscando.svg`, avatar(COLORS.sky, 44, true));
await Bun.write(`${OUT}/charm-3d.svg`, perspective(COLORS.sky, 56));
await Bun.write(`${OUT}/charm-3d-piscando.svg`, perspective(COLORS.sky, 56, true));
for (const [name, c] of Object.entries(COLORS)) await Bun.write(`${OUT}/cores/charm-${name}.svg`, avatar(c, 44));
for (const px of [16, 32, 48, 64, 128, 256, 512, 1024]) {
  const src = `${OUT}/png/.charm-${px}.svg`;
  await Bun.write(src, avatar(COLORS.sky, cellsFor(px), false, px <= 32));
  await $`rsvg-convert -w ${px} -h ${px} ${src} -o ${OUT}/png/charm-${px}.png && rm ${src}`;
}
await $`magick ${OUT}/png/charm-16.png ${OUT}/png/charm-32.png ${OUT}/png/charm-48.png ${OUT}/favicon.ico`;
for (const px of [256, 512, 1024]) await $`rsvg-convert -w ${px} -h ${px} ${OUT}/charm-3d.svg -o ${OUT}/png/charm-3d-${px}.png`;
mkdirSync(`${OUT}/dentro/cores`, { recursive: true });
await Bun.write(`${OUT}/dentro/charm.svg`, inside(COLORS.sky, COLORS.sky, 18));
await Bun.write(`${OUT}/dentro/charm-piscando.svg`, inside(COLORS.sky, COLORS.sky, 18, true));
await Bun.write(`${OUT}/dentro/charm-3d.svg`, insidePerspective(COLORS.sky, COLORS.sky, 18));
await Bun.write(`${OUT}/dentro/charm-3d-piscando.svg`, insidePerspective(COLORS.sky, COLORS.sky, 18, true));
for (const [name, c] of Object.entries(COLORS)) await Bun.write(`${OUT}/dentro/cores/charm-${name}.svg`, inside(c, c, 18));
for (const px of [256, 512, 1024]) {
  await $`rsvg-convert -w ${px} -h ${px} ${OUT}/dentro/charm.svg -o ${OUT}/dentro/charm-${px}.png`;
  await $`rsvg-convert -w ${px} -h ${px} ${OUT}/dentro/charm-3d.svg -o ${OUT}/dentro/charm-3d-${px}.png`;
}
mkdirSync(`${OUT}/poses`, { recursive: true });
const POSES: Record<string, Pose> = {
  direita: { yaw: 28, pitch: -18, roll: 0 },
  esquerda: { yaw: -26, pitch: -20, roll: 8 },
  "de-lado": { yaw: 62, pitch: -14, roll: -4 },
  "de-lado-esquerda": { yaw: -55, pitch: -16, roll: 0 },
  deitado: { yaw: 0, pitch: 62, roll: -14 },
  frente: { yaw: 0, pitch: -8, roll: 0 },
};
for (const [name, pose] of Object.entries(POSES))
  for (const [cname, c] of Object.entries(COLORS))
    await Bun.write(`${OUT}/poses/charm-${name}-${cname}.svg`, svg(charm3d(c, c, pose, V / 2, V / 2 + 4, 3.6, "p")));
await Bun.write(`${import.meta.dir}/banner.svg`, banner());
await $`rsvg-convert -w 2560 ${import.meta.dir}/banner.svg -o ${import.meta.dir}/banner.png`;
await Bun.write(`${import.meta.dir}/social.svg`, social());
console.log(`avatar em ${OUT}`);
