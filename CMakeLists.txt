cmake_minimum_required(VERSION 3.24)
project(scan-app VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)

option(SCAN_APP_REQUIRE_KSANECORE "Fail configure if KSaneCore6 is not found" OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network DBus Test)

if(SCAN_APP_REQUIRE_KSANECORE)
    find_package(KSaneCore6 REQUIRED)
else()
    find_package(KSaneCore6 QUIET)
endif()

if(KSaneCore6_FOUND)
    message(STATUS "KSaneCore6 found: enabling KSaneCoreBackend")
else()
    message(WARNING "KSaneCore6 not found: building without KSaneCoreBackend (scanimage and fake backends remain available)")
endif()

add_library(scan-app-core STATIC
    src/model/Batch.h
    src/model/Batch.cpp
    src/model/BatchListModel.h
    src/model/BatchListModel.cpp
    src/scan/ScannerBackend.h
    src/scan/ScannerBackend.cpp
    src/scan/ScanimageBackend.h
    src/scan/ScanimageBackend.cpp
    src/scan/FakeScannerBackend.h
    src/scan/FakeScannerBackend.cpp
    src/ocr/OcrService.h
    src/ocr/OcrService.cpp
    src/pdf/PdfaPipeline.h
    src/pdf/PdfaPipeline.cpp
    src/upload/WebDavConfig.h
    src/upload/WebDavConfig.cpp
    src/upload/WebDavUploader.h
    src/upload/WebDavUploader.cpp
    src/notify/Notifier.h
    src/notify/Notifier.cpp
    src/jobs/JobList.h
    src/jobs/JobList.cpp
    src/scanbd/EventWatcher.h
    src/scanbd/EventWatcher.cpp
)

if(KSaneCore6_FOUND)
    target_sources(scan-app-core PRIVATE
        src/scan/KSaneCoreBackend.h
        src/scan/KSaneCoreBackend.cpp
    )
    target_compile_definitions(scan-app-core PUBLIC HAVE_KSANECORE=1)
    target_link_libraries(scan-app-core PUBLIC KSane6::Core)
endif()

target_include_directories(scan-app-core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(scan-app-core PUBLIC
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
)

target_compile_options(scan-app-core PRIVATE -Wall -Wextra)

add_executable(scan-app
    src/main.cpp
    src/app/ScanApplication.h
    src/app/ScanApplication.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/ThumbnailStrip.h
    src/ui/ThumbnailStrip.cpp
    src/ui/PagePreview.h
    src/ui/PagePreview.cpp
    src/ui/JobsDock.h
    src/ui/JobsDock.cpp
)

target_link_libraries(scan-app PRIVATE scan-app-core)
target_compile_options(scan-app PRIVATE -Wall -Wextra)

install(TARGETS scan-app
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES packaging/scan-app.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES packaging/scan-app.service
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/user
)

install(PROGRAMS packaging/scan-action.sh
    DESTINATION ${CMAKE_INSTALL_DATADIR}/scan-app
)

enable_testing()

add_executable(scan-app-tests
    tests/test_main.cpp
    tests/test_batch.cpp
    tests/test_ocr_pdfa.cpp
    tests/test_webdav.cpp
    tests/test_events.cpp
)

target_compile_definitions(scan-app-tests PRIVATE
    SCAN_APP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(scan-app-tests PRIVATE
    scan-app-core
    Qt6::Test
)
target_compile_options(scan-app-tests PRIVATE -Wall -Wextra)

add_test(NAME scan-app-tests COMMAND scan-app-tests)
