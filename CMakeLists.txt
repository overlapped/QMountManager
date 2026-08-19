cmake_minimum_required(VERSION 3.10)
project(QMountManager VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 COMPONENTS Core Widgets REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MOUNT REQUIRED mount)

add_library(QMountManager
    src/qmountmanager.cpp
    src/mountworker.cpp
    include/qmountmanager.h
)

target_include_directories(QMountManager
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        ${MOUNT_INCLUDE_DIRS}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(QMountManager
    Qt6::Core
    ${MOUNT_LIBRARIES}
)

set_source_files_properties(include/qmountmanager.h PROPERTIES
    SKIP_AUTOMOC OFF
)

add_executable(mount_demo
    examples/main.cpp
)

target_link_libraries(mount_demo
    QMountManager
    Qt6::Widgets
)

target_include_directories(mount_demo
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

install(TARGETS QMountManager
    EXPORT QMountManagerTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/QMountManager
    FILES_MATCHING PATTERN "*.h"
)

install(EXPORT QMountManagerTargets
    FILE QMountManagerConfig.cmake
    NAMESPACE QMountManager::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QMountManager
)

option(BUILD_TESTS "Build tests" OFF)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "QMountManager ${PROJECT_VERSION}")
message(STATUS "  Qt: ${Qt5_VERSION}")
message(STATUS "  Mount: ${MOUNT_VERSION}")
message(STATUS "  Install prefix: ${CMAKE_INSTALL_PREFIX}")
