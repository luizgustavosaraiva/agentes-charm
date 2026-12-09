#!/bin/bash
# Compila o núcleo do firmware (firmware/core) com a porta do simulador (firmware/ports/sim) numa biblioteca:
# build/sim/libagsim.so. O mesmo código das placas; só os drivers mudam. Precisa de um compilador C e da libopus.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
fw="$here/../firmware"
out="$fw/build/sim"
mkdir -p "$out"
"$fw/tools/check_core.sh" >/dev/null
cjson="$(dirname "$(find "$fw/managed_components" -name cJSON.c | head -1)")"
[ -n "$cjson" ] || { echo "falta o cJSON: compile o firmware uma vez (tools/build.sh) para baixar os componentes" >&2; exit 1; }
# AGSIM_VERSION=0.1.0 faz o aparelho virtual se dizer de uma versão antiga: o servidor oferece a atualização.
version=()
[ -n "${AGSIM_VERSION:-}" ] && version=("-DGADGET_FIRMWARE=\"$AGSIM_VERSION\"")
cc -std=gnu11 "${version[@]}" -O1 -g -fPIC -shared -D_GNU_SOURCE -Wall -Wno-unused-function -Wno-format-truncation \
  -I"$fw/core" -I"$fw/core/third_party" -I"$fw/ports/include" -I"$fw/ports/sim" -I"$cjson" -I/usr/include/opus \
  "$fw"/core/*.c "$fw"/core/third_party/*.c "$fw"/ports/sim/*.c "$cjson/cJSON.c" \
  -lopus -lm -lpthread -o "$out/libagsim.so"
echo "$out/libagsim.so"
