#include "config.h"

#include <string.h>

#include "kv.h"
#include "os.h"

void config_server(char *out, int size) {
  if (kv_get_str("gadget", "server", out, (size_t)size)) return;
  strlcpy(out, CONFIG_DEFAULT_SERVER, size);
}

bool config_set_server(const char *url) {
  char clean[128];
  strlcpy(clean, url, sizeof clean);
  int n = strlen(clean);
  while (n && (clean[n - 1] == '/' || clean[n - 1] == ' ')) clean[--n] = 0;
  const char *host = strncmp(clean, "https://", 8) == 0 ? clean + 8 : strncmp(clean, "http://", 7) == 0 ? clean + 7 : NULL;
  if (!host || !host[0] || strchr(host, ' ')) return false;
  if (!kv_set_str("gadget", "server", clean)) return false;
  LOGI("config", "servidor: %s", clean);
  return true;
}

bool config_set_invite(const char *code) {
  int n = 0;
  for (const char *c = code; *c; c++, n++) {
    bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '-';
    if (!ok || n >= 16) return false;
  }
  if (n < 8 || !kv_set_str("gadget", "invite", code)) return false;
  LOGI("config", "convite guardado para o próximo pedido de código");
  return true;
}

void config_invite(char *out, int size) {
  if (!kv_get_str("gadget", "invite", out, (size_t)size)) out[0] = 0;
}

void config_clear_invite(void) { kv_erase("gadget", "invite"); }
