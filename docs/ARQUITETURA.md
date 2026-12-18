# Arquitetura do firmware

O Charm é **um núcleo e várias portas**. O núcleo é o aparelho: telas, gestos, conversa com o agentes.chat, fala,
pareamento, atualização. A porta é o que muda de um aparelho para outro: o driver da tela, o codec de áudio, o rádio,
a memória flash. O mesmo núcleo roda nas placas ESP32-S3 e no Charm virtual do computador (`sim/`).

## Protocolo da ligação

1. `hello` leva `stream:true` e `call` em `features`. Só com `call` em `ready.features` o Charm oferece ligar.
2. `call.start {agentId}` recebe `call.ready {agentId}` ou `call.end {agentId, by, text}` com o motivo.
3. Cada `talk.start {call:true, format:"opus"}` abre uma fala. Cada mensagem binária leva um pacote de 40 ms.
   Sem `opus` em `ready.listen`, o formato é omitido e os blocos são PCM16 mono a 16 kHz. `talk.end` entrega
   a fala; `talk.cancel` descarta. A transcrição chega em `heard`; `reply` com `audio:-1` inicia a voz em fluxo,
   encerrada por `reply.end`. A resposta sem áudio também reabre o microfone.
4. `talk.interrupt` corta a resposta, sem desligar. `call.end {reason}` desliga localmente. Recebido do servidor,
   `call.end` deixa a despedida terminar. Queda de conexão encerra a ligação sem religar automaticamente.

```
firmware/
  core/            o Charm em si, em C puro: nenhum include do ESP-IDF, do FreeRTOS ou de uma placa
    third_party/   qrcodegen (Project Nayuki, licença MIT)
  ports/
    include/       o contrato: o que o núcleo pede de qualquer aparelho
    esp32/         o contrato no ESP-IDF (placas reais)
    sim/           o contrato no computador (pthreads, arquivos, e uma ponte com sim/host.ts)
  boards/<placa>/  só a placa: pinos e chips (board.h) e a escolha na compilação (sdkconfig.defaults)
  main/            o componente do ESP-IDF que junta core/ + ports/esp32/
sim/               o Charm virtual: hospedeiro, janela, testes (veja sim/README.md)
```

`tools/check_core.sh` garante a fronteira: falha se algo em `core/` incluir `esp_*`, `freertos/`, `driver/`,
`nvs`, `sdkconfig`, `board.h`, ou chamar `xTask*`, `heap_caps_*`, `gpio_*`, `nvs_*`, ou usar `BOARD_*`. Ele roda
antes de toda compilação (`tools/build.sh` e `sim/build.sh`).

## O contrato (`ports/include/`)

| Arquivo | O que a porta oferece |
|---|---|
| `os.h` | tempo, espera, registro (`LOGI`…), travas e sinais, filas, tarefas, memória grande, reiniciar |
| `kv.h` | guardar textos e blocos por espaço e chave (NVS na placa, arquivos no simulador) |
| `net.h` | um WebSocket (eventos abrir, fechar, dados) e pedidos HTTP |
| `ota.h` | gravar uma imagem nova, marcar como boa ou voltar à anterior |
| `sys.h` | energia: trava da bateria, economia, desligar, relógio pela rede |
| `board_info.h` | o que a placa tem, em tempo de execução: `board()->name`, `title`, `touch`, `plus`, `pwr` e a tela (`display`: largura, altura, redonda, AMOLED, largura física em µm) |
| `display.h` | mandar o quadro RGB565 do tamanho do painel (inteiro ou só umas linhas), luz de fundo, dormir |
| `touch_panel.h` | o dedo cru: em cima ou não, e onde (os gestos são do núcleo, `core/touch.c`) |
| `buttons.h` | apertou e soltou (BOOT, PLUS, PWR) |
| `audio.h` | o codec: ler o microfone, tocar, volume, energia (o tocador e a normalização são do núcleo, `core/sound.c`) |
| `power.h` | bateria: tensão, %, carregando, USB |
| `wifi.h`, `portal.h` | redes salvas, estado, o modo de configuração e o assistente no celular |

## A tela: unidades e o plano

O núcleo não supõe um tamanho de tela. `core/screen.c` lê `board()->display` na partida e monta um plano:

- **A letra sai da densidade.** Há dois jogos de letras (`tools/gen_font.py`): o de 240 px e o `--hd`, 4/3 maior.
  `font_jogo()` (`core/font.c`) escolhe o maior cuja linha de texto não passa de 2,5 mm no painel (`FONT_FITS` em
  `font.h`, a única regra): o de 240 px nas telas de 1,54" (2,2 mm; o `--hd` daria 2,9) e na deitada de 1,14", o
  `--hd` na redonda de 466. A escolha é feita **na compilação**: o CMake lê `BOARD_LCD_W` e `BOARD_LCD_WIDTH_UM` do
  `board.h` da placa e passa `PORT_DISPLAY_W` e `PORT_DISPLAY_WIDTH_UM`, e cada binário leva só o jogo que usa (as
  placas de 240 px não carregam as letras `--hd`). O simulador, que troca de perfil sem recompilar, leva os dois e
  escolhe na partida.
- As telas são desenhadas em **unidades**: uma unidade é um pixel na escala das letras (1 pixel com o jogo de 240 px,
  4/3 com o `--hd`). O plano põe um quadro na área útil e diz quantas unidades ele tem (`UW` × `UH`): 240×240 nas
  placas de 240×240, onde o desenho é o de sempre, pixel a pixel.
- **A organização sai da forma e do tamanho do quadro** (`screen()->form`):
  - quadrada: o agente em cima e o texto embaixo, como sempre. Uma tela mais larga ou mais alta mostra mais (mais
    linhas, mais ícones por página, opções numa coluna), em vez de esticar;
  - deitada (5:4 ou mais larga e com menos de `SCREEN_COLUMN_UH` = 200 unidades de altura, como a de 240×135 do
    Cardputer): o agente à esquerda e o nome, o estado e o texto ao lado; os pedidos com o título no cabeçalho e as
    opções em duas colunas; os apps com o número grande em cima e os botões numa fileira. Uma deitada alta (320×240)
    conta como quadrada;
  - redonda: o quadro é um quadrado de 69% do diâmetro, dentro do círculo e com folga na borda: nada do que importa
    fica fora dele. A tela principal usa o círculo inteiro para o agente (a coluna é centrada no círculo e conferida
    pelas cordas). O fundo cobre o painel todo.
- `screen_band()` diz de onde a onde uma faixa horizontal cabe (a corda do círculo na redonda): a barra de status usa
  isso para ir até a borda útil de cada tela.
- **O agente cresce em passos inteiros** (`ui_avatar_scale` e `ui_draw_avatar` em `ui_kit.c`): o desenho de 116 px
  das telas de 240 é a arte, e o tamanho é o maior número inteiro de pixels por pixel da arte que cabe no espaço livre
  (1 nas telas de 240, 2 na redonda de 466: 232 px). Sem lugar nem para 1, a miniatura (`ui_draw_mini`), como na
  deitada. A tela principal com relógio (Ajustes › Tela principal) pede o agente menor a `ui_avatar_fit`: o passo
  inteiro da arte se ela cabe (1 na redonda de 466), senão um lado múltiplo da grade de 16 do agente (64 px nas telas
  de 240 px), e põe em volta a hora grande, a data, o próximo lembrete, o nome e a legenda (`ui_set_home_info`, em
  `ui.c`; as decisões em [DECISOES.md](DECISOES.md#a-tela-principal-com-relógio)).
- **Alvos de toque de pelo menos 7 mm** (`TOUCH_MIN_UM`, `screen_touch_min()`): os ícones do menu, os botões dos apps
  (o alvo cresce para cima e para baixo até 7 mm) e os botões de baixo dos pedidos (o alvo vai até o pé da tela).
- Cada tela registra os botões que desenhou (`ui_target`, em `ui_kit.h`: o id, o nome e a área); o toque é conferido
  nesse registro (`ui_target_at`), que é o mesmo que o Charm virtual mostra aos testes (`targets` em `/api/state`).
- Os gestos (deslizar, segurar parado, toque duplo) são medidos em micrômetros pela densidade do painel; onde o dedo
  tocou chega às telas em unidades (`touch_where`).
- Num AMOLED o fundo é preto de verdade (o pixel apaga e não gasta).

O núcleo só conhece a placa por `board()`: quantos botões há, se o PWR chega ao processador, o nome que vai no hello
e no pedido de firmware. As dicas na tela mudam com isso ("PWR sai" na Waveshare, "deslize p/ baixo sai" na muma).

## As telas e o menu de ícones

- `core/ui_kit.h` tem o que as telas têm em comum: as cores do tema e o desenho em unidades (`rect`, `round_rect`,
  `draw_text`, `clear`…), mais a quebra de linhas e o degradê (`ui_kit.c`). Uma tela nova usa isso em vez de pixels.
- `core/icons.c` desenha os ícones: um ladrilho com o degradê pontilhado de uma cor dos agentes e o desenho em pixel
  art (grades de 12×12 na flash), em escala inteira; o que muda com o aparelho (barras do Wi-Fi, carga, volume, versão
  nova) vem no `icon_state_t`.
- `core/launcher.c` monta a grade pelo tamanho mínimo de um alvo de toque, 7 mm: 3×3 por página nas telas de 240 px,
  3×2 na redonda de 466, 3×1 na deitada de 240×135 e 4×3 numa de 320×240. Quem abre cada ícone é `app.c` (`launcher()`).

| Placa | Abrir o menu | Próximo ícone | Abrir o ícone | Trocar a página | Voltar |
|---|---|---|---|---|---|
| `waveshare-154` | segurar PLUS ou deslizar para cima | PLUS | BOOT ou toque | deslizar para o lado | PWR ou deslizar para baixo |
| `spotpear-154-muma` | deslizar para cima | (toque) | toque | BOOT ou deslizar para o lado | deslizar para baixo |

## As transições

- `core/motion.c`: em vez de `display_flush`, as telas chamam `present(fb)`. Se uma transição foi pedida antes
  (`motion_next(lado)` ou `motion_next_band(lado, y0, y1)` para só uma faixa, como a de baixo da barra de status), o
  quadro já desenhado entra deslizando em 4 passos com ease-out, cada um copiado pelo painel com `display_blit` (um
  retângulo do quadro para outra posição, sem buffer extra); senão, vai direto. `motion_allow` liga e desliga tudo:
  `app.c` o chama com a tela acesa e sem bateria fraca. Cada transição fica no registro (`transicao`).
- `core/touch.c` com `touch_track(true)` conta o dedo andando (`TOUCH_PRESS`, `TOUCH_MOVE`, `TOUCH_RELEASE`,
  `touch_drag_px`), além dos gestos de sempre. Só o menu liga isso.
- `core/launcher.c`: `ui_draw_launcher_drag` monta a faixa da grade com a página deslocada e a vizinha entrando,
  copiando as duas de quadros na PSRAM (a do lugar sai do próprio quadro; a vizinha é desenhada uma vez), devolvidos
  em `launcher_drag_end`. `ui_draw_launcher_press` acende e apaga um ícone só.

## A animação

- Só com a tela acesa: com ela apagada não há quadro nenhum. 20 quadros por segundo quando algo acontece (ouvindo,
  enviando, falando, trabalhando), 12 parado, 6 com a bateria fraca (20% ou menos, fora do USB), e aí sem flutuar.
- Na tela principal, `agent_draw` desenha em camadas (`pose.depth = 1`): a sombra pontilhada no chão, o corpo que
  flutua (`pose.lift`), o acessório e os olhos, cada plano andando com a cabeça numa proporção diferente. Os
  desenhos pequenos (cartões, resposta, figurinhas) seguem planos (`depth = 0`), iguais a antes.
- `flush_changed` compara o quadro com o que o painel mostra e envia só o retângulo que mudou
  (`display_flush_rect`), não as linhas inteiras.

## Os apps

Os apps do menu de ícones são telas do núcleo, como os Ajustes: o laço de cada um fica em `app.c`, o desenho em
`core/ui_apps.c` e a conta dos tempos em `core/timers.c` (sem rede, pelo relógio monotônico; o estado fica na PSRAM).

- **Relógio:** a hora (do NTP, no fuso que o servidor manda no `ready`; sem ele, Brasília) e o alarme, guardado nos Ajustes. Sem hora certa, a
  tela diz por quê; com o "Desligar sozinho" ligado na bateria, avisa que o alarme não toca e onde mudar.
- **Cronômetro** e **Temporizador:** contam no aparelho. O alarme e o fim do temporizador tocam de qualquer tela
  (`clocks_tick()`, chamado pela tela principal e por toda espera de botão), acendem a tela e param com qualquer toque
  ou botão; sem ninguém, desistem em 1 minuto e dizem que ninguém parou.
- **Anotar na conversa** (cronômetro) e **Calorias** usam o canal de conversa de sempre: o Charm é um caminho de
  conversa, então o que sai dele é uma mensagem da pessoa, e a resposta do agente chega como qualquer outra.

O protocolo, do lado do Charm (o servidor de hoje ignora o que não conhece):

```
Charm → servidor  { "type": "talk.start", "app": "calorias" | "cronometro", ... }   a fala veio de um app
servidor → Charm  { "type": "ready", ..., "features": ["note"] }                     o servidor sabe anotações
Charm → servidor  { "type": "note", "agentId", "app": "cronometro", "text": "Cronômetro: 12:34,5 · voltas: …" }
```

- **Lembretes:** os que o agente marcou, guardados em `core/reminders.c` (os 8 mais próximos, na flash, blob
  `gadget/reminders`) e tocados por `clocks_tick()` como o alarme; a tela e a lista em `ui_apps.c`. O protocolo e as
  decisões estão em [DECISOES.md](DECISOES.md#lembretes).

```
servidor → Charm  { "type": "ready", ..., "features": ["note", "reminder"],
                    "tz": { "zone": "America/Sao_Paulo", "posix": "<-03>3" } }       o fuso da pessoa
servidor → Charm  { "type": "reminder", "op": "set" | "cancel" | "sync", ... }
Charm → servidor  { "type": "reminder.answer", "id", "answer": "ok" | "snooze" | "missed", ... }
```

- **Telas dos agentes (Mural):** o modelo e a guarda em `core/views.c` (as 3 mais novas, 6 KB, blobs `mural/v0..v2`),
  o desenho em `core/ui_views.c` e as telas (abrir sozinha, marcar, passar, o app Mural) em `core/mural.c`, que usa o
  que `app.c` divide em `core/app_ui.h`. Os timers com nome ficam em `core/timers.c` e tocam por `clocks_tick()`. O
  protocolo e as decisões estão em [DECISOES.md](DECISOES.md#telas-dos-agentes-mural).

O fuso vem como regra POSIX, que o Charm aplica com `setenv("TZ")` e guarda (`gadget/tz`) para a partida sem conexão;
só letras, algarismos e `<>+-:,./` são aceitos. Sem `"tz"`, Brasília.

Sem `"note"` no `ready`, o Cronômetro mostra o texto e pede para a pessoa falá-lo segurando BOOT (a fala vai marcada
com `"app": "cronometro"`). O servidor de teste do simulador (`sim/fake-server.ts`) já sabe `note`.

## Uma placa nova

1. **Se ela cabe na porta ESP32** (tela ST7789 por SPI, toque CST816, codec ES8311/ES7210, I2S): crie
   `boards/<placa>/board.h` com os pinos (copie o de uma placa parecida) e `boards/<placa>/sdkconfig.defaults` com a
   escolha; acrescente a opção em `main/Kconfig.projbuild` e o `#include` em `ports/esp32/board.h`. Nada muda no
   núcleo. Compile com `tools/build.sh <placa>`.
2. **Se ela tem outro chip** (outro painel, outro codec): o driver novo vai em `ports/esp32/` atrás do mesmo contrato,
   escolhido pelo `board.h` da placa (como o toque da muma, que tem barramento I2C próprio).
3. **Outro processador:** uma pasta nova em `ports/` que implemente `ports/include/` inteiro. `ports/sim/` é o exemplo
   mais curto de uma porta completa.
4. Rode o Charm virtual com o perfil da placa (`bun sim/host.ts --board <placa>`): o simulador lê o mesmo
   `boards/<placa>/board.h`, então as telas e os botões já aparecem como na placa. Depois os testes
   (`bun sim/test.ts --fake --board <placa>`). Uma tela de outro tamanho ou formato pode ser testada antes de a placa
   existir, com um perfil de teste em `sim/perfis/` (como o `redonda-466`).
5. Na placa: as regras de `docs/PLACAS.md` (toque primeiro, backup da flash antes de gravar) e o autoteste (Ajustes ›
   Testar a placa). Uma parte que passa no simulador e falha no autoteste é pino ou chip, não o núcleo. O passo a passo
   para quem traz uma placa: `CONTRIBUTING.md`.

## De onde veio a ideia

A separação entre núcleo e dispositivo, e o simulador que roda o núcleo de produção como biblioteca, seguem o modelo
do Hermes Gadget SDK (licença MIT): o núcleo compilado como biblioteca compartilhada com uma interface C, um
hospedeiro que faz o papel da placa (tela numa janela, dedo pelo mouse, microfone por WAV, armazenamento em arquivo) e
um modo sem janela para testes roteirizados. A implementação aqui é própria: o contrato, a porta e o hospedeiro (em
Bun, que já é a ferramenta do agentes.chat) foram escritos para este firmware, sem código copiado de lá.
