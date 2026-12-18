// Um servidor agentes.chat de mentira, só com o que o Charm usa: pareamento, a conversa por WebSocket e a
// atualização. Para os testes rodarem sem o lab nem conta (no CI, numa PR de placa nova). O protocolo é o do
// servidor de verdade (apps/server/src/realtime/gadgets.ts no agentes.chat); os mesmos testes rodam contra os dois.
//
//   bun sim/fake-server.ts [--port 3390]
//
// Controle para os testes (só neste servidor): POST /_fake/approve {userCode}, POST /_fake/update {version},
// POST /_fake/say {agentId, sticker?, text?, failed?} (uma figurinha, uma resposta ou um aviso de falha do agente),
// POST /_fake/done {agentId} (o agente trabalha e termina, sem ninguém olhando),
// POST /_fake/ask {agentId, decision} (pergunta com voz, ou um pedido de aprovação),
// POST /_fake/decision {frame} (um frame `decision` qualquer do contrato decisions2; `id` e `agentId` têm padrão),
// POST /_fake/find {who, seconds} e /_fake/find-stop (Encontrar dispositivo, como o app),
// POST /_fake/note-refuse {message} (a próxima anotação volta recusada com esse motivo, como o servidor de verdade
// recusa uma), POST /_fake/reminder {op:"set"|"cancel"|"sync", …} (um lembrete marcado, cancelado, ou a lista do que
// está aberto, como o servidor de verdade manda), POST /_fake/tz {tz} (o fuso do `ready`; null: um servidor antigo,
// sem fuso nem lembretes), POST /_fake/status {agentId, text} (a linha de estado sob o agente, como o "Te chamo pelo
// Charm" do servidor de verdade; texto vazio a tira), POST /_fake/offline {ms} (a internet cai: fecha as conexões e
// recusa outras por `ms`), POST /_fake/rec-refuse {why} (a próxima gravação, ou a de agora, é recusada com o motivo,
// como o servidor de verdade faz sem voz ou passadas as 2 horas), POST /_fake/view {frame} (uma tela de agente, como o
// `charm_show`: lista, cartão, passo a passo ou timers; `id`, `agentId` e `agentName` têm padrão),
// POST /_fake/view-close {id} (o agente fechou a tela), POST /_fake/notice {text, urgent?, agentId?} (um aviso de um agente,
// a ferramenta charm_notify), POST /_fake/avisos {on} (se o `ready` anuncia "notices", "focus" e "places"),
// GET /_fake/state.
// A captura (ADR 0308 do agentes.chat), como o servidor de verdade: os atalhos no `ready`, a fala guardada sem internet
// (`talk.start` com `queued`, respondida com `sent{id}`) e o gravador (`rec.*`, os pedaços com `sent{rec,seq}` e a ata
// em `rec.done` logo depois do `rec.stop`).
// Agentes: um que responde ("Lodi") e um sem IA ("Sem IA").
import { createHash } from "node:crypto";

export const FAKE_AGENTS = [
  {
    id: "00000000-0000-4000-8000-000000000001",
    name: "Lodi",
    color: "sky",
    gradient: ["#3FB8C9", "#127A8C"],
    eyes: "round",
    accessory: "headset",
    rightHand: true,
  },
  {
    id: "00000000-0000-4000-8000-000000000002",
    name: "Sem IA",
    color: "violet",
    gradient: ["#7C6CF0", "#4433B0"],
    eyes: "round",
    accessory: "none",
    rightHand: false,
    noAi: "Sem IA · conecte uma no app",
  },
];
export const FAKE_HEARD = "Oi, me responde só com a palavra banana, por favor.";
export const FAKE_REPLY = "banana 👍🙂 ✅ pronto";
// Os atalhos do servidor de verdade (packages/engine/src/charm-shortcuts.ts).
export const FAKE_SHORTCUTS = [
  { id: "gastos", name: "Gastos", icon: "coin", color: "green" },
  { id: "lista", name: "Lista", icon: "cart", color: "amber" },
  { id: "treino", name: "Treino", icon: "dumbbell", color: "rose" },
  { id: "nota", name: "Anotar", icon: "pencil", color: "indigo" },
];
export const FAKE_MINUTES = { title: "Conversa de teste", summary: "Combinaram revisar o orçamento na sexta." };

type Socket = {
  send(data: string | Uint8Array): void;
  close(): void;
  data: {
    token?: string;
    agentId?: string;
    talkBytes: number;
    call?: string;
    views?: boolean;  // o firmware sabe das telas dos agentes
    speaking?: AbortController;
    // A despedida do agente: a fala acabou e, sem a pessoa falar de novo na espera, o servidor desliga.
    hangingUp?: ReturnType<typeof setTimeout>;
    // O `talk.start` da fala que está chegando.
    talk?: Record<string, unknown>;
  };
};

// A resposta falada da ligação: longa o bastante para dar tempo de interromper, e com a fala chegando aos pedaços.
export const FAKE_CALL_REPLY = "Claro. Estou aqui na ligação com você, pode falar quando quiser que eu escuto e respondo.";
// A despedida quando o agente desliga (o `end_call` do servidor de verdade): só as palavras, nenhum código.
export const FAKE_GOODBYE = "Combinado, até mais!";
// A espera depois da despedida (o servidor de verdade espera 3 s): falar nela mantém a ligação.
const HANG_UP_GRACE_MS = 1500;

export function startFakeServer(port: number) {
  const pairs = new Map<string, { userCode: string; approved: boolean; board: string; model: string; asked?: string }>();
  const tokens = new Map<string, { board: string; firmware: string; gadgetId: string }>();
  const sockets = new Set<Socket>();
  // Alguém com "Conectar um Charm" aberto nesta internet (o servidor de verdade compara o endereço público): o
  // primeiro nome de quem recebe "Pedir para conectar", ou ninguém.
  let waiting: string | null = null;
  let firmware: { version: string; bytes: Uint8Array; board: string } | null = null;
  let seq = 0;
  // O que o Charm disse no hello (`features`) e os `find.status` que mandou, para os testes conferirem.
  let features: string[] = [];
  // A ligação: se o servidor atende (anuncia "call" no `ready`), e o que o Charm mandou nela, para os testes.
  let calls = false;
  // O próximo turno é o de desligar (`POST /_fake/hangup-next`): o agente se despede e o servidor desliga.
  let hangupNext = false;
  const callLog: Record<string, unknown>[] = [];
  const finds: { state: string; by?: string }[] = [];
  // A captura: as falas que chegaram (com o `app` e se vieram guardadas), os pedidos e os pedaços do gravador.
  const talks: Record<string, unknown>[] = [];
  const recs: Record<string, unknown>[] = [];
  const segments: { rec: string; seq: number; bytes: number }[] = [];
  let offlineUntil = 0;
  let recRefusal: string | null = null;
  // Os `decide` que o Charm mandou (a resposta a um pedido), do mais antigo ao mais novo.
  const decides: Record<string, unknown>[] = [];
  // O motivo com que a próxima anotação (`note`) é recusada, ou nada.
  let noteRefusal: string | null = null;
  // Os lembretes abertos (como `charm_reminders` no servidor de verdade) e os `reminder.answer` que o Charm mandou.
  const reminders = new Map<string, Record<string, unknown>>();
  const answers: Record<string, unknown>[] = [];
  // As telas dos agentes (como `charm_views` no servidor de verdade) e os `view.done` que o Charm mandou.
  const views = new Map<string, Record<string, unknown>>();
  const closedViews = new Set<string>();
  const viewDones: Record<string, unknown>[] = [];
  let viewSeq = 0;
  // Os avisos, o foco e os lugares (ADR 0310 do agentes.chat): se o servidor os anuncia, e o que o Charm mandou (o
  // último `prefs`, os `notice.seen` e os `event`), para os testes conferirem.
  let avisos = true;
  let prefs: Record<string, unknown> | null = null;
  const seen: string[] = [];
  const events: Record<string, unknown>[] = [];
  // O fuso do `ready`, como o servidor de verdade manda (o da pessoa no workspace); null: um servidor antigo, que não
  // manda fuso nem sabe de lembretes.
  let tz: { zone: string; posix: string } | null = { zone: "America/Sao_Paulo", posix: "<-03>3" };
  const remindersTo = (ws: Socket) => {
    // Os de lugar (sem hora) vão por último, como no servidor de verdade.
    const when = (r: Record<string, unknown>) => (r.at ? Date.parse(String(r.at)) : Number.MAX_SAFE_INTEGER);
    const open = [...reminders.values()].sort((a, b) => when(a) - when(b)).slice(0, 8);
    send(ws, { type: "reminder", op: "sync", ids: open.map((r) => r.id) });
    for (const r of open) send(ws, { type: "reminder", op: "set", ...r });
  };

  const send = (ws: Socket, frame: Record<string, unknown>) => ws.send(JSON.stringify(frame));
  const tokenOf = (req: Request) => req.headers.get("authorization")?.replace(/^Bearer /, "") ?? "";

  // Uma "fala" de 600 ms: um tom, para o Charm tocar alguma coisa.
  const tone = () => {
    const pcm = new Int16Array(16000 * 0.6);
    for (let i = 0; i < pcm.length; i++) pcm[i] = Math.round(4000 * Math.sin((2 * Math.PI * 440 * i) / 16000));
    return new Uint8Array(pcm.buffer);
  };

  // O agente pergunta por conta própria (kind "ask"), com a voz a seguir.
  const ask = (ws: Socket, agentId: string) => {
    const audio = tone();
    send(ws, { type: "reply", agentId, kind: "ask", text: "Posso apagar os rascunhos antigos?", audio: audio.byteLength, rate: 16000 });
    for (let i = 0; i < audio.byteLength; i += 4096) ws.send(audio.subarray(i, i + 4096));
    send(ws, { type: "reply.end", agentId });
  };

  const reply = async (ws: Socket, agentId: string) => {
    const agent = FAKE_AGENTS.find((a) => a.id === agentId);
    if (!agent) return;
    if (agent.noAi) {
      send(ws, { type: "failed", agentId, title: "Sem IA", text: "Ainda não consigo responder: não tenho uma IA conectada." });
      send(ws, { type: "agent", agentId, state: "idle" });
      return;
    }
    send(ws, { type: "heard", agentId, text: FAKE_HEARD });
    send(ws, { type: "agent", agentId, state: "thinking" });
    await Bun.sleep(300);
    const audio = tone();
    send(ws, { type: "reply", agentId, kind: "reply", text: FAKE_REPLY, audio: audio.byteLength, rate: 16000 });
    for (let i = 0; i < audio.byteLength; i += 4096) ws.send(audio.subarray(i, i + 4096));
    send(ws, { type: "reply.end", agentId });
    send(ws, { type: "agent", agentId, state: "idle" });
  };

  // Na ligação, a resposta vem em fluxo (audio: -1), 100 ms de cada vez, como o servidor de verdade manda o TTS;
  // talk.interrupt para no meio.
  const callReply = async (ws: Socket, agentId: string, talkBytes: number) => {
    send(ws, { type: "heard", agentId, text: FAKE_HEARD });
    send(ws, { type: "agent", agentId, state: "thinking" });
    callLog.push({ type: "turn", talkBytes });
    const speaking = new AbortController();
    ws.data.speaking = speaking;
    await Bun.sleep(300);
    if (speaking.signal.aborted || ws.data.call !== agentId) return;
    const goodbye = hangupNext;
    hangupNext = false;
    const ms = goodbye ? 1200 : 3000;
    const text = goodbye ? FAKE_GOODBYE : FAKE_CALL_REPLY;
    send(ws, { type: "reply", agentId, kind: "reply", text, audio: -1, estMs: ms, rate: 16000 });
    const chunk = new Int16Array(1600);
    for (let at = 0; at < ms && !speaking.signal.aborted; at += 100) {
      for (let i = 0; i < chunk.length; i++) chunk[i] = Math.round(3000 * Math.sin((2 * Math.PI * 330 * (at * 16 + i)) / 16000));
      ws.send(new Uint8Array(chunk.buffer.slice(0)));
      await Bun.sleep(100);
    }
    send(ws, { type: "reply.end", agentId });
    send(ws, { type: "agent", agentId, state: "idle" });
    if (ws.data.speaking === speaking) ws.data.speaking = undefined;
    if (goodbye && !speaking.signal.aborted) {
      callLog.push({ type: "goodbye" });
      ws.data.hangingUp = setTimeout(() => {
        ws.data.hangingUp = undefined;
        if (ws.data.call !== agentId) return;
        callLog.push({ type: "hangup" });
        send(ws, { type: "call.end", agentId, by: "agent", text: "" });
        ws.data.call = undefined;
      }, HANG_UP_GRACE_MS);
    }
  };

  const server = Bun.serve<Socket["data"]>({
    port,
    hostname: "127.0.0.1",
    async fetch(req, srv) {
      const url = new URL(req.url);
      const body = async () => (await req.json().catch(() => ({}))) as Record<string, string>;
      switch (`${req.method} ${url.pathname}`) {
        case "GET /api/gadgets/connect":
          if (Date.now() < offlineUntil) return new Response(null, { status: 503 });
          return srv.upgrade(req, { data: { talkBytes: 0 } }) ? undefined : new Response(null, { status: 400 });
        case "POST /api/gadgets/pair": {
          const b = await body();
          const deviceCode = crypto.randomUUID();
          const userCode = `T${String(++seq).padStart(5, "0")}`;
          pairs.set(deviceCode, { userCode, approved: false, board: url.searchParams.get("board") ?? "", model: b.model ?? "" });
          return Response.json({
            deviceCode,
            userCode,
            verificationUrl: `http://127.0.0.1:${port}/g/${userCode}`,
            expiresIn: 600,
            interval: 1,
          });
        }
        case "POST /api/gadgets/pair/ask": {
          const pair = pairs.get((await body()).deviceCode ?? "");
          if (!pair) return Response.json({ error: "gadget.code_not_found" }, { status: 404 });
          if (!pair.asked && waiting) {
            pair.asked = waiting;
            waiting = null;  // a janela atende um pedido
          }
          return Response.json({ asked: pair.asked ?? null });
        }
        case "POST /api/gadgets/pair/token": {
          const deviceCode = (await body()).deviceCode ?? "";
          const pair = pairs.get(deviceCode);
          if (!pair) return Response.json({ error: "expired_token" }, { status: 400 });
          if (!pair.approved) return Response.json({ error: "authorization_pending" }, { status: 400 });
          pairs.delete(deviceCode);
          const token = `agg_fake_${crypto.randomUUID()}`;
          tokens.set(token, { board: "", firmware: "", gadgetId: crypto.randomUUID() });
          return Response.json({ token, org: { id: "00000000-0000-4000-8000-0000000000aa", name: "Workspace de teste" } });
        }
        case "GET /api/gadgets/firmware": {
          if (!tokens.has(tokenOf(req))) return new Response(null, { status: 401 });
          const board = url.searchParams.get("board") ?? "";
          if (!firmware || firmware.board !== board) return new Response(null, { status: 204 });
          const sha256 = createHash("sha256").update(firmware.bytes).digest("hex");
          return Response.json({ version: firmware.version, size: firmware.bytes.byteLength, sha256, notes: "Teste" });
        }
        case "GET /api/gadgets/firmware/file":
          if (!tokens.has(tokenOf(req))) return new Response(null, { status: 401 });
          if (!firmware || firmware.board !== url.searchParams.get("board")) return new Response(null, { status: 404 });
          return new Response(firmware.bytes);
        case "POST /_fake/approve": {
          const { userCode } = await body();
          const pair = [...pairs.values()].find((p) => p.userCode === userCode);
          if (!pair) return new Response("código desconhecido", { status: 404 });
          pair.approved = true;
          return Response.json({ ok: true });
        }
        case "POST /_fake/wait": {
          waiting = "Ana";
          return Response.json({ ok: true });
        }
        case "POST /_fake/update": {
          // Uma imagem "nova" para a placa pedida: só o que o Charm confere (o nome da placa dentro, o tamanho e o
          // SHA-256). A tela do Charm nunca a executa no simulador.
          const { version, board } = await body();
          const filler = new Uint8Array(64 * 1024).map((_, i) => (i * 31) & 255);
          const tag = new TextEncoder().encode(`AGBOARD=${board}\0`);
          firmware = { version, board, bytes: new Uint8Array([...filler, ...tag, ...filler]) };
          for (const ws of sockets) send(ws, { type: "update", version });
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/offer": {
          // O aviso de versão nova que o servidor de verdade manda ao conectar e quando sai uma release.
          const { version, important } = await body();
          for (const ws of sockets) send(ws, { type: "offer", version, notes: "Teste", important: !!important });
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/say": {
          // O que o servidor de verdade manda quando o agente fala sem a pessoa pedir agora: uma figurinha (`sticker` é o
          // humor, e o texto o que a acompanha), uma resposta só de texto ou o aviso de que não conseguiu responder.
          const { agentId, sticker, text, failed } = (await req.json().catch(() => ({}))) as Record<string, any>;
          for (const ws of sockets) {
            if (failed) send(ws, { type: "failed", agentId, title: "Não respondeu", text: text ?? "O modelo não respondeu." });
            else {
              send(ws, { type: "reply", agentId, kind: "reply", text: text ?? "Mandou uma figurinha", audio: 0, rate: 16000, ...(sticker ? { sticker } : {}) });
              send(ws, { type: "reply.end", agentId });
            }
          }
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/done": {
          const { agentId } = await body();
          for (const ws of sockets) {
            send(ws, { type: "agent", agentId, state: "thinking" });
            send(ws, { type: "agent", agentId, state: "idle" });
          }
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/ask": {
          // Um agente que pergunta (com voz) e um pedido de aprovação, como o servidor manda sem ninguém falar.
          const { agentId, decision } = await body();
          const id = agentId ?? FAKE_AGENTS[0].id;
          for (const ws of sockets) {
            if (decision) send(ws, { type: "decision", agentId: id, id: `d${++seq}`, title: "Enviar o relatório?", yes: "Enviar", no: "Agora não", detail: "Vai para a equipe." });
            else ask(ws, id);
          }
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/decision": {
          // Um pedido qualquer do contrato (decisions2), como o servidor de verdade o manda.
          const frame = (await req.json().catch(() => ({}))) as Record<string, unknown>;
          const out = { type: "decision", agentId: FAKE_AGENTS[0].id, id: `d${++seq}`, yes: "Sim", no: "Não", ...frame };
          for (const ws of sockets) send(ws, out);
          return Response.json({ ok: true, id: out.id, sockets: sockets.size });
        }
        case "POST /_fake/find": {
          // "Encontrar dispositivo" no app: o Charm toca até alguém parar (o limite é o que o servidor de verdade manda).
          const { who, seconds } = (await req.json().catch(() => ({}))) as { who?: string; seconds?: number };
          for (const ws of sockets) send(ws, { type: "find", who: who ?? "", seconds: seconds ?? 120 });
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/find-stop": {
          for (const ws of sockets) send(ws, { type: "find.stop" });
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/note-refuse": {
          const { message } = (await req.json().catch(() => ({}))) as { message?: string };
          noteRefusal = message ?? "Não deu para anotar agora.";
          return Response.json({ ok: true });
        }
        case "POST /_fake/reminder": {
          const f = (await req.json().catch(() => ({}))) as Record<string, unknown>;
          if (f.op === "set") {
            const { op: _, ...r } = f;
            reminders.set(String(f.id), { agentId: FAKE_AGENTS[0].id, agentName: FAKE_AGENTS[0].name, ...r });
            for (const ws of sockets) send(ws, { type: "reminder", op: "set", ...reminders.get(String(f.id)) });
          } else if (f.op === "cancel") {
            reminders.delete(String(f.id));
            for (const ws of sockets) send(ws, { type: "reminder", op: "cancel", id: f.id });
          } else if (f.op === "sync") {
            const keep = new Set((f.ids as string[]) ?? []);
            for (const id of [...reminders.keys()]) if (!keep.has(id)) reminders.delete(id);
            for (const ws of sockets) send(ws, { type: "reminder", op: "sync", ids: [...keep] });
          }
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/view": {
          const { frame } = (await req.json().catch(() => ({}))) as { frame?: Record<string, unknown> };
          const id = String(frame?.id ?? `view-${++viewSeq}`);
          const view = { agentId: FAKE_AGENTS[0].id, agentName: FAKE_AGENTS[0].name, ...frame, type: "view", id };
          views.set(id, view);
          closedViews.delete(id);
          let shown = 0;
          for (const ws of sockets)
            if (ws.data.views) {
              send(ws, view);
              shown++;
            }
          return Response.json({ ok: true, id, shown });
        }
        case "POST /_fake/view-close": {
          const { id } = (await req.json().catch(() => ({}))) as { id?: string };
          views.delete(id ?? "");
          closedViews.add(id ?? "");
          for (const ws of sockets) if (ws.data.views) send(ws, { type: "view.close", id });
          return Response.json({ ok: true });
        }
        case "POST /_fake/status": {
          const { agentId, text } = (await req.json().catch(() => ({}))) as { agentId?: string; text?: string };
          for (const ws of sockets) send(ws, { type: "status", agentId: agentId ?? FAKE_AGENTS[0].id, text: text ?? "" });
          return Response.json({ ok: true, sockets: sockets.size });
        }
        case "POST /_fake/call": {
          calls = ((await req.json().catch(() => ({}))) as { on?: boolean }).on !== false;
          return Response.json({ ok: true });
        }
        case "POST /_fake/hangup-next": {
          hangupNext = true;
          return Response.json({ ok: true });
        }
        case "POST /_fake/call-end": {
          const { text } = (await req.json().catch(() => ({}))) as { text?: string };
          for (const ws of sockets)
            if (ws.data.call) {
              send(ws, { type: "call.end", agentId: ws.data.call, by: "agent", text: text ?? "" });
              ws.data.call = undefined;
            }
          return Response.json({ ok: true });
        }
        case "POST /_fake/avisos": {
          avisos = ((await req.json().catch(() => ({}))) as { on?: boolean }).on !== false;
          return Response.json({ ok: true });
        }
        case "POST /_fake/notice": {
          // Um aviso de um agente (a ferramenta charm_notify): {text, urgent?, agentId?}.
          const f = (await req.json().catch(() => ({}))) as { text?: string; urgent?: boolean; agentId?: string };
          const frame = {
            type: "notice",
            id: `n${++seq}`,
            agentId: f.agentId ?? FAKE_AGENTS[0].id,
            text: f.text ?? "Um aviso",
            urgent: !!f.urgent,
            at: Math.floor(Date.now() / 1000),
          };
          for (const ws of sockets) send(ws, frame);
          return Response.json({ ok: true, id: frame.id, sockets: sockets.size });
        }
        case "POST /_fake/tz": {
          tz = ((await req.json().catch(() => ({}))) as { tz?: typeof tz }).tz ?? null;
          return Response.json({ ok: true });
        }
        case "POST /_fake/offline": {
          offlineUntil = Date.now() + Number((await body()).ms ?? 20000);
          for (const ws of sockets) ws.close();
          return Response.json({ ok: true });
        }
        case "POST /_fake/rec-refuse": {
          recRefusal = (await body()).why ?? "Recusada";
          // Uma gravação aberta é recusada já (o que o servidor de verdade faz no próximo pedaço).
          const open = recs.findLast((r) => r.type === "rec.start");
          const ended = open && recs.some((r) => r.type === "rec.stop" && r.id === open.id);
          if (open && !ended) {
            for (const ws of sockets) send(ws, { type: "rec.state", id: open.id, state: "refused", why: recRefusal });
            recRefusal = null;
          }
          return Response.json({ ok: true });
        }
        case "GET /_fake/state":
          return Response.json({
            pairs: pairs.size,
            charms: tokens.size,
            online: sockets.size,
            features,
            calls: callLog,
            finds,
            decides,
            answers,
            reminders: [...reminders.values()],
            talks,
            recs,
            segments,
            views: [...views.values()],
            viewDones,
            prefs,
            seen,
            events,
          });
      }
      return new Response("não existe no servidor de teste", { status: 404 });
    },
    websocket: {
      open(ws) {
        sockets.add(ws as unknown as Socket);
      },
      close(ws) {
        sockets.delete(ws as unknown as Socket);
      },
      message(raw, message) {
        const ws = raw as unknown as Socket;
        if (typeof message !== "string") {
          ws.data.talkBytes += message.byteLength;
          return;
        }
        const f = JSON.parse(message) as Record<string, string>;
        if (f.type === "hello") {
          if (!tokens.has(f.token ?? "")) {
            send(ws, { type: "error", code: "unauthorized", message: "Charm desconhecido" });
            return;
          }
          ws.data.token = f.token;
          features = (f as unknown as { features?: string[] }).features ?? [];
          send(ws, {
            type: "ready",
            person: "Pessoa de teste",
            org: "Workspace de teste",
            agents: FAKE_AGENTS,
            listen: ["opus"],
            // Como o servidor de verdade: as anotações dos apps do Charm (`note`) e os lembretes, e o fuso da pessoa.
            features: [
              ...(tz ? ["note", "reminder", "views"] : ["note"]),
              ...(calls ? ["call"] : []),
              ...["shortcuts", "queue", "rec"].filter((x) => features.includes(x)),
              ...(avisos ? ["notices", "focus", "places"] : []),
            ],
            ...(tz ? { tz } : {}),
            ...(features.includes("shortcuts") ? { shortcuts: FAKE_SHORTCUTS } : {}),
          });
          if (tz && features.includes("reminder")) remindersTo(ws);
          // As telas: só um Charm que as sabe; as fechadas enquanto ele estava fora saem dele ao conectar.
          ws.data.views = Boolean(tz) && features.includes("views");
          if (ws.data.views) for (const id of closedViews) send(ws, { type: "view.close", id });
        } else if (f.type === "select") ws.data.agentId = f.agentId;
        else if (f.type === "call.start") {
          // Como o servidor de verdade: atende quem tem IA; quem não tem encerra com o motivo.
          callLog.push(f);
          const agent = FAKE_AGENTS.find((a) => a.id === f.agentId);
          if (!calls || !agent || agent.noAi) {
            send(ws, { type: "call.end", agentId: f.agentId, by: "server", text: agent?.noAi ? "Sem IA · conecte uma no app" : "Não atendo ligações" });
          } else {
            ws.data.call = f.agentId;
            setTimeout(() => {
              if (ws.data.call === f.agentId) send(ws, { type: "call.ready", agentId: f.agentId });
            }, 900);
          }
        } else if (f.type === "call.end" || f.type === "talk.interrupt") {
          callLog.push(f);
          ws.data.speaking?.abort();
          clearTimeout(ws.data.hangingUp);
          ws.data.hangingUp = undefined;
          if (f.type === "call.end") ws.data.call = undefined;
        } else if (f.type === "talk.start") {
          ws.data.talkBytes = 0;
          ws.data.talk = f;
          // A pessoa voltou a falar na espera da despedida: a ligação continua.
          if (ws.data.hangingUp) {
            clearTimeout(ws.data.hangingUp);
            ws.data.hangingUp = undefined;
            callLog.push({ type: "hangup-canceled" });
          }
          if ((f as unknown as { call?: boolean }).call) callLog.push(f);
        } else if (f.type === "talk.end" && ws.data.talk?.rec) {
          // Um pedaço do gravador: guardado (uma vez) e reconhecido; nada vira mensagem.
          const t = ws.data.talk as { rec: string; seq: number };
          if (!segments.some((x) => x.rec === t.rec && x.seq === t.seq))
            segments.push({ rec: t.rec, seq: t.seq, bytes: ws.data.talkBytes });
          send(ws, { type: "sent", rec: t.rec, seq: t.seq });
          ws.data.talk = undefined;
        } else if (f.type === "talk.end" && ws.data.talk?.queued && ws.data.agentId) {
          // Uma fala guardada sem internet: entra uma vez, e a resposta vem só em texto (como o servidor de verdade).
          const t = ws.data.talk as { id: string };
          const fresh = !talks.some((x) => x.queued && x.id === t.id);
          talks.push({ ...ws.data.talk, agentId: ws.data.agentId, bytes: ws.data.talkBytes });
          send(ws, { type: "sent", agentId: ws.data.agentId, id: t.id });
          ws.data.talk = undefined;
          if (fresh) {
            send(ws, { type: "reply", agentId: ws.data.agentId, kind: "reply", text: "Anotei o que você disse sem internet.", audio: 0, rate: 16000 });
            send(ws, { type: "reply.end", agentId: ws.data.agentId });
          }
        } else if (f.type.startsWith("rec.")) {
          recs.push(f);
          if (f.type === "rec.start" && recRefusal) {
            send(ws, { type: "rec.state", id: f.id, state: "refused", why: recRefusal });
            recRefusal = null;
          } else if (f.type === "rec.stop") {
            send(ws, { type: "rec.state", id: f.id, state: "ended" });
            setTimeout(() => send(ws, { type: "rec.done", id: f.id, ...FAKE_MINUTES }), 1500);
          } else {
            send(ws, { type: "rec.state", id: f.id, state: f.type === "rec.pause" ? "paused" : "live" });
          }
        } else if (f.type === "talk.end" && ws.data.call) {
          send(ws, { type: "sent", agentId: ws.data.call });
          void callReply(ws, ws.data.call, ws.data.talkBytes);
        } else if (f.type === "talk.end" && ws.data.agentId) {
          talks.push({ ...ws.data.talk, agentId: ws.data.agentId, bytes: ws.data.talkBytes });
          ws.data.talk = undefined;
          send(ws, { type: "sent", agentId: ws.data.agentId });
          void reply(ws, ws.data.agentId);
        } else if (f.type === "decide") {
          decides.push(f);
          send(ws, { type: "decided", id: f.id, ok: true, text: "" });
        } else if (f.type === "note" && f.agentId && noteRefusal) {
          // Recusada, como o servidor de verdade faz (texto vazio ou longo, sem permissão): na tela de falha do agente,
          // com o motivo inteiro.
          send(ws, { type: "failed", agentId: f.agentId, title: "Não anotei", text: noteRefusal, code: "note_refused" });
          noteRefusal = null;
        } else if (f.type === "note" && f.agentId) {
          // Uma anotação de um app do Charm (o tempo do cronômetro): entra na conversa como uma mensagem escrita, e o
          // agente responde a ela como a qualquer outra.
          send(ws, { type: "sent", agentId: f.agentId });
          send(ws, { type: "reply", agentId: f.agentId, kind: "reply", text: `Anotei: ${f.text}`, audio: 0, rate: 16000 });
          send(ws, { type: "reply.end", agentId: f.agentId });
        } else if (f.type === "reminder.answer") {
          // Como o servidor de verdade: Ok fecha (e o Charm ouve o cancelamento), adiar muda a hora, o perdido fica
          // aberto com o motivo; de volta ao Charm, como confirmação.
          answers.push(f);
          const r = reminders.get(f.id ?? "");
          if (!r || f.answer === "ok") {
            reminders.delete(f.id ?? "");
            send(ws, { type: "reminder", op: "cancel", id: f.id });
          } else {
            if (f.answer === "snooze") {
              r.at = f.at;
              delete r.missed;
            } else r.missed = f.why ?? "unanswered";
            send(ws, { type: "reminder", op: "set", ...r });
          }
        } else if (f.type === "view.done") {
          // Como o servidor de verdade: aplica o que a pessoa mudou (valores absolutos), manda a tela de volta como
          // confirmação e a nota entra na conversa (aqui, só o `sent`).
          viewDones.push(f);
          const view = views.get(f.id ?? "");
          if (view) {
            const done = f as unknown as { changes?: { item: string; done: boolean }[]; step?: number };
            for (const c of done.changes ?? []) {
              const item = (view.items as { id: string; done: boolean }[] | undefined)?.find((i) => i.id === c.item);
              if (item) item.done = c.done;
            }
            if (typeof done.step === "number") view.current = done.step;
            send(ws, view);
            send(ws, { type: "sent", agentId: view.agentId });
          }
        } else if (f.type === "prefs") prefs = f;
        else if (f.type === "notice.seen") seen.push(f.id ?? "");
        else if (f.type === "event") events.push(f);
        else if (f.type === "find.status") finds.push({ state: f.state ?? "", by: f.by });
        else if (f.type === "ping") send(ws, { type: "pong" });
      },
    },
  });
  return server;
}

if (import.meta.main) {
  const i = process.argv.indexOf("--port");
  const port = i > 0 ? Number(process.argv[i + 1]) : 3390;
  startFakeServer(port);
  console.log(`servidor de teste em http://127.0.0.1:${port}`);
}
