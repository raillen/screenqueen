#include "core/ApplicationSettings.h"
#include "core/CaptureService.h"
#include "core/CompositorClient.h"
#include "core/DesktopEnvironment.h"
#include "core/PlatformCapture.h"
#include "core/PlatformShortcuts.h"
#include "core/DesktopIntegration.h"
#include "core/FileNaming.h"
#include "core/ImageFileWriter.h"
#include "core/I18n.h"
#include "core/ImageStyling.h"
#include "core/ScrollStitcher.h"
#include "core/ScrollCaptureSession.h"
#include "core/I18n.h"
#include "core/ImageStyling.h"
#include "core/ScrollCaptureSession.h"
#include "core/ScrollStitcher.h"
#include "core/NiriClient.h"
#include "core/NiriConfiguration.h"
#include "core/ProcessRunner.h"
#include "core/ShortcutInstaller.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

class CoreTests : public QObject {
    Q_OBJECT

private slots:
    void parsesYamlCatalogsAndSwitchesLanguage();
    void stitchesScrollingFramesWithoutDuplicates();
    void scrollSessionStopsAfterScrollEnds();
    void appliesColorAdjustmentsAndAestheticPresets();
    void savesAndLoadsCustomAestheticPresets();
    void parsesSlurpRegion();
    void rejectsInvalidSlurpRegion();
    void parsesOutputSelection();
    void formatsTimestampedNames();
    void sanitizesFileNames();
    void findsUniquePaths();
    void validatesSettings();
    void yamlCatalogsParseAndTranslateEnglishAndPortuguese();
    void scrollStitcherRemovesOverlapAndDetectsBottom();
    void scrollSessionStopsWhenScrollingFinishes();
    void aestheticPresetsAndColorAdjustmentsWork();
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
    void detectsDesktopKindAndBackendWithoutChangingNiri();
    void parsesHyprlandAndSwaySessionJson();
    void buildsAndAppliesSwayHyprlandAndGnomeShortcuts();
    void installsAndRemovesShortcutsInSwayAndHyprlandConfigs();
    void routesShortcutInstallerOnlyInNonNiri();
    void cropsImagesAndBuildsPortalRequestPaths();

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

void CoreTests::yamlCatalogsParseAndTranslateEnglishAndPortuguese()
{
    I18n::initialize();
    QVERIFY(I18n::availableLanguages().contains(QStringLiteral("pt_BR")));
    QVERIFY(I18n::availableLanguages().contains(QStringLiteral("en_US")));

    // Custom YAML parser handles comments, quotes, \n escapes and nested blocks
    QString error;
    const auto custom = I18n::parseYamlDictionary(QStringLiteral(
        "# comentário\nroot:\n  hello: \"Olá \\\"mundo\\\"\\nlinha2\"\n  other: 'it''s ok' # nota\n"), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(custom.value(QStringLiteral("root.hello")), QStringLiteral("Olá \"mundo\"\nlinha2"));
    QCOMPARE(custom.value(QStringLiteral("root.other")), QStringLiteral("it's ok"));

    QVERIFY(I18n::setLanguage(QStringLiteral("en_US")));
    QCOMPARE(I18n::text("nav.general"), QStringLiteral("General"));
    QCOMPARE(I18n::text("capture.edit"), QStringLiteral("Edit"));
    QVERIFY(I18n::setLanguage(QStringLiteral("pt_BR")));
    QCOMPARE(I18n::text("nav.general"), QStringLiteral("Geral"));
    QCOMPARE(I18n::text("capture.edit"), QStringLiteral("Editar"));
    // Unknown token falls back to itself instead of crashing
    QCOMPARE(I18n::text("nonexistent.token"), QStringLiteral("nonexistent.token"));

    // Verify settings round-trip of language
    ApplicationSettings s = ApplicationSettings::createDefault();
    s.language = QStringLiteral("en_US");
    s.validate();
    QCOMPARE(ApplicationSettings::fromJson(s.toJson()).language, QStringLiteral("en_US"));
}

void CoreTests::scrollStitcherRemovesOverlapAndDetectsBottom()
{
    // Build a synthetic long page 200x600 with distinct colored rows per 40px band
    QImage fullPage(200, 600, QImage::Format_RGB32);
    for (int y = 0; y < fullPage.height(); ++y) {
        for (int x = 0; x < fullPage.width(); ++x) {
            const int band = y / 40;
            fullPage.setPixelColor(x, y, QColor((band * 37) % 255, (band * 73) % 255, (band * 19) % 255));
        }
    }
    const QRect region(0, 0, 200, 200);
    QImage acc = fullPage.copy(0, 0, 200, 200);

    // Scroll contínuo de 120px por passo: overlap de 80px a cada passo até o fim (y=400)
    for (int topY = 120; topY <= 360; topY += 120) {
        const QImage frame = fullPage.copy(0, topY, 200, 200);
        QVERIFY(ScrollStitcher::appendStitched(frame, &acc));
    }
    // Passo final menor (40px até y=400) para fechar exatamente em 600px
    const QImage frameBottom = fullPage.copy(0, 400, 200, 200);
    QVERIFY(ScrollStitcher::appendStitched(frameBottom, &acc));
    QCOMPARE(acc.height(), 600);

    // Extra identical frame at bottom -> reachedBottom = true, height unchanged
    QImage accAfter = acc.copy();
    QVERIFY(ScrollStitcher::appendStitched(fullPage.copy(0, 400, 200, 200), &accAfter));
    QCOMPARE(accAfter.height(), 600);

    // Pixel-by-pixel fidelity check on the stitched image
    bool identical = (acc.size() == fullPage.size());
    for (int y = 0; identical && y < fullPage.height(); y += 7) {
        for (int x = 0; x < fullPage.width(); x += 9) {
            if (acc.pixelColor(x, y) != fullPage.pixelColor(x, y)) {
                identical = false;
                break;
            }
        }
    }
    QVERIFY(identical);
}

void CoreTests::scrollSessionStopsWhenScrollingFinishes()
{
    QImage page(120, 500, QImage::Format_RGB32);
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) {
            page.setPixelColor(x, y, QColor((y * 3) % 251, (y * 7) % 241, 100));
        }
    }

    ScrollCaptureOptions opts;
    opts.region = QRect(0, 0, 120, 120);
    opts.pollIntervalMs = 10;
    opts.settleStableSamples = 2;
    opts.idleAfterMovementMs = 50;
    opts.initialScrollTimeoutMs = 100;
    opts.maxDurationMs = 1000;
    ScrollCaptureSession session(opts);

    // Script of simulated screen positions: idle -> scroll -> idle at bottom -> stays
    QList<int> offsets = {0, 0, 40, 90, 150, 210, 260, 300, 330, 350, 360, 360};
    QList<int> script = offsets;
    // Repeat the tail so after reaching bottom (380) all subsequent frames stay at bottom
    for (int i = 0; i < 40; ++i) script.append(360);

    int step = 0;
    qint64 fakeMs = 0;
    QImage lastGrabbed;
    QImage result = session.run(
        [&]() {
            const int off = script.at(std::min(step, static_cast<int>(script.size()) - 1));
            lastGrabbed = page.copy(0, std::min(off, 380), 120, 120);
            return lastGrabbed;
        },
        [&]() {
            ++step;
            fakeMs += 10;
        },
        [&]() { return fakeMs; });
    QVERIFY(!result.isNull());
    QVERIFY(result.height() > 120);
    // Must have stopped well before maxIterations (didn't spin forever)
    QVERIFY(step < 120);
}

void CoreTests::aestheticPresetsAndColorAdjustmentsWork()
{
    QImage sample(160, 100, QImage::Format_ARGB32);
    sample.fill(QColor("#808080"));

    ColorAdjustment adj;
    adj.exposure = 0.5; // brighter
    adj.saturation = -1.0; // grayscale
    QVERIFY(!adj.isIdentity());
    const QImage adjusted = applyColorAdjustment(sample, adj);
    QCOMPARE(adjusted.size(), sample.size());
    QVERIFY(qRed(adjusted.pixel(50, 50)) > qRed(sample.pixel(50, 50)));
    const ColorAdjustment rt = ColorAdjustment::fromJson(adj.toJson());
    QCOMPARE(rt.exposure, adj.exposure);
    QCOMPARE(rt.saturation, adj.saturation);

    const QVector<AestheticPreset> builtins = AestheticRenderer::builtInPresets();
    QVERIFY(builtins.size() >= 5);
    const AestheticPreset ocean = builtins.at(2);
    const QImage styled = AestheticRenderer::applyPreset(sample, ocean);
    QVERIFY(styled.width() > sample.width() + 100);
    QVERIFY(styled.height() > sample.height() + 100);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AestheticPreset custom = ocean;
    custom.id = QStringLiteral("my-custom");
    custom.name = QStringLiteral("Meu Preset");
    QVector<AestheticPreset> list{custom};
    QString error;
    QVERIFY(AestheticRenderer::saveUserPresets(list, dir.path(), &error));
    const auto loaded = AestheticRenderer::loadUserPresets(dir.path());
    QCOMPARE(loaded.size(), 1);
    QCOMPARE(loaded.first().name, QStringLiteral("Meu Preset"));
    QVERIFY(AestheticRenderer::removeUserPreset(QStringLiteral("my-custom"), dir.path(), &error));
    QVERIFY(AestheticRenderer::loadUserPresets(dir.path()).isEmpty());

    // Mode names for scrolling and freeze + shortcut block contains freeze binding
    QCOMPARE(captureModeName(CaptureMode::Scrolling), QStringLiteral("scroll"));
    QCOMPARE(captureModeName(CaptureMode::Freeze), QStringLiteral("freeze"));
    QVERIFY(captureModeFromName(QStringLiteral("scroll")).value() == CaptureMode::Scrolling);
    QVERIFY(captureModeFromName(QStringLiteral("freeze")).value() == CaptureMode::Freeze);

    ShortcutBindings sb{"Ctrl+1", "Ctrl+2", "Ctrl+3", "Ctrl+4", "Ctrl+0", "F9"};
    const QString block = NiriConfiguration::buildShortcutBlock(sb, QStringLiteral("/tmp/screenqueen"));
    QVERIFY(block.contains(QStringLiteral("F9")));
    QVERIFY(block.contains(QStringLiteral("freeze")));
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
        QString(),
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
        QString(),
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
        QString(),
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
        QString(),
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


namespace {

QImage makeSyntheticDocumentPage(int width, int height, int verticalOffset)
{
    QImage full(width, height + 2000, QImage::Format_RGB32);
    full.fill(QColor("#f8fafc"));
    QPainter painter(&full);
    painter.setPen(Qt::NoPen);
    for (int y = 0; y < full.height(); y += 32) {
        const int shade = 40 + ((y / 32) * 37 % 180);
        painter.setBrush(QColor(shade, (shade * 2) % 255, 180));
        painter.drawRect(QRect(16, y + 4, width - 48, 12));
        painter.setBrush(QColor(60, 70, 90));
        painter.drawRect(QRect(16, y + 20, (y * 13) % (width - 80), 3));
    }
    painter.end();
    return full.copy(0, verticalOffset, width, height);
}

} // namespace

void CoreTests::parsesYamlCatalogsAndSwitchesLanguage()
{
    I18n::initialize(QStringLiteral("pt_BR"));
    QVERIFY(I18n::availableLanguages().contains(QStringLiteral("pt_BR")));
    QVERIFY(I18n::availableLanguages().contains(QStringLiteral("en_US")));
    QCOMPARE(I18n::text("capture.edit"), QStringLiteral("Editar"));
    QCOMPARE(I18n::text("common.save"), QStringLiteral("Salvar"));

    QVERIFY(I18n::setLanguage(QStringLiteral("en_US")));
    QCOMPARE(I18n::text("capture.edit"), QStringLiteral("Edit"));
    QCOMPARE(I18n::text("common.save"), QStringLiteral("Save"));
    QCOMPARE(I18n::text("nav.saveExport"), QStringLiteral("Save & Export"));
    QVERIFY(I18n::text("nav.general") != QStringLiteral("nav.general"));
    QCOMPARE(I18n::text("missing.token.example"), QStringLiteral("missing.token.example"));

    QString err;
    const auto dict = I18n::parseYamlDictionary(QStringLiteral("root:\n  a: \"Line1\\nLine2\"\n  b: 'it''s ok' # comment\n  c: plain text\n"), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(dict.value(QStringLiteral("root.a")), QStringLiteral("Line1\nLine2"));
    QCOMPARE(dict.value(QStringLiteral("root.b")), QStringLiteral("it's ok"));
    QCOMPARE(dict.value(QStringLiteral("root.c")), QStringLiteral("plain text"));

    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.language = QStringLiteral("en_US");
    settings.freezeShortcut = QStringLiteral("Ctrl+F9");
    settings.validate();
    const ApplicationSettings restored = ApplicationSettings::fromJson(settings.toJson());
    QCOMPARE(restored.language, QStringLiteral("en_US"));
    QCOMPARE(restored.freezeShortcut, QStringLiteral("Ctrl+F9"));

    I18n::setLanguage(QStringLiteral("pt_BR"));
}

void CoreTests::stitchesScrollingFramesWithoutDuplicates()
{
    QImage acc = makeSyntheticDocumentPage(400, 200, 0);
    QImage next1 = makeSyntheticDocumentPage(400, 200, 120);
    const ScrollStitcher::StitchMatch m1 = ScrollStitcher::matchOverlap(acc, next1);
    QVERIFY2(m1.overlapPixels >= 72 && m1.overlapPixels <= 88,
             qPrintable(QStringLiteral("Unexpected overlap: %1 (score %2)").arg(m1.overlapPixels).arg(m1.score)));

    QVERIFY(ScrollStitcher::appendStitched(next1, &acc));
    QCOMPARE(acc.height(), 200 + 120);

    QImage accBeforeDup = acc.copy();
    const QImage lastFrame = makeSyntheticDocumentPage(400, 200, 0 + 120);
    QVERIFY(ScrollStitcher::appendStitched(lastFrame, &acc));
    QCOMPARE(acc.height(), accBeforeDup.height());

    QImage wrongWidth(320, 100, QImage::Format_RGB32);
    wrongWidth.fill(Qt::white);
    QString err;
    QVERIFY(!ScrollStitcher::appendStitched(wrongWidth, &acc, &err));
    QVERIFY(!err.isEmpty());
}

void CoreTests::scrollSessionStopsAfterScrollEnds()
{
    ScrollCaptureOptions opts;
    opts.region = QRect(0, 0, 400, 200);
    opts.pollIntervalMs = 50;
    opts.settleStableSamples = 2;
    opts.idleAfterMovementMs = 600;
    opts.maxDurationMs = 15000;
    ScrollCaptureSession session(opts);

    int offset = 0;
    int sampleIndex = 0;
    qint64 logicalClock = 0;
    auto grabber = [&]() {
        return makeSyntheticDocumentPage(400, 200, offset);
    };
    auto betweenTicks = [&]() {
        logicalClock += 50;
        ++sampleIndex;
        if (sampleIndex < 40 && sampleIndex % 4 == 0) {
            offset += 40;
        }
    };
    const QImage result = session.run(grabber, betweenTicks, [&]() { return logicalClock; });
    QVERIFY2(!result.isNull(), "Scrolling capture must produce an image");
    QVERIFY2(result.height() > 350, qPrintable(QStringLiteral("Expected stitched height > 350, got %1").arg(result.height())));
    QVERIFY(result.height() < 4000);
}

void CoreTests::appliesColorAdjustmentsAndAestheticPresets()
{
    QImage gray(80, 60, QImage::Format_ARGB32);
    gray.fill(QColor(128, 128, 128));

    ColorAdjustment bright;
    bright.exposure = 0.8;
    const QImage brighter = applyColorAdjustment(gray, bright);
    QVERIFY(qRed(brighter.pixel(40, 30)) > 170);

    ColorAdjustment mono;
    mono.saturation = -1.0;
    QImage colored(40, 40, QImage::Format_ARGB32);
    colored.fill(QColor(220, 40, 40));
    const QImage bw = applyColorAdjustment(colored, mono);
    QVERIFY(qAbs(qRed(bw.pixel(10, 10)) - qBlue(bw.pixel(10, 10))) <= 2);

    QCOMPARE(ColorAdjustment::fromJson(bright.toJson()).exposure, bright.exposure);

    const QVector<AestheticPreset> builtins = AestheticRenderer::builtInPresets();
    QVERIFY(builtins.size() >= 5);
    QImage sample(300, 200, QImage::Format_ARGB32);
    sample.fill(Qt::white);
    for (const AestheticPreset& preset : builtins) {
        const QImage out = AestheticRenderer::applyPreset(sample, preset);
        QVERIFY(!out.isNull());
        if (preset.padding > 0) {
            QVERIFY(out.width() > sample.width() && out.height() > sample.height());
        }
    }
}

void CoreTests::savesAndLoadsCustomAestheticPresets()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVector<AestheticPreset> presets;
    AestheticPreset custom;
    custom.id = QStringLiteral("custom-test-1");
    custom.name = QStringLiteral("Meu preset roxo");
    custom.padding = 90;
    custom.cornerRadius = 24;
    custom.backgroundTop = QColor("#7c3aed");
    custom.backgroundBottom = QColor("#1e1b4b");
    presets.append(custom);

    QString err;
    QVERIFY2(AestheticRenderer::saveUserPresets(presets, dir.path(), &err), qPrintable(err));
    const QVector<AestheticPreset> loaded = AestheticRenderer::loadUserPresets(dir.path());
    QCOMPARE(loaded.size(), 1);
    QCOMPARE(loaded.first().name, QStringLiteral("Meu preset roxo"));
    QCOMPARE(loaded.first().padding, 90);
    QCOMPARE(loaded.first().cornerRadius, 24);

    QVERIFY(AestheticRenderer::removeUserPreset(QStringLiteral("custom-test-1"), dir.path(), &err));
    QVERIFY(AestheticRenderer::loadUserPresets(dir.path()).isEmpty());
}


void CoreTests::detectsDesktopKindAndBackendWithoutChangingNiri()
{
    QProcessEnvironment env;
    env.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("niri"));
    env.insert(QStringLiteral("WAYLAND_DISPLAY"), QStringLiteral("wayland-1"));
    env.insert(QStringLiteral("NIRI_SOCKET"), QStringLiteral("/run/user/1000/niri.wayland-1.sock"));
    QCOMPARE(DesktopEnvironment::detectKind(env, QStringLiteral("linux")), DesktopKind::Niri);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(env, QStringLiteral("linux")), CaptureBackendKind::WlrGrim);
    QCOMPARE(DesktopEnvironment::shortcutDesktopFor(DesktopKind::Niri), ShortcutDesktopKind::Niri);
    QVERIFY(DesktopEnvironment::prefersWlCopy(env, QStringLiteral("linux")));

    // Even if X11 DISPLAY leaks from XWayland, niri must stay on WlrGrim.
    env.insert(QStringLiteral("DISPLAY"), QStringLiteral(":0"));
    env.insert(QStringLiteral("XDG_SESSION_TYPE"), QStringLiteral("wayland"));
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(env, QStringLiteral("linux")), CaptureBackendKind::WlrGrim);

    QProcessEnvironment gnome;
    gnome.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("ubuntu:GNOME"));
    gnome.insert(QStringLiteral("WAYLAND_DISPLAY"), QStringLiteral("wayland-0"));
    gnome.insert(QStringLiteral("XDG_SESSION_TYPE"), QStringLiteral("wayland"));
    QCOMPARE(DesktopEnvironment::detectKind(gnome, QStringLiteral("linux")), DesktopKind::Gnome);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(gnome, QStringLiteral("linux")), CaptureBackendKind::XdgPortal);
    QCOMPARE(DesktopEnvironment::shortcutDesktopFor(DesktopKind::Gnome), ShortcutDesktopKind::Gnome);

    gnome.insert(QStringLiteral("XDG_SESSION_TYPE"), QStringLiteral("x11"));
    gnome.remove(QStringLiteral("WAYLAND_DISPLAY"));
    gnome.insert(QStringLiteral("DISPLAY"), QStringLiteral(":1"));
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(gnome, QStringLiteral("linux")), CaptureBackendKind::X11);

    QProcessEnvironment hypr;
    hypr.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("Hyprland"));
    hypr.insert(QStringLiteral("HYPRLAND_INSTANCE_SIGNATURE"), QStringLiteral("abc123"));
    QCOMPARE(DesktopEnvironment::detectKind(hypr, QStringLiteral("linux")), DesktopKind::Hyprland);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(hypr, QStringLiteral("linux")), CaptureBackendKind::WlrGrim);
    QCOMPARE(DesktopEnvironment::shortcutDesktopFor(DesktopKind::Hyprland), ShortcutDesktopKind::Hyprland);

    QProcessEnvironment sway;
    sway.insert(QStringLiteral("SWAYSOCK"), QStringLiteral("/run/user/1000/sway-ipc.sock"));
    QCOMPARE(DesktopEnvironment::detectKind(sway, QStringLiteral("linux")), DesktopKind::Sway);
    QCOMPARE(DesktopEnvironment::shortcutDesktopFor(DesktopKind::Sway), ShortcutDesktopKind::Sway);

    QProcessEnvironment kde;
    kde.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("KDE"));
    QCOMPARE(DesktopEnvironment::detectKind(kde, QStringLiteral("linux")), DesktopKind::Kde);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(kde, QStringLiteral("linux")), CaptureBackendKind::XdgPortal);

    QProcessEnvironment cosmic;
    cosmic.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("COSMIC"));
    QCOMPARE(DesktopEnvironment::detectKind(cosmic, QStringLiteral("linux")), DesktopKind::Cosmic);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(cosmic, QStringLiteral("linux")), CaptureBackendKind::XdgPortal);

    QProcessEnvironment forced = gnome;
    forced.insert(QStringLiteral("SCREENQUEEN_BACKEND"), QStringLiteral("wlr"));
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(forced, QStringLiteral("linux")), CaptureBackendKind::WlrGrim);

    QProcessEnvironment mac;
    mac.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), QStringLiteral("niri")); // macOS always wins by platform
    QCOMPARE(DesktopEnvironment::detectKind(mac, QStringLiteral("macos")), DesktopKind::MacOs);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(mac, QStringLiteral("darwin")), CaptureBackendKind::MacOs);
    QVERIFY(!DesktopEnvironment::prefersWlCopy(mac, QStringLiteral("macos")));

    QCOMPARE(DesktopEnvironment::detectKind(QProcessEnvironment(), QStringLiteral("windows")), DesktopKind::Windows);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(QProcessEnvironment(), QStringLiteral("windows")), CaptureBackendKind::Windows);

    QProcessEnvironment x11only;
    x11only.insert(QStringLiteral("XDG_SESSION_TYPE"), QStringLiteral("x11"));
    x11only.insert(QStringLiteral("DISPLAY"), QStringLiteral(":0"));
    QCOMPARE(DesktopEnvironment::detectKind(x11only, QStringLiteral("linux")), DesktopKind::X11);
    QCOMPARE(DesktopEnvironment::detectCaptureBackend(x11only, QStringLiteral("linux")), CaptureBackendKind::X11);
}

void CoreTests::parsesHyprlandAndSwaySessionJson()
{
    const QByteArray hyprWindow = R"({"class":"firefox","at":[1920,10],"size":[900,1050]})";
    QCOMPARE(CompositorClient::parseHyprlandActiveWindowRect(hyprWindow), QRect(1920, 10, 900, 1050));
    QVERIFY(CompositorClient::parseHyprlandActiveWindowRect("not json").isEmpty());

    const QByteArray hyprMonitors = R"([{"name":"DP-1","focused":false},{"name":"DP-2","focused":true}])";
    QCOMPARE(CompositorClient::parseHyprlandFocusedMonitorName(hyprMonitors), QStringLiteral("DP-2"));
    QVERIFY(CompositorClient::parseHyprlandFocusedMonitorName("[]").isEmpty());

    const QByteArray swayTree = R"({"type":"root","nodes":[{"type":"output","rect":{"x":0,"y":0,"width":1920,"height":1080},"nodes":[{"type":"con","focused":false,"rect":{"x":10,"y":10,"width":100,"height":100}},{"type":"con","focused":true,"rect":{"x":120,"y":80,"width":1280,"height":720}}]}]})";
    QCOMPARE(CompositorClient::parseSwayFocusedWindowRect(swayTree), QRect(120, 80, 1280, 720));
    QVERIFY(CompositorClient::parseSwayFocusedWindowRect("{}").isEmpty());

    const QByteArray swayOutputs = R"([{"name":"eDP-1","focused":false},{"name":"HDMI-A-1","focused":true}])";
    QCOMPARE(CompositorClient::parseSwayFocusedOutputName(swayOutputs), QStringLiteral("HDMI-A-1"));
}

void CoreTests::buildsAndAppliesSwayHyprlandAndGnomeShortcuts()
{
    ShortcutBindings b;
    b.region = QStringLiteral("Super+Shift+1");
    b.window = QStringLiteral("Ctrl+Alt+W");
    b.monitor = QStringLiteral("Ctrl+Shift+3");
    b.full = QStringLiteral("Ctrl+Shift+4");
    b.open = QStringLiteral("Mod+0");
    b.freeze = QStringLiteral("F9");

    QCOMPARE(PlatformShortcuts::swayKeyChord(QStringLiteral("Super+Shift+1")), QStringLiteral("Mod4+Shift+1"));
    QCOMPARE(PlatformShortcuts::swayKeyChord(QStringLiteral("Mod+a")), QStringLiteral("$mod+a"));
    QCOMPARE(PlatformShortcuts::gnomeAccelerator(QStringLiteral("Ctrl+Shift+P")), QStringLiteral("<Control><Shift>p"));
    QCOMPARE(PlatformShortcuts::gnomeAccelerator(QStringLiteral("Super+Print")), QStringLiteral("<Super>Print"));

    const QString sway = PlatformShortcuts::swayBlock(b, QStringLiteral("/usr/bin/screenqueen"));
    QVERIFY(sway.contains(QStringLiteral("bindsym Mod4+Shift+1 exec '/usr/bin/screenqueen' capture --mode region")));
    QVERIFY(sway.contains(QStringLiteral("bindsym $mod+0 exec '/usr/bin/screenqueen' window")));
    
    const QString hypr = PlatformShortcuts::hyprlandBlock(b, QStringLiteral("/usr/bin/screenqueen"));
    QVERIFY(hypr.contains(QStringLiteral("bind = SUPER SHIFT, 1, exec, /usr/bin/screenqueen capture --mode region")));
    QVERIFY(hypr.contains(QStringLiteral("bind = , F9, exec, /usr/bin/screenqueen capture --mode freeze")));

    QString doc = QStringLiteral("set $mod Mod4\nexec swayidle\n");
    QString err;
    QVERIFY(PlatformShortcuts::applyBlockToText(doc, sway, &err));
    QVERIFY(doc.contains(QStringLiteral("set $mod Mod4")));
    QVERIFY(doc.contains(PlatformShortcuts::markerStart()));
    QVERIFY(PlatformShortcuts::applyBlockToText(doc, sway, &err));
    QCOMPARE(doc.count(PlatformShortcuts::markerStart()), 1);
    QVERIFY(PlatformShortcuts::removeBlockFromText(doc, &err));
    QVERIFY(!doc.contains(PlatformShortcuts::markerStart()));
    QVERIFY(doc.contains(QStringLiteral("set $mod Mod4")));

    const auto gnome = PlatformShortcuts::gnomeKeybindings(b, QStringLiteral("/usr/bin/screenqueen"));
    QCOMPARE(gnome.size(), 6);
    QCOMPARE(gnome.first().second.first, QStringLiteral("<Super><Shift>1"));
    QCOMPARE(gnome.first().second.second, QStringLiteral("/usr/bin/screenqueen capture --mode region"));
}

void CoreTests::installsAndRemovesShortcutsInSwayAndHyprlandConfigs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QDir().mkpath(dir.path() + QStringLiteral("/sway"));
    QDir().mkpath(dir.path() + QStringLiteral("/hypr"));
    QFile swayFile(dir.path() + QStringLiteral("/sway/config"));
    QVERIFY(swayFile.open(QIODevice::WriteOnly));
    swayFile.write("set $mod Mod4\n");
    swayFile.close();
    QFile hyprFile(dir.path() + QStringLiteral("/hypr/hyprland.conf"));
    QVERIFY(hyprFile.open(QIODevice::WriteOnly));
    hyprFile.write("monitor=,preferred,auto,1\n");
    hyprFile.close();

    const QByteArray oldDesktop = qgetenv("XDG_CURRENT_DESKTOP");
    const QByteArray oldNiriSocket = qgetenv("NIRI_SOCKET");
    const QByteArray oldHyprSig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
    qunsetenv("NIRI_SOCKET");
    qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
    qputenv("XDG_CURRENT_DESKTOP", "sway");
    qputenv("SWAYSOCK", "/tmp/nonexistent-sway.sock");
    ShortcutBindings b;
    b.region = QStringLiteral("Ctrl+Shift+R");
    b.open = QStringLiteral("Mod+Space");

    const PlatformShortcutResult swayInstall = PlatformShortcuts::install(b, QStringLiteral("/usr/bin/screenqueen"), dir.path());
    QVERIFY2(swayInstall.success, qPrintable(swayInstall.message));
    QVERIFY(swayInstall.message.contains(QStringLiteral("recarga") ) || swayInstall.message.contains(QStringLiteral("reload")));
    QFile verifySway(dir.path() + QStringLiteral("/sway/config"));
    QVERIFY(verifySway.open(QIODevice::ReadOnly));
    const QString swayText = QString::fromUtf8(verifySway.readAll());
    QVERIFY(swayText.contains(QStringLiteral("bindsym Ctrl+Shift+R exec")));
    QVERIFY(swayText.contains(QStringLiteral("bindsym $mod+Space exec")));
    verifySway.close();

    const PlatformShortcutResult swayRemove = PlatformShortcuts::remove(dir.path());
    QVERIFY(swayRemove.success);
    QVERIFY(verifySway.open(QIODevice::ReadOnly));
    QVERIFY(!QString::fromUtf8(verifySway.readAll()).contains(PlatformShortcuts::markerStart()));

    qputenv("XDG_CURRENT_DESKTOP", "Hyprland");
    qputenv("HYPRLAND_INSTANCE_SIGNATURE", "fake-hypr");
    const PlatformShortcutResult hyprInstall = PlatformShortcuts::install(b, QStringLiteral("/usr/bin/screenqueen"), dir.path());
    QVERIFY(hyprInstall.success);
    QFile verifyHypr(dir.path() + QStringLiteral("/hypr/hyprland.conf"));
    QVERIFY(verifyHypr.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(verifyHypr.readAll()).contains(QStringLiteral("bind = CTRL SHIFT, R, exec,")));
    verifyHypr.close();
    QVERIFY(PlatformShortcuts::remove(dir.path()).success);
    QVERIFY(verifyHypr.open(QIODevice::ReadOnly));
    QVERIFY(!QString::fromUtf8(verifyHypr.readAll()).contains(PlatformShortcuts::markerStart()));
    verifyHypr.close();

    qunsetenv("SWAYSOCK");
    qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (oldDesktop.isEmpty()) qunsetenv("XDG_CURRENT_DESKTOP");
    else qputenv("XDG_CURRENT_DESKTOP", oldDesktop);
    if (oldNiriSocket.isEmpty()) qunsetenv("NIRI_SOCKET");
    else qputenv("NIRI_SOCKET", oldNiriSocket);
    if (oldHyprSig.isEmpty()) qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
    else qputenv("HYPRLAND_INSTANCE_SIGNATURE", oldHyprSig);
}

void CoreTests::routesShortcutInstallerOnlyInNonNiri()
{
    // Niri path with explicit config path continues to run NiriConfiguration logic unchanged.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString binDir = dir.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(binDir));
    const QString fakeNiri = binDir + QStringLiteral("/niri");
    QFile fakeFile(fakeNiri);
    QVERIFY(fakeFile.open(QIODevice::WriteOnly));
    fakeFile.write("#!/bin/sh\nexit 0\n");
    fakeFile.close();
    QVERIFY(fakeFile.setPermissions(fakeFile.permissions() | QFileDevice::ExeOwner));

    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", binDir.toUtf8() + ':' + oldPath);

    const QString configPath = dir.filePath(QStringLiteral("config.kdl"));
    QFile f(configPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("binds {\n}\n");
    f.close();

    ShortcutBindings b;
    b.region = QStringLiteral("Ctrl+Shift+1");
    const ShortcutInstallResult viaDispatch = ShortcutInstaller::install(b, QStringLiteral("/usr/bin/screenqueen"), configPath);
    QVERIFY2(viaDispatch.success, qPrintable(viaDispatch.message));
    QVERIFY(NiriConfiguration::hasShortcutBlock([&]() {
        QFile rf(configPath); rf.open(QIODevice::ReadOnly); return QString::fromUtf8(rf.readAll());
    }()));
    const ShortcutInstallResult removeViaDispatch = ShortcutInstaller::remove(configPath);
    QVERIFY(removeViaDispatch.success);

    if (oldPath.isEmpty()) qunsetenv("PATH");
    else qputenv("PATH", oldPath);
}

void CoreTests::cropsImagesAndBuildsPortalRequestPaths()
{
    QImage base(200, 100, QImage::Format_RGB32);
    base.fill(Qt::black);
    QPainter p(&base);
    p.fillRect(QRect(40, 20, 50, 30), Qt::red);
    p.end();
    const QImage cropped = PlatformCapture::cropToRegion(base, QRect(100, 200, 200, 100), QRect(140, 220, 50, 30));
    QCOMPARE(cropped.size(), QSize(50, 30));
    QCOMPARE(cropped.pixelColor(25, 15), QColor(Qt::red));

    const QString path = PlatformCapture::portalRequestPath(QStringLiteral(":1.42"), QStringLiteral("screenqueen_99"));
    QCOMPARE(path, QStringLiteral("/org/freedesktop/portal/desktop/request/1_42/screenqueen_99"));

    QVariantMap results;
    results.insert(QStringLiteral("uri"), QStringLiteral("file:///tmp/capture.png"));
    QCOMPARE(PlatformCapture::portalUriFromResults(results), QStringLiteral("/tmp/capture.png"));
}

QTEST_GUILESS_MAIN(CoreTests)
#include "test_core.moc"
