#!/bin/sh
# tests/pixelfx/run.sh <pixelfx checkout>   (needs node >= 18 and gcc or clang)
set -eu
PFX=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0
CC=${CC:-cc}
F="-std=c11 -Wall -Wextra -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -ffp-contract=off -I $ROOT/framework/application_api"
$CC $F "$HERE/parity.c" -o "$T/parity"
$CC $F "$HERE/player.c" -o "$T/player"

node "$HERE/parity.mjs" "$PFX" "$T/js.bin"
"$T/parity" "$T/c.bin"
if cmp -s "$T/js.bin" "$T/c.bin"; then echo "core: identical to pixelfx, byte for byte"
else echo "core: $(cmp -l "$T/js.bin" "$T/c.bin" | wc -l) bytes differ from pixelfx"; exit 1; fi

for id in fire/campfire explosions/big-explosion ui/confetti; do
    node "$ROOT/tools/pixelfx/bake.mjs" --src "$PFX" --out "$T/clips" "$id" >/dev/null
    node "$HERE/player.mjs" "$PFX" "$id" "$T/ref.bin"
    printf '%s: ' "$id"
    "$T/player" "$T/clips/$id.pfx" "$T/ref.bin"
done
"$T/player" "$T/clips/ui/confetti.pfx"
