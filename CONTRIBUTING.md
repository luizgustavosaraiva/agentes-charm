# Contribuir

Obrigado! A forma mais útil de ajudar é trazer uma placa que a gente não tem. Não dá para comprar todas: quem tem a
placa testa, e o resto do projeto garante que nada quebra.

## Antes de abrir

- **Bug numa placa suportada:** abra uma issue "Algo não funciona" com o relatório do autoteste (abaixo).
- **Pedir uma placa nova:** issue "Placa nova", com o link de compra, o esquemático (ou fotos dos dois lados) e o que
  ela tem: tela, toque, botões, microfone, alto-falante, bateria.
- **Trazer o suporte você mesmo:** siga o passo a passo e abra a PR. Pode abrir como rascunho cedo, a gente ajuda.

## Uma placa nova, passo a passo

1. **Leia [`docs/ARQUITETURA.md`](docs/ARQUITETURA.md).** O núcleo (`firmware/core/`) nunca muda por causa de uma
   placa. Tudo dela fica em `firmware/boards/<placa>/` (pinos) e, se tiver um chip novo, em `firmware/ports/esp32/`
   atrás do contrato de `firmware/ports/include/`.
2. **Faça backup da flash** antes de gravar qualquer coisa (`docs/PLACAS.md`). A cópia tem o Wi-Fi e a chave do
   aparelho: guarde para você, nunca na PR.
3. **Crie a placa:** `firmware/boards/<placa>/board.h` e `sdkconfig.defaults`, copiados da placa mais parecida. O nome
   da pasta é o nome da placa em todo lugar (`AGBOARD=<placa>` no binário, a atualização de cada uma).
4. **Compile:** `firmware/tools/build.sh <placa>`. O script recusa o build se o núcleo incluir algo de placa
   (`firmware/tools/check_core.sh`).
5. **Rode o gadget virtual com o perfil da placa:** `sim/build.sh && bun sim/test.ts --fake --board <placa>`. O
   simulador lê o mesmo `board.h`: botões, toque e tela aparecem como na placa. Os 7 passos precisam passar.
6. **Grave na placa e rode o autoteste:** Ajustes › Testar a placa. Ele passa por tela, botões, toque, microfone,
   alto-falante e bateria, pedindo o que fazer em cada um. No fim mostra o relatório na tela e escreve uma linha no
   log serial:

   ```
   AUTOTESTE placa=<placa> firmware=0.17.3 tela=ok boot=ok mais=ok pwr=ok toque=ok deslize=ok microfone=ok(pico 18000) alto-falante=ok bateria=4012 mV, 91%
   ```

   Cole essa linha na PR. Uma parte que falha no autoteste e passa no simulador é pino ou chip: confira o `board.h`.
7. **Documente:** uma seção da placa em `docs/PLACAS.md` (pinos, o que testou, o que não tem) e uma linha em
   `docs/CHANGELOG.md`.

## O que o CI confere em toda PR

- O núcleo continua sem nada de placa.
- Todas as placas compilam (inclusive as que você não mexeu).
- O gadget virtual passa nos 7 passos com o perfil de cada placa, contra o servidor de teste do repositório
  (`sim/fake-server.ts`): parear, falar, fechar a resposta, aviso de agente sem IA, cair e voltar o Wi-Fi, autoteste e
  atualizar.

## Placas testadas e da comunidade

- **Testada:** alguém do projeto tem a placa, rodou o autoteste e os testes de `docs/PLACAS.md`. Recebe as
  atualizações pelo app.
- **Da comunidade:** chegou por PR com o relatório do autoteste de quem tem. Compila e passa no simulador em toda PR;
  o teste na placa depende de quem a tem.

## Estilo

- C11 no firmware, comentários em português, um por motivo (o que o código não diz).
- Todo texto que aparece na tela explica o motivo e como resolver. Nada fica parado sem dizer por quê.
- Nunca dados pessoais em arquivos, logs de exemplo ou fotos (rede, senha, IP, MAC, chave do aparelho).
- Commits no formato `tipo(escopo): resumo` (`feat(boards): …`, `fix(core): …`).

Ao contribuir você concorda em licenciar a sua contribuição sob a licença MIT do projeto.
