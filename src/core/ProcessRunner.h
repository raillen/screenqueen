#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

struct ProcessResult {
    bool started = false;
    bool finished = false;
    bool timedOut = false;
    int exitCode = -1;
    QByteArray standardOutput;
    QByteArray standardError;
    QString errorMessage;

    bool succeeded() const
    {
        return started && finished && !timedOut && exitCode == 0 && errorMessage.isEmpty();
    }
};

class ProcessRunner {
public:
    static QString findExecutable(const QString& program);

    static ProcessResult run(const QString& program, const QStringList& arguments, int timeoutMilliseconds = 30000);
    static ProcessResult runWithStandardInput(const QString& program, const QStringList& arguments,
                                              const QByteArray& standardInput, int timeoutMilliseconds = 30000);
    static ProcessResult runWithNullStandardInput(const QString& program, const QStringList& arguments,
                                                  int timeoutMilliseconds = 30000);

private:
    static ProcessResult runInternal(const QString& program, const QStringList& arguments, int timeoutMilliseconds,
                                     const QByteArray* standardInput, bool useNullStandardInput);
};
