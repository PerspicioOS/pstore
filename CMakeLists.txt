cmake_minimum_required(VERSION 3.21)
project(PStore VERSION 0.1.10 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(PSTORE_BUILD_TESTS "Compilar os testes automáticos" ON)
option(PSTORE_BUILD_BACKEND "Compilar o pstore-backend (AppStream e libflatpak)" ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Concurrent Gui Network Qml Quick QuickControls2 Sql DBus)
find_package(PkgConfig REQUIRED)
include(GNUInstallDirs)
qt_standard_project_setup(REQUIRES 6.7)

add_compile_options(-Wall -Wextra)

# ---------- pstore-backend: programa auxiliar, sem Qt e sem privilégios ----------
if(PSTORE_BUILD_BACKEND)
    pkg_check_modules(BACKEND REQUIRED IMPORTED_TARGET appstream>=1.0 flatpak>=1.14 gio-unix-2.0 sqlite3)
    find_package(Threads REQUIRED)
    add_executable(pstore-backend
        src/backend/main.cpp src/backend/index.cpp src/backend/catalogsource.cpp
        src/backend/grouping.cpp src/backend/installed.cpp src/backend/flatpakops.cpp)
    set_target_properties(pstore-backend PROPERTIES AUTOMOC OFF)
    target_compile_definitions(pstore-backend PRIVATE PSTORE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(pstore-backend PRIVATE PkgConfig::BACKEND Threads::Threads)
    install(TARGETS pstore-backend RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
endif()

# ---------- Núcleo: catálogo, PackageKit, AppImages (sem interface) ----------
add_library(pstorecore STATIC
    src/core/catalog.h src/core/catalog.cpp
    src/core/nativecatalog.h src/core/nativecatalog.cpp
    src/core/packagekit.h src/core/packagekit.cpp
    src/core/backendprocess.h src/core/backendprocess.cpp
    src/core/appimagefile.h src/core/appimagefile.cpp
    src/core/appimagelibrary.h src/core/appimagelibrary.cpp
    src/core/filelisting.h src/core/filelisting.cpp)
target_include_directories(pstorecore PUBLIC src)
target_compile_definitions(pstorecore PUBLIC PSTORE_VERSION="${PROJECT_VERSION}"
    PSTORE_LIBEXECDIR="${CMAKE_INSTALL_FULL_LIBEXECDIR}")
target_link_libraries(pstorecore PUBLIC Qt6::Core Qt6::Sql Qt6::DBus)

# ---------- Aplicativo ----------
qt_add_executable(pstore src/main.cpp)
qt_add_qml_module(pstore
    URI PStore
    VERSION 1.0
    DEPENDENCIES QtQuick
    SOURCES
        src/app/settings.h src/app/settings.cpp
        src/app/store.h src/app/store.cpp
        src/app/applistmodel.h src/app/applistmodel.cpp
        src/app/appimages.h src/app/appimages.cpp
        src/app/filebrowser.h src/app/filebrowser.cpp
        src/app/application.h src/app/application.cpp
        src/app/singleinstance.h src/app/singleinstance.cpp
        src/app/iconprovider.h src/app/iconprovider.cpp
        src/app/glyphprovider.h src/app/glyphprovider.cpp
        src/app/network.h
    QML_FILES
        qml/Main.qml
        qml/SettingsWindow.qml
        qml/pages/HomePage.qml qml/pages/BrowsePage.qml qml/pages/DetailsPage.qml
        qml/pages/NativePage.qml qml/pages/AppImagesPage.qml qml/pages/UpdatesPage.qml
        qml/dialogs/PlanDialog.qml qml/dialogs/ErrorDialog.qml qml/dialogs/ImportDialog.qml qml/dialogs/FilePicker.qml
        qml/controls/Glyph.qml qml/controls/IconButton.qml qml/controls/ActionButton.qml qml/controls/AppIcon.qml
        qml/controls/FormatTag.qml qml/controls/ChoicePill.qml qml/controls/AppCard.qml
        qml/controls/AppGrid.qml qml/controls/ListRow.qml qml/controls/OperationBar.qml
        qml/controls/PageScroll.qml qml/controls/SectionTitle.qml
        qml/controls/OptionSelector.qml qml/controls/SettingRow.qml qml/controls/SettingSwitch.qml
)
# Um arquivo por aplicativo nativo, com o nome do pacote (veja src/core/nativecatalog.cpp)
file(GLOB NATIVE_ICONS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/native/*.svg")
qt_add_resources(pstore icons PREFIX "/pstore/icons" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons"
    FILES assets/icons/pstore.svg ${NATIVE_ICONS})
qt_add_resources(pstore data PREFIX "/pstore" BASE "${CMAKE_CURRENT_SOURCE_DIR}/data" FILES data/native.json)
target_include_directories(pstore PRIVATE src src/app)
target_link_libraries(pstore PRIVATE pstorecore Qt6::Concurrent Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick
    Qt6::QuickControls2 Qt6::Sql Qt6::DBus)

# A aparência vem do módulo QML Perspicio.UI (pacote qml6-module-perspicio-ui), instalado no
# sistema como biblioteca compartilhada. A PStore não leva cópia dela.

# ---------- Instalação ----------
install(TARGETS pstore RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/pstore.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.perspicioos.pstore.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES docs/pstore.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES assets/icons/pstore.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 16 22 24 32 48 64 128 256)
    install(FILES assets/icons/pstore-${size}.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps RENAME pstore.png)
endforeach()

if(PSTORE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
