cmake_minimum_required(VERSION 3.24)
project(ELTADataStudio VERSION 0.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(WIN32 AND NOT CMAKE_PREFIX_PATH)
  file(GLOB qt_dirs "C:/Qt/6.*/msvc2022_64")
  if(qt_dirs)
    list(SORT qt_dirs COMPARE NATURAL ORDER DESCENDING)
    list(GET qt_dirs 0 CMAKE_PREFIX_PATH)
  endif()
endif()

find_package(Qt6 6.8.1 REQUIRED COMPONENTS Core Gui Widgets Concurrent Test)

option(ELTA_WITH_ONNX "Enable the native ONNX Runtime model runner" OFF)

file(GLOB_RECURSE ELTA_CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(FILTER ELTA_CORE_SOURCES EXCLUDE REGEX "/src/main\\.cpp$|/app/main\\.cpp$")
file(GLOB_RECURSE ELTA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")

add_library(elta_core STATIC ${ELTA_CORE_SOURCES})
target_include_directories(elta_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(elta_core PUBLIC
  ELTA_WFDB_ADAPTER_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/wfdb_adapter.py"
  ELTA_PERSISTENCE_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/elta_persistence.py"
  ELTA_PTBXL_CSV_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/ptbxl_csv_reader.py"
  ELTA_WORKSPACE_CATALOG_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/workspace_catalog.py"
  ELTA_HDF5_WRITER_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/hdf5_writer.py"
  ELTA_HDF5_VERIFY_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/hdf5_verify.py"
  ELTA_IMPORT_JOURNAL_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/import_journal.py"
  ELTA_DERIVED_SIGNAL_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/python/derived_signal.py")
target_link_libraries(elta_core PUBLIC Qt6::Widgets Qt6::Concurrent)

qt_add_executable(elta WIN32 "${CMAKE_CURRENT_SOURCE_DIR}/src/app/main.cpp")
qt_add_resources(elta res PREFIX / FILES theme.qss theme_light.qss theme_dark.qss)
target_link_libraries(elta PRIVATE elta_core)

if(ELTA_TEST_SOURCES)
  qt_add_executable(elta_tests ${ELTA_TEST_SOURCES})
  target_include_directories(elta_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  target_compile_definitions(elta_tests PRIVATE ELTA_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  set(MITBIH_RECORD "${CMAKE_BINARY_DIR}/data/mitbih/physionet.org/files/mitdb/1.0.0/100")
  if(EXISTS "${MITBIH_RECORD}.hea")
    target_compile_definitions(elta_tests PRIVATE ELTA_MITBIH_RECORD="${MITBIH_RECORD}")
  endif()
  set(CHAPMAN_RECORD "${CMAKE_BINARY_DIR}/data/chapman/physionet.org/files/ecg-arrhythmia/1.0.0/WFDBRecords/01/010/JS00001")
  if(EXISTS "${CHAPMAN_RECORD}.hea")
    target_compile_definitions(elta_tests PRIVATE ELTA_CHAPMAN_RECORD="${CHAPMAN_RECORD}")
  endif()
  set(PTBXL_ROOT "${CMAKE_BINARY_DIR}/data/ptbxl/physionet.org/files/ptb-xl/1.0.3")
  if(EXISTS "${PTBXL_ROOT}/ptbxl_database.csv")
    target_compile_definitions(elta_tests PRIVATE ELTA_PTBXL_ROOT="${PTBXL_ROOT}")
  endif()
  target_link_libraries(elta_tests PRIVATE elta_core Qt6::Test)
  qt_add_resources(elta_tests res_test PREFIX / FILES theme.qss theme_light.qss theme_dark.qss)
  enable_testing()
  add_test(NAME elta_tests COMMAND elta_tests)
endif()

if(ELTA_WITH_ONNX)
  set(ONNX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime" CACHE PATH "ONNX Runtime native package root")
  find_path(ONNX_INCLUDE_DIR onnxruntime_cxx_api.h PATHS "${ONNX_ROOT}/build/native/include" NO_DEFAULT_PATH)
  find_library(ONNX_LIBRARY NAMES onnxruntime PATHS "${ONNX_ROOT}/runtimes/win-x64/native" NO_DEFAULT_PATH)
  if(NOT ONNX_INCLUDE_DIR OR NOT ONNX_LIBRARY)
    message(FATAL_ERROR "ELTA_WITH_ONNX=ON but ONNX Runtime 1.32.0 native package was not found in ${ONNX_ROOT}")
  endif()
  target_include_directories(elta_core PUBLIC ${ONNX_INCLUDE_DIR})
  target_link_libraries(elta_core PUBLIC ${ONNX_LIBRARY})
  target_compile_definitions(elta_core PUBLIC ELTA_HAS_ONNX=1)
endif()

if(MSVC)
  target_compile_options(elta_core PRIVATE /utf-8 /W4 /permissive-)
  target_compile_options(elta PRIVATE /utf-8 /W4 /permissive-)
endif()

if(WIN32)
  add_custom_command(TARGET elta POST_BUILD COMMAND Qt6::windeployqt $<TARGET_FILE:elta>)
endif()

# Небольшой реальный WFDB-набор для проверки сканера и экрана импорта.
add_custom_command(TARGET elta POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${CMAKE_CURRENT_SOURCE_DIR}/demo_data" "$<TARGET_FILE_DIR:elta>/demo_data")
