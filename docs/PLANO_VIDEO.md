# Plano técnico: Captura de Vídeo no ScreenQueen

Estado: **planejado** (não implementado nesta versão). Este documento fixa a arquitetura para implementar gravação de tela sem reescrever o núcleo de captura.

## Objetivo

Gravar vídeo da região selecionada, janela ou monitor no **niri (Wayland)** com áudio opcional do sistema, exportando MP4/H.264 e WebM/VP9 sem travar a interface.

## Descobertas do ambiente atual

Verificado na máquina de desenvolvimento:

- `wf-recorder` **instalado** (`/usr/bin/wf-recorder`) — usa a interface `wlr-screencopy-unstable-v1` nativa do niri.
- `ffmpeg` **instalado** (`/usr/bin/ffmpeg`) — muxagem, transcodificação H.264/VP9 e extração de thumbnails.
- `pw-record` **instalado** — captura de áudio PipeWire.

Não dependemos de `xdg-desktop-portal` para iniciar a gravação em niri: `wf-recorder` acessa diretamente o protocolo `wlr-screencopy` do compositor (mesmo protocolo usado pelo `grim`).

## Arquitetura proposta

```
src/core/
  VideoRecorder.*        orquestra processo externo (QProcess), estado (Idle/Recording/Paused), cancelamento e finalização
  RecordingSettings.*    fps, codec, áudio, caminho e padrão de nome (JSON)
src/gui/
  RecordingIndicator.*   pílula flutuante discreta (tempo decorrido, pausar/retomar, parar, cancelar)
  SelectionOverlay.*     modo Recording: seleciona área e inicia gravação sem congelar o monitor real
```

### 1. Motor de captura (`VideoRecorder`)

- Lança `wf-recorder` via `QProcess` (nunca `startDetached`, para podermos encerrar de forma limpa e capturar o código de saída):
  - Região: `wf-recorder -g "X,Y WxH" -f <arquivo>.mp4` (ou `.mkv` temporário + remux).
  - Monitor: `wf-recorder -o <HDMI-A-1> -f ...`.
  - Frame rate: `-r 30` (padrão configurável 24/30/60).
  - Codec: preferir `libx264 -pix_fmt yuv420p` (compatibilidade universal em mensageiros e navegadores); fallback `libvpx-vp9` para WebM.
  - Áudio opcional: `-a` (áudio padrão do PulseAudio/PipeWire via PulseAudio server do PipeWire).
- **Finalização correta (evita MP4 corrompido):** parar com `QProcess::write("q\n")` ou envio de `SIGINT` (`QProcess::terminate()` / `kill` apenas após timeout de 3 s). Nunca `kill -9` sem remux, pois o índice MP4 (`moov atom`) não seria gravado.
- Gravação em `.mp4` temporário (`QSaveFile`/pasta de capturas) e gravação atômica para o nome final após `processFinished(exitCode == 0)`, reutilizando a convenção de `ImageFileWriter`.
- Comando CLI reservado: `screenqueen record [--mode region|monitor|window] [--audio] [--fps 30] [--no-editor]`.

### 2. Interface e interação

- Na tela principal: nova linha de modo **Gravar vídeo** (e botão de parar na pílula flutuante).
- No overlay: botão **Gravar** ao lado de **Editar** quando `CaptureMode` for gravação, usando a mesma seleção de região (com alças de 8 pontos).
- Durante a gravação, o `SelectionOverlay` **não fica visível** (para não gravar a própria interface). Apenas o `RecordingIndicator` em janela `Qt::Tool | Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint` posicionada fora da área gravada.
- Selecionar janela para gravação usa `niri msg pick-window` → `window_size` + posição lógica da janela no output para calcular a geometria `-g` do `wf-recorder`.

### 3. Perfis e presets de vídeo

Mesma estrutura de presets YAML/JSON usada nos presets estéticos:
- Presets prontos: `Social 1080p (MP4, 30fps, H.264)`, `Leve para chat (MP4, 24fps, CRF 28)`, `Alta qualidade (MP4, 60fps, CRF 18)`.
- Pós-processamento opcional com `ffmpeg`: gerar `.gif` curto ou thumbnail `.png` do primeiro quadro.

## Testes planejados

- Teste unitário de construção dos argumentos `wf-recorder` (escapamento de geometria `X,Y WxH`, `WindowId` inválido).
- Teste de encerramento simulado com script falso `wf-recorder` no `PATH` (verifica que `SIGINT` é enviado antes de `SIGKILL` e que o arquivo final só é renomeado após exit code 0).
- Teste offscreen do `RecordingIndicator` (pausar/retomar/parar emite os sinais corretos).

## Critérios de aceite

- Arquivo MP4 reproduzível em VLC, Firefox e players padrão (`ffprobe` confirma stream H.264 `yuv420p` e duração > 0).
- Nenhuma janela do próprio ScreenQueen aparece dentro do vídeo gravado.
- Cancelar antes de qualquer quadro remove o arquivo temporário sem notificação de erro assustadora.
