# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 HandsomeTurtle0307
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License.

cmake_minimum_required(VERSION 3.21)

project(MysticTurtle VERSION 4.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent)

qt_standard_project_setup()

set(MYSTIC_TURTLE_SOURCES
    main.cpp
    mainwindow.cpp
    mainwindow.h

    src/Theme.cpp
    src/Theme.h
    src/IconFactory.cpp
    src/IconFactory.h
    src/SampleData.cpp
    src/SampleData.h

    src/account/AccountManager.cpp
    src/account/AccountManager.h
    src/account/AccountDialog.cpp
    src/account/AccountDialog.h
    src/account/ExternalAuth.cpp
    src/account/ExternalAuth.h
    src/account/AuthlibInjector.cpp
    src/account/AuthlibInjector.h

    src/network/DownloadTask.cpp
    src/network/DownloadTask.h
    src/network/DownloadManager.cpp
    src/network/DownloadManager.h
    src/network/RacingJsonRequest.cpp
    src/network/RacingJsonRequest.h
    src/network/EasyTierProcess.cpp
    src/network/EasyTierProcess.h
    src/network/MojangMirror.cpp
    src/network/MojangMirror.h

    src/minecraft/VersionParser.cpp
    src/minecraft/VersionParser.h
    src/minecraft/GameInstaller.cpp
    src/minecraft/GameInstaller.h
    src/minecraft/GameLauncher.cpp
    src/minecraft/GameLauncher.h
    src/minecraft/JavaRuntimeInstaller.cpp
    src/minecraft/JavaRuntimeInstaller.h
    src/minecraft/LoaderDownloader.cpp
    src/minecraft/LoaderDownloader.h
    src/minecraft/ModpackInstaller.cpp
    src/minecraft/ModpackInstaller.h
    src/minecraft/VersionManifest.cpp
    src/minecraft/VersionManifest.h
    src/minecraft/MinecraftPaths.cpp
    src/minecraft/MinecraftPaths.h
    src/minecraft/LocalVersionScanner.cpp
    src/minecraft/LocalVersionScanner.h

    src/platform/WindowEffects.cpp
    src/platform/WindowEffects.h

    src/widgets/AccentButton.cpp
    src/widgets/AccentButton.h
    src/widgets/AnimatedStackedWidget.cpp
    src/widgets/AnimatedStackedWidget.h
    src/widgets/AnimePortraitWidget.cpp
    src/widgets/AnimePortraitWidget.h
    src/widgets/AvatarWidget.cpp
    src/widgets/AvatarWidget.h
    src/widgets/BackgroundStore.cpp
    src/widgets/BackgroundStore.h
    src/widgets/CardWidget.cpp
    src/widgets/CardWidget.h
    src/widgets/DialogBackground.cpp
    src/widgets/DialogBackground.h
    src/widgets/HeaderBar.cpp
    src/widgets/HeaderBar.h
    src/widgets/LogoMark.cpp
    src/widgets/LogoMark.h
    src/widgets/ModernInputs.cpp
    src/widgets/ModernInputs.h
    src/widgets/ModernSelectionDialog.cpp
    src/widgets/ModernSelectionDialog.h
    src/widgets/LoadingIndicator.cpp
    src/widgets/LoadingIndicator.h
    src/widgets/ModsDrawer.cpp
    src/widgets/ModsDrawer.h
    src/widgets/NavButton.cpp
    src/widgets/NavButton.h
    src/widgets/NavigationBar.cpp
    src/widgets/NavigationBar.h
    src/widgets/SearchField.cpp
    src/widgets/SearchField.h
    src/widgets/ToggleSwitch.cpp
    src/widgets/ToggleSwitch.h
    src/widgets/TurtleAnimationWidget.cpp
    src/widgets/TurtleAnimationWidget.h
    src/widgets/VersionCard.cpp
    src/widgets/VersionCard.h
    src/widgets/WindowButton.cpp
    src/widgets/WindowButton.h

    src/pages/HomePage.cpp
    src/pages/HomePage.h
    src/pages/HomeNewsWidget.cpp
    src/pages/HomeNewsWidget.h
    src/pages/HomeStatusWidget.cpp
    src/pages/HomeStatusWidget.h
    src/pages/HomeWidgetBoard.cpp
    src/pages/HomeWidgetBoard.h
    src/pages/VersionSelectPage.cpp
    src/pages/VersionSelectPage.h
    src/pages/LoaderSetupView.cpp
    src/pages/LoaderSetupView.h
    src/pages/DownloadCenterPage.cpp
    src/pages/DownloadCenterPage.h
    src/pages/DownloadGamePage.cpp
    src/pages/DownloadGamePage.h
    src/pages/DownloadModsPage.cpp
    src/pages/DownloadModsPage.h
    src/pages/SettingsPage.cpp
    src/pages/SettingsPage.h
    src/pages/MorePage.cpp
    src/pages/MorePage.h
    src/pages/MultiplayerPage.cpp
    src/pages/MultiplayerPage.h
    src/pages/DonationPage.cpp
    src/pages/DonationPage.h
    src/pages/AboutPage.cpp
    src/pages/AboutPage.h

    src/settings/GlobalSettings.cpp
    src/settings/GlobalSettings.h
    src/settings/VersionSettings.cpp
    src/settings/VersionSettings.h
    src/settings/VersionSettingsDialog.cpp
    src/settings/VersionSettingsDialog.h
    src/settings/GlobalSettingsWidget.cpp
    src/settings/GlobalSettingsWidget.h
)

qt_add_executable(Mystic-Turtle-Launcher
    WIN32
    MACOSX_BUNDLE
    ${MYSTIC_TURTLE_SOURCES}
)

qt_add_resources(Mystic-Turtle-Launcher donation_assets
    PREFIX "/assets"
    BASE assets
    FILES
        assets/donation-qr.png
        assets/portrait-maid.png
        assets/portrait-white-hoodie.png
        assets/portrait-red.png
        assets/portrait-pink.png
        assets/portrait-blue-hat.png
        assets/portrait-pink-teddy.png
        assets/portrait-black-ponytail.png
        assets/portrait-twintails.png
        assets/portrait-black-dress.png
        assets/portrait-white-hoodie-2.png
        assets/portrait-pink-tee.png
        assets/portrait-eyes.json
)

target_include_directories(Mystic-Turtle-Launcher
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/minecraft
        ${CMAKE_CURRENT_SOURCE_DIR}/src/network
        ${CMAKE_CURRENT_SOURCE_DIR}/src/pages
        ${CMAKE_CURRENT_SOURCE_DIR}/src/platform
        ${CMAKE_CURRENT_SOURCE_DIR}/src/settings
        ${CMAKE_CURRENT_SOURCE_DIR}/src/widgets
)

target_compile_definitions(Mystic-Turtle-Launcher PRIVATE
    MYSTIC_TURTLE_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(Mystic-Turtle-Launcher
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::Concurrent
)

if(WIN32)
    target_compile_definitions(Mystic-Turtle-Launcher PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
    target_link_libraries(Mystic-Turtle-Launcher PRIVATE dwmapi shell32 iphlpapi)
endif()

if(MINGW)
    # 复制 MinGW 运行时 DLL 到输出目录，避免直接从 Qt Creator 或资源管理器启动时
    # 因 PATH 缺少编译器 bin 目录而报找不到 libstdc++-6.dll / libgcc_s_seh-1.dll。
    get_filename_component(MYSTIC_TURTLE_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_dll libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${MYSTIC_TURTLE_MINGW_BIN}/${runtime_dll}")
            add_custom_command(TARGET Mystic-Turtle-Launcher POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${MYSTIC_TURTLE_MINGW_BIN}/${runtime_dll}"
                    "$<TARGET_FILE_DIR:Mystic-Turtle-Launcher>/${runtime_dll}"
            )
        endif()
    endforeach()
endif()

if(WIN32 AND TARGET Qt6::windeployqt)
    # 把 Qt 运行时与平台插件部署到输出目录，避免 Qt Creator 运行环境未包含 Qt bin
    # 或加载到其他版本的 Qt DLL 导致入口点缺失。
    add_custom_command(TARGET Mystic-Turtle-Launcher POST_BUILD
        COMMAND $<TARGET_FILE:Qt6::windeployqt>
            --no-translations
            --no-compiler-runtime
            --no-system-d3d-compiler
            --no-opengl-sw
            "$<TARGET_FILE:Mystic-Turtle-Launcher>"
        COMMENT "Deploying Qt runtime next to Mystic-Turtle-Launcher"
        VERBATIM
    )
endif()

if(MSVC)
    target_compile_options(Mystic-Turtle-Launcher PRIVATE /utf-8 /W3)
else()
    target_compile_options(Mystic-Turtle-Launcher PRIVATE
        -Wall -Wextra -Wpedantic
        -finput-charset=UTF-8
        -fexec-charset=UTF-8
    )
endif()

set_target_properties(Mystic-Turtle-Launcher PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

install(TARGETS Mystic-Turtle-Launcher
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET Mystic-Turtle-Launcher
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
