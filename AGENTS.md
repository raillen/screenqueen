# AGENTS.md — ScreenQueen

App de captura de tela para o niri em C++20/Qt 6, com editor de anotações, interface de configuração e bandeja.

## Regras do projeto

- Mantenha o app específico para niri + Wayland. Não introduza abstrações para outros compositores sem pedido explícito.
- Ferramentas externas são intencionais: `grim` para pixels, `slurp` para seleção de monitor (e de região quando `--no-editor` / `openEditorAfterCapture = false`) e `niri msg` para janela. Com o editor ativo, a captura interativa de região usa o `SelectionOverlay` em tela cheia sobre os pixels do `grim` para permitir anotações ao vivo. Não duplique a captura de pixels em C++ sem motivo.
- O editor trabalha em memória; só grava quando o usuário salva. Não altere arquivos originais.
- Nunca altere `~/.config/niri/config.kdl` fora do `ShortcutInstaller` (marcadores + backup + recarga) e nunca em testes.
- Valide entradas e caminhos na borda (configuração, CLI, nomes de arquivo). O restante do núcleo assume valores validados.
- Toda lógica de núcleo nova precisa de teste em `tests/test_core.cpp` ou `tests/test_gui.cpp`. O editor deve continuar funcionando com `QT_QPA_PLATFORM=offscreen`.

## Comandos

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Teste manual rápido, sem modificar configurações do usuário:

```bash
./build/screenqueen edit /caminho/para/imagem.png
./build/screenqueen capture --mode region --region "100,100 300x200" --no-editor --no-copy
```

## Estrutura

- `src/core`: configuração, nomes de arquivo, gravação atômica de imagem (`ImageFileWriter`), processos externos, niri, captura, atalhos, autostart/clipboard.
- `src/gui`: modelo compartilhado de anotações (`AnnotationDocument`), canvas de anotações, overlay interativo com barra flutuante (`SelectionOverlay` + `OverlayToolbar`), diálogo de salvar como (`SaveFileDialog`), sistema visual compartilhado (`SettingsWidgets`), editor completo (`EditorWindow`), páginas de configuração (`SettingsPanel`), traduções via `I18n` (`translations/*.yaml` — nunca colocar texto de UI novo hardcoded em `QStringLiteral`, usar `I18n::text("chave")`), seletor de cores flutuante (`ColorPickerPopover`), costura de rolagem (`ScrollStitcher`/`ScrollCaptureSession`) e estética/cor (`ImageStyling`), janela principal única (`ControlWindow`, que também recebe as configurações como abas laterais — nunca abrir `QDialog` separado de configurações) e bandeja (`TrayApplication`).
- `src/main.cpp`: CLI e fluxo de captura.
- `tests`: núcleo e GUI.
- `resources`: ícone e desktop entry.
