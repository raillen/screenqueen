#!/usr/bin/env bash
# Instalador de link único do ScreenQueen (beta).
# Uso:
#   curl -fsSL https://github.com/raillen/screenqueen/releases/latest/download/install.sh | bash
# Variáveis opcionais:
#   SCREENQUEEN_VERSION=v0.2.0-beta.1   (fixa versão; padrão: latest)
#   SCREENQUEEN_METHOD=appimage|flatpak|deb|pacman   (força método)
set -euo pipefail

REPO="raillen/screenqueen"
VERSION="${SCREENQUEEN_VERSION:-v0.2.0-beta.1}"
if [ "$VERSION" = "latest" ]; then
    BASE_URL="https://github.com/${REPO}/releases/latest/download"
else
    BASE_URL="https://github.com/${REPO}/releases/download/${VERSION}"
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

fetch() {
    curl -fL --retry 3 -o "$2" "$1"
}

detect_method() {
    if [ -n "${SCREENQUEEN_METHOD:-}" ]; then
        echo "$SCREENQUEEN_METHOD"
        return
    fi
    if [ -f /etc/arch-release ] && command -v pacman >/dev/null 2>&1; then
        echo pacman; return
    fi
    if command -v apt-get >/dev/null 2>&1 && command -v dpkg-deb >/dev/null 2>&1; then
        echo deb; return
    fi
    if command -v flatpak >/dev/null 2>&1; then
        echo flatpak; return
    fi
    echo appimage
}

install_desktop_files_for_root() {
    mkdir -p "$HOME/.local/share/applications" "$HOME/.local/share/icons/hicolor/scalable/apps"
    cp -f "$1/usr/share/icons/hicolor/scalable/apps/screenqueen.svg" "$HOME/.local/share/icons/hicolor/scalable/apps/screenqueen.svg" || true
    cat > "$HOME/.local/share/applications/screenqueen.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=ScreenQueen
Comment=Screenshot and annotation tool
Exec=$HOME/.local/bin/screenqueen window
Icon=screenqueen
Terminal=false
Categories=Graphics;Utility;
EOF
}

METHOD=$(detect_method)
echo "ScreenQueen: método escolhido -> $METHOD"
uname -m | grep -qE 'x86_64|amd64' || { echo "Aviso: este pacote beta é x86_64."; }

case "$METHOD" in
    pacman)
        PKG="$TMP/screenqueen.pkg.tar.zst"
        fetch "$BASE_URL/screenqueen-0.2.0_beta.1-1-x86_64.pkg.tar.zst" "$PKG"
        sudo pacman -U --noconfirm "$PKG"
        ;;
    deb)
        PKG="$TMP/screenqueen.deb"
        fetch "$BASE_URL/screenqueen_0.2.0-beta.1_amd64.deb" "$PKG"
        sudo apt-get install -y "$PKG"
        ;;
    flatpak)
        PKG="$TMP/screenqueen.flatpak"
        fetch "$BASE_URL/io.github.raillen.screenqueen.flatpak" "$PKG"
        flatpak install --user --noninteractive -y --or-update "$PKG"
        mkdir -p "$HOME/.local/bin"
        cat > "$HOME/.local/bin/screenqueen" <<'EOF'
#!/usr/bin/env sh
exec flatpak run io.github.raillen.screenqueen "$@"
EOF
        chmod +x "$HOME/.local/bin/screenqueen"
        ;;
    appimage|*)
        APPIMAGE="$TMP/ScreenQueen.AppImage"
        fetch "$BASE_URL/ScreenQueen-0.2.0-beta.1-x86_64.AppImage" "$APPIMAGE"
        chmod +x "$APPIMAGE"
        # Extract so it works even on machines running AppImageLauncher
        APP_ROOT="$HOME/.local/opt/screenqueen"
        rm -rf "$APP_ROOT.tmp"
        mkdir -p "$APP_ROOT.tmp"
        (
            cd "$APP_ROOT.tmp"
            "$APPIMAGE" --appimage-extract >/dev/null 2>&1
        )
        rm -rf "$APP_ROOT"
        mv "$APP_ROOT.tmp/squashfs-root" "$APP_ROOT"
        rm -rf "$APP_ROOT.tmp"
        mkdir -p "$HOME/.local/bin"
        cat > "$HOME/.local/bin/screenqueen" <<EOF
#!/usr/bin/env bash
HERE="$APP_ROOT"
export LD_LIBRARY_PATH="\$HERE/usr/lib"
export QT_PLUGIN_PATH="\$HERE/usr/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="\$HERE/usr/plugins/platforms"
export PATH="\$HERE/usr/bin:\${PATH}"
exec "\$HERE/usr/bin/screenqueen" "\$@"
EOF
        chmod +x "$HOME/.local/bin/screenqueen"
        install_desktop_files_for_root "$APP_ROOT"
        ;;
esac

echo ""
echo "ScreenQueen instalado!"
echo "Abra pelo menu de aplicativos ou pelo terminal: screenqueen window"
case ":$PATH:" in
    *":$HOME/.local/bin:"*) ;;
    *) echo "Dica: adicione ~/.local/bin ao seu PATH: export PATH=\$HOME/.local/bin:\$PATH" ;;
esac
