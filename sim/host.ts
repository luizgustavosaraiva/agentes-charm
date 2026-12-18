// O Charm virtual: roda o núcleo do firmware (build/sim/libagsim.so) e faz o papel da placa.
//
//   bun sim/host.ts --board spotpear-154-muma --server http://127.0.0.1:3300 [--state DIR] [--port 3399] [--headless]
//
// - A rede é de verdade: o WebSocket e o HTTP do núcleo saem daqui para o servidor agentes.chat.
// - A tela, o toque e os botões ficam numa página local (http://127.0.0.1:<porta>/): o mouse é o dedo.
// - O microfone recebe um WAV (16 kHz mono) e o alto-falante grava cada fala em <estado>/audio/.
// - Uma API HTTP na mesma porta deixa os testes dirigirem o aparelho (veja sim/README.md).
//
// O perfil da placa vem do mesmo boards/<placa>/board.h que o firmware usa.
import { dlopen, FFIType, ptr, toArrayBuffer } from "bun:ffi";
import { appendFileSync, existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { deflateSync } from "node:zlib";
import { boardProfile } from "./profile";

const here = import.meta.dir;
const firmware = resolve(here, "../firmware");

function arg(name: string, fallback?: string) {
  const i = process.argv.indexOf(`--${name}`);
  return i > 0 ? process.argv[i + 1] : fallback;
}
const headless = process.argv.includes("--headless");
const boardName = arg("board", "waveshare-154") as string;
const port = Number(arg("port", "3399"));
const stateDir = resolve(arg("state", join(process.env.HOME ?? "/tmp", ".agentes-charm-sim", boardName)) as string);
// O servidor: o lab local por padrão. Nunca o padrão do firmware (o serviço público) sem pedir: um aparelho virtual
// não pareia em produção por acaso.
const server = arg("server", "http://127.0.0.1:3300") as string;

const profile = boardProfile(boardName);
const bootedAt = Date.now();

// ---- a biblioteca ----------------------------------------------------------------------------------------------

const libPath = join(firmware, "build/sim/libagsim.so");
if (!existsSync(libPath)) throw new Error("compile antes: sim/build.sh");
const { symbols: sim } = dlopen(libPath, {
  agsim_setup: {
    args: [FFIType.cstring, FFIType.cstring, FFIType.cstring, FFIType.i32, FFIType.i32, FFIType.i32],
    returns: FFIType.void,
  },
  agsim_display: { args: [FFIType.i32, FFIType.i32, FFIType.i32, FFIType.i32, FFIType.i32], returns: FFIType.void },
  agsim_start: { args: [], returns: FFIType.void },
  agsim_next: { args: [FFIType.ptr, FFIType.i32, FFIType.ptr, FFIType.ptr, FFIType.ptr], returns: FFIType.i32 },
  agsim_ws_event: { args: [FFIType.i32, FFIType.i32, FFIType.ptr, FFIType.i32, FFIType.i32], returns: FFIType.void },
  agsim_http_reply: { args: [FFIType.i32, FFIType.i32, FFIType.ptr, FFIType.i32], returns: FFIType.void },
  agsim_frame: { args: [FFIType.ptr], returns: FFIType.u32 },
  agsim_screen_w: { args: [], returns: FFIType.i32 },
  agsim_screen_h: { args: [], returns: FFIType.i32 },
  agsim_backlight: { args: [], returns: FFIType.i32 },
  agsim_targets: { args: [FFIType.ptr, FFIType.i32], returns: FFIType.i32 },
  agsim_screen_plan: { args: [FFIType.ptr], returns: FFIType.i32 },
  agsim_touch: { args: [FFIType.i32, FFIType.i32, FFIType.i32], returns: FFIType.void },
  agsim_button: { args: [FFIType.i32, FFIType.i32], returns: FFIType.void },
  agsim_mic: { args: [FFIType.ptr, FFIType.i32], returns: FFIType.void },
  agsim_wifi: { args: [FFIType.i32], returns: FFIType.void },
  agsim_wifi_ssid: { args: [FFIType.ptr], returns: FFIType.void },
  agsim_advance: { args: [FFIType.i32], returns: FFIType.void },
  agsim_power: { args: [FFIType.i32, FFIType.i32, FFIType.i32, FFIType.i32], returns: FFIType.void },
  agsim_imu_present: { args: [FFIType.i32], returns: FFIType.void },
  agsim_accel: { args: [FFIType.i32, FFIType.i32, FFIType.i32], returns: FFIType.void },
  agsim_echo_fail: { args: [FFIType.i32], returns: FFIType.void },
  agsim_connect: { args: [FFIType.cstring], returns: FFIType.i32 },
  agsim_connect_result: { args: [FFIType.ptr, FFIType.i32], returns: FFIType.i32 },
});

const cstr = (s: string) => Buffer.from(`${s}\0`, "utf8");
mkdirSync(join(stateDir, "kv"), { recursive: true });
mkdirSync(join(stateDir, "audio"), { recursive: true });
// O servidor pedido entra como se a pessoa o tivesse escolhido nos Ajustes (a mesma chave da NVS).
writeFileSync(join(stateDir, "kv", "gadget.server.s"), server.replace(/\/+$/, ""));
sim.agsim_imu_present(profile.imu ? 1 : 0);
sim.agsim_display(profile.w, profile.h, profile.round ? 1 : 0, profile.oled ? 1 : 0, profile.widthUm);
sim.agsim_setup(
  cstr(stateDir),
  cstr(profile.name),
  cstr(profile.title),
  profile.touch ? 1 : 0,
  profile.plus ? 1 : 0,
  profile.pwr ? 1 : 0,
);


// Os alvos de toque da tela mostrada (os botões que o núcleo desenhou), em pixels do painel: os testes tocam por nome.
type Target = { label: string; x: number; y: number; w: number; h: number };
const targetBuf = new Uint8Array(8192);
function targets(): Target[] {
  const n = sim.agsim_targets(ptr(targetBuf), targetBuf.length);
  return JSON.parse(new TextDecoder().decode(targetBuf.subarray(0, n)));
}
// O plano da tela que o núcleo montou (core/screen.h): onde o quadro cai, a unidade e o tamanho em unidades.
const planBuf = new Int32Array(8);
function screenPlan() {
  if (!sim.agsim_screen_plan(ptr(planBuf))) return null;
  const [x, y, w, h, unitQ8, uw, uh, form] = planBuf;
  return { frame: { x, y, w, h }, unitQ8, uw, uh, form: ["quadrada", "deitada", "redonda"][form] };
}

// ---- o que o aparelho fez (para a página e os testes) ----------------------------------------------------------

type Note = { at: number; kind: "log" | "event" | "speech" | "net"; text: string };
const notes: Note[] = [];
let noteSeq = 0;
const watchers = new Set<(n: Note & { seq: number }) => void>();
function note(kind: Note["kind"], text: string) {
  const n = { at: Date.now(), kind, text, seq: ++noteSeq };
  notes.push(n);
  if (notes.length > 3000) notes.shift();
  appendFileSync(join(stateDir, "registro.log"), `${new Date(n.at).toISOString()} ${kind} ${text}\n`);
  if (!headless || kind !== "log") console.log(kind === "log" ? text : `[${kind}] ${text}`);
  for (const w of watchers) w(n);
}

// Para os testes: os quadros de texto que o servidor mandou e as últimas trocas HTTP (só deste Charm virtual).
const frames: { at: number; frame: Record<string, unknown> }[] = [];
const exchanges: { at: number; method: string; path: string; status: number; body: string }[] = [];

// ---- a rede de verdade -----------------------------------------------------------------------------------------

let socket: WebSocket | null = null;
let socketUrl = "";
let reconnectMs = 5000;
let wanted = false;
let netUp = true;

function connect() {
  if (!wanted || !netUp || socket?.readyState === WebSocket.OPEN || socket?.readyState === WebSocket.CONNECTING) return;
  const ws = new WebSocket(socketUrl);
  ws.binaryType = "arraybuffer";
  socket = ws;
  ws.onopen = () => sim.agsim_ws_event(0, 0, null, 0, 0);
  ws.onmessage = (m) => {
    const bytes = typeof m.data === "string" ? Buffer.from(m.data, "utf8") : Buffer.from(m.data as ArrayBuffer);
    const op = typeof m.data === "string" ? 1 : 2;
    if (op === 1) {
      try {
        frames.push({ at: Date.now(), frame: JSON.parse(m.data as string) });
        if (frames.length > 500) frames.shift();
      } catch {}
    }
    sim.agsim_ws_event(2, op, bytes.length ? ptr(bytes) : null, bytes.length, 0);
  };
  ws.onclose = (c) => {
    if (socket !== ws) return;
    if (c.code >= 1000) {
      const code = Buffer.from([c.code >> 8, c.code & 255]);
      sim.agsim_ws_event(2, 8, ptr(code), 2, 0);
    }
    sim.agsim_ws_event(1, 0, null, 0, 0);
    socket = null;
    if (wanted) setTimeout(connect, reconnectMs);
  };
  ws.onerror = () => sim.agsim_ws_event(3, 0, null, 0, 0);
}

async function http(id: number, request: Buffer) {
  const text = request.toString("latin1");
  const split = text.indexOf("\n\n");
  const head = text.slice(0, split).split("\n");
  const body = request.subarray(split + 2);
  const [method, url] = head;
  const headers: Record<string, string> = {};
  for (const line of head.slice(2)) {
    const at = line.indexOf(": ");
    if (at > 0) headers[line.slice(0, at)] = line.slice(at + 2);
  }
  try {
    if (!netUp) throw new Error("Wi-Fi desligado no simulador");
    const res = await fetch(url as string, {
      method,
      headers,
      body: method === "GET" ? undefined : body,
      signal: AbortSignal.timeout(20000),
    });
    const data = Buffer.from(await res.arrayBuffer());
    const path = new URL(url as string).pathname;
    note("net", `${method} ${path} → ${res.status} (${data.length} bytes)`);
    const text = res.headers.get("content-type")?.includes("json") ? data.toString("utf8").slice(0, 4000) : "";
    exchanges.push({ at: Date.now(), method: method as string, path, status: res.status, body: text });
    if (exchanges.length > 50) exchanges.shift();
    sim.agsim_http_reply(id, res.status, data.length ? ptr(data) : null, data.length);
  } catch (e) {
    note("net", `${method} ${url} falhou: ${(e as Error).message}`);
    sim.agsim_http_reply(id, -1, null, 0);
  }
}

// ---- o alto-falante: cada fala vira um WAV ---------------------------------------------------------------------

let speech: Buffer[] = [];
let speechTimer: ReturnType<typeof setTimeout> | null = null;
export const spoken: { file: string; ms: number }[] = [];
// Os sons do app que o Charm tocou (core/sound.c registra "som: <nome>" ao começar cada um), para os testes.
export const cues: { name: string; at: number }[] = [];

function wav(pcm: Buffer, rate = 16000) {
  const h = Buffer.alloc(44);
  h.write("RIFF", 0);
  h.writeUInt32LE(36 + pcm.length, 4);
  h.write("WAVEfmt ", 8);
  h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20);
  h.writeUInt16LE(1, 22);
  h.writeUInt32LE(rate, 24);
  h.writeUInt32LE(rate * 2, 28);
  h.writeUInt16LE(2, 32);
  h.writeUInt16LE(16, 34);
  h.write("data", 36);
  h.writeUInt32LE(pcm.length, 40);
  return Buffer.concat([h, pcm]);
}

// O que o alto-falante recebeu desde que ligou (para os testes): quantos bytes, o volume do último pedaço, a amplitude
// mais alta e quando chegou o último.
export const speakerStats = { bytes: 0, volume: 0, peak: 0, at: 0 };

function speaker(pcm: Buffer, volume: number) {
  speakerStats.bytes += pcm.length;
  speakerStats.volume = volume;
  speakerStats.at = Date.now();
  for (let i = 0; i + 1 < pcm.length; i += 2) speakerStats.peak = Math.max(speakerStats.peak, Math.abs(pcm.readInt16LE(i)));
  speech.push(pcm);
  if (speechTimer) clearTimeout(speechTimer);
  speechTimer = setTimeout(() => {
    const all = Buffer.concat(speech);
    speech = [];
    const file = join(stateDir, "audio", `fala-${Date.now()}.wav`);
    writeFileSync(file, wav(all));
    const ms = Math.round(all.length / 32);
    spoken.push({ file, ms });
    note("speech", `${ms} ms → ${file}`);
  }, 400);
}

// Um WAV PCM 16 bits mono para o microfone (16 kHz; outra taxa é convertida, de modo simples).
export function readWav(file: string): Int16Array {
  const b = readFileSync(file);
  let at = 12;
  let rate = 16000;
  let channels = 1;
  while (at < b.length - 8) {
    const id = b.toString("ascii", at, at + 4);
    const size = b.readUInt32LE(at + 4);
    if (id === "fmt ") {
      channels = b.readUInt16LE(at + 10);
      rate = b.readUInt32LE(at + 12);
    }
    if (id === "data") {
      // Um WAV gravado em fluxo pode dizer um tamanho maior que o arquivo: vale o que existe.
      const frames = Math.floor(Math.min(size, b.length - at - 8) / 2 / channels);
      const out = new Int16Array(Math.floor((frames * 16000) / rate));
      for (let i = 0; i < out.length; i++) {
        const src = Math.min(frames - 1, Math.floor((i * rate) / 16000));
        out[i] = b.readInt16LE(at + 8 + src * 2 * channels);
      }
      return out;
    }
    at += 8 + size + (size & 1);
  }
  throw new Error(`sem áudio em ${file}`);
}

// ---- a tela em PNG ---------------------------------------------------------------------------------------------

const W = sim.agsim_screen_w();
const H = sim.agsim_screen_h();
const frameBuf = Buffer.alloc(W * H * 2);
let generation = 0;

function crc32(buf: Buffer) {
  let c = ~0;
  for (const byte of buf) {
    c ^= byte;
    for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xedb88320 : c >>> 1;
  }
  return ~c >>> 0;
}

function chunk(type: string, data: Buffer) {
  const len = Buffer.alloc(4);
  len.writeUInt32BE(data.length);
  const body = Buffer.concat([Buffer.from(type, "ascii"), data]);
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(body));
  return Buffer.concat([len, body, crc]);
}

// O quadro do painel (RGB565 com os bytes trocados) em RGB de 8 bits. Na tela redonda, o que fica fora do círculo
// não existe no painel: sai cinza na imagem, para o print mostrar a borda de verdade.
function rgb() {
  generation = sim.agsim_frame(ptr(frameBuf));
  const out = Buffer.alloc(W * H * 3);
  const r = Math.min(W, H) / 2;
  for (let i = 0; i < W * H; i++) {
    if (profile.round) {
      const dx = (i % W) + 0.5 - W / 2, dy = Math.floor(i / W) + 0.5 - H / 2;
      if (dx * dx + dy * dy > r * r) {
        out.fill(0x2a, i * 3, i * 3 + 3);
        continue;
      }
    }
    const v = (frameBuf[i * 2] << 8) | frameBuf[i * 2 + 1];
    out[i * 3] = ((v >> 11) & 31) * 255 / 31;
    out[i * 3 + 1] = ((v >> 5) & 63) * 255 / 63;
    out[i * 3 + 2] = (v & 31) * 255 / 31;
  }
  return out;
}

export function screenPng() {
  const pixels = rgb();
  const raw = Buffer.alloc((W * 3 + 1) * H);
  for (let y = 0; y < H; y++) pixels.copy(raw, y * (W * 3 + 1) + 1, y * W * 3, (y + 1) * W * 3);
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(W, 0);
  ihdr.writeUInt32BE(H, 4);
  ihdr[8] = 8;
  ihdr[9] = 2;
  return Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk("IHDR", ihdr),
    chunk("IDAT", deflateSync(raw)),
    chunk("IEND", Buffer.alloc(0)),
  ]);
}

// ---- o laço: esvazia a fila de saída do núcleo -----------------------------------------------------------------

const out = Buffer.alloc(1 << 20);
const meta = new Int32Array(3);
const metaBuf = Buffer.from(meta.buffer);

function drain() {
  for (let i = 0; i < 400; i++) {
    const n = sim.agsim_next(ptr(out), out.length, ptr(metaBuf), ptr(metaBuf, 4), ptr(metaBuf, 8));
    if (n === 0) return;
    const [kind, id, op] = [meta[0], meta[1], meta[2]];
    const data = n > 0 ? Buffer.from(out.subarray(0, n)) : Buffer.alloc(0);
    switch (kind) {
      case 1: // abrir o WebSocket
        socketUrl = data.toString("utf8");
        reconnectMs = op || 5000;
        wanted = true;
        note("net", `WebSocket ${socketUrl}`);
        connect();
        break;
      case 2: // enviar
        if (op === 1) {
          try {
            const f = JSON.parse(data.toString("utf8"));
            frames.push({ at: Date.now(), frame: { ...f, sent: true } });
          } catch {}
        }
        if (socket?.readyState === WebSocket.OPEN) socket.send(op === 1 ? data.toString("utf8") : data);
        break;
      case 3: // fechar
        wanted = false;
        socket?.close();
        socket = null;
        break;
      case 4:
        http(id, data);
        break;
      case 5: {
        const line = data.toString("utf8");
        const cue = /^I \(\d+\) som: (\w+)$/.exec(line);
        if (cue) cues.push({ name: cue[1] as string, at: Date.now() }), cues.splice(0, cues.length - 100);
        // O primeiro pedaço de uma fala no alto-falante (o núcleo diz; os sons do app não contam): sim/test.ts mede com ele.
        if (line.endsWith("som: fala: primeiro áudio")) note("event", "fala: primeiro áudio");
        note("log", line);
        break;
      }
      case 6: {
        const event = data.toString("utf8");
        note("event", event);
        if (event === "restart") restart();
        break;
      }
      case 7:
        speaker(data, op);
        break;
    }
  }
}

function restart() {
  // O aparelho reinicia: um processo novo com os mesmos argumentos (o estado fica em disco, como a NVS).
  note("event", "reiniciando o Charm virtual");
  wanted = false;
  socket?.close();
  for (const s of servers) s.stop(true);
  setTimeout(() => {
    Bun.spawn(process.argv, { stdio: ["inherit", "inherit", "inherit"] });
    process.exit(0);
  }, 150);
}

// ---- a página e a API ------------------------------------------------------------------------------------------

const page = readFileSync(join(here, "web/index.html"), "utf8");
const pressed = new Set<number>();

function say(pcm: Int16Array) {
  // Segura BOOT (ou o dedo, numa placa sem botão para isso) enquanto o "microfone" toca o WAV.
  sim.agsim_mic(ptr(pcm), pcm.length);
  return Math.round(pcm.length / 16) + 600;
}

const servers: { stop(force?: boolean): void }[] = [];
servers.push(Bun.serve({
  port,
  hostname: "127.0.0.1",
  async fetch(req, srv) {
    const url = new URL(req.url);
    if (url.pathname === "/ws" && srv.upgrade(req)) return;
    if (url.pathname === "/") return new Response(page, { headers: { "content-type": "text/html; charset=utf-8" } });
    if (url.pathname.startsWith("/audio/")) {
      const file = join(stateDir, "audio", url.pathname.slice(7).replace(/[^\w.-]/g, ""));
      return existsSync(file) ? new Response(Bun.file(file)) : new Response("não encontrado", { status: 404 });
    }
    if (url.pathname === "/api/mic-wav" && req.method === "POST") {
      const file = join(stateDir, "mic.wav");
      writeFileSync(file, Buffer.from(await req.arrayBuffer()));
      return Response.json({ ok: true, ms: say(readWav(file)) });
    }
    if (url.pathname === "/api/screen.png") return new Response(screenPng(), { headers: { "content-type": "image/png" } });
    if (url.pathname === "/api/state")
      return Response.json({
        board: profile,
        boot: bootedAt,
        pid: process.pid,
        generation,
        backlight: sim.agsim_backlight(),
        online: socket?.readyState === WebSocket.OPEN,
        wifi: netUp,
        spoken,
        sounds: cues,
        lastSound: cues.at(-1) ?? null,
        speaker: speakerStats,
        targets: targets(),
        plan: screenPlan(),
      });
    if (url.pathname === "/api/frames") return Response.json(frames);
    if (url.pathname === "/api/targets") return Response.json(targets());
    if (url.pathname === "/api/http") return Response.json(exchanges);
    if (url.pathname === "/api/notes") {
      const since = Number(url.searchParams.get("since") ?? 0);
      return Response.json(notes.filter((n) => (n as Note & { seq: number }).seq > since));
    }
    if (req.method !== "POST") return new Response("não encontrado", { status: 404 });
    const body = (await req.json().catch(() => ({}))) as Record<string, unknown>;
    switch (url.pathname) {
      case "/api/quit":
        setTimeout(() => process.exit(0), 50);
        return Response.json({ ok: true });
      case "/api/touch":
        sim.agsim_touch(body.down ? 1 : 0, Number(body.x ?? 120), Number(body.y ?? 120));
        return Response.json({ ok: true });
      case "/api/button":
        sim.agsim_button(Number(body.button), body.pressed ? 1 : 0);
        return Response.json({ ok: true });
      case "/api/mic": {
        const pcm = readWav(String(body.wav));
        const ms = say(pcm.subarray(Math.round(Number(body.fromMs ?? 0) * 16),
          body.toMs === undefined ? pcm.length : Math.round(Number(body.toMs) * 16)));
        return Response.json({ ok: true, ms });
      }
      case "/api/echo":  // o cancelamento de eco não começa na próxima ligação (como sem RAM interna na placa)
        sim.agsim_echo_fail(body.fail ? 1 : 0);
        return Response.json({ ok: true });
      case "/api/wifi":  // {up, ssid?}: liga ou desliga o Wi-Fi; `ssid` leva o Charm a outra rede (casa, trabalho)
        netUp = body.up !== false;
        if (typeof body.ssid === "string" && body.ssid) sim.agsim_wifi_ssid(cstr(body.ssid));
        sim.agsim_wifi(netUp ? 1 : 0);
        if (!netUp) socket?.close();
        else connect();
        return Response.json({ ok: true });
      // A etapa "Conectar ao agentes.chat" da página de instalação, como o cabo a faz (Improv 0x20).
      case "/api/connect":
        return Response.json({ ok: sim.agsim_connect(cstr(String(body.server ?? ""))) === 1 });
      case "/api/connect-result": {
        const buf = Buffer.alloc(160);
        if (!sim.agsim_connect_result(ptr(buf), buf.length)) return Response.json({ ready: false });
        const [state, code] = buf.toString("utf8", 0, buf.indexOf(0)).split("\t");
        return Response.json({ ready: true, state, code });
      }
      case "/api/advance":  // {seconds}: o relógio interno anda (a hora certa não muda)
        sim.agsim_advance(Math.max(0, Math.round(Number(body.seconds) || 0)));
        return Response.json({ ok: true });
      case "/api/accel": {  // a aceleração em g, na ordem da tela (z saindo da tela): {x, y, z}
        const mg = (v: unknown, d: number) => Math.round(Number(v ?? d) * 1000);
        sim.agsim_accel(mg(body.x, 0), mg(body.y, 0), mg(body.z, 1));
        return Response.json({ ok: true, present: profile.imu });
      }
      case "/api/power":
        sim.agsim_power(Number(body.mv ?? 4000), Number(body.percent ?? 80), body.charging ? 1 : 0, body.usb ? 1 : 0);
        return Response.json({ ok: true });
    }
    return new Response("não encontrado", { status: 404 });
  },
  websocket: {
    open(ws) {
      const send = (n: Note & { seq: number }) => ws.send(JSON.stringify({ note: n }));
      (ws as unknown as { data: unknown }).data = send;
      watchers.add(send);
      ws.send(JSON.stringify({ board: profile, w: W, h: H }));
      for (const n of notes.slice(-300)) ws.send(JSON.stringify({ note: { ...n, old: true } }));
    },
    close(ws) {
      watchers.delete((ws as unknown as { data: (n: Note & { seq: number }) => void }).data);
    },
    message(_ws, raw) {
      if (typeof raw !== "string") {
        // O microfone do computador: PCM 16 kHz mono vindo da página enquanto se segura para falar.
        const b = Buffer.from(raw as Uint8Array);
        const pcm = new Int16Array(b.buffer, b.byteOffset, Math.floor(b.length / 2));
        if (pcm.length) sim.agsim_mic(ptr(pcm), pcm.length);
        return;
      }
      const m = JSON.parse(String(raw)) as Record<string, number>;
      if (m.touch !== undefined) sim.agsim_touch(m.touch, m.x, m.y);
      if (m.button !== undefined) {
        sim.agsim_button(m.button, m.pressed);
        if (m.pressed) pressed.add(m.button);
        else pressed.delete(m.button);
      }
      if (m.wifi !== undefined) {
        netUp = m.wifi === 1;
        sim.agsim_wifi(m.wifi);
        if (!netUp) socket?.close();
        else connect();
      }
    },
  },
}));

// A página pede o quadro por um WebSocket próprio: a cada geração nova, o RGB565 cru vai inteiro.
const frameClients = new Set<{ send(b: Buffer): void }>();
servers.push(Bun.serve({
  port: port + 1,
  hostname: "127.0.0.1",
  fetch(req, srv) {
    if (srv.upgrade(req)) return;
    return new Response("só WebSocket", { status: 400 });
  },
  websocket: {
    open(ws) {
      frameClients.add(ws as unknown as { send(b: Buffer): void });
    },
    close(ws) {
      frameClients.delete(ws as unknown as { send(b: Buffer): void });
    },
    message() {},
  },
}));


let shownGen = -1;
setInterval(() => {
  drain();
  if (!frameClients.size) return;
  const gen = sim.agsim_frame(ptr(frameBuf));
  if (gen === shownGen) return;
  shownGen = gen;
  const msg = Buffer.concat([Buffer.from([sim.agsim_backlight()]), frameBuf]);
  for (const c of frameClients) c.send(msg);
}, 10);

note("event", `Charm virtual: ${profile.title} (${profile.name}), estado em ${stateDir}`);
if (!headless) note("event", `abra http://127.0.0.1:${port}/`);
sim.agsim_start();
