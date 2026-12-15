# Skill da Alexa (protótipo)

Um Echo conversa com o assistente do agentes.chat como um Charm: a skill pareia com o código do Charm
(Configurações › Dispositivos) e o servidor responde em `POST /api/alexa` (ADR 0307 no servidor do lab, só com
`ALEXA_SKILL_ID`).

- `skill-package/skill.json`: o manifesto (endereço do charmlab, tela APL).
- `skill-package/interactionModels/custom/pt-BR.json`: "agentes" como nome de invocação; `FalarIntent` pega a frase
  inteira, `EsperarIntent` ("pronto", "e aí") confirma o pareamento ou busca a resposta que demorou.

Criar ou atualizar com o ASK CLI (`ask configure` uma vez):

```
ask smapi create-skill-for-vendor --manifest "file:skill-package/skill.json"
ask smapi set-interaction-model -s <skill-id> -l pt-BR --interaction-model "file:skill-package/interactionModels/custom/pt-BR.json"
ask smapi set-skill-enablement -s <skill-id> -g development
```
