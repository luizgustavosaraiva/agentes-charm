# Próximos passos

O que está planejado para o Charm, na ordem em que deve vir. Cada item ganha o seu lugar no [CHANGELOG](CHANGELOG.md)
quando chega; o que já chegou diz o que ainda falta.

**Validação em aparelho da ligação (0.25.0):** conversar em ambiente silencioso e com ruído
nas duas placas, ouvir o início das palavras, testar mudo e interrupção e medir a RAM interna mínima no log.
Com a opção experimental, comparar níveis antes/depois do AEC, atraso da referência e custo por bloco em
diferentes volumes. Confirmar que a voz do agente não abre um novo turno sozinha.

## 1. Animação do agente

**Feito (0.23.0 no [CHANGELOG](CHANGELOG.md)):** o agente da tela principal em camadas (sombra, corpo, acessório e
olhos, cada plano com o seu deslocamento) flutuando sobre a sombra, a 12 quadros por segundo parado e 20 quando algo
acontece, enviando só o retângulo que mudou. Falta: medir na placa (os números do CHANGELOG são do computador e de
estimativa; o Charm já manda `fps`, `frameUs`, `sentFps` e `sentKpx` a cada minuto) e ajustar as taxas pelo que a
bateria mostrar; levar as camadas à figurinha e à resposta.

O plano original:

O agente da tela hoje é desenhado em quadros parados (pose, olhos, piscar, figurinhas). A ideia é dar a ele a mesma vida
do app: um desenho em camadas (corpo, olhos, acessório, sombra) que se movem com um pouco de profundidade, como um 3D
feito de planos.

- Medir antes de decidir: quanto de CPU e de RAM cada quadro custa, em que taxa (o alvo é 20 a 30 quadros por segundo
  só na área do agente) e o efeito na bateria.
- Redesenhar só o retângulo que mudou, nunca a tela inteira.
- Desligar a animação quando a tela dorme, e reduzir com a bateria baixa.

## 2. Telas de vários tamanhos e formatos

**Feito (0.23.0 no [CHANGELOG](CHANGELOG.md)):** a porta diz a tela, e o resto sai dela: a letra pela densidade
(escolhida na compilação, cada binário só com a sua), a organização pela forma (quadrada, deitada com o agente à
esquerda, redonda dentro do círculo), o agente em passos inteiros da arte e os toques de pelo menos 7 mm (veja "A tela"
em [ARQUITETURA.md](ARQUITETURA.md)). O Charm virtual tem os perfis de teste `redonda-466` e `deitada-240x135`, e os
testes tocam nos botões pelo nome. Falta:

- **A placa redonda de verdade:** o driver do painel (CO5300/SH8601 por QSPI) e do toque, e o `boards/<placa>/`,
  quando a placa chegar (o modelo ainda não está definido).
- O cuidado com o "burn-in" do AMOLED (mover um pouco o que fica parado).
- A redonda usa o círculo inteiro só na tela principal; as outras telas ficam no quadrado de dentro.
- Nas telas de 240, as opções empilhadas dos pedidos (passo de 38 unidades, 4,4 mm) e, na deitada, os botões dos
  pedidos e dos apps ficam abaixo de 7 mm: não há altura para mais sem mudar o desenho de 240, que ficou idêntico.
- ~~O agente menor com informações em volta~~ **feito (0.24.0):** Ajustes › Tela principal › "Com relógio" (veja
  [DECISOES.md](DECISOES.md#a-tela-principal-com-relógio)). Falta: ver na placa (a OTA é manual), o cuidado com o
  "burn-in" na redonda AMOLED (a hora e o cartão ficam parados) e, se a pessoa pedir, abrir o lembrete tocando no
  cartão.

O plano original:

- A porta diz o tamanho e o formato da tela (`board()`: largura, altura, redonda ou não, raio útil), e o núcleo deixa
  de usar números fixos.
- Um plano de layout por tela, como o `dec_plan` das decisões: as telas descrevem as áreas (cabeçalho, conteúdo,
  botões) e o plano as encaixa no retângulo ou no círculo útil.
- Na tela redonda, nada importante nos cantos: texto e botões dentro do círculo, rolagem vertical.
- AMOLED: fundo preto de verdade economiza bateria, e o brilho e o "burn-in" pedem cuidado com o que fica parado.
- O Charm virtual ganha o perfil de cada tela, para testar sem a placa.

## 3. Menu de ícones

**Feito (0.23.0 no [CHANGELOG](CHANGELOG.md)):** a grade de toque com os ícones em pixel art e dither, nas cores
dos agentes; abre deslizando para cima (ou segurando o PLUS) e anda também pelos botões (veja "As telas e o menu de
ícones" em [ARQUITETURA.md](ARQUITETURA.md)). **Feito (0.24.0):** a página acompanha o dedo, e o menu e os apps entram
deslizando (veja "As transições" em [ARQUITETURA.md](ARQUITETURA.md) e os trade-offs em
[DECISOES.md](DECISOES.md#transições)). Falta: medir as transições na placa (os números são do computador e de
estimativa pelo SPI) e ícones para os apps que vierem depois.

O plano original:

Um menu de tela inteira, de toque, como o de um celular: uma grade de ícones bonitos, no estilo do agentes.chat (pixel e
dither, mas moderno), para chegar a tudo sem decorar botões.

- Ícones para Wi-Fi, bateria, volume, atualização, encontrar, ajustes, sobre, e os apps abaixo.
- Arrastar para os lados troca a página; um toque abre; deslizar para baixo volta.
- Os ícones desenhados uma vez em pixel art (como o avatar em `brand/`) e guardados no firmware.

## 4. Apps do Charm

**Feito no Charm (0.23.0 no [CHANGELOG](CHANGELOG.md)):** Relógio com alarme, Cronômetro, Temporizador e
Calorias (veja "Os apps" em [ARQUITETURA.md](ARQUITETURA.md)). Falta no servidor (agentes.chat):

- ~~Anunciar `"note"` e aceitar `{ "type": "note", "agentId", "app", "text" }`~~ **feito no servidor (lab):** a anotação
  entra na DM como mensagem da pessoa "via Charm" (com `meta.via.app`), e uma recusa aparece na tela de falha do
  agente com o motivo.
- ~~Ler o `"app"` do `talk.start`~~ **feito no servidor (lab):** o agente lê junto da fala para que serve o app; a soma
  das calorias do dia fica na página da pessoa no caderno do agente (`notebook_write`), no servidor.
- ~~Lembretes que o agente marca~~ **feito (0.24.0 e servidor do lab):** o frame `reminder`, a ferramenta
  `charm_reminder` e o app Lembretes (veja [DECISOES.md](DECISOES.md#lembretes)). Falta: provar na placa.
- ~~O fuso vem fixo (Brasília)~~ **feito (0.24.0 e servidor do lab):** o fuso da pessoa (ou do workspace) no `ready`.

O plano original:

Pequenos apps que só fazem sentido num aparelho de bolso, sempre com um agente junto:

- **Cronômetro com o agente**: contar uma tarefa ou um treino, e o agente anota o tempo na conversa.
- **Contador de calorias**: dizer o que comeu, o agente soma e guarda o dia.
- **Funções de relógio**: hora, alarme, temporizador, lembretes que o agente marca.

Cada app é uma tela do núcleo que conversa com o agente pelo mesmo socket; o que precisa de memória longa fica no
servidor, nunca só no aparelho.

## 5. Respostas rápidas de várias etapas

**Feito (0.23.0 no [CHANGELOG](CHANGELOG.md)):** a tela própria (uma pergunta por tela, a conferência com
Refazer e Enviar) no firmware e no servidor do lab, com o protocolo em [DECISOES.md](DECISOES.md#respostas-rápidas).
Falta: provar na placa; uma pergunta com mais de 4 opções (rolagem) continua no app.

O plano original:

Hoje uma pergunta de escolha com mais de 4 opções, ou várias perguntas em sequência, vai para o app ("2 perguntas em
sequência: responda no app"). A ideia é uma tela própria de respostas rápidas (quick actions): as perguntas uma depois da
outra, cada uma com suas opções, respondidas só com toques, sem digitar nada. Vale só para perguntas que são todas de
escolha; uma que pede resposta escrita continua no app.

Antes de começar cada item, consultar [`REFERENCIAS.md`](REFERENCIAS.md): o Muse Gadget SDK e o Hermes Gadget SDK
já resolvem parte dessas dúvidas (pinagem, telas redondas, escala, animação).
