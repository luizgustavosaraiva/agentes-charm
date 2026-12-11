# Comprei um Charm, e agora?

Do pacote à primeira conversa, em uns 10 minutos. Você vai: gravar o firmware pelo navegador, passar o Wi-Fi, ligar o
Charm à sua conta do agentes.chat e falar com um agente.

1. [O que você precisa](#o-que-você-precisa)
2. [O servidor](#o-servidor)
3. [Gravar o firmware](#gravar-o-firmware)
4. [O Wi-Fi](#o-wi-fi)
5. [Conectar à sua conta](#conectar-à-sua-conta)
6. [A primeira conversa](#a-primeira-conversa)
7. [Testar a placa](#testar-a-placa)
8. [Atualizar](#atualizar)
9. [Quando algo não funciona](#quando-algo-não-funciona)

## O que você precisa

- **Uma placa suportada.** As de hoje estão em [`PLACAS.md`](PLACAS.md): a Waveshare ESP32-S3-LCD-1.54 e a Spotpear
  ESP32-S3-1.54 "muma". Outra placa? [Peça numa issue](../../../issues/new/choose).
- **Um cabo USB-C de dados.** Muitos cabos só carregam: se o computador não enxergar a placa, troque o cabo primeiro.
- **Chrome ou Edge num computador** (Windows, macOS, Linux ou ChromeOS). O Safari e o Firefox ainda não gravam pela
  USB, e o celular também não.
- **O nome e a senha do Wi-Fi** onde o Charm vai ficar (2,4 GHz: o ESP32-S3 não enxerga redes só de 5 GHz).
- **Um servidor agentes.chat com suporte ao Charm** (a seguir).

## O servidor

O Charm é só o aparelho: ele grava a sua voz e toca a resposta. Quem transcreve, escolhe o agente, pensa e fala é um
servidor agentes.chat. **Sem um, o Charm liga mas não tem com quem conversar.**

- **agentes.chat Cloud** (`https://app.agentes.chat`): o suporte ao Charm ainda não chegou ao Cloud. Quando chegar, é
  só deixar o endereço padrão.
- **O seu próprio agentes.chat** (self-hosted, [`SELF_HOSTING.md`](https://github.com/agentes-chat/agentes-chat/blob/main/SELF_HOSTING.md)):
  numa versão com o Charm. Nele, quem cuida do servidor configura em Configurações:
  - **Mensagens de voz:** o que transforma a fala em texto (um provedor, ou um servidor Whisper seu).
  - **Voz dos Charms:** quem fala as respostas (Gemini, ElevenLabs ou outro), e cada agente pode ter a sua voz.
  - **Atualizações:** `GADGET_FIRMWARE_REPO=luizgustavosaraiva/agentes-charm`. O servidor lê cada
    [release](../../../releases) deste repositório sozinho e avisa o Charm (na tela) e a pessoa (na Caixa de entrada).
    Instalar continua sendo da pessoa. Sem internet, a pasta de `GADGET_FIRMWARE_DIR` recebe o `manifest.json` e as
    imagens à mão.

O endereço do servidor entra no passo do Wi-Fi.

## Gravar o firmware

> A gravação apaga o firmware de fábrica da placa. Se quiser guardar uma cópia antes (para voltar a ele), veja
> [Backup da flash](PLACAS.md#backup-da-flash). A cópia tem o Wi-Fi e a chave do aparelho: guarde só para você.

1. Abra **[a página de instalação](https://luizgustavosaraiva.github.io/agentes-charm/)** no Chrome ou no Edge.
2. Ligue a placa ao computador pelo cabo.
3. Clique em **Instalar** na sua placa, escolha a porta que aparece (algo como "USB JTAG/serial debug unit") e
   confirme. Na primeira vez, aceite apagar a placa.
4. Espere a barra chegar ao fim (cerca de 1 minuto). A placa reinicia sozinha.

A placa não aparece na lista de portas? Segure o botão **BOOT**, aperte e solte o **RESET** (ou desligue e ligue o
cabo segurando o BOOT) e tente de novo.

## O Wi-Fi

Dois caminhos. Os dois guardam até 5 redes (a de casa e o roteador do celular, por exemplo).

**Pelo cabo, logo depois de gravar (mais fácil).** A página de instalação pergunta o Wi-Fi: escolha a rede, digite a
senha e confirme. O Charm recebe pelo próprio cabo e entra na rede. O seu computador continua na internet o tempo todo.

**Pelo celular.** Sem nenhuma rede salva, o Charm abre uma rede própria, `Charm-XXXX`, e mostra um QR na tela.

1. Leia o QR com a câmera do celular, ou entre na rede `Charm-XXXX` com a senha da tela.
2. A página de configuração abre sozinha (se não abrir, vá a `http://192.168.4.1`).
3. Em três passos: escolha a rede e digite a senha, confira o **endereço do servidor** (deixe o padrão para o Cloud, ou
   ponha o do seu agentes.chat) e toque em **Concluir**.

Para trocar depois: Ajustes › Wi-Fi no Charm (veja como abrir os Ajustes na próxima seção).

## Conectar à sua conta

Com Wi-Fi e ainda sem conta, o Charm mostra **Não conectado ao agentes.chat**, um código de seis letras e dois botões,
como uma TV que se liga a uma conta.

1. No agentes.chat, abra **Dispositivos › Conectar um dispositivo › Agentes Charm** e digite o código da tela.
2. Ou, com essa janela aberta, toque em **Pedir para conectar** no Charm (na Waveshare, aperte BOOT). O pedido chega
   para você no app, no computador e no celular, com o código: confira se é o mesmo da tela.
   "Pedir para conectar" só chega a quem está na mesma internet que o Charm. Se ninguém estiver, a tela diz para
   digitar o código.
3. Ou toque em **Ver QR Code** (na Waveshare, aperte +) e leia o QR com o celular.
4. Dê um nome ao Charm, escolha o workspace e aceite. Só aceite um código que está na sua frente: ele liga o aparelho à
   sua conta.

Se você sair dessa tela, ela volta pelos Ajustes › agentes.chat.

O Charm entra no workspace e mostra os agentes com quem você pode falar. Ele aparece em Configurações › Dispositivos ›
Charms, onde você vê a versão, atualiza, vê a tela dele ou o remove.

## A primeira conversa

| | Waveshare 1.54 (botões e toque) | Spotpear muma (toque e BOOT) |
|---|---|---|
| **Falar** | segure BOOT, fale e solte | segure BOOT, ou o dedo no agente, fale e solte |
| **Trocar de agente** | aperte + ou deslize para o lado | deslize para o lado |
| **Ler a resposta** | toque ou deslize para avançar | toque ou deslize para avançar |
| **Fechar a resposta** | PWR | deslize para baixo |
| **Menu de ícones** | segure +, ou deslize para cima | deslize para cima |
| **Ajustes** | no menu de ícones | no menu de ícones, ou segure o dedo no relógio |
| **Apagar a tela** | PWR | a tela apaga sozinha; toque para acender |

A resposta aparece na tela de quem respondeu, com o rosto e o nome dele, e é falada na voz dele. Tudo fica também na
sua conversa com o agente no app.

O Charm sempre diz por que algo não funciona e como resolver. "Sem IA · conecte uma no app", por exemplo, quer dizer
que aquele agente ainda não tem um modelo de IA: resolva no app, em Agentes.

## Testar a placa

Ajustes › **Testar a placa** passa por cada parte: as cores da tela, cada botão, o toque, o microfone (fale por 2
segundos), o alto-falante (um som) e a bateria. No fim, mostra o relatório. Se algo falhar, o relatório diz o quê: abra
uma issue "Algo não funciona" com ele.

## Atualizar

Quando sai uma versão nova, o app mostra em Configurações › Dispositivos › Charms. Clique em **Atualizar**: o Charm
baixa a versão da placa dele, confere, instala e reinicia sozinho. Ele nunca atualiza sem esse clique, e não atualiza
no meio de uma conversa. Se a versão nova não funcionar, ele volta sozinho para a anterior.

Também dá para regravar pela [página de instalação](https://luizgustavosaraiva.github.io/agentes-charm/): sem apagar, o
Wi-Fi e a conexão com a conta continuam.

## Quando algo não funciona

| O que acontece | O que fazer |
|---|---|
| A página de instalação diz que o navegador não grava | Use o Chrome ou o Edge num computador. |
| Nenhuma porta aparece ao clicar em Instalar | Troque o cabo (precisa ser de dados). Depois, segure BOOT e aperte RESET. No Windows antigo, instale o driver USB do fabricante. |
| A gravação para no meio | Outra aba ou programa está usando a porta (um monitor serial, por exemplo): feche e tente de novo. |
| "Sem conexão" depois do Wi-Fi | A senha está errada ou a rede é só de 5 GHz. Ajustes › Wi-Fi para tentar de novo. |
| "Servidor fora do ar" | Confira o endereço do servidor (no portal, passo 3) e se ele está no ar. |
| O código não é aceito ou expirou | O código vale 10 minutos. O Charm pede outro sozinho. |
| "Charm removido" | Ele foi removido da conta no app. Ajustes › agentes.chat para conectar de novo. |
| Fala e nada acontece | Veja se o servidor tem Mensagens de voz configuradas e se o agente tem uma IA. |
| Responde só em texto | O servidor não tem Voz dos Charms configurada, ou Ajustes › Falar respostas está em "Só texto". |

Ainda não resolveu? Abra uma issue [Algo não funciona](../../../issues/new/choose) com o relatório do Testar a placa.
