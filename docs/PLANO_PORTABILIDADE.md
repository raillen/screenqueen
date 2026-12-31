# Plano de portabilidade: outras Desktop Environments e plataformas

> **Status (implementado em v0.2.0-beta.2):**
> - **Implementado e testado localmente:** detecção automática de DE e backend (`DesktopEnvironment`), clientes de sessão Sway/Hyprland (`CompositorClient`), backends de captura (`grim`/`slurp` em wlroots, **XDG Portal D-Bus** em GNOME/KDE/COSMIC, **QScreen::grabWindow** em X11, **`screencapture`** no macOS e **PowerShell/System.Drawing** no Windows), atalhos automáticos para **niri (KDL)**, **Sway (`bindsym`)**, **Hyprland (`bind =`)** e **GNOME (`gsettings custom-keybindings`)**, autostart nativo (`.desktop` no Linux, `LaunchAgents` no macOS, Registry `Run` no Windows), clipboard (só usa `wl-copy` em Wayland), notificações (`notify-send`/`osascript`).
> - **O caminho do niri não mudou:** todos os testes originais passaram sem alteração de código de teste do niri; o niri continua tendo prioridade máxima na detecção e usa o mesmo `ShortcutInstaller`, `NiriClient` e `CaptureService` via `grim`/`slurp`.
> - **Em validação via CI multiplataforma:** compilação, testes e pacotes nativos no macOS (`.dmg` via `macdeployqt`) e Windows (`.zip` portátil via `windeployqt`) em runners reais do GitHub Actions.

**Objetivo:** permitir rodar o ScreenQueen em GNOME, KDE Plasma, Hyprland, Sway, COSMIC, X11, macOS e Windows **sem alterar nem degradar o caminho atual no niri**.

**Regra de ouro:** o caminho `niri` continua sendo o comportamento padrão quando o niri está presente. Toda generalização entra por **adaptadores escolhidos em tempo de execução**, com testes garantindo que, no niri, nada muda.

## 1. Diagnóstico do que hoje é específico do niri (ou do wlroots)

| Área | Onde está no código | Dependência atual | O que precisa ser abstraído |
| --- | --- | --- | --- |
| Captura de pixels / região / monitor | `src/core/CaptureService.cpp` | `grim` + `slurp` (exigem protocolo Wayland `wlr-screencopy`, presente no niri/sway/Hyprland, **não** em GNOME/KDE por padrão) | `ICaptureBackend` com estratégias: niri/grim, XDG Portal (`org.freedesktop.portal.Screenshot` + PipeWire), Hyprland (`hyprctl`), X11 (`QScreen::grabWindow` / XCB) |
| Janela ativa / escolher janela / monitor focado | `src/core/NiriClient.cpp`, `CaptureService::captureWindow`, `captureFocusedOrFullScreen` | `niri msg` (IPC do niri) | `ISessionBackend`: `focusedOutputName()`, `pickWindow()`, `screenshotWindow(id)` |
| Atalhos globais e "Padrão do sistema" | `src/core/ShortcutInstaller.cpp`, `src/core/NiriConfiguration.cpp` | edita `~/.config/niri/config.kdl` e roda `niri msg action load-config-file` | `IShortcutBackend`: niri KDL (atual), KDE (`kwriteconfig`/`kglobalshortcutd` ou `kglobalaccel` via D-Bus), GNOME (`gsettings` `custom-keybindings`), XDG Portal `GlobalShortcuts` (Futuro/Wayland), fallback manual (instrui o usuário sem escrever em arquivos) |
| Área de transferência | `src/core/DesktopIntegration.cpp` | `wl-copy` + fallback `QGuiApplication::clipboard()` | Já tem fallback Qt! Para isolamento Flatpak/Snap, priorizar `QGuiApplication::clipboard()` (o Qt usa o clipboard nativo do compositor) e manter `wl-copy` opcional |
| Janela de seleção em tela cheia (`SelectionOverlay`) | `src/gui/SelectionOverlay.cpp` | janela Qt sem moldura `FramelessWindowHint` posicionada por coordenadas | No GNOME Wayland e KDE Wayland (sem `wlr-layer-shell` genérico garantido), usar XDG Desktop Portal para seleção de região ou posicionamento via `QScreen` + protocolo `wlr-layer-shell` quando disponível (niri/sway/Hyprland já têm) |
| Congelamento de menus (`--mode freeze`) | `CaptureService::captureFrozenScreen` | `grim` imediato sem levantar overlay antes | Em GNOME/KDE via Portal, o Portal congela a tela nativamente (Bouncer do GNOME congela ao invocar Screenshot) — comportamento equivalente, com permissão do Portal |
| Bandeja do sistema | `src/gui/TrayApplication.cpp` | `QSystemTrayIcon` (StatusNotifierItem/AppIndicator) | Já tem fallback para abrir a `ControlWindow` quando bandeja não existe (niri puro e COSMIC) |
| Arquivos `.desktop` e autostart | `DesktopIntegration.cpp`, `resources/screenqueen.desktop` | Padrão freedesktop (`XDG_CONFIG_HOME/autostart`) | Já é padrão freedesktop: funciona em GNOME, KDE, XFCE, Hyprland e COSMIC |

## 2. Arquitetura proposta (mínima e reversível)

Não é preciso reescrever o app. Basta extrair três interfaces pequenas e injetá-las onde hoje `NiriClient`/`grim` são chamados:

```
core/
  backends/
    ISessionBackend.h        # nome do compositor, tela focada, janela ativa/escolhida
    NiriSessionBackend.cpp   # usa NiriClient (código atual, intocado)
    HyprlandSessionBackend.cpp
    PortalSessionBackend.cpp # D-Bus org.freedesktop.portal.Desktop

    ICaptureBackend.h        # captura região, tela, monitor, janela, freeze, frames p/ scroll
    WlrGrimCaptureBackend.cpp# grim + slurp (caminho atual do niri)
    XdgPortalCaptureBackend.cpp # org.freedesktop.portal.Screenshot (GNOME/KDE/COSMIC)
    X11CaptureBackend.cpp    # QScreen::grabWindow / xcb (XFCE, i3, Cinnamon X11)

    IShortcutBackend.h       # instalar/restaurar atalhos e padrão do sistema
    NiriShortcutBackend.cpp  # ShortcutInstaller atual (intocado)
    GnomeShortcutsBackend.cpp# gsettings custom-keybindings
    KdeShortcutsBackend.cpp  # kglobalaccel via D-Bus
```

### Como escolher o backend sem atrapalhar o niri

`BackendFactory::detect()` usa evidências na seguinte ordem:

1. `XDG_CURRENT_DESKTOP` contém `niri` **ou** `NIRI_SOCKET` existe **ou** `niri msg version` responde com sucesso → **Backend Niri atual** (100% inalterado).
2. `XDG_SESSION_TYPE == "wayland"` e (`XDG_CURRENT_DESKTOP` contém `GNOME` ou `KDE` ou `COSMIC`) → **XDG Portal + `ISessionBackend` do ambiente** (D-Bus para monitor focado via `org.gnome.Mutter.DisplayConfig` no GNOME, KWin no KDE).
3. `XDG_CURRENT_DESKTOP` contém `Hyprland` (`HYPRLAND_INSTANCE_SIGNATURE`) → `hyprctl` para monitores/janelas + `grim`/`slurp` (wlroots).
4. `XDG_SESSION_TYPE == "x11"` → `X11CaptureBackend` (usando `QScreen::grabWindow`, que já é Qt puro) + instrução de atalhos para o WM.
5. Sem suporte detectado → modo **Editor/CLI seguro** (`screenqueen edit <arquivo>` continua funcionando em qualquer SO).

Essa ordem garante que **qualquer usuário no niri cai exatamente na regra 1**, que é o caminho testado hoje. Pode ser exposto também em Configurações como seletor "Backend: Automático (recomendado) / Niri / XDG Portal" para diagnóstico.

## 3. Matriz por Desktop Environment

| Ambiente | Protocolo / Sessão | Captura recomendada | Atalhos globais | Dificuldade | Notas |
| --- | --- | --- | --- | --- | --- |
| **niri** | Wayland (wlroots/smithay) | `grim` + `slurp` (atual) | `config.kdl` (atual) | Pronta | Manter intocado |
| **Sway / wlroots** | Wayland | `grim` + `slurp` (reuso direto!) | `~/.config/sway/config` (`bindsym`) | Baixa | Reusa `grim`/`slurp` e o `SelectionOverlay` atual |
| **Hyprland** | Wayland (wlroots fork) | `grim` + `slurp` (`wlr-screencopy` suportado) | `hyprctl keyword bind` ou `hyprland.conf` | Baixa-Média | `hyprctl monitors -j` e `activewindow -j` dão monitor/janela focada |
| **KDE Plasma 6** | Wayland / X11 | Wayland: **XDG Portal** (`org.freedesktop.portal.Screenshot`, modo `interactive=false` evita diálogo ou modo `window`) ou KWin `screenshot` D-Bus. X11: `QScreen::grabWindow` | `kglobalaccel` D-Bus ou `kglobalshortcutsrc` | Média | Portal pede consentimento na 1ª vez (o diálogo nativo do Plasma pode ser suprimido conforme config do usuário) |
| **GNOME 46+** | Wayland / X11 | **XDG Portal Screenshot** (janela/modal do GNOME em modos interativos) ou `org.gnome.Shell.Screenshot` (restrito a apps confiáveis no Shell) | `gsettings` (`org.gnome.settings-daemon.plugins.media-keys custom-keybindings`) | Média-Alta | GNOME bloqueia `wlr-screencopy` (grim não funciona no GNOME). Overlay full-screen livre tem limitações de posicionamento em Wayland → usar Portal para seleção |
| **COSMIC (Pop!_OS)** | Wayland (cosmic-comp) | `grim` funciona se `cosmic-comp` expuser `wlr-screencopy` (verificar versão), senão XDG Portal | Arquivo de atalhos do COSMIC ou manual | Média | Sem bandeja nativa padrão → já temos fallback para `ControlWindow` |
| **XFCE / i3 / Cinnamon (X11)** | X11 | `QScreen::grabWindow(0)` ou `xcb` — **não precisa de grim/slurp** | `xfce4-keyboard-shortcuts` XML ou config do WM | Baixa | Mais simples de todos depois do niri; captura X11 é API síncrona direta |
| **Flatpak / sandbox** | Wayland | XDG Portal sempre que não houver `grim` acessível; em niri dentro do Flatpak é preciso `--filesystem=xdg-run` + IPC socket do niri para chamar `niri` do host via `flatpak-spawn --host` | Requer host | Média | Detalhe importante do pacote Flatpak desta release |

### Limitação honesta do pacote Flatpak beta desta release
No Flatpak, binários fora do sandbox não podem ser executados diretamente (só via `flatpak-spawn --host`, que exige permissão `--talk-name=org.freedesktop.Flatpak` e está restrito por padrão). Por isso, para capturar no niri de forma integrada, **recomenda-se `.deb`, `.pkg.tar.zst` ou `.AppImage`**. O `.flatpak` funciona bem para abrir/editar imagens existentes e usar atalhos onde o Portal estiver ativo.

## 4. Plataformas (macOS e Windows)

A UI (`ControlWindow`, `EditorWindow`, `AnnotationCanvas`, `SelectionOverlay`, temas, i18n YAML, presets) é **Qt 6 puro (Widgets + Gui + DBus)** — mais de 85% do código já compila em macOS e Windows sem mudança.

- **macOS:**
  - Compilação: Qt 6 via Homebrew, CMake com `MACOSX_BUNDLE`.
  - Captura: `CGWindowListCreateImage` / `ScreenCaptureKit` (macOS 12.3+) ou utilitário nativo `screencapture -i` (já abre seleção nativa e grava PNG sem permissões complexas para testes iniciais).
  - Clipboard/notificação: `QGuiApplication::clipboard()` funciona nativamente; notificações via Qt (`QSystemTrayIcon::showMessage`).
  - Permissões: macOS exige consentimento de *Screen Recording* nas Preferências do Sistema.
- **Windows:**
  - Captura: `Graphics Capture API` (Windows 10 1903+, moderna e compatível com Wayland-like compositing) ou GDI (`PrintWindow`/`BitBlt` com captura via `QScreen::grabWindow` funcionando em modos simples).
  - Janela ativa: `GetForegroundWindow()` / `EnumWindows` via Win32; seleção de janela com realce de retângulo usando janela overlay própria.
  - Atalhos: `RegisterHotKey` (Win32) substitui `ShortcutInstaller`.
  - Pacote: `windeployqt` + Inno Setup ou NSIS para `.exe` / instalador `.msi`.

## 5. Roadmap sugerido (ordem de menor risco para o niri)

1. **Fase 1 — Refatoração sem mudança de comportamento:**
   - Criar `IBackend`/`ISessionBackend`/`ICaptureBackend` e mover a lógica atual (`NiriClient` + `grim`/`slurp` + `ShortcutInstaller`) para `NiriBackend`, com `BackendFactory` devolvendo `NiriBackend` quando `niri` está disponível.
   - Critério de aceite: **todos os testes atuais continuam passando sem alteração** (`ctest` + CI). Nenhuma linha do comportamento do niri muda.
2. **Fase 2 — Hyprland e Sway (barato porque reusam `grim`/`slurp`):**
   - `HyprlandSessionBackend` (lê `hyprctl -j monitors` e `activewindow`) + `ShortcutInstaller` para `sway`/`hyprland`.
3. **Fase 3 — X11 genérico (XFCE, i3, Cinnamon):**
   - `X11CaptureBackend` via `QScreen::grabWindow` (não depende de grim).
4. **Fase 4 — XDG Portal (GNOME e KDE Wayland):**
   - Cliente D-Bus do `org.freedesktop.portal.Screenshot` (`OpenDialog` ou captura direta de tela/janela conforme modos suportados pelo backend do Portal) e `GlobalShortcuts` quando disponível.
5. **Fase 5 — macOS e Windows (experimentos em branch separada):**
   - Validar build Qt multiplataforma e captura nativa por plataforma, sem condicionais `#ifdef` espalhadas pelo núcleo.

## 6. Como garantir que nunca atrapalha o niri

- Testes unitários da fábrica de backend cobrindo todas as variáveis de ambiente (`XDG_CURRENT_DESKTOP=niri`, `NIRI_SOCKET` setado/ausente, `niri msg` respondendo/não respondendo), provando que no niri o backend escolhido é sempre `NiriBackend`.
- Testes de integração existentes do `ShortcutInstaller` rodando apenas contra fixtures de `config.kdl` do niri.
- CI com job adicional de compilação verificando que o núcleo não depende de headers de D-Bus específicos de GNOME/KDE (Portal usa apenas `Qt6::DBus` padrão).
