#!/usr/bin/env bash
# build-appimage.sh — build a self-contained IRCade AppImage from ./build.
# Run from the project root with Qt's qmake on PATH.
set -euo pipefail

VERSION=$(sed -n 's/^project(.* VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt | head -1)
APPDIR="$(pwd)/AppDir"
DIST="$(pwd)/dist"
TOOLS="$(mktemp -d)"
mkdir -p "$DIST"

# ── Tools ─────────────────────────────────────────────────────────────────────
curl -fsSL -o "$TOOLS/linuxdeploy" \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
curl -fsSL -o "$TOOLS/linuxdeploy-plugin-qt" \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
chmod +x "$TOOLS"/linuxdeploy*
export PATH="$TOOLS:$PATH"
# Run unpacked so CI containers without libfuse2 work cleanly.
export APPIMAGE_EXTRACT_AND_RUN=1

# ── Stage ─────────────────────────────────────────────────────────────────────
rm -rf "$APPDIR"
install -Dm755 build/app/ircade "$APPDIR/usr/bin/ircade"
install -Dm644 ircade.desktop "$APPDIR/usr/share/applications/ircade.desktop"
install -Dm644 assets/icons/ircade.svg "$APPDIR/usr/share/icons/hicolor/scalable/apps/ircade.svg"
install -Dm644 assets/icons/ircade-symbolic.svg "$APPDIR/usr/share/icons/hicolor/symbolic/apps/ircade-symbolic.svg"

# ── QML modules ───────────────────────────────────────────────────────────────
# Scan IRCade's and Mahina's QML trees so every imported Qt module is bundled.
QML_PATHS="$(pwd)/app"
for dir in "$(pwd)/mahina/qml" "$(pwd)/../mahina/qml" "$(pwd)/build/_deps/mahina-src/qml"; do
    if [ -d "$dir" ]; then QML_PATHS="$QML_PATHS:$dir"; fi
done
export QML_SOURCES_PATHS="$QML_PATHS"
# Offscreen plugin for the post-build smoke test below.
export EXTRA_PLATFORM_PLUGINS="libqoffscreen.so"
export EXTRA_QT_MODULES="svg"

export QMAKE="$(command -v qmake)"
export NO_STRIP=1
linuxdeploy --appdir "$APPDIR" --plugin qt

# Install translations after the Qt plugin step so linuxdeploy does not try to
# move them into usr/translations/.
if ls build/translations/*.qm >/dev/null 2>&1; then
    for qm in build/translations/*.qm; do
        install -Dm644 "$qm" "$APPDIR/usr/share/ircade/translations/$(basename "$qm")"
    done
fi

# Bundle offline help pages alongside the app.
if [ -d docs/help ]; then
    mkdir -p "$APPDIR/usr/share/freesbee/help"
    cp -R docs/help/. "$APPDIR/usr/share/freesbee/help/"
fi

export OUTPUT="$DIST/ircade-${VERSION}-x86_64.AppImage"
linuxdeploy --appdir "$APPDIR" --output appimage

# ── Smoke test the packaged AppImage offscreen ────────────────────────────────
SMOKE="$(mktemp -d)"
mkdir -p "$SMOKE"/{data,config,cache,run}
chmod 700 "$SMOKE/run"
if ! APPIMAGE_EXTRACT_AND_RUN=1 \
        XDG_DATA_HOME="$SMOKE/data" XDG_CONFIG_HOME="$SMOKE/config" \
        XDG_CACHE_HOME="$SMOKE/cache" XDG_RUNTIME_DIR="$SMOKE/run" \
        QT_QPA_PLATFORM=offscreen IRCADE_SMOKE_EXIT=1 \
        timeout 60 "$OUTPUT" > "$SMOKE/log" 2>&1; then
    echo "error: the AppImage did not start:" >&2
    cat "$SMOKE/log" >&2
    exit 1
fi
rm -rf "$SMOKE" "$TOOLS"
echo "AppImage created and verified: $OUTPUT"
