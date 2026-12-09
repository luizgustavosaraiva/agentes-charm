# Agentes Charm

O Agentes Charm é um aparelhinho de mesa para conversar por voz com os seus agentes do [agentes.chat](https://agentes.chat): você segura
um botão, fala, e o agente responde na tela e em voz alta. O aparelho só grava e toca. Quem entende a fala, pensa e
responde é o servidor agentes.chat (o seu, se você hospeda o seu).

- **Placas suportadas** e o que cada uma testou: [`docs/PLACAS.md`](docs/PLACAS.md).
- **Como o firmware é montado** (o núcleo, a porta e a placa): [`docs/ARQUITETURA.md`](docs/ARQUITETURA.md).
- **O Charm virtual**, para testar sem placa: [`sim/README.md`](sim/README.md).
- **Uma placa que ainda não funciona?** Peça numa [issue](../../issues/new/choose) ou traga o suporte numa PR:
  [`CONTRIBUTING.md`](CONTRIBUTING.md).
- O que mudou em cada versão: [`docs/CHANGELOG.md`](docs/CHANGELOG.md).

## Começar

```sh
# o Charm virtual (Linux ou macOS, com Bun e libopus), contra o servidor de teste do repositório
sim/build.sh
bun sim/test.ts --fake --board waveshare-154

# o firmware de uma placa (ESP-IDF 6.1)
firmware/tools/build.sh waveshare-154
```

## Licença

MIT ([`LICENSE`](LICENSE)). Código e recursos de terceiros: [`NOTICE.md`](NOTICE.md). O servidor agentes.chat é outro
projeto, AGPL-3.0.
