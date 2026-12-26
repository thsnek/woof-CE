cmake_minimum_required(VERSION 3.16)
project(VelqiOS VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)
include(CheckIPOSupported)

option(VELQI_ENABLE_LTO "Enable Link-Time Optimization for Release builds" ON)
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
    add_compile_options(-O2 -pipe -ffunction-sections -fdata-sections -fomit-frame-pointer)
    add_link_options(-Wl,--gc-sections -Wl,--as-needed -Wl,-O1)
    if(VELQI_ENABLE_LTO)
        check_ipo_supported(RESULT velqi_lto_ok OUTPUT velqi_lto_err)
        if(velqi_lto_ok)
            set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
            message(STATUS "Velqi OS: LTO enabled")
        else()
            message(STATUS "Velqi OS: LTO unavailable (${velqi_lto_err})")
        endif()
    endif()
endif()

find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets Svg Network X11Extras)
find_package(PkgConfig REQUIRED)
pkg_check_modules(X11 REQUIRED x11 xext)

add_subdirectory(bootsplash)
add_subdirectory(libs/velqi)
add_subdirectory(desktop/shell)
add_subdirectory(desktop/lock)
add_subdirectory(desktop/notify)

add_subdirectory(apps/files)
add_subdirectory(apps/settings)
add_subdirectory(apps/terminal)
add_subdirectory(apps/store)
add_subdirectory(apps/sysmon)
add_subdirectory(apps/notes)
add_subdirectory(apps/gallery)
add_subdirectory(apps/calc)
add_subdirectory(apps/clock)
add_subdirectory(apps/archive)
add_subdirectory(apps/updates)
add_subdirectory(apps/setup)
add_subdirectory(apps/installer)

# Install SVG assets, wallpapers, and GRUB2 boot splash
install(DIRECTORY assets/themes/ DESTINATION share/themes)
install(DIRECTORY assets/icons/ DESTINATION share/velqi/icons)
install(DIRECTORY assets/wallpapers/ DESTINATION share/velqi/wallpapers)
install(DIRECTORY assets/boot/ DESTINATION share/velqi/boot)

# Install session scripts, Openbox config, and desktop entries
install(PROGRAMS desktop/session/velqi-session DESTINATION bin)
install(FILES desktop/session/openbox-rc.xml DESTINATION share/velqi/openbox RENAME rc.xml)
install(DIRECTORY desktop/session/applications/ DESTINATION share/applications)

# Install package, A/B update, network, firewall, installer, and adaptive performance CLI tools
install(PROGRAMS
    tools/velqi-pkg
    tools/velqi-sysupdate
    tools/velqi-perf-apply
    tools/velqi-netmgr
    tools/velqi-firewall
    tools/velqi-install-backend
    DESTINATION bin)
install(FILES tools/ota.pem tools/ota.sh DESTINATION share/velqi)
install(FILES tools/catalog.tsv tools/appstream.json DESTINATION share/velqi)

option(VELQI_TESTS "Build host-side Velqi regression checks" OFF)
if(VELQI_TESTS)
    enable_testing()
    find_package(Qt5 REQUIRED COMPONENTS Test)
    add_executable(velqi-theme-test tests/theme.cpp)
    target_link_libraries(velqi-theme-test PRIVATE velqi Qt5::Test)
    add_test(NAME theme COMMAND velqi-theme-test)
    set_tests_properties(theme PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(velqi-android-platform-test tests/android_platform.cpp)
    target_link_libraries(velqi-android-platform-test PRIVATE velqi Qt5::Test)
    add_test(NAME android-platform COMMAND velqi-android-platform-test)
    set_tests_properties(android-platform PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;VELQI_ANDROID=1")

    add_test(NAME session COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/session.sh)
endif()
