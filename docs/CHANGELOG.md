# Changelog do firmware

Firmware próprio, em ESP-IDF, para um Charm de voz de bolso que conversa com os agentes de um servidor agentes.chat
(Cloud ou self-hosted). Um código para várias placas, com um binário por placa (veja [PLACAS.md](PLACAS.md)). Placa de
referência: Waveshare ESP32-S3 com tela de 1,54" (240×240, ST7789), touch CST816, microfones ES7210, alto-falante
ES8311, bateria Li-ion, 8 MB de PSRAM e 16 MB de flash.

Todas as versões abaixo foram feitas em um dia e meio de laboratório, testadas no aparelho a cada passo.

---

## 0.27.2 · 2026-12-20 · Mais memória livre

- **Firmware otimizado.** O Charm passa a ser compilado para desempenho, não para depuração: o firmware ficou 11 KB
  menor e sobram 5 KB a mais de RAM interna, a memória mais apertada do aparelho. Nada muda no que o Charm faz ou
  mostra.

## 0.27.1 · 2026-12-19 · O foco não entra mais sozinho

- **Modo foco pelo gesto (Waveshare).** O eixo z do acelerômetro estava invertido: deitado na mesa com a tela para
  cima, o Charm entrava em foco em 1 s, e virado para baixo não entrava. Agora só virar a tela para a mesa entra em
  foco, e o registro "gestos" mostra o z de cada gesto. O mesmo erro afetava virar para calar o alarme e o lembrete.
- **Mural.** Quando as telas não cabem numa página (tela deitada), a lista passa de página e a dica mostra "1/3". As
  duas placas de hoje não mudam: as 3 telas cabem.

## 0.27.0 · 2026-12-19 · Gravar, Mural, avisos dos agentes e modo foco

- **Captura.** Os atalhos de anotar do servidor (ex.: "Gastos") abrem o menu. A fala dita sem internet fica guardada
  na flash, em Opus, e vai ao servidor quando a conexão volta, um registro de cada vez. Cabem cerca de 57 min.
- **Gravar.** O app grava uma conversa ou reunião em pedaços de 30 s, com pausa, e a ata (decisões e tarefas) chega
  na DM. Sem internet, o áudio espera na mesma fila. O app só aparece quando o servidor aceita gravações.
- **Telas dos agentes e o app Mural.** Um agente põe no Charm uma lista para marcar, um cartão, um passo a passo ou
  até 4 timers com nome. A tela abre por cima da principal. Se o Charm estiver numa ligação ou num pedido, ela espera
  no Mural, que guarda as 3 mais novas e abre sem conexão. O que a pessoa marca vai ao servidor ao sair ou quando a
  conexão volta. Os timers com nome se perdem se o Charm desligar.
- **Avisos dos agentes.** O aviso aparece com o rosto do agente, o texto e "Ok". O urgente toca o som de atenção.
  Vêm desligados: ligue em Ajustes › Avisos dos agentes (Só urgentes ou Todos).
- **Modo foco.** O app Foco segura os avisos e os pedidos, e só os urgentes passam. Na Waveshare, virar o Charm para
  baixo com a tela acesa também entra em foco. Ao sair, aparece o resumo do que esperou.
- **Lugares.** Em Ajustes › Wi-Fi › uma rede › Lugar, a rede vira Casa ou Trabalho. O nome da rede não sai do Charm.
  Os lembretes "ao chegar em casa" tocam ao entrar na rede depois de 10 min fora, mesmo sem internet.
- **Resumo ao acordar.** Com Ajustes › Resumo ao acordar em "Sim", a primeira tela do dia traz o cartão da manhã.
- **Menu.** Atalhos e Gravar primeiro, depois Mural, Foco e Lembretes.

## 0.26.0 · 2026-12-14 · Gestos pelo acelerômetro e menos turnos falsos na ligação

- **Gestos pelo acelerômetro (Waveshare).** O QMI8658 da placa entra, só o acelerômetro (o giroscópio nunca liga),
  a ±4 g e 31,25 Hz, e só quando há o que ver; no resto do tempo fica em power-down (~6 µA).
  - **Chacoalhar** deixa o agente tonto por 2,5 s na tela principal: olhos em espiral e a cabeça girando.
  - **Acender ao pegar** (Ajustes, desligado por padrão): com a tela apagada, pegar ou chacoalhar o Charm a acende.
    Só com isso ligado o sensor mede de tela apagada. Nas placas sem sensor, o item diz "Sem sensor".
  - **Virar a tela para baixo** cala o alarme, o temporizador e o lembrete tocando. No lembrete, a escolha continua na
    tela. Um Charm que já estava de bruços quando começou a tocar não se cala sozinho: o aviso dos primeiros 2 s não
    conta.
  - Com a tela acesa, mexer no Charm conta como uso: a tela não apaga na mão de alguém.
  - O detector (`core/gesture.c`) é só contas, testado no computador (`sim/gesture-test.c`, no CI). A leitura fica numa
    tarefa pequena (`core/gestures.c`), e o sensor no contrato `imu.h`. O simulador tem `/api/accel`, e o passo
    `gestures` testa os três gestos.
  - A posição do chip sob a tela ainda precisa ser conferida na placa: com a tela para cima, o z tem de dar perto de
    +1 (`BOARD_IMU_X/Y/Z` em `boards/waveshare-154/board.h`).
- **Ligação: menos turnos falsos depois de reabrir o microfone.** No primeiro segundo, o VAD pede a fala clara (o
  limiar de interromper). Na Waveshare, sem a referência do eco, o resto da voz do agente e o codec religando abriam um
  turno sozinhos.

## 0.25.1 · 2026-12-13 · Correções da ligação e a fala de volta como na 0.24.0

- **A fala volta a ser entendida como antes na Waveshare.** A 0.25.0 lia os microfones em TDM de 4 canais para ter a
  referência do eco no MIC3. No ESP-IDF 6, o TDM na entrada com o padrão de 2 canais na saída não forma o duplex, e
  os dois lados disputavam o relógio do I2S. A entrada voltou ao formato da 0.24.0 (MIC1 e MIC2, 30 dB, 16 kHz). A
  Waveshare fica sem a referência do eco: na ligação, interrompa pelo toque ou por BOOT.
- **Botões nos cantos, como num relógio de pulso.** Na tela com o agente grande, **Ligar** fica no canto de baixo à
  esquerda e **Ajustes** no da direita, com toque de pelo menos 7 mm. O nome, duas linhas de legenda e os pontos
  ficam entre eles. A legenda ensina: "Segure BOOT p/ falar · 2× p/ ligar".
- O toque no **Ligar** passou a ser conferido pela posição do botão na tela de agora, e não pela lista de alvos da
  última tela desenhada. Dois toques rápidos no botão também ligam.
- **Desligar de verdade.** Quando a pessoa pede, ou quando a conversa acaba, o servidor encerra a ligação depois da
  despedida (`call.end` do agente). O Charm diz que o agente encerrou e volta ao início. Falar de novo na espera
  mantém a ligação. Nenhum código aparece na tela ou na voz.
- Na ligação, o ganho da fala já começa no nível da voz gravada antes do início, e não em 1. Assim as primeiras
  sílabas não chegam baixas.
- **Bateria na ligação.** A 0.25.0 desligava todas as economias durante a ligação. Agora:
  - o rádio fica sem economia só com a fala subindo ou a resposta descendo e tocando; ouvindo em silêncio e pensando,
    usa a economia mínima;
  - o processador fica preso a 240 MHz só enquanto a fala sobe em Opus e com o eco ligado; no resto, sobe só para
    desenhar;
  - a tela escurece a 25% depois de 10 s sem mudança e reacende com a legenda, um novo estado ou um toque. Com a
    bateria fraca, vale a mesma taxa de quadros da tela principal;
  - a legenda avança palavra por palavra e só redesenha quando muda;
  - o amplificador descansa enquanto o Charm ouve. Na Waveshare, o ES7210 fecha enquanto o agente fala. Pensando por
    mais de 3 s sem som, os codecs desligam como fora da ligação;
  - o registro por minuto (cpu, tensão, porcentagem, quadros) também roda na ligação.
- **Porcentagem da bateria:** na bateria, ela só desce com uma leitura tirada pelo menos 60 s depois de o som
  desligar. A queda de tensão da fala e da ligação não trava mais um número baixo. O desligamento por bateria acabando
  continua olhando a tensão.
- **Tela com relógio:** o cartão de lembretes só aparece quando há um lembrete marcado. Sem lembrete, o espaço fica
  livre e a legenda ganha linhas. Tocar no cartão abre o app Lembretes. Uma dica ou um estado longo termina em
  reticências e não esconde o lembrete. Só um problema, em âmbar, toma o lugar do cartão.

## 0.25.0 · 2026-12-12 · Ligação com o agente sem segurar o botão

- Toque em **Ligar** ou dê dois toques curtos em BOOT. Quando o agente atender, fale sem segurar:
  o Charm envia a fala em fluxo, detecta a pausa e volta a ouvir depois da resposta.
- O balão mostra a transcrição e a legenda acompanha a resposta. Toque fora dos controles ou aperte BOOT para
  interromper. Há controles para silenciar o microfone, ajustar o volume e desligar. Segurar BOOT por 1,5 s desliga.
- **Ajustes › Interromper falando** é experimental e vem desligado. Se o cancelamento de eco não puder iniciar,
  o Charm avisa e mantém a interrupção por toque ou BOOT.
- Só aparece quando o servidor anuncia `call`. Continua sendo possível segurar BOOT para enviar uma fala avulsa.
- A ligação termina se a conexão cair, ao tocar um alarme ou lembrete, ou após 45 segundos sem conversa.
  As chamadas não reabrem sozinhas.

## 0.24.0 · 2026-12-12 · Lembretes do agente, fuso da pessoa, navegação que acompanha o dedo e a tela principal com relógio

O agente passa a marcar lembretes que tocam no Charm, o relógio passa a usar o fuso da pessoa, o menu acompanha o
dedo, com transições leves entre as telas, e a tela principal pode mostrar o agente menor com a hora, a data e o
próximo lembrete em volta. Nas duas placas de 240×240 todas as telas existentes ficam idênticas às da 0.23.0, pixel a
pixel, menos a página 2 do menu, que ganhou o ícone Lembretes (5.222 pixels), e os Ajustes, que ganharam a linha
"Tela principal".

Na versão inteira, comparada com a 0.23.0, na Waveshare: binário de 1.871.872 bytes (+18,6 KB), RAM interna +96 bytes
(DIRAM 94.258), PSRAM fixa +5,7 KB (os lembretes guardados, a lista, o fuso e o que a tela principal com relógio
mostra) e, só enquanto o dedo arrasta o menu, 2 × 112,5 KB de PSRAM devolvidos ao soltar.

### Lembretes que o agente marca

- "Me lembra às 15h de ligar pro médico": o agente marca com a ferramenta `charm_reminder` do servidor, e na hora o
  Charm acende a tela, toca e mostra o rosto do agente, "Lembrete · 15:00" e o texto, com **Ok** e **Adiar 10 min**
  (por toque; na Waveshare também BOOT dá Ok e PLUS adia). Sem ninguém, desiste em 1 minuto e o lembrete fica perdido, com o motivo.
- **Funciona sem Wi-Fi:** o Charm guarda os 8 mais próximos na flash (até 120 caracteres cada, com o nome e a
  aparência do agente) e toca pelo próprio relógio. O que a pessoa escolhe sem conexão fica guardado e vai ao
  servidor quando ela volta; até o servidor confirmar, vale a escolha feita no Charm. O 9º em diante fica no servidor,
  que manda cada um quando couber; a lista diz "N de 8 guardados no Charm".
- **Charm desligado na hora:** não há como tocar. Ao ligar, com a hora certa, o lembrete vira **perdido**, a tela
  principal mostra "Lembrete perdido · toque para ver" e a tela dele diz "Era às 15:00" e "O Charm estava desligado
  (ou sem hora certa) na hora"; o servidor fica sabendo. Até 2 minutos de atraso (o Charm acabou de ligar, a hora acabou de acertar) ainda toca. Um
  lembrete que chega do servidor já passado (o Charm estava sem conexão) é mostrado como perdido pelo mesmo caminho.
- Um app **Lembretes** no menu: os próximos com a hora ("15:00", "amanhã 9:30", "sex 12/12 15:00") e o agente, o
  perdido em destaque, e, sem nenhum, um exemplo do que pedir. O ícone ganha um ponto quando há lembretes, âmbar com um perdido.
- Só vai ao Charm pelo caminho do Charm (veja [DECISOES.md](DECISOES.md#lembretes)): o pedido veio dele, a pessoa pediu
  para ser chamada por ele, ou pediu o lembrete "no Charm".
- Custo: +3,5 KB de PSRAM fixa (os 8 guardados, 448 bytes cada); uma gravação na flash por mudança (nenhuma quando o servidor reenvia
  o mesmo lembrete ao reconectar).

### O fuso da pessoa

- O servidor manda no `ready` o fuso da pessoa (ou do workspace) como nome e regra POSIX (`"America/Sao_Paulo"`,
  `"<-03>3"`), e o Charm o usa no relógio, no alarme, nos lembretes e na tela Sobre ("Fuso"). Fica guardado para a
  próxima partida sem conexão. Sem ele (um servidor antigo), Brasília, como antes.

### Navegação que acompanha o dedo

- **O menu vai com o dedo:** arrastar para o lado leva a página junto, com a vizinha entrando do outro lado; soltar
  antes da metade volta, depois da metade passa, em 2 quadros. Um toque num ícone o acende enquanto o dedo está nele.
- **Transições leves:** o menu e os apps entram deslizando (de baixo ao abrir, de cima ao voltar, dos lados ao trocar
  de página), em 4 passos com ease-out e pelo menos 16 ms cada, copiando o quadro já desenhado (`display_blit`) em vez
  de redesenhar. A barra de status não anda.
- **Desligadas** com a tela apagada e com a bateria fraca (20% ou menos, fora do USB): a tela troca direto, como antes.
- Medidas (no computador, e estimativas para a placa; nada medido no aparelho, a OTA é manual):
  - abrir o menu: 4 passos, 180 mil pixels enviados no total, 48 ms no simulador (só a espera entre os passos); na
    placa, o SPI a 40 MHz leva ~72 ms para esses pixels, então cerca de 75 a 80 ms, ~50 quadros por segundo;
  - um passo do arrasto: a grade é desenhada uma vez por página e cada passo só a copia deslocada (6 µs no computador,
    contra 37 µs de um quadro do agente e 146 µs de redesenhar a grade); na placa, ~2 ms de CPU e ~18 ms de SPI pelas
    190 linhas da grade, o que limita o arrasto a ~50 quadros por segundo;
  - o realce do toque redesenha só o ícone tocado, antes do próximo quadro.
- O Charm registra cada transição ("transição de baixo: 4 passos, o primeiro em … µs, … µs no total, … mil pixels").
- Os trade-offs estão em [DECISOES.md](DECISOES.md#transições).

### A tela principal com relógio

- **Ajustes › Tela principal:** "Agente" (o padrão: o agente grande, como sempre, e o de quem atualiza) ou "Com
  relógio": o agente menor e, em volta, a hora grande, a data (na barra de status, com o Wi-Fi e a bateria), o próximo
  lembrete (a hora e o texto, ou "Nenhum marcado"), o nome do agente e a linha de estado de sempre ("Sem IA", "Te chamo
  pelo Charm", "Lembrete perdido · toque para ver"). Fica guardado na flash.
- **Pela forma e pelo tamanho:** na quadrada, a hora no alto e o agente à esquerda com o nome e a legenda ao lado; na
  deitada, o agente à esquerda e tudo o mais à direita; na redonda, tudo dentro do círculo; a de 320×240 mostra os dois
  próximos lembretes em vez de esticar. A letra continua a da densidade (~2,5 mm no máximo).
- **O agente menor sem perder a pixel art:** a arte de 116 px na redonda de 466 (o grande usa 232); nas telas de 240
  px, 64 px (48 na deitada), um múltiplo da grade de 16 do agente, cada pixel da arte com o mesmo número de pixels. A
  animação continua (camadas, flutuar, pensando), limpando só a coluna do agente.
- Uma legenda longa (ouvindo, um erro do Wi-Fi) toma o lugar do lembrete enquanto dura; sem hora certa, o lugar da hora
  diz por quê ("Sem hora certa · conecte o Wi-Fi"). Segurar a hora grande abre os Ajustes (alvo de 7 mm ou mais).
- **Só o que muda vai ao painel:** a tela principal é desenhada de novo a cada minuto que vira e a cada 10 s, nas duas
  formas, e ao painel vai só o retângulo que mudou (antes, a tela inteira a cada 10 s). A hora pequena da tela de
  sempre também passa a virar no minuto certo.
- Custo, nas duas placas: +3,9 KB de binário (3.904 bytes na Waveshare, 3.952 na muma), +16 bytes de RAM interna e
  +1.360 bytes de PSRAM fixa (o que a tela mostra, em duas cópias).
- As decisões estão em [DECISOES.md](DECISOES.md#a-tela-principal-com-relógio).

### Para testar

- O Charm virtual ganha o perfil `grande-320x240` e os passos `tz`, `reminders`, `motion` e `home-info`
  (`bun sim/test.ts --fake`). O servidor de teste sabe `reminder` e o fuso, emula um servidor antigo e manda a linha
  de estado (`/_fake/status`).

---

## 0.23.0 · 2026-12-11 · Telas de todos os formatos, menu de ícones e apps

O Charm deixa de ser só a tela de 240×240: a placa diz como é a tela, e a letra, a organização, o agente e os toques
saem disso. Chegam também o menu de ícones, os primeiros apps, o agente em camadas e as respostas rápidas. Nas duas
placas de 240×240 todas as telas ficam idênticas às da 0.22.0, pixel a pixel.

Na versão inteira, comparada com a 0.22.0: +37 KB de flash (binário de 1.852.784 bytes na Waveshare), 288 bytes a
menos de RAM interna e +8,7 KB de PSRAM.

### Letra pela densidade e telas pela forma

- **A letra sai da densidade da tela:** o maior jogo cuja linha de texto não passa de 2,5 mm (uma regra só,
  `FONT_FITS` em `core/font.h`). A escolha é feita na compilação, pelo `board.h` da placa, e cada binário leva só as
  letras que usa: as placas de 240 px deixam de carregar as letras `--hd` (−64 KB de flash); a redonda de 466 usa as
  maiores.
- **A organização sai da forma e do tamanho físico:** quadrada como sempre; deitada (como a de 240×135 do Cardputer)
  com o agente à esquerda e o nome, o estado e o texto ao lado, os pedidos com o título no cabeçalho e as opções em
  duas colunas, os apps com o número em cima e os botões numa fileira; redonda dentro do círculo, com o agente da tela
  principal usando o círculo inteiro. Uma tela maior mostra mais (mais linhas, mais ícones, opções numa coluna) em vez
  de esticar. Vale para a tela principal, os pedidos, as respostas rápidas, o menu e os apps.
- **O agente cresce em passos inteiros:** o maior número inteiro de pixels por pixel da arte que cabe no espaço livre
  (2 na redonda de 466: 232 px, nítido); sem lugar, a miniatura.
- **Toques de pelo menos 7 mm:** além dos ícones do menu, os botões dos apps (o alvo cresce até 7 mm) e os botões de
  baixo dos pedidos (o alvo vai até o pé da tela).
- Cada tela registra os botões que desenhou, com o nome; o toque é conferido nesse registro.
- A barra de status não sobrepõe mais o "mudo" ao relógio no alto da redonda; o aviso das Calorias não encosta na
  dica.
- Charm virtual: o perfil de teste `deitada-240x135`; `/api/state` traz o plano da tela (`plan`) e os botões da tela
  mostrada (`targets`), e os testes tocam nos botões pelo nome. Todos os passos passam nos quatro perfis
  (`waveshare-154`, `spotpear-154-muma`, `redonda-466` e `deitada-240x135`).
- Custo, comparado com a versão anterior desta lista: −54,6 KB de flash, 176 bytes a menos de RAM interna e +1,2 KB
  de PSRAM (o registro dos botões).

### Respostas rápidas

- Um cartão de escolha com várias perguntas (até 5, cada uma com 2 a 4 opções) é respondido no Charm: uma pergunta por
  tela, na cor de quem pergunta, com "Pergunta N de M" e uma barra das etapas, e no fim a conferência (cada pergunta
  com a escolha) com "Refazer" e "Enviar". As respostas vão juntas, uma vez (`choices`), e chegam ao agente "via
  Charm". Antes, o Charm só dizia para responder no app.
- Na Waveshare, PLUS troca a opção, BOOT escolhe e envia, PWR volta uma pergunta; na muma e na redonda, o toque escolhe
  e deslizar para baixo volta. Segurar BOOT e falar continua levando a fala ao agente.
- O Charm anuncia `steps` no `hello`; um servidor que não sabe continua mandando o cartão como "abra o app".
- Corrigido: o pedido que esperava atrás de uma resposta abria com o status do pedido anterior ("Enviando: não…").
- Cronômetro: depois de "Anotar na conversa", a tela diz "Enviado a <agente> · veja na tela principal" (antes dizia
  "Anotado" antes de o servidor confirmar); uma anotação recusada mostra o motivo inteiro na tela do agente ("Não
  anotei"), e a resposta à anotação abre na tela principal. O servidor (lab) já aceita `note` e o `app` da fala.
- Charm virtual: passos `quick` (respostas rápidas) e `note` (anotação recusada); o servidor falso recusa uma anotação
  sob comando (`POST /_fake/note-refuse`).
- Custo: +4,2 KB de flash, +7,3 KB de PSRAM (as perguntas dos 4 pedidos da fila), nada a mais de RAM interna.

### Agente em camadas

- Na tela principal o agente tem profundidade: flutua devagar sobre uma sombra pontilhada (que encolhe e clareia
  quando ele sobe), e quando a cabeça vira, a sombra, o corpo, o acessório e os olhos andam em quantidades diferentes,
  como um 3D feito de planos.
- Mais fluido: 12 quadros por segundo parado (antes 7) e 20 quando algo acontece (antes 10). Com a bateria fraca, 6 e
  sem flutuar; com a tela apagada, nada.
- Só o retângulo que mudou vai ao painel (antes, as linhas inteiras): no computador, metade dos bytes por quadro
  (12 fps parado: 21 KB em vez de 42 KB, cerca de 4 ms de SPI a 40 MHz; na redonda de 466, 41 KB em vez de 122 KB).
- Um chapéu alto não deixa mais rastro na barra de status: a faixa limpa vai até ele e a barra é redesenhada.
- O diagnóstico de cada minuto ganha `sentKpx` (mil pixels enviados por segundo).
- Custo estimado na placa (sem medir no aparelho): o desenho do agente leva cerca de 12 a 14 ms por quadro (pela
  medida da 0.15.0), então a CPU média sobe de ~8% para ~8 a 10% parado e ~13% com o agente ativo, com a tela acesa.

### Telas de vários tamanhos e formatos

- A placa diz como é a tela (`board()->display`: largura, altura, redonda, AMOLED e a largura física), e o núcleo deixa
  de supor 240×240. As telas são desenhadas num quadro de 240×240 unidades, e um plano (`core/screen.c`) o encaixa no
  painel: inteiro na tela quadrada; na redonda, um quadrado dentro do círculo, com folga, e nada importante fora dele.
- A barra de status vai até a borda útil de cada tela (a corda do círculo, na redonda).
- Letras 4/3 maiores para as telas densas (o jogo `--hd` de `tools/gen_font.py`), escolhidas pela densidade; os emoji
  acompanham (desde "Letra pela densidade", só no binário que as usa).
- Deslizar, segurar parado e o toque duplo são medidos em milímetros, iguais em qualquer densidade.
- No AMOLED, o fundo é preto de verdade.
- As duas placas de 240×240 ficam idênticas, pixel a pixel, em todas as telas.
- Charm virtual: perfis de teste em `sim/perfis/` e o primeiro, `redonda-466` (redonda AMOLED 466×466, sem placa por
  trás). Todos os passos dos testes passam nele; a página mostra a tela redonda.
- Custo: +66 KB de flash (as letras `--hd`, que a "Letra pela densidade" tirou das placas de 240), +48 bytes de RAM
  interna.

### Menu de ícones

- Deslizar para cima na tela principal abre uma grade de ícones, como a de um relógio: Relógio, Cronômetro,
  Temporizador, Calorias, Wi-Fi, Bateria, Volume, Atualizar, Encontrar, Ajustes e Sobre. Na Waveshare, segurar o +
  também abre (os Ajustes agora estão nele; segurar o dedo no relógio continua abrindo os Ajustes).
- Os ícones são pixel art com o degradê pontilhado das cores dos agentes, e mostram o aparelho: as barras do Wi-Fi (ou
  riscado, sem rede), a carga e o volume, âmbar quando algo pede atenção, e um ponto verde quando há versão nova.
- Cada ícone é um alvo de pelo menos 7 mm: 9 por página nas telas de 1,54", 6 na redonda. Deslizar para os lados troca
  a página, um toque abre, deslizar para baixo volta. Com botões: PLUS passa ao próximo, BOOT abre, PWR volta; na muma,
  BOOT passa a página.
- Telas novas: Bateria (carga, tensão e se está carregando), Volume (degraus; toque em − ou +), Encontrar (como achar
  o Charm pelo app e um teste do som) e Sobre (versão, placa, tela, servidor, conta, endereço e memória livre).
- As telas do núcleo passam a dividir `core/ui_kit.h` (cores e desenho em unidades).
- Custo: +8,4 KB de flash; a RAM interna caiu 192 bytes (as linhas da quebra de texto agora são um só buffer).

### Apps do Charm

- **Relógio:** a hora grande em pixel art, a data e o alarme (hora e minuto com − e +, ligar e desligar), que toca de
  qualquer tela, mesmo com a tela apagada. Sem hora certa, diz para conectar o Wi-Fi; com o "Desligar sozinho"
  ligado na bateria, avisa que o alarme não tocaria e onde mudar.
- **Cronômetro:** iniciar, pausar, voltas e "Anotar na conversa": o tempo vai como uma anotação na conversa com o
  agente escolhido, se o servidor souber (`note`); senão, a tela mostra o texto e pede para falar segurando BOOT.
- **Temporizador:** de 30 s a 2 h, pausa e zera; toca no fim de qualquer tela e lembra o último tempo.
- **Calorias:** segurar BOOT (ou o dedo) e dizer o que comeu; a fala vai ao agente marcada com `"app": "calorias"`, e
  a resposta abre na tela principal.
- Tocando, a tela acende e para com qualquer toque ou botão; sem ninguém em 1 minuto, para e diz que ninguém parou.
- No menu, um ponto verde no Relógio (alarme ligado), no Cronômetro e no Temporizador (contando).
- Custo: +12 KB de flash, +16 bytes de RAM interna (os padrões novos dos Ajustes); o estado dos tempos fica na PSRAM.

## 0.22.0 · 2026-12-10 · Decisões completas no Charm

O trabalho não para quando a pessoa só está com o Charm: tudo o que um agente espera dela chega à tela, com o que ela
precisa ver para decidir. Quando não é seguro decidir ali, o Charm diz o motivo e manda abrir o app.

- O Charm anuncia `decisions2` no `hello`. Um servidor novo manda então o pedido completo; um servidor antigo continua
  mandando o pedido de sempre, que segue funcionando.
- A tela de decisão usa o degradê do agente que pede, no cabeçalho e no botão de aceitar.
- Selo "Risco alto" para merge, deploy, apagar, pagamento e comandos que o servidor não sabe classificar.
- Mostra onde o pedido roda ou para quem vai (o computador e a pasta, o destinatário do e-mail).
- Mostra o conteúdo literal (o comando, o e-mail) paginado com 1/N. O aceitar só libera depois da última página, e a
  tela diz isso. Recusar sempre vale.
- Proposta de agente com a miniatura do agente proposto (cor, olhos e acessório), o @handle, o papel, "Pensa com…", o
  canal e o que o "Criar" concede. Equipe com a contagem, os nomes e os papéis.
- Mudança de aparência com as duas miniaturas, antes → depois. Os acessórios nunca saem do cartão.
- Escolhas de 2 a 4 opções (perguntas do agente, decisões de missão, enquetes): toque na opção, ou PLUS troca e BOOT
  escolhe.
- Pedidos que só o app resolve (digitar uma chave, ajudar no navegador, conectar um app) mostram o motivo e "Entendi",
  ou só "Recusar" quando dá para recusar daqui.
- Pedido vencido sai da fila com o aviso "O pedido venceu" (com o relógio acertado).
- O texto dos pedidos fica na PSRAM: a RAM interna subiu 256 bytes.
- Simulador: passo `decisions` com um caso por layout e todos os acessórios nas miniaturas.
- Documentação: [DECISOES.md](DECISOES.md) (os pedidos, as regras da tela e o protocolo) e [PROXIMOS.md](PROXIMOS.md)
  (animação, telas de vários formatos, menu de ícones e apps).

## 0.21.0 · 2026-12-10 · Expressões, sons do app, encontrar o Charm e mais memória

- **Expressões e figurinhas.** Os olhos de estrela, coração e espiral, portados do engine dos agentes. Quando um agente
  manda uma figurinha na conversa, ela aparece animada com o rosto dele, o nome de quem mandou e uma linha curta (as 7
  figurinhas do app). Um GIF vira uma linha com o título. Quem não conseguiu responder fica de olhos em espiral; quem
  terminou um trabalho que você ainda não leu fica de olhos de estrela. O campo `sticker` do servidor é opcional.
- **Sons do agentes.chat no lugar dos bipes.** Os mesmos do app (estilo madeira), gerados pelo `synth.ts` do app
  (`firmware/tools/gen_sounds.ts`) e guardados na flash (cerca de 88 KiB, nada na RAM). Tocam em pedido do agente e
  de aprovação, resposta sem voz, falha, início e envio da fala, fala cancelada, "sim" e "não" num pedido, conexão
  feita, ligar no USB, bateria cheia ou fraca e mudança de volume. Um som nunca corta a fala, e seguem o volume dos
  Ajustes. O autoteste diz "Ouça o som".
- **Encontrar dispositivo.** No app, em Configurações › Dispositivos, o menu ⋯ do Charm tem "Encontrar dispositivo": o
  Charm acorda a tela, mostra "<Nome> está procurando este Charm" com o jeito de parar e toca alto até alguém achá-lo.
  O volume sobe ao máximo só enquanto procura. Para com um toque, qualquer botão, o Parar do app ou sozinho em
  2 minutos (dito na tela). O Charm anuncia `features:["find"]`; para versões antigas o app diz para atualizar.
- **Mais 25 KB de RAM interna.** Buffers que só a CPU usa foram para a PSRAM, o JSON também, e as interrupções do SPI,
  do I2C e do GDMA saíram da IRAM. A DRAM estática caiu de 119,5 para 94,0 KB. O log traz, a cada minuto, a folga de
  pilha de todas as tarefas (`memória: …`), e as estatísticas ganham `stBtn`, `stNet`, `stEvt` e `stTmr`: com esses
  números, a próxima versão ajusta o tamanho de cada pilha.
- **O agente fica pronto enquanto você fala.** O Charm avisa o servidor (`talk.begin`) quando o botão desce, e o
  servidor prepara o agente e o motor de fala. As estatísticas trazem o tempo até o envio, as palavras, o texto e o
  primeiro som da última fala (`tSent`, `tHeard`, `tText`, `tPlay`), e o log uma linha "espera: …".

## 0.20.2 · 2026-12-10 · A tela de conectar apaga como as outras

- A tela "Não conectado" ficava acesa no brilho cheio enquanto esperava, com a mesma imagem parada. Em painéis IPS
  isso deixa a imagem marcada por um tempo (os botões e o texto apareciam, fracos, atrás do rosto do agente). Agora
  ela apaga no tempo de "Tela acesa" dos Ajustes, como as outras; o código continua valendo, e qualquer toque ou botão
  acende de novo, sem fazer nada. O servidor mandado pelo cabo acende a tela, porque a pessoa está olhando.

## 0.20.1 · 2026-12-10 · Pedir para conectar numa casa com IPv6

- **"Pedir para conectar" chega também numa casa com IPv6.** O computador chegava ao servidor por IPv6 e o Charm só
  por IPv4: para o servidor eram duas internets, e a tela dizia "Ninguém com Conectar um Charm aberto nesta internet"
  com a janela aberta ao lado. Agora o Charm pega o IPv6 da rede de casa (SLAAC) e pede por ele, e pelo IPv4 se lá não
  achou ninguém; o servidor compara o IPv6 pela rede (/64), porque cada aparelho da casa escolhe o próprio endereço.

## 0.20.0 · 2026-12-10 · Conectar como uma TV

- **Uma tela de "não conectado" que diz o que fazer.** Sem conta, o Charm mostra "Não conectado ao agentes.chat", o
  código sempre à vista, onde digitá-lo (Dispositivos › Conectar › Agentes Charm) e dois botões: **Pedir para
  conectar** e **Ver QR Code**. Na Waveshare, BOOT pede, + mostra o QR e PWR sai; na muma, toque no botão e deslize
  para sair.
- **Pedir para conectar**: o Charm chama `POST /api/gadgets/pair/ask` com o próprio código, e o servidor manda o pedido
  a quem está com a janela "Conectar um Charm" aberta na mesma internet. A tela diz o que deu: "Pedido enviado a Ana.
  Confira o código no agentes.chat e aceite", ou, sem ninguém esperando nesta internet, para digitar o código; também
  pedidos demais e servidor fora do ar, cada um com o que fazer. Um código vencido dá lugar a outro.
- O convite sai: a página de instalação manda só o servidor pelo cabo (`0x20` com um texto; o que vier depois é
  ignorado) e responde `code` com o código na tela, `nowifi` ou `offline`. A etapa da página vira **Servidor do
  Charm**, só para servidores próprios.
- Recusado no app, a tela diz como tentar de novo (Ajustes › agentes.chat).
- Simulador: o servidor falso responde ao pedido (`/_fake/wait` abre a janela de alguém) e o passo `ask` substitui o
  `invite`: o pedido sem ninguém, o QR e a volta, o pedido com a janela aberta e o aceite com um nome.

## 0.19.0 · 2026-12-10 · Conectar sem QR code

- O aviso de versão nova cabe numa linha da tela ("Nova 0.18.2 · Ajustes > Atualizar"); antes o caminho era cortado.
- Simulador: o servidor falso manda o aviso (`/_fake/offer`) e o teste tira a foto dele (`4-versao-nova`).
- **Conectar sem QR code.** A página de instalação passa, pelo cabo, o endereço do servidor e o convite que o app
  fez ("Conectar um dispositivo" › Agentes Charm). O Charm pede o código com o convite, e só a pessoa do convite
  recebe o pedido no app, com som, para conferir o código e aceitar. A tela diz para quem o pedido foi ("Aceite no
  app: pedido enviado a Ana"), ou "Convite vencido: leia o QR" quando ele já foi usado ou passou de 30 minutos; o QR
  continua na tela nos dois casos. Um QR que já estava na tela (o Wi-Fi entrou antes) dá lugar ao código novo.
- O comando é nosso, fora dos do Improv (`0x20`, servidor e convite), e responde com o que aconteceu: `asked` e o
  nome, `invalid`, `qr`, `nowifi` ou `offline`. Um Charm já conectado sai da conta antiga e passa para a nova.
- A página de instalação ganha a etapa **Conectar ao agentes.chat**: servidor e convite (preenchidos quando o app
  abre a página), o botão que fala com o Charm pela Web Serial e o resultado na tela, com o motivo e como resolver
  (convite vencido, sem Wi-Fi, servidor fora do ar, firmware antigo, porta ocupada, Charm sem resposta).
- Simulador: `/api/connect` faz o papel do cabo, o servidor falso faz convites (`/_fake/invite`) e o passo `invite`
  confere o pedido, a recusa do convite usado e as duas telas.

## 0.18.1 · 2026-12-09 · O headset do Lodi como no app

- O headset segue o desenho atual do agentes.chat no tema escuro: a haste e a borda do fone em cinza-claro, que não
  somem no fundo do Charm. `tools/gen_agent_art.ts` passa a gerar as cores de fundo escuro (`accessoryInk`).
- O servidor falso do simulador dá ao Lodi o `headset`, como o servidor de verdade.

## 0.18.0 · 2026-12-09 · Mais 30 KB de RAM interna

- **18 KB a menos de RAM interna fixa** (137,4 → 119,1 KB): o código do Wi-Fi e do FreeRTOS sai da IRAM para a
  flash (`CONFIG_ESP_WIFI_IRAM_OPT`, `CONFIG_ESP_WIFI_RX_IRAM_OPT`, `CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH`). O
  ESP-IDF deixa esse código na RAM para vazão máxima de rede; o Charm troca poucos kbit/s de Opus.
- **12 KB que voltam quase sempre:** a checagem de versão a cada 6 horas não é mais uma tarefa parada o dia todo. Ela
  nasce na hora de checar e termina em seguida (ela lê a flash e abre HTTPS, então a pilha não pode ir para a PSRAM).
  Erro de rede tenta de novo em 30 minutos.
- **Medidas novas:** as estatísticas de minuto trazem a folga da pilha do websocket (`stWs`, onde o Opus decodifica) e
  da foto da tela (`stShot`), para dimensionar as pilhas pelo uso real.
- Os recursos (fontes, emojis, rostos) já ficam na flash, não na RAM: não ocupam o fôlego. A partição `storage`
  (7,9 MB livres) fica para animações e sons maiores, quando vierem.

## 0.17.11 · 2026-12-09 · Aviso de versão nova na hora

- **O servidor avisa quando sai uma versão:** com `GADGET_FIRMWARE_REPO`, o agentes.chat lê as releases deste
  repositório sozinho e manda `{type:"offer", version, notes, important}` ao Charm, ao conectar e assim que a versão
  sai. O Charm mostra "Versão nova 0.x.y · Ajustes > Atualizar" uma vez, só quando está parado (nunca no meio de uma
  conversa ou decisão), e o ponto verde de Atualizar aparece na hora, sem esperar as 6 horas da checagem.
- **Atualização importante:** uma linha `min-version: x.y.z` na seção da versão deste CHANGELOG vai para a release. Quem
  está abaixo dela vê "Atualização importante". Instalar continua sendo da pessoa.
- Firmware antigo ignora o aviso e continua perguntando a cada 6 horas.

## 0.17.10 · 2026-12-09 · Mais fôlego na RAM interna

- **38 KB a mais de RAM interna:** as variáveis grandes que só a CPU usa (agentes, estados das animações, o buffer do
  Opus e o do tocador) foram para a PSRAM (`BIG_STATIC`, em `ports/include/os.h`). Com a opção ligada, o ESP-IDF
  também levou para lá variáveis do Wi-Fi e da rede. Na compilação, a RAM interna ocupada caiu de 175,7 KB para
  137,4 KB.
- Um `malloc` de mais de 4 KB vai para a PSRAM (antes, até 16 KB ficava na RAM interna), como os buffers do
  WebSocket e do HTTP. DMA e interrupções continuam pedindo a RAM interna.
- **Medição:** as estatísticas de minuto trazem o mínimo de RAM interna livre desde a partida, o maior bloco livre,
  a PSRAM livre e o menor espaço que sobrou na pilha de cada tarefa. É a base para ajustar as pilhas.

## 0.17.9 · 2026-12-09 · Atualizar de um servidor HTTPS

- **A atualização funciona em servidor HTTPS:** o TLS passou para a PSRAM. Com o WebSocket aberto sobravam uns
  35 KB de RAM interna, e o segundo TLS, o da atualização, não cabia. O Charm dizia "Servidor fora do ar". No lab
  local, em HTTP, não acontecia.
- A mensagem de erro agora diz o que houve ("Não consegui conectar ao servidor para baixar"), e o registro serial
  traz o motivo e a RAM livre.
- **Quem está na 0.17.7 ou na 0.17.8 grava a 0.17.9 uma vez pela página de instalação, pelo cabo.** Essas versões
  não conseguem se atualizar sozinhas de um servidor HTTPS.

## 0.17.8 · 2026-12-09 · Emoji na tela

- **Emoji coloridos:** os 179 que agentes e pessoas mais usam (👍 🙂 ✅ 🎉 ❤ …) aparecem na resposta, do tamanho
  da letra, em vez de sumirem. Vêm da Noto Color Emoji (SIL OFL 1.1), em `firmware/core/emoji.c`
  (`tools/gen_emoji.py`). Os outros continuam sendo pulados, sem "?" nem quadradinho; de um emoji composto (👨‍💻)
  fica o primeiro.
- **A reação do agente:** com um servidor agentes.chat que já a envia, o 👍 que o agente põe no que você disse abre
  na tela como uma resposta sem voz.

## 0.17.7 · 2026-12-09 · Instalar pelo navegador

- **Página de instalação:** grava o firmware pelo Chrome ou pelo Edge, pela USB, sem instalar nada, e é publicada
  a cada versão com as imagens de cada placa.
- **Wi-Fi pelo cabo:** logo depois de gravar, a página passa o Wi-Fi pela USB (Improv Serial) e oferece o link de
  conectar à conta, o mesmo do QR da tela. O computador não sai da internet.
- **Comprei um Charm, e agora?** O passo a passo em `docs/COMECAR.md`, do pacote à primeira conversa.
- Cada versão sai como release, com o `manifest.json` que o seu agentes.chat usa para oferecer a atualização.

## 0.17.6 · 2026-12-09 · O portal com a cara do agentes.chat

- A página de configuração (a rede `Charm-XXXX`) usa as cores, os raios e os espaçamentos do app, no tema claro ou
  escuro do celular, em três passos: redes salvas, adicionar uma rede e o servidor. Nomes longos de rede quebram a
  linha em vez de sumir.
- Vai minificada e em gzip para a flash: 4 KB em vez de 11,7 KB, e abre mais rápido no celular.

## 0.17.5 · 2026-12-09 · Agentes Charm

- O aparelho passa a se chamar **Charm**: a rede de configuração é `Charm-XXXX`, e as telas e o portal dizem Charm.
- Quem já está pareado continua pareado: o servidor e o que fica guardado no aparelho não mudam de nome.

## 0.17.4 · 2026-12-09 · Testar a placa e o projeto aberto

- **Ajustes › Testar a placa:** passa por tela, botões, toque, microfone, alto-falante e bateria, pedindo o que fazer
  em cada um, e mostra o relatório (e uma linha `AUTOTESTE` no log). Separa defeito do aparelho de defeito do firmware.
- **Testes sem lab:** um servidor de teste no repositório (`sim/fake-server.ts`) e o CI, que compila todas as placas e
  roda o Charm virtual com o perfil de cada uma em toda PR.
- **Para contribuir:** `CONTRIBUTING.md`, modelos de issue (placa nova, algo não funciona) e de PR. Licença MIT.

## 0.17.3 · 2026-12-09 · Núcleo separado e Charm virtual
- O firmware virou um núcleo (`core/`, C puro) e portas (`ports/esp32`, `ports/sim`) atrás de um contrato
  (`ports/include/`); as placas são só pinos (`boards/<placa>/board.h`). Veja [ARQUITETURA.md](ARQUITETURA.md).
- Os gestos do toque e o tocador (fala em fluxo, normalização) saíram dos drivers para o núcleo.
- Charm virtual (`sim/`): o mesmo núcleo no computador, com tela, toque, botões, microfone por WAV ou pelo microfone
  do computador, Wi-Fi que liga e desliga e OTA de verdade. Testes roteirizados contra o servidor: parear, falar,
  resposta, deslizar para fechar, sem IA, sem Wi-Fi e atualização, nas duas placas.
- Correção achada no simulador: um `%lld` com `int64_t` no aviso de servidor fora do ar.
- O comportamento nas placas é o mesmo da 0.17.2: esta versão confere na placa que a separação não mudou nada.

## 0.17.2 · 2026-12-08
- A fala sobe em Opus (pacotes de 40 ms a 24 kbps): um décimo dos dados do PCM (256 kbps), pensando no 5G. O
  servidor anuncia que lê Opus (`listen` no `ready`); um servidor antigo continua recebendo PCM.
- O codificador roda numa tarefa própria com a pilha na PSRAM; o log mostra os bytes e o tempo de cada fala.

## 0.17.1 · Quando o agente não consegue responder

**Novo**
- **O Charm diz por que o agente não respondeu.** Antes, um agente sem IA simplesmente não respondia. Agora abre
  a tela "Sem IA" (ou "Não respondeu") com o motivo nas mesmas palavras do app: "Ainda não consigo responder: minha
  IA precisa de um computador e não tenho nenhum", "o computador do meu plano está fora do ar", "o orçamento do mês
  acabou"… e um bipe que desce. A dica diz para resolver no app.
- **Aviso antes de falar**: na tela principal, um agente sem IA mostra o motivo curto em vermelho no lugar de
  "Segure BOOT para falar" ("Sem IA · conecte uma no app", "Computador fora do ar", "Plano no limite"). Some
  sozinho quando a IA volta.
- Servidor: a lista de agentes leva `noAi` (o mesmo `agentAiState` do app) e uma execução que falha manda
  `{type:"failed", agentId, title, text}`; o cartão "sem IA" da conversa não vira mais linha de status.

## 0.17.0 · Várias placas, toque em tudo

**Novo**
- **Uma segunda placa: Spotpear ESP32-S3-1.54 "muma".** Tela de 1,54" igual, toque, um codec só (ES8311) para o
  alto-falante e o microfone, e apenas o botão BOOT. Tudo o que o Charm faz funciona nela.
- **Um código, um binário por placa.** Cada placa é um arquivo com os seus pinos e chips (`main/boards/`); o resto do
  firmware é o mesmo. `tools/build.sh` compila todas. O binário leva o nome da placa dentro (`AGBOARD=<placa>`).
- **Atualização sem risco de trocar de placa**: o Charm diz a sua placa ao conectar, o servidor só oferece o arquivo
  feito para ela, e o Charm recusa, sem trocar nada, um arquivo que não traga o seu nome.

**Mudou**
- **Toque completo**: toda tela tem saída pelo toque (deslizar para baixo ou para a direita), inclusive configurar o
  Wi-Fi, parear e confirmar uma atualização, onde antes só o PWR saía. Botões ficam como atalho, onde existem.
- Na resposta do agente, deslizar para baixo fecha a tela em qualquer página; antes, só voltava uma página e, na
  primeira, não fazia nada. Para voltar uma página, deslize para a direita.
- **Símbolos no texto**: a fonte passou de ~120 para ~200 caracteres (², ³, ×, ÷, ±, ½, €, aspas curvas, travessões,
  todo o Latin-1). O que ela não tem vira um equivalente legível (≥ → ">=", → → "->", ✓ → "v") e emoji não é
  desenhado; antes tudo isso aparecia como "?" ("m?", "2?1").
- As dicas na tela citam só os botões que a placa tem. Na muma, o PWR corta a energia da placa: o firmware não o usa,
  e um toque acende a tela apagada.
- Servidor: o `manifest.json` do firmware aceita um arquivo por placa (`boards`); o formato antigo vale para a
  Waveshare. Cada Charm no app mostra a versão oferecida para a sua placa.

## 0.16.1 · Espaçamento do texto

**Corrigido**
- As letras ficavam com espaços desiguais: a largura de cada letra era arredondada para pixels inteiros, um a um.
  Agora ela é somada em 1/16 de pixel e só a posição final é arredondada.

## 0.16.0 · Print da tela pelo app

**Novo**
- **Ver a tela do Charm no app**: Dispositivos › Charm › ⋯ › Ver tela mostra o que o Charm exibe agora, em
  pixels nítidos, com "Ao vivo" (uma imagem a cada 1,5 s), "Nova imagem" e "Baixar PNG". Serve para validar layouts
  e montar a documentação. Funciona pelo Wi-Fi, com ou sem cabo.
- **Custo zero sem pedido**: o Charm só envia a imagem (240×240, 115 KB) quando alguém pede. A cópia da tela que
  torna o print exato só existe enquanto alguém olha e some 2 minutos depois do último pedido.
- Servidor: `GET …/gadgets/{id}/screen` devolve o PNG; com `GADGET_SCREEN_DIR`, cada print também é salvo na pasta.

**Mudou (app)**
- Os Charms entram na lista de Dispositivos, com a aba **Charms** e a mesma linha dos computadores; Atualizar e
  Remover ficam no menu ⋯.
- Voz dos Charms no mesmo padrão da voz para texto: provedor e chave lado a lado, **Testar** lista os modelos pela
  API do provedor (Gemini, ElevenLabs, OpenAI) e as vozes com o estilo de cada uma (as 30 do Gemini; as da conta no
  ElevenLabs).

## 0.15.2 · Atualizar pelo app, confirmar só depois de conectar

**Novo**
- **Atualizar pelo app.** Configurações › Dispositivos › Charms lista cada Charm seu, conectado ou não, a versão e um
  botão "Atualizar para X" quando o servidor tem firmware mais novo. O clique conta como a confirmação manual: o
  Charm acende a tela, mostra o progresso e reinicia sozinho. Ele recusa e diz o motivo (conversa em andamento,
  bateria abaixo de 30% fora do USB, sem atualização), e o app mostra "Instalando" ou a falha. Teste no aparelho:
  0.15.1 para 0.15.2 em ~25 s, pedida pelo servidor.
- **Firmware novo só fica se conectar ao servidor.** Depois de uma atualização, a versão nova está em teste: só é
  confirmada quando conecta ao servidor. Se em 3 minutos não conectar, o Charm avisa na tela e volta sozinho para a
  anterior, e no boot seguinte diz "A X não deu certo · voltei para a Y" (e conta ao servidor quando reconectar).
  Teste no aparelho com uma 0.15.3 feita para não conectar: voltou para a 0.15.2 aos 3 min, com a nota na tela.
- **Escolher a voz (servidor).** Configurações › Voz › Voz dos Charms: provedor (Gemini, ElevenLabs ou formato
  OpenAI: OpenAI, Groq, Edge, Kokoro), chave, voz e modelo, com "Ouvir" antes de salvar. A chave fica selada no
  servidor e nunca volta ao navegador; trocar só a voz não pede a chave de novo. Só quem instalou o servidor vê, e
  nunca no agentes.chat Cloud. Sem escolha salva, vale a do ambiente (`TTS_*`). Teste com o Gemini real: amostra de
  2,4 s gerada em 2,4 s, salvar, trocar a voz sem chave e esquecer.

**Mudou**
- A opção "Clássica" da animação saiu (0.15.1): fica só o desenho por células, que gasta menos.
- A versão da imagem do firmware vem de `server.h`, para a nota de volta mostrar o número certo.

## 0.15.0 · Animação mais leve, mesmo desenho

**Mudou**
- O corpo do agente é desenhado por células: o tom de cada uma das 484 células é calculado uma vez (antes, uma vez por
  pixel, ~13 mil) e o contorno de cada tamanho fica guardado. Teste no computador: 10.820 quadros de 5 cores, 2
  tamanhos e todas as poses, **0 pixel diferente**, desenho do corpo **7,1× mais rápido**.
- Só as linhas que mudaram vão para a tela; quadro igual ao anterior não é enviado.
- Primeira medida no aparelho, tela principal: CPU **8%** (antes 13–17%), quadro **25 ms** (antes 39–59 ms), 6 quadros
  calculados e 4 enviados por segundo.
- Ajustes › Animação: "Nova" ou "Clássica" (o cálculo de antes), para comparar sem regravar (a Clássica saiu na
  0.15.1). O Charm manda `sentFps` e `frameUs` no diagnóstico.

## 0.14.3

**Mudou**
- Sai o ponto verde por cima do rosto. Quando o agente da tela terminou e você ainda não leu, a legenda diz
  "Respondeu · toque para ler", em verde. Os outros agentes seguem com o ponto verde no carrossel.

**Corrigido**
- O ponto verde aparecia mesmo com a resposta do agente aberta na tela: o "terminou" chegava enquanto você lia.
  Agora a resposta aberta conta como lida, e fechá-la limpa a marca.

## 0.14.2

**Corrigido**
- O toque podia morrer até tirar a bateria: o firmware nunca resetava o chip do toque (CST816), então quando só o
  ESP32 reiniciava (gravar pelo cabo, OTA) o chip continuava dormindo e calado. Agora o boot dá um pulso no reset do
  chip (pino 47) e, se ele parar de responder com a tela acesa, o Charm o reinicia sozinho (no máximo a cada 5 s).

## 0.14.1

**Corrigido**
- Na 0.14.0, a tela de aprovação ignorava todos os botões (até o PWR): o trecho do toque terminava a volta do laço
  mesmo sem toque, e o aperto do botão era descartado antes de ser lido. Só um cabo USB tirava o Charm dali. Agora só
  um gesto de toque termina a volta, e tocar no botão acerta qualquer ponto da metade de baixo da tela.
- O servidor só manda pedidos para a 0.14.1 em diante.

## 0.14.0 · Aprovações pelo Charm

**Novo**
- **Tela de decisão.** Quando um agente de uma conversa feita pelo Charm precisa de você, a tela mostra o pedido em
  português, o porquê e dois botões:
  - aprovar uma ação de ferramenta (o mesmo texto que o app mostra);
  - criar um agente que o agente propôs ("Criar o agente Ícaro?");
  - criar uma equipe proposta.
- **Três jeitos de responder:** toque no botão (Recusar à esquerda, Aprovar/Criar à direita), BOOT = sim, PLUS = não,
  ou **segure e fale** para responder com a sua voz em vez de sim ou não.
- PWR fecha sem decidir: o pedido continua esperando, a legenda diz "Precisa de você · toque para ver" e tocar no
  agente abre de novo. Ao reconectar, o servidor manda de novo só o que ainda espera; o que foi decidido no app some.
- O resultado sempre aparece na tela: "Aprovado", "Criado", "Recusado", "Já foi decidido", "Você não pode decidir
  isto. Abra o app." ou "Sem resposta do servidor · tente de novo" (depois de 10 s). Nada fica preso.
- **Rede fora do ar:** o assistente de Wi-Fi aceita digitar o nome da rede. Dá para cadastrar o roteador do celular em
  casa, com ele desligado, e o Charm entra nele quando aparecer.

## 0.13.0 · Opus a 24 kbps

**Novo**
- **A fala chega em Opus**, um pacote de 40 ms por mensagem, como no Hermes Gadget SDK. A mesma resposta de 12,7 s
  caiu de **395 KB (PCM) para 34 KB (22 kbps)**: quase **12× menos dados**. Um minuto de fala fica em ~170 KB em vez
  de ~1,9 MB, o que torna o uso no 4G (roteador do celular) viável.
- Servidor: libopus do sistema por `bun:ffi`, opcional (sem a biblioteca, segue PCM). Firmware: libopus da Xiph
  (`78/esp-opus`, BSD), decodificando cada pacote assim que chega.

**Corrigido**
- O Charm **reiniciava no fim de cada resposta falada** na 0.12.0. Causa: ao pôr a resposta na fila, o firmware
  copiava o evento e depois liberava a cópia original, que ainda apontava para a fala tocando (uso depois de
  liberar). A queda de Wi-Fi que aparecia era o reinício.

## 0.12.0 · Fala em fluxo

**Novo**
- **A resposta começa a tocar em menos de 1 s.** O servidor usa o modo em fluxo do provedor de voz e o Charm toca
  enquanto o resto chega. O texto aparece na tela na hora.
  - Antes: o servidor esperava a voz inteira (6,8 s para 45 s de fala no Gemini) e o Charm baixava tudo (1,4 MB)
    antes da primeira palavra.
  - Depois: primeiro pedaço de voz em **0,46–0,64 s** (medido no servidor), geração ~7× mais rápida que a fala.
- As páginas da resposta acompanham a fala usando a duração estimada até a real chegar.
- Diagnóstico de Wi-Fi: o Charm passa a mandar quantas vezes caiu, o motivo do roteador, quedas da conexão com o
  servidor e quanto tempo cochilou.

**Mudou (servidor)**
- **Só uma voz responde.** Quando um agente consulta outro, o servidor gravava na sua conversa a pergunta repassada,
  um aviso interno em inglês e a resposta do colega, e o Charm falava as três. Agora só a resposta final do agente
  com quem você falou chega ao Charm.
- **O Charm não acorda pelo que você faz no app.** Pensando, escrevendo, status, trabalho e respostas só vêm de
  conversas que você começou pelo Charm. Se você retoma a conversa no app, o Charm recebe "parou" e volta a dormir.
- Frases que o servidor escreve pelo agente ("Isso vai levar um tempo…", "Parado por…") viram linha de status, sem voz.

## 0.11.0 · Bateria e cancelar a fala

**Novo**
- **Cancelar uma fala antes de enviar:** PLUS durante a gravação; falando pelo BOOT, tocar ou deslizar na tela;
  falando pelo dedo, deslizar para baixo. Aparece "Cancelado · nada foi enviado" e nada vai para o agente.

**Bateria** (ver números em `HISTORIA.md`)
- Processador de 80 a 240 MHz (sobe só para desenhar, gravar e tocar), antes fixo em 240 MHz.
- **Cochilo (light sleep) na bateria com a tela apagada**, com os botões acordando na hora e o Wi-Fi recebendo o
  servidor a cada ~300 ms.
- Codecs de áudio, amplificador e I2S desligam 3 s depois do último som (ligados, prendiam o chip a 240 MHz).
- O painel da tela dorme junto com a luz, e nada é enviado a ele enquanto dorme.
- Animação desenha e envia só a área do agente, a 10 quadros/s em ação e 7 parada; a tela inteira a cada 10 s.
- A tela escurece nos 8 s antes de apagar.
- Wi-Fi sem economia durante a conversa (mais rápido), economia mínima com a tela acesa, máxima cochilando.

## 0.10.0 · Recados do dia a dia

- Aviso de atualização disponível (ponto verde e ícone na barra).
- Tocar no agente mostra a **última conversa** com ele (só a última troca, para caber na memória).
- **Segurar a tela para falar**, opcional nos Ajustes (desligado por padrão, contra toques sem querer).
- **Ponto verde** no seletor quando um agente terminou enquanto você olhava outro.
- **Só texto:** dá para usar sem voz (o servidor nem gera o áudio).
- O Charm manda, a cada minuto, números de uso (bateria, CPU, quadros, Wi-Fi) para o diagnóstico de bateria.

## 0.9.0 · Wi-Fi e toque nos Ajustes

- Menu de Wi-Fi: redes salvas, adicionar até 5, conectar agora, esquecer.
- Gestos: segurar no relógio abre os Ajustes; deslizar para baixo/cima anda; toque entra; editando, direita aumenta
  e esquerda diminui; dois toques ou segurar salva.

## 0.8.x · Atualização pelo Wi-Fi (OTA)

- **0.8.0:** Ajustes › Atualizar consulta o servidor, mostra a versão e só grava quando você confirma com BOOT.
  Confere o SHA-256, grava no outro espaço de firmware e volta sozinho para o anterior se o novo não subir.
  Sempre manual, nunca automático. Recusa com bateria abaixo de 30% fora do USB.
- **0.8.1:** primeira atualização feita pelo ar, sem cabo.
- **0.8.2:** o Wi-Fi não fica mais preso em "procurando" (desconecta antes de trocar de rede; trata "entrou mas não
  ganhou endereço" e "perdeu o endereço").

## 0.7.0 · Bateria na tela

- Barra de status: hora, força do Wi-Fi, conexão com o servidor, mudo, bateria e carregando.
- Animação de carregando, sons próprios para plugar, bateria cheia e bateria fraca (20% e 10%), desligamento
  seguro abaixo de 3,35 V.

## 0.6.0 · Voz e conforto

- O Charm só fala respostas de conversas feitas pelo Charm; quem fala pelo app lê no app.
- Tela de resposta navegável que não some sozinha (PWR fecha).
- Voz com vários provedores no servidor: Gemini, ElevenLabs e qualquer serviço no formato da OpenAI (inclui Groq e
  Edge TTS). Voz padrão pt-BR multilíngue.
- Desligar segurando PWR por 3 s, com contagem na tela, ou pelos Ajustes.
- Animações novas: respiração, cabeça que vira com sombreamento, piscadas, expressões.

## 0.5.0 · Cada agente com a sua resposta

- A resposta de um agente abre numa tela própria, com o rosto e o nome de quem respondeu, e nunca aparece no rosto
  de outro. Fila de respostas.
- Status de trabalho como no app ("Navegando na web", "Em segundo plano · update em ~9 min").
- Correção: estouro de pilha na tarefa principal fazia o Charm reiniciar ao receber a lista de agentes ("Conectando…"
  eterno).
- Nunca mais "Conectando…" para sempre: depois de 8 s a tela diz o motivo; depois de 45 s refaz a conexão do zero.

## 0.4.0 · Primeira conversa

- Segurar BOOT, falar e soltar: a voz vai para a DM com o agente da tela, como mensagem de voz "via Charm", e a
  resposta volta falada.
- Troca de agente deslizando o dedo ou com PLUS; cada agente com a cor, os olhos e o acessório do app.

## 0.3.0 · Pareamento

- QR code na tela abre a página de conexão no celular; você compara o código e aceita. O Charm recebe uma única vez
  um token próprio (o servidor guarda só o hash). Remover no app revoga na hora.

## 0.1–0.2 · Base

- Tela, cores e orientação; rosto do agente desenhado com o motor do app.
- Áudio: gravar e tocar, volume com curva perceptual (100% = máximo sem distorção) e reforço da voz gravada.
- Ajustes guardados na memória: volume, brilho, tempo de tela, desligar sozinho, poupar bateria. Fonte Onest e cores
  do tema escuro do agentes.chat.
- Assistente de Wi-Fi pelo celular (rede própria do Charm, QR code, portal que abre sozinho), até 5 redes e o
  endereço do servidor (Cloud ou self-hosted).
- Tabela de partições com dois espaços de firmware e rollback, pronta para OTA desde o começo.
