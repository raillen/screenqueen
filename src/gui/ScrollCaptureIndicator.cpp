#include "gui/ScrollCaptureIndicator.h"
#include "core/I18n.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

ScrollCaptureIndicator::ScrollCaptureIndicator(const QRect& region, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(I18n::text("capture.scrollingMode"));
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral("QDialog { background: #1e222b; border: 1px solid #4c61bc; border-radius: 10px; }"
                                 "QLabel { color: #f1f5f9; background: transparent; font-size: 12px; }"
                                 "QPushButton { background: #e5e7eb; color: #111827; border-radius: 6px; padding: 5px 10px; font-weight: 600; }"
                                 "QPushButton#scrollCancelButton { background: transparent; color: #cbd5e1; border: 1px solid #475569; }"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 10);
    root->setSpacing(8);
    m_label = new QLabel(this);
    m_label->setWordWrap(true);
    m_label->setMaximumWidth(420);
    root->addWidget(m_label);
    showInstruction(I18n::text("style.scrollHint"));

    auto* row = new QHBoxLayout();
    auto* cancelBtn = new QPushButton(I18n::text("common.cancel") + QStringLiteral(" (Esc)"), this);
    cancelBtn->setObjectName(QStringLiteral("scrollCancelButton"));
    cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn, &QPushButton::clicked, this, &ScrollCaptureIndicator::cancelRequested);
    auto* doneBtn = new QPushButton(I18n::text("style.done"), this);
    doneBtn->setCursor(Qt::PointingHandCursor);
    connect(doneBtn, &QPushButton::clicked, this, &ScrollCaptureIndicator::finishRequested);
    row->addStretch(1);
    row->addWidget(cancelBtn);
    row->addWidget(doneBtn);
    root->addLayout(row);

    // Position near bottom of the selected region without covering it
    int x = region.center().x() - width() / 2;
    int y = region.bottom() + 12;
    resize(440, 105);
    if (y + height() > region.bottom() + 180) {
        y = std::max(10, region.top() - height() - 12);
    }
    move(std::max(10, x), std::max(10, y));
}

void ScrollCaptureIndicator::showInstruction(const QString& message)
{
    m_label->setText(message);
}

void ScrollCaptureIndicator::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        emit cancelRequested();
        accept();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        emit finishRequested();
        accept();
        return;
    }
    QDialog::keyPressEvent(event);
}
