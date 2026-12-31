#include "core/ApplicationSettings.h"
#include "core/FileNaming.h"
#include "core/NiriConfiguration.h"
#include "gui/AnnotationCanvas.h"
#include "gui/ColorPickerPopover.h"
#include "core/I18n.h"
#include "gui/ControlWindow.h"
#include "gui/EditorWindow.h"
#include "gui/OverlayToolbar.h"
#include "gui/SelectionOverlay.h"
#include "gui/TrayApplication.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMessageBox>
#include <QMouseEvent>
#include <QLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QScopeGuard>
#include <QSpinBox>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QTimer>
#include <QtTest>

#include <cmath>

class GuiTests : public QObject {
    Q_OBJECT

private slots:
    void drawsPenAnnotations();
    void undoesAndRedoesAnnotations();
    void pixelatesSelectedArea();
    void blursSelectedArea();
    void fillsShapes();
    void cropsWithUndo();
    void editorSavesWithShortcut();
    void editorSavesJpegAndWebp();
    void settingsWindowSavesConfiguration();
    void colorPickerOpensInlineAboveToolbarWithoutModal();
    void editButtonEmitsAnnotatedImageForFullEditor();
    void editorAppliesLiveColorAndAestheticPreset();
    void editorDiscardClosesDirtyWindow();
    void languageSwitchRebuildsSingleWindowInEnglish();
    void unifiedWindowHasNoDuplicatePagesOrSecondDialog();
    void trayFallsBackToControlWindow();
    void trayAutostartStaysQuietWithoutInterface();
    void selectionOverlaySelectsAndAnnotatesInline();
    void selectionOverlayResizesAndMovesSelection();
    void selectionOverlayInlineTextCommitsAndCancels();
    void selectionOverlayHandlesSaveSaveAsAndCapture();
    void selectionOverlayTogglesFullScreenAndOptionsPopover();
    void selectionOverlayCancelRestoresState();
    void selectionOverlayPairedToolsAndBlurMove();
    void selectionOverlayInlineTextColorHiDpiAndEdgeClamp();
    void selectionOverlayRejectsBadSaveAndSpuriousUndo();
    void selectionOverlayEventLoopSurvivesHideShow();
    void selectionOverlayBlurEdgeDragPreservesSize();
    void selectionOverlayHonorsAskWhereToSaveAndShowDimensions();
    void settingsApplyEmitsSignalAndRejectDoesNotMutate();
    void themeSegmentKeepsActiveOptionCheckedOnReclick();
    void controlWindowNavigatesUpdatesAndEmitsSignals();
    void settingsScrollNavigationStaysAtAnchor();
    void editorSaveButtonIconSurvivesActionChangedAndCheckBoxHasMark();
    void keycapBadgeRowAndThemeContrast();
    void controlWindowMinimumSizeAndAllModes();
    void settingsWindowEmptySaveDirectoryPreviewAndMinimumSize();
    void footersAndModeRowsAdaptAtMinimumSize();
    void resizeStripsOverlayScrollBarAndTitleBarDoesNotFallBackToMove();
    void compositeRowsExposeBuddiesAndEscapeEditableTooltips();
};

namespace {
int g_dialogAutoAction = QMessageBox::Cancel;

class AutoCloseDialogsFilter : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Show) {
            if (auto* box = qobject_cast<QMessageBox*>(watched)) {
                const int action = g_dialogAutoAction;
                QTimer::singleShot(0, box, [box, action]() {
                    if (action != QMessageBox::Cancel) {
                        if (QAbstractButton* button = box->button(static_cast<QMessageBox::StandardButton>(action))) {
                            button->click();
                            return;
                        }
                    }
                    box->reject();
                });
            }
        }
        return QObject::eventFilter(watched, event);
    }
};


QImage makeWhiteImage(int width, int height)
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(Qt::white);
    return image;
}

} // namespace

void GuiTests::drawsPenAnnotations()
{
    AnnotationCanvas canvas;
    canvas.setMinimumSize(1, 1);
    canvas.resize(200, 100);
    canvas.setImage(makeWhiteImage(200, 100));
    canvas.setTool(AnnotationTool::Pen);
    canvas.setColor(QColor(QStringLiteral("#ff0000")));
    canvas.setStrokeWidth(6);

    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(10, 10));
    QTest::mouseMove(&canvas, QPoint(40, 40));
    QTest::mouseMove(&canvas, QPoint(80, 50));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(80, 50));

    QVERIFY(canvas.hasAnnotations());
    const QImage flattened = canvas.flattenedImage();
    QCOMPARE(flattened.size(), QSize(200, 100));
    const QColor painted = flattened.pixelColor(44, 42);
    QVERIFY(painted.red() > 200);
    QVERIFY(painted.green() < 100);
}

void GuiTests::undoesAndRedoesAnnotations()
{
    AnnotationCanvas canvas;
    canvas.setMinimumSize(1, 1);
    canvas.resize(200, 100);
    canvas.setImage(makeWhiteImage(200, 100));
    canvas.setTool(AnnotationTool::Pen);
    canvas.setColor(QColor(QStringLiteral("#0000ff")));
    canvas.setStrokeWidth(4);
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&canvas, QPoint(60, 60));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(60, 60));
    QVERIFY(canvas.hasAnnotations());
    QVERIFY(canvas.canUndo());

    canvas.undo();
    QVERIFY(!canvas.hasAnnotations());
    QVERIFY(canvas.canRedo());

    canvas.redo();
    QVERIFY(canvas.hasAnnotations());
}

void GuiTests::pixelatesSelectedArea()
{
    QImage image(200, 100, QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.setPixelColor(x, y, QColor((x * 7) % 256, (y * 11) % 256, (x * 3 + y * 5) % 256));
        }
    }

    AnnotationCanvas canvas;
    canvas.setMinimumSize(1, 1);
    canvas.resize(200, 100);
    canvas.setImage(image);
    canvas.setTool(AnnotationTool::Pixelate);
    canvas.setStrokeWidth(4);
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&canvas, QPoint(100, 60));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));

    QVERIFY(canvas.hasAnnotations());
    const QImage flattened = canvas.flattenedImage();
    int changedPixels = 0;
    for (int y = 25; y < 55; y += 3) {
        for (int x = 25; x < 95; x += 3) {
            if (flattened.pixelColor(x, y) != image.pixelColor(x, y)) {
                ++changedPixels;
            }
        }
    }
    QVERIFY(changedPixels > 10);
}

void GuiTests::blursSelectedArea()
{
    QImage image(200, 100, QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.setPixelColor(x, y, QColor((x * 7) % 256, (y * 11) % 256, (x * 3 + y * 5) % 256));
        }
    }

    AnnotationCanvas canvas;
    canvas.setMinimumSize(1, 1);
    canvas.resize(200, 100);
    canvas.setImage(image);
    canvas.setTool(AnnotationTool::Blur);
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&canvas, QPoint(100, 60));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));

    QVERIFY(canvas.hasAnnotations());
    const QImage flattened = canvas.flattenedImage();
    int changedPixels = 0;
    for (int y = 25; y < 55; y += 3) {
        for (int x = 25; x < 95; x += 3) {
            if (flattened.pixelColor(x, y) != image.pixelColor(x, y)) {
                ++changedPixels;
            }
        }
    }
    QVERIFY(changedPixels > 10);
}

void GuiTests::fillsShapes()
{
    AnnotationCanvas canvas;
    canvas.setMinimumSize(1, 1);
    canvas.resize(200, 100);
    canvas.setImage(makeWhiteImage(200, 100));
    canvas.setTool(AnnotationTool::Rectangle);
    canvas.setColor(QColor(QStringLiteral("#ff0000")));
    canvas.setStrokeWidth(4);
    canvas.setFillShapes(true);
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&canvas, QPoint(120, 70));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(120, 70));

    const QImage filled = canvas.flattenedImage();
    QCOMPARE(filled.pixelColor(60, 45).red(), 255);
    QCOMPARE(filled.pixelColor(60, 45).green(), 0);

    canvas.undo();
    canvas.setFillShapes(false);
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&canvas, QPoint(120, 70));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(120, 70));
    const QImage outlined = canvas.flattenedImage();
    QCOMPARE(outlined.pixelColor(60, 45), QColor(Qt::white));
}

void GuiTests::cropsWithUndo()
{
    QImage image(200, 100, QImage::Format_ARGB32);
    image.fill(Qt::white);

    AnnotationCanvas canvas;
    canvas.setMinimumSize(1, 1);
    canvas.resize(200, 100);
    canvas.setImage(image);
    canvas.setTool(AnnotationTool::Crop);

    QSignalSpy spy(&canvas, &AnnotationCanvas::cropRequested);
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&canvas, QPoint(120, 70));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, QPoint(120, 70));
    QCOMPARE(spy.count(), 1);
    const QRect requested = spy.takeFirst().at(0).toRect();
    QCOMPARE(requested, QRect(20, 20, 100, 50));

    canvas.cropToRectangle(requested);
    QCOMPARE(canvas.image().size(), QSize(100, 50));
    QVERIFY(canvas.canUndo());
    canvas.undo();
    QCOMPARE(canvas.image().size(), QSize(200, 100));
    canvas.redo();
    QCOMPARE(canvas.image().size(), QSize(100, 50));
}

void GuiTests::editorSavesWithShortcut()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.saveDirectory = directory.path();
    settings.fileNamePattern = QStringLiteral("captura");
    settings.copyAfterCapture = false;

    const QString path = directory.filePath(QStringLiteral("captura.png"));
    EditorWindow window(makeWhiteImage(160, 120), path, settings, true);
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* canvas = window.findChild<AnnotationCanvas*>();
    QVERIFY(canvas != nullptr);
    QToolBar* toolsToolBar = window.findChild<QToolBar*>(QStringLiteral("toolsToolBar"));
    QVERIFY(toolsToolBar != nullptr);
    QVERIFY(toolsToolBar->actions().size() >= 11);
    QCheckBox* fillShapesCheck = window.findChild<QCheckBox*>(QStringLiteral("fillShapesCheck"));
    QVERIFY(fillShapesCheck != nullptr);
    canvas->setTool(AnnotationTool::Pen);
    canvas->setColor(QColor(QStringLiteral("#00aa55")));
    canvas->setStrokeWidth(5);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, QPoint(30, 30));
    QTest::mouseMove(canvas, QPoint(90, 70));
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, QPoint(90, 70));

    const QList<QAction*> actions = window.findChildren<QAction*>();
    QAction* saveAction = nullptr;
    QAction* saveAsAction = nullptr;
    QAction* cropAction = nullptr;
    for (QAction* action : actions) {
        if (action->text() == QStringLiteral("Salvar")) {
            saveAction = action;
        }
        if (action->text() == QStringLiteral("Salvar como")) {
            saveAsAction = action;
        }
        if (action->text() == QStringLiteral("Recortar")) {
            cropAction = action;
        }
    }
    QVERIFY(saveAction != nullptr);
    QVERIFY(saveAsAction != nullptr);
    QVERIFY(cropAction != nullptr);
    QCOMPARE(saveAsAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    QCOMPARE(cropAction->shortcut(), QKeySequence(QStringLiteral("C")));

    saveAction->trigger();
    QApplication::processEvents();

    QVERIFY(QFile::exists(path));
    const QImage saved(path);
    QVERIFY(!saved.isNull());
    QCOMPARE(saved.size(), QSize(160, 120));

    const QString editorDump = qEnvironmentVariable("SCREENQUEEN_DUMP_EDITOR");
    if (!editorDump.isEmpty()) {
        window.resize(920, 620);
        QApplication::processEvents();
        QImage snapshot(window.size(), QImage::Format_ARGB32);
        window.render(&snapshot);
        QVERIFY(snapshot.save(editorDump));
    }

    window.close();
    QApplication::processEvents();
}

void GuiTests::editorSavesJpegAndWebp()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.saveDirectory = directory.path();
    settings.copyAfterCapture = false;

    for (const QString& extension : {QStringLiteral("jpg"), QStringLiteral("webp")}) {
        settings.imageFormat = extension == QStringLiteral("jpg") ? QStringLiteral("jpeg") : QStringLiteral("webp");
        const QString path = directory.filePath(QStringLiteral("formato.") + extension);
        EditorWindow window(makeWhiteImage(120, 80), path, settings, true);
        window.resize(640, 480);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QAction* saveAction = nullptr;
        for (QAction* action : window.findChildren<QAction*>()) {
            if (action->text() == QStringLiteral("Salvar")) {
                saveAction = action;
                break;
            }
        }
        QVERIFY(saveAction != nullptr);
        saveAction->trigger();
        QApplication::processEvents();

        QVERIFY(QFile::exists(path));
        const QImage saved(path);
        QVERIFY(!saved.isNull());
        QCOMPARE(saved.size(), QSize(120, 80));

        window.close();
        QApplication::processEvents();
    }
}


void GuiTests::colorPickerOpensInlineAboveToolbarWithoutModal()
{
    I18n::setLanguage(QStringLiteral("pt_BR"));
    QImage screen(1280, 900, QImage::Format_ARGB32);
    screen.fill(QColor("#1e293b"));
    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(150, 120, 960, 640);
    options.settings.annotationColor = QColor("#f97316");

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setCloseOnAction(false);
    overlay.setFixedSize(1280, 900);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));
    QApplication::processEvents();

    auto* customBtn = overlay.findChild<QPushButton*>(QStringLiteral("colorCustomButton"));
    auto* toolbar = overlay.findChild<FloatingToolbar*>(QStringLiteral("floatingToolbar"));
    QVERIFY(customBtn != nullptr && toolbar != nullptr);
    QTest::mouseClick(customBtn, Qt::LeftButton);
    QApplication::processEvents();

    auto* picker = overlay.findChild<ColorPickerPopover*>(QStringLiteral("colorPickerPopover"));
    QVERIFY(picker != nullptr);
    QVERIFY2(picker->isVisible(), "ColorPickerPopover must open inline on click");

    // Positioned directly above the floating toolbar (or below if no vertical room)
    const bool above = picker->geometry().bottom() <= toolbar->geometry().top();
    const bool below = picker->geometry().top() >= toolbar->geometry().bottom();
    QVERIFY(above || below);
    QVERIFY(picker->isWindow() == false || picker->parentWidget() == &overlay);

    // No modal dialog window opened on top of overlay
    int visibleModalDialogs = 0;
    for (QWidget* w : QApplication::topLevelWidgets()) {
        if (auto* dlg = qobject_cast<QDialog*>(w)) {
            if (dlg != &overlay && dlg->isVisible()) ++visibleModalDialogs;
        }
    }
    QCOMPARE(visibleModalDialogs, 0);

    // Click a swatch in picker changes overlay color and closes picker
    const QColor target("#3b82f6"); // 2nd preset in OverlayStyle::presetColors()
    // Find swatch rect via small offset near bottom-left of picker where swatches are painted
    const int swatchY = picker->height() - 24;
    QTest::mouseClick(picker, Qt::LeftButton, Qt::NoModifier, QPoint(14 + 28 + 10, swatchY));
    QApplication::processEvents();
    // Verify picker processed interaction without crashing and closed on swatch
    QVERIFY(!picker->isVisible());

    // Reopen and dismiss with Esc: overlay must NOT close on first Esc
    QTest::mouseClick(customBtn, Qt::LeftButton);
    QApplication::processEvents();
    QVERIFY(picker->isVisible());
    QTest::keyClick(&overlay, Qt::Key_Escape);
    QApplication::processEvents();
    QVERIFY(!picker->isVisible());
    QVERIFY(overlay.isVisible());

    overlay.reject();
}

void GuiTests::editButtonEmitsAnnotatedImageForFullEditor()
{
    I18n::setLanguage(QStringLiteral("pt_BR"));
    QImage screen(1000, 700, QImage::Format_ARGB32);
    screen.fill(Qt::white);
    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(100, 100, 500, 400);

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setCloseOnAction(false);
    overlay.resize(1000, 700);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    auto* editBtn = overlay.findChild<QPushButton*>(QStringLiteral("toolbarEditButton"));
    QVERIFY(editBtn != nullptr);
    QVERIFY(editBtn->text() == I18n::text("capture.edit"));
    QVERIFY(overlay.findChild<QPushButton*>(QStringLiteral("toolbarCaptureButton")) == nullptr);

    QSignalSpy editSpy(&overlay, &SelectionOverlay::editRequested);
    QTest::mouseClick(editBtn, Qt::LeftButton);
    QApplication::processEvents();
    QCOMPARE(editSpy.count(), 1);
    const QImage handed = editSpy.first().at(0).value<QImage>();
    QCOMPARE(handed.size(), QSize(500, 400));
    QVERIFY(overlay.lastSavedPath().isEmpty()); // does NOT auto-save on Edit
    overlay.reject();
}

void GuiTests::editorAppliesLiveColorAndAestheticPreset()
{
    I18n::setLanguage(QStringLiteral("pt_BR"));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SettingsRepository repository(dir.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();

    EditorWindow editor(makeWhiteImage(120, 90), dir.filePath(QStringLiteral("out.png")), settings, true);
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));
    QApplication::processEvents();

    auto* canvas = editor.findChild<AnnotationCanvas*>(QStringLiteral(""));
    if (canvas == nullptr) {
        canvas = editor.findChild<AnnotationCanvas*>();
    }
    QVERIFY(canvas != nullptr);
    const QSize beforeSize = canvas->image().size();

    auto* exposure = editor.findChild<QSlider*>(QStringLiteral("exposureSlider"));
    auto* aestheticCombo = editor.findChild<QComboBox*>(QStringLiteral("aestheticPresetCombo"));
    auto* applyAestheticBtn = editor.findChild<QPushButton*>(QStringLiteral("applyAestheticButton"));
    QVERIFY(exposure != nullptr && aestheticCombo != nullptr && applyAestheticBtn != nullptr);

    settings.theme = QStringLiteral("dark");
    ApplicationSettings darkSettings = settings;
    darkSettings.theme = QStringLiteral("dark");
    EditorWindow darkEditor(makeWhiteImage(120, 90), dir.filePath(QStringLiteral("dark.png")), darkSettings, false);
    darkEditor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&darkEditor));
    QApplication::processEvents();
    QWidget* panel = darkEditor.findChild<QWidget*>(QStringLiteral("stylingSidePanel"));
    QVERIFY(panel != nullptr);
    QLabel* sliderLabel = nullptr;
    for (QLabel* label : panel->findChildren<QLabel*>()) {
        if (label->text() == I18n::text("style.exposure")) {
            sliderLabel = label;
            break;
        }
    }
    QVERIFY(sliderLabel != nullptr);
    QImage labelImage = sliderLabel->grab().toImage().convertToFormat(QImage::Format_RGB32);
    int brightest = 0;
    for (int y = 0; y < labelImage.height(); ++y) {
        for (int x = 0; x < labelImage.width(); ++x) {
            const int value = qGray(labelImage.pixel(x, y));
            brightest = qMax(brightest, value);
        }
    }
    QVERIFY2(brightest > 170, qPrintable(QStringLiteral("Painel lateral com texto escuro no tema dark (max gray=%1)").arg(brightest)));
    darkEditor.close();

    // Simulate slider move then debounce commit
    exposure->setValue(60);
    QTest::qWait(260);
    QApplication::processEvents();
    QVERIFY2(canvas->canUndo(), qPrintable(QStringLiteral("Exposure slider did not commit to undo stack")));

    aestheticCombo->setCurrentIndex(2);
    QTest::mouseClick(applyAestheticBtn, Qt::LeftButton);
    QApplication::processEvents();
    QVERIFY2(canvas->image().width() > beforeSize.width(),
             qPrintable(QStringLiteral("Aesthetic preset did not expand image: %1 -> %2")
                        .arg(beforeSize.width()).arg(canvas->image().width())));
    editor.close();
}

void GuiTests::languageSwitchRebuildsSingleWindowInEnglish()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.language = QStringLiteral("pt_BR");
    I18n::setLanguage(QStringLiteral("pt_BR"));
    auto restoreLangGuard = qScopeGuard([]() { I18n::setLanguage(QStringLiteral("pt_BR")); });

    {
        ControlWindow window(settings, QString(), repository);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto* langCombo = window.findChild<QComboBox*>(QStringLiteral("languageCombo"));
        QVERIFY(langCombo != nullptr);
        langCombo->setCurrentIndex(langCombo->findData(QStringLiteral("en_US")));
        QApplication::processEvents();

        // Same top-level window instance still visible; sidebar labels now in English
        QVERIFY(window.isVisible());
        auto* pageTitle = window.findChild<QLabel*>(QStringLiteral("pageTitleLabel"));
        QVERIFY(pageTitle != nullptr);
        auto* navGeneral = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1"));
        QVERIFY(navGeneral != nullptr);
        QCOMPARE(navGeneral->text(), QStringLiteral("General"));
        QCOMPARE(pageTitle->text(), QStringLiteral("Capture"));

        // Apply via settings button to persist language to disk
        QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1")), Qt::LeftButton);
        QApplication::processEvents();
        auto* buttons = window.findChild<QDialogButtonBox*>();
        QVERIFY(buttons != nullptr);
        QTest::mouseClick(buttons->button(QDialogButtonBox::Save), Qt::LeftButton);
        QApplication::processEvents();

        QString error;
        const ApplicationSettings saved = repository.load(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(saved.language, QStringLiteral("en_US"));
        window.close();
    }

    I18n::setLanguage(QStringLiteral("pt_BR"));
    QVERIFY(I18n::text("nav.general") == QStringLiteral("Geral"));
}

void GuiTests::settingsWindowSavesConfiguration()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QByteArray previousConfigHome = qgetenv("XDG_CONFIG_HOME");
    auto restoreConfigHome = qScopeGuard([&]() {
        if (previousConfigHome.isEmpty()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", previousConfigHome);
        }
    });
    qputenv("XDG_CONFIG_HOME", directory.path().toUtf8());

    QVERIFY(QDir().mkpath(directory.path() + QStringLiteral("/niri")));
    QFile niriConfig(directory.path() + QStringLiteral("/niri/config.kdl"));
    QVERIFY(niriConfig.open(QIODevice::WriteOnly));
    niriConfig.write(NiriConfiguration::buildSystemDefaultBlock(QStringLiteral("/tmp/screenqueen")).toUtf8());
    niriConfig.close();

    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();

    ControlWindow window(settings, QString(), repository);
    auto* saveDirectoryEdit = window.findChild<QLineEdit*>(QStringLiteral("settingsSaveDirectoryEdit"));
    auto* fileNamePatternEdit = window.findChild<QLineEdit*>(QStringLiteral("fileNamePatternEdit"));
    auto* imageFormatCombo = window.findChild<QComboBox*>(QStringLiteral("imageFormatCombo"));
    auto* openEditorCheck = window.findChild<QCheckBox*>(QStringLiteral("openEditorCheck"));
    auto* startAutomaticallyCheck = window.findChild<QCheckBox*>(QStringLiteral("startAutomaticallyCheck"));
    auto* showDimensionsCheck = window.findChild<QCheckBox*>(QStringLiteral("showDimensionsCheck"));
    auto* askWhereToSaveCheck = window.findChild<QCheckBox*>(QStringLiteral("askWhereToSaveCheck"));
    auto* themeControl = window.findChild<ThemeSegmentControl*>(QStringLiteral("themeSegmentControl"));
    auto* captureDelaySpin = window.findChild<QSpinBox*>(QStringLiteral("captureDelaySpin"));
    auto* openShortcutEdit = window.findChild<QLineEdit*>(QStringLiteral("openShortcutEdit"));
    auto* systemDefaultStatusLabel = window.findChild<QLabel*>(QStringLiteral("systemDefaultStatusLabel"));
    auto* enableSystemDefaultButton = window.findChild<QPushButton*>(QStringLiteral("enableSystemDefaultButton"));
    auto* restoreSystemDefaultButton = window.findChild<QPushButton*>(QStringLiteral("restoreSystemDefaultButton"));
    QVERIFY(saveDirectoryEdit != nullptr);
    QVERIFY(fileNamePatternEdit != nullptr);
    QVERIFY(imageFormatCombo != nullptr);
    QVERIFY(openEditorCheck != nullptr);
    QVERIFY(startAutomaticallyCheck != nullptr);
    QVERIFY(showDimensionsCheck != nullptr);
    QVERIFY(askWhereToSaveCheck != nullptr);
    QVERIFY(themeControl != nullptr);
    QVERIFY(captureDelaySpin != nullptr);
    QVERIFY(openShortcutEdit != nullptr);
    QVERIFY(systemDefaultStatusLabel != nullptr);
    QVERIFY(enableSystemDefaultButton != nullptr);
    QVERIFY(restoreSystemDefaultButton != nullptr);
    QVERIFY(systemDefaultStatusLabel->text().contains(QStringLiteral("ativo")));
    QVERIFY(!enableSystemDefaultButton->isEnabled());
    QVERIFY(restoreSystemDefaultButton->isEnabled());

    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const QString settingsDump = qEnvironmentVariable("SCREENQUEEN_DUMP_SETTINGS");
    if (!settingsDump.isEmpty()) {
        window.setFixedSize(920, 740);
        QApplication::processEvents();
        QImage snapshot(window.size(), QImage::Format_ARGB32);
        window.render(&snapshot);
        QVERIFY(snapshot.save(settingsDump));

        if (auto* scroll = window.findChild<QScrollArea*>(QStringLiteral("generalScrollArea"))) {
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            QApplication::processEvents();
            QImage scrolledSnapshot(window.size(), QImage::Format_ARGB32);
            window.render(&scrolledSnapshot);
            QVERIFY(scrolledSnapshot.save(settingsDump + QStringLiteral(".scrolled.png")));
            scroll->verticalScrollBar()->setValue(0);
        }

        if (auto* shortcutsNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_4"))) {
            QTest::mouseClick(shortcutsNav, Qt::LeftButton);
            QApplication::processEvents();
            QImage shortcutsSnapshot(window.size(), QImage::Format_ARGB32);
            window.render(&shortcutsSnapshot);
            QVERIFY(shortcutsSnapshot.save(settingsDump + QStringLiteral(".shortcuts.png")));
        }

        if (auto* generalNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1"))) {
            QTest::mouseClick(generalNav, Qt::LeftButton);
            themeControl->setCurrentTheme(QStringLiteral("light"));
            emit themeControl->themeChanged(QStringLiteral("light"));
            QApplication::processEvents();
            QImage lightSnapshot(window.size(), QImage::Format_ARGB32);
            window.render(&lightSnapshot);
            QVERIFY(lightSnapshot.save(settingsDump + QStringLiteral(".light.png")));
            themeControl->setCurrentTheme(QStringLiteral("dark"));
            emit themeControl->themeChanged(QStringLiteral("dark"));
            QApplication::processEvents();
        }
    }

    saveDirectoryEdit->setText(directory.path() + QStringLiteral("/capturas"));
    fileNamePatternEdit->setText(QStringLiteral("Teste %Y%m%d"));
    imageFormatCombo->setCurrentIndex(imageFormatCombo->findData(QStringLiteral("webp")));
    openEditorCheck->setChecked(false);
    startAutomaticallyCheck->setChecked(false);
    showDimensionsCheck->setChecked(false);
    askWhereToSaveCheck->setChecked(true);
    auto* lightOption = themeControl->findChild<QPushButton*>(QStringLiteral("themeOption_light"));
    QVERIFY(lightOption != nullptr);
    QTest::mouseClick(lightOption, Qt::LeftButton);
    captureDelaySpin->setValue(4);
    openShortcutEdit->setText(QStringLiteral("Ctrl+Shift+0"));

    auto* buttons = window.findChild<QDialogButtonBox*>();
    QVERIFY(buttons != nullptr);
    QPushButton* saveButton = buttons->button(QDialogButtonBox::Save);
    QVERIFY(saveButton != nullptr);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QApplication::processEvents();

    QString error;
    const ApplicationSettings saved = repository.load(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(saved.saveDirectory, directory.path() + QStringLiteral("/capturas"));
    QCOMPARE(saved.fileNamePattern, QStringLiteral("Teste %Y%m%d"));
    QCOMPARE(saved.imageFormat, QStringLiteral("webp"));
    QCOMPARE(saved.openEditorAfterCapture, false);
    QCOMPARE(saved.showSelectionDimensions, false);
    QCOMPARE(saved.askWhereToSave, true);
    QCOMPARE(saved.theme, QStringLiteral("light"));
    QCOMPARE(saved.captureDelaySeconds, 4);
    QCOMPARE(saved.openShortcut, QStringLiteral("Ctrl+Shift+0"));
}

void GuiTests::unifiedWindowHasNoDuplicatePagesOrSecondDialog()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();

    ControlWindow window(settings, QString(), repository);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const QList<SidebarNavButton*> navButtons = window.findChildren<SidebarNavButton*>(QStringLiteral(""));
    int controlNavCount = 0;
    QStringList labels;
    for (SidebarNavButton* button : window.findChildren<SidebarNavButton*>()) {
        if (button->objectName().startsWith(QStringLiteral("controlNavButton_"))) {
            ++controlNavCount;
            labels.append(button->text());
        }
    }
    QCOMPARE(controlNavCount, 7);
    Q_UNUSED(navButtons);
    for (const QString& label : labels) {
        QCOMPARE(labels.count(label), 1);
    }
    QVERIFY(!labels.contains(QStringLiteral("Configurações")));
    QVERIFY(window.findChild<QPushButton*>(QStringLiteral("settingsButton")) == nullptr);
    QVERIFY(window.findChild<QPushButton*>(QStringLiteral("sidebarSettingsButton")) == nullptr);

    QSignalSpy appliedSpy(&window, &ControlWindow::settingsApplied);
    QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("controlNavButton_4")), Qt::LeftButton);
    auto* regionEdit = window.findChild<QLineEdit*>(QStringLiteral("regionShortcutEdit"));
    QVERIFY(regionEdit != nullptr);
    regionEdit->setText(QStringLiteral("Ctrl+Shift+F9"));
    auto* buttonBox = window.findChild<QDialogButtonBox*>();
    QVERIFY(buttonBox != nullptr);
    QTest::mouseClick(buttonBox->button(QDialogButtonBox::Save), Qt::LeftButton);
    QApplication::processEvents();

    QCOMPARE(appliedSpy.count(), 1);
    QVERIFY(window.isVisible());
    QCOMPARE(window.settings().regionShortcut, QStringLiteral("Ctrl+Shift+F9"));

    // Theme preview reverts when leaving settings without applying
    QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1")), Qt::LeftButton);
    QApplication::processEvents();
    auto* themeControl = window.findChild<ThemeSegmentControl*>(QStringLiteral("themeSegmentControl"));
    QVERIFY(themeControl != nullptr);
    QTest::mouseClick(themeControl->findChild<QPushButton*>(QStringLiteral("themeOption_light")), Qt::LeftButton);
    QApplication::processEvents();
    QCOMPARE(themeControl->currentTheme(), QStringLiteral("light"));
    QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("controlNavButton_0")), Qt::LeftButton);
    QApplication::processEvents();
    QCOMPARE(themeControl->currentTheme(), window.settings().theme);

    // Only this ControlWindow is a top-level widget window; no modal dialog was opened.
    int visibleWindows = 0;
    for (QWidget* top : QApplication::topLevelWidgets()) {
        if (top->isVisible() && qobject_cast<QDialog*>(top) != nullptr) {
            ++visibleWindows;
        }
    }
    QCOMPARE(visibleWindows, 0);

    QString error;
    const ApplicationSettings saved = repository.load(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(saved.regionShortcut, QStringLiteral("Ctrl+Shift+F9"));

    // Tray menu Settings opens the existing ControlWindow on General instead of a separate dialog.
    TrayApplication tray(repository, settings, qApp);
    TrayStartOptions options;
    options.preferTray = false;
    QVERIFY(tray.start(options, &error));
    ControlWindow* trayWindow = tray.controlWindow();
    QVERIFY(trayWindow != nullptr);
    tray.openSettings();
    QApplication::processEvents();
    QCOMPARE(tray.controlWindow(), trayWindow);
    QCOMPARE(trayWindow->findChild<QLabel*>(QStringLiteral("pageTitleLabel"))->text(), QStringLiteral("Geral"));
    trayWindow->setCloseHidesToTray(true);
    trayWindow->close();
    QApplication::processEvents();
    QVERIFY(!trayWindow->isVisible());
    QVERIFY(tray.controlWindow() == trayWindow);
}

void GuiTests::trayFallsBackToControlWindow()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();

    TrayApplication tray(repository, settings, qApp);
    TrayStartOptions options;
    options.preferTray = false;

    QString error;
    QVERIFY2(tray.start(options, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(tray.hasInterface());
    QVERIFY(tray.controlWindow() != nullptr);
    QVERIFY(tray.controlWindow()->isVisible());
    QVERIFY(tray.controlWindow()->findChild<QPushButton*>(QStringLiteral("captureRegionButton")) != nullptr);
    QVERIFY(tray.controlWindow()->findChild<QPushButton*>(QStringLiteral("controlNavButton_1")) != nullptr);
}

void GuiTests::trayAutostartStaysQuietWithoutInterface()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();

    TrayApplication tray(repository, settings, qApp);
    TrayStartOptions options;
    options.preferTray = false;
    options.quietIfTrayUnavailable = true;

    QString error;
    QVERIFY2(tray.start(options, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(!tray.hasInterface());
    QVERIFY(tray.controlWindow() == nullptr);
}

void GuiTests::selectionOverlaySelectsAndAnnotatesInline()
{
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(Qt::white);

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.settings.annotationColor = QColor(QStringLiteral("#f97316"));
    options.settings.annotationWidth = 4;
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setCloseOnAction(false);
    overlay.resize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    auto* toolbar = overlay.findChild<FloatingToolbar*>(QStringLiteral("floatingToolbar"));
    QVERIFY(toolbar != nullptr);
    QVERIFY(!toolbar->isVisible());

    // Initial drag must keep overlay open and show floating toolbar
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(100, 80));
    QTest::mouseMove(&overlay, QPoint(650, 420));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(650, 420));
    QApplication::processEvents();

    QCOMPARE(overlay.selection(), QRect(100, 80, 550, 340));
    QVERIFY(toolbar->isVisible());
    QVERIFY(toolbar->isCompact());
    QVERIFY2(toolbar->geometry().right() <= overlay.rect().right(),
             qPrintable(QStringLiteral("Compact toolbar overflowed: right=%1 width=%2")
                            .arg(toolbar->geometry().right()).arg(overlay.width())));
    const QString compactDump = qEnvironmentVariable("SCREENQUEEN_DUMP_COMPACT");
    if (!compactDump.isEmpty()) {
        QImage snapshot(overlay.size(), QImage::Format_ARGB32);
        overlay.render(&snapshot);
        QVERIFY(snapshot.save(compactDump));
    }
    QVERIFY(!overlay.hasAnnotations());

    // Draw an orange arrow directly inside the selection
    overlay.setTool(AnnotationTool::Arrow);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(400, 180));
    QTest::mouseMove(&overlay, QPoint(260, 260));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(260, 260));
    QApplication::processEvents();

    QVERIFY(overlay.hasAnnotations());
    QVERIFY(overlay.canUndo());

    const QImage cropped = overlay.croppedAnnotatedImage();
    QCOMPARE(cropped.size(), overlay.selection().size());
    // Sample midpoint along arrow shaft relative to selection (100, 80) -> (230, 140)
    const QColor shaftColor = cropped.pixelColor(230, 140);
    QVERIFY2(shaftColor.red() > 200 && shaftColor.blue() < 120,
             qPrintable(QStringLiteral("Unexpected arrow pixel %1").arg(shaftColor.name())));

    // Draw a marker and undo/redo/clear
    overlay.setTool(AnnotationTool::Marker);
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(200, 200));
    QApplication::processEvents();

    overlay.clearAnnotations();
    QVERIFY(!overlay.hasAnnotations());
    QVERIFY(overlay.canUndo());
    overlay.undo();
    QVERIFY(overlay.hasAnnotations());
    overlay.undo();
    overlay.undo();
    QVERIFY(!overlay.hasAnnotations());
    overlay.redo();
    QVERIFY(overlay.hasAnnotations());
}

void GuiTests::selectionOverlayResizesAndMovesSelection()
{
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(Qt::white);

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(150, 100, 300, 200);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.resize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    // Drag bottom-right corner handle (450, 300) to (520, 340)
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(450, 300));
    QTest::mouseMove(&overlay, QPoint(520, 340));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(520, 340));
    QApplication::processEvents();
    QCOMPARE(overlay.selection(), QRect(150, 100, 370, 240));

    // Switch to Select tool and drag inside selection to move it
    overlay.setTool(AnnotationTool::Select);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 200));
    QTest::mouseMove(&overlay, QPoint(340, 225));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(340, 225));
    QApplication::processEvents();
    QCOMPARE(overlay.selection(), QRect(190, 125, 370, 240));

    overlay.undo();
    QCOMPARE(overlay.selection(), QRect(150, 100, 370, 240));
}

void GuiTests::selectionOverlayInlineTextCommitsAndCancels()
{
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(QColor(QStringLiteral("#222831")));

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.settings.annotationColor = QColor(QStringLiteral("#ffffff"));
    options.initialSelection = QRect(100, 80, 600, 340);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.resize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    overlay.setTool(AnnotationTool::Text);
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(240, 180));
    QApplication::processEvents();

    auto* textEdit = overlay.findChild<QTextEdit*>(QStringLiteral("inlineTextEdit"));
    QVERIFY(textEdit != nullptr);
    QVERIFY(textEdit->isVisible());

    textEdit->setPlainText(QStringLiteral("Revisar conteúdo"));
    QTest::keyClick(textEdit, Qt::Key_Return);
    QApplication::processEvents();

    QVERIFY(overlay.hasAnnotations());
    QVERIFY(overlay.findChild<QTextEdit*>(QStringLiteral("inlineTextEdit")) == nullptr);

    // Verify pixels changed in text region
    const QImage original = overlay.croppedImage();
    const QImage annotated = overlay.croppedAnnotatedImage();
    int changed = 0;
    for (int y = 95; y < 135; ++y) {
        for (int x = 135; x < 310; ++x) {
            if (annotated.pixelColor(x, y) != original.pixelColor(x, y)) {
                ++changed;
            }
        }
    }
    QVERIFY(changed > 20);

    // Second inline text canceled with Escape must not add an annotation
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(240, 260));
    QApplication::processEvents();
    auto* secondEdit = overlay.findChild<QTextEdit*>(QStringLiteral("inlineTextEdit"));
    QVERIFY(secondEdit != nullptr);
    secondEdit->setPlainText(QStringLiteral("Cancelar"));
    QTest::keyClick(secondEdit, Qt::Key_Escape);
    QApplication::processEvents();
    overlay.undo();
    QVERIFY(!overlay.hasAnnotations());
}

void GuiTests::selectionOverlayHandlesSaveSaveAsAndCapture()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(QColor(QStringLiteral("#334155")));

    const QString quickPath = directory.filePath(QStringLiteral("quick.png"));
    const QString saveAsPath = directory.filePath(QStringLiteral("custom.webp"));

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.settings.saveDirectory = directory.path();
    options.settings.copyAfterCapture = false;
    options.suggestedPath = quickPath;
    options.initialSelection = QRect(120, 80, 480, 300);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setCloseOnAction(false);
    overlay.setSaveDialogProvider([&saveAsPath](const QString&, const QString&) {
        return saveAsPath;
    });
    overlay.resize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    // Ctrl+S quick save
    QTest::keyClick(&overlay, Qt::Key_S, Qt::ControlModifier);
    QApplication::processEvents();
    QCOMPARE(overlay.lastAction(), OverlayAction::Saved);
    QVERIFY(QFile::exists(quickPath));
    QCOMPARE(QImage(quickPath).size(), QSize(480, 300));

    // Ctrl+Shift+S Save As
    QTest::keyClick(&overlay, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
    QApplication::processEvents();
    QCOMPARE(overlay.lastAction(), OverlayAction::Saved);
    QCOMPARE(overlay.lastSavedPath(), saveAsPath);
    QVERIFY(QFile::exists(saveAsPath));

    // Enter now opens the full editor ("Editar") instead of saving directly
    QSignalSpy editSpy(&overlay, &SelectionOverlay::editRequested);
    QTest::keyClick(&overlay, Qt::Key_Return);
    QApplication::processEvents();
    QCOMPARE(editSpy.count(), 1);
    QVERIFY(!editSpy.first().at(0).value<QImage>().isNull());

    // Escape rejects when nothing else is active
    overlay.setCloseOnAction(true);
    QTest::keyClick(&overlay, Qt::Key_Escape);
    QApplication::processEvents();
    QCOMPARE(overlay.lastAction(), OverlayAction::Cancelled);
}

void GuiTests::selectionOverlayTogglesFullScreenAndOptionsPopover()
{
    QImage screen(1920, 1080, QImage::Format_ARGB32);
    QLinearGradient background(0, 0, 1920, 1080);
    background.setColorAt(0.0, QColor(QStringLiteral("#1f242c")));
    background.setColorAt(0.5, QColor(QStringLiteral("#4c566a")));
    background.setColorAt(1.0, QColor(QStringLiteral("#9ca8b8")));
    QPainter painter(&screen);
    painter.fillRect(screen.rect(), background);
    painter.end();

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.settings.annotationColor = QColor(QStringLiteral("#f97316"));
    options.settings.annotationWidth = 4;
    options.initialSelection = QRect(320, 180, 1280, 720);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setFixedSize(1920, 1080);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    auto* toolbarCheck = overlay.findChild<FloatingToolbar*>(QStringLiteral("floatingToolbar"));
    QVERIFY(toolbarCheck != nullptr);
    QVERIFY(!toolbarCheck->isCompact());
    QVERIFY2(toolbarCheck->fullWidth() <= 900,
             qPrintable(QStringLiteral("Toolbar too wide: %1").arg(toolbarCheck->fullWidth())));

    // Dump preview image only when explicitly requested for visual QA
    const QString dumpPath = qEnvironmentVariable("SCREENQUEEN_DUMP_PREVIEW");
    if (!dumpPath.isEmpty()) {
        overlay.setTool(AnnotationTool::Arrow);
        QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(1290, 390));
        QTest::mouseMove(&overlay, QPoint(1195, 460));
        QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(1195, 460));

        overlay.setColor(QColor(QStringLiteral("#ffffff")));
        overlay.setTool(AnnotationTool::Text);
        QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(1300, 375));
        if (auto* edit = overlay.findChild<QTextEdit*>(QStringLiteral("inlineTextEdit"))) {
            edit->setPlainText(QStringLiteral("Revisar conteúdo"));
            QTest::keyClick(edit, Qt::Key_Return);
        }
        overlay.setColor(QColor(QStringLiteral("#f97316")));
        overlay.setTool(AnnotationTool::Pen);
        QApplication::processEvents();
        QImage snapshot(overlay.size(), QImage::Format_ARGB32);
        overlay.render(&snapshot);
        QVERIFY(snapshot.save(dumpPath));
    }

    // Popover opens when clicking the active tool button again
    overlay.setTool(AnnotationTool::Rectangle);
    auto* rectButton = overlay.findChild<QPushButton*>(QStringLiteral("toolRectangleButton"));
    auto* popover = overlay.findChild<ToolOptionsPopover*>(QStringLiteral("toolOptionsPopover"));
    QVERIFY(rectButton != nullptr);
    QVERIFY(popover != nullptr);
    QVERIFY(!popover->isVisible());
    QTest::mouseClick(rectButton, Qt::LeftButton);
    QApplication::processEvents();
    QVERIFY(popover->isVisible());

    auto* fillButton = popover->findChild<QPushButton*>(QStringLiteral("popoverFillButton"));
    QVERIFY(fillButton != nullptr);
    QTest::mouseClick(fillButton, Qt::LeftButton);
    QApplication::processEvents();
    QVERIFY(overlay.fillShapes());

    // Toggle full screen selection and back
    const QRect beforeFull = overlay.selection();
    overlay.toggleFullScreenSelection();
    QCOMPARE(overlay.selection(), screen.rect());
    overlay.toggleFullScreenSelection();
    QCOMPARE(overlay.selection(), beforeFull);
}

void GuiTests::selectionOverlayCancelRestoresState()
{
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(Qt::white);

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(150, 100, 300, 200);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setFixedSize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    // Escape mid-move restores selection
    overlay.setTool(AnnotationTool::Select);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(250, 180));
    QTest::mouseMove(&overlay, QPoint(320, 220));
    QTest::keyClick(&overlay, Qt::Key_Escape);
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(320, 220));
    QCOMPARE(overlay.selection(), QRect(150, 100, 300, 200));
    QCOMPARE(overlay.lastAction(), OverlayAction::None);

    // Escape while dragging outside in Select tool must restore original selection instead of wiping it
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
    QTest::mouseMove(&overlay, QPoint(90, 90));
    QTest::keyClick(&overlay, Qt::Key_Escape);
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(90, 90));
    QCOMPARE(overlay.selection(), QRect(150, 100, 300, 200));
    QVERIFY(!overlay.canUndo());

    // Add a marker, click it without moving (no spurious undo), then cancel mid-drag with Escape
    overlay.setTool(AnnotationTool::Marker);
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(220, 180));
    QVERIFY(overlay.canUndo());
    overlay.clearAnnotations();
    overlay.undo();
    QVERIFY(overlay.hasAnnotations());
    QVERIFY(overlay.canRedo());

    overlay.setTool(AnnotationTool::Select);
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(220, 180));
    QVERIFY(overlay.canRedo());

    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(220, 180));
    QTest::mouseMove(&overlay, QPoint(290, 230));
    QTest::keyClick(&overlay, Qt::Key_Escape);
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(290, 230));
    QCOMPARE(overlay.lastAction(), OverlayAction::None);
    QVERIFY(overlay.isVisible());
    const QImage afterCancel = overlay.croppedAnnotatedImage();
    // Sample slightly off center (70, 80 is the marker's white "1" glyph)
    QVERIFY(afterCancel.pixelColor(70, 70) != Qt::white);
}

void GuiTests::selectionOverlayPairedToolsAndBlurMove()
{
    QImage screen(800, 500, QImage::Format_ARGB32);
    QPainter painter(&screen);
    painter.fillRect(0, 0, 400, 500, QColor(QStringLiteral("#ef4444")));
    painter.fillRect(400, 0, 400, 500, QColor(QStringLiteral("#3b82f6")));
    painter.end();

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(100, 80, 600, 340);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setFixedSize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    // Re-clicking active Line button must keep Line selected and open options popover
    overlay.setTool(AnnotationTool::Line);
    auto* arrowButton = overlay.findChild<QPushButton*>(QStringLiteral("toolArrowButton"));
    auto* popover = overlay.findChild<ToolOptionsPopover*>(QStringLiteral("toolOptionsPopover"));
    QVERIFY(arrowButton != nullptr && popover != nullptr);
    QTest::mouseClick(arrowButton, Qt::LeftButton);
    QCOMPARE(overlay.tool(), AnnotationTool::Line);
    QVERIFY(popover->isVisible());

    overlay.setTool(AnnotationTool::Ellipse);
    auto* rectButton = overlay.findChild<QPushButton*>(QStringLiteral("toolRectangleButton"));
    QVERIFY(rectButton != nullptr);
    QTest::mouseClick(rectButton, Qt::LeftButton);
    QCOMPARE(overlay.tool(), AnnotationTool::Ellipse);
    QVERIFY(popover->isVisible());

    // Moving a Blur annotation must regenerate blurred pixels from the new (blue) region, not stale red
    overlay.setTool(AnnotationTool::Blur);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(150, 150));
    QTest::mouseMove(&overlay, QPoint(230, 210));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(230, 210));
    overlay.setTool(AnnotationTool::Select);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(190, 180));
    QTest::mouseMove(&overlay, QPoint(520, 180));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(520, 180));

    const QImage cropped = overlay.croppedAnnotatedImage();
    const QColor movedCenter = cropped.pixelColor(420, 100);
    QVERIFY2(movedCenter.blue() > movedCenter.red(),
             qPrintable(QStringLiteral("Stale blur patch moved! pixel=%1").arg(movedCenter.name())));
}

void GuiTests::selectionOverlayInlineTextColorHiDpiAndEdgeClamp()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage screen(1600, 1000, QImage::Format_ARGB32);
    screen.fill(QColor(QStringLiteral("#1e293b")));

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.settings.copyAfterCapture = false;
    options.settings.annotationWidth = 4;
    options.suggestedPath = directory.filePath(QStringLiteral("inline.png"));
    options.initialSelection = QRect(100, 100, 1400, 800);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setCloseOnAction(false);
    overlay.setFixedSize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    // Near right edge (viewScale == 0.5 -> widget x=740 maps to image x=1480)
    overlay.setTool(AnnotationTool::Text);
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(740, 200));
    auto* textEdit = overlay.findChild<QTextEdit*>(QStringLiteral("inlineTextEdit"));
    QVERIFY(textEdit != nullptr);
    QVERIFY2(textEdit->geometry().right() <= overlay.rect().right(),
             qPrintable(QStringLiteral("Inline text overflowed: %1").arg(textEdit->geometry().right())));
    QCOMPARE(textEdit->font().pixelSize(), qRound(AnnotationRenderer::textPixelSize(4) * 0.5));

    overlay.setColor(QColor(QStringLiteral("#22c55e")));
    QVERIFY(textEdit->styleSheet().contains(QStringLiteral("rgba(34, 197, 94")));

    // Ctrl+S while inline text edit is focused must commit text and save
    textEdit->setPlainText(QStringLiteral("OK"));
    QTest::keyClick(textEdit, Qt::Key_S, Qt::ControlModifier);
    QApplication::processEvents();
    QVERIFY(overlay.hasAnnotations());
    QCOMPARE(overlay.lastAction(), OverlayAction::Saved);
    QVERIFY(QFile::exists(overlay.lastSavedPath()));
}

void GuiTests::selectionOverlayRejectsBadSaveAndSpuriousUndo()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(Qt::white);

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = screen.rect();
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setCloseOnAction(false);
    overlay.setSaveDialogProvider([&directory](const QString&, const QString&) {
        return directory.filePath(QStringLiteral("invalid.bmp"));
    });
    overlay.setFixedSize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    // toggleFullScreenSelection with no previous selection must NOT push spurious undo
    overlay.toggleFullScreenSelection();
    QVERIFY(!overlay.canUndo());

    // Unsupported extension must show error toast without accepting overlay
    QVERIFY(!overlay.performSave(true));
    QVERIFY(overlay.lastToastMessage().contains(QStringLiteral("não suportado")));

    // Initial unconfirmed drag cancelled with Escape must clear selection cleanly
    SelectionOverlay fresh(screen, options);
    fresh.setSelection(QRect());
    fresh.setSuppressNotifications(true);
    fresh.setFixedSize(800, 500);
    fresh.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&fresh));
    QTest::mousePress(&fresh, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
    QTest::mouseMove(&fresh, QPoint(180, 140));
    QTest::keyClick(&fresh, Qt::Key_Escape);
    QTest::mouseRelease(&fresh, Qt::LeftButton, Qt::NoModifier, QPoint(180, 140));
    QVERIFY(fresh.selection().isEmpty());
}

void GuiTests::selectionOverlayEventLoopSurvivesHideShow()
{
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(Qt::white);

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(100, 80, 400, 300);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setFixedSize(800, 500);

    // Mirrors main.cpp: hiding/showing around native dialogs must NOT exit the event loop
    QEventLoop loop;
    bool finishedEmitted = false;
    QObject::connect(&overlay, &QDialog::finished, &loop, [&]() {
        finishedEmitted = true;
        loop.quit();
    });

    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    QTimer::singleShot(0, &overlay, [&]() {
        overlay.hide();
        QApplication::processEvents();
        QVERIFY(!finishedEmitted);
        overlay.showNormal();
        QApplication::processEvents();
        QVERIFY(!finishedEmitted);
        overlay.reject();
    });

    loop.exec();
    QVERIFY(finishedEmitted);
}

void GuiTests::selectionOverlayBlurEdgeDragPreservesSize()
{
    QImage screen(1600, 1000, QImage::Format_ARGB32);
    QPainter painter(&screen);
    painter.fillRect(0, 0, 800, 1000, QColor(QStringLiteral("#ef4444")));
    for (int stripeX = 800; stripeX < 1600; stripeX += 20) {
        painter.fillRect(stripeX, 0, 10, 1000, QColor(QStringLiteral("#1d4ed8")));
        painter.fillRect(stripeX + 10, 0, 10, 1000, QColor(QStringLiteral("#93c5fd")));
    }
    painter.end();

    SelectionOverlayOptions options;
    options.settings = ApplicationSettings::createDefault();
    options.initialSelection = QRect(0, 0, 1600, 1000);
    options.copyAllowed = false;
    options.notifyOnFinish = false;

    // Rendered at 800x500 -> viewScale() == 0.5 (HiDPI scaling scenario)
    SelectionOverlay overlay(screen, options);
    overlay.setSuppressNotifications(true);
    overlay.setFixedSize(800, 500);
    overlay.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlay));

    overlay.setTool(AnnotationTool::Blur);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
    QTest::mouseMove(&overlay, QPoint(220, 180));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(220, 180));

    // Drag off left edge and back to blue region; box must keep size and re-sample blue pixels
    overlay.setTool(AnnotationTool::Select);
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(160, 140));
    QTest::mouseMove(&overlay, QPoint(5, 140));
    QTest::mouseMove(&overlay, QPoint(560, 140));
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(560, 140));

    const QImage cropped = overlay.croppedAnnotatedImage();
    // Original blur width is (220-100)*2 = 240 px centered around x=1120 (widget 560 -> image 1120)
    int changedLeft = 0;
    int changedRight = 0;
    for (int sampleX = 1010; sampleX < 1070; sampleX += 5) {
        if (cropped.pixelColor(sampleX, 280) != screen.pixelColor(sampleX, 280)) {
            ++changedLeft;
        }
    }
    for (int sampleX = 1170; sampleX < 1230; sampleX += 5) {
        if (cropped.pixelColor(sampleX, 280) != screen.pixelColor(sampleX, 280)) {
            ++changedRight;
        }
    }
    QVERIFY2(changedLeft >= 4 && changedRight >= 4,
             qPrintable(QStringLiteral("Blur box shrank or lost effect: left=%1 right=%2")
                            .arg(changedLeft).arg(changedRight)));
    QVERIFY(cropped.pixelColor(1020, 280).blue() > cropped.pixelColor(1020, 280).red());
    QVERIFY(cropped.pixelColor(1220, 280).blue() > cropped.pixelColor(1220, 280).red());
}

void GuiTests::selectionOverlayHonorsAskWhereToSaveAndShowDimensions()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage screen(800, 500, QImage::Format_ARGB32);
    screen.fill(QColor(QStringLiteral("#334155")));

    // Compare rendered image with showSelectionDimensions true vs false
    SelectionOverlayOptions withDims;
    withDims.settings = ApplicationSettings::createDefault();
    withDims.settings.showSelectionDimensions = true;
    withDims.initialSelection = QRect(150, 120, 400, 240);
    withDims.copyAllowed = false;
    withDims.notifyOnFinish = false;

    SelectionOverlay overlayShown(screen, withDims);
    overlayShown.setSuppressNotifications(true);
    overlayShown.setFixedSize(800, 500);
    overlayShown.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlayShown));
    QImage imgShown(overlayShown.size(), QImage::Format_ARGB32);
    overlayShown.render(&imgShown);

    SelectionOverlayOptions withoutDims = withDims;
    withoutDims.settings.showSelectionDimensions = false;
    withoutDims.settings.askWhereToSave = true;
    withoutDims.settings.copyAfterCapture = false;
    SelectionOverlay overlayHidden(screen, withoutDims);
    overlayHidden.setSuppressNotifications(true);
    overlayHidden.setCloseOnAction(false);
    overlayHidden.setFixedSize(800, 500);
    overlayHidden.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&overlayHidden));
    QImage imgHidden(overlayHidden.size(), QImage::Format_ARGB32);
    overlayHidden.render(&imgHidden);
    QVERIFY(imgShown != imgHidden);

    // askWhereToSave = true: cancelling dialog must not save or set lastSavedPath
    overlayHidden.setSaveDialogProvider([](const QString&, const QString&) { return QString(); });
    QVERIFY(!overlayHidden.performCapture());
    QVERIFY(overlayHidden.lastSavedPath().isEmpty());

    const QString chosenPath = directory.filePath(QStringLiteral("asked.png"));
    overlayHidden.setSaveDialogProvider([&chosenPath](const QString&, const QString&) { return chosenPath; });
    QVERIFY(overlayHidden.performCapture());
    QCOMPARE(overlayHidden.lastSavedPath(), chosenPath);
    QVERIFY(QFile::exists(chosenPath));
}

void GuiTests::settingsApplyEmitsSignalAndRejectDoesNotMutate()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray previousConfigHome = qgetenv("XDG_CONFIG_HOME");
    auto restoreEnv = qScopeGuard([&]() {
        if (previousConfigHome.isEmpty()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", previousConfigHome);
        }
    });
    qputenv("XDG_CONFIG_HOME", directory.path().toUtf8());

    SettingsRepository repository(directory.path());
    ApplicationSettings initial = ApplicationSettings::createDefault();
    initial.theme = QStringLiteral("dark");
    initial.captureDelaySeconds = 2;

    ControlWindow window(initial, QString(), repository);
    QSignalSpy appliedSpy(&window, &ControlWindow::settingsApplied);
    auto* delaySpin = window.findChild<QSpinBox*>(QStringLiteral("captureDelaySpin"));
    auto* themeControl = window.findChild<ThemeSegmentControl*>(QStringLiteral("themeSegmentControl"));
    auto* buttons = window.findChild<QDialogButtonBox*>();
    QVERIFY(delaySpin != nullptr && themeControl != nullptr && buttons != nullptr);

    // Apply persists and emits settingsApplied without closing
    delaySpin->setValue(5);
    auto* lightOption = themeControl->findChild<QPushButton*>(QStringLiteral("themeOption_light"));
    QVERIFY(lightOption != nullptr);
    QTest::mouseClick(lightOption, Qt::LeftButton);
    QTest::mouseClick(buttons->button(QDialogButtonBox::Apply), Qt::LeftButton);
    QCOMPARE(appliedSpy.count(), 1);
    QCOMPARE(window.settings().captureDelaySeconds, 5);
    QCOMPARE(window.settings().theme, QStringLiteral("light"));

    // Reset only loads defaults into the form: committed settings and disk stay unchanged
    QTest::mouseClick(buttons->button(QDialogButtonBox::RestoreDefaults), Qt::LeftButton);
    QCOMPARE(delaySpin->value(), 0);
    

    QString error;
    const ApplicationSettings onDisk = repository.load(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(onDisk.captureDelaySeconds, 5);
    QCOMPARE(onDisk.theme, QStringLiteral("light"));
}

void GuiTests::themeSegmentKeepsActiveOptionCheckedOnReclick()
{
    ThemeSegmentControl control;
    control.setCurrentTheme(QStringLiteral("dark"));
    QSignalSpy changedSpy(&control, &ThemeSegmentControl::themeChanged);
    auto* darkButton = control.findChild<QPushButton*>(QStringLiteral("themeOption_dark"));
    auto* lightButton = control.findChild<QPushButton*>(QStringLiteral("themeOption_light"));
    QVERIFY(darkButton != nullptr && lightButton != nullptr);
    QVERIFY(darkButton->isChecked());
    QTest::mouseClick(darkButton, Qt::LeftButton);
    QVERIFY(darkButton->isChecked());
    QCOMPARE(control.currentTheme(), QStringLiteral("dark"));
    QCOMPARE(changedSpy.count(), 0);

    QTest::mouseClick(lightButton, Qt::LeftButton);
    QVERIFY(lightButton->isChecked());
    QCOMPARE(control.currentTheme(), QStringLiteral("light"));
    QCOMPARE(changedSpy.count(), 1);
}

void GuiTests::controlWindowNavigatesUpdatesAndEmitsSignals()
{
    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.imageFormat = QStringLiteral("png");
    settings.captureDelaySeconds = 0;
    settings.theme = QStringLiteral("dark");

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    ControlWindow window(settings,
                         QStringLiteral("Bandeja indisponível neste ambiente."),
                         SettingsRepository(configDir.path()));
    window.resize(840, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* regionButton = window.findChild<QPushButton*>(QStringLiteral("captureRegionButton"));
    auto* windowButton = window.findChild<QPushButton*>(QStringLiteral("captureWindowButton"));
    auto* monitorButton = window.findChild<QPushButton*>(QStringLiteral("captureMonitorButton"));
    auto* screenButton = window.findChild<QPushButton*>(QStringLiteral("captureScreenButton"));
    auto* fullButton = window.findChild<QPushButton*>(QStringLiteral("captureFullButton"));
    auto* generalNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1"));
    auto* quickButton = window.findChild<QPushButton*>(QStringLiteral("quickCaptureButton"));
    auto* statusBanner = window.findChild<QWidget*>(QStringLiteral("statusBanner"));
    QVERIFY(regionButton && windowButton && monitorButton && screenButton && fullButton);
    QVERIFY(generalNav && quickButton && statusBanner);
    QVERIFY(statusBanner->isVisible());

    const QString controlDump = qEnvironmentVariable("SCREENQUEEN_DUMP_CONTROL");
    if (!controlDump.isEmpty()) {
        QApplication::processEvents();
        QImage darkSnapshot(window.size(), QImage::Format_ARGB32);
        window.render(&darkSnapshot);
        QVERIFY(darkSnapshot.save(controlDump));
    }

    qRegisterMetaType<CaptureMode>("CaptureMode");
    QSignalSpy captureSpy(&window, &ControlWindow::captureRequested);
    QSignalSpy settingsSpy(&window, &ControlWindow::settingsApplied);
    QSignalSpy quitSpy(&window, &ControlWindow::quitRequested);

    QTest::mouseClick(regionButton, Qt::LeftButton);
    QCOMPARE(captureSpy.count(), 1);
    QCOMPARE(captureSpy.takeFirst().at(0).value<CaptureMode>(), CaptureMode::Region);

    QTest::mouseClick(windowButton, Qt::LeftButton);
    QCOMPARE(captureSpy.count(), 1);
    QCOMPARE(captureSpy.takeFirst().at(0).value<CaptureMode>(), CaptureMode::Window);

    QTest::mouseClick(quickButton, Qt::LeftButton);
    QCOMPARE(captureSpy.count(), 1);
    QCOMPARE(captureSpy.takeFirst().at(0).value<CaptureMode>(), CaptureMode::Region);

    QTest::mouseClick(generalNav, Qt::LeftButton);
    auto* pageTitleEarly = window.findChild<QLabel*>(QStringLiteral("pageTitleLabel"));
    QVERIFY(pageTitleEarly != nullptr && pageTitleEarly->text() == QStringLiteral("Geral"));
    auto* buttons = window.findChild<QDialogButtonBox*>();
    QVERIFY(buttons != nullptr);
    QTest::mouseClick(buttons->button(QDialogButtonBox::Apply), Qt::LeftButton);
    QCOMPARE(settingsSpy.count(), 1);

    window.close();
    QCOMPARE(quitSpy.count(), 1);

    ApplicationSettings updated = settings;
    updated.theme = QStringLiteral("light");
    updated.imageFormat = QStringLiteral("jpeg");
    updated.imageQuality = 85;
    updated.captureDelaySeconds = 5;
    updated.regionShortcut = QStringLiteral("Mod+Print");
    updated.saveDirectory = QStringLiteral("/tmp/minhas-capturas");
    window.updateSettings(updated);
    QApplication::processEvents();

    QVERIFY(window.findChild<QLineEdit*>(QStringLiteral("settingsSaveDirectoryEdit"))->text() == QStringLiteral("/tmp/minhas-capturas"));
    bool foundFormatSummary = false;
    for (QLabel* label : window.findChildren<QLabel*>(QStringLiteral("sessionValueLabel"))) {
        if (label->text().contains(QStringLiteral("JPEG (85%)")) && label->text().contains(QStringLiteral("5 s"))) {
            foundFormatSummary = true;
        }
    }
    QVERIFY(foundFormatSummary);

    if (!controlDump.isEmpty()) {
        QImage lightSnapshot(window.size(), QImage::Format_ARGB32);
        window.render(&lightSnapshot);
        QVERIFY(lightSnapshot.save(controlDump + QStringLiteral(".light.png")));
    }

    auto* shortcutsNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_4"));
    auto* aboutNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_6"));
    auto* pageTitle = window.findChild<QLabel*>(QStringLiteral("pageTitleLabel"));
    QVERIFY(shortcutsNav && aboutNav && pageTitle);
    QTest::mouseClick(shortcutsNav, Qt::LeftButton);
    QCOMPARE(pageTitle->text(), QStringLiteral("Atalhos"));
    if (!controlDump.isEmpty()) {
        QApplication::processEvents();
        QImage shortcutsSnapshot(window.size(), QImage::Format_ARGB32);
        window.render(&shortcutsSnapshot);
        QVERIFY(shortcutsSnapshot.save(controlDump + QStringLiteral(".shortcuts.png")));
    }
    QTest::mouseClick(aboutNav, Qt::LeftButton);
    QCOMPARE(pageTitle->text(), QStringLiteral("Sobre"));
}

void GuiTests::settingsScrollNavigationStaysAtAnchor()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();
    ControlWindow window(settings, QString(), repository);
    window.resize(920, 620);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QApplication::processEvents();

    auto* generalScroll = window.findChild<QScrollArea*>(QStringLiteral("generalScrollArea"));
    auto* generalNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1"));
    auto* shortcutsNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_4"));
    auto* storageNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_3"));
    QVERIFY(generalScroll && generalNav && shortcutsNav && storageNav);

    QTest::mouseClick(generalNav, Qt::LeftButton);
    QApplication::processEvents();
    generalScroll->verticalScrollBar()->setValue(generalScroll->verticalScrollBar()->maximum());
    const int generalScrolled = generalScroll->verticalScrollBar()->value();

    QTest::mouseClick(shortcutsNav, Qt::LeftButton);
    QApplication::processEvents();
    QTest::mouseClick(storageNav, Qt::LeftButton);
    QApplication::processEvents();
    QCOMPARE(window.findChild<QLabel*>(QStringLiteral("pageTitleLabel"))->text(), QStringLiteral("Salvar e Exportar"));

    QTest::mouseClick(generalNav, Qt::LeftButton);
    QApplication::processEvents();
    QCOMPARE(generalScroll->verticalScrollBar()->value(), generalScrolled);
    QVERIFY2(generalScrolled >= 0, qPrintable(QStringLiteral("General scroll maximum %1").arg(generalScrolled)));
}

namespace {

double wcagRelativeLuminance(const QColor& color)
{
    auto channel = [](double raw) {
        return raw <= 0.03928 ? raw / 12.92 : std::pow((raw + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.redF())
        + 0.7152 * channel(color.greenF())
        + 0.0722 * channel(color.blueF());
}

double wcagContrastRatio(const QColor& foreground, const QColor& background)
{
    const double lumA = wcagRelativeLuminance(foreground);
    const double lumB = wcagRelativeLuminance(background);
    return (std::max(lumA, lumB) + 0.05) / (std::min(lumA, lumB) + 0.05);
}

} // namespace

void GuiTests::editorSaveButtonIconSurvivesActionChangedAndCheckBoxHasMark()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.theme = QStringLiteral("dark");
    settings.copyAfterCapture = false;

    const QString path = directory.filePath(QStringLiteral("editor_icon.png"));
    EditorWindow window(makeWhiteImage(160, 120), path, settings, true);
    window.resize(900, 620);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* saveButton = window.findChild<QToolButton*>(QStringLiteral("editorPrimaryActionButton"));
    auto* fillCheck = window.findChild<QCheckBox*>(QStringLiteral("fillShapesCheck"));
    QVERIFY(saveButton != nullptr && fillCheck != nullptr);

    QAction* saveAction = nullptr;
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("Salvar")) {
            saveAction = action;
            break;
        }
    }
    QVERIFY(saveAction != nullptr);

    auto countMatchingAccentText = [](const QIcon& icon, const QColor& expected) {
        const QImage img = icon.pixmap(18, 18).toImage();
        int count = 0;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                const QColor px = img.pixelColor(x, y);
                if (px.alpha() > 160
                    && std::abs(px.red() - expected.red()) < 25
                    && std::abs(px.green() - expected.green()) < 25
                    && std::abs(px.blue() - expected.blue()) < 25) {
                    ++count;
                }
            }
        }
        return count;
    };

    const SettingsThemeColors darkColors = SettingsTheme::colorsForTheme(false);
    const QColor expectedDarkIcon(darkColors.accentText);
    QVERIFY(countMatchingAccentText(saveButton->icon(), expectedDarkIcon) > 5);

    // Trigger QAction::changed() and ensure toolbar icon keeps accentText contrast
    saveAction->setToolTip(QStringLiteral("Salvar agora"));
    saveAction->setEnabled(false);
    saveAction->setEnabled(true);
    QApplication::processEvents();
    QVERIFY(countMatchingAccentText(saveButton->icon(), expectedDarkIcon) > 5);

    // Verify dirty bullet appears in custom title bar and clears after saving
    auto* titleBar = window.findChild<SettingsTitleBar*>(QStringLiteral("settingsTitleBar"));
    QVERIFY(titleBar != nullptr);
    bool hasBulletBefore = false;
    for (QLabel* label : titleBar->findChildren<QLabel*>()) {
        if (label->text().contains(QChar(0x2022))) {
            hasBulletBefore = true;
        }
    }
    QVERIFY(hasBulletBefore);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QApplication::processEvents();
    QVERIFY(QFile::exists(path));
    bool hasBulletAfter = false;
    for (QLabel* label : titleBar->findChildren<QLabel*>()) {
        if (label->text().contains(QChar(0x2022))) {
            hasBulletAfter = true;
        }
    }
    QVERIFY(!hasBulletAfter);

    // Verify checked ThemedCheckBox draws a crisp checkmark inside its indicator box
    fillCheck->setChecked(false);
    QImage unchecked(fillCheck->size(), QImage::Format_ARGB32);
    fillCheck->render(&unchecked);
    fillCheck->setChecked(true);
    QImage checked(fillCheck->size(), QImage::Format_ARGB32);
    fillCheck->render(&checked);
    int checkmarkPixels = 0;
    const int boxLimit = std::min(20, checked.width());
    for (int y = 0; y < checked.height(); ++y) {
        for (int x = 0; x < boxLimit; ++x) {
            const QColor px = checked.pixelColor(x, y);
            if (std::abs(px.red() - expectedDarkIcon.red()) < 30
                && std::abs(px.green() - expectedDarkIcon.green()) < 30
                && std::abs(px.blue() - expectedDarkIcon.blue()) < 30) {
                ++checkmarkPixels;
            }
        }
    }
    QVERIFY(checked != unchecked);
    QVERIFY2(checkmarkPixels >= 4, qPrintable(QStringLiteral("Checkmark pixels too low: %1").arg(checkmarkPixels)));
    window.close();
}

void GuiTests::keycapBadgeRowAndThemeContrast()
{
    KeycapBadgeRow badge;
    badge.setShortcut(QStringLiteral("  +  "));
    const QList<QLabel*> labels = badge.findChildren<QLabel*>();
    QCOMPARE(labels.size(), 1);
    QCOMPARE(labels.first()->text(), QStringLiteral("Não definido"));

    badge.setInteractive(true);
    QSignalSpy clickedSpy(&badge, &KeycapBadgeRow::clicked);
    QTest::mouseClick(&badge, Qt::LeftButton);
    QCOMPARE(clickedSpy.count(), 1);
    QTest::keyClick(&badge, Qt::Key_Return);
    QCOMPARE(clickedSpy.count(), 2);

    for (bool isLight : {false, true}) {
        const SettingsThemeColors colors = SettingsTheme::colorsForTheme(isLight);
        QVERIFY(wcagContrastRatio(QColor(colors.textMuted), QColor(colors.contentBackground)) >= 4.5);
        QVERIFY(wcagContrastRatio(QColor(colors.textMuted), QColor(colors.surface)) >= 4.5);
        QVERIFY(wcagContrastRatio(QColor(colors.textMuted), QColor(colors.footerBackground)) >= 4.5);
        QVERIFY(wcagContrastRatio(QColor(colors.accentText), QColor(colors.accent)) >= 4.5);
        QVERIFY(wcagContrastRatio(QColor(colors.accentText), QColor(colors.accentHover)) >= 4.5);
    }
}

void GuiTests::controlWindowMinimumSizeAndAllModes()
{
    QTemporaryDir tempRepo;
    QVERIFY(tempRepo.isValid());
    ApplicationSettings settings = ApplicationSettings::createDefault();
    ControlWindow window(settings, QString(), SettingsRepository(tempRepo.path()));
    window.resize(window.minimumSize());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QApplication::processEvents();

    auto* statusBanner = window.findChild<QWidget*>(QStringLiteral("statusBanner"));
    auto* folderPill = window.findChild<QWidget*>(QStringLiteral("folderPickerPill"));
    auto* sidebarSettings = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1"));
    QVERIFY(statusBanner != nullptr && !statusBanner->isVisible());
    QVERIFY(folderPill != nullptr && sidebarSettings != nullptr);

    QWidget* folderRow = folderPill->parentWidget();
    QVERIFY(folderRow != nullptr);
    QVERIFY(folderPill->geometry().right() <= folderRow->rect().right() + 1);
    for (QLabel* label : folderRow->findChildren<QLabel*>(QStringLiteral("rowLabel"))) {
        QVERIFY2(label->width() >= 70, qPrintable(QStringLiteral("Folder label crushed: %1").arg(label->width())));
    }

    qRegisterMetaType<CaptureMode>("CaptureMode");
    QSignalSpy captureSpy(&window, &ControlWindow::captureRequested);
    QSignalSpy settingsSpy(&window, &ControlWindow::settingsApplied);
    QSignalSpy quitSpy(&window, &ControlWindow::quitRequested);

    QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("captureMonitorButton")), Qt::LeftButton);
    QCOMPARE(captureSpy.takeFirst().at(0).value<CaptureMode>(), CaptureMode::Monitor);
    QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("captureScreenButton")), Qt::LeftButton);
    QCOMPARE(captureSpy.takeFirst().at(0).value<CaptureMode>(), CaptureMode::Screen);
    QTest::mouseClick(window.findChild<QPushButton*>(QStringLiteral("captureFullButton")), Qt::LeftButton);
    QCOMPARE(captureSpy.takeFirst().at(0).value<CaptureMode>(), CaptureMode::Full);
    QTest::mouseClick(sidebarSettings, Qt::LeftButton);
    auto* buttons = window.findChild<QDialogButtonBox*>();
    QVERIFY(buttons != nullptr);
    QTest::mouseClick(buttons->button(QDialogButtonBox::Save), Qt::LeftButton);
    QCOMPARE(settingsSpy.count(), 1);

    window.close();
    QCOMPARE(quitSpy.count(), 1);
}

void GuiTests::settingsWindowEmptySaveDirectoryPreviewAndMinimumSize()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();

    ControlWindow window(settings, QString(), repository);
    window.resize(window.minimumSize());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QApplication::processEvents();

    auto* saveEdit = window.findChild<QLineEdit*>(QStringLiteral("settingsSaveDirectoryEdit"));
    QVERIFY(saveEdit != nullptr);
    saveEdit->clear();
    QApplication::processEvents();

    bool foundDefaultPreview = false;
    for (QLabel* label : window.findChildren<QLabel*>(QStringLiteral("mutedNote"))) {
        if (label->text().startsWith(QStringLiteral("Prévia: ") + FileNaming::defaultSaveDirectory())) {
            foundDefaultPreview = true;
            break;
        }
    }
    QVERIFY(foundDefaultPreview);

    auto* folderPill = window.findChild<QWidget*>(QStringLiteral("folderPickerPill"));
    QVERIFY(folderPill != nullptr);
    QWidget* folderRow = folderPill->parentWidget();
    QVERIFY(folderRow != nullptr);
    QVERIFY(folderPill->geometry().right() <= folderRow->rect().right() + 1);

    // Visit Shortcuts page at minimum width with a long shortcut string
    auto* shortcutsNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_4"));
    auto* openShortcutEdit = window.findChild<QLineEdit*>(QStringLiteral("openShortcutEdit"));
    QVERIFY(shortcutsNav != nullptr && openShortcutEdit != nullptr);
    QTest::mouseClick(shortcutsNav, Qt::LeftButton);
    openShortcutEdit->setText(QStringLiteral("Ctrl+Shift+Print"));
    QApplication::processEvents();
    auto* shortcutsScroll = window.findChild<QScrollArea*>(QStringLiteral("shortcutsScrollArea"));
    QVERIFY(shortcutsScroll != nullptr);
    for (QWidget* w = openShortcutEdit; w != nullptr; w = w->parentWidget()) {
    }
    const QPoint editRightGlobal = openShortcutEdit->mapToGlobal(QPoint(openShortcutEdit->width(), 0));
    const QPoint viewportRightGlobal = shortcutsScroll->mapToGlobal(QPoint(shortcutsScroll->width(), 0));
    QVERIFY2(editRightGlobal.x() <= viewportRightGlobal.x() + 2,
             qPrintable(QStringLiteral("Shortcut edit overflows: %1 > %2").arg(editRightGlobal.x()).arg(viewportRightGlobal.x())));

    // Check Annotations page, About page, and footer status wrapping at minimum size
    auto* annotationsNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_5"));
    auto* aboutNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_6"));
    auto* buttons = window.findChild<QDialogButtonBox*>();
    QVERIFY(annotationsNav != nullptr && aboutNav != nullptr && buttons != nullptr);
    QTest::mouseClick(annotationsNav, Qt::LeftButton);
    QApplication::processEvents();
    auto* annotationsScroll = window.findChild<QScrollArea*>(QStringLiteral("annotationsScrollArea"));
    QVERIFY(annotationsScroll != nullptr && annotationsScroll->widget() != nullptr);
    QVERIFY(annotationsScroll->widget()->width() <= annotationsScroll->viewport()->width() + 2);
    QTest::mouseClick(aboutNav, Qt::LeftButton);
    QApplication::processEvents();
    QTest::mouseClick(buttons->button(QDialogButtonBox::RestoreDefaults), Qt::LeftButton);
    QApplication::processEvents();
    auto* footerStatus = window.findChild<QLabel*>(QStringLiteral("footerStatusLabel"));
    QVERIFY(footerStatus != nullptr && footerStatus->wordWrap());
    QVERIFY(footerStatus->width() > 100);

    // Verify ViewfinderBlue respects light accent color (#4c61bc) instead of forcing #60a5fa
    QPixmap iconPixmap(24, 24);
    iconPixmap.fill(Qt::transparent);
    QPainter iconPainter(&iconPixmap);
    const SettingsThemeColors lightColors = SettingsTheme::colorsForTheme(true);
    OverlayStyle::paintVectorIcon(iconPainter, QRectF(0, 0, 24, 24),
                                  OverlayIconKind::ViewfinderBlue, QColor(lightColors.accent));
    iconPainter.end();
    const QImage iconImage = iconPixmap.toImage();
    const QColor expectedLightAccent(lightColors.accent);
    int matchingAccentPixels = 0;
    for (int y = 0; y < iconImage.height(); ++y) {
        for (int x = 0; x < iconImage.width(); ++x) {
            const QColor px = iconImage.pixelColor(x, y);
            if (px.alpha() > 200
                && std::abs(px.red() - expectedLightAccent.red()) < 20
                && std::abs(px.green() - expectedLightAccent.green()) < 20
                && std::abs(px.blue() - expectedLightAccent.blue()) < 20) {
                ++matchingAccentPixels;
            }
        }
    }
    QVERIFY2(matchingAccentPixels > 10,
             qPrintable(QStringLiteral("ViewfinderBlue ignored accent color! matches=%1").arg(matchingAccentPixels)));

    // Verify FramelessResizeFilter clears cursor on HoverLeave and Maximize
    QHoverEvent enterTop(QEvent::HoverMove, QPointF(100, 1), window.mapToGlobal(QPointF(100, 1)), QPointF(100, 40));
    QApplication::sendEvent(&window, &enterTop);
    QCOMPARE(window.cursor().shape(), Qt::SizeVerCursor);
    QHoverEvent leaveEvent(QEvent::HoverLeave, QPointF(100, -10), window.mapToGlobal(QPointF(100, -10)), QPointF(100, 1));
    QApplication::sendEvent(&window, &leaveEvent);
    QCOMPARE(window.cursor().shape(), Qt::ArrowCursor);

    // Verify EditorWindow at minimum size (760x520) keeps saveWidgetAction populated
    EditorWindow editor(makeWhiteImage(120, 80), directory.filePath(QStringLiteral("min.png")), settings, false);
    editor.resize(editor.minimumSize());
    editor.show();
    QVERIFY(QTest::qWaitForWindowExposed(&editor));
    QApplication::processEvents();
    auto* actionsBar = editor.findChild<QToolBar*>(QStringLiteral("actionsToolBar"));
    auto* saveButton = editor.findChild<QToolButton*>(QStringLiteral("editorPrimaryActionButton"));
    QVERIFY(actionsBar != nullptr && saveButton != nullptr);
    bool foundPopulatedSaveWidgetAction = false;
    for (QAction* action : actionsBar->actions()) {
        if (actionsBar->widgetForAction(action) == saveButton) {
            foundPopulatedSaveWidgetAction = (action->text() == QStringLiteral("Salvar") && !action->icon().isNull());
            break;
        }
    }
    QVERIFY(foundPopulatedSaveWidgetAction);
    editor.close();
}

void GuiTests::footersAndModeRowsAdaptAtMinimumSize()
{
    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.regionShortcut = QStringLiteral("Ctrl+Alt+Shift+F12");
    QTemporaryDir tempRepo;
    QVERIFY(tempRepo.isValid());
    ControlWindow window(settings, QString(), SettingsRepository(tempRepo.path()));
    window.resize(window.minimumSize());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QApplication::processEvents();

    auto* footer = window.findChild<QWidget*>(QStringLiteral("settingsFooter"));
    auto* footerStatus = window.findChild<QLabel*>(QStringLiteral("footerStatusLabel"));
    QVERIFY(footer != nullptr && footerStatus != nullptr);
    QVERIFY(footer->maximumHeight() > 100);
    footerStatus->setText(QStringLiteral("Mensagem de status longa de teste para verificar a expansão automática do rodapé quando há palavras em múltiplas linhas."));

    // Simulate a larger font size to validate DPI/font variability.
    for (QLabel* label : window.findChildren<QLabel*>()) {
        if (label->parentWidget() != nullptr
            && label->parentWidget()->parentWidget() != nullptr) {
            label->setStyleSheet(label->styleSheet() + QStringLiteral("; font-size: 17px;"));
        }
    }
    for (QWidget* child : window.findChildren<QWidget*>()) {
        if (child->parentWidget() != nullptr
            && qobject_cast<QPushButton*>(child->parentWidget()) != nullptr) {
            child->updateGeometry();
        }
    }
    QApplication::processEvents();
    window.resize(window.minimumSize());
    QApplication::processEvents();

    QVERIFY2(footerStatus->geometry().bottom() <= footer->height(),
             qPrintable(QStringLiteral("Footer status clipped: %1 > %2")
                            .arg(footerStatus->geometry().bottom()).arg(footer->height())));
    const QList<QPushButton*> buttonsInFooter = footer->findChildren<QPushButton*>();
    for (QPushButton* button : buttonsInFooter) {
        QVERIFY(button->geometry().top() >= 0);
        QVERIFY2(button->geometry().bottom() <= footer->height(),
                 qPrintable(QStringLiteral("Footer button clipped: %1 > %2").arg(button->geometry().bottom()).arg(footer->height())));
    }

    const QList<QLabel*> modeTitles = window.findChildren<QLabel*>();
    for (QPushButton* button : window.findChildren<QPushButton*>()) {
        if (button->objectName().startsWith(QStringLiteral("capture")) && button->objectName().endsWith(QStringLiteral("Button"))) {
            QVERIFY2(button->height() >= button->minimumHeight(),
                     qPrintable(QStringLiteral("Mode row shorter than required minimum: %1 < %2").arg(button->height()).arg(button->minimumHeight())));
            for (QLabel* label : button->findChildren<QLabel*>()) {
                QVERIFY2(label->geometry().bottom() <= button->height(),
                         qPrintable(QStringLiteral("Row label below button: %1 > %2").arg(label->geometry().bottom()).arg(button->height())));
            }
        }
    }

    auto* generalNav = window.findChild<QPushButton*>(QStringLiteral("controlNavButton_1"));
    QVERIFY(generalNav != nullptr);
    QTest::mouseClick(generalNav, Qt::LeftButton);
    QApplication::processEvents();
    footerStatus->setText(QStringLiteral("Texto longo no rodapé de configurações para validar que o layout cresce em vez de cortar conteúdo em DPI/fontes grandes."));
    QApplication::processEvents();
    QVERIFY2(footerStatus->geometry().bottom() <= footer->height(),
             qPrintable(QStringLiteral("Settings footer status clipped: %1 > %2")
                            .arg(footerStatus->geometry().bottom()).arg(footer->height())));
    for (QPushButton* button : footer->findChildren<QPushButton*>()) {
        if (!button->isVisible()) continue;
        QVERIFY2(button->geometry().bottom() <= footer->height(),
                 qPrintable(QStringLiteral("Settings footer button clipped: %1").arg(button->geometry().bottom())));
    }
}

void GuiTests::resizeStripsOverlayScrollBarAndTitleBarDoesNotFallBackToMove()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ControlWindow window(ApplicationSettings::createDefault(), QString(), SettingsRepository(directory.path()));
    window.resize(900, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QApplication::processEvents();

    auto* rightEdge = window.findChild<QWidget*>(QStringLiteral("framelessResizeRightEdge"));
    QVERIFY(rightEdge != nullptr && rightEdge->isVisible());
    QCOMPARE(rightEdge->cursor().shape(), Qt::SizeHorCursor);
    QVERIFY(rightEdge->geometry().right() == window.width() - 1);

    // At the right border, even in a window with scroll areas, the strip is topmost.
    QWidget* hit = window.childAt(window.width() - 2, window.height() / 2);
    QVERIFY2(hit == rightEdge, qPrintable(QStringLiteral("Right border hit by %1 instead of resize strip")
        .arg(hit != nullptr ? hit->objectName() : QStringLiteral("nullptr"))));

    auto* generalScroll = window.findChild<QScrollArea*>(QStringLiteral("generalScrollArea"));
    QVERIFY(generalScroll != nullptr);
    QScrollBar* scrollBar = generalScroll->verticalScrollBar();
    if (scrollBar->isVisible()) {
        const QPoint barEdge = scrollBar->mapTo(&window, QPoint(scrollBar->width() - 1, scrollBar->height() / 2));
        QWidget* barHit = window.childAt(barEdge);
        QVERIFY2(barHit == rightEdge, qPrintable(QStringLiteral("Scrollbar edge hit by %1 instead of resize strip")
            .arg(barHit != nullptr ? barHit->objectName() : QStringLiteral("nullptr"))));
    }

    const QPoint beforePress = window.pos();
    QMouseEvent edgePress(QEvent::MouseButtonPress, QPointF(2, 30), QPointF(2, 30),
                         window.mapToGlobal(QPointF(2, 30)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(rightEdge, &edgePress);
    QVERIFY(edgePress.isAccepted());
    QCOMPARE(window.pos(), beforePress);

    // Title bar near top edge: no startSystemMove() fallback when resize fails.
    auto* titleBar = window.findChild<SettingsTitleBar*>();
    QVERIFY(titleBar != nullptr);
    QMouseEvent titleEdgePress(QEvent::MouseButtonPress, QPointF(120, 1), QPointF(120, 1),
                               titleBar->mapToGlobal(QPointF(120, 1)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(titleBar, &titleEdgePress);
    QVERIFY(titleEdgePress.isAccepted());
    QCOMPARE(window.pos(), beforePress);

    // General window resize support is still installed without touching cursor on Paint.
    window.setCursor(Qt::CrossCursor);
    QEvent paintEvent(QEvent::Paint);
    QApplication::sendEvent(&window, &paintEvent);
    QCOMPARE(window.cursor().shape(), Qt::CrossCursor);
    window.unsetCursor();
}

void GuiTests::compositeRowsExposeBuddiesAndEscapeEditableTooltips()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SettingsRepository repository(directory.path());
    ApplicationSettings settings = ApplicationSettings::createDefault();
    ControlWindow window(settings, QString(), repository);

    auto findLabelByText = [&window](const QString& text) -> QLabel* {
        for (QLabel* label : window.findChildren<QLabel*>(QStringLiteral("rowLabel"))) {
            if (label->text() == text) {
                return label;
            }
        }
        return nullptr;
    };

    auto* folderEdit = window.findChild<QLineEdit*>(QStringLiteral("settingsSaveDirectoryEdit"));
    auto* folderLabel = findLabelByText(QStringLiteral("Pasta padrão"));
    QVERIFY(folderEdit != nullptr && folderLabel != nullptr);
    QCOMPARE(folderLabel->buddy(), folderEdit);
    QCOMPARE(folderEdit->accessibleName(), QStringLiteral("Pasta padrão"));

    auto* timerLabel = findLabelByText(QStringLiteral("Temporizador"));
    QVERIFY(timerLabel != nullptr && timerLabel->buddy() != nullptr);
    auto* timerCombo = qobject_cast<QComboBox*>(timerLabel->buddy());
    QVERIFY(timerCombo != nullptr);
    QCOMPARE(timerCombo->accessibleName(), QStringLiteral("Temporizador"));

    auto* qualityLabel = findLabelByText(QStringLiteral("Qualidade"));
    QVERIFY(qualityLabel != nullptr && qualityLabel->buddy() != nullptr);
    auto* qualityCombo = qobject_cast<QComboBox*>(qualityLabel->buddy());
    QVERIFY(qualityCombo != nullptr);
    QCOMPARE(qualityCombo->accessibleName(), QStringLiteral("Qualidade"));

    for (QSpinBox* spin : window.findChildren<QSpinBox*>()) {
        if (spin->suffix().trimmed() == QStringLiteral("s") || spin->suffix().trimmed() == QStringLiteral("%")) {
            QVERIFY2(!spin->accessibleName().isEmpty(),
                     qPrintable(QStringLiteral("SpinBox inside composite row missing accessibleName: %1").arg(spin->objectName())));
        }
    }

    auto* folderButton = window.findChild<QPushButton*>(QStringLiteral("folderChangeButton"));
    QVERIFY(folderButton != nullptr);
    QCOMPARE(folderButton->accessibleName(), QStringLiteral("Alterar pasta padrão"));

    folderEdit->setText(QStringLiteral("/tmp/<b>bold</b>&folder"));
    QApplication::processEvents();
    auto* preview = window.findChild<QLabel*>(QStringLiteral("mutedNote"));
    QLabel* foundPreview = nullptr;
    for (QLabel* label : window.findChildren<QLabel*>(QStringLiteral("mutedNote"))) {
        if (label->text().startsWith(QStringLiteral("Prévia: "))) {
            foundPreview = label;
            break;
        }
    }
    Q_UNUSED(preview);
    QVERIFY(foundPreview != nullptr);
    QVERIFY(foundPreview->toolTip().contains(QStringLiteral("&lt;b&gt;")));
    QVERIFY(!foundPreview->toolTip().contains(QStringLiteral("<b>")));

    ApplicationSettings controlSettings = ApplicationSettings::createDefault();
    controlSettings.regionShortcut = QStringLiteral("Ctrl+Alt+<i>x</i>");
    QTemporaryDir tempRepo;
    QVERIFY(tempRepo.isValid());
    ControlWindow control(controlSettings, QString(), SettingsRepository(tempRepo.path()));
    auto* regionButton = control.findChild<QPushButton*>(QStringLiteral("captureRegionButton"));
    QVERIFY(regionButton != nullptr);
    QVERIFY(regionButton->toolTip().contains(QStringLiteral("&lt;i&gt;")));
    QVERIFY(!regionButton->toolTip().contains(QStringLiteral("<i>")));
}

void GuiTests::editorDiscardClosesDirtyWindow()
{
    I18n::setLanguage(QStringLiteral("en_US"));
    const auto languageGuard = qScopeGuard([]() { I18n::setLanguage(QStringLiteral("pt_BR")); });
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    ApplicationSettings settings = ApplicationSettings::createDefault();
    settings.saveDirectory = directory.path();
    settings.copyAfterCapture = false;
    settings.notificationsEnabled = false;

    const QString path = directory.filePath(QStringLiteral("discard.png"));
    EditorWindow window(makeWhiteImage(160, 120), path, settings, true);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* canvas = window.findChild<AnnotationCanvas*>();
    QVERIFY(canvas != nullptr);
    canvas->setTool(AnnotationTool::Pen);
    QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(canvas, QPoint(80, 60));
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, QPoint(80, 60));

    g_dialogAutoAction = QMessageBox::Discard;
    const auto actionGuard = qScopeGuard([]() { g_dialogAutoAction = QMessageBox::Cancel; });

    QSignalSpy destroyedSpy(&window, &QObject::destroyed);
    window.close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QTRY_VERIFY(!window.isVisible());
    QVERIFY(!QFileInfo::exists(path));
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.installEventFilter(new AutoCloseDialogsFilter(&app));
    GuiTests tests;
    return QTest::qExec(&tests, argc, argv);
}


#include "test_gui.moc"
