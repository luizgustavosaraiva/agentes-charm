# Caminho da voz (auditoria de 2026-12-08)

Regra: **o agentes.chat processa tudo; o Charm só grava, mostra e toca.**

## Ligação (0.25.0)

O Charm decide onde cortar a fala, não o que foi dito. `core/vad.c` mede a energia a cada 20 ms, aprende o
ruído nos primeiros 200 ms e pede 60 ms seguidos acima do limiar para abrir um turno. `core/call.c` guarda
até 300 ms anteriores à detecção para não cortar a primeira sílaba. Fecha depois de 700 ms de silêncio, descarta
sons com menos de 240 ms de voz e limita cada fala a 30 s. Silenciar durante a fala cancela o turno em curso.

Por padrão o microfone fecha enquanto o agente pensa ou fala. Depois de tocar o último áudio, espera 300 ms e
descarta os primeiros 100 ms da leitura para não reenviar o fim da resposta. No primeiro segundo depois de reabrir, o
VAD pede a fala clara (o limiar de interromper: 100 ms, 14 dB acima do fundo). Assim o codec que acabou de religar e o
resto da voz do agente na sala não abrem um turno sozinhos; isso pesava na Waveshare, que não tem a referência do eco.

O modo experimental (interromper falando) usa só o AEC do esp-sr e o mesmo limiar exigente durante toda a fala do
agente. A referência é o canal direito do ES8311 na muma. A Waveshare fica sem ela desde a 0.25.1: o MIC3 do ES7210
só chega em TDM, e o TDM na entrada estragava o relógio do I2S. O simulador não reproduz o acoplamento acústico da placa.

## O que cada lado faz

| Etapa | Onde | Como |
|---|---|---|
| Gravar enquanto segura | Charm | PCM 16 kHz mono, 16 bits, na memória |
| Enviar a fala | Charm → servidor | WebSocket: `talk.start`, blocos binários, `talk.end` |
| Guardar e transcrever | servidor | `acceptVoiceClip` → WAV no armazenamento → job `voice.transcribe` na fila do Postgres → cadeia de motores do workspace (`speech-settings.ts`) |
| Postar e decidir quem responde | servidor | `postPersonMessage` com `meta.voice` e `via: Charm`; execução normal do agente |
| Falar a resposta | servidor | `voiceOut.speak` (provedor dos Ajustes), em pedaços, codificados em Opus a 16 kHz |
| Tocar | Charm | decodifica Opus e toca; o texto chega antes, na tela |
| Avisos (sem IA, plano só do dono, falha) | servidor | frases do próprio agentes.chat (`chat.body.no_ai_*`, `audience.plan.*`, `routines.code.*`); o Charm só mostra |

O Charm não transcreve, não escolhe agente, não guarda chave de provedor nem sintetiza voz. Nenhuma chave sai do
servidor.

## Tempos medidos no lab (Wi-Fi de casa, transcrição local)

- Transcrição: 0,7 a 0,9 s para falas de 1,4 a 3 s (9 falas).
- Agente: 2,5 s (Claude Code, resposta curta) a 8 s (Lodi, modelo).
- Voz: primeira sílaba pronta 0,8 s depois da resposta escrita; 3,9 s de áudio em 11 KB (23 kbps).

## Onde vai a espera (2026-12-10, lab local, Wi-Fi de casa, Claude Code Sonnet, voz local)

Medida pelo simulador (`bun sim/test.ts ... --only pair,talk` imprime a linha "espera após soltar o BOOT"), em ms
desde que o BOOT foi solto. Fala de 5,7 s, resposta de uma palavra, 5 execuções:

| Marco | Faixa | O que há nele |
|---|---|---|
| `talk.end` enviado | +35 a +50 | codificar e subir (no simulador o Opus é instantâneo: na placa é medido, ver abaixo) |
| `heard` (palavras de volta) | +860 a +960 | fila do job, leitura do áudio, transcrição local |
| agente pensando | junto do `heard` | a mensagem já abriu a execução, sem roteador (DM) |
| texto da resposta | +2 500 a +5 500 | modelo; a execução fria do Claude Code custa até 3 s a mais que a quente |
| 1º áudio tocando | texto +650 a +700 | síntese em fluxo (0,5 s) e meio segundo de reserva no tocador |

No servidor, cada etapa tem a sua linha de log: `voice transcribed` (fila, leitura, transcrição, postagem),
`gadget turn` (tudo desde a soltura do botão até a voz) e `gadget voice` (primeiro pedaço da síntese).
Na placa, as estatísticas do minuto trazem a última conversa: `tSent` (codificou e subiu), `tHeard`, `tText` e
`tPlay` (primeiro som no alto-falante), todos em ms desde a soltura do botão (-1: ainda não houve).

## Achados

1. **A subida da fala não era comprimida** (resolvido na 0.17.2). Antes, PCM cru: 256 kbps, cerca de 96 KB numa
   fala de 3 s. Agora o Charm codifica em Opus (40 ms, 24 kbps) e o servidor decodifica para WAV antes de transcrever:
   cerca de 9 KB na mesma fala. Um servidor sem libopus não anuncia `listen:["opus"]` e continua recebendo PCM.
   Medido no aparelho: 4 a 10 KB por fala de 1,3 a 3,6 s, transcrição em 0,7 a 1,0 s (igual ao PCM), inclusive com
   sussurro. Se a transcrição piorar, subir a fala para 32 kbps (`OPUS_SET_BITRATE` em `link.c`).
2. **A fila de transcrição** passa pelo job do Postgres. No lab o atraso é pequeno; na VPS, medir o tempo entre o
   `talk.end` e o início do job.
3. **Recusa antes da fila:** uma fala para um agente que não vai responder (plano só do dono) agora é recusada no
   servidor antes de virar mensagem, com o motivo na tela. Sem IA ou com falha, o aviso vem do `run.finished`.

## Próximo passo

Medir as mesmas etapas na VPS de teste (tópico 0), no Wi-Fi e no 5G, e decidir o achado 1 com esses números.
