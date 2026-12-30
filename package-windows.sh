#!/bin/bash
# Run in the "MSYS2 UCRT64" terminal after building. Puts skyreel.exe and every
# library it needs in build/skyreel-windows, which then runs on any Windows 10/11 PC.
set -euo pipefail
cd "$(dirname "$0")"
bin=${MINGW_PREFIX:-/ucrt64}/bin
out=build/skyreel-windows

[ -f build/skyreel.exe ] || { echo "Build Skyreel first (see README.md)."; exit 1; }
[ ! -e "$out" ] || { echo "$out already exists. Delete it and run this again."; exit 1; }
plugins=$(cygpath -u "$(qmake6 -query QT_INSTALL_PLUGINS)")

mkdir -p "$out"/{platforms,styles,tls}
cp build/skyreel.exe README.md LICENSE "$out/"
cp "$plugins/platforms/qwindows.dll" "$out/platforms/"
# For direct sign-in. Prefer Windows' own TLS, which needs no other files.
cp "$plugins/tls/qschannelbackend.dll" "$out/tls/" 2>/dev/null || cp "$plugins"/tls/*.dll "$out/tls/"
cp "$plugins"/styles/*.dll "$out/styles/" 2>/dev/null || true

# Everything the program and the plugins load from MSYS2, directly or indirectly.
find "$out" -name '*.exe' -o -name '*.dll' | while read -r f; do ldd "$f"; done |
    awk -v bin="$bin/" 'index($3, bin) == 1 { print $3 }' | sort -u |
    while read -r dll; do cp "$dll" "$out/"; done

for need in libmpv-2.dll Qt6Core.dll Qt6OpenGLWidgets.dll; do
    [ -f "$out/$need" ] || { echo "Something is missing: $need was not found."; exit 1; }
done
echo "Done: $out ($(du -sh "$out" | cut -f1))"
