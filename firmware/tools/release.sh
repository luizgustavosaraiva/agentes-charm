#!/bin/bash
# Prepara uma versão para publicar, a partir de tools/build.sh já rodado: em <saída>/ (padrão build/release),
#   charm-<versão>-<placa>-completo.bin   a flash inteira (bootloader, partições, app), para gravar do zero pelo navegador
#   charm-<versão>-<placa>.bin            só o app, para a atualização pelo agentes.chat (OTA)
#   install-<placa>.json                  o manifesto do instalador (ESP Web Tools)
#   manifest.json                         o manifesto de atualização que o servidor lê (da release, ou da pasta)
#   min-version.txt                       a versão mínima, quando a seção da versão no CHANGELOG tem "min-version: x.y.z"
#                                         (a atualização aparece como importante para quem está abaixo dela)
#   placas.json                           as placas e os seus manifestos, para a página de instalação (site/)
# Uso: tools/release.sh [saída]
set -euo pipefail
cd "$(dirname "$0")/.."
. "${IDF_EXPORT:-$HOME/esp/esp-idf-v6.1.1/export.sh}" >/dev/null 2>&1
mkdir -p "${1:-build/release}"
out="$(cd "${1:-build/release}" && pwd)"  # absoluto: o merge-bin roda dentro da pasta de cada placa
version="$(sed -n 's/^#define CHARM_FIRMWARE "\(.*\)"/\1/p' core/server.h)"
boards_json=""
list_json=""
for b in $(ls boards); do
  dir="build/$b"
  [ -f "$dir/agentes_charm.bin" ] || { echo "compile antes: tools/build.sh $b" >&2; exit 1; }
  full="charm-$version-$b-completo.bin"
  app="charm-$version-$b.bin"
  (cd "$dir" && python -m esptool --chip esp32s3 merge-bin -o "$out/$full" @flash_args >/dev/null)
  cp "$dir/agentes_charm.bin" "$out/$app"
  title="$(sed -n 's/^#define BOARD_TITLE "\(.*\)"/\1/p' "boards/$b/board.h")"
  cat > "$out/install-$b.json" <<JSON
{
  "name": "Agentes Charm · $title",
  "version": "$version",
  "new_install_prompt_erase": true,
  "builds": [{ "chipFamily": "ESP32-S3", "parts": [{ "path": "$full", "offset": 0 }] }]
}
JSON
  boards_json="$boards_json${boards_json:+,}\"$b\":\"$app\""
  list_json="$list_json${list_json:+,}{\"id\":\"$b\",\"title\":\"$title\",\"install\":\"install-$b.json\"}"
  echo "$b: $(du -h "$out/$full" | cut -f1) completo, $(du -h "$out/$app" | cut -f1) de atualização"
done
notes="$(awk '/^## '"$version"' /{f=1; sub(/^## [^·]*· [^·]*· /, ""); print; exit}' ../docs/CHANGELOG.md)"
printf '{"version":"%s","notes":"%s","boards":{%s}}\n' "$version" "${notes//\"/\\\"}" "$boards_json" > "$out/manifest.json"
printf '{"version":"%s","boards":[%s]}\n' "$version" "$list_json" > "$out/placas.json"
min="$(awk '/^## /{f=($2=="'"$version"'")} f && /min-version: *[0-9]+\.[0-9]+\.[0-9]+/{match($0,/[0-9]+\.[0-9]+\.[0-9]+/); print substr($0,RSTART,RLENGTH); exit}' ../docs/CHANGELOG.md)"
rm -f "$out/min-version.txt"
[ -n "$min" ] && echo "$min" > "$out/min-version.txt" && echo "versão mínima: $min"
echo "versão $version em $out"
