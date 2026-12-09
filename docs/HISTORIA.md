# Como o gadget foi feito: decisões, números e lições

Este documento registra o que foi construído, por quê, e o que cada mudança rendeu em números. Serve de base para
separar o firmware num repositório aberto: tudo o que está aqui deve ir junto.

## 1. O que é

Um gadget de voz de bolso para falar com **qualquer agente** de um workspace agentes.chat. Você escolhe o agente
deslizando a tela, segura para falar, solta, e a resposta volta falada e escrita. A voz vai direto para a sua conversa
com aquele agente (sem um agente intermediário, o que economiza tokens). Funciona com o agentes.chat Cloud ou com um
servidor self-hosted.

Princípios que guiaram tudo:
- **O aparelho é fino.** Fala vira texto no servidor (o mesmo motor que o app usa); texto vira voz no servidor; o
  modelo roda no servidor. O gadget grava, mostra, toca e decide.
- **Tudo aparece na tela, com o motivo e como resolver.** Nenhum estado preso, nenhum bipe sem significado.
- **Atualização sempre manual**, com rollback automático como rede de segurança.
- **Prototipar no laboratório primeiro**, testando no aparelho a cada passo.

## 2. Arquitetura

```
 gadget (ESP32-S3)                                servidor agentes.chat
 ─────────────────                                ─────────────────────
 botões, touch ──┐                                /api/gadgets/connect (WebSocket, token agg_)
 microfones ─────┤  WebSocket: JSON + binário     ├─ voz → arquivo WAV → STT do servidor → DM com o agente
 tela, rosto ◀───┤ ◀────────────────────────────▶ ├─ eventos da DM → pensando, status, resposta, pedidos
 alto-falante ◀──┤                                ├─ resposta → TTS em fluxo → Opus 24 kbps → gadget
 Wi-Fi, OTA ─────┘                                └─ /api/gadgets/firmware (OTA manual, SHA-256)
```

Firmware (C, ESP-IDF 6.1), um módulo por assunto:

| Módulo | O quê |
|---|---|
| `main.c` | estados, telas, entrada (botões e gestos), fluxo da conversa, energia |
| `link.c` | WebSocket com o servidor, protocolo, fala em fluxo e Opus |
| `audio.c` | codecs, gravação, tocador (buffer inteiro ou em fluxo), liga/desliga sob demanda |
| `display.c`, `ui.c`, `agent.c`, `font.c` | painel, telas, o rosto animado do agente, fonte Onest |
| `wifi.c`, `portal.c` | até 5 redes, assistente no celular (rede própria + portal cativo) |
| `power.c` | bateria (ADC), carregador, USB |
| `update.c` | OTA manual com SHA-256 e rollback |
| `touch.c`, `buttons.c` | gestos do CST816, botões com debounce |
| `settings.c`, `server.c`, `config.c` | Ajustes, pareamento, endereço do servidor (NVS) |

No servidor: `apps/server/src/realtime/gadgets.ts` (o protocolo, documentado no topo do arquivo),
`apps/server/src/routes/gadgets.ts` (pareamento e firmware), `packages/adapters/src/voice-out.ts` (TTS) e
`packages/adapters/src/opus.ts` (Opus).

## 3. Desempenho da voz

O caminho de uma pergunta: **voz → texto (~0,8 s) → o agente pensa (3 a 30 s) → voz da resposta → gadget.**

O que se podia ganhar estava na última etapa.

| Etapa | Antes (0.11) | Depois (0.13) |
|---|---|---|
| Gerar a voz de 680 caracteres (45 s de fala), Gemini | 6,8 s, tudo de uma vez | primeiro pedaço em ~0,5 s, o resto ~7× mais rápido que a fala |
| Enviar ao gadget | 1,4 MB (PCM 16 kHz) antes da 1ª palavra | toca enquanto chega |
| Tamanho de 12,7 s de fala | 395 KB | **34 KB** (Opus 22 kbps) |
| Texto na tela | depois da voz pronta | na hora |

Como:
1. **TTS em fluxo.** Cada provedor ganhou `stream()`: Gemini por `streamGenerateContent?alt=sse` (PCM 24 kHz em
   pedaços), ElevenLabs pelo `/stream`, OpenAI pelo corpo da resposta. Um reamostrador com estado (24 → 16 kHz)
   aceita pedaços que terminam no meio de uma amostra.
2. **Tocador em fluxo.** Um buffer que cresce na PSRAM, escrito pela conexão e lido pelo tocador sob uma trava, com
   contagem de referências (quem escreve e quem toca). Meio segundo guardado antes de começar, para não engasgar.
3. **Opus 24 kbps**, pacotes de 40 ms (a escolha do Hermes Gadget SDK). Servidor: libopus do sistema por `bun:ffi`,
   opcional. Firmware: libopus da Xiph em ponto fixo, decodificando na tarefa do WebSocket (pilha de 16 KB).
4. **Volume** (0.2): a curva padrão deixava 70% em ~−15 dB; agora é perceptual, 100% = DAC em 0 dB. A gravação ganha
   reforço automático de 5 a 12× com limitador, e o clique do botão é cortado.

## 4. Bateria

Medido pelo próprio gadget, que manda a cada minuto CPU, quadros, tempo de desenho, tela, Wi-Fi e cochilo.

| Situação | 0.10 | 0.11 |
|---|---|---|
| CPU com a tela acesa (2 núcleos) | 20–25%, sempre a 240 MHz | 13–17%, 80 MHz entre quadros |
| Tempo por quadro | 57–72 ms (tela inteira) | 39–56 ms (só o agente) |
| Tela apagada, na bateria | chip acordado o tempo todo | **cochilando**: CPU 1%, 0 s acordado por minuto |
| Codecs e amplificador | ligados sempre | desligados 3 s depois do último som |
| Painel da tela apagada | ligado (só a luz apagava) | dormindo |

O que foi feito, como no Hermes Gadget SDK:
- `CONFIG_PM_ENABLE`, tickless idle, `esp_pm_configure` 80–240 MHz com light sleep; um lock "acordado" que só é
  solto para cochilar (bateria, tela apagada, sem conversa), e um lock de frequência máxima só para desenhar,
  gravar e tocar.
- Pinos que não podem mudar no sono (trava de energia, tela, amplificador, I2C, touch) presos com
  `gpio_sleep_sel_dis`; botões acordam o chip em nível baixo.
- Relógio lento interno de 8 MHz/256 (desvia menos que o RC de 150 kHz) para o Wi-Fi acordar no beacon certo.
- Wi-Fi: nenhuma economia na conversa, mínima com a tela acesa, máxima (listen interval ~300 ms) cochilando. O
  servidor continua alcançando o gadget dormindo.
- Áudio sob demanda: fechar os codecs desliga também o I2S, que sozinho prendia o chip a 240 MHz.
- Tela: envio parcial (só as linhas do agente), 10/7 quadros por segundo, painel ST7789 dormindo, escurecer antes
  de apagar, nada enviado ao painel enquanto dorme.
- **Menos motivos para acordar:** o servidor só manda ao gadget o que vem de conversas feitas por ele. Conversar
  pelo app não acorda o gadget no bolso.
- Opus reduz em ~12× o tempo de rádio por resposta.

## 5. Conversa, agentes e decisões

- **Pareamento por QR**: código na tela, página no celular para comparar e aceitar, token `agg_` entregue uma vez.
- **Qualquer agente**: o gadget recebe a lista e a aparência de cada um; o servidor acompanha as DMs de todos, cada
  evento diz de qual agente é, e a resposta de um nunca aparece no rosto de outro.
- **Só conversas do gadget falam no gadget** (`meta.via.gadgetId` na última mensagem da pessoa).
- **Uma só voz**: notas internas, perguntas entre agentes e respostas para o colega (`notice`, `consultation`,
  `toAgent`) não chegam ao gadget.
- **Pedidos que esperam a pessoa** viram tela de decisão: aprovações de ferramenta (`decideApproval`, com o mesmo
  título em português do app), agentes e equipes propostos. Sim, não, ou a sua voz no lugar.
- **Cancelar** uma fala antes de enviar; **última conversa** com um toque; **só texto** para quem não quer voz.

## 6. Defeitos que valem a lição

| Versão | Sintoma | Causa | Lição |
|---|---|---|---|
| 0.4 | "Conectando…" eterno, reinícios | pilha da tarefa principal pequena demais para a lista de agentes | medir pilha; nada grande na pilha |
| 0.8 | Wi-Fi preso em "procurando" | conectar sem desconectar antes ("sta is connected") | sempre desconectar e esperar antes de trocar de rede |
| 0.12 | reinício no fim de cada fala | uso depois de liberar: a cópia do evento soltava a fala que tocava | posse explícita de cada buffer, contagem de referências |
| 0.14 | tela de aprovação congelada, nem PWR desligava | o trecho do toque fazia `continue` sem gesto e descartava o botão já lido | uma tela modal nunca pode engolir o PWR; testar toda tela nova com os três botões |
| 0.14 | toque morto depois de gravar pelo cabo | o chip do toque não é resetado com o ESP32 e ficou dormindo | resetar cada periférico no boot; vigiar e recuperar sozinho |
| 0.12 | fala do colega e avisos em inglês no gadget | mensagens internas da DM tratadas como resposta | filtrar pelo que o app mostra, não pelo autor |
| 0.15 | binário errado publicado como 0.15.2 | a compilação falhou, mas o `| tail` escondeu o erro e a cópia seguiu | `set -o pipefail` em todo script que compila e publica |

## 7. Ferramentas de diagnóstico

- O gadget manda `stats` a cada minuto, só números: `mv, pct, chg, usb, rssi, cpu, fps, frameMs, screen, awakeS,
  upS, heap, wDrops, wReason, wsDrops, dozeS, sentFps, frameUs`. O servidor registra como "gadget stats".
- O servidor registra cada voz: `chars, format, firstMs, totalMs, audioMs, kbytes, kbps`.
- `upS` distingue reinício de queda de rede; `wReason` traz o motivo do roteador.

## 8. Próximos passos

- **Simulador**, como o do Hermes: um núcleo portátil (protocolo, estados, telas, gestos) compilado igual para o
  ESP32 e para o computador, seis interfaces de hardware (tela, microfone, alto-falante, rede, armazenamento,
  sistema) e perfis por tamanho de tela. Abre caminho para dezenas de placas.
- Feitos na 0.15.2: botão "Atualizar" no app, firmware confirmado só depois de conectar, voz em Configurações.
- Firmware assinado (adiado) e voz por agente.
- Lateral 3D da animação do app, só se o custo continuar abaixo do de hoje.
- Repositório próprio, aberto, separando a camada da placa da camada do servidor.
