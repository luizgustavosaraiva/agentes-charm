// kv.h no simulador: um arquivo por chave em <estado>/kv/ (".s" texto, ".b" bloco).
#include "kv.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "sim.h"

static void path(char *out, size_t size, const char *space, const char *key, const char *ext) {
  snprintf(out, size, "%s/kv/%s.%s.%s", sim_state_dir(), space, key, ext);
}

bool kv_init(void) {
  char dir[512];
  snprintf(dir, sizeof dir, "%s/kv", sim_state_dir());
  mkdir(sim_state_dir(), 0700);
  return mkdir(dir, 0700) == 0 || access(dir, W_OK) == 0;
}

static bool read_file(const char *p, void *out, size_t *len) {
  FILE *f = fopen(p, "rb");
  if (!f) return false;
  size_t n = fread(out, 1, *len, f);
  bool more = fgetc(f) != EOF;
  fclose(f);
  if (more) return false;  // não cabe (como a NVS: erro)
  *len = n;
  return true;
}

static bool write_file(const char *p, const void *data, size_t len) {
  char tmp[600];
  snprintf(tmp, sizeof tmp, "%s.tmp", p);
  FILE *f = fopen(tmp, "wb");
  if (!f) return false;
  bool ok = fwrite(data, 1, len, f) == len;
  ok = fclose(f) == 0 && ok;
  return ok && rename(tmp, p) == 0;
}

bool kv_get_blob(const char *space, const char *key, void *out, size_t *len) {
  char p[512];
  path(p, sizeof p, space, key, "b");
  return read_file(p, out, len);
}

bool kv_set_blob(const char *space, const char *key, const void *data, size_t len) {
  char p[512];
  path(p, sizeof p, space, key, "b");
  return write_file(p, data, len);
}

bool kv_get_str(const char *space, const char *key, char *out, size_t size) {
  char p[512];
  path(p, sizeof p, space, key, "s");
  size_t len = size - 1;
  if (!read_file(p, out, &len)) return false;
  out[len] = 0;
  return true;
}

bool kv_set_str(const char *space, const char *key, const char *value) {
  char p[512];
  path(p, sizeof p, space, key, "s");
  return write_file(p, value, strlen(value));
}

bool kv_erase(const char *space, const char *key) {
  char p[512];
  path(p, sizeof p, space, key, "b");
  bool a = unlink(p) == 0;
  path(p, sizeof p, space, key, "s");
  return unlink(p) == 0 || a;
}

void kv_erase_all(void) {
  char dir[512];
  snprintf(dir, sizeof dir, "%s/kv", sim_state_dir());
  DIR *d = opendir(dir);
  if (!d) return;
  struct dirent *e;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char p[800];
    snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
    unlink(p);
  }
  closedir(d);
}
