#!/bin/bash
# A regra do núcleo: nada em core/ inclui o ESP-IDF, o FreeRTOS, o cabeçalho de uma placa ou um driver. O núcleo
# conversa com o dispositivo só por ports/include. Sai com erro e mostra a linha que quebra a regra.
set -uo pipefail
cd "$(dirname "$0")/.."
bad=$(grep -rnE '#include *[<"](esp_|freertos/|driver/|hal/|soc/|nvs|sdkconfig|lwip/|mbedtls/|psa/|board\.h|boards/|audio_bus\.h)' core/ \
  | grep -v '^core/third_party/')
calls=$(grep -rnE '\b(esp_[a-z_]+|x(Task|Queue|Semaphore)[A-Za-z]*|vTask[A-Za-z]*|heap_caps_[a-z_]+|gpio_[a-z_]+|nvs_[a-z_]+)\s*\(' core/ \
  | grep -v '^core/third_party/')
macros=$(grep -rnE '\bBOARD_[A-Z0-9_]+' core/)
if [ -n "$bad$calls$macros" ]; then
  echo "O núcleo (core/) está usando o dispositivo direto. Passe pela interface de ports/include:" >&2
  printf '%s\n' "$bad" "$calls" "$macros" | grep -v '^$' >&2
  exit 1
fi
echo "núcleo limpo: só ports/include"
