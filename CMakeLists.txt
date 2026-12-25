cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are not allowed.\n"
        "Create a separate build directory and run cmake from there:\n"
        "  mkdir build && cd build && cmake ..")
endif()

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING
        "Minimum macOS deployment version")
endif()

project(Protek506Logger VERSION 1.6.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ----------------------------------------------------------------
# wxWidgets — prefer CONFIG imported targets (wx::core / wx::base /
# wx::adv).  Fall back to CMake's FindwxWidgets module, which on
# CMake >= 3.27 also provides wxWidgets::wxWidgets.
# ----------------------------------------------------------------
set(PROTEK_WX_LIBS "")
find_package(wxWidgets CONFIG QUIET COMPONENTS core base adv)
if(TARGET wx::core AND TARGET wx::base)
    list(APPEND PROTEK_WX_LIBS wx::core wx::base)
    if(TARGET wx::adv)
        list(APPEND PROTEK_WX_LIBS wx::adv)
    endif()
    message(STATUS "Using wxWidgets CONFIG imported targets")
else()
    find_package(wxWidgets REQUIRED COMPONENTS core base adv)
    if(TARGET wxWidgets::wxWidgets)
        list(APPEND PROTEK_WX_LIBS wxWidgets::wxWidgets)
        message(STATUS "Using wxWidgets::wxWidgets imported target")
    else()
        if(wxWidgets_USE_FILE)
            include(${wxWidgets_USE_FILE})
        else()
            include(UsewxWidgets)
        endif()
        list(APPEND PROTEK_WX_LIBS ${wxWidgets_LIBRARIES})
        message(STATUS "Using classic wxWidgets_LIBRARIES fallback")
    endif()
endif()

configure_file(
    ${CMAKE_SOURCE_DIR}/src/Version.h.in
    ${CMAKE_BINARY_DIR}/generated/Version.h
    @ONLY)

set(CORE_SOURCES
    src/DmmParser.cpp
    src/CsvLogger.cpp
    src/StatsModel.cpp
    src/Timestamp.cpp
    src/SerialPort.cpp
    src/ConnectionMonitor.cpp
)

set(APP_SOURCES
    src/App.cpp
    src/MainFrame.cpp
    src/ReaderThread.cpp
    ${CORE_SOURCES}
)

if(WIN32)
    configure_file(
        ${CMAKE_SOURCE_DIR}/resources/win32.rc.in
        ${CMAKE_BINARY_DIR}/generated/win32.rc
        @ONLY)
    list(APPEND APP_SOURCES ${CMAKE_BINARY_DIR}/generated/win32.rc)
    add_executable(${PROJECT_NAME} WIN32 ${APP_SOURCES})
    target_link_libraries(${PROJECT_NAME} PRIVATE setupapi)
    target_include_directories(${PROJECT_NAME} PRIVATE
        ${CMAKE_SOURCE_DIR}/resources)
elseif(APPLE)
    set(MACOSX_BUNDLE_BUNDLE_NAME    "Protek 506 Logger")
    set(MACOSX_BUNDLE_GUI_IDENTIFIER "org.opensource.protek506logger")
    set(MACOSX_BUNDLE_SHORT_VERSION  "${PROJECT_VERSION}")
    set(MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")

    set(ICON_FILE "${CMAKE_SOURCE_DIR}/resources/protek506.icns")
    if(EXISTS "${ICON_FILE}")
        list(APPEND APP_SOURCES ${ICON_FILE})
        set_source_files_properties(${ICON_FILE}
            PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
        set(MACOSX_BUNDLE_ICON_FILE protek506.icns)
    endif()

    add_executable(${PROJECT_NAME} MACOSX_BUNDLE ${APP_SOURCES})

    find_library(IOKIT_LIB     IOKit)
    find_library(COREFOUND_LIB CoreFoundation)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        ${IOKIT_LIB} ${COREFOUND_LIB})
else()
    find_package(Threads REQUIRED)
    add_executable(${PROJECT_NAME} ${APP_SOURCES})
    target_link_libraries(${PROJECT_NAME} PRIVATE Threads::Threads)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE ${PROTEK_WX_LIBS})
target_include_directories(${PROJECT_NAME} PRIVATE
    ${wxWidgets_INCLUDE_DIRS}
    src
    ${CMAKE_BINARY_DIR}/generated
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W3 /permissive- /utf-8)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        _CRT_SECURE_NO_WARNINGS
        _WINSOCK_DEPRECATED_NO_WARNINGS
    )
else()
    target_compile_options(${PROJECT_NAME} PRIVATE
        -Wall -Wextra -Wpedantic
        -Wno-unused-parameter
    )
endif()

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
    BUNDLE  DESTINATION .
)

# ----------------------------------------------------------------
# Unit tests (no GUI / wxWidgets required)
# ----------------------------------------------------------------
option(PROTEK_BUILD_TESTS "Build Protek506Logger unit tests" ON)
if(PROTEK_BUILD_TESTS)
    enable_testing()
    add_executable(Protek506Tests
        tests/test_main.cpp
        src/DmmParser.cpp
        src/CsvLogger.cpp
        src/StatsModel.cpp
        src/Timestamp.cpp
        src/ConnectionMonitor.cpp
        src/SerialPort.cpp
    )
    target_include_directories(Protek506Tests PRIVATE src ${CMAKE_BINARY_DIR}/generated)
    if(MSVC)
        target_compile_options(Protek506Tests PRIVATE /W3 /permissive- /utf-8)
        target_compile_definitions(Protek506Tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(Protek506Tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32)
        target_link_libraries(Protek506Tests PRIVATE setupapi)
    elseif(APPLE)
        find_library(IOKIT_LIB IOKit)
        find_library(COREFOUND_LIB CoreFoundation)
        target_link_libraries(Protek506Tests PRIVATE ${IOKIT_LIB} ${COREFOUND_LIB})
    endif()
    add_test(NAME Protek506Tests COMMAND Protek506Tests)
endif()
