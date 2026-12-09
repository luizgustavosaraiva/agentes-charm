# O avatar do Agentes Charm

O aparelho virou um agente. O corpo é o do Charm (quadrado de 46 mm, cantos de 5,8 mm, os três botões no topo),
pintado com o dither dos agentes do agentes.chat, e a tela escura mostra os olhos deles: duas pílulas brancas.

| Arquivo | Para quê |
|---|---|
| [`avatar/charm.svg`](avatar/charm.svg) | o avatar, em qualquer tamanho |
| [`avatar/charm-piscando.svg`](avatar/charm-piscando.svg) | o mesmo, piscando a cada 4 s (animação SVG, sem script) |
| [`avatar/cores/`](avatar/cores) | nas 8 cores de agente do agentes.chat (`sky` é a padrão) |
| [`avatar/png/`](avatar/png) | 16, 32, 48, 64, 128, 256, 512 e 1024 px, fundo transparente |
| [`avatar/favicon.ico`](avatar/favicon.ico) | 16, 32 e 48 px |

Nos PNGs pequenos o dither tem menos células, maiores, para o padrão continuar visível em vez de virar um borrão.
Funciona no tema claro e no escuro.

Para gerar de novo (precisa do Bun, do `rsvg-convert` e do ImageMagick): `bun brand/gerar.ts`. As cores, os tons, a
matriz de Bayer e os olhos são os mesmos números do desenho dos agentes no agentes.chat: mude lá primeiro.
