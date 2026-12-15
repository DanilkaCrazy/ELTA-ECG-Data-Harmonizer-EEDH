cmake_minimum_required(VERSION 3.24)

project(ELTA_Cardio
    VERSION 0.1.0
    DESCRIPTION "ELTA Cardio - research ECG analysis workstation"
    LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(EltaHelpers)

set(ELTA_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(ELTA_BUILD_TESTS "Build the ELTA test suite" ON)
option(ELTA_BUILD_CLI "Build the elta_cli utility" ON)
option(ELTA_BUILD_GUI "Build the ELTA desktop GUI (requires Qt 6)" OFF)
option(ELTA_WITH_HDF5 "Enable the HDF5 signal store adapter" OFF)
option(ELTA_WITH_POSTGRES "Enable the PostgreSQL metadata adapters" OFF)
option(ELTA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

set(ELTA_BUILD_TIMESTAMP "")
string(TIMESTAMP ELTA_BUILD_TIMESTAMP "%Y-%m-%dT%H:%M:%SZ" UTC)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/elta_version.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/include/elta/version.hpp"
    @ONLY)

# ---------------------------------------------------------------------------
# Configuration header (version, enabled optional adapters)
# ---------------------------------------------------------------------------
add_library(elta_config INTERFACE)
target_include_directories(elta_config INTERFACE "${CMAKE_BINARY_DIR}/generated/include")

# ---------------------------------------------------------------------------
# Domain layer: pure C++20, depends on the standard library only
# ---------------------------------------------------------------------------
add_library(elta_domain STATIC
    src/domain/src/types.cpp
    src/domain/src/signal.cpp
    src/domain/src/analysis.cpp
    src/domain/src/time.cpp)
target_include_directories(elta_domain PUBLIC "${ELTA_SRC_DIR}/domain/include")
elta_setup_target(elta_domain)

# ---------------------------------------------------------------------------
# Application layer: use cases and ports (no I/O implementation details)
# ---------------------------------------------------------------------------
add_library(elta_application STATIC
    src/application/src/services.cpp)
target_include_directories(elta_application PUBLIC "${ELTA_SRC_DIR}/application/include")
target_link_libraries(elta_application PUBLIC elta_domain)
elta_setup_target(elta_application)

# ---------------------------------------------------------------------------
# Built-in importers (CSV, WFDB)
# ---------------------------------------------------------------------------
add_library(elta_importers STATIC
    src/adapters/csv/csv_importer.cpp
    src/adapters/wfdb/wfdb_importer.cpp)
target_include_directories(elta_importers PUBLIC "${ELTA_SRC_DIR}/adapters/include")
target_link_libraries(elta_importers PUBLIC elta_application)
elta_setup_target(elta_importers)

# ---------------------------------------------------------------------------
# In-memory repositories (header only) - used by tests and the demo CLI
# ---------------------------------------------------------------------------
add_library(elta_memory INTERFACE)
target_include_directories(elta_memory INTERFACE "${ELTA_SRC_DIR}/adapters/include")
target_link_libraries(elta_memory INTERFACE elta_application)

# ---------------------------------------------------------------------------
# Optional adapters
# ---------------------------------------------------------------------------
if(ELTA_WITH_HDF5)
    find_package(HDF5 REQUIRED COMPONENTS C)
    add_library(elta_hdf5 STATIC src/adapters/hdf5/hdf5_signal_store.cpp)
    target_include_directories(elta_hdf5 PUBLIC "${ELTA_SRC_DIR}/adapters/include")
    target_include_directories(elta_hdf5 PRIVATE ${HDF5_INCLUDE_DIRS})
    target_link_libraries(elta_hdf5 PUBLIC elta_application PRIVATE ${HDF5_LIBRARIES})
    target_compile_definitions(elta_hdf5 PRIVATE ELTA_HAS_HDF5=1)
    elta_setup_target(elta_hdf5)
endif()

if(ELTA_WITH_POSTGRES)
    find_package(PostgreSQL REQUIRED)
    add_library(elta_postgres STATIC src/adapters/postgres/postgres_repositories.cpp)
    target_include_directories(elta_postgres PUBLIC "${ELTA_SRC_DIR}/adapters/include")
    target_link_libraries(elta_postgres PUBLIC elta_application PRIVATE PostgreSQL::PostgreSQL)
    target_compile_definitions(elta_postgres PRIVATE ELTA_HAS_POSTGRES=1)
    elta_setup_target(elta_postgres)
endif()

# ---------------------------------------------------------------------------
# Command line utility
# ---------------------------------------------------------------------------
if(ELTA_BUILD_CLI)
    add_executable(elta_cli src/app/main.cpp)
    target_link_libraries(elta_cli PRIVATE elta_importers elta_memory elta_config)
    elta_setup_target(elta_cli)
endif()

# ---------------------------------------------------------------------------
# Desktop GUI (Qt 6) - disabled until Qt is installed
# ---------------------------------------------------------------------------
if(ELTA_BUILD_GUI)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets)
    set(CMAKE_AUTOMOC ON)
    add_subdirectory(src/gui)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(ELTA_BUILD_TESTS)
    enable_testing()
    add_executable(elta_tests
        tests/main.cpp
        tests/test_framework.cpp
        tests/test_domain.cpp
        tests/test_time.cpp
        tests/test_csv_importer.cpp
        tests/test_wfdb_importer.cpp
        tests/test_services.cpp)
    target_include_directories(elta_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(elta_tests PRIVATE elta_importers elta_memory elta_config)
    elta_setup_target(elta_tests)
    add_test(NAME elta_tests COMMAND elta_tests)
endif()

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------
message(STATUS "ELTA Cardio ${PROJECT_VERSION} (compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION})")
message(STATUS "  tests    : ${ELTA_BUILD_TESTS}")
message(STATUS "  cli      : ${ELTA_BUILD_CLI}")
message(STATUS "  gui      : ${ELTA_BUILD_GUI}")
message(STATUS "  hdf5     : ${ELTA_WITH_HDF5}")
message(STATUS "  postgres : ${ELTA_WITH_POSTGRES}")
