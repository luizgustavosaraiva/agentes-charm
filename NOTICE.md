# Código e recursos de terceiros

O firmware e o simulador são MIT (`LICENSE`). Junto deles vão:

| O quê | Onde | Licença |
|---|---|---|
| QR Code generator (Project Nayuki) | `firmware/core/third_party/qrcodegen.*` | MIT |
| cJSON (Dave Gamble) | baixado na compilação | MIT |
| ESP-IDF, esp_codec_dev, esp_websocket_client (Espressif) | baixados na compilação | Apache-2.0 |
| esp-sr (cancelamento de eco, apenas nas placas Espressif) | baixado na compilação | ESPRESSIF MIT License, abaixo |
| esp-dl e dl_fft (Espressif) | baixados na compilação | MIT |
| libopus (Xiph.Org), empacotada em `78/esp-opus` | baixada na compilação | BSD-3-Clause |
| ESP Web Tools (ESPHome), carregado pela página de instalação | `site/index.html` | Apache-2.0 |
| Fonte Onest, convertida em bitmap em `firmware/core/fonts.c` | `firmware/tools/fonts/` | SIL OFL 1.1 (`firmware/tools/fonts/OFL.txt`) |
| Noto Color Emoji (Google), 179 emoji convertidos em bitmap em `firmware/core/emoji.c` | instalada à parte (`tools/gen_emoji.py`) | SIL OFL 1.1 (`firmware/tools/fonts/NotoColorEmoji-OFL.txt`) |

A ideia do núcleo separado da placa e do simulador que roda o núcleo de produção vem do Hermes Gadget SDK (MIT). Não
há código copiado de lá (veja `docs/ARQUITETURA.md`).

## esp-sr — ESPRESSIF MIT License

Copyright (c) 2018 &lt;ESPRESSIF SYSTEMS (SHANGHAI) PTE LTD&gt;

Permission is hereby granted for use on all ESPRESSIF SYSTEMS products, in which case,
it is free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the Software is furnished
to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or
substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
