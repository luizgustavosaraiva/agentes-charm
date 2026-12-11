# Arquitetura do firmware

O Charm é **um núcleo e várias portas**. O núcleo é o aparelho: telas, gestos, conversa com o agentes.chat, fala,
pareamento, atualização. A porta é o que muda de um aparelho para outro: o driver da tela, o codec de áudio, o rádio,
a memória flash. O mesmo núcleo roda nas placas ESP32-S3 e no Charm virtual do computador (`sim/`).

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

- As telas são desenhadas em **unidades**, num quadro de 240×240 unidades. Nas placas de 240×240 uma unidade é um
  pixel, e o desenho é o mesmo de antes, pixel a pixel.
- Numa tela quadrada o quadro ocupa o painel inteiro. Numa **redonda**, o quadro é um quadrado de 68% do diâmetro,
  dentro do círculo e com folga na borda: nada do que importa (texto, botões, o agente) fica fora dele. O fundo cobre
  o painel todo.
- `screen_band()` diz de onde a onde uma faixa horizontal cabe (a corda do círculo na redonda): a barra de status usa
  isso para ir até a borda útil de cada tela.
- As letras vêm em dois jogos (`tools/gen_font.py`): o de 240 px e o `--hd`, 4/3 maior, para as telas densas.
  `fonts()` escolhe pelo tamanho da unidade, e os emoji acompanham.
- Os gestos (deslizar, segurar parado, toque duplo) são medidos em micrômetros pela densidade do painel; onde o dedo
  tocou chega às telas em unidades (`touch_where`), e os botões de cada tela são conferidos no mesmo quadro em que
  foram desenhados.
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
  3×2 na redonda de 466. Quem abre cada ícone é `app.c` (`launcher()`).

| Placa | Abrir o menu | Próximo ícone | Abrir o ícone | Trocar a página | Voltar |
|---|---|---|---|---|---|
| `waveshare-154` | segurar PLUS ou deslizar para cima | PLUS | BOOT ou toque | deslizar para o lado | PWR ou deslizar para baixo |
| `spotpear-154-muma` | deslizar para cima | (toque) | toque | BOOT ou deslizar para o lado | deslizar para baixo |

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

- **Relógio:** a hora (do NTP, no fuso de Brasília por enquanto) e o alarme, guardado nos Ajustes. Sem hora certa, a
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
