# Decisões no Charm

Um agente às vezes espera a pessoa: aprovar um comando, criar um agente que propôs, mudar uma configuração, escolher
entre opções. O Charm mostra esses pedidos para que o trabalho não pare quando a pessoa só tem o Charm por perto. Quando
não é seguro decidir numa tela de 240×240 com dois botões, o Charm diz o motivo e manda abrir o app.

Quem decide se um pedido pode ser resolvido no Charm é o **servidor**. O firmware só obedece ao que vem no pedido: nunca
libera algo que o servidor não liberou.

## Quando um pedido vai ao Charm

O Charm é um **caminho** de conversa, não um espelho do chat. Conversa iniciada no app, na web ou no WhatsApp fica lá;
conversa feita pelo Charm é respondida no Charm.

- Um pedido (aprovação, proposta, pergunta ou escolha, localização, comando de missão, item do inbox) só vai ao Charm
  quando a **última mensagem da pessoa na conversa com aquele agente veio pelo Charm**. Pedido feito enquanto a pessoa
  escreve pelo app, em outro canal ou por trabalho em segundo plano fica no app.
- A origem é a do servidor: a mensagem que sai do Charm leva `meta.via` com `gadgetId`, e o app mostra "via Charm" ao
  lado do nome, com o mesmo selo de "via Claude Code" dos apps conectados.
- **Única exceção, "me chame pelo gadget".** Quando a pessoa pede a um agente (por voz ou texto, em qualquer canal) algo
  como "estou saindo, o que precisar me chame pelo gadget", o agente liga esse modo com a ferramenta `call_me_on_charm`.
  Daí em diante tudo o que esse agente pede, inclusive de trabalho em segundo plano e missões, vai também ao Charm, que
  mostra "Te chamo pelo Charm" sob o rosto do agente. O modo desliga sozinho quando a pessoa volta a falar com o agente
  por outro canal que não o Charm. Não há botão para isso no Charm.
- O agente entende "Charm", "gadget", "aparelho" e "dispositivo" como a mesma coisa, e desliga o modo quando a pessoa
  pede ("voltei", "pode parar de me chamar pelo Charm"). Ao ligar, ele avisa que escrever de novo pelo computador
  desliga. Enquanto ligado, o pedido vai ao Charm **e** continua no app; respondido num, some do outro.
- **Threads.** Uma thread da conversa com o agente segue a mesma regra, inclusive o que o trabalho em segundo plano pede
  nela. No Charm, o pedido traz a thread em `where` ("Thread: <título>"). Escolher uma opção (`choice:n`) responde o
  cartão onde ele está, com a resposta na thread; o que a pessoa fala livremente pelo Charm continua indo para a conversa
  direta. Pergunta que pede resposta em palavras numa thread fica no app (`open_app`): responder thread por voz ainda
  não existe.
- **Ao conectar (ou quando o servidor reinicia)** o Charm recebe de novo só o que está aberto no app agora e que foi
  pedido pelo caminho do Charm **no momento em que foi pedido**: a última mensagem da pessoa naquela conversa, antes do
  pedido, veio por este Charm, ou o modo "me chame pelo gadget" já estava ligado para aquele agente. Nada de outros
  agentes, outros canais ou do que foi pedido enquanto a pessoa escrevia pelo app. O "Entendi" fica guardado no banco
  do servidor (`gadget_seen`): um deploy não traz de volta o que a pessoa já viu. O firmware, por sua vez, ignora um id
  que ainda está na lista dele.
- Um pedido respondido no app sai do Charm.

## O que chega

| Pedido | Na tela | Respostas |
|---|---|---|
| Aprovação de ferramenta | o título, o motivo do agente; selo "Risco alto" em merge, deploy, apagar, pagamento | Aprovar · Recusar |
| Comando ou código | o comando literal, paginado, e onde roda (computador, pasta) | Rodar · Recusar |
| E-mail | o destinatário, o assunto e o corpo, paginados | Enviar · Agora não |
| Criar um agente | a miniatura do agente proposto, @handle, papel, "Pensa com…", canal, o que o Criar concede | Criar · Agora não |
| Criar uma equipe | quantos agentes, nomes e papéis | Criar · Agora não |
| Mudança de configuração | cada linha "de → para"; na aparência, as duas miniaturas, antes → depois | Mudar · Manter |
| Comando de missão | o comando literal | Rodar · Recusar |
| Decisão de missão, pergunta, enquete | de 2 a 4 opções, a recomendada indicada | a opção |
| Várias perguntas de escolha (respostas rápidas) | uma pergunta por tela, de 2 a 4 opções cada, e a conferência no fim | Enviar (todas juntas) · Refazer |
| Evento da agenda | título, dia, hora, com quem | Confirmar · Dispensar |
| Publicar um painel | o painel e para quem | Publicar · Manter |
| Usar um dispositivo, falar com um agente | quem pede e o quê | Uma vez · Não |
| Só no app (digitar uma chave, ajudar no navegador, conectar um app, login de IA) | o motivo | Entendi, ou só Recusar |

Nunca há "Aprovar sempre" pelo Charm, de nenhum tipo: uma regra permanente se cria no app, onde se vê o que ela cobre.

## Regras da tela

- **Cor de quem pede.** O cabeçalho e o botão de aceitar usam o degradê do agente que fez o pedido.
- **Nada às cegas.** O comando, o e-mail ou o texto vêm inteiros, paginados com 1/N. O botão de aceitar fica bloqueado
  até a última página, e a tela diz "Leia até o fim". Recusar vale sempre. Um conteúdo grande demais para paginar
  (mais de 1200 caracteres) não é mostrado pela metade: vira "abra o app".
- **Risco alto.** Um selo discreto, sem alarme, para o que não tem volta ou que o servidor não sabe classificar.
- **Vencido.** Um pedido que vence sai da fila com o aviso "O pedido venceu" (vale com o relógio acertado).
- **Voz.** Segurar BOOT e falar leva a fala para a conversa com o agente que pediu, para explicar, perguntar ou recusar
  com um motivo.

| Placa | Aceitar ou escolher | Trocar a opção | Recusar | Fechar sem decidir |
|---|---|---|---|---|
| `waveshare-154` | BOOT ou toque | PLUS | PLUS ou toque | PWR ou deslizar para baixo |
| `spotpear-154-muma` | toque (BOOT avança a página e aceita) | toque | toque | deslizar para baixo |

## Respostas rápidas

Um cartão de escolha com várias perguntas (de 2 a 5), todas de escolha e cada uma com 2 a 4 opções que cabem na tela,
é respondido no Charm só com toques: uma pergunta por tela, com "Pergunta N de M" no cabeçalho e uma barra das etapas,
e no fim a **conferência** (cada pergunta com a escolha) com "Refazer" e "Enviar". Nada vai ao servidor antes do
"Enviar": as respostas vão juntas, uma vez, e o agente recebe a resposta "via Charm" como se a pessoa tivesse
respondido o cartão no app.

- Uma pergunta com mais opções, ou com opções parecidas demais para a tela, deixa o cartão inteiro no app, e a tela
  diz qual ("Pergunta 1: 5 opções: escolha no app"). Escrever uma resposta em vez de escolher é só no app.
- Voltar: deslizar para baixo (ou PWR) volta uma pergunta, com a escolha de antes realçada; na primeira, fecha sem
  decidir (o pedido segue esperando). "Refazer" volta à primeira.
- Um Charm sem respostas rápidas (firmware anterior) recebe o cartão como "abra o app", com o motivo e o convite para
  atualizar.

| Placa | Escolher | Trocar a opção | Voltar | Na conferência |
|---|---|---|---|---|
| `waveshare-154` | BOOT ou toque | PLUS | PWR ou deslizar para baixo | BOOT envia · PLUS refaz (ou toque) |
| `spotpear-154-muma` e redonda | toque | toque | deslizar para baixo | toque em Enviar ou Refazer (BOOT envia) |

## Protocolo

O Charm anuncia `"decisions2"` em `features` no `hello`. Um servidor que não conhece esse nome manda o pedido antigo
(`title`, `detail`, `yes`, `no`), que continua funcionando; um Charm antigo continua recebendo só esse.

Servidor → Charm, os campos novos todos opcionais:

```
{ "type": "decision", "id", "kind", "agentId", "title", "detail", "yes", "no",
  "mode":   "decide" | "refuse_only" | "open_app",
  "why_app": "o motivo, quando o modo não é decide",
  "risk":   "high",
  "where":  "onde roda ou para quem vai",
  "body":   "o conteúdo literal (até 1200 caracteres)",
  "lines":  ["até 4 linhas de resumo"],
  "look":     { "color", "gradient": [top, bottom], "eyes", "accessory" },
  "lookFrom": { … a aparência de antes },
  "options":  ["de 2 a 4 opções"],
  "expiresAt": "ISO 8601" }
```

Respostas rápidas: o Charm anuncia também `"steps"`, e o servidor manda o pedido com as perguntas, sem os campos de
"abra o app":

```
{ "type": "decision", "id", "kind": "question", "agentId", "title", "detail": "", "yes": "Enviar", "no": "Agora não",
  "steps": [ { "title": "Qual olhar?", "options": ["Redondos", "Pontinhos", "Arregalados", "Felizes"] }, … ] }
```

Charm → servidor: `{"type":"decide","id","answer":"yes"|"no"}`, `{"type":"decide","id","choice":n}` para uma opção,
`{"type":"decide","id","choices":[n, …]}` para as respostas rápidas (uma por pergunta, na ordem, de uma vez), ou
`{"type":"decide","id","answer":"seen"}` para o "Entendi" (o servidor para de reenviar, o pedido segue no app). O
servidor responde `{"type":"decided","id","ok","text"}`; com `ok:false` o motivo fica na tela e o pedido continua.

## Lembretes

Um lembrete é algo que o agente marca para uma hora ("me lembra às 15h de ligar pro médico"), com a ferramenta
`charm_reminder` do servidor. Ele segue a regra do canal: só vai ao Charm se a mensagem que pediu veio do Charm, se o
modo "me chame pelo gadget" está ligado para aquele agente, ou se a pessoa pediu o lembrete no Charm. Fora disso, o
agente responde onde a pessoa está.

As decisões:

- **Quem guarda é o servidor; quem toca é o Charm.** O servidor (tabela `charm_reminders`) tem todos os lembretes
  abertos da pessoa; o Charm guarda os 8 mais próximos na flash e toca pelo próprio relógio. Assim o lembrete toca sem
  Wi-Fi e sem servidor na hora, e nada se perde quando o Charm enche ou é trocado.
- **O limite é claro e aparece:** 8 no Charm (a lista diz "N de 8 guardados no Charm"), 120 caracteres cada, 20 abertos
  por pessoa no servidor, até 366 dias à frente. Com 8 guardados, um mais cedo tira o mais tarde que só espera; o que
  sai continua no servidor e volta quando couber.
- **Charm desligado na hora:** não toca (não há como), e não fingimos que tocou. Ao ligar, com a hora certa, o lembrete
  vira perdido, com o motivo na tela e na tela principal, e o servidor é avisado (`missed`, com `why`). Até 2 minutos de
  atraso ainda toca: o Charm acabou de ligar ou de acertar a hora. Mais que isso, tocar tarde confundiria ("ligar pro
  médico" às 18h de um lembrete das 15h).
- **Sem ninguém:** toca 1 minuto e vira perdido ("Tocou 1 minuto e ninguém parou"), como o alarme.
- **Vale a escolha da pessoa.** Ok e Adiar feitos sem conexão ficam guardados no Charm e vão ao servidor quando ele
  volta; até o servidor confirmar (mandando o lembrete com a hora nova, ou o cancelamento), um reenvio antigo do
  servidor não desfaz o que ela escolheu.
- **Adiar é sempre 10 minutos**, a partir do toque: um botão só, sem escolher quanto numa tela pequena.
- Não há criar lembrete pelo Charm: pede-se ao agente, falando.

### Protocolo dos lembretes

O Charm anuncia `"reminder"` em `features` no `hello`, e o servidor no `ready`. Um Charm antigo não recebe lembretes (o
agente diz à pessoa que o Charm precisa de atualização); um servidor antigo não os manda.

```
servidor → Charm  { "type": "reminder", "op": "set", "id", "at": "ISO 8601", "text", "agentId", "agentName",
                    "missed": "off" | "late" | "unanswered" }     (missed só quando o servidor já o sabe perdido)
servidor → Charm  { "type": "reminder", "op": "cancel", "id" }
servidor → Charm  { "type": "reminder", "op": "sync", "ids": [ … ] }   os abertos agora; o resto sai do Charm
Charm → servidor  { "type": "reminder.answer", "id", "answer": "ok" | "snooze" | "missed", "at"?, "why"? }
```

Ao conectar, o servidor manda o `sync` e os `set` dos abertos; a cada mudança (marcado, cancelado, respondido), o que
mudou. A resposta do Charm é confirmada pelo eco: `ok` vira `cancel`, `snooze` volta como `set` com a hora nova,
`missed` volta como `set` com `missed`. Um id que o servidor não conhece recebe `cancel`.

## Telas dos agentes (Mural)

Um agente põe no Charm uma tela que fica: uma lista para marcar (o mercado, onde o Wi-Fi falha), um cartão com um
resumo (o da manhã), um passo a passo (receita, treino, com as mãos ocupadas) ou timers com nome (dois no fogão). É a
ferramenta `charm_show` do servidor (ADR 0309 do agentes.chat), com a mesma regra do canal dos lembretes. As decisões:

- **Quem guarda é o servidor; o Charm guarda as 3 mais novas.** O servidor (tabela `charm_views`) tem as 20 mais
  novas da pessoa; o Charm guarda 3 na flash (`mural/v0..v2`, 6 KB juntas, a mais velha sai para caber) e as abre sem
  conexão, pelo app Mural. Cada tela cabe sempre: o servidor limita os textos a 5.000 bytes.
- **Abre sozinha só onde não atrapalha.** Por cima da tela principal ou de uma resposta, a tela nova abre (com o som
  de resposta); por cima de uma ligação, de um pedido ou da procura, espera no Mural, com "No Mural: «…»" na legenda.
  Com uma tela aberta, a resposta e o pedido que chegam esperam ela fechar, com um aviso no alto ("Lodi respondeu ·
  p/ baixo lê"); a procura fecha a tela e toca.
- **Vale o que a pessoa marcou.** Ao sair da tela, o que ela mudou vai ao servidor (`view.done`, valores absolutos:
  mandar de novo não muda nada); sem conexão, fica no Charm e vai quando ela volta. O servidor manda a tela de volta
  como confirmação; até uma tela com o mesmo id dizer o mesmo, a escolha da pessoa vale. A tela igual que chega logo
  depois de um `view.done` é essa confirmação (não abre de novo); a mesma tela mais tarde é o agente mostrando outra
  vez, e abre.
- **Do tamanho do dedo.** Cada item da lista tem 7 mm de altura (3 por página nas telas de 240 px), com a caixa de
  marcar à esquerda; a lista abre na página do primeiro por marcar. O cartão escolhe a maior fonte em que as linhas
  cabem inteiras; se nem a menor dá, cada linha ganha as quebras que couberem e o resto termina em reticências.
- **Passo a passo com as mãos ocupadas.** Deslizar passa (e volta); PLUS passa; chacoalhar passa nas placas com
  acelerômetro. Um passo com timer mostra "Iniciar timer", que toca com o nome do passo ("Passo 2 · Bolo de cenoura").
  Depois do último, "Pronto!" e Recomeçar. O passo onde a pessoa parou vai ao agente ao sair.
- **Timers com nome ao lado do Temporizador.** Até 4 ao mesmo tempo (`timers.c`), sem mexer no temporizador do app;
  começam quando a tela chega, tocam pelo `clocks_tick()` com o nome deles e se calam virando o Charm para baixo, como
  o alarme. Contam pelo relógio do Charm: desligado, ele os esquece (a tela continua no Mural, pronta para começar).
- **Fechar é do agente.** `view.close` tira a tela do Charm; um Charm que estava desligado recebe o fechamento ao
  conectar.

### Protocolo das telas

O Charm anuncia `"views"` em `features` no `hello`, e o servidor no `ready`. Um Charm antigo não recebe telas (o
agente sugere a atualização); um servidor antigo não as manda, e o Mural diz isso.

```
servidor → Charm  { "type": "view", "id", "kind": "list", "agentId", "agentName", "title",
                    "check": true, "items": [ { "id", "text", "done" } ] }                      até 30 itens
servidor → Charm  { "type": "view", …, "kind": "card", "lines": [ { "icon"?, "text" } ], "footer"? }   até 6 linhas
servidor → Charm  { "type": "view", …, "kind": "steps", "current": 0, "steps": [ { "text", "timer_s"? } ] }
servidor → Charm  { "type": "view", …, "kind": "timers", "timers": [ { "id", "label", "seconds" } ] }   até 4
servidor → Charm  { "type": "view.close", "id" }
Charm → servidor  { "type": "view.done", "id", "changes": [ { "item", "done" } ], "step"? }
```

Os ícones do cartão: `calendar`, `clock`, `check`, `alert`, `sun`, `rain`, `cloud`, `agent`. `step` igual ao número de
passos: a pessoa terminou.

## Transições

O menu acompanha o dedo e as telas entram deslizando. Os trade-offs:

- **Copiar, não redesenhar.** O deslize copia o quadro já desenhado para a posição de cada passo (`display_blit`), sem
  buffer extra: o custo é só o SPI. O arrasto do menu desenha cada página uma vez (a do lugar sai do próprio quadro) e
  só as copia deslocadas: 6 µs por passo no computador, contra 146 µs de redesenhar a grade pontilhada. O preço são
  2 × 112,5 KB de PSRAM só enquanto o dedo arrasta; sem memória, a página troca ao soltar, como na 0.23.0.
- **Poucos passos.** 4 passos com ease-out, pelo menos 16 ms cada: numa tela por SPI a 40 MHz, uma tela inteira leva
  ~23 ms, e mais passos só alongariam a transição. A barra de status não anda (seria enviada de novo a cada passo).
- **Curtas.** Cerca de 75 a 80 ms na placa para abrir o menu (estimativa pelo SPI; no simulador, 48 ms): rápido o
  bastante para não atrasar quem já sabe o caminho.
- **Desligadas** com a tela apagada (não há quem veja) e com a bateria fraca (20% ou menos, fora do USB), como a
  animação do agente: a tela troca direto.
- **Só o necessário vai ao painel.** O arrasto envia só as linhas da grade; o realce do toque, só o ícone tocado.
- O que não foi feito: arrastar a tela principal ou os apps (só o menu tem páginas), e animar com a tela da redonda
  inteira (o deslize se limita ao quadro de desenho).

## A tela principal com relógio

A tela principal pode mostrar o agente menor com informações em volta: a hora grande, a data, o próximo lembrete, o
Wi-Fi e a bateria, e, como sempre, o nome do agente e a linha de estado ("Sem IA", "Te chamo pelo Charm", "Lembrete
perdido · toque para ver"). As decisões:

- **A pessoa escolhe, e o padrão não muda nada.** Ajustes › Tela principal: "Agente" (o agente grande, como sempre) ou
  "Com relógio". Fica guardado na flash junto dos outros ajustes (um campo novo no fim do registro `ajustes/v2`: quem
  atualiza lê o registro antigo, mais curto, e fica com o padrão). Ninguém vê a tela mudar sem ter pedido. Não há
  gesto escondido para trocar: um toque errado não muda a tela de ninguém.
- **O agente menor não perde a pixel art.** Com lugar para a arte (116 px), o passo inteiro dela, como o agente grande
  (`ui_avatar_scale`): a arte de 116 px na redonda de 466 (o grande usa 232). Nas telas onde nem a arte cabe no
  tamanho pedido (as de 240 px), o agente é desenhado num lado múltiplo de 16, a grade dos acessórios, para cada pixel
  da arte virar o mesmo número de pixels: 64 px nas quadradas e na de 320×240, 48 px na deitada (`ui_avatar_fit`). O
  alvo é até ~9 mm de lado (`HOME_SMALL_UM`); o grande tem 13 mm nas telas de 1,54".
- **A organização sai da forma, como nas outras telas.** Quadrada: a hora no alto, o agente à esquerda com o nome e a
  legenda ao lado, o cartão do lembrete e os pontos embaixo. Deitada: o agente à esquerda e, à direita, a hora, o
  nome, a legenda, o lembrete numa linha e os pontos. Redonda: a mesma pilha da quadrada, centrada no círculo, cada
  faixa conferida pela corda dela (nada nos cantos). A de 320×240 mostra os dois próximos lembretes, em vez de esticar.
- **O estado vem antes do lembrete.** Uma legenda que não cabe nas linhas dela ("Ouvindo · solte envia · deslize p/
  baixo cancela", um erro do Wi-Fi) toma o lugar do lembrete enquanto dura; o que ainda assim não couber termina em
  reticências, nunca por cima de outra coisa. O lembrete perdido aparece na legenda, como na tela de sempre.
- **Sem hora certa, o motivo.** No lugar da hora: "Sem hora certa · conecte o Wi-Fi" (âmbar) ou "Acertando a hora pela
  internet…". A hora e a data vêm no fuso que o servidor manda.
- **Leve.** A tela inteira é desenhada no quadro a cada minuto que vira e a cada 10 s (a bateria, o Wi-Fi), e ao painel
  vai só o retângulo que mudou; a animação limpa e redesenha só a coluna do agente, menor que a do agente grande. Na
  memória, ~1,4 KB de PSRAM (o que a tela mostra, duas cópias) e nada de RAM interna além de 16 bytes.
- **Toques.** Segurar a hora grande abre os Ajustes, como segurar a hora pequena na tela de sempre; o alvo tem pelo
  menos 7 mm de altura. O resto da tela responde como sempre (tocar no agente traz a última conversa, deslizar troca de
  agente ou abre o menu). O cartão do lembrete não é um botão: os lembretes se abrem pelo app Lembretes.

## A ligação

A conversa continua na DM do agente escolhido, por turnos, com os mesmos serviços de transcrição e voz.
Não é uma conexão permanente com outro modelo. O botão de ligar depende do anúncio do servidor, e o
cancelamento de eco é opcional: a conversa por turnos não depende da qualidade da referência elétrica.
Os buffers de captura e reprodução são separados para permitir leituras durante a reprodução. O histórico
de áudio, as medidas de eco e o texto da ligação ficam na PSRAM. O AEC só é criado ao atender com a opção ligada.

## Testes

O passo `home-info` liga a tela principal com relógio pelos Ajustes, salva a tela de cada estado (sem e com
lembrete, texto longo, "Te chamo pelo Charm", lembrete perdido, Sem IA, sem Wi-Fi, bateria fraca, ouvindo e falando),
confere que o agente continua animado e volta ao agente grande segurando a hora grande. O passo `reminders` confere os lembretes (adiar, Ok, sem Wi-Fi, atrasado, desligado, cancelar, o limite de 8 e
ninguém parou), `tz` o fuso e `motion` as transições. O passo `quick` confere as respostas rápidas (trocar, escolher, voltar, refazer e enviar, nas três telas). O passo `decisions` do Charm virtual (`bun sim/test.ts --fake --board <placa>`) manda um pedido de cada forma, confere
a resposta que o Charm envia e salva a tela de cada um, inclusive as miniaturas com todos os acessórios.
