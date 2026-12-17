#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-$root/build-linux-release}"
dist="${2:-$root/dist/linux}"
mkdir -p "$dist/usr/bin" "$dist/usr/share/applications" "$dist/usr/share/icons/hicolor/scalable/apps"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --config Release
install -m 755 "$build/MiniCRM" "$dist/usr/bin/MiniCRM"
install -m 644 "$root/docs/minicrm.desktop" "$dist/usr/share/applications/minicrm.desktop"
install -m 644 "$root/docs/minicrm.svg" "$dist/usr/share/icons/hicolor/scalable/apps/minicrm.svg"
"${LINUXDEPLOYQT:-linuxdeployqt}" "$dist/usr/bin/MiniCRM" \
    -qmake="${QMAKE:-qmake6}" -bundle-non-qt-libs \
    -extra-plugins=sqldrivers/libqsqlpsql.so -unsupported-allow-new-glibc
