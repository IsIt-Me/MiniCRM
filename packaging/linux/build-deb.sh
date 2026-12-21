#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out="${1:-$root/build/installers}"
version="${MINICRM_DEB_VERSION:-1.0.0-1}"
arch="$(dpkg --print-architecture)"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
[[ "$out" == /* ]] || out="$PWD/$out"
dpkg --validate-version "$version"
mkdir -p "$out" "$work/shlib/debian" "$work/stage/DEBIAN"

# Build against the target distribution, not a bundled Qt or another machine's libc.
cmake -S "$root" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$work/build" --parallel "${MINICRM_BUILD_JOBS:-2}"
ctest --test-dir "$work/build" --output-on-failure

stage="$work/stage"
DESTDIR="$stage" cmake --install "$work/build" --config Release
install -Dm644 "$root/packaging/linux/minicrm.desktop" "$stage/usr/share/applications/minicrm.desktop"
install -Dm644 "$root/assets/MiniCRM.png" "$stage/usr/share/icons/hicolor/512x512/apps/minicrm.png"
install -Dm644 "$root/assets/MiniCRM.svg" "$stage/usr/share/icons/hicolor/scalable/apps/minicrm.svg"

cat > "$work/shlib/debian/control" <<'CONTROL'
Source: minicrm
Section: utils
Priority: optional
Maintainer: MiniCRM project <local@localhost>

Package: minicrm
Architecture: any
Description: MiniCRM desktop client
CONTROL
dependencies="$(cd "$work/shlib" && dpkg-shlibdeps -O -e"$stage/usr/bin/MiniCRM")"
dependencies="${dependencies#shlibs:Depends=}"
[[ -n "$dependencies" && "$dependencies" != *$'\n'* ]] || { echo 'Cannot determine system library dependencies' >&2; exit 1; }

cat > "$stage/DEBIAN/control" <<CONTROL
Package: minicrm
Version: $version
Section: utils
Priority: optional
Architecture: $arch
Maintainer: MiniCRM project <local@localhost>
Depends: $dependencies, qt6-qpa-plugins
Recommends: libqt6sql6-psql
Description: MiniCRM desktop client
 MiniCRM manages client records, order histories and statistics.
 PostgreSQL and Ollama are optional external services.
CONTROL

if command -v desktop-file-validate >/dev/null; then
    desktop-file-validate "$stage/usr/share/applications/minicrm.desktop"
fi
output="$out/minicrm_${version}_${arch}.deb"
dpkg-deb --root-owner-group --build "$stage" "$work/minicrm.deb"
dpkg-deb --info "$work/minicrm.deb"
install -m 644 "$work/minicrm.deb" "$output"
printf '\nPackage ready: %s\n' "$output"
