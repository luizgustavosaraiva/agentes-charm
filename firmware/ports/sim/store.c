// store.h no simulador: <estado>/storage.bin, do tamanho da partição `storage`, com as regras da flash NOR (apagar põe
// 0xFF, gravar só desce bits), para que o que roda aqui se porte como no aparelho, falta de energia incluída.
#include "store.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sim.h"

#define SIM_STORE_SIZE 0x7E0000u  // a partição `storage` de partitions.csv

static int fd = -1;

bool store_init(void) {
  if (fd >= 0) return true;
  char path[512];
  snprintf(path, sizeof path, "%s/storage.bin", sim_state_dir());
  mkdir(sim_state_dir(), 0700);
  fd = open(path, O_RDWR | O_CREAT, 0600);
  if (fd < 0) return false;
  struct stat st;
  if (fstat(fd, &st) == 0 && (uint32_t)st.st_size < SIM_STORE_SIZE) {
    // Novo: tudo apagado, como uma flash que nunca foi gravada.
    static uint8_t erased[STORE_SECTOR];
    memset(erased, 0xFF, sizeof erased);
    for (uint32_t off = (uint32_t)st.st_size / STORE_SECTOR * STORE_SECTOR; off < SIM_STORE_SIZE; off += STORE_SECTOR)
      if (pwrite(fd, erased, STORE_SECTOR, off) != STORE_SECTOR) return false;
  }
  return true;
}

uint32_t store_size(void) { return fd >= 0 ? SIM_STORE_SIZE : 0; }

static bool inside(uint32_t off, size_t len) { return fd >= 0 && off <= SIM_STORE_SIZE && len <= SIM_STORE_SIZE - off; }

bool store_read(uint32_t off, void *out, size_t len) {
  return inside(off, len) && pread(fd, out, len, off) == (ssize_t)len;
}

bool store_write(uint32_t off, const void *data, size_t len) {
  if (!inside(off, len)) return false;
  uint8_t old[256];
  const uint8_t *in = data;
  for (size_t done = 0; done < len;) {
    size_t n = len - done < sizeof old ? len - done : sizeof old;
    if (pread(fd, old, n, off + done) != (ssize_t)n) return false;
    for (size_t i = 0; i < n; i++) old[i] &= in[done + i];  // NOR: só desce bits
    if (pwrite(fd, old, n, off + done) != (ssize_t)n) return false;
    done += n;
  }
  return true;
}

bool store_erase(uint32_t off) {
  if (off % STORE_SECTOR || !inside(off, STORE_SECTOR)) return false;
  uint8_t erased[STORE_SECTOR];
  memset(erased, 0xFF, sizeof erased);
  return pwrite(fd, erased, STORE_SECTOR, off) == STORE_SECTOR;
}
