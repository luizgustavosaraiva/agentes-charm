# Placas

Um código para todas as placas, com **um binário por placa**. Os pinos e os chips mudam de uma placa para outra (o
pino que numa segura a bateria ligada, na outra manda dados para a tela), então o firmware não tenta adivinhar a placa
ao ligar: ela é escolhida na compilação, e o nome dela fica gravado no binário.

| Placa | Nome | Tela | Toque | Áudio | Botões |
|---|---|---|---|---|---|
| Waveshare ESP32-S3-LCD-1.54 | `waveshare-154` | ST7789 240×240 | CST816 | ES8311 + ES7210 (2 microfones) | BOOT, PLUS, PWR |
| Spotpear ESP32-S3-1.54 muma | `spotpear-154-muma` | ST7789 240×240 | CST816 (I2C próprio) | ES8311 (1 microfone) | BOOT (o PWR corta a energia) |

## Como funciona

- `boards/<placa>/board.h`: pinos, chips e o que a placa tem (`BOARD_BTN_PLUS -1` = não tem; `BOARD_PWR_USABLE 0` =
  o PWR não chega ao processador). A tela: `BOARD_LCD_W` e `BOARD_LCD_H` (pixels), `BOARD_LCD_ROUND` (1 = redonda),
  `BOARD_LCD_OLED` (1 = AMOLED) e `BOARD_LCD_WIDTH_UM` (a largura da área ativa em micrômetros, para medir os toques em
  milímetros e escolher a letra). O núcleo encaixa as telas nisso sozinho (veja "A tela" em `docs/ARQUITETURA.md`). Só a porta (`ports/esp32/board.h`) lê esses nomes; o núcleo vê a placa por
  `board()` (veja `docs/ARQUITETURA.md`). O Charm virtual (`sim/`) lê o mesmo arquivo.
- `boards/<placa>/sdkconfig.defaults`: a escolha da placa (menu "Agentes Charm" › Placa), somada ao
  `sdkconfig.defaults` comum.
- `tools/build.sh [placa…]`: compila cada placa em `build/<placa>/agentes_charm.bin` e confere que o binário traz
  `AGBOARD=<placa>`.
- Atualização: o Charm manda `board` no hello e no pedido de firmware; o servidor lê `manifest.json`:

  ```json
  { "version": "0.17.0", "notes": "…", "boards": { "waveshare-154": "gadget-0.17.0-waveshare-154.bin",
                                                   "spotpear-154-muma": "gadget-0.17.0-spotpear-154-muma.bin" } }
  ```

  Um arquivo que não traga o nome da placa não é oferecido, e o Charm também o recusa sem trocar nada.

## Perfis de teste

Telas de placas que ainda não chegaram, para testar o núcleo no Charm virtual (`sim/perfis/<nome>.h`, no formato do
`board.h`, sem pinos nem driver):

| Perfil | Tela | Controles |
|---|---|---|
| `redonda-466` | redonda AMOLED 466×466, ~35 mm (estimado) | toque e BOOT |
| `deitada-240x135` | deitada 240×135, 1,14" (a do M5Stack Cardputer), 25,24 mm | toque e BOOT |

`bun sim/test.ts --fake --board <perfil>` roda todos os passos em cada um. A placa redonda de verdade ainda precisa do
driver da tela (CO5300/SH8601 por QSPI) e do toque na porta ESP32 e de um `boards/<placa>/` próprio.

## A tela de uma placa nova

O `board.h` só diz a tela (pixels, redonda, AMOLED e a largura física); o resto sai disso, sem nenhum número por
placa:

- **A letra**, pela densidade: o maior jogo cuja linha de texto não passa de 2,5 mm (`FONT_FITS` em `core/font.h`).
  O CMake lê `BOARD_LCD_W` e `BOARD_LCD_WIDTH_UM` e o binário leva só esse jogo. Sem `BOARD_LCD_WIDTH_UM` o build
  para: a medida vem da folha de dados do painel (a área ativa, não o vidro).
- **A organização**, pela forma: quadrada, deitada (o agente à esquerda) ou redonda (dentro do círculo).
- **O agente**, em passos inteiros da arte, ou a miniatura se não couber.
- **Os toques**, de pelo menos 7 mm.

Antes de gravar, rode o Charm virtual com um perfil da tela nova (`sim/perfis/`) e confira as telas.

## Regras para uma placa nova

1. **Toque primeiro.** Toda tela precisa de saída pelo toque; botão é atalho, nunca a única saída. Um botão que corta a
   energia (como o PWR da muma) fica de fora (`BOARD_PWR_USABLE 0`).
2. Confira os pinos no esquemático do fabricante, ou na definição pública da placa, e no firmware que veio nela.
3. Antes de gravar, faça o backup completo da flash (`esptool read-flash 0 0x1000000 …`), guardado em `backups/`.
4. Crie `boards/<placa>/board.h`, `boards/<placa>/sdkconfig.defaults` e a escolha em `main/Kconfig.projbuild`;
   inclua o arquivo em `ports/esp32/board.h`. Compile com `tools/build.sh <placa>` e rode o Charm virtual e os
   testes com o perfil dela (`sim/README.md`) antes de gravar.
5. No aparelho: tela (o print do app, Ver tela), toque, falar, ouvir, bateria (o log mostra a tensão: um divisor errado
   aparece como "sem bateria") e o sono. Registre aqui o que foi testado.

## Backup da flash

Antes de gravar o Charm numa placa que veio com outro firmware, dá para guardar uma cópia inteira dela (16 MB), com o
[esptool](https://docs.espressif.com/projects/esptool/) (`pip install esptool`):

```sh
esptool --chip esp32s3 read-flash 0 0x1000000 backup-da-placa.bin   # copiar
esptool --chip esp32s3 write-flash 0 backup-da-placa.bin            # voltar a ele
```

A cópia tem o Wi-Fi e as chaves do firmware de fábrica: guarde só para você, nunca num repositório ou numa issue.

## Testado

- `waveshare-154`: tudo, desde a 0.1.
- `spotpear-154-muma`: tudo, na 0.17.7 (2026-12-09), em duas placas: tela, codec, toque e gestos, falar pelo BOOT e
  ouvir a resposta, bateria e carga (também fora do USB), Wi-Fi (pelo portal e pelo cabo), pareamento, conversa, o
  print da tela, gravar do zero pela página de instalação e a atualização pelo app.
