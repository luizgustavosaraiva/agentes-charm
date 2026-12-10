// Gera core/agent_art.c a partir do motor de desenho dos agentes do agentes.chat
// (packages/ui/src/agent/engine.js): cores, estilos de olho e acessórios em pixel art.
// Uso: bun tools/gen_agent_art.ts <caminho do engine.js> core/agent_art.c
const [enginePath, out] = process.argv.slice(2);
const e = await import(enginePath);
const hex = (h: string) => `0x${h.slice(1, 7)}`;
let c = "// Gerado por tools/gen_agent_art.ts a partir de packages/ui/src/agent/engine.js. Não editar à mão.\n";
c += '#include "agent_art.h"\n\n';
c += "const agent_color_t AGENT_COLORS[] = {\n";
for (const [name, [top, bottom]] of Object.entries(e.AGENT_GRADIENTS as Record<string, string[]>))
  c += `    {"${name}", ${hex(top)}, ${hex(bottom)}},\n`;
c += "};\nconst int AGENT_COLOR_COUNT = sizeof(AGENT_COLORS) / sizeof(AGENT_COLORS[0]);\n\n";
const kinds = ["pill", "arc", "lid", "cup", "ring", "cross", "slant", "heart", "star", "spiral"];
c += "const eye_style_t EYE_STYLE_LIST[] = {\n";
for (const [name, s] of Object.entries(e.EYE_STYLES as Record<string, any>)) {
  const k = kinds.indexOf(s.kind ?? "pill");
  c += `    {"${name}", ${s.w}f, ${s.h}f, ${s.cy}f, ${k < 0 ? 0 : k}},\n`;
}
c += "};\nconst int EYE_STYLE_COUNT = sizeof(EYE_STYLE_LIST) / sizeof(EYE_STYLE_LIST[0]);\n\n";
c += "const accessory_color_t ACCESSORY_COLORS[] = {\n";
// A tela do Charm é escura: as letras que o app troca no tema escuro (a haste e a borda do headset) vêm nessa cor,
// senão somem no fundo quase preto.
const ink = (ch: string, h: string) => (e.accessoryInk ? e.accessoryInk(ch, true) : h);
for (const [ch, h] of Object.entries(e.ACCESSORY_PALETTE as Record<string, string>))
  c += `    {'${ch}', ${hex(ink(ch, h))}},\n`;
c += "    {'A', 0xff6b5e},\n};\nconst int ACCESSORY_COLOR_COUNT = sizeof(ACCESSORY_COLORS) / sizeof(ACCESSORY_COLORS[0]);\n\n";
c += "const accessory_t ACCESSORY_LIST[] = {\n";
for (const [name, a] of Object.entries(e.ACCESSORIES as Record<string, any>)) {
  c += `    {"${name}", ${a.ox}, ${a.oy}, ${a.rows.length}, (const char *const[]){\n`;
  for (const r of a.rows) c += `        ${JSON.stringify(r)},\n`;
  c += "    }},\n";
}
c += "};\nconst int ACCESSORY_COUNT = sizeof(ACCESSORY_LIST) / sizeof(ACCESSORY_LIST[0]);\n";
await Bun.write(out, c);
console.log("ok", Object.keys(e.ACCESSORIES).length, "acessórios");
