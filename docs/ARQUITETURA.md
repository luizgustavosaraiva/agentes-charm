# Arquitetura do firmware

O gadget é **um núcleo e várias portas**. O núcleo é o aparelho: telas, gestos, conversa com o agentes.chat, fala,
pareamento, atualização. A porta é o que muda de um aparelho para outro: o driver da tela, o codec de áudio, o rádio,
a memória flash. O mesmo núcleo roda nas placas ESP32-S3 e no gadget virtual do computador (`sim/`).

```
firmware/
  core/            o gadget em si, em C puro: nenhum include do ESP-IDF, do FreeRTOS ou de uma placa
    third_party/   qrcodegen (Project Nayuki, licença MIT)
  ports/
    include/       o contrato: o que o núcleo pede de qualquer aparelho
    esp32/         o contrato no ESP-IDF (placas reais)
    sim/           o contrato no computador (pthreads, arquivos, e uma ponte com sim/host.ts)
  boards/<placa>/  só a placa: pinos e chips (board.h) e a escolha na compilação (sdkconfig.defaults)
  main/            o componente do ESP-IDF que junta core/ + ports/esp32/
sim/               o gadget virtual: hospedeiro, janela, testes (veja sim/README.md)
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
| `board_info.h` | o que a placa tem, em tempo de execução: `board()->name`, `title`, `touch`, `plus`, `pwr` |
| `display.h` | mandar o quadro 240×240 RGB565, luz de fundo, dormir |
| `touch_panel.h` | o dedo cru: em cima ou não, e onde (os gestos são do núcleo, `core/touch.c`) |
| `buttons.h` | apertou e soltou (BOOT, PLUS, PWR) |
| `audio.h` | o codec: ler o microfone, tocar, volume, energia (o tocador e a normalização são do núcleo, `core/sound.c`) |
| `power.h` | bateria: tensão, %, carregando, USB |
| `wifi.h`, `portal.h` | redes salvas, estado, o modo de configuração e o assistente no celular |

O núcleo só conhece a placa por `board()`: quantos botões há, se o PWR chega ao processador, o nome que vai no hello
e no pedido de firmware. As dicas na tela mudam com isso ("PWR sai" na Waveshare, "deslize p/ baixo sai" na muma).

## Uma placa nova

1. **Se ela cabe na porta ESP32** (tela ST7789 por SPI, toque CST816, codec ES8311/ES7210, I2S): crie
   `boards/<placa>/board.h` com os pinos (copie o de uma placa parecida) e `boards/<placa>/sdkconfig.defaults` com a
   escolha; acrescente a opção em `main/Kconfig.projbuild` e o `#include` em `ports/esp32/board.h`. Nada muda no
   núcleo. Compile com `tools/build.sh <placa>`.
2. **Se ela tem outro chip** (outro painel, outro codec): o driver novo vai em `ports/esp32/` atrás do mesmo contrato,
   escolhido pelo `board.h` da placa (como o toque da muma, que tem barramento I2C próprio).
3. **Outro processador:** uma pasta nova em `ports/` que implemente `ports/include/` inteiro. `ports/sim/` é o exemplo
   mais curto de uma porta completa.
4. Rode o gadget virtual com o perfil da placa (`bun sim/host.ts --board <placa>`): o simulador lê o mesmo
   `boards/<placa>/board.h`, então as telas e os botões já aparecem como na placa. Depois os testes
   (`bun sim/test.ts --fake --board <placa>`).
5. Na placa: as regras de `docs/PLACAS.md` (toque primeiro, backup da flash antes de gravar) e o autoteste (Ajustes ›
   Testar a placa). Uma parte que passa no simulador e falha no autoteste é pino ou chip, não o núcleo. O passo a passo
   para quem traz uma placa: `CONTRIBUTING.md`.

## De onde veio a ideia

A separação entre núcleo e dispositivo, e o simulador que roda o núcleo de produção como biblioteca, seguem o modelo
do Hermes Gadget SDK (licença MIT): o núcleo compilado como biblioteca compartilhada com uma interface C, um
hospedeiro que faz o papel da placa (tela numa janela, dedo pelo mouse, microfone por WAV, armazenamento em arquivo) e
um modo sem janela para testes roteirizados. A implementação aqui é própria: o contrato, a porta e o hospedeiro (em
Bun, que já é a ferramenta do agentes.chat) foram escritos para este firmware, sem código copiado de lá.
