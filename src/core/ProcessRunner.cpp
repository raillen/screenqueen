#include "core/ProcessRunner.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

QString ProcessRunner::findExecutable(const QString& program)
{
    if (program.isEmpty()) {
        return QString();
    }
    if (program.contains(QLatin1Char('/')) && QFileInfo(program).isExecutable()) {
        return program;
    }
    return QStandardPaths::findExecutable(program);
}

ProcessResult ProcessRunner::run(const QString& program, const QStringList& arguments, int timeoutMilliseconds)
{
    return runInternal(program, arguments, timeoutMilliseconds, nullptr, false);
}

ProcessResult ProcessRunner::runWithStandardInput(const QString& program, const QStringList& arguments,
                                                  const QByteArray& standardInput, int timeoutMilliseconds)
{
    return runInternal(program, arguments, timeoutMilliseconds, &standardInput, false);
}

ProcessResult ProcessRunner::runWithNullStandardInput(const QString& program, const QStringList& arguments,
                                                     int timeoutMilliseconds)
{
    return runInternal(program, arguments, timeoutMilliseconds, nullptr, true);
}

ProcessResult ProcessRunner::runInternal(const QString& program, const QStringList& arguments, int timeoutMilliseconds,
                                         const QByteArray* standardInput, bool useNullStandardInput)
{
    ProcessResult result;
    const QString executable = findExecutable(program);
    if (executable.isEmpty()) {
        result.errorMessage = QStringLiteral("Programa não encontrado: %1").arg(program);
        return result;
    }

    QProcess process;
    process.setProcessChannelMode(QProcess::SeparateChannels);
    if (useNullStandardInput) {
        process.setStandardInputFile(QStringLiteral("/dev/null"));
    }

    process.start(executable, arguments);
    if (!process.waitForStarted(5000)) {
        result.errorMessage = QStringLiteral("Não foi possível iniciar %1: %2").arg(program, process.errorString());
        return result;
    }
    result.started = true;

    if (standardInput != nullptr) {
        if (!standardInput->isEmpty()) {
            process.write(*standardInput);
        }
        process.closeWriteChannel();
    }

    if (timeoutMilliseconds < 0) {
        process.waitForFinished(-1);
    } else {
        process.waitForFinished(timeoutMilliseconds);
    }

    result.standardOutput = process.readAllStandardOutput();
    result.standardError = process.readAllStandardError();

    if (process.state() != QProcess::NotRunning) {
        result.timedOut = true;
        process.kill();
        process.waitForFinished(1000);
        result.errorMessage = QStringLiteral("Tempo limite ao executar %1").arg(program);
        return result;
    }

    result.finished = true;
    result.exitCode = process.exitCode();
    if (process.exitStatus() == QProcess::CrashExit) {
        result.errorMessage = QStringLiteral("%1 terminou de forma inesperada.").arg(program);
    } else if (process.error() != QProcess::UnknownError) {
        result.errorMessage = QStringLiteral("%1: %2").arg(program, process.errorString());
    }

    return result;
}
