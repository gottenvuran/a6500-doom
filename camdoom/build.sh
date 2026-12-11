#!/usr/bin/env bash
# Builds camdoom.apk: our platform layer + doomgeneric engine sources.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(dirname "$HERE")"
DG="$ROOT/doomgeneric/doomgeneric"
export SRC_EXTRA="$(sed "s|\([^ ]*\.c\)|$DG/\1|g" "$HERE/doom_sources.txt")"
export CFLAGS_EXTRA="-I$DG -I$HERE/include -I$HERE/jni -I$HERE/jni/opl -include $HERE/include/camlog.h -g -DCAMDOOM -DFEATURE_SOUND -DNORMALUNIX -DLINUX -D_DEFAULT_SOURCE -DDOOMGENERIC_RESX=640 -DDOOMGENERIC_RESY=400 -std=gnu99 -Wno-everything"
export LDLIBS_EXTRA="-ljnigraphics -lm"
"$ROOT/build-apk.sh" "$HERE" camdoom "$HERE/camdoom.apk"
