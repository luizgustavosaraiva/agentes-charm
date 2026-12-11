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

## Testes

O passo `quick` confere as respostas rápidas (trocar, escolher, voltar, refazer e enviar, nas três telas). O passo `decisions` do Charm virtual (`bun sim/test.ts --fake --board <placa>`) manda um pedido de cada forma, confere
a resposta que o Charm envia e salva a tela de cada um, inclusive as miniaturas com todos os acessórios.
