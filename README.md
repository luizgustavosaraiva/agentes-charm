# Agentes Charm

<img src="brand/banner.png" alt="Cinco Agentes Charm em posições e cores diferentes, cada um com um agente na tela">

O Agentes Charm é um aparelhinho de mesa para conversar por voz com os seus agentes do [agentes.chat](https://agentes.chat): você segura
um botão, fala, e o agente responde na tela e em voz alta. O aparelho só grava e toca. Quem entende a fala, pensa e
responde é o servidor agentes.chat (o seu, se você hospeda o seu).

- **Comprei um Charm, e agora?** Grave pelo navegador na [página de instalação](https://luizgustavosaraiva.github.io/agentes-charm/)
  e siga o passo a passo: [`docs/COMECAR.md`](docs/COMECAR.md). Precisa de um servidor agentes.chat com suporte ao
  Charm.
- **Placas suportadas** e o que cada uma testou: [`docs/PLACAS.md`](docs/PLACAS.md).
- **Como o firmware é montado** (o núcleo, a porta e a placa): [`docs/ARQUITETURA.md`](docs/ARQUITETURA.md).
- **O Charm virtual**, para testar sem placa: [`sim/README.md`](sim/README.md).
- **Uma placa que ainda não funciona?** Peça numa [issue](../../issues/new/choose) ou traga o suporte numa PR:
  [`CONTRIBUTING.md`](CONTRIBUTING.md).
- **Decisões no Charm** (aprovar, criar agentes, escolher) e o que só se resolve no app: [`docs/DECISOES.md`](docs/DECISOES.md).
- **O que vem a seguir** (animação, telas redondas, menu de ícones, apps): [`docs/PROXIMOS.md`](docs/PROXIMOS.md).
- **Referências para estudar** (Hermes Gadget SDK, Muse Gadget SDK): [`docs/REFERENCIAS.md`](docs/REFERENCIAS.md).
- **O avatar** do Charm, em SVG e PNG: [`brand/`](brand/README.md).
- O que mudou em cada versão: [`docs/CHANGELOG.md`](docs/CHANGELOG.md).

## Começar

```sh
# o Charm virtual (Linux ou macOS, com Bun e libopus), contra o servidor de teste do repositório
sim/build.sh
bun sim/test.ts --fake --board waveshare-154

# o firmware de uma placa (ESP-IDF 6.1), e as imagens para publicar uma versão
firmware/tools/build.sh waveshare-154
firmware/tools/release.sh
```

## Licença

MIT ([`LICENSE`](LICENSE)). Código e recursos de terceiros: [`NOTICE.md`](NOTICE.md). O servidor agentes.chat é outro
projeto, AGPL-3.0.
