execute_process(COMMAND git rev-parse --short HEAD
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_REV
        ERROR_QUIET)

# Check whether we got any revision (which isn't
# always the case, e.g. when someone downloaded a zip
# file from Github instead of a checkout)
if ("${GIT_REV}" STREQUAL "")
    set(GIT_REV "N/A")
    set(GIT_DIFF "")
    set(GIT_TAG "N/A")
    set(GIT_BRANCH "N/A")
    set(GIT_NUMBER "N/A")
else ()
    execute_process(
            COMMAND git describe --exact-match --tags
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_TAG ERROR_QUIET)
    execute_process(
            COMMAND git rev-parse --abbrev-ref HEAD
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_BRANCH)
    execute_process(
            COMMAND git rev-list HEAD --count
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_NUMBER)
    string(STRIP "${GIT_REV}" GIT_REV)
    # string(SUBSTRING "${GIT_REV}" 1 7 GIT_REV)
    string(STRIP "${GIT_TAG}" GIT_TAG)
    string(STRIP "${GIT_BRANCH}" GIT_BRANCH)
    string(STRIP "${GIT_NUMBER}" GIT_NUMBER)

    # version.h is written when CMake configures: configure again (automatically, at the next build) when HEAD
    # changes. The reflog of HEAD is modified by each commit, checkout, merge, reset...
    execute_process(
            COMMAND git rev-parse --git-path logs/HEAD
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_HEAD_LOG
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    get_filename_component(GIT_HEAD_LOG "${GIT_HEAD_LOG}" ABSOLUTE BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
    if (EXISTS "${GIT_HEAD_LOG}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GIT_HEAD_LOG}")
    endif ()
endif ()

set(VERSION
        "#ifndef _VERSION_H_
        #define _VERSION_H_
        const char* const SOFTWARE_NAME=\"${PROJECT_NAME}\";
        const char* const ${PROJECT_NAME}_MAJOR_VERSION=\"${${PROJECT_NAME}_MAJOR_VERSION}\";
        const char* const ${PROJECT_NAME}_MINOR_VERSION=\"${${PROJECT_NAME}_MINOR_VERSION}\";
        const char* const GIT_REV=\"${GIT_REV}\";
        const char* const GIT_TAG=\"${GIT_TAG}\";
        const char* const GIT_BRANCH=\"${GIT_BRANCH}\";
        const char* const GIT_NUMBER=\"${GIT_NUMBER}\";
        #endif")

set(VERSION_FILEPATH ${CMAKE_CURRENT_BINARY_DIR}/version.h)

if (EXISTS ${VERSION_FILEPATH})
    file(READ ${VERSION_FILEPATH} VERSION_)
else ()
    set(VERSION_ "")
endif ()

if (NOT "${VERSION}" STREQUAL "${VERSION_}")
    file(WRITE ${VERSION_FILEPATH} "${VERSION}")
endif ()

message(STATUS "${PROJECT_NAME} Version: ${${PROJECT_NAME}_MAJOR_VERSION}.${${PROJECT_NAME}_MINOR_VERSION}.${GIT_NUMBER}")
message(STATUS "Revision: ${GIT_REV}")
