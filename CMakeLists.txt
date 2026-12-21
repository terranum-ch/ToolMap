# CMAKE BUILD FILE FOR ToolMap 2
# (c) TERRANUM 2022
cmake_minimum_required(VERSION 3.15)

PROJECT("ToolMap")

set(CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/build/cmake ${CMAKE_MODULE_PATH})
ADD_DEFINITIONS(-DEMBEDDED_LIBRARY)

add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/MP>)

# using git version
set(${PROJECT_NAME}_MAJOR_VERSION "4")
set(${PROJECT_NAME}_MINOR_VERSION "1")
set(CODE_NAME "CHIASSO")
include(version)

# defining cmake version for installer mainly
set(CMAKE_PROJECT_VERSION_MAJOR ${${PROJECT_NAME}_MAJOR_VERSION})
set(CMAKE_PROJECT_VERSION_MINOR ${${PROJECT_NAME}_MINOR_VERSION})
set(CMAKE_PROJECT_VERSION_PATCH ${GIT_NUMBER})
include_directories(${CMAKE_CURRENT_BINARY_DIR})

# C++ standard: given by the Conan toolchain (compiler.cppstd), GDAL from
# conancenter needs C++20.
if (NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
endif ()
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Dependencies (Conan 2: CMakeDeps + CMakeToolchain, see conanfile.py)
find_package(wxWidgets REQUIRED CONFIG)
find_package(GDAL REQUIRED CONFIG)
find_package(geos REQUIRED CONFIG)
find_package(proj REQUIRED CONFIG)
find_package(mariadb-embedded REQUIRED CONFIG)
find_package(wxpdfdocument REQUIRED CONFIG)
find_package(CURL REQUIRED CONFIG)
find_package(sentry CONFIG REQUIRED)

# Executables in <build>/bin and libraries in <build>/lib (as with Conan 1),
# also for the multi-config generators (Visual Studio).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
foreach (OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${OUTPUTCONFIG} ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} ${CMAKE_BINARY_DIR}/lib)
endforeach ()

if (APPLE)
    set(CMAKE_INSTALL_RPATH "@executable_path")
else()
    set(CMAKE_INSTALL_RPATH "$ORIGIN")
endif()

# Export for sourcetrail
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# disable CRT warnings on Windows
if (MSVC)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif ()

## Code coverage for IDE, see https://www.jetbrains.com/help/clion/code-coverage-clion.html#compiler-flags
SET(USE_CODECOVERAGE_IDE OFF CACHE BOOL "Should we do code coverage for IDE ?")
if (USE_CODECOVERAGE_IDE)
    message(STATUS "Code coverage for IDE")
    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} --coverage")
    SET(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} --coverage")
    message(STATUS "CMAKE_CXX_FLAGS: ${CMAKE_CXX_FLAGS}")
endif (USE_CODECOVERAGE_IDE)

# Enable tests
SET(USE_UNITTEST CACHE BOOL "Should we create the tests for ${CMAKE_PROJECT_NAME}")

# Enable code coverage
if (USE_UNITTEST AND CMAKE_COMPILER_IS_GNUCXX)
    option(USE_CODECOV "Sould we do code coverage with lcov ?" OFF)
else (CMAKE_COMPILER_IS_GNUCXX)
    set(USE_CODECOV OFF)
endif ()

## External projects
include(ExternalProject)
set(EXTERNAL_DIR ${CMAKE_BINARY_DIR}/external)
set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH};${EXTERNAL_DIR}")
include_directories(${EXTERNAL_DIR}/include)
link_directories(${EXTERNAL_DIR}/lib)
link_directories(${EXTERNAL_DIR}/lib64)

## Option to get ToolBasView
set(WITH_TOOLBASVIEW OFF CACHE BOOL "Should we build ToolBasView along with ToolMap?")

## Add ToolBasView as external project
if (WITH_TOOLBASVIEW)
    ExternalProject_Add(ToolBasView
            GIT_REPOSITORY https://github.com/terranum-ch/ToolBasView
            GIT_TAG v1.4.225
            UPDATE_COMMAND ""
            CONFIGURE_COMMAND conan install ../ToolBasView -s build_type=Release --build=missing
            CMAKE_ARGS -DCMAKE_INSTALL_PREFIX=${EXTERNAL_DIR} -DCMAKE_BUILD_TYPE=Release
            BUILD_COMMAND conan build ../ToolBasView
            INSTALL_COMMAND ""
    )
endif ()

# Sources and headers
FILE(GLOB_RECURSE SRC_FILES src/*.cpp)
SET(MY_SEARCHED_FILE "src/core/toolmap.cpp")
FILE(GLOB MAIN_SRC_FILE "${MY_SEARCHED_FILE}")
LIST(LENGTH SRC_FILES MYLENGTH)
LIST(FIND SRC_FILES "${MAIN_SRC_FILE}" MYFOUND)
IF (MYFOUND EQUAL -1)
    MESSAGE(FATAL_ERROR "Following file not found : ${MY_SEARCHED_FILE}")
ENDIF (MYFOUND EQUAL -1)
LIST(REMOVE_AT SRC_FILES ${MYFOUND})
FILE(GLOB_RECURSE HEAD_FILES "src/*.h")
SOURCE_GROUP(header FILES ${HEAD_FILES})


# Includes
INCLUDE("${PROJECT_SOURCE_DIR}/src/components/wxtreemultictrl/wxtreectrloptions.cmake")
# INCLUDE("plugins/lsversion/build/use_lsversion.cmake")


# osx icon
set(MACOSX_BUNDLE_ICON_FILE art/toolmap.icns)
set(ICON_PATH "${CMAKE_SOURCE_DIR}/art/toolmap.icns")
set_source_files_properties(${ICON_PATH} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

# Create a library with all sources files mainly for unit testing
ADD_LIBRARY("${CMAKE_PROJECT_NAME}_lib" STATIC ${SRC_FILES})
target_link_libraries("${CMAKE_PROJECT_NAME}_lib" PUBLIC
        wxpdfdocument::wxpdfdocument
        wxWidgets::wxWidgets
        GDAL::GDAL
        GEOS::geos_c
        PROJ::proj
        mariadb-embedded::mariadb-embedded
        CURL::libcurl
        sentry::sentry)
if (WIN32)
    target_link_libraries("${CMAKE_PROJECT_NAME}_lib" PUBLIC winhttp)
endif (WIN32)

# Create the Toolmap binary
ADD_EXECUTABLE(${CMAKE_PROJECT_NAME}
        MACOSX_BUNDLE WIN32
        ${MAIN_SRC_FILE}
        ${ICON_PATH}
        src/gui/resource.rc
)
TARGET_LINK_LIBRARIES(${CMAKE_PROJECT_NAME} ${CMAKE_PROJECT_NAME}_lib)

# Debug information in Release too (Linux, OSX): files and line numbers in the Sentry crash reports.
# It isn't distributed: stripped by CPack, and the dSYM is removed from the installed bundle.
if (NOT MSVC)
    foreach (target ${CMAKE_PROJECT_NAME} ${CMAKE_PROJECT_NAME}_lib)
        target_compile_options(${target} PRIVATE $<$<CONFIG:Release>:-g>)
    endforeach ()
endif ()

#IF (WIN32)
#    SOURCE_GROUP(resource FILES src/resource.rc)
#    ADD_EXECUTABLE("${CMAKE_PROJECT_NAME}" WIN32 ${MAIN_SRC_FILE} src/gui/resource.rc)
#    TARGET_LINK_LIBRARIES("${CMAKE_PROJECT_NAME}" ${WXWINDOWS_LIBS} "${CMAKE_PROJECT_NAME}_lib")
#ELSE (WIN32)
#    ADD_EXECUTABLE(${CMAKE_PROJECT_NAME} MACOSX_BUNDLE ${MAIN_SRC_FILE} ${HEAD_FILES})
#    IF (APPLE)
#        TARGET_LINK_LIBRARIES(${CMAKE_PROJECT_NAME} "${CMAKE_PROJECT_NAME}_lib")
#    ELSE (APPLE)
#        #LINUX
#        TARGET_LINK_LIBRARIES(${LSVERSION_NAME} fontconfig)
#        TARGET_LINK_LIBRARIES("${CMAKE_PROJECT_NAME}_lib" fontconfig)
#        TARGET_LINK_LIBRARIES(${CMAKE_PROJECT_NAME} "${CMAKE_PROJECT_NAME}_lib" fontconfig)
#    ENDIF (APPLE)
#ENDIF (WIN32)

# IF (APPLE)
# Copy plist to ToolMap (should be after add executable!
configure_file(build/custominfo.plist ${CMAKE_BINARY_DIR}/custominfo.plist)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/custominfo.plist)
# ENDIF (APPLE)

# adding multi-core support for Visual Studio Compiler
IF (MSVC)
    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /MP")
    MESSAGE(STATUS "Adding multiprocessor support for Visual Studio (/MP Flag)")
ENDIF (MSVC)

if (USE_CODECOV)
    include(CodeCoverage)
    append_coverage_compiler_flags()
    # lcov 2.x (Ubuntu 24.04) turns into errors what lcov 1.x ignored, e.g. the
    # "mismatched end line" reported by gcc 13 for the GoogleTest TEST() bodies,
    # or exclude patterns that match nothing. lcov 1.x does not know these
    # error categories, so they are only passed to lcov 2.x.
    set(TM_LCOV_ARGS "")
    set(TM_GENHTML_ARGS "")
    execute_process(COMMAND ${LCOV_PATH} --version OUTPUT_VARIABLE TM_LCOV_VERSION_OUT ERROR_QUIET)
    string(REGEX MATCH "([0-9]+)\\.[0-9]+" TM_LCOV_VERSION "${TM_LCOV_VERSION_OUT}")
    if (TM_LCOV_VERSION AND CMAKE_MATCH_1 GREATER_EQUAL 2)
        message(STATUS "lcov ${TM_LCOV_VERSION}: ignoring mismatch, negative, unused and inconsistent errors")
        set(TM_LCOV_ARGS --ignore-errors mismatch,negative,unused,inconsistent)
        set(TM_GENHTML_ARGS --ignore-errors inconsistent,source)
    endif ()
    setup_target_for_coverage_lcov(
            NAME code-coverage
            EXECUTABLE UnitTests
            LCOV_ARGS ${TM_LCOV_ARGS}
            GENHTML_ARGS ${TM_GENHTML_ARGS}
            EXCLUDE "/usr/*" "test/*" "_deps/*" "bin/*" "*/lib/*" "*/include/*" "*/.conan/*" "*/.conan2/*" "${PROJECT_SOURCE_DIR}/test/src/*" "${CMAKE_BINARY_DIR}/_deps/*"
            DEPENDENCIES UnitTests)
endif (USE_CODECOV)

## Unit tests
IF (USE_UNITTEST)
    ADD_SUBDIRECTORY(test)
ENDIF (USE_UNITTEST)

# Install step for copying *dylib into application bundle on OSX and for changing their reference from
# absolute to relative
IF (APPLE)
    # change cmake_install_prefix from /usr/local to the binary directory
    set(CMAKE_INSTALL_PREFIX ${CMAKE_BINARY_DIR})
    set(APPS ${CMAKE_INSTALL_PREFIX}/bin/${CMAKE_PROJECT_NAME}.app)  # paths to executables
    set(DIRS ${CMAKE_INSTALL_PREFIX}/bin/)  # paths to executables
    INSTALL(CODE "
   include(BundleUtilities)
   fixup_bundle(\"${APPS}\"   \"\"   \"${DIRS}\")
   " COMPONENT Runtime)
ENDIF (APPLE)

# generate dsym files on OSX
# dsym files are removed from the installed bundle (see cpack_installer.cmake)
if (APPLE)
    find_program(DSYMUTIL_PROGRAM dsymutil)
    if (DSYMUTIL_PROGRAM)
        foreach (lang C CXX)
            foreach (var LINK_EXECUTABLE CREATE_SHARED_LIBRARY)
                set(CMAKE_${lang}_${var} "${CMAKE_${lang}_${var}}" "${DSYMUTIL_PROGRAM} <TARGET>")
            endforeach ()
        endforeach ()
    endif ()
endif ()

# upload source and debug symbols to sentry with Sentry CLI v4 (command "sentry").
# Authentication: "sentry auth login" on a workstation, SENTRY_AUTH_TOKEN in CI.
# The debug files are searched in bin (executable, .app with its dSYM, .pdb, crashpad_handler).
option(USE_SENTRY_UPLOAD "Upload the debug symbols to Sentry after the build (needs the Sentry CLI)" ON)
if (USE_SENTRY_UPLOAD)
    find_program(SENTRY_CLI_NAME sentry)
    message(STATUS "Sentry CLI: ${SENTRY_CLI_NAME}")
endif ()
if (NOT USE_SENTRY_UPLOAD)
    message(STATUS "Upload of the debug symbols to Sentry disabled")
elseif (NOT SENTRY_CLI_NAME)
    message(FATAL_ERROR "Sentry CLI not found. Install it with: pipx install sentry-cli (provides the 'sentry' command) "
            "or use -DUSE_SENTRY_UPLOAD=OFF")
elseif (DEFINED ENV{CI} AND "$ENV{SENTRY_AUTH_TOKEN}" STREQUAL "")
    # the secrets are not available for the forks and the Dependabot branches
    message(WARNING "SENTRY_AUTH_TOKEN is not defined: the debug symbols are not uploaded to Sentry")
else ()
    add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E env SENTRY_ORG=toolmap SENTRY_PROJECT=toolmap
            ${SENTRY_CLI_NAME} debug-files upload --include-sources --no-wait ${CMAKE_BINARY_DIR}/bin
            VERBATIM)
endif ()


# create installer using CPACK
include("build/cpack/cpack_installer.cmake")
