#!/usr/bin/env bash
# Gera os pacotes do ScreenQueen a partir de um build CMake Release.
# Uso: packaging/build-packages.sh <build_dir> <dist_dir> <version>
# Requer: cmake, dpkg-deb, zstd, appimagetool (ou APP_IMAGE_TOOL), flatpak (para .flatpak).
set -euo pipefail

BUILD_DIR=${1:-build}
DIST_DIR=${2:-dist}
VERSION=${3:-0.2.0-beta.1}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD_ABS=$(cd "$BUILD_DIR" && pwd)
mkdir -p "$DIST_DIR"
DIST_ABS=$(cd "$DIST_DIR" && pwd)

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

cmake --install "$BUILD_ABS" --prefix "$STAGE/install/usr"

make_desktop() {
    local dest=$1 exec_cmd=$2
    cat > "$dest" <<EOF
[Desktop Entry]
Type=Application
Name=ScreenQueen
Comment=Screenshot and annotation tool
Exec=$exec_cmd
Icon=screenqueen
Terminal=false
Categories=Graphics;Utility;
Keywords=screenshot;capture;niri;annotation;
EOF
}

# ---------------------------------------------------------------- .deb ------
echo ">> Empacotando .deb"
DEB_ROOT="$STAGE/deb"
mkdir -p "$DEB_ROOT/DEBIAN"
cp -a "$STAGE/install/usr" "$DEB_ROOT/usr"
cat > "$DEB_ROOT/DEBIAN/control" <<EOF
Package: screenqueen
Version: $VERSION
Section: graphics
Priority: optional
Architecture: amd64
Depends: libqt6widgets6 (>= 6.4) | libqt6widgets6t64 (>= 6.4), libqt6gui6 (>= 6.4) | libqt6gui6t64 (>= 6.4), libqt6core6 (>= 6.4) | libqt6core6t64 (>= 6.4), libqt6dbus6 (>= 6.4) | libqt6dbus6t64 (>= 6.4), libqt6svg6 (>= 6.4), qt6-wayland | qt6-wayland-plugins, grim, slurp, wl-clipboard
Recommends: niri, libnotify-bin
Maintainer: Raillen <raillen@users.noreply.github.com>
Description: Screenshot and annotation tool for niri and Wayland
 ScreenQueen captures screen regions, windows and full desktops with live
 annotation, color adjustment, aesthetic presets, scrolling capture and menu freeze.
EOF
cat > "$DEB_ROOT/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -q /usr/share/icons/hicolor || true
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database -q /usr/share/applications || true
exit 0
EOF
chmod 0755 "$DEB_ROOT/DEBIAN/postinst"
# Sanitize dependency alternatives: keep explicit t64 names for Ubuntu 24.04+ but also unversioned fallback
python3 - "$DEB_ROOT/DEBIAN/control" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
s = s.replace("libqt6widgets6 (>= 6.4) | libqt6widgets6t64 (>= 6.4)", "libqt6widgets6t64 (>= 6.4) | libqt6widgets6 (>= 6.4)")
s = s.replace("libqt6gui6 (>= 6.4) | libqt6gui6t64 (>= 6.4)", "libqt6gui6t64 (>= 6.4) | libqt6gui6 (>= 6.4)")
s = s.replace("libqt6core6 (>= 6.4) | libqt6core6t64 (>= 6.4)", "libqt6core6t64 (>= 6.4) | libqt6core6 (>= 6.4)")
s = s.replace("libqt6dbus6 (>= 6.4) | libqt6dbus6t64 (>= 6.4)", "libqt6dbus6t64 (>= 6.4) | libqt6dbus6 (>= 6.4)")
s = s.replace("qt6-wayland-plugins", "qt6-wayland-client-plugins")
open(p, "w").write(s)
PY
dpkg-deb --build --root-owner-group "$DEB_ROOT" "$DIST_ABS/screenqueen_${VERSION}_amd64.deb"

# ------------------------------------------------------------ AppDir --------
echo ">> Montando AppDir (para AppImage e flatpak)"
APPDIR="$STAGE/AppDir"
mkdir -p "$APPDIR"
cp -a "$STAGE/install/usr" "$APPDIR/usr"
mkdir -p "$APPDIR/usr/lib" "$APPDIR/usr/plugins/platforms" "$APPDIR/usr/plugins/imageformats" \
         "$APPDIR/usr/plugins/wayland-shell-integration" "$APPDIR/usr/plugins/iconengines"

QT_PLUG=/usr/lib/x86_64-linux-gnu/qt6/plugins
cp -f "$QT_PLUG/platforms/libqwayland-generic.so" "$QT_PLUG/platforms/libqwayland-egl.so" "$QT_PLUG/platforms/libqoffscreen.so" "$QT_PLUG/platforms/libqminimal.so" "$APPDIR/usr/plugins/platforms/"
[ -f "$QT_PLUG/platforms/libqxcb.so" ] && cp -f "$QT_PLUG/platforms/libqxcb.so" "$APPDIR/usr/plugins/platforms/"
cp -f "$QT_PLUG/imageformats/"*.so "$APPDIR/usr/plugins/imageformats/"
[ -d "$QT_PLUG/wayland-shell-integration" ] && cp -f "$QT_PLUG/wayland-shell-integration/"*.so "$APPDIR/usr/plugins/wayland-shell-integration/"
[ -d "$QT_PLUG/iconengines" ] && cp -f "$QT_PLUG/iconengines/"*.so "$APPDIR/usr/plugins/iconengines/" || true

for bin in grim slurp wl-copy wl-paste notify-send; do
    if command -v "$bin" >/dev/null 2>&1; then
        cp -L "$(command -v "$bin")" "$APPDIR/usr/bin/$bin"
    fi
done

libs=$(ldd "$APPDIR/usr/bin/screenqueen" "$APPDIR/usr/bin/"* "$APPDIR/usr/plugins/"*/*.so 2>/dev/null \
    | awk '/=> \// {print $3}' | sort -u || true)
for lib in $libs; do
    base=$(basename "$lib")
    case "$base" in
        libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|librt.so.*|ld-linux-*.so.*|libresolv.so.*) continue ;;
    esac
    [ -f "$APPDIR/usr/lib/$base" ] || cp -L "$lib" "$APPDIR/usr/lib/$base"
done
for wl_lib in /usr/lib/x86_64-linux-gnu/libQt6WaylandClient.so.6 /usr/lib/x86_64-linux-gnu/libwayland-client.so.0 /usr/lib/x86_64-linux-gnu/libwayland-cursor.so.0 /usr/lib/x86_64-linux-gnu/libwayland-egl.so.1; do
    if [ -f "$wl_lib" ] && [ ! -f "$APPDIR/usr/lib/$(basename "$wl_lib")" ]; then
        cp -L "$wl_lib" "$APPDIR/usr/lib/"
    fi
done

# Use square PNG icon for .DirIcon (appimagetool expects a valid icon file next to .desktop)
convert -background none "$ROOT/resources/screenqueen-mark.svg" -gravity center -extent 340x340 -resize 256x256 "$APPDIR/screenqueen.png" 2>/dev/null || cp -f "$ROOT/resources/screenqueen.svg" "$APPDIR/screenqueen.svg"
make_desktop "$APPDIR/screenqueen.desktop" "screenqueen window"

cat > "$APPDIR/AppRun" <<'EOF'
#!/usr/bin/env bash
HERE="${APPDIR:-$(cd "$(dirname "$0")" && pwd)}"
if [ ! -x "$HERE/usr/bin/screenqueen" ]; then
    HERE=$(cd "$(dirname "$0")" && pwd)
fi
export LD_LIBRARY_PATH="$HERE/usr/lib"
export QT_PLUGIN_PATH="$HERE/usr/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/usr/plugins/platforms"
export PATH="$HERE/usr/bin:${PATH}"
exec "$HERE/usr/bin/screenqueen" "$@"
EOF
chmod +x "$APPDIR/AppRun"

# ------------------------------------------------------------ AppImage ------
echo ">> Empacotando AppImage"
APPIMAGETOOL=${APPIMAGETOOL:-appimagetool}
if ! command -v "$APPIMAGETOOL" >/dev/null 2>&1 && [ ! -x "$APPIMAGETOOL" ]; then
    echo "AVISO: appimagetool não encontrado; pulando .AppImage local."
else
    ARCH=x86_64 "$APPIMAGETOOL" "$APPDIR" "$DIST_ABS/ScreenQueen-${VERSION}-x86_64.AppImage" || {
        # Try extract-and-run if FUSE is unavailable
        mkdir -p "$STAGE/aitool"
        "$APPIMAGETOOL" --appimage-extract >/dev/null 2>&1 || true
    }
    if [ ! -f "$DIST_ABS/ScreenQueen-${VERSION}-x86_64.AppImage" ]; then
        # Fallback: extract appimagetool via its AppImage runtime with --appimage-extract in a temp dir
        pushd "$STAGE" >/dev/null
        "$APPIMAGETOOL" --appimage-extract >/dev/null 2>&1
        ARCH=x86_64 ./squashfs-root/AppRun "$APPDIR" "$DIST_ABS/ScreenQueen-${VERSION}-x86_64.AppImage"
        popd >/dev/null
    fi
fi

# ------------------------------------------------------------- Arch ---------
echo ">> Empacotando pacote Arch (.pkg.tar.zst)"
ARCH_ROOT="$STAGE/arch"
mkdir -p "$ARCH_ROOT"
cp -a "$STAGE/install/usr" "$ARCH_ROOT/usr"
ARCH_VER=$(echo "$VERSION" | tr '-' '_')
cat > "$ARCH_ROOT/.PKGINFO" <<EOF
pkgname = screenqueen
pkgbase = screenqueen
pkgver = $ARCH_VER-1
pkgdesc = Screenshot and annotation tool for niri and Wayland
url = https://github.com/raillen/screenqueen
builddate = $(date -u +%s)
packager = ScreenQueen Beta Release <https://github.com/raillen/screenqueen>
size = $(du -sb "$ARCH_ROOT" | awk '{print $1}')
arch = x86_64
license = MIT
depend = qt6-base
depend = qt6-svg
depend = qt6-wayland
depend = grim
depend = slurp
depend = wl-clipboard
optdepend = niri: Wayland compositor backend
optdepend = libnotify: desktop notifications
EOF
python3 - "$ARCH_ROOT" <<'PYMTREE'
import gzip, hashlib, os, sys
root = sys.argv[1]
lines = [b"#mtree", b"version 2"]
entries = [".PKGINFO"]
for base, dirs, files in os.walk(os.path.join(root, "usr")):
    dirs.sort()
    rel_dir = os.path.relpath(base, root)
    entries.append("./" + rel_dir + "/")
    for f in sorted(files):
        entries.append("./" + os.path.relpath(os.path.join(base, f), root))
for rel in sorted(set(entries)):
    full = os.path.join(root, rel.lstrip("./")) if rel != ".PKGINFO" else os.path.join(root, ".PKGINFO")
    st = os.lstat(full)
    if os.path.isdir(full):
        lines.append(f"{rel} time={int(st.st_mtime)}".encode())
    else:
        h = hashlib.sha256(open(full, "rb").read()).hexdigest()
        lines.append(f"{rel} size={st.st_size} time={int(st.st_mtime)} sha256digest={h}".encode())
with open(os.path.join(root, ".MTREE"), "wb") as raw:
    with gzip.GzipFile(filename="mtree", mode="wb", fileobj=raw, mtime=0) as gz:
        gz.write(b"\n".join(lines) + b"\n")
PYMTREE
tar -C "$ARCH_ROOT" --format=gnu -cf - .PKGINFO .MTREE usr | zstd -T0 -q -f -o "$DIST_ABS/screenqueen-${ARCH_VER}-1-x86_64.pkg.tar.zst"

# ------------------------------------------------------------ Flatpak -------
if command -v flatpak >/dev/null 2>&1; then
    echo ">> Empacotando Flatpak (.flatpak bundle)"
    FB_DIR="$STAGE/flatpak"
    mkdir -p "$FB_DIR/files"
    cp -a "$APPDIR/usr/"* "$FB_DIR/files/"
    # Flatpak layout uses /app/bin directly; lib lives in /app/lib
    mkdir -p "$FB_DIR/files/lib" "$FB_DIR/files/share/applications" "$FB_DIR/files/share/icons/hicolor/scalable/apps"
    # Move lib into /app/lib already done by cp; copy AppRun as launcher wrapper
    cat > "$FB_DIR/files/bin/screenqueen-launch" <<'EOF'
#!/usr/bin/env bash
export PATH="/app/bin:${PATH}"
export LD_LIBRARY_PATH="/app/lib:${LD_LIBRARY_PATH:-}"
export QT_PLUGIN_PATH="/app/plugins"
exec /app/bin/screenqueen "$@"
EOF
    chmod +x "$FB_DIR/files/bin/screenqueen-launch"
    # Square SVG icon generated directly with clean bounds and width/height 512x512 (no external renderer needed)
    python3 - "$ROOT/resources/screenqueen-mark.svg" "$FB_DIR/files/share/icons/hicolor/scalable/apps/io.github.raillen.screenqueen.svg" <<'PYICON'
import re, sys
from pathlib import Path
t = Path(sys.argv[1]).read_text()
m = re.search(r'viewBox="0 0 ([0-9.]+) ([0-9.]+)"', t)
w, h = float(m.group(1)), float(m.group(2))
size = max(w, h) * 1.12
dx, dy = (size - w) / 2.0, (size - h) / 2.0
d = t.split('d="')[1].split('"')[0]
svg = ('<svg xmlns="http://www.w3.org/2000/svg" version="1.1" viewBox="0 0 ' + f'{size:.2f} {size:.2f}' + '" width="512" height="512">'
       '<g transform="matrix(1 0 0 1 ' + f'{dx:.2f} {dy:.2f}' + ')">'
       '<path fill="#14161b" fill-rule="evenodd" d="' + d + '"/></g></svg>\n')
Path(sys.argv[2]).write_text(svg)
PYICON
    if command -v rsvg-convert >/dev/null 2>&1; then
        mkdir -p "$FB_DIR/files/share/icons/hicolor/512x512/apps"
        rsvg-convert -w 512 -h 512 "$FB_DIR/files/share/icons/hicolor/scalable/apps/io.github.raillen.screenqueen.svg" -o "$FB_DIR/files/share/icons/hicolor/512x512/apps/io.github.raillen.screenqueen.png"
        rm -f "$FB_DIR/files/share/icons/hicolor/scalable/apps/io.github.raillen.screenqueen.svg"
    elif command -v convert >/dev/null 2>&1; then
        mkdir -p "$FB_DIR/files/share/icons/hicolor/512x512/apps"
        convert -background none "$FB_DIR/files/share/icons/hicolor/scalable/apps/io.github.raillen.screenqueen.svg" -resize 512x512 "$FB_DIR/files/share/icons/hicolor/512x512/apps/io.github.raillen.screenqueen.png" || true
        [ -f "$FB_DIR/files/share/icons/hicolor/512x512/apps/io.github.raillen.screenqueen.png" ] && rm -f "$FB_DIR/files/share/icons/hicolor/scalable/apps/io.github.raillen.screenqueen.svg"
    fi
    make_desktop "$FB_DIR/files/share/applications/io.github.raillen.screenqueen.desktop" "screenqueen-launch window"
    sed -i 's/^Icon=screenqueen$/Icon=io.github.raillen.screenqueen/' "$FB_DIR/files/share/applications/io.github.raillen.screenqueen.desktop"

    RUNTIME_REF=$(flatpak info --ref org.freedesktop.Platform 2>/dev/null | head -1 || echo "runtime/org.freedesktop.Platform/x86_64/25.08")
    RUNTIME_REF=${RUNTIME_REF#runtime/}
    RUNTIME_NAME=${RUNTIME_REF%%/*}
    RUNTIME_BRANCH=${RUNTIME_REF##*/}
    mkdir -p "$FB_DIR/files/manifest.json.dir"
    cat > "$FB_DIR/metadata" <<EOF
[Application]
name=io.github.raillen.screenqueen
runtime=$RUNTIME_REF
sdk=org.freedesktop.Sdk/$RUNTIME_BRANCH
command=screenqueen-launch

[Context]
shared=ipc;network;
sockets=wayland;pulseaudio;
allow=wayland;
filesystems=xdg-pictures;xdg-pictures/create;

[Session Bus Policy]
org.freedesktop.Notifications=talk
org.freedesktop.portal.Desktop=talk
EOF

    flatpak build-finish "$FB_DIR" \
        --command=screenqueen-launch \
        --share=ipc \
        --socket=wayland \
        --socket=pulseaudio \
        --share=network \
        --talk-name=org.freedesktop.Notifications \
        --talk-name=org.freedesktop.portal.Desktop \
        --filesystem=xdg-pictures \
        --env=QT_QPA_PLATFORM=wayland \
        >/dev/null

    FP_REPO="$STAGE/fp-repo"
    flatpak build-export "$FP_REPO" "$FB_DIR" stable >/dev/null
    flatpak build-bundle "$FP_REPO" "$DIST_ABS/io.github.raillen.screenqueen.flatpak" io.github.raillen.screenqueen stable >/dev/null
fi

echo ">> Pacotes gerados em $DIST_ABS"
ls -lh "$DIST_ABS"
