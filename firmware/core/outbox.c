#include "outbox.h"

#include <string.h>

#include "os.h"
#include "store.h"

static const char *TAG = "caixa";

#define MAGIC 0x31305143u   // "CQ01"
#define COMMITTED 0x00C0FFEEu
#define HEAD 32u
#define MAX_ITEMS 1024  // registros esperando ao mesmo tempo (uma fala tem pelo menos 4 KB: ~16 min de fala ou mais)
#define PACKET_MAX 1024u

typedef struct {
  uint32_t magic, seq;
  uint16_t kind, meta_len;
  uint32_t hcrc;    // dos 12 bytes de cima
  uint32_t len;     // ao fechar
  uint32_t pcrc;    // ao fechar
  uint32_t commit;  // ao fechar: COMMITTED
  uint32_t done;    // 0xFFFFFFFF esperando, 0 entregue
} head_t;
_Static_assert(sizeof(head_t) == HEAD, "o cabeçalho tem 32 bytes");

static os_lock_t lock;
static bool ready;
static uint32_t sectors;    // na área
static uint32_t next_seq;
static uint32_t head;       // o setor onde começa o próximo registro
static outbox_item_t *items;  // os que esperam, em ordem (PSRAM)
static int item_count;

// O registro sendo escrito.
static struct {
  bool open, failed;
  uint32_t seq, sector;
  uint32_t written;  // bytes depois do cabeçalho
  uint32_t erased;   // setores já apagados a partir de `sector`
  uint32_t crc;
  head_t h;
} w;

static uint32_t crc32(uint32_t crc, const uint8_t *p, size_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *p++;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

static uint32_t head_crc(const head_t *h) { return crc32(0, (const uint8_t *)h, 12); }

static uint32_t sectors_of(uint32_t bytes) { return (HEAD + bytes + STORE_SECTOR - 1) / STORE_SECTOR; }

// O endereço do byte `off` de um registro que começa no setor `sector` (dando a volta no fim da área).
static uint32_t addr(uint32_t sector, uint32_t off) {
  uint64_t a = (uint64_t)sector * STORE_SECTOR + off;
  return (uint32_t)(a % ((uint64_t)sectors * STORE_SECTOR));
}

// Lê ou escreve `len` bytes a partir do byte `off` do registro, em pedaços que não cruzam o fim da área.
static bool span(bool write, uint32_t sector, uint32_t off, void *buf, size_t len) {
  uint8_t *p = buf;
  const uint32_t size = sectors * STORE_SECTOR;
  while (len) {
    uint32_t a = addr(sector, off);
    size_t n = size - a < len ? size - a : len;
    if (!(write ? store_write(a, p, n) : store_read(a, p, n))) return false;
    p += n, off += (uint32_t)n, len -= n;
  }
  return true;
}

// Os setores livres a partir de `head`: até o mais antigo que espera, ou a área inteira.
static uint32_t free_sectors(void) {
  if (!item_count) return sectors;
  return (items[0].sector + sectors - head) % sectors;
}

bool outbox_init(void) {
  if (ready) return true;
  if (!store_init() || store_size() < 4 * STORE_SECTOR) {
    LOGW(TAG, "sem a área de guardar: nada fica para depois");
    return false;
  }
  if (!lock) lock = os_mutex_new();
  sectors = store_size() / STORE_SECTOR;
  items = os_big_calloc(MAX_ITEMS, sizeof *items);
  if (!items) return false;
  // O cabeçalho de cada setor: os registros que esperam e o mais novo de todos (depois dele vem o próximo).
  int64_t t0 = os_us();
  uint32_t newest = 0, newest_sector = 0, newest_span = 0;
  bool any = false;
  for (uint32_t s = 0; s < sectors; s++) {
    head_t h;
    if (!store_read(s * STORE_SECTOR, &h, sizeof h) || h.magic != MAGIC || h.hcrc != head_crc(&h)) continue;
    bool closed = h.commit == COMMITTED && h.len != 0xFFFFFFFFu && sectors_of(h.len) <= sectors;
    if (!any || (int32_t)(h.seq - newest) > 0) {
      any = true;
      newest = h.seq, newest_sector = s;
      newest_span = closed ? sectors_of(h.len) : 0;  // aberto (faltou energia): o próximo vem no lugar dele
    }
    if (!closed || h.done != 0xFFFFFFFFu || item_count == MAX_ITEMS) continue;
    items[item_count++] = (outbox_item_t){
        .seq = h.seq, .kind = (outbox_kind_t)h.kind, .sector = s, .len = h.len, .meta_len = h.meta_len};
  }
  // Em ordem de chegada (poucos: inserção basta).
  for (int i = 1; i < item_count; i++)
    for (int j = i; j > 0 && (int32_t)(items[j].seq - items[j - 1].seq) < 0; j--) {
      outbox_item_t t = items[j];
      items[j] = items[j - 1], items[j - 1] = t;
    }
  next_seq = any ? newest + 1 : 1;
  head = any ? (newest_sector + newest_span) % sectors : 0;
  ready = true;
  LOGI(TAG, "%d registro(s) esperando a internet, %u KB livres (lidos em %lld ms)", item_count,
       (unsigned)(free_sectors() * (STORE_SECTOR / 1024)), (long long)((os_us() - t0) / 1000));
  return true;
}

bool outbox_ready(void) { return ready; }

// Garante apagados os setores até o byte `end` do registro aberto; false se encostaria no que espera.
static bool make_room(uint32_t end) {
  uint32_t need = sectors_of(end - HEAD);
  if (need <= w.erased) return true;
  os_take(lock, OS_FOREVER);
  uint32_t room = free_sectors();
  os_give(lock);
  if (need > room || need >= sectors) return false;
  while (w.erased < need) {
    if (!store_erase(((w.sector + w.erased) % sectors) * STORE_SECTOR)) return false;
    w.erased++;
  }
  return true;
}

static bool append(const void *data, size_t len) {
  if (!w.open || w.failed) return false;
  uint32_t end = HEAD + w.written + (uint32_t)len;
  if (!make_room(end) || !span(true, w.sector, HEAD + w.written, (void *)data, len)) {
    w.failed = true;
    return false;
  }
  w.crc = crc32(w.crc, data, len);
  w.written += (uint32_t)len;
  return true;
}

bool outbox_begin(outbox_kind_t kind, const char *meta) {
  if (!ready || w.open) return false;
  size_t meta_len = meta ? strlen(meta) : 0;
  if (meta_len > 2048) return false;
  os_take(lock, OS_FOREVER);
  memset(&w, 0, sizeof w);
  w.open = true;
  w.seq = next_seq++;
  w.sector = head;
  os_give(lock);
  w.h = (head_t){.magic = MAGIC, .seq = w.seq, .kind = (uint16_t)kind, .meta_len = (uint16_t)meta_len};
  w.h.hcrc = head_crc(&w.h);
  w.h.len = w.h.pcrc = w.h.commit = w.h.done = 0xFFFFFFFFu;
  if (!make_room(HEAD) || !span(true, w.sector, 0, &w.h, HEAD)) {
    w.open = false;
    return false;
  }
  return meta_len == 0 || append(meta, meta_len);
}

bool outbox_packet(const uint8_t *data, size_t len) {
  if (len == 0 || len > PACKET_MAX) return false;
  uint8_t n[2] = {(uint8_t)len, (uint8_t)(len >> 8)};
  return append(n, 2) && append(data, len);
}

bool outbox_commit(uint32_t *seq) {
  if (!w.open) return false;
  w.open = false;
  if (w.failed) return false;
  // O fim: tamanho, CRC e a marca de pronto, por cima dos 0xFF do cabeçalho.
  uint32_t tail[3] = {w.written, w.crc, COMMITTED};
  if (!span(true, w.sector, 16, tail, sizeof tail)) return false;
  os_take(lock, OS_FOREVER);
  bool kept = item_count < MAX_ITEMS;
  if (kept)
    items[item_count++] = (outbox_item_t){
        .seq = w.seq, .kind = (outbox_kind_t)w.h.kind, .sector = w.sector, .len = w.written, .meta_len = w.h.meta_len};
  head = (w.sector + sectors_of(w.written)) % sectors;
  os_give(lock);
  if (seq) *seq = w.seq;
  return kept;
}

void outbox_abort(void) { w.open = false; }

int outbox_count(int kind) {
  if (!ready) return 0;
  os_take(lock, OS_FOREVER);
  int n = 0;
  for (int i = 0; i < item_count; i++) n += kind == 0 || items[i].kind == (outbox_kind_t)kind;
  os_give(lock);
  return n;
}

uint32_t outbox_free_kb(void) {
  if (!ready) return 0;
  os_take(lock, OS_FOREVER);
  uint32_t s = free_sectors();
  os_give(lock);
  return s ? (s - 1) * (STORE_SECTOR / 1024) : 0;  // um setor fica de folga para o cabeçalho do próximo
}

bool outbox_oldest(outbox_item_t *out) {
  if (!ready) return false;
  os_take(lock, OS_FOREVER);
  bool any = item_count > 0;
  if (any) *out = items[0];
  os_give(lock);
  return any;
}

bool outbox_meta(const outbox_item_t *it, char *out, size_t size) {
  if (it->meta_len >= size || !span(false, it->sector, HEAD, out, it->meta_len)) return false;
  out[it->meta_len] = 0;
  return true;
}

bool outbox_packets(const outbox_item_t *it, bool (*each)(const uint8_t *, size_t, void *), void *ctx) {
  // Um leitor de cada vez (o laço principal).
  BIG_STATIC static uint8_t buf[PACKET_MAX];
  BIG_STATIC static char meta[2049];
  uint32_t off = HEAD, end = HEAD + it->len, crc = 0;
  if (it->meta_len) {
    if (!span(false, it->sector, off, meta, it->meta_len)) return false;
    crc = crc32(crc, (const uint8_t *)meta, it->meta_len);
    off += it->meta_len;
  }
  while (off + 2 <= end) {
    uint8_t n[2];
    if (!span(false, it->sector, off, n, 2)) return false;
    size_t len = n[0] | (n[1] << 8);
    if (len == 0 || len > PACKET_MAX || off + 2 + len > end || !span(false, it->sector, off + 2, buf, len)) return false;
    crc = crc32(crc32(crc, n, 2), buf, len);
    off += 2 + (uint32_t)len;
    if (!each(buf, len, ctx)) return false;
  }
  head_t h;
  if (!span(false, it->sector, 0, &h, HEAD) || h.pcrc != crc || off != end) {
    LOGW(TAG, "registro %u estragado (CRC)", (unsigned)it->seq);
    return false;
  }
  return true;
}

void outbox_done(uint32_t seq) {
  if (!ready) return;
  os_take(lock, OS_FOREVER);
  for (int i = 0; i < item_count; i++) {
    if (items[i].seq != seq) continue;
    uint32_t zero = 0;
    span(true, items[i].sector, 28, &zero, sizeof zero);
    memmove(items + i, items + i + 1, (size_t)(item_count - i - 1) * sizeof *items);
    item_count--;
    break;
  }
  os_give(lock);
}
