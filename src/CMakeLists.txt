cmake_minimum_required(VERSION 3.25)
project(dotnet-manager LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF) # Strict conformance, no GNU/MSVC extensions
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(APP_TARGET dotnet-manager)
set(APP_ID io.github.wheat32.DotnetManager)

# 6.7 is a hard floor, not a preference:
#   - QStandardPaths::GenericStateLocation arrived in 6.7 (the log directory)
#   - QStyleHints::colorScheme() arrived in 6.5 (following the desktop theme)
find_package(Qt6 6.7 REQUIRED COMPONENTS
        Core
        Gui
        Widgets
        Network
        Svg
)

find_package(Qt6 COMPONENTS LinguistTools QUIET)

# ---------------------------------------------------------------------------
# Color-locked icon variants.
#
# The bundled Bootstrap icons are drawn with fill="currentColor", which
# IconUtils patches at runtime. Stylesheet images cannot go through that path,
# so the handful of icons referenced from a .qss need a copy with a real color
# baked in. Generating them here rather than checking them in means they
# cannot drift out of sync when an icon is swapped for a new one.
#
# The app icon does NOT go through this: it is full color already, so it is
# installed as-is rather than having a color substituted into it.
# ---------------------------------------------------------------------------
set(GENERATED_ICON_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GENERATED_ICON_DIR})

# source icon | output name | color
set(ICON_VARIANTS
        "chevron-down.svg|chevron-down-dark.svg|#e6e9ef"
        "chevron-down.svg|chevron-down-light.svg|#1d2430"
        "chevron-right.svg|chevron-right-dark.svg|#e6e9ef"
        "chevron-right.svg|chevron-right-light.svg|#1d2430"
        # The check sits on top of the accent fill, so it takes the color that
        # reads against the accent rather than against the window. Both themes
        # fill with purple, so both want white - the two names are kept because
        # style_light.qss is generated from style_dark.qss by rewriting
        # "-dark.svg" to "-light.svg".
        "check2.svg|check2-on-accent-dark.svg|#ffffff"
        "check2.svg|check2-on-accent-light.svg|#ffffff"
)

set(GENERATED_ICON_ENTRIES "")
foreach(VARIANT IN LISTS ICON_VARIANTS)
    string(REPLACE "|" ";" VARIANT_PARTS ${VARIANT})
    list(GET VARIANT_PARTS 0 VARIANT_SOURCE)
    list(GET VARIANT_PARTS 1 VARIANT_OUTPUT)
    list(GET VARIANT_PARTS 2 VARIANT_COLOR)

    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/assets/${VARIANT_SOURCE} VARIANT_CONTENT)
    string(REPLACE "currentColor" "${VARIANT_COLOR}" VARIANT_CONTENT "${VARIANT_CONTENT}")
    file(WRITE ${GENERATED_ICON_DIR}/${VARIANT_OUTPUT} "${VARIANT_CONTENT}")

    string(APPEND GENERATED_ICON_ENTRIES
            "        <file>${VARIANT_OUTPUT}</file>\n")
endforeach()

# Paths inside a .qrc are relative to the .qrc itself, so this has to live
# alongside the files it lists.
file(WRITE ${GENERATED_ICON_DIR}/generated.qrc
        "<!DOCTYPE RCC>\n<RCC version=\"1.0\">\n    <qresource prefix=\"/generated\">\n"
        "${GENERATED_ICON_ENTRIES}"
        "    </qresource>\n</RCC>\n")

# Copied to the app-id name at install time; a desktop launcher looks the icon
# up by the Icon= field, which must match the file's basename.
set(APP_ICON_FILE ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.svg)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/assets/app-icon.svg ${APP_ICON_FILE} COPYONLY)

# ---------------------------------------------------------------------------
# Desktop entry. Generated so the Exec and Icon fields cannot drift from the
# target and app-id set above.
# ---------------------------------------------------------------------------
set(DESKTOP_FILE ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.desktop)
file(WRITE ${DESKTOP_FILE}
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=.NET Manager\n"
        "GenericName=.NET SDK Manager\n"
        "Comment=Install and switch between .NET SDKs and runtimes\n"
        "Exec=${APP_TARGET}\n"
        "Icon=${APP_ID}\n"
        "Terminal=false\n"
        "Categories=Development;Building;\n"
        "Keywords=dotnet;.NET;SDK;runtime;workload;\n"
        "StartupNotify=true\n"
        "StartupWMClass=${APP_TARGET}\n"
)

set(SOURCES
        main.cpp
        appConfig.h
        appConfig.cpp
        appVersion.h
        appVersion.cpp
        debug.h
        fileLogger.h
        fileLogger.cpp
        iconUtils.h
        iconUtils.cpp
        themeManager.h
        themeManager.cpp
        uiDensity.h
        uiDensity.cpp
        mainWindow.h
        mainWindow.cpp
        core/commandRunner.h
        core/commandRunner.cpp
        core/defaultSdk.h
        core/defaultSdk.cpp
        core/dotnetPaths.h
        core/dotnetPaths.cpp
        core/dotnetVersion.h
        core/dotnetVersion.cpp
        core/elevation.h
        core/elevation.cpp
        core/installRunner.h
        core/installRunner.cpp
        core/installedCatalog.h
        core/installedCatalog.cpp
        core/operationPhase.h
        core/operationPhase.cpp
        core/packageManager.h
        core/packageManager.cpp
        core/releaseCatalog.h
        core/releaseCatalog.cpp
        core/updatePlan.h
        core/updatePlan.cpp
        core/workloadManager.h
        core/workloadManager.cpp
        panels/availablePanel.h
        panels/availablePanel.cpp
        panels/installedPanel.h
        panels/installedPanel.cpp
        panels/workloadsPanel.h
        panels/workloadsPanel.cpp
        dialogs/aboutDialog.h
        dialogs/aboutDialog.cpp
        dialogs/componentSelectDialog.h
        dialogs/componentSelectDialog.cpp
        dialogs/packageRemoveDialog.h
        dialogs/packageRemoveDialog.cpp
        dialogs/setDefaultDialog.h
        dialogs/setDefaultDialog.cpp
        dialogs/settingsDialog.h
        dialogs/settingsDialog.cpp
        dialogs/updatePlanDialog.h
        dialogs/updatePlanDialog.cpp
        widgets/barberProgress.h
        widgets/elidaLabel.h
        widgets/infoBanner.h
        widgets/labelFit.h
        widgets/numberSpinner.h
        widgets/operationLog.h
        widgets/operationStatus.h
        widgets/svgIconButton.h
        widgets/toastNotification.h
        widgets/toggleSwitch.h
        widgets/toggleSwitch.cpp
        widgets/toggleWithStatus.h
        resources.qrc
        ${GENERATED_ICON_DIR}/generated.qrc
)

add_executable(${APP_TARGET} ${SOURCES})

if(Qt6LinguistTools_FOUND)
    qt_add_translations(${APP_TARGET}
            TS_FILES
            i18n/dotnet-manager_en.ts
            RESOURCE_PREFIX "/i18n"
            NO_GENERATE_PLURALS_TS_FILE
    )
else()
    message(WARNING "Qt6LinguistTools not found - translations will not be compiled.")
endif()

target_link_libraries(${APP_TARGET} PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::Svg
)

install(TARGETS ${APP_TARGET}
        RUNTIME DESTINATION bin
)

# Microsoft's installer script, shipped alongside the binary so it can be
# executed from a path the user cannot write to. InstallRunner prefers this
# copy and only falls back to extracting the embedded one when it is missing.
install(PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/dotnet-install.sh
        DESTINATION share/dotnet-manager
)

install(FILES ${DESKTOP_FILE}
        DESTINATION share/applications
)

install(FILES ${APP_ICON_FILE}
        DESTINATION share/icons/hicolor/scalable/apps
)

install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../${APP_ID}.metainfo.xml
        DESTINATION share/metainfo
)
