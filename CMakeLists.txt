# wfc-mswinsck: Winsock (mswinsck.ocx, library MSWinsockLib).
#
# The member table is written by hand from the documented members;
# src/winsock_io.cpp is the socket layer and
# src/engine.cpp the behaviour of the control. The table is built static by
# default; WFC_MSWINSCK_SHARED builds it as mswinsck.ocx so a program can
# load it at run time instead. The version is the one in VERSION and is
# stamped into the DLL's version resource.
#
# Parent project variables used when present: WFC_OCX_SHARED (the default of
# WFC_MSWINSCK_SHARED), WFC_MSWINSCK_TEST_PREFIX (see below) and the functions
# wfc_enable_strict_warnings and wsp_enable_hardening.

# Standalone build: the library outside WFC. WFC itself adds this directory
# with add_subdirectory and supplies the project, CTest and the WSP hardening.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.28)
  project(wfc-mswinsck LANGUAGES CXX)
  if(WFC_WINELIB)
    # winegcc writes name.exe (a launcher) and name.exe.so; the platform module
    # resets the suffix when the project is declared, so it is set here.
    set(CMAKE_EXECUTABLE_SUFFIX ".exe")
  endif()
  option(WFC_BUILD_TESTS "Build the tests" ON)
  include(CTest)
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
  include(WfcWarnings)
  # WSP-SEC-0015: the pinned WSP baseline supplies the hardening flags (not for
  # the WebAssembly and Winelib targets, whose toolchains do not take them).
  if(
    EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/wsp/tools/cmake/WspBuild.cmake"
    AND NOT EMSCRIPTEN
    AND NOT WFC_WINELIB
  )
    include("${CMAKE_CURRENT_SOURCE_DIR}/wsp/tools/cmake/WspBuild.cmake")
  endif()
endif()

# CTest names. Inside this repository the tests are named TC-NNNN-<name>. When
# another project mounts the library (add_subdirectory), every name carries the
# library name, wfc-mswinsck-TC-NNNN-<name>, so that the names of different
# libraries never collide. WFC_MSWINSCK_TEST_PREFIX holds that prefix; the
# including project may set it before add_subdirectory (an empty value is kept).
# PROJECT_IS_TOP_LEVEL cannot tell the two cases apart here (it follows the
# nearest project() call, which belongs to the parent when mounted), so the
# source directory is compared with the top of the build, as above.
if(NOT DEFINED WFC_MSWINSCK_TEST_PREFIX)
  if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(WFC_MSWINSCK_TEST_PREFIX "")
  else()
    set(WFC_MSWINSCK_TEST_PREFIX "wfc-mswinsck-")
  endif()
endif()

if(NOT DEFINED WFC_OCX_SHARED)
  set(WFC_OCX_SHARED OFF)
endif()
option(
  WFC_MSWINSCK_SHARED
  "Build the WFC mswinsck library as mswinsck.ocx"
  ${WFC_OCX_SHARED}
)

file(
  STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION"
  WFC_MSWINSCK_VERSION
  LIMIT_COUNT 1
)
set(
  WFC_MSWINSCK_VERSION
  "${WFC_MSWINSCK_VERSION}"
  CACHE INTERNAL
  "wfcmswinsck version"
)

set(WFC_MSWINSCK_SOURCES src/mswinsck_tables.cpp)

if(WFC_MSWINSCK_SHARED AND WIN32)
  enable_language(RC)
  string(REPLACE "." ";" version_parts "${WFC_MSWINSCK_VERSION}")
  list(GET version_parts 0 WFC_LIB_VERSION_MAJOR)
  list(GET version_parts 1 WFC_LIB_VERSION_MINOR)
  list(GET version_parts 2 WFC_LIB_VERSION_PATCH)
  set(WFC_LIB_VERSION "${WFC_MSWINSCK_VERSION}")
  file(
    STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/TARGET"
    WFC_LIB_TARGET
    LIMIT_COUNT 1
  )
  configure_file(
    src/registration_info.hpp.in
    "${CMAKE_CURRENT_BINARY_DIR}/registration_info.hpp"
    @ONLY
  )
  set(WFC_LIB_NAME wfcmswinsck)
  set(WFC_LIB_FILE mswinsck.ocx)
  set(WFC_LIB_DESCRIPTION "WFC Winsock")
  configure_file(
    version.rc.in
    "${CMAKE_CURRENT_BINARY_DIR}/wfcmswinsck.rc"
    @ONLY
  )
  add_library(
    wfc_mswinsck
    SHARED
    ${WFC_MSWINSCK_SOURCES}
    src/registration.cpp
    src/wfcmswinsck.def
    "${CMAKE_CURRENT_BINARY_DIR}/wfcmswinsck.rc"
  )
  target_include_directories(wfc_mswinsck PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(wfc_mswinsck PRIVATE advapi32 ole32 oleaut32)
  target_compile_definitions(
    wfc_mswinsck
    PUBLIC WFC_MSWINSCK_SHARED
    PRIVATE WFC_MSWINSCK_BUILD_DLL
  )
  set_target_properties(
    wfc_mswinsck
    PROPERTIES
      OUTPUT_NAME mswinsck
      SUFFIX ".ocx"
      ARCHIVE_OUTPUT_NAME wfcmswinsck
      PDB_NAME wfcmswinsck
      VERSION "${WFC_MSWINSCK_VERSION}"
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  )
else()
  add_library(wfc_mswinsck STATIC ${WFC_MSWINSCK_SOURCES})
  set_target_properties(wfc_mswinsck PROPERTIES OUTPUT_NAME wfcmswinsck_static)
endif()
target_include_directories(
  wfc_mswinsck
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(wfc_mswinsck PRIVATE cxx_std_20)

# The sockets and the behaviour of the control: in the program that hosts the
# evaluator, and in the DLL for its COM objects.
add_library(wfc_mswinsck_io STATIC src/winsock_io.cpp src/engine.cpp)
if(WFC_WINELIB)
  # Wine's socket headers do not mix with the C library's; no sockets yet.
  target_compile_definitions(wfc_mswinsck_io PUBLIC WFC_WINELIB)
endif()
target_include_directories(
  wfc_mswinsck_io
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(wfc_mswinsck_io PRIVATE cxx_std_20)
if(WIN32)
  target_link_libraries(wfc_mswinsck_io PUBLIC ws2_32)
endif()
if(COMMAND wfc_enable_strict_warnings)
  wfc_enable_strict_warnings(wfc_mswinsck_io)
endif()
if(COMMAND wsp_enable_hardening)
  wsp_enable_hardening(wfc_mswinsck_io)
endif()
if(WFC_MSWINSCK_SHARED AND WIN32)
  target_link_libraries(wfc_mswinsck PRIVATE wfc_mswinsck_io user32)
endif()
target_link_libraries(wfc_mswinsck INTERFACE wfc_mswinsck_io)
if(COMMAND wfc_enable_strict_warnings)
  wfc_enable_strict_warnings(wfc_mswinsck)
endif()
if(COMMAND wsp_enable_hardening)
  wsp_enable_hardening(wfc_mswinsck)
endif()

# --- Tests --------------------------------------------------------------------
# The table (any build) and, in the shared build, the DLL itself: a C program
# loads mswinsck.ocx, checks its COM entry points and version resource, and
# registers and unregisters it in the registry of the current user.
# Tests that open sockets use the loopback address only (WFC_LAN_ADDRESS): a
# listener on every address makes Windows ask about its firewall.
if(BUILD_TESTING AND WFC_BUILD_TESTS)
  add_executable(mswinsck_tables_test tests/mswinsck_tables_test.cpp)
  target_link_libraries(mswinsck_tables_test PRIVATE wfc_mswinsck)
  if(WFC_MSWINSCK_SHARED)
    # Next to the DLL, so the program finds it.
    set_target_properties(
      mswinsck_tables_test
      PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
  endif()
  target_compile_features(mswinsck_tables_test PRIVATE cxx_std_20)
  if(COMMAND wfc_enable_strict_warnings)
    wfc_enable_strict_warnings(mswinsck_tables_test)
  endif()
  if(COMMAND wsp_enable_hardening)
    wsp_enable_hardening(mswinsck_tables_test)
  endif()
  add_test(
    NAME ${WFC_MSWINSCK_TEST_PREFIX}TC-0001-tables
    COMMAND mswinsck_tables_test
  )
  set_tests_properties(
    ${WFC_MSWINSCK_TEST_PREFIX}TC-0001-tables
    PROPERTIES LABELS "unit;mswinsck" TIMEOUT 120
  )

  add_executable(mswinsck_states_test tests/states_test.cpp)
  target_link_libraries(mswinsck_states_test PRIVATE wfc_mswinsck)
  if(WFC_MSWINSCK_SHARED)
    # Next to the DLL, so the program finds it.
    set_target_properties(
      mswinsck_states_test
      PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
  endif()
  target_compile_features(mswinsck_states_test PRIVATE cxx_std_20)
  if(COMMAND wfc_enable_strict_warnings)
    wfc_enable_strict_warnings(mswinsck_states_test)
  endif()
  if(COMMAND wsp_enable_hardening)
    wsp_enable_hardening(mswinsck_states_test)
  endif()
  add_test(
    NAME ${WFC_MSWINSCK_TEST_PREFIX}TC-0002-states
    COMMAND mswinsck_states_test
  )
  set_tests_properties(
    ${WFC_MSWINSCK_TEST_PREFIX}TC-0002-states
    PROPERTIES LABELS "unit;mswinsck" TIMEOUT 120
  )

  if(WIN32)
    add_executable(winsock_io_tests tests/winsock_io_tests.cpp)
    target_link_libraries(winsock_io_tests PRIVATE wfc_mswinsck_io)
    target_compile_features(winsock_io_tests PRIVATE cxx_std_20)
    if(COMMAND wfc_enable_strict_warnings)
      wfc_enable_strict_warnings(winsock_io_tests)
    endif()
    if(COMMAND wsp_enable_hardening)
      wsp_enable_hardening(winsock_io_tests)
    endif()
    add_test(
      NAME ${WFC_MSWINSCK_TEST_PREFIX}TC-0003-io
      COMMAND winsock_io_tests
    )
    set_tests_properties(
      ${WFC_MSWINSCK_TEST_PREFIX}TC-0003-io
      PROPERTIES LABELS "integration;mswinsck" TIMEOUT 60
    )

    add_executable(mswinsck_engine_test tests/engine_test.cpp)
    target_link_libraries(mswinsck_engine_test PRIVATE wfc_mswinsck_io)
    target_compile_features(mswinsck_engine_test PRIVATE cxx_std_20)
    if(COMMAND wfc_enable_strict_warnings)
      wfc_enable_strict_warnings(mswinsck_engine_test)
    endif()
    if(COMMAND wsp_enable_hardening)
      wsp_enable_hardening(mswinsck_engine_test)
    endif()
    add_test(
      NAME ${WFC_MSWINSCK_TEST_PREFIX}TC-0006-engine
      COMMAND mswinsck_engine_test
    )
    set_tests_properties(
      ${WFC_MSWINSCK_TEST_PREFIX}TC-0006-engine
      PROPERTIES
        ENVIRONMENT "WFC_LAN_ADDRESS=127.0.0.1"
        LABELS "integration;mswinsck"
        TIMEOUT 60
    )
  endif()

  if(WIN32 AND WFC_MSWINSCK_SHARED)
    enable_language(C)
    add_executable(mswinsck_dll_test tests/mswinsck_dll_test.c)
    target_link_libraries(mswinsck_dll_test PRIVATE version advapi32 ws2_32)
    add_dependencies(mswinsck_dll_test wfc_mswinsck)
    if(MSVC)
      target_compile_options(mswinsck_dll_test PRIVATE /W4 /WX)
    else()
      target_compile_options(mswinsck_dll_test PRIVATE -Wall -Wextra -Werror)
    endif()
    if(COMMAND wsp_enable_hardening)
      wsp_enable_hardening(mswinsck_dll_test)
    endif()
    add_test(
      NAME ${WFC_MSWINSCK_TEST_PREFIX}TC-0004-dll
      COMMAND
        mswinsck_dll_test "$<TARGET_FILE:wfc_mswinsck>"
        "${WFC_MSWINSCK_VERSION}" "${WFC_LIB_TARGET}"
    )
    set_tests_properties(
      ${WFC_MSWINSCK_TEST_PREFIX}TC-0004-dll
      PROPERTIES
        ENVIRONMENT "WFC_LAN_ADDRESS=127.0.0.1"
        LABELS "integration;mswinsck"
        RESOURCE_LOCK registry
        SKIP_RETURN_CODE 77
    )
  endif()
endif()

# TC-0005 runs the corpus program of the library with WFC (the interpreter and
# compiler these controls belong to), whose path is WFC_EXECUTABLE; without it
# the test is skipped. Inside WFC the same program runs under WFC's own name.
if(
  BUILD_TESTING
  AND WFC_BUILD_TESTS
  AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR
)
  set(
    WFC_EXECUTABLE
    ""
    CACHE FILEPATH
    "wfc.exe that runs the corpus test case TC-0005 (empty: skipped)"
  )
  set(corpus_case "${CMAKE_CURRENT_SOURCE_DIR}/tests/corpus")
  add_test(
    NAME ${WFC_MSWINSCK_TEST_PREFIX}TC-0005-winsock-corpus
    COMMAND
      "${CMAKE_COMMAND}" "-DWFC=${WFC_EXECUTABLE}"
      "-DINPUT=${corpus_case}/196-ocx-winsock-dialog.vbp"
      "-DEXPECTED=${corpus_case}/196-ocx-winsock-dialog.expected"
      "-DDEBUG_EXPECTED=${corpus_case}/196-ocx-winsock-dialog.debug" -P
      "${corpus_case}/run_corpus_case.cmake"
  )
  set_tests_properties(
    ${WFC_MSWINSCK_TEST_PREFIX}TC-0005-winsock-corpus
    PROPERTIES
      ENVIRONMENT "WFC_LAN_ADDRESS=127.0.0.1"
      LABELS "integration;mswinsck;corpus"
      TIMEOUT 120
      SKIP_REGULAR_EXPRESSION "SKIPPED:"
  )
endif()
# --- WebAssembly demo ---------------------------------------------------------
# With Emscripten the member table also builds as a module and a page that lists
# the classes (web/index.html); CI opens the page in Chromium for the README
# screenshot.
if(EMSCRIPTEN)
  file(
    STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/TARGET"
    WFC_WEB_TARGET
    LIMIT_COUNT 1
  )
  add_executable(mswinsck_web web/wasm_api.cpp)
  target_link_libraries(mswinsck_web PRIVATE wfc_mswinsck)
  target_compile_features(mswinsck_web PRIVATE cxx_std_20)
  target_compile_definitions(
    mswinsck_web
    PRIVATE
      WFC_WEB_VERSION="${WFC_MSWINSCK_VERSION}"
      WFC_WEB_TARGET="${WFC_WEB_TARGET}"
  )
  set_target_properties(mswinsck_web PROPERTIES OUTPUT_NAME mswinsck SUFFIX .js)
  set(
    WFC_WEB_NAMES
    library_name
    library_version
    library_target
    class_count
    class_name
    member_count
    event_count
    member_name
    event_name
  )
  string(JOIN "','_" WFC_WEB_EXPORTS ${WFC_WEB_NAMES})
  target_link_options(
    mswinsck_web
    PRIVATE
      -sMODULARIZE=1
      -sEXPORT_NAME=create_mswinsck
      "-sEXPORTED_FUNCTIONS=['_${WFC_WEB_EXPORTS}']"
      "-sEXPORTED_RUNTIME_METHODS=['ccall','UTF8ToString']"
      -sENVIRONMENT=web,node
  )
  add_custom_command(
    TARGET mswinsck_web
    POST_BUILD
    COMMAND
      "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html"
      "$<TARGET_FILE_DIR:mswinsck_web>/index.html"
  )
endif()
