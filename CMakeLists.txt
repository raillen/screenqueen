cmake_minimum_required(VERSION 3.21)

project(ScreenQueen VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets)
if (UNIX AND NOT APPLE)
    find_package(Qt6 6.4 REQUIRED COMPONENTS DBus)
endif()

add_library(screenqueen_core STATIC
    src/core/ApplicationSettings.cpp
    src/core/DesktopIntegration.cpp
    src/core/DesktopEnvironment.cpp
    src/core/CompositorClient.cpp
    src/core/PlatformCapture.cpp
    src/core/PlatformShortcuts.cpp
    src/core/FileNaming.cpp
    src/core/ImageFileWriter.cpp
    src/core/ImageStyling.cpp
    src/core/I18n.cpp
    src/core/NiriClient.cpp
    src/core/NiriConfiguration.cpp
    src/core/ProcessRunner.cpp
    src/core/ScrollStitcher.cpp
    src/core/ScrollCaptureSession.cpp
    src/core/ShortcutInstaller.cpp
    src/core/CaptureService.cpp
)

target_include_directories(screenqueen_core PUBLIC src)
target_link_libraries(screenqueen_core PUBLIC Qt6::Core Qt6::Gui)
if (TARGET Qt6::DBus)
    target_link_libraries(screenqueen_core PUBLIC Qt6::DBus)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Test)

add_library(screenqueen_gui STATIC
    src/gui/AnnotationCanvas.cpp
    src/gui/AnnotationDocument.cpp
    src/gui/ColorPickerPopover.cpp
    src/gui/ControlWindow.cpp
    src/gui/EditorWindow.cpp
    src/gui/OverlayToolbar.cpp
    src/gui/SaveFileDialog.cpp
    src/gui/ScrollCaptureIndicator.cpp
    src/gui/SelectionOverlay.cpp
    src/gui/SettingsWidgets.cpp
    src/gui/SettingsPanel.cpp
    src/gui/TrayApplication.cpp
)

target_link_libraries(screenqueen_gui PUBLIC screenqueen_core Qt6::Widgets)

if (WIN32)
    add_executable(screenqueen WIN32
        src/main.cpp
        resources/resources.qrc
    )
elseif (APPLE)
    add_executable(screenqueen MACOSX_BUNDLE
        src/main.cpp
        resources/resources.qrc
    )
    set_target_properties(screenqueen PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "ScreenQueen"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.raillen.screenqueen"
    )
else()
    add_executable(screenqueen
        src/main.cpp
        resources/resources.qrc
    )
endif()

target_link_libraries(screenqueen PRIVATE screenqueen_gui)

install(TARGETS screenqueen RUNTIME DESTINATION bin)
install(FILES resources/screenqueen.desktop DESTINATION share/applications)
install(FILES resources/screenqueen.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES resources/screenqueen.png DESTINATION share/icons/hicolor/512x512/apps)
install(FILES translations/pt_BR.yaml translations/en_US.yaml DESTINATION share/screenqueen/translations)

enable_testing()

add_executable(screenqueen_tests
    tests/test_core.cpp
    resources/resources.qrc
)

target_link_libraries(screenqueen_tests PRIVATE screenqueen_core Qt6::Test)
add_test(NAME screenqueen_tests COMMAND screenqueen_tests)

add_executable(screenqueen_gui_tests
    tests/test_gui.cpp
    resources/resources.qrc
)

target_link_libraries(screenqueen_gui_tests PRIVATE screenqueen_gui Qt6::Test)
add_test(NAME screenqueen_gui_tests COMMAND screenqueen_gui_tests)
set_tests_properties(screenqueen_tests PROPERTIES TIMEOUT 90)
set_tests_properties(screenqueen_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
