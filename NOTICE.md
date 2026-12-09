# Código e recursos de terceiros

O firmware e o simulador são MIT (`LICENSE`). Junto deles vão:

| O quê | Onde | Licença |
|---|---|---|
| QR Code generator (Project Nayuki) | `firmware/core/third_party/qrcodegen.*` | MIT |
| cJSON (Dave Gamble) | baixado na compilação | MIT |
| ESP-IDF, esp_codec_dev, esp_websocket_client (Espressif) | baixados na compilação | Apache-2.0 |
| libopus (Xiph.Org), empacotada em `78/esp-opus` | baixada na compilação | BSD-3-Clause |
| ESP Web Tools (ESPHome), carregado pela página de instalação | `site/index.html` | Apache-2.0 |
| Fonte Onest, convertida em bitmap em `firmware/core/fonts.c` | `firmware/tools/fonts/` | SIL OFL 1.1 (`firmware/tools/fonts/OFL.txt`) |
| Noto Color Emoji (Google), 179 emoji convertidos em bitmap em `firmware/core/emoji.c` | instalada à parte (`tools/gen_emoji.py`) | SIL OFL 1.1 (`firmware/tools/fonts/NotoColorEmoji-OFL.txt`) |

A ideia do núcleo separado da placa e do simulador que roda o núcleo de produção vem do Hermes Gadget SDK (MIT). Não
há código copiado de lá (veja `docs/ARQUITETURA.md`).
