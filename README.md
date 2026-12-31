<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="brand/screenqueen-logo-white.svg">
  <img src="brand/screenqueen-logo.svg" alt="ScreenQueen" width="320">
</picture>

# ScreenQueen

Captura de tela para **niri + Wayland** com seleção interativa em tela cheia, anotações ao vivo, editor completo e configurações integradas na própria janela principal.

[![Licença MIT](https://img.shields.io/badge/licen%C3%A7a-MIT-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](https://en.cppreference.com/w/cpp/20)
[![Qt 6](https://img.shields.io/badge/Qt-6.4%2B-41CD52.svg)](https://www.qt.io/)
[![niri + Wayland](https://img.shields.io/badge/niri-Wayland-4c61bc.svg)](https://github.com/YaLTeR/niri)
[![CI](https://github.com/raillen/screenqueen/actions/workflows/ci.yml/badge.svg)](https://github.com/raillen/screenqueen/actions/workflows/ci.yml)

<br>

![Janela principal do ScreenQueen — tema escuro](docs/screenshots/captura-escuro.png)

</div>

## Instalação rápida (Beta)

Instalação com **um único comando** (detecta Arch/pacman, Debian/Ubuntu/apt, Flatpak ou AppImage automaticamente):

```bash
curl -fsSL https://github.com/raillen/screenqueen/releases/download/v0.2.0-beta.1/install.sh | bash
```

Ou baixe direto da [Release v0.2.0-beta.1](https://github.com/raillen/screenqueen/releases/tag/v0.2.0-beta.1):

- **Ubuntu / Debian 24.04+**: `screenqueen_0.2.0-beta.1_amd64.deb` (`sudo apt install ./screenqueen_0.2.0-beta.1_amd64.deb`)
- **AppImage (qualquer distro)**: `ScreenQueen-0.2.0-beta.1-x86_64.AppImage` (`chmod +x` e executar)
- **Arch Linux**: `screenqueen-0.2.0_beta.1-1-x86_64.pkg.tar.zst` (`sudo pacman -U ./screenqueen-*.pkg.tar.zst`)
- **Flatpak**: `io.github.raillen.screenqueen.flatpak` (`flatpak install --user ./io.github.raillen.screenqueen.flatpak`) — note que por isolamento de sandbox o Flatpak é indicado para abrir/editar imagens e usar portais; no niri, `.deb`, pacote Arch ou AppImage têm acesso direto a `niri`, `grim` e `slurp`.

## Suporte a outras Desktop Environments e plataformas

Desde a beta `v0.2.0-beta.2` o ScreenQueen detecta o ambiente automaticamente, **mantendo o caminho do niri 100% preservado** (niri tem prioridade máxima na detecção):

| Ambiente | Captura | Atalhos globais |
| --- | --- | --- |
| **niri** | `grim` + `slurp` + `niri msg` (original, intocado) | `config.kdl` KDL com backup e reload |
| **Sway** | `grim` + `slurp` (identidade de monitor via `swaymsg`) | `~/.config/sway/config` (`bindsym`, com backup e `swaymsg reload`) |
| **Hyprland** | `grim` + `slurp` (janela/monitor via `hyprctl`) | `~/.config/hypr/hyprland.conf` (`bind =`, com backup e `hyprctl reload`) |
| **GNOME** | XDG Portal Screenshot via D-Bus | `gsettings custom-keybindings` (`org.gnome.settings-daemon`) |
| **KDE Plasma** | XDG Portal Screenshot via D-Bus (X11: `QScreen::grabWindow`) | Manual via instruções no app |
| **COSMIC** | XDG Portal Screenshot (X11: `QScreen::grabWindow`) | Manual via instruções no app |
| **X11 (XFCE, i3, Cinnamon)** | `QScreen::grabWindow` nativo do Qt | Manual via instruções no app |
| **macOS** | `screencapture` nativo (`-i` seleção, `-w` janela) | Atalhos do Sistema macOS (manual, por segurança do macOS) |
| **Windows** | Captura de tela/janela via `System.Drawing` / GDI | Manual via instruções no app |

Variável de ambiente opcional para forçar um backend de captura: `SCREENQUEEN_BACKEND=wlr|portal|x11`.

Planos, detalhes técnicos e limitações de cada adaptador: [`docs/PLANO_PORTABILIDADE.md`](docs/PLANO_PORTABILIDADE.md).

## Sumário

- [Visão geral](#visão-geral)
- [Screenshots](#screenshots)
- [Recursos](#recursos)
- [Dependências](#dependências)
- [Compilar e instalar](#compilar-e-instalar)
- [Atalhos globais e padrão do sistema](#atalhos-globais-e-padrão-do-sistema)
- [Linha de comando](#linha-de-comando)
- [Arquitetura](#arquitetura)
- [Testes](#testes)
- [Limitações conhecidas](#limitações-conhecidas)
- [Contribuindo](#contribuindo)
- [Licença](#licença)

## Visão geral

O ScreenQueen foi feito especificamente para o compositor **niri em Wayland**, usando `grim` para pixels, `slurp` quando necessário e o IPC do `niri msg` para janelas.

O diferencial é o fluxo direto: selecione a área e já anote nela, sem abrir outra janela se não precisar — ou abra o editor completo para recortar, desfocar e exportar em PNG, JPEG ou WebP. As configurações ficam dentro da janela principal, sem janelas de diálogo separadas.

## Screenshots

### Janela principal unificada — Escuro e Claro

A mesma janela reúne modos de captura, resumo da sessão e as páginas de configuração na barra lateral.

| Tema escuro | Tema claro |
| --- | --- |
| ![Janela principal no tema escuro](docs/screenshots/captura-escuro.png) | ![Janela principal no tema claro](docs/screenshots/captura-claro.png) |

### Seletor de cores flutuante na barra + botão Editar

Clicar na roda de cores abre um seletor de cores próprio (matiz, saturação, transparência e hex) direto acima da barra flutuante, sem caixa de diálogo modal. O botão **Editar** (ou `Enter`) abre o editor completo com a imagem anotada.

![Seletor de cores flutuante e botão Editar](docs/screenshots/selecao-colorpicker-flutuante.png)

### Editor WYSIWYG: correção de cor e presets de estética

Painel lateral para ajuste de exposição, contraste, saturação, nitidez e temperatura (com presets salvos) e presets estéticos prontos para redes sociais (fundos em gradiente, sombra suave, cantos arredondados e moldura de janela), com persistência de presets personalizados.

![Editor com painel de correção de cor e presets estéticos](docs/screenshots/editor-paineis-estetica.png)

### Seleção em tela cheia com barra de anotação flutuante

Selecione, redimensione pelas alças, anote ao vivo, copie ou salve sem sair da tela.

![Seleção ao vivo com barra flutuante](docs/screenshots/selecao-ao-vivo.png)

### Editor completo

Caneta, marca-texto, setas, formas, texto, marcadores numerados, pixelação, desfoque, recorte, zoom e exportação em PNG/JPEG/WebP.

![Editor de anotações](docs/screenshots/editor.png)

### Configurações na barra lateral

Sem segunda janela: `Geral`, `Opções de captura`, `Salvar e Exportar`, `Atalhos`, `Anotações` e `Sobre` vivem dentro da janela principal.

| Geral | Atalhos globais | Aparência das anotações |
| --- | --- | --- |
| ![Configurações Gerais](docs/screenshots/config-geral.png) | ![Configuração de atalhos](docs/screenshots/atalhos.png) | ![Configuração de anotações](docs/screenshots/anotacoes.png) |

## Recursos

- **Seleção interativa com anotações ao vivo** (`SelectionOverlay`):
  - fundo escurecido fora da área selecionada, borda branca tracejada, 8 alças quadradas de redimensionamento e pílula de dimensões em tempo real (`L × A px`);
  - barra flutuante inferior estilo vidro fosco (com adaptação automática para duas linhas em telas estreitas ou escaladas) e pílula superior (`Captura de Tela · Esc para cancelar · ×`);
  - anote diretamente durante a seleção: selecionar/mover (região ou anotações), redefinir área, pixelação, tela inteira, caneta, marca-texto, seta/linha, retângulo/elipse (com preenchimento), texto inline direto na imagem, desfoque e marcador numerado;
  - paleta de cores com seletor personalizado e swatches rápidos, desfazer/refazer (incluindo seleção/movimento), limpar reversível, popover de espessura/variantes ao clicar novamente na ferramenta ativa, **Copiar** (`Ctrl+C`), **Salvar** (`Ctrl+S` / `Ctrl+Shift+S` ou Shift+clique para **Salvar como**) e **Capturar** (`Enter`);
  - com `--no-editor` ou “Abrir editor após capturar” desativado, a captura de região volta ao fluxo direto `slurp` + `grim` sem interface.
- **Seleção de janela** pelo seletor nativo do niri (`niri msg pick-window`) e captura nativa da janela escolhida.
- **Seleção de monitor** por clique, sem adivinhar coordenadas (`slurp -o`).
- **Captura da tela focada** (sem seletor) e **captura de todas as telas** (multi-monitor abre no `EditorWindow` com zoom/pan).
- **Editor completo (`screenqueen edit`)**:
  - visual alinhado ao mesmo sistema de design de Configurações e da tela principal (barra de título personalizada, temas `Escuro / Claro / Sistema`, barra de ferramentas vetorial, botão primário `Salvar`, checkbox vetorial `Preencher` e borda externa de 1 px);
  - caneta livre, marca-texto, linha, seta, retângulo, elipse, texto multilinha, marcador numerado, pixelação e desfoque;
  - recorte com confirmação e desfazer (o recorte preserva as anotações e pode ser revertido);
  - preenchimento opcional de retângulos e elipses;
  - espessura e cor configuráveis (com suporte a canal alfa);
  - desfazer/refazer (`Ctrl+Z`, `Ctrl+Shift+Z` / `Ctrl+Y`), limpar, ajustar à janela e zoom (`Ctrl++`/`Ctrl+=`/`Ctrl+-`) com pan;
  - **Salvar como** em `Ctrl+Shift+S` (o pedido original), salvar em `Ctrl+S`, copiar em `Ctrl+C`;
  - exporta PNG, JPEG ou WebP.
- **Configurações integradas na janela principal** (sem segunda janela ou modal; barra lateral única com `Captura`, `Geral`, `Opções de captura`, `Salvar e Exportar`, `Atalhos`, `Anotações` e `Sobre`, chaves toggle, seletor de tema `Escuro / Claro / Sistema` e chips de atalho):
  - pasta de destino, padrão de nome com data/hora (`strftime`), formato (`PNG`, `JPEG`, `WebP`) e qualidade com presets;
  - temporizador/atraso antes de capturar (`Sem atraso`, `3s`, `5s`, `10s` ou personalizado 0–60 s), útil para abrir menus e tooltips;
  - exibir ou ocultar a pílula de dimensões da seleção e perguntar onde salvar a cada captura;
  - abrir o editor/barra flutuante ou salvar direto; copiar ao capturar e ao salvar; incluir cursor; notificações;
  - iniciar automaticamente com o sistema (`~/.config/autostart`);
  - cor e espessura iniciais das anotações;
  - nas páginas de configuração, o rodapé mostra **Redefinir**, **Salvar** (grava, atualiza bandeja/resumo e volta para `Captura`) e **Aplicar** (grava e permanece na página); fechar com alterações não gravadas pede confirmação para descartar;
  - cinco atalhos globais editáveis, instalados no `config.kdl` do niri com backup automático e recarga a quente;
  - atalho para abrir/ativar a janela principal do ScreenQueen;
  - **“Definir como padrão do sistema”**: assume `Print` (região), `Ctrl+Print` (tela focada) e `Alt+Print` (janela), desativando os binds nativos do niri de forma reversível, com backup e restauração pela própria interface.
- **Janela principal única** para captura e configurações (inclusive em ambientes sem bandeja como niri puro e COSMIC): barra lateral sem páginas repetidas, modos de captura com ícones vetoriais e chips de atalho ao vivo, resumo da sessão, barra de título personalizada e temas `Escuro / Claro / Sistema`, sem exigir StatusNotifierItem.
- **Botão Editar direto da seleção:** substitui o botão "Capturar" na barra flutuante — abre o editor WYSIWYG completo com todas as ferramentas de anotação, recorte (`C`) e painel de correção de cor com presets.
- **Captura de rolagem (Scrolling Capture)** (`--mode scroll` ou item *Captura de rolagem*): selecione a área e role a página normalmente; o app amostra os quadros, detecta a pausa/fim do scroll automaticamente e costura a página inteira sem duplicar trechos. Um indicador discreto mostra o estado e aceita `Esc` para cancelar ou `Enter` para concluir na hora.
- **Captura instantânea de menus e tooltips (Freeze)** (`--mode freeze` ou item *Congelar menu / tooltip*): atalho global próprio (**`F9`** por padrão, configurável em *Atalhos*) captura a tela congelada na hora — sem abrir seletor antes e sem fechar menus suspensos ou tooltips que morrem ao clicar fora.
- **Presets de estética prontos para compartilhar (CleanShot / Shots.so):** gradientes de fundo, cantos arredondados, sombra suave e moldura de janela; suporta salvar presets estéticos personalizados e ajustes de cor personalizados.
- **Interface tokenizada com YAML + Inglês:** todos os textos da interface vivem em `translations/pt_BR.yaml` e `translations/en_US.yaml` (parser YAML próprio, sem dependências externas). Troque o idioma ao vivo em **Geral → Idioma** (Português ou English); o idioma escolhido é salvo na configuração.
- **Plano de captura de vídeo:** arquitetura planejada em [`docs/PLANO_VIDEO.md`](docs/PLANO_VIDEO.md) (usando `wf-recorder` + `ffmpeg`).

- **Ícone na bandeja** (StatusNotifierItem), quando o shell oferece suporte, com menu de captura, configurações e saída.
- **CLI** para atalhos e scripts, além da interface.
- **Testes** de núcleo e de GUI (geometria, configuração, niri, gravação atômica PNG/JPEG/WebP, captura da tela focada, atalhos, anotações, overlay interativo, texto inline, cancelamento seguro, recorte, desfoque e salvamento).

## Dependências

Testado nesta máquina:

- niri 26.x, Wayland;
- Qt 6.4+ (Widgets, DBus, Test para os testes);
- CMake 3.21+ e um compilador C++20;
- `grim` (captura), `slurp` (seleção de região/monitor), `niri` (janelas);
- opcional: `wl-clipboard` (`wl-copy`/`wl-paste`) para a área de transferência;
- opcional: `notify-send` para notificações.

Em Ubuntu/Debian, os pacotes usuais são:

```bash
sudo apt install cmake ninja-build g++ qt6-base-dev qt6-base-dev-tools qt6-image-formats-plugins grim slurp wl-clipboard libnotify-bin
```

Em Arch Linux, os pacotes equivalentes são `cmake ninja qt6-base grim slurp wl-clipboard libnotify`.

## Compilar e instalar

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Executar sem instalar:

```bash
./build/screenqueen                    # janela principal (funciona sem bandeja)
./build/screenqueen window             # janela principal
./build/screenqueen tray               # bandeja, se disponível
./build/screenqueen settings           # janela principal aberta direto na aba Geral das configurações
./build/screenqueen capture --mode region
./build/screenqueen edit caminho/para/imagem.png
```

Para instalar em `~/.local/bin` (recomendado para os atalhos do niri):

```bash
install -Dm755 build/screenqueen ~/.local/bin/screenqueen
```

## Atalhos globais e padrão do sistema

Depois, abra **Atalhos** na barra lateral da janela principal e clique em **Instalar no niri**. Para assumir as teclas de captura do sistema, use **Geral → Sistema → Definir como padrão do sistema**. O app grava um bloco entre marcadores no `~/.config/niri/config.kdl`, cria um backup `.screenqueen-backup-…` e chama `niri msg action load-config-file`. Os atalhos padrão propostos são:

| Ação | Atalho padrão |
|---|---|
| Capturar região | `Ctrl+Shift+1` |
| Capturar janela | `Ctrl+Shift+W` |
| Capturar monitor | `Ctrl+Shift+3` |
| Capturar todas as telas | `Ctrl+Shift+4` |
| Abrir o ScreenQueen | `Ctrl+Shift+0` |
| Congelar menu / tooltip (captura instantânea) | `F9` |

Os atalhos são editáveis e podem ficar vazios (não são instalados). O instalador recusa atalhos já usados no `config.kdl`, insere os binds dentro da seção `binds { }` e nunca sobrescreve o arquivo sem backup.

### Padrão do sistema

O niri não tem um registro de “aplicativo padrão de captura” como um desktop tradicional: as capturas do sistema são atalhos do compositor e o portal XDG é atendido por um backend, não por um app qualquer. Por isso o ScreenQueen define o padrão de forma prática e reversível:

- **Definir como padrão do sistema** comenta os binds nativos `Print`, `Ctrl+Print` e `Alt+Print` do `config.kdl` e instala os atalhos do ScreenQueen dentro de `binds { }`.
- **Restaurar captura nativa** remove o bloco do ScreenQueen e reativa os binds nativos.
- Toda operação cria um backup `config.kdl.screenqueen-backup-…` e recarrega o niri.

O atalho **Abrir o ScreenQueen** (padrão `Ctrl+Shift+0`) é instalado junto com os atalhos globais e abre a janela principal, onde ficam as capturas e todas as configurações.

> Se você instalou atalhos com uma versão anterior do ScreenQueen, abra **Atalhos** na barra lateral da janela principal e clique em **Instalar no niri** novamente — ou use **Definir como padrão do sistema**, que também migra o bloco antigo. A versão anterior podia gravar o bloco fora da seção `binds { }`; a instalação atual migra o bloco para o lugar correto.

## Linha de comando

```text
screenqueen capture [--mode region|window|monitor|screen|full|scroll|freeze]
                    [--region "x,y wxh"]
                    [--output NOME-DO-MONITOR]
                    [--window-id ID]
                    [--delay SEGUNDOS]
                    [--no-editor] [--no-copy]

screenqueen edit ARQUIVO
screenqueen settings
screenqueen window
screenqueen tray [--no-tray] [--autostart]
```

- `capture --mode region` abre o seletor de região.
- `capture --mode window` abre o seletor de janela do niri; com `--window-id`, captura direto.
- `capture --mode monitor` abre o seletor de monitor; com `--output`, captura direto.
- `capture --mode screen` captura a tela focada sem abrir seletor; aceita `--output` para escolher a tela.
- `capture --mode freeze` captura imediatamente a tela com menus/tooltips abertos e abre a seleção sobre os pixels congelados.
- `capture --mode scroll` seleciona a área e captura por rolagem, costurando sem duplicatas e parando ao final do scroll.
- `--delay 3` espera três segundos antes de abrir o seletor; o padrão vem das configurações.
- `--no-editor` salva direto na pasta configurada, imprime o caminho no stdout e não abre o editor.
- `window` abre a janela principal sem depender de bandeja.
- `tray` usa a bandeja se existir; sem StatusNotifierItem, abre a janela principal.
- `tray --no-tray` força a janela principal.
- `tray --autostart` é usado pelo autostart: em ambiente sem bandeja ele sai sem abrir janela, mantendo os atalhos globais disponíveis.
- Sem subcomando, abre a janela principal.

## Arquitetura

```
src/core/
  ApplicationSettings.*   configuração JSON, validação e repositório
  CaptureService.*        seleção (slurp) + captura (grim/niri)
  ImageFileWriter.*       gravação atômica (QSaveFile) PNG/JPEG/WebP com validação
  NiriClient.*            IPC do niri: focused-output, pick-window, screenshot-window
  NiriConfiguration.*     parsing e patch do config.kdl, conflitos de atalho
  ShortcutInstaller.*     instalação/remoção com backup e recarga
  DesktopIntegration.*    autostart, clipboard, notificações
  FileNaming.*            caminhos, strftime e unicidade de nomes
  I18n.*                  catálogo de strings em YAML e idioma ativo (pt_BR / en_US)
  ScrollStitcher.*        costura vertical removendo sobreposição sem cortes duplicados
  ScrollCaptureSession.*  sessão de captura por rolagem com detecção de pausa/fim
  ImageStyling.*          correção de cor, presets estéticos e persistência de presets
  ProcessRunner.*         execução controlada de processos externos
src/gui/
  AnnotationDocument.*    modelo compartilhado, efeitos e renderização de anotações
  AnnotationCanvas.*      viewport com zoom/pan para o editor completo
  SelectionOverlay.*      seleção em tela cheia com alças, texto inline e anotações ao vivo
  OverlayToolbar.*        pílula superior, barra flutuante (1 ou 2 linhas) e popover de opções
  SaveFileDialog.*        diálogo compartilhado de “Salvar como” (PNG/JPEG/WebP)
  EditorWindow.*          editor completo com menus, zoom/pan, salvar como e copiar
  ControlWindow.*         janela principal única (captura + páginas de configuração na barra lateral)
  SettingsWidgets.*       controles do painel (toggles, tema, chips de atalho, sidebar, barra de título)
  SettingsPanel.*         páginas de configuração embutidas na janela principal (Geral, Opções de captura, Salvar e Exportar, Atalhos, Anotações)
  TrayApplication.*       bandeja, fallback de janela e atalhos de menu
translations/           catálogos pt_BR.yaml e en_US.yaml (embutidos via Qt Resource)
tests/test_core.cpp       testes do núcleo
tests/test_gui.cpp        testes de GUI (offscreen)
```

Arquivos do usuário:

- configuração: `~/.config/screenqueen/config.json`
- autostart: `~/.config/autostart/screenqueen.desktop`
- backups dos atalhos: `~/.config/niri/config.kdl.screenqueen-backup-…`

## Testes

O projeto tem testes de núcleo e de GUI (rodando com `QT_QPA_PLATFORM=offscreen`), incluindo anotações, desfoque/pixelação, overlay interativo, configurações embutidas, persistência, gravação atômica PNG/JPEG/WebP, atalhos do niri e temas:

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Contagem atual: **34 funções de teste de núcleo** (`36 passed` no QtTest com init/cleanup) e **39 funções de teste de GUI** (`41 passed` no QtTest com init/cleanup) — `ctest` 100% passando.

## Limitações conhecidas

- O app é específico para **niri + Wayland**. Não funciona em X11, GNOME ou KDE sem outras integrações.
- “Padrão do sistema” aqui significa assumir os atalhos de captura do niri; ele não substitui o backend do portal XDG para outros aplicativos.
- A seleção de região **com editor ativo** usa o `SelectionOverlay` próprio do ScreenQueen sobre a captura congelada do `grim`. Com `--no-editor` ou “Abrir editor após capturar” desativado, a seleção de região e a de monitor usam o `slurp`.
- Desfoque e pixelação são borrões visuais, não redação criptográfica irreversível; para dados altamente sensíveis, prefira cobrir com retângulo preenchido opaco.
- A captura de janela usa o seletor nativo do niri. Se o `screenshot-path` do niri estiver configurado, a imagem também é salva na pasta de screenshots do niri; o ScreenQueen apenas a lê para abrir no editor. Se não estiver, o app tenta buscar a imagem na área de transferência via `wl-paste`.
- O cursor só pode ser incluído nas capturas feitas pelo `grim` (região, monitor, todas as telas). A captura nativa de janela do niri é feita sem cursor.
- O atalho `Ctrl+Shift+S` é **interno do editor** (“Salvar como”). Atalhos globais pertencem ao niri e são instalados pela interface.
- A bandeja depende de um shell com StatusNotifierItem. No niri puro e no COSMIC, o app abre a janela principal em vez de falhar. O autostart em segundo plano não abre janela nesses ambientes.
- O app continua sendo de captura para **niri**: no COSMIC a janela principal abre, mas a captura via `grim`/`slurp`/niri não é suportada.
- O instalador de atalhos não move o binário: instale/compile o `screenqueen` no caminho usado pelo seu ambiente antes de instalar os atalhos.

## Contribuindo

Contribuições são bem-vindas. Leia [CONTRIBUTING.md](CONTRIBUTING.md) e as regras do projeto em [AGENTS.md](AGENTS.md) antes de abrir um Pull Request. Reporte problemas em [Issues](https://github.com/raillen/screenqueen/issues).

## Marca e divulgação

Os arquivos vetoriais e PNG do logo estão em [`brand/`](brand):

- `brand/screenqueen-social-banner.png` (1200×630, ideal para GitHub/redes);
- `brand/screenqueen-logo-transparent.png`, `screenqueen-logo-white-bg.png` e `screenqueen-logo-dark.png` (coroa + wordmark);
- `brand/screenqueen-mark-black-1024.png` e `screenqueen-mark-white-1024.png` (só a coroa em 1024×1024);
- `brand/screenqueen-icon-512.png` (ícone do app, também usado em `resources/screenqueen.png` e `resources/screenqueen.svg`).

## Licença

Distribuído sob a licença MIT. Veja [LICENSE](LICENSE).
