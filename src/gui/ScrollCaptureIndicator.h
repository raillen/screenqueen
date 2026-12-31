#pragma once

#include <QDialog>
#include <QImage>
#include <QRect>

class QLabel;
class QTimer;

// Indicador minimalista de captura de rolagem: captura Esc e oferece botão "Concluir agora".
// Sem fullscreen e com WindowDoesNotAcceptFocus desligado para receber Esc quando clicado/focado.
class ScrollCaptureIndicator : public QDialog {
    Q_OBJECT

public:
    explicit ScrollCaptureIndicator(const QRect& region, QWidget* parent = nullptr);
    void showInstruction(const QString& message);

signals:
    void cancelRequested();
    void finishRequested();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    QLabel* m_label = nullptr;
};
