#!/usr/bin/env bash
# package.sh — bundle build/app/ircade.app with Qt and create a macOS DMG,
# signed and notarized when DEVELOPER_ID / NOTARY_* variables are set.
# Run from the project root after `cmake --build build`.
set -euo pipefail

VERSION=$(sed -n 's/^project(.* VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt | head -1)
APP="build/app/ircade.app"
DIST="$(pwd)/dist"
DMG_NAME="ircade-${VERSION}-macos.dmg"
STAGE_DIR="$(mktemp -d)/ircade-dmg"

if [ ! -f "$APP/Contents/MacOS/ircade" ]; then
    echo "error: $APP not found; build first (cmake --build build)" >&2
    exit 1
fi
mkdir -p "$DIST" "$STAGE_DIR"

# ── Icon & translations ───────────────────────────────────────────────────────
mkdir -p "$APP/Contents/Resources"
bash packaging/macos/make-icns.sh assets/icons/ircade-macos.png \
    "$APP/Contents/Resources/ircade.icns"
if ls build/translations/*.qm >/dev/null 2>&1; then
    mkdir -p "$APP/Contents/Resources/translations"
    cp build/translations/*.qm "$APP/Contents/Resources/translations/"
fi

# ── macdeployqt ───────────────────────────────────────────────────────────────
QMLDIRS=(-qmldir=app)
for dir in mahina/qml ../mahina/qml build/_deps/mahina-src/qml; do
    if [ -d "$dir" ]; then QMLDIRS+=("-qmldir=$dir"); fi
done
macdeployqt "$APP" "${QMLDIRS[@]}" -no-strip

# ── Smoke test the packaged bundle offscreen ──────────────────────────────────
SMOKE_LOG="$(mktemp)"
if ! QT_QPA_PLATFORM=offscreen IRCADE_SMOKE_EXIT=1 \
        "$APP/Contents/MacOS/ircade" > "$SMOKE_LOG" 2>&1; then
    echo "error: the bundle did not start:" >&2
    cat "$SMOKE_LOG" >&2
    rm -f "$SMOKE_LOG"
    exit 1
fi
rm -f "$SMOKE_LOG"
echo "  IRCade.app starts from the bundle"

# ── Code-sign ─────────────────────────────────────────────────────────────────
if [ -n "${DEVELOPER_ID:-}" ]; then
    sign() { codesign --force --timestamp --options runtime --sign "$DEVELOPER_ID" "$@"; }

    echo "Signing with: $DEVELOPER_ID"
    while IFS= read -r -d '' f; do sign "$f"; done < <(
        find "$APP/Contents" -type f \( -name '*.dylib' -o -name '*.so' \) -print0)
    while IFS= read -r -d '' f; do sign "$f"; done < <(
        find "$APP/Contents/Frameworks" -maxdepth 1 -name '*.framework' -print0)
    sign --entitlements packaging/macos/entitlements.plist "$APP"

    codesign --verify --deep --strict --verbose=2 "$APP"
else
    echo "No DEVELOPER_ID: signing ad-hoc."
    codesign --deep --force --sign - "$APP"
fi

# ── DMG ───────────────────────────────────────────────────────────────────────
cp -R "$APP" "$STAGE_DIR/IRCade.app"
ln -s /Applications "$STAGE_DIR/Applications"
hdiutil create -volname "IRCade $VERSION" -srcfolder "$STAGE_DIR" \
    -ov -format UDZO "$DIST/$DMG_NAME"
rm -rf "$STAGE_DIR"
echo "DMG created: $DIST/$DMG_NAME"

# ── Sign, notarize and staple the DMG ─────────────────────────────────────────
if [ -n "${DEVELOPER_ID:-}" ]; then
    codesign --force --timestamp --sign "$DEVELOPER_ID" "$DIST/$DMG_NAME"

    NOTARY_ARGS=()
    if [ -n "${NOTARY_PROFILE:-}" ]; then
        NOTARY_ARGS=(--keychain-profile "$NOTARY_PROFILE")
    elif [ -n "${NOTARY_KEY:-}" ]; then
        NOTARY_ARGS=(--key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER")
    fi

    if [ ${#NOTARY_ARGS[@]} -gt 0 ]; then
        SUBMISSION_ID="$(xcrun notarytool submit "$DIST/$DMG_NAME" \
                             "${NOTARY_ARGS[@]}" --no-wait \
                         | sed -n 's/^ *id: *//p' | head -1)"
        if [ -z "$SUBMISSION_ID" ]; then
            echo "error: notarytool accepted no submission." >&2
            exit 1
        fi
        echo "Notarization submission: $SUBMISSION_ID"

        NOTARY_STATUS=""
        for _ in $(seq 1 120); do
            sleep 30
            NOTARY_STATUS="$(xcrun notarytool info "$SUBMISSION_ID" \
                                 "${NOTARY_ARGS[@]}" 2>/dev/null \
                             | sed -n 's/^ *status: *//p' | head -1)"
            case "$NOTARY_STATUS" in
                Accepted)         echo "Notarization accepted."; break ;;
                Invalid|Rejected) break ;;
                "")               echo "  (status unreadable, asking again)" ;;
                *)                echo "  status: $NOTARY_STATUS" ;;
            esac
        done

        xcrun notarytool log "$SUBMISSION_ID" "${NOTARY_ARGS[@]}" || true

        if [ "$NOTARY_STATUS" != "Accepted" ]; then
            echo "error: notarization ended as '${NOTARY_STATUS:-unknown}'." >&2
            exit 1
        fi

        for attempt in 1 2 3; do
            if xcrun stapler staple "$DIST/$DMG_NAME"; then break; fi
            if [ "$attempt" = 3 ]; then
                echo "error: could not staple the ticket after three tries." >&2
                exit 1
            fi
            sleep 30
        done
        xcrun stapler validate "$DIST/$DMG_NAME"
        echo "DMG signed, notarized and stapled."
    else
        echo "warning: signed but NOT notarized (no NOTARY_PROFILE or NOTARY_KEY)." >&2
    fi
fi
