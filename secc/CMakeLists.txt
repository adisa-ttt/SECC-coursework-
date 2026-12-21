cmake_minimum_required(VERSION 3.5)

project(SECC VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)

set(PROJECT_SOURCES
        main.cpp
        mainwindow.cpp
        mainwindow.h
        mainwindow.ui
        collector/LogCollector.h
        collector/LogCollector.cpp
        collector/DockerEventCollector.h
        collector/DockerEventCollector.cpp
        collector/CollectorMode.h
        collector/CollectorMode.cpp
        analysis/ContainerExitRule.h
        analysis/ContainerExitRule.cpp
        analysis/DockerEventAnalyzer.h
        analysis/DockerEventAnalyzer.cpp
        reports/ContainerReport.h
        reports/ContainerReport.cpp
        storage/JournalDirectory.cpp
        storage/JournalDirectory.h
        storage/EventJournal.h
        storage/EventJournal.cpp
        auth/JournalLogin.h
        auth/JournalLogin.cpp
)

qt_add_executable(SECC
    MANUAL_FINALIZATION
    ${PROJECT_SOURCES}
    suspiciousjournaldialog.h suspiciousjournaldialog.cpp suspiciousjournaldialog.ui
    mainwindow_journal.cpp
    analysis/ServiceParser.h
    analysis/ServiceParser.cpp
    services/nginx/CMakeLists.txt
    services/EventWindow.h
    collector/CollectorMode.h
    collector/CollectorMode.cpp
    storage/JournalOperationLock.h

)

target_link_libraries(SECC PRIVATE Qt6::Widgets OpenSSL::Crypto)

include(GNUInstallDirs)

target_compile_definitions(SECC PRIVATE SECC_INSTALLED_PARSERS="${CMAKE_INSTALL_FULL_LIBDIR}/secc/parsers")

option(SECC_BUILD_NGINX "Build the Nginx service parser" ON)
if(SECC_BUILD_NGINX)
    add_subdirectory(services/nginx)
    add_dependencies(SECC secc_nginx)
endif()

install(TARGETS SECC
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

qt_finalize_executable(SECC)
