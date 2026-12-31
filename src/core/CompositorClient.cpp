#include "core/CompositorClient.h"

#include "core/ProcessRunner.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

namespace {

QRect rectFromJson(const QJsonObject& object)
{
    const QJsonValue x = object.value(QStringLiteral("x"));
    const QJsonValue y = object.value(QStringLiteral("y"));
    const QJsonValue w = object.value(QStringLiteral("width"));
    const QJsonValue h = object.value(QStringLiteral("height"));
    if (x.isDouble() && y.isDouble() && w.isDouble() && h.isDouble()) {
        return QRect(qRound(x.toDouble()), qRound(y.toDouble()), qRound(w.toDouble()), qRound(h.toDouble()));
    }
    return QRect();
}

QRect hyprlandRect(const QJsonObject& object)
{
    const QJsonArray at = object.value(QStringLiteral("at")).toArray();
    const QJsonArray size = object.value(QStringLiteral("size")).toArray();
    if (at.size() >= 2 && size.size() >= 2) {
        return QRect(qRound(at.at(0).toDouble()), qRound(at.at(1).toDouble()),
                     qRound(size.at(0).toDouble()), qRound(size.at(1).toDouble()));
    }
    return QRect();
}

bool findFocusedWindowRect(const QJsonValue& value, QRect* result)
{
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("focused")).toBool() && object.contains(QStringLiteral("rect"))) {
            const QRect rect = rectFromJson(object.value(QStringLiteral("rect")).toObject());
            if (rect.isValid() && rect.width() > 0 && rect.height() > 0) {
                *result = rect;
                return true;
            }
        }
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (findFocusedWindowRect(it.value(), result)) {
                return true;
            }
        }
    } else if (value.isArray()) {
        for (const QJsonValue& child : value.toArray()) {
            if (findFocusedWindowRect(child, result)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

QRect CompositorClient::parseHyprlandActiveWindowRect(const QByteArray& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isObject()) {
        return QRect();
    }
    return hyprlandRect(document.object());
}

QRect CompositorClient::parseSwayFocusedWindowRect(const QByteArray& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (document.isNull()) {
        return QRect();
    }
    QRect result;
    findFocusedWindowRect(document.isArray() ? QJsonValue(document.array()) : QJsonValue(document.object()), &result);
    return result;
}

QString CompositorClient::parseHyprlandFocusedMonitorName(const QByteArray& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isArray()) {
        return QString();
    }
    for (const QJsonValue& value : document.array()) {
        const QJsonObject monitor = value.toObject();
        if (monitor.value(QStringLiteral("focused")).toBool()) {
            return monitor.value(QStringLiteral("name")).toString();
        }
    }
    return QString();
}

QString CompositorClient::parseSwayFocusedOutputName(const QByteArray& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isArray()) {
        return QString();
    }
    for (const QJsonValue& value : document.array()) {
        const QJsonObject output = value.toObject();
        if (output.value(QStringLiteral("focused")).toBool()) {
            return output.value(QStringLiteral("name")).toString();
        }
    }
    return QString();
}

QRect CompositorClient::hyprlandActiveWindowRect(QString* errorMessage)
{
    const QString hyprctl = ProcessRunner::findExecutable(QStringLiteral("hyprctl"));
    if (hyprctl.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("hyprctl não encontrado");
        }
        return QRect();
    }
    const ProcessResult result = ProcessRunner::run(hyprctl, {QStringLiteral("-j"), QStringLiteral("activewindow")}, 5000);
    if (!result.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = QString::fromUtf8(result.standardError).trimmed();
        }
        return QRect();
    }
    return parseHyprlandActiveWindowRect(result.standardOutput);
}

QRect CompositorClient::swayFocusedWindowRect(QString* errorMessage)
{
    const QString swaymsg = ProcessRunner::findExecutable(QStringLiteral("swaymsg"));
    if (swaymsg.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("swaymsg não encontrado");
        }
        return QRect();
    }
    const ProcessResult result = ProcessRunner::run(swaymsg, {QStringLiteral("-t"), QStringLiteral("get_tree"), QStringLiteral("-r")}, 5000);
    if (!result.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = QString::fromUtf8(result.standardError).trimmed();
        }
        return QRect();
    }
    return parseSwayFocusedWindowRect(result.standardOutput);
}

QString CompositorClient::hyprlandFocusedMonitorName(QString* errorMessage)
{
    const QString hyprctl = ProcessRunner::findExecutable(QStringLiteral("hyprctl"));
    if (hyprctl.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("hyprctl não encontrado");
        }
        return QString();
    }
    const ProcessResult result = ProcessRunner::run(hyprctl, {QStringLiteral("-j"), QStringLiteral("monitors")}, 5000);
    if (!result.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = QString::fromUtf8(result.standardError).trimmed();
        }
        return QString();
    }
    return parseHyprlandFocusedMonitorName(result.standardOutput);
}

QString CompositorClient::swayFocusedOutputName(QString* errorMessage)
{
    const QString swaymsg = ProcessRunner::findExecutable(QStringLiteral("swaymsg"));
    if (swaymsg.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("swaymsg não encontrado");
        }
        return QString();
    }
    const ProcessResult result = ProcessRunner::run(swaymsg, {QStringLiteral("-t"), QStringLiteral("get_outputs"), QStringLiteral("-r")}, 5000);
    if (!result.succeeded()) {
        if (errorMessage != nullptr) {
            *errorMessage = QString::fromUtf8(result.standardError).trimmed();
        }
        return QString();
    }
    return parseSwayFocusedOutputName(result.standardOutput);
}
