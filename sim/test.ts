// Testes do Charm virtual contra um servidor agentes.chat de verdade (o lab), sem janela.
//
//   bun sim/test.ts --board spotpear-154-muma --server http://127.0.0.1:3300 --login-file conta.txt \
//     [--agent Lodi] [--kept Suporte] [--only pair,talk,...] [--out pasta]
//
// O arquivo de login tem duas linhas, "email: ..." e "senha: ...": a conta que aprova o pareamento (e pede a
// atualização), como uma pessoa faria no app. Use uma conta de teste.
//
// Cada passo dirige o aparelho como uma pessoa (dedo, BOOT, microfone com um WAV) e confere o que o servidor e a
// tela mostram. As telas de cada passo ficam em --out (padrão: sim/out/<placa>/).
import { mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { startFakeServer } from "./fake-server";
import { boardProfile } from "./profile";

const here = import.meta.dir;
function arg(name: string, fallback?: string) {
  const i = process.argv.indexOf(`--${name}`);
  return i > 0 ? process.argv[i + 1] : fallback;
}
const board = arg("board", "waveshare-154") as string;
const profile = boardProfile(board);
// --fake: o servidor de teste deste repositório, sem lab nem conta (o CI e as PRs de placa nova usam este).
const fake = process.argv.includes("--fake");
const fakePort = Number(arg("fake-port", "3390"));
if (fake) startFakeServer(fakePort);
const server = fake
  ? `http://127.0.0.1:${fakePort}`
  : (arg("server", "http://127.0.0.1:3300") as string).replace(/\/+$/, "");
const loginFile = arg("login-file");
const agentName = arg("agent", "Lodi") as string;
const keptName = arg("kept");
const only = arg("only")?.split(",");
const port = Number(arg("port", "3399"));
const out = resolve(arg("out", join(here, "out", board)) as string);
const state = join(out, "estado");
const sim = `http://127.0.0.1:${port}`;

type Frame = { at: number; frame: Record<string, any> };
type Note = { at: number; kind: string; text: string; seq: number };

const sleep = (ms: number) => Bun.sleep(ms);
const results: { step: string; ok: boolean; detail: string; ms: number }[] = [];

async function api(path: string, body?: unknown) {
  const res = await fetch(`${sim}${path}`, body === undefined ? {} : { method: "POST", body: JSON.stringify(body) });
  return res.headers.get("content-type")?.includes("json") ? res.json() : res.arrayBuffer();
}
const frames = async () => (await api("/api/frames")) as Frame[];
const notes = async () => (await api("/api/notes")) as Note[];
// Os sons do app que o Charm tocou desde `since` (o simulador os registra em /api/state).
const sounds = async (since: number) =>
  (((await api("/api/state")) as { sounds: { name: string; at: number }[] }).sounds ?? []).filter((c) => c.at >= since);
const heardSound = (name: string, since: number, ms = 8000) =>
  until(`o som "${name}"`, ms, async () => (await sounds(since)).find((c) => c.name === name));

async function until<T>(what: string, ms: number, probe: () => Promise<T | undefined | null | false>): Promise<T> {
  const end = Date.now() + ms;
  for (;;) {
    const v = await probe();
    if (v) return v as T;
    if (Date.now() > end) throw new Error(`esperei ${ms / 1000} s: ${what}`);
    await sleep(200);
  }
}

async function shot(name: string) {
  const png = Buffer.from((await api("/api/screen.png")) as ArrayBuffer);
  writeFileSync(join(out, `${name}.png`), png);
}

// O plano da tela como o núcleo o montou (core/screen.h, em /api/state): onde o quadro cai, a unidade e o tamanho
// dele em unidades.
type Plan = { frame: { x: number; y: number; w: number; h: number }; unitQ8: number; uw: number; uh: number; form: string };
let plan: Plan | null = null;
async function planOf(): Promise<Plan> {
  while (!plan) {
    const st = (await api("/api/state").catch(() => null)) as { plan?: Plan } | null;
    if (st?.plan) plan = st.plan;
    else await sleep(100);
  }
  return plan;
}

// O dedo num ponto da tela. Os gestos dos passos estão no desenho de 240×240 (o meio é 120, 120): o ponto vai para a
// mesma proporção do quadro de cada tela, e dali para pixels (nas placas de 240 px, o mesmo ponto).
async function touch(down: boolean, x: number, y: number) {
  const p = await planOf();
  const px = (u: number) => Math.sign(u) * Math.floor((Math.abs(u) * p.unitQ8 + 128) / 256);
  const ux = Math.round((x * p.uw) / 240), uy = Math.round((y * p.uh) / 240);
  return api("/api/touch", { down, x: p.frame.x + px(ux), y: p.frame.y + px(uy) });
}
const touchPx = (down: boolean, x: number, y: number) => api("/api/touch", { down, x, y });

// Os botões que a tela mostrada desenhou (o núcleo registra cada um com o nome e a área de toque, em pixels).
type Target = { id: number; label: string; x: number; y: number; w: number; h: number };
const targets = async () => ((await api("/api/state")) as { targets: Target[] }).targets ?? [];
// Toca no botão `label` (o primeiro com esse nome) no meio da área dele. Espera ele aparecer; `optional` não falha.
async function tapOn(label: string, optional = false) {
  const t = optional
    ? (await targets()).find((t) => t.label === label)
    : await until(`o botão "${label}"`, 3000, async () => (await targets()).find((t) => t.label === label));
  if (!t) return false;
  const x = t.x + Math.floor(t.w / 2), y = t.y + Math.floor(t.h / 2);
  // Um toque de dedo de verdade dura 100 a 150 ms. O painel é lido quando a tela pergunta, e um quadro de animação
  // pode levar mais que 60 ms numa máquina ocupada: um toque mais curto que isso cairia entre duas leituras.
  await touchPx(true, x, y);
  await sleep(120);
  await touchPx(false, x, y);
  await sleep(400);
  return true;
}

// Toca um item de uma lista em páginas, virando a página até ele aparecer (na deitada cabe um item por página).
async function tapInList(label: string, pages = 8) {
  for (let i = 0; i < pages; i++) {
    if (await tapOn(label, true)) return;
    await swipe(120, 200, 120, 60, 300);
    await sleep(700);
  }
  await tapOn(label);
}

// Um gesto do dedo: pontos de (x0,y0) a (x1,y1) em `ms` (em unidades).
async function swipe(x0: number, y0: number, x1: number, y1: number, ms = 250) {
  const steps = 8;
  for (let i = 0; i <= steps; i++) {
    const x = Math.round(x0 + ((x1 - x0) * i) / steps);
    const y = Math.round(y0 + ((y1 - y0) * i) / steps);
    await touch(true, x, y);
    await sleep(ms / steps);
  }
  await touch(false, x1, y1);
  await sleep(400);
}

// Devolve o horário em que o BOOT foi solto: dali a pessoa espera a resposta.
async function pressBoot(ms: number) {
  await api("/api/button", { button: 0, pressed: true });
  await sleep(ms);
  await api("/api/button", { button: 0, pressed: false });
  return Date.now();
}

async function step(name: string, fn: () => Promise<string>) {
  if (only && !only.includes(name)) return;
  const t = Date.now();
  try {
    const detail = await fn();
    results.push({ step: name, ok: true, detail, ms: Date.now() - t });
    console.log(`✓ ${name} (${((Date.now() - t) / 1000).toFixed(1)} s) ${detail}`);
  } catch (e) {
    results.push({ step: name, ok: false, detail: (e as Error).message, ms: Date.now() - t });
    console.log(`✗ ${name}: ${(e as Error).message}`);
    await shot(`falhou-${name}`).catch(() => {});
  }
}

// ---- a conta que aprova --------------------------------------------------------------------------------------

let cookie = "";
let orgId = "";
// O Charm deste teste, pelo id que o próprio pareamento devolveu. Nada é pedido a outro Charm da conta: a mesma
// pessoa pode ter aparelhos de verdade, e uma atualização numa placa real só acontece pelo clique dela.
let gadgetId = "";
// Todos os que este teste pareou (o passo "ask" pareia de novo): todos saem no fim.
const pairedIds = new Set<string>();
async function login() {
  if (fake) return "servidor de teste";
  if (!loginFile) throw new Error("--login-file: a conta de teste que aprova o pareamento");
  const text = readFileSync(loginFile, "utf8");
  const email = text.match(/^email:\s*(.+)$/m)?.[1]?.trim();
  const password = text.match(/^senha:\s*(.+)$/m)?.[1]?.trim();
  if (!email || !password) throw new Error(`${loginFile} precisa das linhas "email:" e "senha:"`);
  const res = await fetch(`${server}/api/auth/sign-in/email`, {
    method: "POST",
    headers: { "content-type": "application/json", origin: server },
    body: JSON.stringify({ email, password }),
  });
  if (!res.ok) throw new Error(`login recusado (${res.status})`);
  cookie = res.headers
    .getSetCookie()
    .map((c) => c.split(";")[0])
    .join("; ");
  const me = (await app("GET", "/me")) as { organizations: { id: string; name: string }[] };
  orgId = me.organizations[0]?.id ?? "";
  if (!orgId) throw new Error("a conta não está em nenhum workspace");
  return me.organizations[0].name;
}

async function app(method: string, path: string, payload: Record<string, unknown> = {}) {
  const res = await fetch(`${server}/api/app${path}`, {
    method,
    headers: { cookie, origin: server, "content-type": "application/json" },
    body: method === "GET" ? undefined : JSON.stringify(payload),
  });
  const body = await res.text();
  if (!res.ok) throw new Error(`${method} ${path} → ${res.status} ${body.slice(0, 200)}`);
  return body ? JSON.parse(body) : {};
}

// ---- o aparelho ----------------------------------------------------------------------------------------------

let host: ReturnType<typeof Bun.spawn> | null = null;
function startHost() {
  host = Bun.spawn(
    ["bun", join(here, "host.ts"), "--board", board, "--server", server, "--state", state, "--port", String(port), "--headless"],
    { stdout: Bun.file(join(out, "simulador.log")), stderr: "inherit" },
  );
}

const agents = async () => {
  const f = (await frames()).filter((x) => x.frame.type === "ready" || x.frame.type === "agents").at(-1);
  return (f?.frame.agents ?? []) as { id: string; name: string; noAi?: string }[];
};
const selected = async () => (await frames()).filter((x) => x.frame.sent && x.frame.type === "select").at(-1)?.frame.agentId;

// Desliza até o agente pedido ficar escolhido (para a esquerda é o próximo).
async function choose(name: string) {
  const list = await agents();
  const target = list.find((a) => a.name.toLowerCase().startsWith(name.toLowerCase()));
  if (!target) throw new Error(`sem o agente ${name} (há: ${list.map((a) => a.name).join(", ")})`);
  for (let i = 0; i < list.length * 2 && (await selected()) !== target.id; i++) {
    const now = await selected();
    const at = list.findIndex((a) => a.id === now);
    const target_i = list.indexOf(target);
    if (at < 0 || target_i > at) await swipe(200, 150, 50, 150);
    else await swipe(50, 150, 200, 150);
  }
  if ((await selected()) !== target.id) throw new Error(`não consegui escolher ${target.name}`);
  return target;
}

// Fala o WAV segurando BOOT, como uma pessoa: o microfone toca o arquivo enquanto o botão está apertado.
async function talk(wav: string) {
  const { ms } = (await api("/api/mic", { wav })) as { ms: number };
  releasedAt = await pressBoot(ms + 400);
  return ms;
}
// Quando o BOOT da última fala foi solto (a medição da espera começa aí).
let releasedAt = 0;

// Para onde vai a espera de uma fala: ms desde que o BOOT foi solto até cada marco (quadros do servidor, a fala tocada).
async function timeline(since: number) {
  const fs = (await frames()).filter((f) => f.at >= since);
  const first = (pick: (f: Frame) => boolean) => fs.find(pick)?.at;
  const marks: [string, number | undefined][] = [
    ["talk.end", first((f) => !!f.frame.sent && f.frame.type === "talk.end")],
    ["sent", first((f) => f.frame.type === "sent")],
    ["heard", first((f) => f.frame.type === "heard")],
    ["agente pensa", first((f) => f.frame.type === "agent" && f.frame.state !== "idle")],
    ["texto", first((f) => f.frame.type === "reply")],
    ["1º áudio", (await notes()).find((n) => n.at >= since && n.text === "fala: primeiro áudio")?.at],
    ["fim", first((f) => f.frame.type === "reply.end")],
  ];
  const line = marks.flatMap(([name, at]) => (at ? [`${name} +${at - releasedAt}`] : [])).join(", ");
  return `${line} (ms)`;
}

const FAKE_AGENTS_ID = "00000000-0000-4000-8000-000000000001";
const pergunta = join(here, "fixtures", "pergunta.wav");

mkdirSync(out, { recursive: true });
rmSync(state, { recursive: true, force: true });
startHost();
await until("o simulador subir", 15000, async () => fetch(`${sim}/api/state`).then((r) => r.ok).catch(() => false));

try {
  await step("pair", async () => {
    const org = await login();
    const ex = await until("o pedido de código", 20000, async () =>
      ((await api("/api/http")) as { path: string; status: number; body: string }[]).find(
        (e) => e.path === "/api/gadgets/pair" && e.status === 200,
      ),
    );
    const body = JSON.parse(ex.body);
    const code = body.userCode ?? body.user_code;
    await shot("1-codigo");
    if (fake) {
      await fetch(`${server}/_fake/approve`, { method: "POST", body: JSON.stringify({ userCode: code }) });
    } else {
      const paired = (await app("POST", `/organizations/${orgId}/gadgets/pair/${encodeURIComponent(code)}/confirm`)) as {
        id: string;
      };
      gadgetId = paired.id;
      pairedIds.add(gadgetId);
    }
    const ready = await until("o Charm entrar no workspace", 30000, async () =>
      (await frames()).find((f) => f.frame.type === "ready"),
    );
    await sleep(1500);
    await shot("2-pareado");
    return `código ${code} aceito (${org}); ${ready.frame.agents.length} agentes, sobe em ${ready.frame.listen?.join(",") || "pcm"}`;
  });

  await step("offer", async () => {
    // Versão nova no servidor: o Charm avisa na tela uma vez, sem instalar nada sozinho.
    if (!fake) return "pulado: só no servidor falso";
    await fetch(`${server}/_fake/offer`, { method: "POST", body: JSON.stringify({ version: "99.0.0" }) });
    await sleep(1200);
    await shot("4-versao-nova");
    return "aviso de 99.0.0 na tela";
  });

  await step("find", async () => {
    // "Encontrar dispositivo" do app: o Charm acorda, diz quem procura e como parar, toca alto e para pelo toque, por
    // um botão, pelo Parar do app e sozinho no limite; cada parada chega ao servidor, menos a do próprio app.
    const finds = () => frames().then((all) => all.filter((f) => f.frame.sent && f.frame.type === "find.status"));
    const stateOf = async () =>
      (await api("/api/state")) as { backlight: number; speaker: { bytes: number; volume: number; peak: number } };
    const start = async (seconds?: number) => {
      const since = Date.now();
      if (fake) await fetch(`${server}/_fake/find`, { method: "POST", body: JSON.stringify({ who: "Ana", seconds }) });
      else await app("POST", `/organizations/${orgId}/gadgets/${gadgetId}/find`);
      await until("o Charm confirmar que toca", 10000, async () =>
        (await finds()).find((f) => f.at >= since && f.frame.state === "ringing"),
      );
      return since;
    };
    // O som anda enquanto procura, no volume máximo e alto; depois de parar, nada mais chega ao alto-falante.
    const sounding = async () => {
      const a = (await stateOf()).speaker.bytes;
      await sleep(1000);
      return (await stateOf()).speaker.bytes > a;
    };
    const stoppedBy = async (since: number, by: string) =>
      until(`o Charm dizer que parou (${by})`, 10000, async () =>
        (await finds()).find((f) => f.at >= since && f.frame.state === "stopped" && f.frame.by === by),
      );
    const silent = async () => {
      await sleep(1500);  // o que já estava no codec acaba
      const a = (await stateOf()).speaker.bytes;
      await sleep(1500);
      return (await stateOf()).speaker.bytes === a;
    };
    if (fake) {
      const { features } = (await (await fetch(`${server}/_fake/state`)).json()) as { features: string[] };
      if (!features.includes("find")) throw new Error(`o hello não anuncia "find" (anunciou: ${features.join(",") || "nada"})`);
    }

    // Com a tela apagada (onde há PWR para apagar): o pedido acende o painel.
    if (profile.pwr) {
      await api("/api/button", { button: 2, pressed: true });
      await sleep(120);
      await api("/api/button", { button: 2, pressed: false });
      await until("a tela apagar", 5000, async () => (await stateOf()).backlight === 0 || undefined);
    }
    let since = await start();
    const first = await stateOf();
    if (first.backlight < 100) throw new Error(`a tela não acendeu no brilho máximo (${first.backlight})`);
    await sleep(700);
    await shot("find-1-procurando");
    if (!(await sounding())) throw new Error("nada chegou ao alto-falante");
    const loud = await stateOf();
    if (loud.speaker.volume !== 100 || loud.speaker.peak < 25000)
      throw new Error(`o som não está alto: volume ${loud.speaker.volume}, pico ${loud.speaker.peak}`);
    const said = (await notes()).find((n) => n.at >= since && n.text.includes("procurando este Charm a pedido de Ana"));
    if (!said) throw new Error("o Charm não registrou quem procura");

    // Um toque para.
    await touch(true, 120, 150);
    await sleep(60);
    await touch(false, 120, 150);
    await stoppedBy(since, "touch");
    if (!(await silent())) throw new Error("o som seguiu depois do toque");
    await sleep(300);
    await shot("find-2-parou-pelo-toque");

    // Um botão (BOOT) para.
    since = await start();
    await sleep(500);
    await pressBoot(120);
    await stoppedBy(since, "button");
    if (!(await silent())) throw new Error("o som seguiu depois do botão");

    // O Parar do app: o Charm para sem avisar de volta (o app já sabe).
    since = await start();
    await sleep(500);
    if (fake) await fetch(`${server}/_fake/find-stop`, { method: "POST" });
    else await app("DELETE", `/organizations/${orgId}/gadgets/${gadgetId}/find`);
    await until("a tela sair da procura", 5000, async () => (await sounding()) === false || undefined);
    if ((await finds()).some((f) => f.at >= since && f.frame.state === "stopped"))
      throw new Error("o Charm avisou o app de uma parada que foi do próprio app");

    // Sozinho no limite (o servidor falso diz 3 s; o de verdade diz 120).
    let limit = "";
    if (fake) {
      since = await start(3);
      await stoppedBy(since, "timeout");
      if (!(await silent())) throw new Error("o som seguiu depois do limite");
      limit = ", sozinho no limite";
    }
    await shot("find-3-fim");
    return `acordou a tela (brilho 100), volume 100 e pico ${loud.speaker.peak}; parou pelo toque, pelo botão e pelo app${limit}`;
  });

  await step("talk", async () => {
    const agent = await choose(agentName);
    const since = Date.now();
    const ms = await talk(pergunta);
    const start = await until("o Charm enviar a fala", 10000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "talk.start"),
    );
    const heard = await until("o servidor transcrever", 60000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.type === "heard"),
    );
    const reply = await until("a resposta", 120000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.type === "reply" && f.frame.agentId === agent.id),
    );
    await until("o Charm abrir a resposta", 10000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("resposta aberta")),
    );
    await sleep(800);
    await shot("3-resposta");
    await heardSound("send", since);
    const spoke = reply.frame.audio
      ? await until("a fala tocar", 60000, async () => (await notes()).find((n) => n.at >= reply.at && n.kind === "speech"))
      : null;
    const wait = await timeline(since);
    return `${ms} ms em ${start.frame.format ?? "pcm"} → ouviu "${heard.frame.text}" → ${agent.name}: "${String(reply.frame.text).slice(0, 60)}"${spoke ? `; fala ${spoke.text.split(" ")[0]} ms` : "; sem fala"}; espera após soltar o BOOT: ${wait}`;
  });

  await step("swipe-close", async () => {
    const since = Date.now();
    await swipe(120, 60, 120, 210, 300);
    await until("a resposta fechar", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("resposta fechada pelo toque")),
    );
    await sleep(500);
    await shot("4-fechada");
    return "deslizar para baixo fechou a resposta";
  });

  // Passa as páginas do menu até a do ícone `name` (pelos botões que a tela desenhou); devolve em qual página parou.
  const iconPage = async (name: string, pages: number) => {
    for (let i = 0; i < pages; i++) {
      if ((await targets()).some((t) => t.label === name)) return i;
      await swipe(200, 120, 40, 120, 250);
      await sleep(300);
    }
    throw new Error(`o ícone ${name} não está no menu`);
  };

  await step("menu", async () => {
    // O menu de ícones: deslizar para cima na tela principal abre; os ícones são alvos de pelo menos 7 mm, então a
    // grade muda com a tela (o Charm conta qual é ao abrir). Abre o Volume, volta, passa a página e fecha.
    let since = Date.now();
    await swipe(120, 200, 120, 40, 300);
    const opened = await until("o menu abrir", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("menu de ícones aberto")),
    );
    const [, cols, rows, pages] = opened.text.match(/(\d+)×(\d+) por página, (\d+) páginas/)!.map(Number);
    await sleep(400);
    await shot("10-menu");
    const page = await iconPage("Volume", pages);
    since = Date.now();
    await tapOn("Volume");
    await until("abrir o Volume", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("menu: Volume")),
    );
    await sleep(400);
    await shot("10-menu-volume");
    await swipe(120, 60, 120, 210, 300);
    await sleep(400);
    if (page === 0 && pages > 1) await swipe(200, 120, 40, 120, 250);
    await sleep(400);
    await shot("10-menu-pagina");
    since = Date.now();
    await swipe(120, 60, 120, 210, 300);
    await until("o menu fechar", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("menu de ícones fechado")),
    );
    return `${cols}×${rows} por página, ${pages} páginas; abriu o Volume, voltou e fechou`;
  });

  // O menu de ícones e os apps, para os passos que abrem um (os toques são nos botões que cada tela desenha, em
  // unidades).
  const openMenu = async () => {
    const since = Date.now();
    await swipe(120, 200, 120, 40, 300);
    const opened = await until("o menu abrir", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("menu de ícones aberto")),
    );
    const [, pages] = opened.text.match(/(\d+) páginas/)!.map(Number);
    await sleep(300);
    return pages;
  };
  const openApp = async (name: string) => {
    await iconPage(name, await openMenu());
    const since = Date.now();
    await tapOn(name);
    await until(`abrir ${name}`, 5000, async () => (await notes()).find((n) => n.at >= since && n.text.includes(`menu: ${name}`)));
    await sleep(400);
  };
  const tap = (x: number, y: number) => swipe(x, y, x, y, 60);
  const back = async () => {
    await swipe(120, 60, 120, 210, 300);
    await sleep(300);
  };
  const closeMenu = async () => {
    const since = Date.now();
    await back();
    await until("o menu fechar", 5000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("menu de ícones fechado")));
  };

  await step("apps", async () => {
    // Os apps do menu de ícones. O cronômetro conta, pausa e anota o tempo na conversa (com um servidor que sabe
    // "note"; senão, a tela pede para falar o tempo); o temporizador toca no fim; as calorias vão ao agente pela fala
    // marcada com o app. Os toques são nos botões que cada tela desenha (ui_apps.c), em unidades.
    // Cronômetro: Iniciar (a fileira de baixo), Pausar (à esquerda), e Anotar na conversa (a fileira de baixo de novo).
    await openApp("Cronômetro");
    await tapOn("Iniciar");
    await sleep(1200);
    await shot("11-cronometro");
    await tapOn("Pausar");
    let since = Date.now();
    await tapOn("Anotar na conversa");
    let noted: string;
    if (fake) {
      const note = await until("a anotação chegar ao servidor", 5000, async () =>
        (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "note"),
      );
      if (note.frame.app !== "cronometro" || !/^Cronômetro: 00:0[1-3],\d$/.test(note.frame.text))
        throw new Error(`anotação inesperada: ${JSON.stringify(note.frame)}`);
      noted = `anotou "${note.frame.text}"`;
    } else {
      await until("a tela de falar o tempo", 5000, async () =>
        (await notes()).find((n) => n.at >= since && n.text.includes("anotação por voz")),
      );
      noted = "o servidor não sabe \"note\": a tela pede para falar o tempo";
    }
    await sleep(400);
    await shot("11-cronometro-anotado");
    if (!fake) await back();
    await back();
    await closeMenu();
    if (fake) {
      // O agente respondeu à anotação: a resposta abre na tela principal, como qualquer outra.
      await until("a resposta à anotação", 5000, async () =>
        (await notes()).find((n) => n.at >= since && n.text.includes("resposta aberta")),
      );
      await sleep(400);
      await shot("11-cronometro-resposta");
      await swipe(120, 60, 120, 210, 300);
    }

    // Temporizador: − até 30 s (do padrão de 5 min: 3, 2, 1 min, 30 s), Iniciar, e espera tocar.
    await openApp("Temporizador");
    for (let i = 0; i < 4; i++) await tapOn("-");
    await shot("11-temporizador");
    await tapOn("Iniciar");
    const rang = await until("o temporizador tocar", 45000, async () =>
      (await notes()).find((n) => n.text.includes("tocando: Temporizador")),
    );
    await sleep(500);
    await shot("11-temporizador-tocando");
    await tap(120, 120);
    await until("parar", 5000, async () => (await notes()).find((n) => n.at >= rang.at && n.text.includes("Temporizador: parado")));
    await back();
    await closeMenu();

    // Calorias: segurar BOOT e falar; a fala vai marcada com o app, e a resposta abre na tela principal.
    await openApp("Calorias");
    await shot("11-calorias");
    since = Date.now();
    await talk(pergunta);
    const start = await until("a fala sair marcada", 10000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "talk.start"),
    );
    if (start.frame.app !== "calorias") throw new Error(`talk.start sem "app": ${JSON.stringify(start.frame)}`);
    await until("a resposta abrir", 120000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("resposta aberta")),
    );
    await sleep(600);
    await shot("11-calorias-resposta");
    await swipe(120, 60, 120, 210, 300);

    // Relógio: a hora e o alarme; tocar no alarme abre a edição, e deslizar para baixo guarda.
    await openApp("Relógio");
    await shot("11-relogio");
    since = Date.now();
    await tapOn("Alarme");
    await tapOn("+");  // hora +
    await shot("11-alarme");
    await back();
    const alarm = await until("guardar o alarme", 5000, async () =>
      (await notes()).find((n) => n.at >= since && /alarme \d\d:\d\d/.test(n.text)),
    );
    if (alarm.text.endsWith("desligado")) throw new Error(`mudar a hora devia ligar o alarme: ${alarm.text}`);
    await tapOn("Alarme");  // desliga de novo, para não tocar no meio de outro teste
    await tapOn("Ligado");
    await back();
    await back();
    await closeMenu();
    return `${noted}; temporizador de 30 s tocou e parou pelo toque; calorias com "app"; ${alarm.text.match(/alarme .*/)![0]}`;
  });

  await step("captura", async () => {
    // A captura (ADR 0308 do agentes.chat): os atalhos de anotar no começo do menu, a fala dita sem internet guardada
    // e mandada depois, e o gravador de conversas (os pedaços vão ao servidor e a ata volta). As telas desta etapa são
    // as pranchas da captura.
    const hello = (await frames()).find((f) => f.frame.sent && f.frame.type === "hello");
    for (const x of ["shortcuts", "queue", "rec"])
      if (!hello?.frame.features?.includes(x)) throw new Error(`o hello não anuncia "${x}"`);
    const fakeState = async () => (await fetch(`${server}/_fake/state`).then((r) => r.json())) as Record<string, any>;
    const ready = (await frames()).filter((f) => f.frame.type === "ready").at(-1);
    const names = ((ready?.frame.shortcuts ?? []) as { name: string }[]).map((x) => x.name);
    if (!names.length) return "pulado: o servidor não manda atalhos";
    const first = names[0];

    // O menu com os atalhos e o gravador antes de tudo.
    await openMenu();
    await shot("captura-02-menu-atalhos");
    const labels = (await targets()).map((t) => t.label);
    if (labels[0] !== first) throw new Error(`o menu não começa pelos atalhos: ${labels.join(", ")}`);

    // Um atalho: parado, gravando (com o BOOT apertado), anotando (soltou) e a resposta.
    let since = Date.now();
    await tapOn(first);
    await until(`abrir ${first}`, 5000, async () => (await notes()).find((n) => n.at >= since && n.text.includes(`menu: ${first}`)));
    await sleep(400);
    await shot("captura-01-atalho-parado");
    since = Date.now();
    const { ms } = (await api("/api/mic", { wav: pergunta })) as { ms: number };
    await api("/api/button", { button: 0, pressed: true });
    await sleep(Math.min(1500, ms / 2));
    await shot("captura-01-atalho-gravando");
    await sleep(ms + 400 - Math.min(1500, ms / 2));
    await api("/api/button", { button: 0, pressed: false });
    await sleep(150);
    await shot("captura-01-atalho-anotando");
    const start = await until("a fala sair marcada com o atalho", 10000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "talk.start"),
    );
    const app = (ready!.frame.shortcuts as { id: string }[])[0].id;
    if (start.frame.app !== app) throw new Error(`talk.start sem o app do atalho: ${JSON.stringify(start.frame)}`);
    await until("a resposta abrir", 60000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("resposta aberta")));
    await sleep(600);
    await shot("captura-01-atalho-resposta");
    await swipe(120, 60, 120, 210, 300);

    // Sem internet: a tela do atalho diz que a fala fica guardada; falar guarda, e o menu conta o que espera.
    await api("/api/wifi", { up: false });
    await sleep(1500);
    await openApp(first);
    await shot("captura-01-atalho-sem-internet");
    since = Date.now();
    await talk(pergunta);
    await until("guardar a fala", 15000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("guardada")));
    await sleep(300);
    await shot("captura-01-atalho-guardado");
    await openMenu();
    await shot("captura-02-menu-esperando");
    await closeMenu();
    since = Date.now();
    await api("/api/wifi", { up: true });
    const kept = await until("a fala guardada ir quando a internet voltou", 40000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "talk.start" && f.frame.queued),
    );
    if (kept.frame.app !== app || !kept.frame.id || !kept.frame.at) throw new Error(`fala guardada sem app, id ou hora: ${JSON.stringify(kept.frame)}`);
    await until("o servidor dizer que guardou", 10000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.type === "sent" && f.frame.id === kept.frame.id),
    );
    await until("a tela dizer que foi", 10000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("entregue")));
    await sleep(800);
    await swipe(120, 60, 120, 210, 300);  // fecha a resposta em texto, se abriu

    // O gravador: começo, gravando, pausado, gravando sem internet, fim e a ata.
    await openApp("Gravador");
    await shot("captura-03-gravador-comeco");
    since = Date.now();
    await tapOn("Gravar");
    await sleep(2500);
    await shot("captura-03-gravador-gravando");
    await tapOn("Pausar");
    await sleep(500);
    await shot("captura-03-gravador-pausado");
    await until("o primeiro pedaço chegar", 20000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.type === "sent" && f.frame.rec && f.frame.seq === 1),
    );
    await tapOn("Continuar");
    await api("/api/wifi", { up: false });
    await sleep(3000);
    await shot("captura-03-gravador-sem-internet");
    const up = Date.now();
    await api("/api/wifi", { up: true });
    await until("voltar a conectar", 30000, async () => (await frames()).find((f) => f.at >= up && f.frame.type === "ready"));
    await sleep(1500);
    await tapOn("Terminar");
    await sleep(600);
    await shot("captura-03-gravador-fim");
    const stop = await until("o rec.stop sair", 30000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "rec.stop"),
    );
    await until("todos os pedaços chegarem", 30000, async () => {
      const acks = (await frames()).filter((f) => f.at >= since && f.frame.type === "sent" && f.frame.rec === stop.frame.id);
      return new Set(acks.map((f) => f.frame.seq)).size >= stop.frame.segments ? acks : undefined;
    });
    // A ata aparece na tela principal (a do gravador diz que ela chega na DM).
    await tapOn("Ok");
    await closeMenu();
    await until("a ata chegar", 15000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("Ata na DM")));
    await sleep(500);
    await shot("captura-03-gravador-ata-pronta");
    let detail = `atalho "${first}" com app ${app}; fala guardada sem internet foi depois (${kept.frame.id}); gravação ${stop.frame.id}: ${stop.frame.segments} pedaço(s), ata recebida`;

    if (fake) {
      const st = await fakeState();
      const kinds = (st.recs as { type: string }[]).map((r) => r.type).join(",");
      if (!kinds.startsWith("rec.start,rec.pause,rec.resume")) throw new Error(`pedidos do gravador fora de ordem: ${kinds}`);
      if ((st.talks as { queued?: boolean }[]).filter((t) => t.queued).length !== 1) throw new Error("a fala guardada não chegou uma vez só");
      // Erro (o servidor recusa) e limite (passou de 2 horas: o servidor de verdade recusa o resto).
      await openApp("Gravador");
      await fetch(`${server}/_fake/rec-refuse`, { method: "POST", body: JSON.stringify({ why: "Voz desligada neste servidor: a gravação não foi" }) });
      await tapOn("Gravar");
      await until("a recusa aparecer", 10000, async () => (await targets()).find((t) => t.label === "Ok"));
      await sleep(400);
      await shot("captura-03-gravador-erro");
      await tapOn("Ok");  // volta ao menu
      await tapOn("Gravador");
      await tapOn("Gravar");
      await sleep(1500);
      await fetch(`${server}/_fake/rec-refuse`, { method: "POST", body: JSON.stringify({ why: "A gravação passou de 2 horas: o resto ficou de fora" }) });
      await until("o limite aparecer", 10000, async () => (await targets()).find((t) => t.label === "Ok"));
      await sleep(400);
      await shot("captura-03-gravador-limite");
      await tapOn("Ok");
      await closeMenu();
      detail += `; pedidos ${kinds}; erro e limite na tela`;
    }
    return detail;
  });

  await step("expressions", async () => {
    // As expressões e figurinhas do agente: o que o servidor manda de um agente que fala sem ser pedido. Só no
    // servidor falso, que dispara cada uma; o de verdade manda o `sticker` quando um agente manda uma figurinha.
    if (!fake) return "pulado: só no servidor falso";
    const say = (body: Record<string, unknown>) =>
      fetch(`${server}/_fake/say`, { method: "POST", body: JSON.stringify(body) });
    const lodi = await choose(agentName);
    const closed = async (what: string) => {
      const since = Date.now();
      await swipe(120, 60, 120, 210, 300);
      await until(`fechar ${what}`, 5000, async () =>
        (await notes()).find((n) => n.at >= since && n.text.includes("resposta fechada pelo toque")),
      );
    };
    // Cada figurinha abre com o rosto e o nome de quem mandou, e se mexe.
    for (const mood of ["celebrate", "love", "deal", "thinking", "wow", "dizzy", "wave"]) {
      const since = Date.now();
      await say({ agentId: lodi.id, sticker: mood });
      await until(`a figurinha ${mood}`, 5000, async () =>
        (await notes()).find((n) => n.at >= since && n.text.includes(`figurinha de ${lodi.name}: ${mood}`)),
      );
      await sleep(600);
      await shot(`9-figurinha-${mood}`);
      if (mood === "celebrate") {
        const first = Buffer.from((await api("/api/screen.png")) as ArrayBuffer);
        await sleep(350);
        const next = Buffer.from((await api("/api/screen.png")) as ArrayBuffer);
        if (first.equals(next)) throw new Error("a figurinha ficou parada (devia se mexer)");
      }
      await closed(`a figurinha ${mood}`);
    }
    // Quem não conseguiu responder fica tonto (olhos em espiral) ao lado do motivo.
    let since = Date.now();
    await say({ agentId: lodi.id, failed: true, text: "O computador onde eu rodo está desligado." });
    await until("o aviso", 5000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("não respondeu")));
    await sleep(600);
    await shot("10-tonto");
    await closed("o aviso");
    // Terminou o trabalho e a pessoa ainda não leu: olhos de estrela na tela principal.
    const other = (await agents()).find((a) => a.id !== lodi.id);
    if (!other) throw new Error("preciso de um segundo agente para o trabalho terminar sem ninguém olhando");
    await choose(other.name);
    await fetch(`${server}/_fake/done`, { method: "POST", body: JSON.stringify({ agentId: lodi.id }) });
    await sleep(600);
    await choose(lodi.name);
    await sleep(800);
    await shot("11-estrela");
    return "7 figurinhas (cada uma com o nome de quem mandou e movimento), espiral no aviso de falha e estrela no trabalho terminado";
  });

  await step("no-ai", async () => {
    // Um agente que não atende esta pessoa (sem IA, ou plano só do dono): o motivo aparece embaixo dele, e falar
    // com ele volta com o aviso na tela em vez de ficar pensando.
    const list = await agents();
    const kept = keptName ? list.find((a) => a.name.startsWith(keptName)) : list.find((a) => a.noAi);
    if (!kept) return "nenhum agente sem IA neste workspace (nada a conferir)";
    if (!kept.noAi) throw new Error(`${kept.name} atende: o servidor não mandou o motivo`);
    await choose(kept.name);
    await sleep(800);
    await shot("5-sem-ia");
    const since = Date.now();
    await talk(pergunta);
    const failed = await until("o aviso do servidor", 30000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.type === "failed"),
    );
    await sleep(600);
    await shot("6-aviso");
    await heardSound("error", since);
    return `${kept.name}: "${kept.noAi}" na tela; ao falar, "${failed.frame.title}: ${String(failed.frame.text).slice(0, 80)}"`;
  });

  // Os sons do app: o pedido do agente toca "attention" e a voz vem DEPOIS dele, inteira; um pedido de aprovação que
  // chega com a fala tocando não a corta (fica só na tela); responder "sim" toca "approved".
  await step("sounds", async () => {
    if (!fake) return "só no servidor falso (ele manda o pedido sem ninguém falar)";
    await swipe(120, 60, 120, 210, 300);  // fecha o que estiver aberto
    await sleep(500);
    const since = Date.now();
    const post = (body: object) => fetch(`${server}/_fake/ask`, { method: "POST", body: JSON.stringify(body) });
    await post({});
    await post({ decision: true });  // com a voz já a caminho
    await heardSound("attention", since);
    const spoke = await until("a fala tocar", 20000, async () =>
      (await notes()).find((n) => n.at >= since && n.kind === "speech"),
    );
    const ms = Number(spoke.text.split(" ")[0]);
    // O som (0,79 s) e a fala (0,6 s) no mesmo trecho do alto-falante: a fala veio inteira depois do som.
    if (ms < 1250) throw new Error(`a fala saiu cortada: ${ms} ms (som + fala deviam passar de 1250 ms)`);
    const attention = (await sounds(since)).filter((c) => c.name === "attention").length;
    if (attention !== 1) throw new Error(`o pedido de aprovação tocou por cima da fala: ${attention} sons "attention"`);
    await shot("sons-pergunta");
    await swipe(120, 60, 120, 210, 300);  // fecha a pergunta: aparece o pedido de aprovação
    await sleep(600);
    await shot("sons-aprovacao");
    const answered = Date.now();
    await tapOn("Enviar");  // "sim"
    await heardSound("approved", answered);
    return `attention antes da fala (${ms} ms no total), o pedido silencioso durante a fala, approved ao responder`;
  });

  await step("wifi", async () => {
    await swipe(120, 60, 120, 210, 300);  // fecha o que estiver aberto: a tela inicial mostra o motivo
    const since = Date.now();
    await api("/api/wifi", { up: false });
    await sleep(2500);
    await shot("7-sem-wifi");
    await api("/api/wifi", { up: true });
    const back = await until("voltar a conversar", 40000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.type === "ready"),
    );
    return `caiu e voltou em ${((back.at - since) / 1000).toFixed(1)} s`;
  });

  // O autoteste da placa (Ajustes › Testar a placa), o mesmo que a pessoa roda no aparelho: aqui o teste faz o que a
  // tela pede e confere que cada parte do perfil respondeu.
  await step("selftest", async () => {
    const since = Date.now();
    const asked = (title: string) =>
      until(`a tela pedir "${title}"`, 15000, async () =>
        (await notes()).find((n) => n.at >= since && n.text.includes(`autoteste: ${title}`)),
      );
    const tap = () => swipe(120, 140, 120, 140, 60);
    // O relógio segurado abre os Ajustes.
    await touch(true, 40, 20);
    await sleep(2200);
    await touch(false, 40, 20);
    await until("abrir os Ajustes", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("Ajustes")) ?? true,
    );
    // Desce até o fim (o último, "Desligar agora", trava a lista) e sobe um: não depende de contar os itens.
    for (let i = 0; i < 18; i++) await swipe(120, 70, 120, 200, 200);
    await swipe(120, 200, 120, 70, 200);
    await shot("9-ajustes-testar");
    await tap();
    await asked("Vermelho, verde, azul, branco?");
    await tap();
    await asked("Aperte BOOT");
    await pressBoot(120);
    if (profile.plus) {
      await asked("Aperte +");
      await api("/api/button", { button: 1, pressed: true });
      await sleep(120);
      await api("/api/button", { button: 1, pressed: false });
    }
    if (profile.pwr) {
      await asked("Aperte PWR");
      await api("/api/button", { button: 2, pressed: true });
      await sleep(120);
      await api("/api/button", { button: 2, pressed: false });
    }
    await asked("Toque na tela");
    await tap();
    await asked("Deslize para a esquerda");
    await swipe(200, 120, 40, 120);
    await asked("Fale por 2 segundos");
    // O microfone virtual enfileira o que a placa não leu. Não deixe o resto do WAV para a próxima ligação.
    await api("/api/mic", { wav: pergunta, fromMs: 1400, toMs: 2600 });
    await heardSound("attention", since);
    await asked("Ouviu o som?");
    await tap();
    const report = await until("o relatório", 15000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("AUTOTESTE ")),
    );
    await shot("9-relatorio-autoteste");
    await tap();
    const line = report.text.slice(report.text.indexOf("AUTOTESTE "));
    if (line.includes("FALHOU")) throw new Error(line);
    return line.replace(/^AUTOTESTE /, "");
  });

  await step("decisions", async () => {
    // Os pedidos do contrato decisions2, um caso por layout: a tela de cada um (capturas decisoes-*.png) e a resposta
    // que o Charm manda ao servidor. O servidor falso manda os frames; o de verdade só os que a conta gera.
    if (!fake) return "só no servidor falso (ele manda qualquer frame do contrato)";
    const get = async () => (await (await fetch(`${server}/_fake/state`)).json()) as { features: string[]; decides: Record<string, any>[] };
    if (!(await get()).features.includes("decisions2"))
      throw new Error(`o hello não anuncia "decisions2" (anunciou: ${(await get()).features.join(",")})`);
    const sky = { color: "sky", gradient: ["#3FB8C9", "#127A8C"], eyes: "round", accessory: "headset" };
    const violet = { color: "violet", gradient: ["#7C6CF0", "#4433B0"], eyes: "happy", accessory: "crown" };
    await swipe(120, 60, 120, 210, 300);  // fecha o que estiver aberto
    await sleep(400);

    const offer = async (frame: Record<string, unknown>) => {
      const r = (await (await fetch(`${server}/_fake/decision`, { method: "POST", body: JSON.stringify(frame) })).json()) as { id: string };
      await sleep(900);  // a tela abre sozinha
      return r.id;
    };
    const answerOf = async (id: string, ms = 5000) =>
      until(`a resposta ao pedido ${id}`, ms, async () => (await get()).decides.find((d) => d.id === id));
    const noAnswer = async (id: string) => {
      await sleep(700);
      if ((await get()).decides.some((d) => d.id === id)) throw new Error(`o Charm respondeu ao pedido ${id} antes da hora`);
    };
    const press = async (button: number) => {
      await api("/api/button", { button, pressed: true });
      await sleep(120);
      await api("/api/button", { button, pressed: false });
      await sleep(400);
    };
    // BOOT confirma onde há botões; a tela, onde só há toque: `label`, o botão a tocar.
    const confirm = (label: string) => (profile.plus ? press(0) : tapOn(label));
    const expectAnswer = (got: Record<string, any>, want: Record<string, unknown>) => {
      for (const [k, v] of Object.entries(want))
        if (JSON.stringify(got[k]) !== JSON.stringify(v)) throw new Error(`resposta ${JSON.stringify(got)}, esperava ${k}=${JSON.stringify(v)}`);
    };
    // Passa o texto página por página até o aceitar valer, com uma captura de cada. Devolve quantas páginas leu. Onde há
    // botões, BOOT avança e na última aceita; na placa só de toque, o aceitar tocado antes da hora não responde.
    const readThrough = async (id: string, name: string, accept: string) => {
      let pages = 1;
      if (profile.plus) {
        for (let i = 0; i < 30 && !(await get()).decides.some((d) => d.id === id); i++) {
          if (i > 0) await shot(`${name}-${i + 1}`);
          await press(0);
          pages = i + 1;
        }
      } else {
        await tapOn(accept);  // aceitar sem ter lido: a tela diz para ler até o fim
        await noAnswer(id);
        await shot(`${name}-bloqueado`);
        for (let i = 0; i < 30 && !(await get()).decides.some((d) => d.id === id); i++) {
          await tapOn("texto");
          await shot(`${name}-${i + 2}`);
          pages = i + 2;
          await tapOn(accept);
          await sleep(300);
        }
      }
      return pages;
    };
    const done: string[] = [];
    const finish = async (name: string, id: string, want: Record<string, unknown>) => {
      expectAnswer(await answerOf(id), want);
      done.push(name);
      await sleep(500);
    };

    // 1. Aprovação simples (frame de sempre, com os campos novos ausentes) respondida pelo toque, nas duas placas.
    let id = await offer({ kind: "approval", title: "Enviar o relatório semanal?", detail: "Vai para a equipe de vendas hoje, às 9h, com os números fechados de ontem.", yes: "Enviar", no: "Agora não" });
    await shot("decisoes-1-simples");
    await tapOn("Enviar");
    await finish("simples", id, { answer: "yes" });

    // 2. Comando curto: o comando literal na tela, onde roda, e uma página só (o aceitar já vale).
    id = await offer({ kind: "approval", title: "Rodar este comando?", detail: "Para conferir a correção das vendas.", yes: "Rodar", no: "Recusar", where: "no computador Mesa · ~/projeto", body: "bun test --filter vendas" });
    await shot("decisoes-2-comando-curto");
    await confirm("Rodar");
    await finish("comando curto", id, { answer: "yes" });

    // 3. Comando longo: várias páginas; aceitar só depois da última.
    const script = [
      "set -euo pipefail",
      "cd ~/projeto/loja",
      "git fetch origin main",
      "git checkout -B release origin/main",
      "bun install --frozen-lockfile",
      "bun run lint && bun run typecheck",
      "bun test --coverage --timeout 20000",
      "bun run build --minify --sourcemap",
      "tar czf /tmp/loja-$(date +%F).tgz dist",
      "scp /tmp/loja-*.tgz deploy@staging.exemplo.com:/srv/loja/",
      "ssh deploy@staging.exemplo.com 'cd /srv/loja && tar xzf loja-*.tgz && systemctl --user restart loja'",
      "curl -fsS https://staging.exemplo.com/saude | grep -q ok",
      "echo 'Publicado em staging, conferir o painel antes de promover'",
      "rm -f /tmp/loja-*.tgz",
    ].join("\n");
    id = await offer({ kind: "approval", title: "Rodar este script?", detail: "Publica a versão em staging.", yes: "Rodar", no: "Recusar", where: "no computador Mesa · ~/projeto/loja", body: script });
    await shot("decisoes-3-longo-1");
    const pages = await readThrough(id, "decisoes-3-longo", "Rodar");
    if (pages < 3) throw new Error(`o comando longo devia ter pelo menos 3 páginas (contei ${pages})`);
    await finish("comando longo", id, { answer: "yes" });

    // 4. Risco alto: o selo, e a pessoa recusa.
    id = await offer({ kind: "approval", title: "Rodar este comando?", detail: "Limpa o cache e reinicia o serviço.", yes: "Rodar", no: "Recusar", risk: "high", where: "no computador Mesa · /var/cache", body: "sudo rm -rf /var/cache/app && systemctl restart app" });
    await shot("decisoes-4-risco-alto");
    await tapOn("Recusar");
    await finish("risco alto", id, { answer: "no" });

    // 5. E-mail: o destinatário em `where`, assunto e corpo no texto.
    id = await offer({ kind: "approval", title: "Enviar este e-mail?", detail: "Resposta ao pedido de proposta.", yes: "Enviar", no: "Agora não", where: "e-mail para ana.souza@exemplo.com.br", body: "Assunto: Proposta comercial\n\nOi Ana, segue a proposta que combinamos. O prazo de entrega é de 15 dias e o valor fecha em R$ 12.400. Qualquer dúvida, é só falar." });
    await shot("decisoes-5-email");
    if ((await readThrough(id, "decisoes-5-email", "Enviar")) < 2) throw new Error("o e-mail devia ter mais de uma página");
    await finish("e-mail", id, { answer: "yes" });

    // 6. Proposta de agente: miniatura e as linhas do cartão.
    id = await offer({ kind: "agent", agentId: FAKE_AGENTS_ID, title: "Criar o agente Vital?", detail: "O Lodi quer um agente para o atendimento.", yes: "Criar", no: "Agora não", look: violet, lines: ["@vital · Atendimento ao cliente", "Pensa com OpenCode Go", "No canal #atendimento, #vendas", "+2 apps · e-mail · 1 rotina"] });
    await shot("decisoes-6-agente");
    await tapOn("Criar");
    await finish("agente", id, { answer: "yes" });

    // 7. Equipe: a contagem e quem entra.
    id = await offer({ kind: "team", title: "Criar a equipe Vendas?", detail: "Três agentes trabalhando juntos.", yes: "Criar", no: "Agora não", lines: ["3 agentes", "Vital · atendimento", "Rui · propostas", "+1 outro"] });
    await shot("decisoes-7-equipe");
    await confirm("Criar");
    await finish("equipe", id, { answer: "yes" });

    // 8. Mudança de aparência: antes → depois.
    id = await offer({ kind: "settings", title: "Mudar a aparência do Lodi?", detail: "Pedido por você na conversa de hoje.", yes: "Mudar", no: "Manter", lookFrom: sky, look: violet, lines: ["Cor: azul → roxo", "Olhos: redondos → felizes"] });
    await shot("decisoes-8-aparencia");
    await tapOn("Mudar");
    await finish("aparência", id, { answer: "yes" });

    // 8b. Cada acessório (chapéu, coroa, antena, fone…) cabe no cartão sem tocar no título nem sair dele: uma captura
    // de proposta e uma de antes → depois para cada um.
    for (const accessory of ["hat", "cap", "headphones", "bow", "crown", "antenna", "headset", "beanie", "party", "flower", "scarf"]) {
      const look = { ...violet, accessory };
      id = await offer({ kind: "agent", agentId: FAKE_AGENTS_ID, title: "Criar o agente Vital?", detail: "Teste.", yes: "Criar", no: "Agora não", look, lines: ["@vital · Atendimento", "Pensa com OpenCode Go", "No canal #vendas"] });
      await shot(`decisoes-6-agente-${accessory}`);
      await tapOn("Agora não");
      await finish(`agente ${accessory}`, id, { answer: "no" });
      id = await offer({ kind: "settings", title: "Mudar a aparência do Lodi?", detail: "Teste.", yes: "Mudar", no: "Manter", lookFrom: { ...sky, accessory: accessory === "headset" ? "crown" : "headset" }, look });
      await shot(`decisoes-8-aparencia-${accessory}`);
      await tapOn("Manter");
      await finish(`aparência ${accessory}`, id, { answer: "no" });
    }

    // 9. Escolha com 3 opções: PLUS troca e BOOT escolhe; na placa só de toque, toca-se na opção.
    id = await offer({ kind: "question", title: "Qual horário prefere para a reunião?", detail: "A equipe está livre nestes três.", options: ["Amanhã às 9h", "Amanhã às 14h", "Sexta às 10h"] });
    await shot("decisoes-9-opcoes-1");
    if (profile.plus) {
      await press(1);
      await shot("decisoes-9-opcoes-2");
      await press(0);
    } else {
      await tapOn("Amanhã às 14h");
    }
    await finish("opções", id, { choice: 1 });

    // 10. open_app: só avisa; "Entendi" manda "seen".
    id = await offer({ kind: "notice", title: "Guardar a chave da API", detail: "O Lodi pediu uma chave nova.", yes: "Entendi", no: "Recusar", mode: "open_app", why_app: "Precisa digitar a chave no app. Por segurança ela não passa pelo Charm." });
    await shot("decisoes-10-abrir-app");
    await confirm("Entendi");
    await finish("abrir no app", id, { answer: "seen" });

    // 11. refuse_only: só Recusar.
    id = await offer({ kind: "notice", title: "Apagar o agente Rui?", detail: "Some com as conversas dele.", yes: "Apagar", no: "Recusar", mode: "refuse_only", risk: "high", why_app: "Para apagar, abra o app e confirme lá." });
    await shot("decisoes-11-so-recusar");
    await confirm("Recusar");
    await finish("só recusar", id, { answer: "no" });

    // 12. Vencido: some da fila, com o aviso, sem resposta.
    const since = Date.now();
    id = await offer({ kind: "approval", title: "Enviar a proposta agora?", detail: "Vale só até o fim do expediente.", yes: "Enviar", no: "Agora não", expiresAt: new Date(Date.now() + 3000).toISOString() });
    await shot("decisoes-12-antes-de-vencer");
    await until("o pedido vencer", 8000, async () => (await notes()).find((n) => n.at >= since && n.text.includes("pedido venceu")));
    await sleep(500);
    await shot("decisoes-12-venceu");
    await noAnswer(id);
    // Sem pedido na fila: tocar no agente não abre nada, e um frame já vencido nem entra.
    id = await offer({ kind: "approval", title: "Já passou", yes: "Sim", no: "Não", expiresAt: new Date(Date.now() - 60000).toISOString() });
    await noAnswer(id);
    done.push("vencido");

    // 13. Servidor antigo: o frame só com título, motivo e os dois botões.
    id = await offer({ type: "decision", agentId: FAKE_AGENTS_ID, id: "antigo-1", title: "Apagar os rascunhos antigos?", detail: "São 12 rascunhos de mais de 30 dias.", yes: "Apagar", no: "Manter" });
    await shot("decisoes-13-frame-antigo");
    await tapOn("Manter");
    await finish("frame antigo", id, { answer: "no" });
    return `${done.length} casos ok (${done.join(", ")}); o longo tinha ${pages} páginas`;
  });

  await step("note", async () => {
    // Uma anotação que o servidor recusa: o Charm mostra o motivo inteiro na tela de falha do agente ("Não anotei"), e o
    // tempo continua no cronômetro.
    if (!fake) return "só no servidor falso (ele recusa a anotação sob comando)";
    const why = "Você não pode falar com este agente agora. Veja no app quem fala com ele.";
    await fetch(`${server}/_fake/note-refuse`, { method: "POST", body: JSON.stringify({ message: why }) });
    await openApp("Cronômetro");
    await tapOn("Zerar", true);  // se ficou pausado de outro passo
    await sleep(300);
    await tapOn("Iniciar");  // Iniciar
    await sleep(1200);
    await tapOn("Pausar");  // Pausar
    await sleep(400);
    const since = Date.now();
    await tapOn("Anotar na conversa");  // Anotar na conversa
    await until("a anotação sair", 5000, async () =>
      (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "note"),
    );
    await sleep(400);
    await shot("12-anotacao-enviando");
    // O que o servidor responde aparece na tela principal (onde chegam a resposta e os avisos dele).
    await back();
    await closeMenu();
    await until("a recusa aparecer na tela", 5000, async () =>
      (await notes()).find((n) => n.at >= since && n.text.includes("resposta aberta")),
    );
    if (!(await frames()).some((f) => f.at >= since && f.frame.type === "failed" && f.frame.text === why))
      throw new Error("a recusa não veio como falha do agente");
    await sleep(400);
    await shot("12-anotacao-recusada");
    await swipe(120, 60, 120, 210, 300);  // fecha
    return "a recusa apareceu inteira na tela de falha do agente";
  });

  await step("quick", async () => {
    // Respostas rápidas: três perguntas de escolha, uma por tela, a volta de uma pergunta, a conferência com Refazer e
    // as respostas indo juntas no fim (`choices`). Os toques são no plano de ui.c (qk_plan), em unidades.
    if (!fake) return "só no servidor falso (ele manda qualquer frame do contrato)";
    const get = async () =>
      (await (await fetch(`${server}/_fake/state`)).json()) as { features: string[]; decides: Record<string, any>[] };
    if (!(await get()).features.includes("steps"))
      throw new Error(`o hello não anuncia "steps" (anunciou: ${(await get()).features.join(",")})`);
    const press = async (button: number) => {
      await api("/api/button", { button, pressed: true });
      await sleep(120);
      await api("/api/button", { button, pressed: false });
      await sleep(400);
    };
    const answered = async (id: string) => (await get()).decides.find((d) => d.id === id);
    // Nada por cima: uma resposta aberta (de outro passo) fecha, e o pedido abre sozinho na tela.
    for (let i = 0; i < 3; i++) {
      await swipe(120, 60, 120, 210, 300);
      await sleep(300);
    }
    const r = (await (
      await fetch(`${server}/_fake/decision`, {
        method: "POST",
        body: JSON.stringify({
          kind: "question",
          title: "Visual novo",
          detail: "",
          yes: "Enviar",
          no: "Agora não",
          steps: [
            { title: "Qual olhar?", options: ["Redondos", "Pontinhos", "Arregalados", "Felizes"] },
            { title: "E a cor?", options: ["Azul", "Verde", "Rosa"] },
            { title: "Com chapéu?", options: ["Sim", "Não"] },
          ],
        }),
      })
    ).json()) as { id: string };
    await until("a tela das respostas rápidas abrir", 5000, async () =>
      (await notes()).find((n) => n.text.includes("respostas rápidas: Visual novo")),
    );
    await sleep(400);
    await shot("13-rapidas-1");
    // 1ª: "Pontinhos" (a 2ª de 4). Com PLUS, troca e BOOT escolhe; senão, o toque.
    if (profile.plus) {
      await press(1);
      await shot("13-rapidas-1-troca");
      await press(0);
    } else {
      await tapOn("Pontinhos");
    }
    await shot("13-rapidas-2");
    // Volta uma pergunta (deslizar para baixo): a escolha de antes vem realçada; escolhe de novo.
    await swipe(120, 60, 120, 210, 300);
    await shot("13-rapidas-2-volta");
    await tapOn("Pontinhos");
    await tapOn("Rosa");  // 2ª: "Rosa" (a 3ª de 3)
    await shot("13-rapidas-3");
    await tapOn("Sim");  // 3ª: "Sim"
    await shot("13-rapidas-4-conferencia");
    if (await answered(r.id)) throw new Error("o Charm respondeu antes de a pessoa tocar em Enviar");
    // Refazer volta à primeira, com o que foi escolhido realçado; as mesmas escolhas de novo.
    await tapOn("Refazer");
    await shot("13-rapidas-5-refazer");
    await tapOn("Pontinhos");
    await tapOn("Rosa");
    await tapOn("Sim");
    if (profile.plus) await press(0);
    else await tapOn("Enviar");
    const got = await until("as respostas", 5000, async () => answered(r.id));
    if (JSON.stringify(got.choices) !== "[1,2,0]") throw new Error(`respostas ${JSON.stringify(got)}, esperava [1,2,0]`);
    await sleep(400);
    await shot("13-rapidas-6-enviado");
    return `respondeu ${JSON.stringify(got.choices)} de uma vez`;
  });

  await step("ask", async () => {
    // Como uma TV: o Charm sai da conta e mostra um código. "Pedir para conectar" sem ninguém com "Conectar um Charm"
    // aberto nesta internet: a tela diz para digitar o código. Com a janela aberta (a mesma conta, nesta máquina): o
    // pedido vai para ela, que aceita dando um nome ao Charm.
    await login();
    const sent = (await api("/api/connect", { server })) as { ok: boolean };
    if (!sent.ok) throw new Error("o Charm recusou o servidor");
    const got = await until("o código novo", 30000, async () => {
      const r = (await api("/api/connect-result", {})) as { ready: boolean; state: string; code: string };
      return r.ready ? r : null;
    });
    if (got.state !== "code") throw new Error(`o Charm respondeu ${got.state} ao cabo`);
    const code = got.code.replace("·", "");
    await sleep(500);
    await shot("conectar-codigo");
    // Os pedidos feitos desde `since` (o simulador guarda só as últimas trocas: conta pelo horário).
    const asks = async (since: number) =>
      ((await api("/api/http")) as { at: number; path: string; status: number; body: string }[]).filter(
        (e) => e.path === "/api/gadgets/pair/ask" && e.at >= since,
      );
    // Pedir: BOOT onde há botões, o botão da tela onde há só o toque.
    const ask = async () => (profile.plus ? pressBoot(150) : tapOn("Pedir para conectar"));
    let nobody = "";
    if (fake) {
      const since = Date.now();
      await ask();
      const first = await until("o primeiro pedido", 20000, async () => (await asks(since))[0]);
      if (JSON.parse(first.body).asked !== null) throw new Error(`sem ninguém esperando, veio ${first.body}`);
      await sleep(400);
      await shot("conectar-ninguem");
      nobody = "sem ninguém esperando: digite o código; ";
    }
    // Ver o QR e voltar ao código.
    if (profile.plus) {
      await api("/api/button", { button: 1, pressed: true });
      await sleep(120);
      await api("/api/button", { button: 1, pressed: false });
    } else await tapOn("Ver QR Code");
    await sleep(500);
    await shot("conectar-qr");
    if (profile.plus) {
      await api("/api/button", { button: 1, pressed: true });
      await sleep(120);
      await api("/api/button", { button: 1, pressed: false });
    } else await swipe(120, 120, 120, 120, 60);
    await sleep(400);
    // A janela "Conectar um Charm" aberta, e o pedido.
    if (fake) await fetch(`${server}/_fake/wait`, { method: "POST" });
    else await app("POST", `/organizations/${orgId}/gadgets/invites`);
    const since = Date.now();
    await ask();
    const answer = await until("o pedido chegar a alguém", 20000, async () => (await asks(since))[0]);
    const asked = JSON.parse(answer.body).asked as string | null;
    if (!asked) throw new Error(`com a janela aberta, o pedido não foi a ninguém (${answer.status} ${answer.body})`);
    await sleep(400);
    await shot("conectar-pedido");
    const readyBefore = (await frames()).filter((f) => f.frame.type === "ready").length;
    const name = "Charm do teste";
    if (fake) await fetch(`${server}/_fake/approve`, { method: "POST", body: JSON.stringify({ userCode: code }) });
    else {
      const paired = (await app("POST", `/organizations/${orgId}/gadgets/pair/${encodeURIComponent(code)}/confirm`, {
        name,
      })) as { id: string; name: string };
      if (paired.name !== name) throw new Error(`o nome dado não ficou: ${paired.name}`);
      gadgetId = paired.id;
      pairedIds.add(gadgetId);
    }
    await until("o Charm voltar ao workspace", 30000, async () =>
      (await frames()).filter((f) => f.frame.type === "ready").length > readyBefore,
    );
    return `${nobody}pedido ${got.code} enviado a ${asked}, aceito${fake ? "" : ` como "${name}"`}`;
  });

  // ---- Lembretes, fuso e transições (0.24.0) ----
  const fakeState = async () =>
    (await (await fetch(`${server}/_fake/state`)).json()) as {
      answers: Record<string, any>[];
      reminders: Record<string, any>[];
      features: string[];
      prefs: Record<string, any> | null;
      seen: string[];
      events: Record<string, any>[];
      decides: Record<string, any>[];
    };
  const fakeReminder = (frame: Record<string, unknown>) =>
    fetch(`${server}/_fake/reminder`, { method: "POST", body: JSON.stringify(frame) });
  const noteSince = (since: number, text: string, ms = 8000) =>
    until(`"${text}" no registro`, ms, async () => (await notes()).find((n) => n.at >= since && n.text.includes(text)));
  // O lembrete tocando já está no painel: o registro "lembrete tocando" sai antes do primeiro quadro, e até a transição
  // terminar o "Ok" que o teste acharia ainda é o alvo da tela anterior (uma pessoa não toca no que ainda não viu).
  const ringingOnPanel = async (since: number, ms = 8000) => {
    const ring = await noteSince(since, "lembrete tocando", ms);
    await noteSince(ring.at, "transição de baixo", 3000);
  };
  const answered = (id: string, answer: string, ms = 8000) =>
    until(`o Charm avisar ${answer} de ${id}`, ms, async () =>
      (await fakeState()).answers.find((a) => a.id === id && a.answer === answer),
    );
  const inSec = (s: number) => new Date(Date.now() + s * 1000).toISOString().replace(/\.\d+Z$/, "Z");
  const reconnect = async () => {
    const since = Date.now();
    await api("/api/wifi", { up: false });
    await sleep(1500);
    await api("/api/wifi", { up: true });
    await until("voltar a conversar", 40000, async () => (await frames()).find((f) => f.at >= since && f.frame.type === "ready"));
    await sleep(600);
  };

  await step("call", async () => {
    if (!fake) return "só no servidor falso";
    const enable = async (on: boolean) => {
      await fetch(`${server}/_fake/call`, { method: "POST", body: JSON.stringify({ on }) });
      await reconnect();
    };
    const frame = (type: string, since: number) =>
      until(type, 12000, async () => (await frames()).find(f => f.at >= since && f.frame.type === type));
    const capture = async (name: string) => {
      await shot(name);
      const mm = profile.widthUm / (1000 * profile.w);
      const areas = (await targets()).map(t => ({
        ...t, widthMm: +(t.w * mm).toFixed(2), heightMm: +(t.h * mm).toFixed(2),
      }));
      writeFileSync(join(out, `${name}.json`), JSON.stringify(areas, null, 2));
      // O alvo precisa caber inteiro, inclusive o último pixel. Não contar o relógio da tela principal.
      const buttons = name === "ligacao-0-inicio" ? areas.filter(t => t.label === "Ligar") : areas;
      for (const t of buttons) {
        if (Math.min(t.w, t.h) < Math.ceil(7 / mm))
          throw new Error(`${name}: ${t.label} mede ${t.widthMm} × ${t.heightMm} mm`);
        if (t.x < 0 || t.y < 0 || t.x + t.w > profile.w || t.y + t.h > profile.h)
          throw new Error(`${name}: ${t.label} sai da tela`);
        const other = buttons.find(b => b !== t && b.x < t.x + t.w && t.x < b.x + b.w &&
          b.y < t.y + t.h && t.y < b.y + b.h);
        if (other) throw new Error(`${name}: ${t.label} sobrepõe ${other.label}`);
      }
    };
    await enable(true);
    try {
      const agent = await choose(agentName);
      await capture("ligacao-0-inicio");
      const since = Date.now();
      await tapOn("Ligar");
      if ((await frame("call.start", since)).frame.agentId !== agent.id) throw new Error("agente errado");
      await capture("ligacao-1-chamando");
      await frame("call.ready", since);
      await sleep(900);
      if ((await frames()).some(f => f.at >= since && f.frame.type === "talk.start"))
        throw new Error("a ligação começou a enviar áudio antes da primeira fala");
      await capture("ligacao-2-ouvindo");
      const partial = Date.now();
      await api("/api/mic", { wav: pergunta, fromMs: 1400, toMs: 1580 });
      await frame("talk.start", partial);
      await tapOn("Mudo");
      await frame("talk.cancel", partial);
      await shot("ligacao-3-mudo");
      await tapOn("Abrir microfone");
      await tapOn("Mais");
      await capture("ligacao-4-mais");
      await tapOn("Voltar à ligação");
      const speak = async () => {
        const t = Date.now();
        // O "Oi" inicial é seguido por 916 ms de silêncio: use só a pergunta, um turno por vez.
        await api("/api/mic", { wav: pergunta, fromMs: 1200 });
        const start = (await frame("talk.start", t)).frame;
        if (!start.call || start.format !== "opus") throw new Error("fala fora da ligação ou sem Opus");
        await frame("talk.end", t);
        await frame("heard", t);
        const reply = await frame("reply", t);
        if (reply.frame.audio !== -1) throw new Error("a resposta não veio em fluxo");
        return reply;
      };
      const first = await speak();
      await sleep(1250);
      await shot("ligacao-5-falando");
      await frame("reply.end", first.at);
      await sleep(1200);
      const second = await speak();
      await noteSince(second.at, "fala: primeiro áudio");
      const speakerBytes = async () => ((await api("/api/state")) as { speaker: { bytes: number } }).speaker.bytes;
      if (profile.plus) await pressBoot(120);
      else await swipe(120, 50, 120, 50, 60);
      await frame("talk.interrupt", second.at);
      await frame("reply.end", second.at);
      await sleep(250);
      const stopped = await speakerBytes();
      await sleep(300);
      if (await speakerBytes() !== stopped) throw new Error("a resposta continuou tocando após interromper");
      await shot("ligacao-6-interrompida");
      await tapOn("Desligar");
      await frame("call.end", since);
      await shot("ligacao-7-fim");
      const { calls } = await (await fetch(`${server}/_fake/state`)).json() as { calls: { type: string; talkBytes?: number }[] };
      if (calls.filter(c => c.type === "turn" && Number(c.talkBytes) > 0).length !== 2)
        throw new Error(`esperava dois turnos com áudio: ${JSON.stringify(calls)}`);
      await sleep(2500);
      const again = Date.now();
      await pressBoot(120);
      await sleep(160);
      await pressBoot(120);
      await frame("call.ready", again);
      await sleep(900);
      const fakeCalls = async () =>
        ((await (await fetch(`${server}/_fake/state`)).json()) as { calls: { type: string }[] }).calls;
      const hangupNext = () => fetch(`${server}/_fake/hangup-next`, { method: "POST" });
      // O agente se despede (o end_call do servidor), mas a pessoa volta a falar na espera: a ligação continua.
      await hangupNext();
      const bye = await speak();
      await frame("reply.end", bye.at);
      const back = Date.now();
      await api("/api/mic", { wav: pergunta, fromMs: 1200 });
      await frame("talk.start", back);
      await until("o servidor desistir de desligar", 4000, async () =>
        (await fakeCalls()).some(c => c.type === "hangup-canceled"));
      await frame("reply.end", back);
      await sleep(400);
      // E se despede de novo, agora sem ninguém falar: o servidor desliga, a tela diz e volta ao início.
      await hangupNext();
      const last = await speak();
      await frame("reply", last.at);
      await sleep(500);
      await shot("ligacao-8-despedida");
      const ended = (await frame("call.end", last.at)).frame;
      if (ended.sent || ended.by !== "agent") throw new Error(`o fim devia vir do agente: ${JSON.stringify(ended)}`);
      await sleep(300);
      await shot("ligacao-9-agente-desligou");
      // Nenhum código na fala nem na tela: só as palavras do agente.
      const said = (await frames()).filter(f => f.at >= again && f.frame.type === "reply").map(f => String(f.frame.text));
      if (said.some(t => /\[|END_CALL/i.test(t))) throw new Error(`código na resposta: ${said.join(" | ")}`);
      await until("voltar à tela principal", 6000, async () => (await targets()).find(t => t.label === "Ligar"));
    } finally {
      await enable(false);
    }
    if ((await targets()).some(t => t.label === "Ligar")) throw new Error("Ligar em servidor antigo");
    return `dois turnos Opus por VAD, reabertura, mudo, interrupção por ${profile.plus ? "BOOT" : "toque"}, desligar pela pessoa, despedida do agente cancelada ao falar, desligar pelo agente sem código na tela e servidor antigo`;
  });

  await step("tz", async () => {
    // O fuso do workspace vem no `ready` (o nome e a regra POSIX); sem ele (um servidor antigo), o de Brasília.
    if (!fake) return "só no servidor falso (ele muda o fuso sob comando)";
    let since = Date.now();
    await fetch(`${server}/_fake/tz`, {
      method: "POST",
      body: JSON.stringify({ tz: { zone: "America/New_York", posix: "<-05>5<-04>,M3.2.0/2,M11.1.0/2" } }),
    });
    await reconnect();
    await noteSince(since, "fuso: America/New_York (<-05>5<-04>,M3.2.0/2,M11.1.0/2)");
    since = Date.now();
    await fetch(`${server}/_fake/tz`, { method: "POST", body: JSON.stringify({ tz: null }) });
    await reconnect();
    await noteSince(since, "o servidor não manda o fuso");
    await noteSince(since, "fuso: America/Sao_Paulo (<-03>3)");
    await fetch(`${server}/_fake/tz`, {
      method: "POST",
      body: JSON.stringify({ tz: { zone: "America/Sao_Paulo", posix: "<-03>3" } }),
    });
    await reconnect();
    return "New York pelo ready; servidor antigo volta a Brasília; e volta ao do workspace";
  });

  await step("reminders", async () => {
    if (!fake) return "só no servidor falso (ele marca lembretes sob comando)";
    if (!(await fakeState()).features.includes("reminder")) throw new Error('o hello não anuncia "reminder"');
    await swipe(120, 60, 120, 210, 300); // fecha o que estiver aberto
    const done: string[] = [];
    // 1. Toca na hora, com o agente e o texto; Adiar 10 min muda a hora e o servidor confirma.
    let since = Date.now();
    await fakeReminder({ op: "set", id: "r1", at: inSec(3), text: "Ligar pro médico" });
    await noteSince(since, "lembrete de Lodi para");
    await noteSince(since, "lembrete tocando", 8000);
    await sleep(500);
    await shot("20-lembrete-tocando");
    await tapOn("Adiar 10 min");
    await shot("20-lembrete-adiado");
    const snooze = await answered("r1", "snooze");
    const minutes = Math.round((Date.parse(snooze.at) - Date.now()) / 60000);
    if (minutes < 9 || minutes > 10) throw new Error(`adiou para ${minutes} min`);
    await noteSince(since, "o servidor confirmou");
    done.push("adiar 10 min");
    // 2. Ok: o servidor fecha e o Charm o tira.
    since = Date.now();
    await fakeReminder({ op: "set", id: "r2", at: inSec(2), text: "Tomar o remédio" });
    await ringingOnPanel(since);
    await tapOn("Ok");
    await answered("r2", "ok");
    await noteSince(since, "cancelado pelo servidor");
    done.push("ok");
    // 3. Sem Wi-Fi depois de marcado: toca assim mesmo, e o aviso vai quando a conexão volta.
    since = Date.now();
    await fakeReminder({ op: "set", id: "r3", at: inSec(4), text: "Buscar as crianças" });
    await noteSince(since, "lembrete de Lodi para");
    await api("/api/wifi", { up: false });
    await ringingOnPanel(since, 10000);
    await tapOn("Ok");
    await shot("20-lembrete-sem-conexao");
    await sleep(1500);
    await api("/api/wifi", { up: true });
    await answered("r3", "ok", 40000);
    done.push("sem Wi-Fi tocou e avisou ao voltar");
    // 4. Chegou depois da hora (o Charm estava sem conexão): perdido, com o motivo, e o servidor fica sabendo.
    since = Date.now();
    await fakeReminder({ op: "set", id: "r4", at: inSec(-600), text: "Reunião com a escola" });
    await noteSince(since, "chegou depois da hora");
    await answered("r4", "missed");
    if ((await fakeState()).answers.find((a) => a.id === "r4")?.why !== "late") throw new Error("o motivo não foi late");
    await sleep(800);
    await shot("20-lembrete-perdido-principal");
    await tap(120, 150); // a legenda: "Lembrete perdido · toque para ver"
    await noteSince(since, "lembrete aberto");
    await sleep(500);
    await shot("20-lembrete-perdido");
    await tapOn("Ok");
    await answered("r4", "ok");
    done.push("atrasado vira perdido");
    // 5. Desligado na hora: o Charm não toca; ao ligar de novo, passada a tolerância de 2 min (REMINDER_GRACE_S), perdido
    // com o motivo, e o servidor fica sabendo.
    since = Date.now();
    await fakeReminder({ op: "set", id: "r5", at: inSec(3), text: "Regar as plantas" });
    await noteSince(since, "lembrete de Lodi para");
    host?.kill();
    await fetch(`${sim}/api/quit`, { method: "POST" }).catch(() => {});
    await until("o simulador desligar", 10000, async () => !(await fetch(`${sim}/api/state`).then(() => true, () => false)));
    await sleep(126_000);
    since = Date.now();
    startHost();
    await until("o simulador ligar", 15000, async () => fetch(`${sim}/api/state`).then((r) => r.ok).catch(() => false));
    await noteSince(since, "passaram com o Charm desligado", 15000);
    const off = await answered("r5", "missed", 40000);
    if (off.why !== "off") throw new Error(`o motivo foi ${off.why}`);
    await sleep(800);
    await shot("20-lembrete-desligado");
    await tap(120, 150);
    await noteSince(since, "lembrete aberto");
    await tapOn("Ok");
    await answered("r5", "ok");
    done.push("desligado vira perdido ao ligar");
    // 6. Cancelado pelo agente: sai do Charm.
    since = Date.now();
    await fakeReminder({ op: "set", id: "r6", at: inSec(3600), text: "Pagar a conta de luz" });
    await noteSince(since, "lembrete de Lodi para");
    await fakeReminder({ op: "cancel", id: "r6" });
    await noteSince(since, "r6: cancelado pelo servidor");
    done.push("cancelar");
    // 7. O limite: o Charm guarda 8 (o adiado r1 e 7 novos); o que não cabe fica no servidor, e a tela diz.
    since = Date.now();
    for (let i = 0; i < 9; i++)
      await fakeReminder({ op: "set", id: `l${i}`, at: inSec(7200 + i * 60), text: `Lembrete número ${i + 1} da lista` });
    await noteSince(since, "sem lugar para");
    await sleep(500);
    await openApp("Lembretes");
    await sleep(400);
    await shot("20-lembretes-lista");
    await back();
    await closeMenu();
    // Some tudo (o servidor não tem mais nada aberto): a lista vazia diz como pedir um.
    await fakeReminder({ op: "sync", ids: [] });
    await sleep(800);
    await openApp("Lembretes");
    await shot("20-lembretes-vazio");
    await back();
    await closeMenu();
    done.push("8 guardados, o 9º fica no servidor");
    // 8. Tocou 1 minuto sem ninguém: perdido, e o servidor fica sabendo.
    since = Date.now();
    await fakeReminder({ op: "set", id: "r7", at: inSec(2), text: "Sair para a consulta" });
    await noteSince(since, "lembrete tocando", 8000);
    await noteSince(since, "ninguém parou em 1 min", 70000);
    const lost = await answered("r7", "missed");
    if (lost.why !== "unanswered") throw new Error(`o motivo foi ${lost.why}`);
    await sleep(3500);
    await tap(120, 150);
    await tapOn("Ok");
    await answered("r7", "ok");
    await sleep(2000); // a confirmação fica 1,5 s na tela
    done.push("ninguém parou vira perdido");
    return done.join("; ");
  });

  // ---- As telas dos agentes e o Mural (ADR 0309 do agentes.chat) ----
  const fakeView = async (frame: Record<string, unknown>) =>
    (await (await fetch(`${server}/_fake/view`, { method: "POST", body: JSON.stringify({ frame }) })).json()) as {
      id: string;
      shown: number;
    };
  const viewDones = async () =>
    ((await (await fetch(`${server}/_fake/state`)).json()) as { viewDones: Record<string, any>[] }).viewDones;
  const items = (texts: string[], done: number[] = []) =>
    texts.map((text, i) => ({ id: `i${i + 1}`, text, done: done.includes(i) }));
  // Uma tela que chega abre sozinha; o print espera a transição terminar.
  const viewOpens = async (frame: Record<string, unknown>, shotName?: string) => {
    const since = Date.now();
    const { id } = await fakeView(frame);
    await noteSince(since, `«${frame.title}» aberta`);
    await sleep(900);
    if (shotName) await shot(shotName);
    return id;
  };

  await step("telas", async () => {
    if (!fake) return "só no servidor falso (ele mostra telas sob comando)";
    if (!(await fakeState()).features.includes("views")) throw new Error('o hello não anuncia "views"');
    await swipe(120, 60, 120, 210, 300); // fecha o que estiver aberto
    const done: string[] = [];
    // 1. O Mural vazio, pelo menu.
    await openApp("Mural");
    await shot("30-mural-vazio");
    await back();
    await closeMenu();
    // 2. A lista curta abre sozinha; tocar marca; ao sair o que mudou vai ao servidor, e a tela volta confirmada.
    let since = Date.now();
    const mercado = await viewOpens(
      { kind: "list", title: "Mercado", check: true, items: items(["Café", "Leite", "Pão de forma", "Bananas"], [2]) },
      "31-lista-curta",
    );
    await tapInList("Café");
    await tapInList("Leite");
    await noteSince(since, "Leite marcado");
    await shot("31-lista-curta-marcada");
    since = Date.now();
    await back();
    const sent = await until("o view.done do Mercado", 5000, async () =>
      (await viewDones()).find((d) => d.id === mercado && d.changes?.length === 2),
    );
    if (!sent.changes.every((c: { done: boolean }) => c.done)) throw new Error(`view.done ${JSON.stringify(sent)}`);
    await noteSince(since, "«Mercado» de Lodi: confirmada pelo servidor");
    done.push("lista: marcou 2, o servidor recebeu e confirmou");
    // 3. A lista longa rola em páginas de itens de 7 mm.
    const long = [
      "Arroz integral", "Feijão carioca", "Azeite", "Tomates", "Cebolas", "Alho", "Ovos (uma dúzia)",
      "Queijo minas", "Iogurte natural sem açúcar", "Maçãs", "Detergente", "Papel-toalha",
    ];
    await viewOpens({ kind: "list", title: "Compras do mês", check: true, items: items(long, [0, 1]) }, "32-lista-longa");
    await swipe(120, 200, 120, 60, 300);
    await sleep(700);
    await shot("32-lista-longa-pagina-2");
    await back();
    await sleep(500);
    done.push("lista longa em páginas");
    // 4. Toda marcada.
    await viewOpens(
      { kind: "list", title: "Mala da viagem", check: true, items: items(["Carregador", "Documentos", "Escova de dentes"], [0, 1, 2]) },
      "33-lista-toda-marcada",
    );
    await back();
    await sleep(500);
    // 5. Os cartões: 4 e 6 linhas (o resumo da manhã das Avisos vem assim).
    await viewOpens(
      {
        kind: "card",
        title: "Bom dia",
        lines: [
          { icon: "sun", text: "Sol, 27 °C, chuva só à noite" },
          { icon: "calendar", text: "10h reunião com a Ana" },
          { icon: "check", text: "3 tarefas para hoje" },
          { icon: "alert", text: "Conta de luz vence amanhã" },
        ],
        footer: "Lodi · 7:30",
      },
      "34-cartao-4-linhas",
    );
    await back();
    await sleep(500);
    await viewOpens(
      {
        kind: "card",
        title: "Resumo da manhã",
        lines: [
          { icon: "cloud", text: "Nublado, 22 °C; leve um casaco" },
          { icon: "calendar", text: "9h30 dentista, Rua Augusta 1200" },
          { icon: "clock", text: "14h entrega do relatório trimestral" },
          { icon: "check", text: "Pagar o condomínio pelo app do banco" },
          { icon: "agent", text: "A Bia respondeu sobre a viagem de sábado" },
          { icon: "rain", text: "Chuva forte prevista a partir das 18h" },
        ],
        footer: "Atualizado às 7:30",
      },
      "35-cartao-6-linhas",
    );
    await back();
    await sleep(500);
    done.push("cartões de 4 e 6 linhas");
    // 6. O passo a passo: deslizar passa; o passo com timer mostra "Iniciar timer", que toca com o nome do passo.
    since = Date.now();
    const bolo = await viewOpens(
      {
        kind: "steps",
        title: "Bolo de cenoura",
        current: 0,
        steps: [
          { text: "Bata no liquidificador 3 cenouras, 3 ovos e 1 xícara de óleo." },
          { text: "Misture com 2 xícaras de açúcar e 2 de farinha; por fim, 1 colher de fermento.", timer_s: 3 },
          { text: "Asse em forno médio, preaquecido, por 40 minutos.", timer_s: 2400 },
          { text: "Cubra com a calda de chocolate ainda quente." },
        ],
      },
      "36-passos",
    );
    await swipe(200, 120, 40, 120, 250);
    await sleep(700);
    await shot("36-passos-com-timer");
    since = Date.now();
    await tapOn("Timer");
    await noteSince(since, "tocando: Passo 2 · Bolo de cenoura", 8000);
    await sleep(800);
    await shot("37-timer-do-passo-tocando");
    await tap(120, 120);
    await noteSince(since, "Passo 2 · Bolo de cenoura: parado", 3000);
    await sleep(500);
    since = Date.now();
    await back();
    const steps = await until("o view.done do bolo", 5000, async () => (await viewDones()).find((d) => d.id === bolo));
    if (steps.step !== 1) throw new Error(`o passo foi ${steps.step}, não 1`);
    done.push("passos: deslizar, timer do passo tocou com o nome, o passo foi ao servidor");
    // 7. Timers com nome: 1, 4, e um tocando (virar para baixo cala, nas placas com acelerômetro).
    await viewOpens({ kind: "timers", title: "Chá", timers: [{ id: "t1", label: "Chá verde", seconds: 180 }] }, "38-timers-1");
    await back();
    await sleep(500);
    since = Date.now();
    const fogao = await viewOpens(
      {
        kind: "timers",
        title: "Fogão",
        timers: [
          { id: "f1", label: "Arroz", seconds: 1080 },
          { id: "f2", label: "Feijão", seconds: 2400 },
          { id: "f3", label: "Ovo cozido", seconds: 3 },
          { id: "f4", label: "Brócolis", seconds: 300 },
        ],
      },
      "39-timers-4",
    );
    await noteSince(since, "tocando: Ovo cozido", 8000);
    await sleep(800);
    await shot("40-timer-tocando");
    const accel = (x: number, y: number, z: number) => api("/api/accel", { x, y, z }) as Promise<{ present: boolean }>;
    if ((await accel(0, 0, 1)).present) {
      await sleep(2500);
      for (const a of [[0, 0.7, 0.7], [0, 1, 0], [0, 0.7, -0.7]] as [number, number, number][]) {
        await accel(...a);
        await sleep(80);
      }
      await accel(0, 0, -1);
      await noteSince(since, "Ovo cozido: virado para baixo", 4000);
      await accel(0, 0, 1);
      done.push("timer com nome tocou e virar para baixo calou");
    } else {
      await tap(120, 120);
      await noteSince(since, "Ovo cozido: parado", 3000);
      done.push("timer com nome tocou e o toque parou");
    }
    await sleep(1200);
    await shot("40-timers-depois");
    await back();
    await sleep(500);
    // 8. O Mural cheio: as 3 mais novas (as outras saíram para caber).
    await openApp("Mural");
    await shot("41-mural-cheio");
    // Na deitada cabe uma por página: o dedo sobe até a primeira voltar.
    const rows: string[] = [];
    for (let i = 0; i < 4; i++) {
      const page = (await targets()).map((t) => t.label);
      if (rows.includes(page[0])) break;
      rows.push(...page);
      await swipe(120, 200, 120, 60, 300);
      await sleep(700);
    }
    if (rows.join("|") !== "Fogão|Chá|Bolo de cenoura") throw new Error(`o Mural mostra ${rows.join(", ")}`);
    done.push("Mural com as 3 mais novas");
    // 9. Sem internet: a tela abre do Mural, marca, e o que mudou vai quando a conexão volta.
    await back();
    await closeMenu();
    const feira = await viewOpens({ kind: "list", title: "Feira", check: true, items: items(["Alface", "Cenoura", "Morangos"]) });
    await back();
    await sleep(500);
    await api("/api/wifi", { up: false });
    await sleep(2500);
    await openApp("Mural");
    await tapOn("Feira");
    await sleep(900);
    await tapInList("Morangos");
    await shot("42-tela-sem-internet");
    since = Date.now();
    await back();
    await noteSince(since, "Sem conexão", 3000).catch(() => null);
    await back();
    await closeMenu();
    await shot("42-sem-internet-depois");
    const before = (await viewDones()).length;
    await api("/api/wifi", { up: true });
    await until("o view.done da Feira ao voltar", 40000, async () =>
      (await viewDones()).slice(before).find((d) => d.changes?.some((c: { item: string }) => c.item === "i3")),
    );
    done.push("sem internet: abriu do Mural, marcou, e foi ao voltar");
    // 10. O agente fecha: sai do Charm.
    since = Date.now();
    await fetch(`${server}/_fake/view-close`, { method: "POST", body: JSON.stringify({ id: feira }) });
    await noteSince(since, "«Feira» fechada pelo agente");
    // E o Fogão: fechado, os timers dele param (senão tocariam no meio dos passos seguintes).
    since = Date.now();
    await fetch(`${server}/_fake/view-close`, { method: "POST", body: JSON.stringify({ id: fogao }) });
    await noteSince(since, "«Fogão» fechada pelo agente");
    done.push("fechadas pelo agente, com os timers");
    return done.join("; ");
  });

  await step("motion", async () => {
    // As transições e o menu que acompanha o dedo: o registro diz quantos passos, quanto tempo e quantos pixels.
    let since = Date.now();
    await swipe(120, 200, 120, 40, 300);
    const open = await noteSince(since, "transição de baixo");
    await noteSince(since, "menu de ícones aberto");
    await sleep(400);
    // O dedo arrasta a página até a metade e para: a vizinha aparece ao lado.
    const p = await planOf();
    const y = p.frame.y + Math.floor(p.frame.h / 2);
    const x0 = p.frame.x + Math.floor((p.frame.w * 3) / 4);
    await touchPx(true, x0, y);
    for (let i = 1; i <= 6; i++) {
      await touchPx(true, x0 - Math.floor((p.frame.w * i) / 14), y);
      await sleep(40);
    }
    await sleep(200);
    await shot("21-menu-arrastando");
    // Volta com o dedo quase ao começo e solta, devagar: sem gesto, a página assenta no lugar.
    for (let i = 5; i >= 0; i--) {
      await touchPx(true, x0 - Math.floor((p.frame.w * i) / 14) - 4, y);
      await sleep(40);
    }
    await sleep(500);
    await touchPx(false, x0 - 4, y);
    await sleep(500);
    await shot("21-menu-voltou");
    since = Date.now();
    await swipe(200, 120, 40, 120, 250);
    await sleep(400);
    await shot("21-menu-pagina-2");
    since = Date.now();
    await back();
    const close = await noteSince(since, "transição de cima");
    const n = (line: string) => line.match(/o primeiro em (\d+) µs, (\d+) µs no total, (\d+) mil pixels/)?.slice(1).map(Number);
    const [f1, t1, k1] = n(open.text) ?? [];
    const [f2, t2, k2] = n(close.text) ?? [];
    return `abrir o menu: 1º passo em ${f1} µs, ${t1} µs, ${k1} mil px; fechar: ${f2} µs, ${t2} µs, ${k2} mil px; arrasto pela metade e volta`;
  });

  await step("gestures", async () => {
    // O acelerômetro (core/gestures.h), só nas placas que o têm: chacoalhar deixa o agente tonto, virar para baixo
    // cala o lembrete tocando, e com "Acender ao pegar" (Ajustes) pegar o Charm acende a tela apagada.
    const accel = (x: number, y: number, z: number) => api("/api/accel", { x, y, z }) as Promise<{ present: boolean }>;
    if (!(await accel(0, 0, 1)).present) return "a placa não tem acelerômetro";
    const done: string[] = [];
    const backlight = async () => ((await api("/api/state")) as { backlight: number }).backlight;
    // As amostras saem a 25 por segundo: cada posição fica pelo menos duas leituras.
    const hold = async (a: [number, number, number], ms: number) => {
      await accel(...a);
      await sleep(ms);
    };
    await hold([0, 0, 1], 1500);
    // 1. Chacoalhar: tonto na tela principal.
    let since = Date.now();
    for (let i = 0; i < 10; i++) await hold(i % 2 ? [2.6, 0.4, 1] : [-1.8, 0.4, 1], 80);
    await hold([0, 0, 1], 300);
    await noteSince(since, "chacoalhou", 3000);
    await shot("22-tonto");
    done.push("tonto ao chacoalhar");
    await hold([0, 0, 1], 2500);
    // 2. Virar para baixo cala o lembrete tocando; a escolha continua na tela.
    if (fake) {
      since = Date.now();
      await fakeReminder({ op: "set", id: "g1", at: inSec(2), text: "Regar as plantas" });
      await noteSince(since, "lembrete tocando", 8000);
      await sleep(2500);  // passa da tolerância de quem já estava virado ao começar a tocar
      for (const a of [[0, 0.7, 0.7], [0, 1, 0], [0, 0.7, -0.7]] as [number, number, number][]) await hold(a, 80);
      await hold([0, 0, -1], 1600);
      await noteSince(since, "virado para baixo, calado", 3000);
      await hold([0, 0.7, 0.7], 300);
      await hold([0, 0, 1], 500);
      await shot("22-lembrete-calado");
      await tapOn("Ok");
      await answered("g1", "ok");
      done.push("virar para baixo cala o lembrete");
    }
    // 3. Acender ao pegar: liga nos Ajustes (desce até o item, muda, salva), apaga a tela e pega o Charm.
    if (profile.pwr) {
      await sleep(3500);  // o aviso do lembrete sai da tela
      since = Date.now();
      await tapOn("Ajustes");
      await sleep(300);
      for (let i = 0; i < 9; i++) await swipe(120, 70, 120, 200, 200);
      await swipe(120, 140, 120, 140, 60);
      await swipe(40, 120, 200, 120);
      await sleep(300);
      await shot("22-ajustes-acender-ao-pegar");
      await touch(true, 120, 140);
      await sleep(1200);
      await touch(false, 120, 140);
      await sleep(300);
      await swipe(40, 120, 200, 120);
      await noteSince(since, "ajustes salvos", 3000);
      await sleep(800);
      await hold([0, 0, 1], 1500);
      await api("/api/button", { button: 2, pressed: true });
      await sleep(120);
      await api("/api/button", { button: 2, pressed: false });
      await until("a tela apagar", 5000, async () => (await backlight()) === 0 || undefined);
      await hold([0, 0, 1], 1500);  // parado na mesa: o sensor aprende que está quieto
      since = Date.now();
      for (const a of [[0, 0.3, 0.95], [0, 0.6, 0.8], [0, 0.9, 0.45], [0, 0.95, 0.3]] as [number, number, number][])
        await hold(a, 80);
      await noteSince(since, "pegou: acendendo a tela", 3000);
      await until("a tela acender", 3000, async () => (await backlight()) > 0 || undefined);
      done.push("pegar acende a tela");
      await hold([0, 0, 1], 500);
    }
    return done.join(", ");
  });

  await step("home-info", async () => {
    // A tela principal com relógio (Ajustes › Tela principal): o agente menor e, em volta, a hora, a data, o próximo
    // lembrete (só quando há um) e o estado, com o servidor que atende ligações (o botão "Ligar"). Liga pelos Ajustes
    // (segurando a hora), salva a tela de cada estado, liga pelo botão nas duas telas, confere os alvos, que o agente
    // continua animado e volta ao agente grande (o padrão) segurando a hora grande.
    if (!fake) return "só no servidor falso (ele marca lembretes e muda o estado sob comando)";
    const status = (text: string) =>
      fetch(`${server}/_fake/status`, { method: "POST", body: JSON.stringify({ agentId: FAKE_AGENTS_ID, text }) });
    const hold = async (x: number, y: number) => {
      await touchPx(true, x, y);
      await sleep(2200);
      await touchPx(false, x, y);
      await sleep(600);
    };
    // Os Ajustes pela hora (a pequena, no canto, ou a grande): desce até "Tela principal", muda e salva.
    const setHome = async (on: boolean) => {
      let since = Date.now();
      const clock = (await targets()).find((t) => t.label === "Relógio");
      if (clock) await hold(clock.x + Math.floor(clock.w / 2), clock.y + Math.floor(clock.h / 2));
      else {
        const p = await planOf();
        await hold(p.frame.x + Math.floor((40 * p.frame.w) / 240), p.frame.y + Math.floor((20 * p.frame.h) / 240));
      }
      await sleep(300);
      for (let i = 0; i < 5; i++) await swipe(120, 70, 120, 200, 200);
      await tap(120, 140);
      await swipe(on ? 40 : 200, 120, on ? 200 : 40, 120);
      await sleep(300);
      await shot(on ? "30-ajustes-com-relogio" : "30-ajustes-agente");
      await touch(true, 120, 140);
      await sleep(1200);
      await touch(false, 120, 140);
      await sleep(300);
      await noteSince(since, `tela principal: ${on ? "agente menor com relógio" : "agente grande"}`, 3000);
      since = Date.now();
      await swipe(40, 120, 200, 120);
      await noteSince(since, "ajustes salvos", 3000);
      await sleep(800);
    };
    // Os alvos da tela: pelo menos 7 mm, inteiros na tela e sem um cobrir o outro.
    const mm = profile.widthUm / (1000 * profile.w);
    const checkTargets = async (name: string, want: string[]) => {
      const list = await targets();
      for (const label of want)
        if (!list.some((t) => t.label === label)) throw new Error(`${name}: sem o alvo ${label}`);
      for (const t of list) {
        if (Math.min(t.w, t.h) < Math.ceil(7 / mm))
          throw new Error(`${name}: ${t.label} mede ${(t.w * mm).toFixed(2)} × ${(t.h * mm).toFixed(2)} mm`);
        if (t.x < 0 || t.y < 0 || t.x + t.w > profile.w || t.y + t.h > profile.h) throw new Error(`${name}: ${t.label} sai da tela`);
        const other = list.find((b) => b !== t && b.x < t.x + t.w && t.x < b.x + b.w && b.y < t.y + t.h && t.y < b.y + b.h);
        if (other) throw new Error(`${name}: ${t.label} sobrepõe ${other.label}`);
      }
      return list;
    };
    // Liga tocando no "Ligar" (no meio da área, depois de vários quadros da animação) e desliga pelo botão vermelho.
    const dial = async (name: string) => {
      const button = await until("o botão Ligar", 4000, async () => (await targets()).find((t) => t.label === "Ligar"));
      await sleep(900);
      const since = Date.now();
      const x = button.x + Math.floor(button.w / 2), y = button.y + Math.floor(button.h / 2);
      await touchPx(true, x, y);
      await sleep(90);
      await touchPx(false, x, y);
      await until(`${name}: atender pelo toque no Ligar`, 6000, async () =>
        (await frames()).find((f) => f.at >= since && f.frame.type === "call.ready"));
      await sleep(900); // a tela de "chamando" vira a da ligação (os botões mudam de lugar)
      await tapOn("Desligar");
      await until(`${name}: o fim chegar ao servidor`, 4000, async () =>
        (await frames()).find((f) => f.at >= since && f.frame.sent && f.frame.type === "call.end"));
      await until(`${name}: voltar à tela principal`, 6000, async () => (await targets()).find((t) => t.label === "Ligar"));
    };
    const done: string[] = [];
    await back();
    await fetch(`${server}/_fake/call`, { method: "POST", body: JSON.stringify({ on: true }) });
    await reconnect();
    await choose("Lodi");
    await fakeReminder({ op: "sync", ids: [] });
    await sleep(800);
    await shot("30-principal-agente-grande");
    await checkTargets("agente grande", ["Ligar", "Ajustes"]);
    await dial("agente grande");
    await setHome(true);
    await sleep(800);
    await shot("30-relogio-sem-lembrete");
    // Sem lembrete marcado não há cartão: nem o alvo dele.
    const free = await checkTargets("relógio sem lembrete", ["Relógio", "Ligar"]);
    if (free.some((t) => t.label === "Lembretes")) throw new Error("o cartão de lembretes apareceu sem lembrete");
    await dial("relógio");
    done.push("liga pelo toque nas duas telas");
    // A animação continua no tamanho menor: dois quadros seguidos não são iguais.
    const a = Buffer.from((await api("/api/screen.png")) as ArrayBuffer);
    await sleep(350);
    const b = Buffer.from((await api("/api/screen.png")) as ArrayBuffer);
    if (a.equals(b)) throw new Error("o agente parou: dois quadros iguais");
    done.push("animado");
    // Com lembretes: o próximo (e o seguinte, onde couber dois).
    let since = Date.now();
    await fakeReminder({ op: "set", id: "h1", at: inSec(2 * 3600), text: "Ligar pro médico" });
    await fakeReminder({ op: "set", id: "h2", at: inSec(26 * 3600), text: "Buscar o bolo na padaria" });
    await noteSince(since, "lembrete de Lodi para");
    await sleep(900);
    await shot("30-relogio-lembrete");
    // Com um marcado, o cartão aparece (na deitada, a linha, que não é alvo) e o toque nele abre o app Lembretes.
    if (profile.w > profile.h * 1.5) {
      await checkTargets("relógio com lembrete", ["Relógio", "Ligar"]);
    } else {
      await checkTargets("relógio com lembrete", ["Relógio", "Ligar", "Lembretes"]);
      await tapOn("Lembretes");
      await until("o app Lembretes", 4000, async () => (await targets()).find((t) => t.label === "Ligar pro médico"));
      await swipe(120, 60, 120, 210, 300);
      await until("voltar à tela com relógio", 4000, async () => (await targets()).find((t) => t.label === "Lembretes"));
    }
    done.push("cartão só com lembrete");
    // Um texto longo no lembrete (120 caracteres) e uma linha de estado longa: cortados com reticências, nunca por cima.
    await fakeReminder({
      op: "set",
      id: "h3",
      at: inSec(1800),
      text: "Mandar para a contabilidade as notas fiscais de novembro e de dezembro, com os recibos do aluguel e da internet também",
    });
    await status("Em segundo plano: revisando os 42 contratos do trimestre e montando o resumo para a reunião de sexta");
    await sleep(900);
    await shot("30-relogio-texto-longo");
    await status("");
    // "Te chamo pelo Charm" sob o agente.
    await status("Te chamo pelo Charm");
    await sleep(900);
    await shot("30-relogio-te-chamo");
    await status("");
    // Um lembrete perdido: a legenda chama, e o toque nela abre.
    since = Date.now();
    await fakeReminder({ op: "set", id: "h4", at: inSec(-600), text: "Reunião com a escola" });
    await noteSince(since, "chegou depois da hora");
    await sleep(900);
    await shot("30-relogio-lembrete-perdido");
    await tap(120, 150);
    await noteSince(since, "lembrete aberto");
    await tapOn("Ok");
    await sleep(2000);
    done.push("lembretes");
    // Sem IA: o motivo na legenda.
    await choose("Sem IA");
    await sleep(900);
    await shot("30-relogio-sem-ia");
    await choose("Lodi");
    // Outro agente trabalhou e terminou sem ninguém olhando: o ponto dele no carrossel fica verde.
    const other = (await agents()).find((x) => x.id !== FAKE_AGENTS_ID);
    if (other) {
      await fetch(`${server}/_fake/done`, { method: "POST", body: JSON.stringify({ agentId: other.id }) });
      await sleep(900);
      await shot("30-relogio-outro-terminou");
    }
    // Wi-Fi caído: o motivo, e as barras riscadas.
    since = Date.now();
    await api("/api/wifi", { up: false });
    await sleep(2500);
    await shot("30-relogio-sem-wifi");
    await api("/api/wifi", { up: true });
    await until("voltar a conversar", 40000, async () => (await frames()).find((f) => f.at >= since && f.frame.type === "ready"));
    // Bateria fraca: o aviso e a porcentagem em âmbar.
    since = Date.now();
    await api("/api/power", { mv: 3550, percent: 15, charging: false, usb: false });
    await sleep(1500);
    await shot("30-relogio-bateria-fraca");
    await api("/api/power", { mv: 4000, percent: 80, charging: false, usb: true });
    await sleep(10000); // ligar no USB mostra a tela de carregando por 4 s (o Charm olha a energia a cada 5 s)
    done.push("sem IA, sem Wi-Fi, bateria fraca");
    // Ouvindo (BOOT segurado) e falando (a resposta abre por cima, como sempre).
    await swipe(120, 60, 120, 210, 300);
    await api("/api/mic", { wav: pergunta });
    await api("/api/button", { button: 0, pressed: true });
    await sleep(900);
    await shot("30-relogio-ouvindo");
    since = Date.now();
    await sleep(1500);
    await api("/api/button", { button: 0, pressed: false });
    await until("a resposta", 15000, async () => (await frames()).find((f) => f.at >= since && f.frame.type === "reply"));
    await sleep(600);
    await shot("30-relogio-falando");
    await until("a fala acabar", 15000, async () => (await notes()).find((n) => n.at >= since && n.kind === "speech"));
    await swipe(120, 60, 120, 210, 300);
    await sleep(800);
    await shot("30-relogio-depois-da-fala");
    done.push("ouvindo e falando");
    // De volta ao padrão, pela hora grande.
    await fakeReminder({ op: "sync", ids: [] });
    await setHome(false);
    if ((await targets()).some((t) => t.label === "Relógio")) throw new Error("o agente grande ainda desenha a hora grande");
    await shot("30-principal-agente-grande-de-volta");
    done.push("voltou ao agente grande pela hora grande");
    await fetch(`${server}/_fake/call`, { method: "POST", body: JSON.stringify({ on: false }) });
    await reconnect();
    return done.join("; ");
  });

  await step("avisos", async () => {
    // Os avisos dos agentes, o modo foco, os lugares e a primeira tela do dia (ADR 0310 do agentes.chat): os Ajustes
    // que o servidor fica sabendo, um aviso e um urgente, o foco pelo app (só o urgente passa; o resto espera e
    // aparece no resumo ao sair), o foco virando o Charm, o lugar de uma rede e o lembrete que toca ao chegar.
    if (!fake) return "só no servidor falso (ele manda avisos sob comando)";
    const st = await fakeState();
    for (const f of ["notices", "focus", "places"])
      if (!st.features.includes(f)) throw new Error(`o hello não anuncia "${f}"`);
    const done: string[] = [];
    const prefs = async () => (await fakeState()).prefs ?? {};
    const prefsBecome = (what: string, ok: (p: Record<string, any>) => boolean) =>
      until(`o prefs com ${what}`, 8000, async () => ok(await prefs()) || undefined);
    const fakeNotice = async (frame: Record<string, unknown>) =>
      (await (await fetch(`${server}/_fake/notice`, { method: "POST", body: JSON.stringify(frame) })).json()) as { id: string };
    const seenBy = (id: string) => until(`o Charm avisar que ${id} foi visto`, 8000, async () => (await fakeState()).seen.includes(id));
    const noNote = async (since: number, text: string, ms: number) => {
      await sleep(ms);
      if ((await notes()).some((n) => n.at >= since && n.text.includes(text))) throw new Error(`"${text}" não devia aparecer`);
    };
    const right = () => swipe(40, 120, 200, 120);
    const down = () => swipe(120, 70, 120, 200, 200);
    const hold = async () => {
      await touch(true, 120, 140);
      await sleep(1200);
      await touch(false, 120, 140);
      await sleep(300);
    };
    // 1. Os Ajustes: de fábrica, desligados (e o servidor sabe); "Todos" e "Resumo ao acordar: Sim".
    await prefsBecome("os avisos desligados", (p) => p.notices === "off" && p.morning === false && p.focus === false);
    await swipe(120, 60, 120, 210, 300); // fecha o que estiver aberto
    let since = Date.now();
    await tapOn("Ajustes");
    await sleep(300);
    for (let i = 0; i < 12; i++) await down(); // Avisos dos agentes
    await tap(120, 140);
    await right();
    await right();
    await hold();
    await down(); // Resumo ao acordar
    await tap(120, 140);
    await right();
    await hold();
    await shot("40-ajustes-avisos");
    await right();
    await noteSince(since, "ajustes salvos", 3000);
    await prefsBecome("todos os avisos e o resumo", (p) => p.notices === "all" && p.morning === true);
    done.push("Ajustes vão no prefs");
    // 2. Um aviso: o som de resposta, o rosto, o texto e Ok; Ok é visto.
    await sleep(800);
    since = Date.now();
    const n1 = await fakeNotice({ text: "A reunião das 15h mudou para a sala 3. Levo o projetor." });
    await noteSince(since, "aviso na tela");
    await heardSound("reply", since);
    await sleep(800);
    await shot("40-aviso");
    await tapOn("Ok");
    await seenBy(n1.id);
    // ... o mesmo de novo (o servidor ainda não sabia): não volta à tela.
    since = Date.now();
    await fetch(`${server}/_fake/notice`, { method: "POST", body: JSON.stringify({ text: "outro" }) });
    await noteSince(since, "aviso na tela");
    await tapOn("Ok");
    done.push("aviso, Ok é visto");
    // 3. Um urgente: o som de atenção; deslizar para baixo fecha e é visto.
    since = Date.now();
    const n2 = await fakeNotice({ text: "O servidor de produção caiu. Preciso que você olhe agora.", urgent: true });
    await noteSince(since, "aviso na tela");
    await heardSound("attention", since);
    await sleep(800);
    await shot("40-aviso-urgente");
    await swipe(120, 60, 120, 210, 300);
    await seenBy(n2.id);
    done.push("urgente com o som de atenção");
    // 4. O foco pelo app: o servidor sabe; um aviso e um pedido esperam em silêncio, o urgente passa.
    await sleep(500);
    since = Date.now();
    await openApp("Foco");
    await noteSince(since, "em foco (pelo app)");
    await prefsBecome("o foco ligado", (p) => p.focus === true);
    await sleep(500);
    await shot("41-foco");
    await back();
    await closeMenu();
    await sleep(500);
    await shot("41-foco-principal");
    since = Date.now();
    await fakeNotice({ text: "Terminei o resumo da reunião de ontem." });
    const d1 = (await (
      await fetch(`${server}/_fake/decision`, { method: "POST", body: JSON.stringify({ title: "Enviar o relatório?" }) })
    ).json()) as { id: string };
    await noteSince(since, "pedido em foco");
    await noNote(since, "aviso na tela", 2500);
    const n3 = await fakeNotice({ text: "A Ana ligou duas vezes. Disse que é urgente.", urgent: true });
    await noteSince(since, "aviso na tela");
    await heardSound("attention", since);
    await tapOn("Ok");
    await seenBy(n3.id);
    await sleep(500);
    await shot("41-foco-principal-esperando");
    done.push("em foco: o aviso e o pedido esperam, o urgente passa");
    // 5. Sair do foco: o resumo, e o que esperou aparece (o aviso e depois o pedido).
    since = Date.now();
    await openApp("Foco");
    await sleep(1200);
    await shot("41-foco-esperando");
    await tapOn("Sair do foco");
    await noteSince(since, "saiu do foco: 1 aviso, 1 pedido");
    await sleep(400);
    await shot("42-saiu-do-foco");
    await tapOn("Ver");
    await prefsBecome("o foco desligado", (p) => p.focus === false);
    await noteSince(since, "aviso na tela");
    await tapOn("Ok");
    await until("o pedido que esperou", 8000, async () => (await targets()).find((t) => t.label === "Sim"));
    await tapOn("Não");
    await until("o pedido respondido", 8000, async () => (await fakeState()).decides.find((d) => d.id === d1.id));
    done.push("saiu: resumo, o aviso e o pedido");
    // 6. Virar o Charm para baixo entra em foco; de volta para cima, "Sair do foco".
    const accel = (x: number, y: number, z: number) => api("/api/accel", { x, y, z }) as Promise<{ present: boolean }>;
    if ((await accel(0, 0, 1)).present) {
      await sleep(2500);
      since = Date.now();
      for (const a of [[0, 0.7, 0.7], [0, 1, 0], [0, 0.7, -0.7]] as [number, number, number][]) {
        await accel(...a);
        await sleep(80);
      }
      await accel(0, 0, -1);
      await noteSince(since, "em foco (virado para baixo)", 4000);
      await accel(0, 0.7, 0.7);
      await sleep(300);
      await accel(0, 0, 1);
      await sleep(500);
      await tapOn("Sair do foco");
      await noteSince(since, "saiu do foco: nada esperou");
      await sleep(300);
      await shot("42-saiu-do-foco-vazio");
      await tapOn("Ok");
      done.push("virar para baixo entra em foco");
    }
    // 7. O lugar de uma rede: Ajustes › Wi-Fi › Simulador › Lugar › Casa. O servidor sabe que há "casa", não a rede.
    await sleep(800);
    since = Date.now();
    await tapOn("Ajustes");
    await sleep(300);
    await tap(120, 140); // Wi-Fi
    await sleep(500);
    await tap(120, 140); // Simulador
    await sleep(500);
    await down(); // Lugar
    await shot("43-rede");
    await tap(120, 140);
    await sleep(400);
    await swipe(120, 200, 120, 70, 200); // de Nenhum para Trabalho
    await swipe(120, 200, 120, 70, 200); // para Casa
    await shot("43-lugar-escolha");
    await tap(120, 140);
    await sleep(300);
    await shot("43-lugar-casa");
    await noteSince(since, "uma rede agora é de: Casa");
    await prefsBecome("o lugar casa", (p) => JSON.stringify(p.places) === '["casa"]');
    if (JSON.stringify(await prefs()).includes("Simulador")) throw new Error("o nome da rede foi ao servidor");
    await sleep(2800);
    await right();
    await right();
    await sleep(500);
    done.push("lugar da rede, sem o nome dela");
    // 8. O lembrete "ao chegar em casa": sai de casa (outra rede por 11 min) e volta; toca, e o servidor fica sabendo
    // da saída e da chegada.
    since = Date.now();
    await fakeReminder({ op: "set", id: "p1", place: "casa", text: "Tirar o lixo" });
    await noteSince(since, "ao chegar em Casa");
    await api("/api/wifi", { up: true, ssid: "Padaria" });
    await sleep(1500);
    await api("/api/advance", { seconds: 660 });
    await until("a saída de casa", 8000, async () =>
      (await fakeState()).events.find((e) => e.kind === "place" && e.place === "casa" && e.arrived === false),
    );
    since = Date.now();
    await api("/api/wifi", { up: true, ssid: "Simulador" });
    await noteSince(since, "chegou em Casa");
    await ringingOnPanel(since, 10000);
    await sleep(500);
    await shot("44-lembrete-lugar");
    await tapOn("Ok");
    await answered("p1", "ok");
    await until("a chegada em casa", 8000, async () =>
      (await fakeState()).events.find((e) => e.kind === "place" && e.place === "casa" && e.arrived === true),
    );
    done.push("lembrete ao chegar em casa");
    // 9. A primeira tela do dia: apagada por mais de 4 h, acender avisa o servidor (uma vez).
    // O tempo anda até a tela apagar sozinha (duas leituras apagada, 1 s uma da outra), e então mais 4 h.
    const dark = async () => ((await api("/api/state")) as { backlight: number }).backlight === 0;
    await until("a tela apagar", 20000, async () => {
      await api("/api/advance", { seconds: 60 });
      await sleep(1000);
      return ((await dark()) && (await sleep(1000), await dark())) || undefined;
    });
    await api("/api/advance", { seconds: 4 * 3600 + 60 });
    await sleep(800);
    await pressBoot(120); // com a tela apagada, o primeiro aperto só acende
    await until("a primeira tela do dia", 8000, async () =>
      (await fakeState()).events.find((e) => e.kind === "wake" && e.first === true),
    );
    done.push("primeira tela do dia");
    return done.join("; ");
  });

  await step("ota", async () => {
    if (fake) {
      const since = Date.now();
      const before = ((await api("/api/state")) as { pid: number }).pid;
      await fetch(`${server}/_fake/update`, { method: "POST", body: JSON.stringify({ version: "99.0.0", board }) });
      const got = await until("baixar e gravar a imagem", 60000, async () =>
        (await notes()).find((n) => n.at >= since && n.kind === "event" && n.text.startsWith("ota ")),
      );
      await until("reiniciar e voltar", 60000, async () => {
        const st = (await fetch(`${sim}/api/state`).then((r) => r.json()).catch(() => null)) as { pid: number } | null;
        if (!st || st.pid === before) return undefined;
        return ((await frames().catch(() => [])) as Frame[]).find((x) => x.frame.type === "ready") ? st : undefined;
      });
      await shot("8-depois-da-atualizacao");
      return `99.0.0: ${got.text.slice(4)} bytes gravados, reiniciou (processo novo) e voltou`;
    }
    const { gadgets, firmware } = (await app("GET", `/organizations/${orgId}/gadgets`)) as {
      gadgets: { id: string; firmware: string; board?: string }[];
      firmware: Record<string, any>;
    };
    const mine = gadgets.find((g) => g.id === gadgetId);
    if (!mine) throw new Error("o Charm deste teste não aparece no app (rode o passo pair antes)");
    const since = Date.now();
    const before = ((await api("/api/state")) as { pid: number }).pid;
    await app("POST", `/organizations/${orgId}/gadgets/${mine.id}/update`).catch((e) => {
      throw new Error(`o app não ofereceu a atualização para ${mine.firmware}: ${(e as Error).message}`);
    });
    const got = await until("baixar e gravar a imagem", 120000, async () =>
      (await notes()).find((n) => n.at >= since && n.kind === "event" && n.text.startsWith("ota ")),
    );
    // Outro processo (o aparelho reiniciou), que voltou a conversar com o servidor.
    const after = await until("reiniciar e voltar", 60000, async () => {
      const st = (await fetch(`${sim}/api/state`).then((r) => r.json()).catch(() => null)) as { pid: number } | null;
      if (!st || st.pid === before) return undefined;
      const f = (await frames().catch(() => [])) as Frame[];
      return f.find((x) => x.frame.type === "ready") ? st : undefined;
    });
    void after;
    await shot("8-depois-da-atualizacao");
    return `${mine.firmware} → ${JSON.stringify(firmware).slice(0, 80)}: ${got.text.slice(4)} bytes gravados, reiniciou (processo novo) e voltou em ${((Date.now() - since) / 1000).toFixed(1)} s`;
  });
} finally {
  // Sai da conta: nenhum Charm virtual fica na lista de Charms da pessoa.
  if (gadgetId) pairedIds.add(gadgetId);
  for (const id of pairedIds)
    await app("DELETE", `/organizations/${orgId}/gadgets/${id}`).catch((e) =>
      console.log(`⚠ o Charm virtual ${id} ficou na conta: ${(e as Error).message}`),
    );
  // O processo do simulador pode ter sido trocado ao reiniciar (OTA): ele para sozinho sem o terminal.
  host?.kill();
  await fetch(`${sim}/api/quit`, { method: "POST" }).catch(() => {});
  // Só termina com a porta livre: o próximo teste (outra placa) abre a mesma.
  await until("o simulador sair", 10000, async () => !(await fetch(`${sim}/api/state`).then(() => true, () => false)));
}

writeFileSync(join(out, "resultado.json"), JSON.stringify({ board, server, results }, null, 2));
const failed = results.filter((r) => !r.ok);
console.log(`\n${results.length - failed.length}/${results.length} passos ok · telas em ${out}`);
process.exit(failed.length ? 1 : 0);
