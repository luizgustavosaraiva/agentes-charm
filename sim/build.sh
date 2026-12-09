#!/bin/bash
# Compila o núcleo do firmware (firmware/core) com a porta do simulador (firmware/ports/sim) numa biblioteca:
# build/sim/libagsim.so. O mesmo código das placas; só os drivers mudam. Precisa de um compilador C e da libopus.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
fw="$here/../firmware"
out="$fw/build/sim"
mkdir -p "$out"
"$fw/tools/check_core.sh" >/dev/null
# O cJSON: o mesmo que o firmware usa (managed_components, depois de tools/build.sh); sem ele, a mesma versão do
# repositório do autor (o CI do simulador não instala o ESP-IDF).
cjson="$(dirname "$(find "$fw/managed_components" -name cJSON.c 2>/dev/null | head -1)" 2>/dev/null || true)"
if [ ! -f "$cjson/cJSON.c" ]; then
  cjson="$out/cjson"
  [ -f "$cjson/cJSON.c" ] || git -c advice.detachedHead=false clone -q --depth 1 -b v1.7.19 https://github.com/DaveGamble/cJSON "$cjson"
fi
# AGSIM_VERSION=0.1.0 faz o aparelho virtual se dizer de uma versão antiga: o servidor oferece a atualização.
version=()
[ -n "${AGSIM_VERSION:-}" ] && version=("-DGADGET_FIRMWARE=\"$AGSIM_VERSION\"")
cc -std=gnu11 "${version[@]}" -O1 -g -fPIC -shared -D_GNU_SOURCE -Wall -Wno-unused-function -Wno-format-truncation \
  -I"$fw/core" -I"$fw/core/third_party" -I"$fw/ports/include" -I"$fw/ports/sim" -I"$cjson" -I/usr/include/opus \
  "$fw"/core/*.c "$fw"/core/third_party/*.c "$fw"/ports/sim/*.c "$cjson/cJSON.c" \
  -lopus -lm -lpthread -o "$out/libagsim.so"
echo "$out/libagsim.so"
