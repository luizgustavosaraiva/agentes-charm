# Rascunhos para o X

## Novidades da 0.12 à 0.14

Três versões, três ganhos:

- **0.12, fala em fluxo:** a resposta começa a tocar em ~0,5 s. Antes, o servidor gerava a voz inteira (quase 7 s
  numa resposta média) e o gadget baixava 1,4 MB antes da primeira palavra.
- **0.13, Opus a 24 kbps:** a mesma fala de 12,7 s caiu de 395 KB para 34 KB. Quase 12× menos dados, e o gadget fica
  viável no 4G do celular.
- **0.14, aprovações:** quando o agente precisa de você, o gadget mostra o pedido e você aprova, recusa ou responde
  falando.

## Posts curtos

1. Meu gadget de voz para agentes agora começa a responder em meio segundo. O truque: o servidor gera a voz em fluxo
   e o ESP32 toca enquanto o resto chega. Antes eram ~7 s de silêncio numa resposta média.

2. Troquei o áudio do gadget de PCM para Opus 24 kbps: 395 KB → 34 KB pela mesma resposta. Quase 12× menos dados.
   Agora dá para usar no 4G do celular sem drama.

3. Bateria no ESP32-S3: CPU caiu de 20–25% para 13–17% com a tela acesa, e com a tela apagada ele cochila (light
   sleep) com 1% de CPU, sem perder a conexão: o Wi-Fi acorda a cada ~300 ms, e qualquer botão acorda na hora.

4. O que mais economizou bateria não foi código de energia: foi **não acordar à toa**. O servidor só manda ao gadget
   o que vem de conversas feitas por ele. Se eu converso pelo app, o gadget no bolso continua dormindo.

5. Agentes agênticos pedem permissão. Agora o gadget mostra o pedido ("Criar o agente Ícaro?") e eu aprovo com um
   toque, recuso, ou seguro e respondo falando.

6. Bug da semana: o gadget reiniciava no fim de toda resposta falada. Era um uso depois de liberar: a cópia de um
   evento soltava o áudio que ainda estava tocando. Uma linha corrigiu. Contagem de referências salva vidas.

7. Quando um agente consulta outro, eu ouvia a conversa inteira entre eles, com avisos internos em inglês. Agora só
   quem eu chamei responde. Ele pode até contar o que o colega disse, mas fala uma voz só.

## Números para citar

| | Antes | Depois |
|---|---|---|
| Início da resposta falada | ~7 s + download | ~0,5 s |
| Tamanho de 12,7 s de fala | 395 KB | 34 KB |
| CPU com a tela acesa | 20–25% a 240 MHz | 13–17%, 80–240 MHz |
| Tela apagada | chip acordado | cochilo, 1% de CPU |
| Voz → texto no servidor | | ~0,8 s |

## Da 0.11 à 0.16: post principal e respostas

Formato changelog, para quem não é técnico. O post principal resume; cada resposta é uma versão. Em **Mídia**, o
que anexar.

### Post principal

Meu gadget de voz para conversar com agentes de IA evoluiu muito da versão 0.11 até a 0.16: mais bateria, resposta
quase na hora, aprovações pela tela, animação mais leve, atualização e escolha de voz pelo app e print da tela.

O que mudou em cada versão 👇

**Mídia:** foto do gadget na mão, com um agente na tela.

### Respostas

**1. Versão 0.11: mais bateria**

O gadget agora economiza energia sozinho: diminui o ritmo quando não tem nada para fazer e cochila com a tela
apagada, sem perder a conexão.

Também dá para desistir de uma mensagem de voz no meio: desliza na tela e nada é enviado.

**Mídia:** vídeo curto segurando o botão, falando, deslizando e aparecendo "Cancelado · nada foi enviado".

**2. Versão 0.12: resposta quase na hora**

Antes, o agente montava o áudio inteiro antes de começar a falar: uns 7 segundos de silêncio. Agora a voz começa em
meio segundo, e o resto vai chegando enquanto ele fala.

**Mídia:** vídeo de uma pergunta e a resposta, de preferência com um cronômetro na tela. É o vídeo que mais
impressiona.

**3. Versão 0.13: 12 vezes menos internet**

A voz agora chega comprimida: uma resposta de 13 segundos caiu de 395 KB para 34 KB. Dá para usar o gadget no 4G do
celular sem gastar o plano.

**Mídia:** imagem simples com o antes e depois (395 KB → 34 KB).

**4. Versão 0.14: aprovar pelo gadget**

Quando o agente precisa da sua permissão, por exemplo "Criar o agente Ícaro?", o pedido aparece na tela. Você aprova
ou recusa com um toque, ou responde falando.

**Mídia:** vídeo do pedido chegando e você aprovando (se der, mostre também a resposta por voz).

**5. Versões 0.14.1 a 0.14.3: correções**

- A tela de aprovação não trava mais os botões.
- O toque na tela volta sozinho se parar de responder.
- O aviso de que o agente respondeu virou uma legenda verde, sem cobrir o rosto dele.

**Mídia:** print do gadget com a legenda "Respondeu · toque para ler" (sai pelo Ver tela do app).

**6. Versão 0.15: animação mais leve**

Os agentes se mexem do mesmo jeito, mas o gadget gasta metade do processamento para desenhar: de 13–17% para 8%.
Menos esforço, mais bateria.

**Mídia:** vídeo curto dos agentes animados, trocando de um para outro.

**7. Versão 0.15.2: atualizar pelo app**

Tem versão nova? Um clique no agentes.chat e o gadget se atualiza sozinho. Se a versão nova der problema, ele volta
para a anterior em 3 minutos, sem você fazer nada.

**Mídia:** print da página Dispositivos com o menu ⋯ aberto em "Atualizar".

**8. Versão 0.15.2: escolher a voz**

Agora dá para escolher a voz dos agentes nas configurações: o provedor, a voz (cada uma com o seu estilo, como
"Firme" ou "Simpática") e ouvir antes de salvar.

**Mídia:** print da tela "Voz dos gadgets" com a lista de vozes aberta. Um vídeo clicando em Ouvir também fica bom.

**9. Versão 0.16: ver a tela do gadget pelo app**

Dá para ver no computador o que está na tela do gadget, até ao vivo. Ajuda a testar e a fazer tutoriais. E só gasta
bateria enquanto alguém está olhando.

**Mídia:** gravação da tela do computador com "Ao vivo" ligado e você mexendo no gadget ao lado.

**10. Versão 0.16.1: texto mais bonito** (publicar depois de instalar e conferir)

O espaço entre as letras e as palavras ficou igual ao do app. Antes, algumas palavras ficavam quase grudadas.

**Mídia:** dois prints ampliados da mesma frase, antes e depois.
