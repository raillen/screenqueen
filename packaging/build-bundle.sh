#!/usr/bin/env bash
# Monta .deb e AppDir a partir de um build Release do ScreenQueen.
# Uso: packaging/build-bundle.sh <build_dir> <out_dir> <version>
set -euo pipefail

BUILD_DIR=${1:-build}
OUT_DIR=${2:-dist}
VERSION=${3:-0.2.0-beta.1}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

mkdir -p "$OUT_DIR"
cmake --install "$ROOT/$BUILD_DIR" --prefix "$STAGE/usr"

# Bundle Qt plugins, shared libs and helper binaries for self-contained packages
bundle_appdir() {
    local APPDIR=$1
    mkdir -p "$APPDIR/usr/lib" "$APPDIR/usr/plugins/platforms" "$APPDIR/usr/plugins/imageformats" \
             "$APPDIR/usr/plugins/wayland-shell-integration" "$APPDIR/usr/plugins/iconengines" \
             "$APPDIR/usr/bin" "$APPDIR/usr/share/applications" "$APPDIR/usr/share/icons/hicolor/scalable/apps"

    local QT_PLUG=/usr/lib/x86_64-linux-gnu/qt6/plugins
    cp -f "$QT_PLUG/platforms/libqwayland-generic.so" "$QT_PLUG/platforms/libqwayland-egl.so" "$QT_PLUG/platforms/libqxcb.so" "$APPDIR/usr/plugins/platforms/"
    cp -f "$QT_PLUG/imageformats/"*.so "$APPDIR/usr/plugins/imageformats/"
    cp -f "$QT_PLUG/wayland-shell-integration/"*.so "$APPDIR/usr/plugins/wayland-shell-integration/"
    if [ -d "$QT_PLUG/iconengines" ]; then cp -f "$QT_PLUG/iconengines/"*.so "$APPDIR/usr/plugins/iconengines/"; fi

    # Helper binaries required at runtime (niri is provided by the host session, not bundled)
    for bin in grim slurp wl-copy wl-paste notify-send; do
        if command -v "$bin" >/dev/null 2>&1; then
            cp -L "$(command -v "$bin")" "$APPDIR/usr/bin/$bin"
        fi
    done

    # Collect non-glibc shared libraries for binary + plugins + helpers
    local libs
    libs=$(ldd "$APPDIR/usr/bin/screenqueen" "$APPDIR/usr/bin/"* "$APPDIR/usr/plugins/"*/*.so 2>/dev/null \
        | awk '/=> \// {print $3}' | sort -u || true)
    for lib in $libs; do
        local base
        base=$(basename "$lib")
        case "$base" in
            libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|librt.so.*|ld-linux-*.so.*|libresolv.so.*) continue ;;
        esac
        if [ ! -f "$APPDIR/usr/lib/$base" ]; then
            cp -L "$lib" "$APPDIR/usr/lib/$base"
        fi
    done

    # Qt wayland client library (loaded via plugin dependency)
    local qt_wl=/usr/lib/x86_64-linux-gnu/libQt6WaylandClient.so.6
    if [ -f "$qt_wl" ] && [ ! -f "$APPDIR/usr/lib/libQt6WaylandClient.so.6" ]; then
        cp -L "$qt_wl" "$APPDIR/usr/lib/libQt6WaylandClient.so.6"
    fi
    cp -f "$ROOT/resources/screenqueen.svg" "$APPDIR/usr/share/icons/hicolor/scalable/apps/screenqueen.svg"
}

APPDIR="$STAGE/AppDir"
mkdir -p "$APPDIR"
cp -a "$STAGE/usr" "$APPDIR/usr"
bundle_appdir "$APPDIR"
cp -f "$ROOT/resources/screenqueen.svg" "$APPDIR/screenqueen.svg"
cat > "$APPDIR/AppRun" <<'APPRUN'
#!/usr/bin/env bash
HERE=$(cd "$(dirname "$0")" && pwd)
export LD_LIBRARY_PATH="$HERE/usr/lib:${LD_LIBRARY_PATH:-}"
export QT_PLUGIN_PATH="$HERE/usr/plugins"
export QML2_IMPORT_PATH="$HERE/usr/qml"
exec "$HERE/usr/bin/screenqueen" "$@"
APPRUN
chmod +x "$APPDIR/AppRun"
cat > "$APPDIR/screenqueen.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=ScreenQueen
Comment=Screenshot & annotation tool
Exec=screenqueen window
Icon=screenqueen
Terminal=false
Categories=Graphics;Utility;
DESKTOP

echo "$APPDIR"
