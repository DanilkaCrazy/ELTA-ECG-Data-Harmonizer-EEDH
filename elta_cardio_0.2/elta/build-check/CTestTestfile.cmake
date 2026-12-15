# CMake generated Testfile for 
# Source directory: D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta
# Build directory: D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
if(CTEST_CONFIGURATION_TYPE MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
  add_test("elta_tests" "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/Debug/elta_tests.exe")
  set_tests_properties("elta_tests" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/Debug/elta_tests.exe" _BACKTRACE_TRIPLES "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;39;add_test;D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
  add_test("elta_tests" "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/Release/elta_tests.exe")
  set_tests_properties("elta_tests" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/Release/elta_tests.exe" _BACKTRACE_TRIPLES "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;39;add_test;D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
  add_test("elta_tests" "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/MinSizeRel/elta_tests.exe")
  set_tests_properties("elta_tests" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/MinSizeRel/elta_tests.exe" _BACKTRACE_TRIPLES "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;39;add_test;D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
  add_test("elta_tests" "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/RelWithDebInfo/elta_tests.exe")
  set_tests_properties("elta_tests" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/build-check/RelWithDebInfo/elta_tests.exe" _BACKTRACE_TRIPLES "D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;39;add_test;D:/Pet projects/ELTA_cardio/elta_cardio_0.2/elta/CMakeLists.txt;0;")
else()
  add_test("elta_tests" NOT_AVAILABLE)
endif()
