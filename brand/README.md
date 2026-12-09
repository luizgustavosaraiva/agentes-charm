# O avatar do Agentes Charm

O aparelho virou um agente. A casca é a do Charm (quadrado de 46 mm, cantos de 5,8 mm, os três botões no topo),
pintada com o dither dos agentes do agentes.chat. Dentro dela, como no aparelho, a moldura preta (40 mm) e a tela
(28 mm), que mostra os olhos dos agentes: duas pílulas brancas.

| Arquivo | Para quê |
|---|---|
| [`avatar/charm.svg`](avatar/charm.svg) | o avatar, em qualquer tamanho |
| [`avatar/charm-piscando.svg`](avatar/charm-piscando.svg) | o mesmo, piscando a cada 4 s (animação SVG, sem script) |
| [`avatar/charm-3d.svg`](avatar/charm-3d.svg) | em perspectiva, de cima e da direita, com o topo e os botões (também `charm-3d-piscando.svg` e PNG de 256 a 1024 px) |
| [`avatar/cores/`](avatar/cores) | nas 8 cores de agente do agentes.chat (`sky` é a padrão) |
| [`avatar/png/`](avatar/png) | 16, 32, 48, 64, 128, 256, 512 e 1024 px, fundo transparente |
| [`avatar/favicon.ico`](avatar/favicon.ico) | 16, 32 e 48 px |

## O agente dentro do Charm

Em [`avatar/dentro/`](avatar/dentro): a casca lisa, numa cor do agentes.chat (o degradê da cor, sem dither), e na tela
o agente inteiro em dither, com o corpo de canto cortado e os olhos, como se tivesse entrado no aparelho. Tem a vista
de frente (`charm.svg`), a perspectiva (`charm-3d.svg`), as duas piscando, as 8 cores (`cores/`) e PNG de 256 a 1024 px.

## Em qualquer posição, e o banner

`gerar.ts` também tem um modelo 3D simples do Charm (projeção ortográfica, a casca iluminada face a face, os botões
cilíndricos e a frente levada para o plano da tela). Com ele:

- [`avatar/poses/`](avatar/poses): de frente, virado para a direita, para a esquerda, mais de lado (para os dois
  lados) e deitado de tela para cima, cada uma nas 8 cores.
- [`banner.png`](banner.png) (2560 × 800, o do README) e [`banner.svg`](banner.svg): cinco Charms, cada um numa posição
  e na cor de um agente. Uma pose nova é uma linha em `POSES` ou em `banner()`: `yaw` gira para os lados, `pitch`
  inclina para a frente ou para trás e `roll` gira no plano da tela.

## A imagem de compartilhar

[`social.png`](social.png) (1280 × 640, o formato do GitHub) aparece quando alguém compartilha o link do repositório:
o nome, uma frase e três Charms. Ela vem de [`social.svg`](social.svg), que usa a fonte Onest do repositório, e sai
do navegador para o texto ficar com a fonte certa:

```sh
bun brand/gerar.ts
agent-browser set viewport 1280 640 && agent-browser open "file://$PWD/brand/social.svg" && agent-browser screenshot brand/social.png
```

No GitHub: Settings › General › Social preview › Edit › Upload an image (não há API para isso).

`marca-agentes.svg` é a marca do agentes.chat, com o dither, a mesma do app.

## Tamanhos

Nos PNGs pequenos o dither tem menos células, maiores, e em 32 px ou menos a moldura afina e a tela cresce, para os
olhos não sumirem.
Funciona no tema claro e no escuro.

Para gerar de novo (precisa do Bun, do `rsvg-convert` e do ImageMagick): `bun brand/gerar.ts`. As cores, os tons, a
matriz de Bayer e os olhos são os mesmos números do desenho dos agentes no agentes.chat: mude lá primeiro.
