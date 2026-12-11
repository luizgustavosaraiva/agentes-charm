# Referências para estudar

Projetos de outros gadgets que podem tirar dúvidas antes de mexer no firmware: pinagem, telas, áudio e organização.
Servem de consulta. Antes de copiar qualquer trecho, conferir a licença daquele arquivo e manter os avisos dele.

## Hermes Gadget SDK

- Repositório: <https://github.com/Adolanium/hermes-gadget-sdk> (MIT).
- Já usado como modelo para:
  - um binário por placa;
  - o simulador do núcleo;
  - o áudio em Opus de 40 ms;
  - a organização das docs.

  O nosso código foi reimplementado, sem cópia.
- Onde consultar:
  - **Pinagem e periféricos** das placas que ele suporta, inclusive a Spotpear muma: tela, toque, codec, energia, botões.
  - **Comportamento do firmware original** da placa, para comparar com o nosso.

## Muse Gadget SDK (Meta)

- Repositório: <https://github.com/facebookincubator/muse-gadget-sdk> (Apache-2.0).
- Exceções de licença:
  - trechos de terceiros listados no README dele;
  - o avatar em `esp32/avatar/`, que não tem licença e **não pode ser usado**.
- SDKs para ESP32, Linux e Zephyr, com cerca de 55 placas. Muito ativo.
- Diferente do nosso, a camada de placa dele depende do ESP-IDF e do LVGL. O simulador dele mostra só a tela.

O que pesquisar lá, por item de [`PROXIMOS.md`](PROXIMOS.md). Os arquivos `muse_*` ficam em `esp32/components/muse/`,
e `speaking-animations.md` em `esp32/docs/`:

| Item | Onde olhar | O que tirar de lá |
|---|---|---|
| Telas redondas AMOLED | `boards/board_waveshare_s3_143.c`, `_143c.c`, `_175c.c` | Pinos, inicialização do CO5300/SH8601, deslocamento do painel, toque |
| Várias resoluções e formatos | `muse_board.h` (`round`, `corner_px`, `panel_w_mm`), `muse_ui.c` (área útil dentro do círculo) | Dados de tela por placa, no lugar de largura e altura fixas |
| Menu de ícones | `muse_settings_ui.c` (`scale_geometry`), `muse_icons.c` | Tamanhos mínimos em milímetros; ícones em máscara coloridos na hora (só a técnica, o estilo é outro) |
| Desempenho da tela | `boards/muse_lcd_bands.c`, `muse_vdirty.h` | Desenhar em faixas da PSRAM para a DMA, e redesenhar só o que mudou |
| Animação do agente | `speaking-animations.md`, `muse_speaking.h` | Boca guiada pelo volume, transições curtas, limite quando um quadro atrasa |
| Segurança da tela AMOLED | `safe_display_off` em `muse_board.h` | Apagar a tela num reset: o AMOLED guarda o último quadro |
| Som | `muse_spk_dsp.c` | Passa-alta, compressor e limitador para alto-falante pequeno |
| Protocolo | `protocols/test-vectors/` | Vetores de teste com uma implementação de referência |

O que não vale trazer:
- os apps em WebAssembly (pesados para o nosso caso);
- a troca para LVGL;
- o protocolo e o BLE do serviço Muse;
- o avatar sem licença.
