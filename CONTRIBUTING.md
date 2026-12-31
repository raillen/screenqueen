# Contribuindo com o ScreenQueen

Obrigado por querer contribuir! O ScreenQueen é uma aplicação focada em **niri + Wayland**.

## Preparar o ambiente

Instale as dependências listadas no [README](README.md#dependências) e compile:

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

## Antes de enviar um Pull Request

1. Rode a suíte de testes com `ctest --test-dir build --output-on-failure` e garanta que tudo passa sem warnings novos.
2. Adicione testes em `tests/test_core.cpp` ou `tests/test_gui.cpp` para qualquer mudança de lógica.
3. Mantenha o escopo específico para niri/Wayland, salvo se houver discussão prévia em uma Issue.
4. Nunca altere o `~/.config/niri/config.kdl` fora do `ShortcutInstaller` (que usa marcadores e backup). Testes sempre usam pastas temporárias.
5. Atualize o `README.md` se a interface, os comandos ou os atalhos mudarem.

## Relatando bugs

Abra uma [Issue](https://github.com/raillen/screenqueen/issues) informando:

- versão do niri e do Qt (`niri --version`, `qmake6 --version` ou pacote da distro);
- ambiente (shell de bandeja, como Noctalia, Waybar ou COSMIC, ou niri puro);
- comando executado e o que aconteceu vs. o que era esperado;
- passos para reproduzir.
