#!/bin/bash
# Baut mbAminetEditor.app und daraus ein .pkg und ein .dmg in Output/.
#
#   ./deploy/build_macos.sh
#
# Umgebungsvariablen (alle optional):
#   QT_DIR              Qt-Verzeichnis, z. B. ~/Qt/6.4.3/macos
#   SIGN_APP            "Developer ID Application: ..." für das Programm
#   SIGN_INSTALLER      "Developer ID Installer: ..." für das .pkg
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

if [ -n "${QT_DIR:-}" ]; then
    PATH="$QT_DIR/bin:$PATH"
fi
qmake="$(command -v qmake6 || command -v qmake || true)"
if [ -z "$qmake" ] || ! command -v macdeployqt >/dev/null; then
    echo "qmake oder macdeployqt nicht gefunden. Bitte QT_DIR setzen, z. B.:" >&2
    echo "  QT_DIR=~/Qt/6.4.3/macos ./deploy/build_macos.sh" >&2
    exit 1
fi
qt_version="$("$qmake" -query QT_VERSION)"
case "$qt_version" in
    6.[234].*) ;;
    6.*) echo "Achtung: Qt $qt_version läuft erst ab macOS 11. Für macOS 10.15 bitte Qt 6.4 verwenden." >&2 ;;
    *) echo "Qt 6 wird benötigt, gefunden: $qt_version" >&2; exit 1 ;;
esac

version="$(sed -n 's/^VERSION *= *//p' mbAminetEditor.pro)"
name="mbAminetEditor-${version}-macOS"
build="$root/build-macos"
app="$build/mbAminetEditor.app"
rm -rf "$build"
mkdir -p "$build" Output

# Universal bauen, wenn auch das verwendete Qt für beide Prozessoren vorliegt.
archs="$(uname -m)"
core="$("$qmake" -query QT_INSTALL_LIBS)/QtCore.framework/QtCore"
if [ -f "$core" ] && lipo -archs "$core" | grep -q x86_64 && lipo -archs "$core" | grep -q arm64; then
    archs="x86_64 arm64"
fi

cd "$build"
"$qmake" "$root/mbAminetEditor.pro" CONFIG+=release "QMAKE_APPLE_DEVICE_ARCHS=$archs"
make -j"$(sysctl -n hw.ncpu)"

macdeployqt "$app"

# Deutsche Texte der Qt-Dialoge; macdeployqt kopiert sie nicht.
translations="$("$qmake" -query QT_INSTALL_TRANSLATIONS)"
mkdir -p "$app/Contents/Resources/translations"
for language in de en; do
    if [ -f "$translations/qtbase_$language.qm" ]; then
        cp "$translations/qtbase_$language.qm" "$app/Contents/Resources/translations/"
    fi
done

# Ohne Developer ID genügt eine Ad-hoc-Signatur ("-"). Sie ist auf Apple
# Silicon Pflicht, ersetzt aber keine Beglaubigung durch Apple.
if [ -n "${SIGN_APP:-}" ]; then
    codesign --force --deep --options runtime --timestamp --sign "$SIGN_APP" "$app"
else
    codesign --force --deep --sign - "$app"
fi
codesign --verify --deep --strict "$app"

# Installer-Paket nach /Applications. Ohne BundleIsRelocatable=NO würde macOS
# eine schon vorhandene Kopie (z. B. im Build-Ordner) aktualisieren.
mkdir "$build/pkgroot"
ditto "$app" "$build/pkgroot/mbAminetEditor.app"
pkgbuild --analyze --root "$build/pkgroot" "$build/component.plist"
plutil -replace 0.BundleIsRelocatable -bool NO "$build/component.plist"
pkgbuild --root "$build/pkgroot" --component-plist "$build/component.plist" \
    --install-location /Applications --identifier de.mb.mbAminetEditor \
    --version "$version" "$build/component.pkg"
rm -f "$root/Output/$name.pkg"
if [ -n "${SIGN_INSTALLER:-}" ]; then
    productbuild --package "$build/component.pkg" --sign "$SIGN_INSTALLER" "$root/Output/$name.pkg"
else
    productbuild --package "$build/component.pkg" "$root/Output/$name.pkg"
fi

# Disk-Image mit Verknüpfung auf den Programme-Ordner
mkdir "$build/dmg"
ditto "$app" "$build/dmg/mbAminetEditor.app"
ln -s /Applications "$build/dmg/Applications"
cp "$root/LICENSE" "$build/dmg/LICENSE.txt"
hdiutil create -volname "mbAminetEditor $version" -srcfolder "$build/dmg" \
    -ov -format UDZO "$root/Output/$name.dmg"

echo
echo "Fertig: Output/$name.pkg"
echo "        Output/$name.dmg"
