#include "core/ApplicationSettings.h"
#include "core/CaptureService.h"
#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "core/NiriClient.h"
#include "core/NiriConfiguration.h"
#include "core/ProcessRunner.h"
#include "core/ShortcutInstaller.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class CoreTests : public QObject {
    Q_OBJECT

private slots:
    void parsesSlurpRegion();
    void rejectsInvalidSlurpRegion();
    void parsesOutputSelection();
    void formatsTimestampedNames();
    void sanitizesFileNames();
    void findsUniquePaths();
    void validatesSettings();
    void roundTripsSettings();
    void parsesScreenshotPath();
    void validatesShortcuts();
    void detectsShortcutConflicts();
    void appliesAndRemovesShortcutBlock();
    void placesShortcutBlockInsideBinds();
    void rejectsIncompleteShortcutMarkers();
    void buildsAutostartEntry();
    void managesAutostartFile();
    void installsAndRemovesShortcuts();
    void managesSystemDefaultIntegration();
    void rejectsSystemDefaultConflicts();
    void systemDefaultMigratesOldShortcutBlock();
    void savesImagesInMultipleFormats();
    void captureFocusedOrFullScreenHandlesSuccessAndError();
    void rejectsOptionLikeOutputNames();
    void processResultChecksFullSuccess();
    void resolvesSaveDirectoryPaths();
};

void CoreTests::parsesSlurpRegion()
{
    const std::optional<QRect> region = SelectionParsing::parseRegion(QStringLiteral("100,200 300x400"));
    QVERIFY(region.has_value());
    QCOMPARE(region->x(), 100);
    QCOMPARE(region->y(), 200);
    QCOMPARE(region->width(), 300);
    QCOMPARE(region->height(), 400);

    const std::optional<QRect> negative = SelectionParsing::parseRegion(QStringLiteral("-5,-6 10x20"));
    QVERIFY(negative.has_value());
    QCOMPARE(negative->x(), -5);
}

void CoreTests::rejectsInvalidSlurpRegion()
{
    QVERIFY(!SelectionParsing::parseRegion(QStringLiteral("100 200 300 400")).has_value());
    QVERIFY(!SelectionParsing::parseRegion(QStringLiteral("100,200 0x400")).has_value());
    QVERIFY(!SelectionParsing::parseRegion(QString()).has_value());
}

void CoreTests::parsesOutputSelection()
{
    const std::optional<SelectionParsing::OutputSelection> output =
        SelectionParsing::parseOutput(QStringLiteral("HDMI-A-1|0,0 1920x1080"));
    QVERIFY(output.has_value());
    QCOMPARE(output->outputName, QStringLiteral("HDMI-A-1"));
    QCOMPARE(output->geometry, QRect(0, 0, 1920, 1080));

    QVERIFY(!SelectionParsing::parseOutput(QStringLiteral("HDMI-A-1|inválido")).has_value());
}

void CoreTests::formatsTimestampedNames()
{
    const QDateTime moment(QDate(2026, 12, 28), QTime(13, 5, 9));
    const QString name = FileNaming::formatTimestampedName(
        QStringLiteral("ScreenQueen %Y-%m-%d %H-%M-%S"), moment);
    QCOMPARE(name, QStringLiteral("ScreenQueen 2026-12-28 13-05-09"));
}

void CoreTests::sanitizesFileNames()
{
    QCOMPARE(FileNaming::sanitizeBaseName(QStringLiteral("a/b\\c")), QStringLiteral("a-b-c"));
    QCOMPARE(FileNaming::sanitizeBaseName(QStringLiteral("  ")), QStringLiteral("ScreenQueen"));
    QCOMPARE(FileNaming::ensureFileExtension(QStringLiteral("/tmp/foto"), QStringLiteral("jpeg")),
             QStringLiteral("/tmp/foto.jpg"));
    QCOMPARE(FileNaming::ensureFileExtension(QStringLiteral("/tmp/foto.png"), QStringLiteral("jpeg")),
             QStringLiteral("/tmp/foto.png"));
}

void CoreTests::findsUniquePaths()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QDir dir(directory.path());
    QFile first(dir.filePath(QStringLiteral("captura.png")));
    QVERIFY(first.open(QIODevice::WriteOnly));
    first.close();

    const QString unique = FileNaming::uniqueFilePath(dir, QStringLiteral("captura"), QStringLiteral("png"));
    QCOMPARE(unique, dir.filePath(QStringLiteral("captura (2).png")));
}

void CoreTests::validatesSettings()
{
    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.imageFormat = QStringLiteral("webp");
    settings.imageQuality = 900;
    settings.annotationWidth = 0;
    settings.captureDelaySeconds = 500;
    settings.fileNamePattern = QStringLiteral("a/b");
    settings.saveDirectory = QStringLiteral("Pictures/Capturas");
    settings.annotationColor = QColor();
    settings.theme = QStringLiteral("neon");

    settings.validate();

    QCOMPARE(settings.imageFormat, QStringLiteral("webp"));
    QCOMPARE(settings.imageQuality, 100);
    QCOMPARE(settings.annotationWidth, 1);
    QCOMPARE(settings.captureDelaySeconds, 60);
    QCOMPARE(settings.theme, QStringLiteral("dark"));
    QCOMPARE(settings.fileNamePattern, QStringLiteral("a-b"));
    QVERIFY(QDir::isAbsolutePath(settings.saveDirectory));
    QVERIFY(settings.annotationColor.isValid());
}

void CoreTests::roundTripsSettings()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.annotationColor = QColor(QStringLiteral("#123456"));
    settings.openEditorAfterCapture = false;
    settings.captureDelaySeconds = 7;
    settings.regionShortcut = QStringLiteral("Ctrl+Shift+9");

    QString error;
    QVERIFY2(repository.save(settings, &error), qPrintable(error));

    const ApplicationSettings loaded = repository.load(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(loaded.annotationColor.name(), QStringLiteral("#123456"));
    QCOMPARE(loaded.openEditorAfterCapture, false);
    QCOMPARE(loaded.captureDelaySeconds, 7);
    QCOMPARE(loaded.regionShortcut, QStringLiteral("Ctrl+Shift+9"));
}

void CoreTests::parsesScreenshotPath()
{
    const ScreenshotPathSetting configured = NiriConfiguration::parseScreenshotPathFromText(QStringLiteral(
        "screenshot-path \"~/Pictures/Screenshots/Captura %Y-%m-%d.png\" // pasta do niri\n"));
    QVERIFY(configured.found);
    QVERIFY(configured.enabled);
    QVERIFY(configured.path.endsWith(QStringLiteral("Pictures/Screenshots/Captura %Y-%m-%d.png")));
    QVERIFY(configured.path.startsWith(QDir::homePath()));

    const ScreenshotPathSetting disabled = NiriConfiguration::parseScreenshotPathFromText(
        QStringLiteral("screenshot-path null\n"));
    QVERIFY(disabled.found);
    QVERIFY(!disabled.enabled);

    const ScreenshotPathSetting absent = NiriConfiguration::parseScreenshotPathFromText(
        QStringLiteral("prefer-no-csd\n"));
    QVERIFY(!absent.found);
}

void CoreTests::validatesShortcuts()
{
    QVERIFY(NiriConfiguration::validateShortcut(QStringLiteral("Ctrl+Shift+1")));
    QVERIFY(NiriConfiguration::validateShortcut(QStringLiteral("Print")));
    QVERIFY(!NiriConfiguration::validateShortcut(QStringLiteral("Ctrl+")));
    QVERIFY(!NiriConfiguration::validateShortcut(QStringLiteral("Ctrl+Shift+S { spawn")));

    const ShortcutBindings bindings {
        QStringLiteral("Ctrl+Shift+1"),
        QStringLiteral("Ctrl+Shift+W"),
        QStringLiteral("Ctrl+Shift+1"),
        QStringLiteral("Ctrl+Shift+4"),
        QStringLiteral("Ctrl+Shift+0"),
    };
    const QStringList errors = NiriConfiguration::validateShortcutBindings(bindings);
    QVERIFY(!errors.isEmpty());
    QVERIFY(errors.join(QStringLiteral(" ")).contains(QStringLiteral("repetido")));
}

void CoreTests::detectsShortcutConflicts()
{
    const QString configuration = QStringLiteral(
        "Mod+A { spawn \"x\"; }\n"
        "Ctrl+Shift+1 repeat=false { spawn \"capturador\"; }\n");

    const ShortcutBindings bindings {
        QStringLiteral("Ctrl+Shift+1"),
        QString(),
        QString(),
        QString(),
        QString(),
    };
    const QStringList conflicts = NiriConfiguration::findBindConflicts(configuration, bindings);
    QCOMPARE(conflicts.size(), 1);
    QCOMPARE(conflicts.first(), QStringLiteral("Ctrl+Shift+1"));
}

void CoreTests::appliesAndRemovesShortcutBlock()
{
    ShortcutBindings bindings {
        QStringLiteral("Ctrl+Shift+1"),
        QStringLiteral("Ctrl+Shift+W"),
        QStringLiteral("Ctrl+Shift+3"),
        QStringLiteral("Ctrl+Shift+4"),
        QStringLiteral("Ctrl+Shift+0"),
    };
    const QString block = NiriConfiguration::buildShortcutBlock(bindings, QStringLiteral("/tmp/screenqueen"));
    QVERIFY(block.contains(NiriConfiguration::markerStart()));
    QVERIFY(block.contains(NiriConfiguration::markerEnd()));
    QVERIFY(block.contains(QStringLiteral("spawn \"/tmp/screenqueen\"")));
    QVERIFY(block.contains(QStringLiteral("\"window\"")));

    QString configuration = QStringLiteral("binds {\n    Mod+A { spawn \"x\"; }\n}\n");
    QString error;
    QVERIFY2(NiriConfiguration::applyShortcutBlock(configuration, block, &error), qPrintable(error));
    QVERIFY(configuration.contains(NiriConfiguration::markerStart()));
    QCOMPARE(configuration.count(NiriConfiguration::markerStart()), 1);
    const int bindsStart = configuration.indexOf(QStringLiteral("binds {"));
    const int markerStart = configuration.indexOf(NiriConfiguration::markerStart());
    const int bindsEnd = configuration.lastIndexOf(QLatin1Char('}'));
    QVERIFY(markerStart > bindsStart);
    QVERIFY(markerStart < bindsEnd);

    QVERIFY(NiriConfiguration::findBindConflicts(configuration, bindings).isEmpty());

    QVERIFY2(NiriConfiguration::removeShortcutBlock(configuration, &error), qPrintable(error));
    QVERIFY(!configuration.contains(NiriConfiguration::markerStart()));
    QVERIFY(!configuration.contains(NiriConfiguration::markerEnd()));
}

void CoreTests::placesShortcutBlockInsideBinds()
{
    QString configuration = QStringLiteral(
        "input {\n"
        "    keyboard { xkb-layout \"br\"; }\n"
        "}\n"
        "\n"
        "binds {\n"
        "    Print { screenshot; }\n"
        "    Mod+A { spawn \"x\"; }\n"
        "}\n"
        "\n"
        "cursor {\n"
        "    xcursor-theme \"Adwaita\";\n"
        "}\n"
        "\n"
        "// >>> screenqueen shortcuts >>>\n"
        "Ctrl+Shift+1 repeat=false { spawn \"/old/screenqueen\" \"capture\"; }\n"
        "// <<< screenqueen shortcuts <<<\n");

    const ShortcutBindings bindings {
        QStringLiteral("Ctrl+Shift+1"),
        QStringLiteral("Ctrl+Shift+W"),
        QStringLiteral("Ctrl+Shift+3"),
        QStringLiteral("Ctrl+Shift+4"),
        QStringLiteral("Ctrl+Shift+0"),
    };
    const QString block = NiriConfiguration::buildShortcutBlock(bindings, QStringLiteral("/tmp/screenqueen"));
    QVERIFY(!NiriConfiguration::isShortcutBlockInsideBinds(configuration));
    QString error;
    QVERIFY2(NiriConfiguration::applyShortcutBlock(configuration, block, &error), qPrintable(error));
    QVERIFY(NiriConfiguration::isShortcutBlockInsideBinds(configuration));

    QCOMPARE(configuration.count(NiriConfiguration::markerStart()), 1);
    const int bindsStart = configuration.indexOf(QStringLiteral("binds {"));
    const int bindsEnd = configuration.indexOf(QStringLiteral("cursor {"), bindsStart);
    const int markerPosition = configuration.indexOf(NiriConfiguration::markerStart());
    QVERIFY(markerPosition > bindsStart);
    QVERIFY(markerPosition < bindsEnd);
    QVERIFY(configuration.contains(QStringLiteral("Print { screenshot; }")));
    QVERIFY(configuration.contains(QStringLiteral("\"window\"")));

    QVERIFY2(NiriConfiguration::removeShortcutBlock(configuration, &error), qPrintable(error));
    QVERIFY(!configuration.contains(NiriConfiguration::markerStart()));
    QVERIFY(configuration.contains(QStringLiteral("binds {\n")));
    QVERIFY(configuration.contains(QStringLiteral("cursor {\n")));
}

void CoreTests::rejectsIncompleteShortcutMarkers()
{
    QString configuration = NiriConfiguration::markerStart() + QStringLiteral("\n");
    QString error;
    QVERIFY(!NiriConfiguration::applyShortcutBlock(configuration, NiriConfiguration::markerStart(), &error));
    QVERIFY(!error.isEmpty());
}

void CoreTests::buildsAutostartEntry()
{
    const QString entry = DesktopIntegration::buildAutostartEntry(QStringLiteral("/tmp/a b/screenqueen"));
    QVERIFY(entry.contains(QStringLiteral("Exec=\"/tmp/a b/screenqueen\" tray --autostart")));
    QVERIFY(entry.contains(QStringLiteral("X-GNOME-Autostart-enabled=true")));
}

void CoreTests::managesAutostartFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray previous = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", directory.path().toUtf8());

    QString error;
    QVERIFY2(DesktopIntegration::setAutostartEnabled(true, QStringLiteral("/tmp/a b/screenqueen"), &error),
             qPrintable(error));
    const QString path = DesktopIntegration::autostartFilePath();
    QVERIFY(path.startsWith(directory.path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString entry = QString::fromUtf8(file.readAll());
    QVERIFY(entry.contains(QStringLiteral("Exec=\"/tmp/a b/screenqueen\" tray --autostart")));
    file.close();

    QVERIFY2(DesktopIntegration::setAutostartEnabled(false, QStringLiteral("/tmp/a b/screenqueen"), &error),
             qPrintable(error));
    QVERIFY(!QFile::exists(path));

    if (previous.isEmpty()) {
        qunsetenv("XDG_CONFIG_HOME");
    } else {
        qputenv("XDG_CONFIG_HOME", previous);
    }
}

void CoreTests::installsAndRemovesShortcuts()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = directory.filePath(QStringLiteral("config.kdl"));
    QFile config(configPath);
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write("binds {\n    Mod+A { spawn \"x\"; }\n}\n");
    config.close();

    const QString fakeBinDirectory = directory.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(fakeBinDirectory));
    const QString fakeNiri = fakeBinDirectory + QStringLiteral("/niri");
    QFile fake(fakeNiri);
    QVERIFY(fake.open(QIODevice::WriteOnly));
    fake.write("#!/bin/sh\nexit 0\n");
    fake.close();
    QVERIFY(fake.setPermissions(fake.permissions() | QFileDevice::ExeOwner));

    const QByteArray previousPath = qgetenv("PATH");
    qputenv("PATH", fakeBinDirectory.toUtf8() + ':' + previousPath);

    ShortcutBindings bindings {
        QStringLiteral("Ctrl+Shift+1"),
        QStringLiteral("Ctrl+Shift+W"),
        QStringLiteral("Ctrl+Shift+3"),
        QStringLiteral("Ctrl+Shift+4"),
        QStringLiteral("Ctrl+Shift+0"),
    };
    const ShortcutInstallResult installResult = ShortcutInstaller::install(
        bindings, QStringLiteral("/tmp/screenqueen"), configPath);
    QVERIFY2(installResult.success, qPrintable(installResult.message));
    QVERIFY(!installResult.backupPath.isEmpty());
    QVERIFY(QFile::exists(installResult.backupPath));

    QFile updated(configPath);
    QVERIFY(updated.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(updated.readAll());
    updated.close();
    QVERIFY(NiriConfiguration::hasShortcutBlock(text));

    const ShortcutInstallResult removeResult = ShortcutInstaller::remove(configPath);
    QVERIFY2(removeResult.success, qPrintable(removeResult.message));

    QFile removed(configPath);
    QVERIFY(removed.open(QIODevice::ReadOnly));
    const QString removedText = QString::fromUtf8(removed.readAll());
    removed.close();
    QVERIFY(!NiriConfiguration::hasShortcutBlock(removedText));

    if (previousPath.isEmpty()) {
        qunsetenv("PATH");
    } else {
        qputenv("PATH", previousPath);
    }
}

void CoreTests::managesSystemDefaultIntegration()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString configPath = directory.filePath(QStringLiteral("config.kdl"));
    const QString originalConfiguration = QStringLiteral(
        "binds {\n"
        "    Print { screenshot; }\n"
        "    Ctrl+Print { screenshot-screen; }\n"
        "    Alt+Print { screenshot-window; }\n"
        "}\n");
    QFile config(configPath);
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write(originalConfiguration.toUtf8());
    config.close();

    const QString fakeBinDirectory = directory.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(fakeBinDirectory));
    const QString fakeNiri = fakeBinDirectory + QStringLiteral("/niri");
    QFile fake(fakeNiri);
    QVERIFY(fake.open(QIODevice::WriteOnly));
    fake.write("#!/bin/sh\nexit 0\n");
    fake.close();
    QVERIFY(fake.setPermissions(fake.permissions() | QFileDevice::ExeOwner));

    const QByteArray previousPath = qgetenv("PATH");
    qputenv("PATH", fakeBinDirectory.toUtf8() + ':' + previousPath);

    const ShortcutInstallResult enable = ShortcutInstaller::installSystemDefault(
        QStringLiteral("/tmp/screenqueen"), configPath);
    QVERIFY2(enable.success, qPrintable(enable.message));
    QVERIFY(!enable.backupPath.isEmpty());

    QString text;
    {
        QFile updated(configPath);
        QVERIFY(updated.open(QIODevice::ReadOnly));
        text = QString::fromUtf8(updated.readAll());
    }
    QVERIFY(NiriConfiguration::hasSystemDefaultBlock(text));
    QVERIFY(text.contains(NiriConfiguration::disabledScreenshotPrefix() + QStringLiteral("Print { screenshot; }")));
    QVERIFY(text.contains(QStringLiteral("Print repeat=false { spawn \"/tmp/screenqueen\"")));
    QVERIFY(ShortcutInstaller::isSystemDefaultInstalled(configPath));

    const ShortcutInstallResult disable = ShortcutInstaller::removeSystemDefault(configPath);
    QVERIFY2(disable.success, qPrintable(disable.message));
    QVERIFY(!disable.backupPath.isEmpty());
    {
        QFile restored(configPath);
        QVERIFY(restored.open(QIODevice::ReadOnly));
        text = QString::fromUtf8(restored.readAll());
    }
    QVERIFY(!NiriConfiguration::hasSystemDefaultBlock(text));
    QVERIFY(!text.contains(NiriConfiguration::disabledScreenshotPrefix()));
    QVERIFY(text.contains(QStringLiteral("Print { screenshot; }")));
    QVERIFY(text.contains(QStringLiteral("Ctrl+Print { screenshot-screen; }")));
    QVERIFY(text.contains(QStringLiteral("Alt+Print { screenshot-window; }")));

    if (previousPath.isEmpty()) {
        qunsetenv("PATH");
    } else {
        qputenv("PATH", previousPath);
    }
}

void CoreTests::rejectsSystemDefaultConflicts()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = directory.filePath(QStringLiteral("config.kdl"));
    QFile config(configPath);
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write("binds {\n    Print { spawn \"outro-capturador\"; }\n}\n");
    config.close();

    const ShortcutInstallResult result = ShortcutInstaller::installSystemDefault(
        QStringLiteral("/tmp/screenqueen"), configPath);
    QVERIFY(!result.success);
    QVERIFY(result.conflicts.contains(QStringLiteral("Print")));
    QVERIFY(!result.message.isEmpty());

    QFile original(configPath);
    QVERIFY(original.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(original.readAll());
    original.close();
    QVERIFY(!text.contains(NiriConfiguration::systemMarkerStart()));
}

void CoreTests::systemDefaultMigratesOldShortcutBlock()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = directory.filePath(QStringLiteral("config.kdl"));
    QString configuration = QStringLiteral(
        "binds {\n"
        "    Print { screenshot; }\n"
        "    Ctrl+Print { screenshot-screen; }\n"
        "    Alt+Print { screenshot-window; }\n"
        "}\n"
        "\n"
        "cursor {\n"
        "    xcursor-theme \"Adwaita\";\n"
        "}\n"
        "\n"
        "// >>> screenqueen shortcuts >>>\n"
        "Ctrl+Shift+1 repeat=false { spawn \"/old/screenqueen\" \"capture\"; }\n"
        "// <<< screenqueen shortcuts <<<\n");
    QFile config(configPath);
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write(configuration.toUtf8());
    config.close();

    const QString fakeBinDirectory = directory.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(fakeBinDirectory));
    const QString fakeNiri = fakeBinDirectory + QStringLiteral("/niri");
    QFile fake(fakeNiri);
    QVERIFY(fake.open(QIODevice::WriteOnly));
    fake.write("#!/bin/sh\nexit 0\n");
    fake.close();
    QVERIFY(fake.setPermissions(fake.permissions() | QFileDevice::ExeOwner));

    const QByteArray previousPath = qgetenv("PATH");
    qputenv("PATH", fakeBinDirectory.toUtf8() + ':' + previousPath);

    const ShortcutInstallResult result = ShortcutInstaller::installSystemDefault(
        QStringLiteral("/tmp/screenqueen"), configPath);
    QVERIFY2(result.success, qPrintable(result.message));

    QFile updated(configPath);
    QVERIFY(updated.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(updated.readAll());
    updated.close();
    QVERIFY(NiriConfiguration::hasSystemDefaultBlock(text));
    QVERIFY(NiriConfiguration::hasShortcutBlock(text));
    QVERIFY(NiriConfiguration::isShortcutBlockInsideBinds(text));
    QVERIFY(text.contains(QStringLiteral("Ctrl+Shift+1 repeat=false")));

    if (previousPath.isEmpty()) {
        qunsetenv("PATH");
    } else {
        qputenv("PATH", previousPath);
    }
}

void CoreTests::savesImagesInMultipleFormats()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.imageQuality = 88;

    QString error;
    QString savedPath;
    QVERIFY(!ImageFileWriter::saveImage(QImage(), directory.filePath(QStringLiteral("empty.png")),
                                        settings, &savedPath, &error));
    QVERIFY(!error.isEmpty());

    QImage image(32, 24, QImage::Format_ARGB32);
    image.fill(QColor(QStringLiteral("#3b82f6")));

    // Reject empty path and unsupported explicit extensions without overwriting existing file
    error.clear();
    QVERIFY(!ImageFileWriter::saveImage(image, QStringLiteral("   "), settings, &savedPath, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!ImageFileWriter::saveImage(image, directory.path() + QLatin1Char('/'), settings, &savedPath, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!ImageFileWriter::saveImage(image, directory.path(), settings, &savedPath, &error));
    QVERIFY(!error.isEmpty());

    const QString existingBmp = directory.filePath(QStringLiteral("keep.bmp"));
    {
        QFile file(existingBmp);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("original");
    }
    error.clear();
    QVERIFY(!ImageFileWriter::saveImage(image, existingBmp, settings, &savedPath, &error));
    QVERIFY(!error.isEmpty());
    {
        QFile file(existingBmp);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("original"));
    }

    for (const QString& extension : {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("webp")}) {
        settings.imageFormat = extension == QStringLiteral("jpg") ? QStringLiteral("jpeg") : extension;
        const QString target = directory.filePath(QStringLiteral("sub/out.") + extension);
        error.clear();
        savedPath.clear();
        QVERIFY2(ImageFileWriter::saveImage(image, target, settings, &savedPath, &error), qPrintable(error));
        QCOMPARE(savedPath, target);
        QVERIFY(QFile::exists(savedPath));
        const QImage loaded(savedPath);
        QVERIFY(!loaded.isNull());
        QCOMPARE(loaded.size(), QSize(32, 24));
    }

    // Transparent pixels must composite onto white when exported as JPEG
    QImage transparentImage(16, 16, QImage::Format_ARGB32);
    transparentImage.fill(Qt::transparent);
    settings.imageFormat = QStringLiteral("jpeg");
    const QString jpegPath = directory.filePath(QStringLiteral("transparent.jpg"));
    QVERIFY2(ImageFileWriter::saveImage(transparentImage, jpegPath, settings, &savedPath, &error),
             qPrintable(error));
    const QImage jpegLoaded(jpegPath);
    QVERIFY(jpegLoaded.pixelColor(4, 4).red() > 245);
    QVERIFY(jpegLoaded.pixelColor(4, 4).green() > 245);
    QVERIFY(jpegLoaded.pixelColor(4, 4).blue() > 245);
}

void CoreTests::captureFocusedOrFullScreenHandlesSuccessAndError()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString fakeBin = directory.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(fakeBin));

    // Create a minimal valid 1x1 PNG so fake grim produces a readable image
    QImage pixel(4, 4, QImage::Format_ARGB32);
    pixel.fill(Qt::red);
    const QString fixturePng = directory.filePath(QStringLiteral("fixture.png"));
    QVERIFY(pixel.save(fixturePng, "PNG"));

    const QString grimArgsLog = directory.filePath(QStringLiteral("grim.args"));
    const QString fakeGrim = fakeBin + QStringLiteral("/grim");
    {
        QFile file(fakeGrim);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QStringLiteral("#!/bin/sh\necho \"$@\" > \"%1\"\nout=\"\"\nfor arg in \"$@\"; do out=\"$arg\"; done\ncp \"%2\" \"$out\"\n")
                       .arg(grimArgsLog, fixturePng)
                       .toUtf8());
        QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
    }

    const QString fakeNiri = fakeBin + QStringLiteral("/niri");
    {
        QFile file(fakeNiri);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#!/bin/sh\necho '{\"name\":\"HDMI-A-1\"}'\n");
        QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
    }

    const QByteArray previousPath = qgetenv("PATH");
    qputenv("PATH", fakeBin.toUtf8() + ':' + previousPath);

    NiriClient workingNiri(fakeNiri);
    CaptureService workingService(&workingNiri);
    const CaptureOutcome ok = workingService.captureFocusedOrFullScreen(false);
    QVERIFY2(ok.success, qPrintable(ok.message));
    QCOMPARE(ok.image.size(), QSize(4, 4));
    {
        QFile log(grimArgsLog);
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(log.readAll()).contains(QStringLiteral("-o HDMI-A-1")));
    }

    // Failing niri must surface error instead of silently falling back to full multi-monitor capture
    {
        QFile file(fakeNiri);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("#!/bin/sh\necho 'ipc error' >&2\nexit 1\n");
        QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));
    }
    const CaptureOutcome failed = workingService.captureFocusedOrFullScreen(false);
    QVERIFY(!failed.success);
    QVERIFY(failed.message.contains(QStringLiteral("ipc error")));

    if (previousPath.isEmpty()) {
        qunsetenv("PATH");
    } else {
        qputenv("PATH", previousPath);
    }
}

void CoreTests::rejectsOptionLikeOutputNames()
{
    CaptureService service(nullptr);
    CaptureOptions monitorOptions;
    monitorOptions.mode = CaptureMode::Monitor;
    monitorOptions.outputName = QStringLiteral("-g");
    const CaptureOutcome monitorResult = service.capture(monitorOptions);
    QVERIFY(!monitorResult.success);
    QVERIFY(monitorResult.message.contains(QStringLiteral("inválido")));

    CaptureOptions screenOptions;
    screenOptions.mode = CaptureMode::Screen;
    screenOptions.outputName = QStringLiteral("--help");
    const CaptureOutcome screenResult = service.capture(screenOptions);
    QVERIFY(!screenResult.success);
    QVERIFY(screenResult.message.contains(QStringLiteral("inválido")));
}

void CoreTests::processResultChecksFullSuccess()
{
    ProcessResult ok {true, true, false, 0, {}, {}, {}};
    QVERIFY(ok.succeeded());
    ProcessResult crashed {true, true, false, 0, {}, {}, QStringLiteral("crashed")};
    QVERIFY(!crashed.succeeded());
    ProcessResult timedOut {true, false, true, 0, {}, {}, QStringLiteral("timeout")};
    QVERIFY(!timedOut.succeeded());
    ProcessResult nonZero {true, true, false, 1, {}, {}, {}};
    QVERIFY(!nonZero.succeeded());

    // Real crashing child process (SIGKILL) must not be reported as succeeded()
    const ProcessResult realCrash = ProcessRunner::run(
        QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("kill -KILL $$")}, 5000);
    QVERIFY(realCrash.started);
    QVERIFY(realCrash.finished);
    QVERIFY(!realCrash.succeeded());
}

void CoreTests::resolvesSaveDirectoryPaths()
{
    QCOMPARE(ApplicationSettings::resolveSaveDirectory(QString()), FileNaming::defaultSaveDirectory());
    QCOMPARE(ApplicationSettings::resolveSaveDirectory(QStringLiteral("   ")), FileNaming::defaultSaveDirectory());
    QCOMPARE(ApplicationSettings::resolveSaveDirectory(QStringLiteral("Pictures/ScreenQueenTest")),
             QDir::cleanPath(QDir::homePath() + QStringLiteral("/Pictures/ScreenQueenTest")));
    QCOMPARE(ApplicationSettings::resolveSaveDirectory(QStringLiteral("~/Capturas")),
             QDir::cleanPath(QDir::homePath() + QStringLiteral("/Capturas")));
    QCOMPARE(ApplicationSettings::resolveSaveDirectory(QStringLiteral("/tmp/screenqueen-abs")),
             QStringLiteral("/tmp/screenqueen-abs"));
    const QString relativeSuggested = FileNaming::suggestedFilePath(
        QStringLiteral("Pictures/ScreenQueenTest"), QStringLiteral("shot"), QStringLiteral("png"));
    QVERIFY(relativeSuggested.startsWith(QDir::cleanPath(QDir::homePath() + QStringLiteral("/Pictures/ScreenQueenTest")) + QLatin1Char('/')));
}

QTEST_GUILESS_MAIN(CoreTests)
#include "test_core.moc"
