// Gera core/sounds_data.c a partir do sintetizador de sons do agentes.chat (packages/ui/src/sfx/synth.ts, ADR 0070):
// o MESMO código que toca no app renderiza cada som, e o resultado é convertido para o que o codec do Charm usa
// (16 kHz, 16 bits, mono) e guardado em flash (const). Só o estilo padrão do app ("tactile", a madeira); o Charm não
// tem a escolha de estilo.
// Uso: bun tools/gen_sounds.ts <caminho de packages/ui/src/sfx/synth.ts> core/sounds_data.c
// O synth.ts é puro (sem dependências, ruído com semente): rodar de novo com o mesmo arquivo dá o mesmo resultado.
import { execFileSync } from "node:child_process";
import { dirname } from "node:path";

const [synthPath, out] = process.argv.slice(2);
if (!synthPath || !out) throw new Error("uso: bun tools/gen_sounds.ts <synth.ts> <core/sounds_data.c>");
const synth = await import(synthPath);
const STYLE = "tactile";
const RATE = 16000;
// Na ordem de enum sound_id_t em core/sounds.h.
const NAMES = ["send", "reply", "done", "attention", "approved", "error", "stop", "discard", "record"] as const;

// 44,1 kHz -> 16 kHz: passa-baixa de sinc com janela de Blackman logo abaixo de Nyquist (7,2 kHz), amostrado
// direto nas posições de saída. O pico não muda (o synth já o fixou).
function resample(x: Float32Array): Float32Array {
  const ratio = synth.SAMPLE_RATE / RATE;
  const cutoff = (RATE * 0.45) / synth.SAMPLE_RATE;  // em ciclos por amostra de entrada
  const half = 24;
  const n = Math.floor(x.length / ratio);
  const y = new Float32Array(n);
  for (let i = 0; i < n; i++) {
    const c = i * ratio;
    let acc = 0;
    for (let k = Math.ceil(c - half); k <= Math.floor(c + half); k++) {
      if (k < 0 || k >= x.length) continue;
      const d = k - c;
      const arg = 2 * Math.PI * cutoff * d;
      const sinc = d === 0 ? 1 : Math.sin(arg) / arg;
      const w = 0.42 + 0.5 * Math.cos((Math.PI * d) / half) + 0.08 * Math.cos((2 * Math.PI * d) / half);
      acc += x[k] * 2 * cutoff * sinc * w;
    }
    y[i] = acc;
  }
  return y;
}

let rev = "desconhecida";
try {
  const dir = dirname(synthPath);
  rev = execFileSync("git", ["-C", dir, "rev-parse", "--short", "HEAD"], { encoding: "utf8" }).trim();
} catch {}

let c = `// Gerado por tools/gen_sounds.ts a partir de packages/ui/src/sfx/synth.ts do agentes.chat (commit ${rev}, estilo ${STYLE}).\n`;
c += "// Não editar à mão. Para gerar de novo: bun tools/gen_sounds.ts <agentes-chat>/packages/ui/src/sfx/synth.ts core/sounds_data.c\n";
c += `// PCM de 16 bits, mono, ${RATE} Hz, em flash (const): tocado direto dali, sem copiar para a RAM.\n`;
c += '#include "sounds.h"\n\n';
const rows: string[] = [];
let total = 0;
for (const name of NAMES) {
  const pcm = resample(synth.renderSound(STYLE, name));
  const samples = Array.from(pcm, (v) => Math.max(-32768, Math.min(32767, Math.round(v * 32767))));
  total += samples.length * 2;
  c += `static const int16_t PCM_${name.toUpperCase()}[${samples.length}] = {`;
  for (let i = 0; i < samples.length; i++) c += `${i % 16 === 0 ? "\n    " : " "}${samples[i]},`;
  c += "\n};\n\n";
  rows.push(`    [SND_${name.toUpperCase()}] = {"${name}", PCM_${name.toUpperCase()}, ${samples.length}},`);
  console.log(`${name}: ${(samples.length / RATE).toFixed(3)} s, ${samples.length * 2} bytes`);
}
c += `const sound_clip_t SOUND_CLIPS[SND_COUNT] = {\n${rows.join("\n")}\n};\n`;
await Bun.write(out, c);
console.log(`total: ${total} bytes de PCM`);
