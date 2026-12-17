// A caixa de saída que sobrevive ao desligar: o que o Charm guardou para mandar ao servidor quando der (a fala dita
// sem internet, os pedaços do gravador, os pedidos do gravador), em ordem, na partição `storage` (store.h).
//
// Formato: um registro começa sempre no começo de um setor de 4 KB e segue pelos setores seguintes (dando a volta no
// fim da área). Os 32 bytes do começo dizem o que é: a marca, o número em ordem, o tipo, o tamanho do `meta` e o CRC
// disso; o tamanho do resto, o CRC dele e a marca de pronto entram só ao fechar (gravar só desce bits, então dá para
// escrever depois em cima de 0xFF), e "entregue" é zerar uma palavra. Um registro sem a marca de pronto (faltou
// energia no meio) não existe. Depois do cabeçalho vêm o `meta` (JSON) e os pacotes, cada um com 2 bytes de tamanho.
// Na partida, ler o cabeçalho de cada setor refaz a lista do que espera; o espaço livre é o que vem depois do último
// registro até o mais antigo que ainda espera, e os setores são apagados só quando a escrita chega neles.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
  OUTBOX_TALK = 1,  // uma fala dita sem internet: `meta` são os campos do talk.start, os pacotes a fala em Opus
  OUTBOX_REC = 2,   // um pedaço do gravador, do mesmo jeito
  OUTBOX_CTRL = 3,  // um pedido sem áudio: `meta` é o frame inteiro (rec.start, rec.stop…)
} outbox_kind_t;

typedef struct {
  uint32_t seq;
  outbox_kind_t kind;
  uint32_t sector;  // onde começa
  uint32_t len;     // o `meta` e os pacotes, em bytes
  uint16_t meta_len;
} outbox_item_t;

// Abre a caixa e refaz a lista do que espera. false sem a área (o resto funciona sem guardar nada).
bool outbox_init(void);
bool outbox_ready(void);

// Um registro novo, escrito aos poucos por uma tarefa de cada vez. false: não há área ou não há espaço.
bool outbox_begin(outbox_kind_t kind, const char *meta);
bool outbox_packet(const uint8_t *data, size_t len);
// Fecha o registro (passa a esperar a vez); false se algo deu errado no caminho (aí ele não existe).
bool outbox_commit(uint32_t *seq);
void outbox_abort(void);

// Quantos registros esperam (`kind` 0: todos).
int outbox_count(int kind);
// Quantos KB ainda cabem.
uint32_t outbox_free_kb(void);
// O mais antigo que espera; false se nenhum.
bool outbox_oldest(outbox_item_t *out);
// O `meta` do registro (com o 0 no fim); false se não coube ou não deu para ler.
bool outbox_meta(const outbox_item_t *it, char *out, size_t size);
// Passa cada pacote a `each` (que devolve false para parar). false se a leitura falhou, se `each` parou ou se o CRC
// não bate (o registro estragou).
bool outbox_packets(const outbox_item_t *it, bool (*each)(const uint8_t *data, size_t len, void *ctx), void *ctx);
// O registro foi entregue (ou recusado de vez): sai da lista, e o espaço dele volta quando a escrita chegar lá.
void outbox_done(uint32_t seq);
