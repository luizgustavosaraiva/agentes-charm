# Charm virtual

O firmware de verdade (`firmware/core/`), compilado para o computador com a porta `firmware/ports/sim/`, numa
biblioteca (`firmware/build/sim/libagsim.so`). Um hospedeiro em Bun (`host.ts`) faz o papel da placa:

- **Rede de verdade:** o WebSocket e o HTTP saem para o servidor agentes.chat (por padrão o lab local,
  `http://127.0.0.1:3300`; outro só com `--server`).
- **Tela:** uma página local (`http://127.0.0.1:3399/`) mostra o painel no tamanho do perfil. O mouse é o dedo: tocar, segurar,
  deslizar. Botões BOOT, PLUS e PWR na página (ou Espaço, P, O); os que a placa não tem não aparecem.
- **Microfone:** segure "Microfone do computador", ou ponha um WAV na fila e segure BOOT enquanto ele "fala".
- **Alto-falante:** cada fala vira um WAV em `<estado>/audio/` e toca na página.
- **Wi-Fi:** uma caixa liga e desliga a rede (o Charm mostra o motivo e reconecta).
- **Estado:** o que a placa guarda na flash fica em arquivos (`<estado>/kv/`), então pareamento e ajustes
  sobrevivem a reiniciar. Uma atualização OTA grava `<estado>/update.bin` e reinicia o processo.
- **Perfil da placa:** lido do mesmo `firmware/boards/<placa>/board.h` que o firmware usa. Ou um perfil de teste de
  `sim/perfis/` (uma tela de placa que ainda não chegou, como a redonda AMOLED `redonda-466`): a página mostra a tela
  no tamanho e no formato dela, e o print marca de cinza o que fica fora do círculo.

## Uso

```sh
sim/build.sh                                   # compila a biblioteca (gcc e libopus)
bun sim/host.ts --board spotpear-154-muma      # com janela: abra http://127.0.0.1:3399/
bun sim/host.ts --board waveshare-154 --headless --state /tmp/Charm-a --port 3410
```

Opções: `--board` (uma pasta de `firmware/boards/` ou um perfil de `sim/perfis/`), `--server`, `--state` (padrão
`~/.agentes-charm-sim/<placa>`), `--port` (a página; o quadro usa a porta seguinte), `--headless`.

`AGSIM_VERSION=0.0.1 sim/build.sh` faz o aparelho se dizer de uma versão antiga, para o servidor oferecer a
atualização.

## Testes

Sem lab nem conta, contra o servidor de teste do repositório (`sim/fake-server.ts`, o que o CI roda em toda PR):

```sh
sim/build.sh
bun sim/test.ts --fake --board spotpear-154-muma
```

Contra um servidor agentes.chat de verdade (o mesmo protocolo, os mesmos passos):

```sh
AGSIM_VERSION=0.0.1 sim/build.sh
bun sim/test.ts --board spotpear-154-muma --server http://127.0.0.1:3300 --login-file conta-de-teste.txt
```

O arquivo de login tem as linhas `email:` e `senha:` de uma **conta de teste**: ela aprova o pareamento e pede a
atualização, como uma pessoa no app. No servidor de teste quem aprova é o próprio teste (`POST /_fake/approve`). Os
passos (`--only pair,talk,…` para escolher; os outros dependem de `pair`):

| Passo | O que confere |
|---|---|
| `pair` | o código aparece, a conta aceita, o Charm entra no workspace (e sobe a fala em Opus, se o servidor aceita) |
| `find` | "Encontrar dispositivo": o pedido do app acorda a tela e o Charm diz quem procura; toca no volume máximo e alto; para pelo toque, por um botão, pelo Parar do app e (no servidor falso) sozinho no limite, e cada parada chega ao servidor, menos a do app |
| `talk` | escolhe o agente (`--agent`, padrão Lodi) deslizando, fala `fixtures/pergunta.wav` segurando BOOT, o servidor transcreve, a resposta abre na tela e a fala toca |
| `swipe-close` | deslizar para baixo fecha a resposta |
| `call` | servidor falso: liga por toque e por BOOT, verifica os alvos, cancela uma fala com Mudo, envia dois turnos Opus por VAD, interrompe por BOOT ou toque e confere o encerramento pelos dois lados e a compatibilidade com servidor antigo |
| `apps` | Cronômetro: inicia, pausa e anota o tempo (servidor de teste: o `note` chega e o agente responde; servidor de verdade: a tela pede para falar o tempo); Temporizador de 30 s toca e para pelo toque; Calorias: a fala sai com `"app": "calorias"` e a resposta abre; Relógio: mudar a hora do alarme o liga e guarda |
| `menu` | deslizar para cima abre o menu de ícones (a grade que coube na tela); abre o Volume pelo toque, volta, passa a página e fecha deslizando para baixo |
| `note` | (servidor falso) uma anotação do Cronômetro que o servidor recusa: a tela de falha do agente ("Não anotei") mostra o motivo inteiro |
| `quick` | (servidor falso) respostas rápidas de 3 perguntas: troca e escolhe (PLUS e BOOT, ou o toque), volta uma pergunta, confere, refaz e envia; as respostas chegam juntas (`choices: [1, 2, 0]`) |
| `no-ai` | um agente sem IA (ou que não atende esta pessoa, `--kept`) mostra o motivo, e falar com ele volta com o aviso |
| `wifi` | sem rede, a tela diz por quê; com rede, volta a conversar |
| `selftest` | abre Ajustes › Testar a placa e faz o que a tela pede (cores, botões do perfil, toque, fala, som); confere a linha `AUTOTESTE` sem nenhuma falha |
| `home-info` | (servidor falso) Ajustes › Tela principal pelo toque (segurando a hora): a tela com relógio sem e com lembretes, texto longo, "Te chamo pelo Charm", terminou, lembrete perdido, Sem IA, sem Wi-Fi, bateria fraca, ouvindo e falando; confere que o agente continua animado e volta ao agente grande segurando a hora grande |
| `telas` | (servidor falso) as telas dos agentes e o Mural: o Mural vazio pelo menu; uma lista abre sozinha, o toque marca e, ao sair, o `view.done` chega e a tela volta confirmada; a lista longa em páginas, a toda marcada, cartões de 4 e 6 linhas; o passo a passo passa deslizando e o timer do passo toca com o nome; timers com nome (1 e 4), um tocando, calado virando para baixo (ou pelo toque); o Mural cheio com as 3 mais novas; sem internet a tela abre do Mural, marca, e o que mudou vai quando a conexão volta; o agente fecha uma tela |
| `ota` | o app pede a atualização, o Charm baixa a imagem da sua placa, confere e grava, reinicia e volta |

Os passos tocam nos botões **pelo nome**: cada tela do núcleo registra os botões que desenhou (o nome e a área, em
pixels), e `/api/state` os traz em `targets`, junto com o plano da tela (`plan`: onde o quadro cai, a unidade e o
tamanho em unidades). Os gestos (deslizar, tocar em qualquer lugar) estão no desenho de 240×240 e vão para a mesma
proporção do quadro de cada tela. O mesmo passo vale na tela de 240, na redonda de 466 e na deitada de 240×135.

O teste só mexe no Charm que ele mesmo pareou (pelo id que o pareamento devolve) e o remove da conta no fim: a
mesma conta pode ter aparelhos de verdade, que não recebem nada. Telas de cada passo e o registro ficam em
`sim/out/<placa>/`.

A API do hospedeiro (para outros roteiros): `GET /api/state` (com `plan` e `targets`), `/api/targets`, `/api/screen.png`, `/api/frames` (quadros de texto do
servidor e os enviados), `/api/http`, `/api/notes`; `POST /api/touch {down,x,y}`, `/api/button {button,pressed}`,
`/api/mic {wav}`, `/api/wifi {up, ssid?}` (`ssid` leva o Charm a outra rede, que fica salva, para os lugares),
`/api/advance {seconds}` (o relógio interno anda: os 10 min longe de um lugar, as 4 h de tela apagada; a hora certa
não muda), `/api/power {mv,percent,charging,usb}`, `/api/quit`.

## Como funciona

`firmware/ports/sim/` implementa o contrato de `firmware/ports/include/` com pthreads e arquivos. O que o núcleo
pede para fora (abrir o WebSocket, enviar, um pedido HTTP, som, registros) entra numa fila que o hospedeiro esvazia
(`agsim_next`); o que vem de fora (dados do servidor, respostas HTTP, toque, botões, microfone) entra pelas funções
`agsim_*` de `firmware/ports/sim/agsim.h`. O hospedeiro chama a biblioteca por `bun:ffi`.

O que o simulador não cobre: os drivers da placa (SPI, I2S, I2C, o rádio), o sono e o consumo, o portal de Wi-Fi no
celular (no simulador a rede já está configurada) e o tempo real do processador. Isso continua sendo testado na
placa.
