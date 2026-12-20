cmake_minimum_required(VERSION 3.20)

project(blue-hub
    VERSION 2026.2.6
    DESCRIPTION "Arrera Blue Hub - Gestionnaire d'applications"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -pedantic)

find_package(PkgConfig REQUIRED)
find_package(CURL REQUIRED)

pkg_check_modules(GTKMM REQUIRED IMPORTED_TARGET gtkmm-4.0)
pkg_check_modules(ADWAITA REQUIRED IMPORTED_TARGET libadwaita-1)
pkg_check_modules(LIBARCHIVE REQUIRED IMPORTED_TARGET libarchive)

add_executable(blue-hub
    src/main.cpp
    src/core/flathub_service.cpp
    src/core/abpm_service.cpp
    src/core/archive_icons.cpp
    src/core/process.cpp
    src/ui/main_window.cpp
    src/ui/app_details_modal.cpp
    src/ui/discover_page.cpp
    src/ui/installed_page.cpp
    src/ui/updates_page.cpp
    src/ui/flatpak_permissions_modal.cpp
    src/ui/preferences_modal.cpp
)

target_include_directories(blue-hub PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(blue-hub PRIVATE
    PkgConfig::GTKMM
    PkgConfig::ADWAITA
    PkgConfig::LIBARCHIVE
    CURL::libcurl
)

include(GNUInstallDirs)

install(TARGETS blue-hub
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES data/io.github.arrerasoftware.bluehub.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES data/style.css data/style-dark.css data/os_utilities.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/blue-hub
)

install(DIRECTORY data/icons/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/blue-hub/icons
)

install(FILES data/icons/blue-hub.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps
)

install(FILES data/icons/blue-hub.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps
)
