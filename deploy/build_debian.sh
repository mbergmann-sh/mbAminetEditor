#!/bin/bash
# Baut ein natives .deb-Paket für die laufende Debian- oder Ubuntu-Version.
# Ergebnis: Output/mbamineteditor_<Version>_<Architektur>-<Codename>.deb
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

for tool in dpkg-buildpackage dpkg-parsechangelog dh; do
    if ! command -v "$tool" >/dev/null; then
        echo "Es fehlt: $tool" >&2
        echo "Bitte installieren: sudo apt install build-essential debhelper qt6-base-dev qt6-tools-dev-tools qt6-l10n-tools" >&2
        exit 1
    fi
done

# Codename aus /etc/os-release, z. B. trixie, bookworm oder noble
codename="$(. /etc/os-release && echo "${VERSION_CODENAME:-}")"
if [ -z "$codename" ]; then
    # Debian testing/unstable setzt VERSION_CODENAME nicht immer.
    codename="$(. /etc/os-release && echo "${ID:-linux}${VERSION_ID:-}")"
fi
if [ "$codename" = "bullseye" ]; then
    echo "Hinweis: Debian 11 (bullseye) wird nicht unterstützt und erhält keine Updates mehr." >&2
fi

version="$(sed -n 's/^VERSION *= *//p' mbAminetEditor.pro)"
if [ "$(dpkg-parsechangelog -S Version)" != "$version" ]; then
    echo "Die Versionen in mbAminetEditor.pro und debian/changelog stimmen nicht überein." >&2
    exit 1
fi
arch="$(dpkg --print-architecture)"

# In einer Kopie bauen, damit der Quellordner sauber bleibt.
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/src"
tar -c --exclude=./Output --exclude='./build*' --exclude=./.git . | tar -x -C "$work/src"
# ZIP-Programme verlieren gelegentlich das Ausführungsrecht.
chmod +x "$work/src/debian/rules"

(cd "$work/src" && dpkg-buildpackage -b -us -uc)

mkdir -p Output
target="Output/mbamineteditor_${version}_${arch}-${codename}.deb"
cp "$work/mbamineteditor_${version}_${arch}.deb" "$target"
echo
echo "Fertig: $target"
echo "Installieren: sudo apt install ./$target"
