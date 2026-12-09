#!/bin/bash
# Compila o firmware para cada placa (ou só as pedidas): build/<placa>/agentes_gadget.bin.
# Uso: tools/build.sh [placa ...]   placas: as pastas em boards/.
set -euo pipefail
cd "$(dirname "$0")/.."
. "${IDF_EXPORT:-$HOME/esp/esp-idf-v6.1.1/export.sh}" >/dev/null 2>&1
tools/check_core.sh
mkdir -p build
boards=("$@")
[ ${#boards[@]} -gt 0 ] || boards=($(ls boards))
for b in "${boards[@]}"; do
  [ -f "boards/$b/sdkconfig.defaults" ] || { echo "placa desconhecida: $b" >&2; exit 1; }
  echo "== $b"
  idf.py -B "build/$b" -D SDKCONFIG="build/$b/sdkconfig" -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/$b/sdkconfig.defaults" reconfigure build >"build/$b.log" 2>&1 \
    || { tail -40 "build/$b.log"; exit 1; }
  grep -q "AGBOARD=$b" "build/$b/agentes_gadget.bin" || { echo "o binário de $b não diz a placa certa" >&2; exit 1; }
  ls -la "build/$b/agentes_gadget.bin"
done
