#pragma once

#include <QImage>
#include <QString>

#include <optional>

struct NiriWindowInfo {
    int id = -1;
    QString title;
    QString appId;
};

class NiriClient {
public:
    explicit NiriClient(QString executable = QString());

    bool isAvailable() const;
    QString executable() const;

    std::optional<NiriWindowInfo> pickWindow(QString* errorMessage = nullptr) const;
    std::optional<QString> focusedOutputName(QString* errorMessage = nullptr) const;
    std::optional<QImage> screenshotWindow(int windowId, QString* errorMessage = nullptr) const;

private:
    QString m_executable;
};
