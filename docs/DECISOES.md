# Decisões no Charm

Um agente às vezes espera a pessoa: aprovar um comando, criar um agente que propôs, mudar uma configuração, escolher
entre opções. O Charm mostra esses pedidos para que o trabalho não pare quando a pessoa só tem o Charm por perto. Quando
não é seguro decidir numa tela de 240×240 com dois botões, o Charm diz o motivo e manda abrir o app.

Quem decide se um pedido pode ser resolvido no Charm é o **servidor**. O firmware só obedece ao que vem no pedido: nunca
libera algo que o servidor não liberou.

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

Charm → servidor: `{"type":"decide","id","answer":"yes"|"no"}`, `{"type":"decide","id","choice":n}` para uma opção, ou
`{"type":"decide","id","answer":"seen"}` para o "Entendi" (o servidor para de reenviar, o pedido segue no app). O
servidor responde `{"type":"decided","id","ok","text"}`.

## Testes

O passo `decisions` do Charm virtual (`bun sim/test.ts --fake --board <placa>`) manda um pedido de cada forma, confere
a resposta que o Charm envia e salva a tela de cada um, inclusive as miniaturas com todos os acessórios.
