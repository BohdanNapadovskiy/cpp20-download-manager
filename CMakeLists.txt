cmake_minimum_required(VERSION 3.21)
project(download-manager LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif ()

add_library(dm_warnings INTERFACE)
target_compile_options(dm_warnings INTERFACE
        -Wall -Wextra -Wpedantic
        -Wshadow -Wnon-virtual-dtor -Wold-style-cast
        -Wcast-align -Wunused -Woverloaded-virtual
        -Wconversion -Wsign-conversion -Wnull-dereference
        -Wdouble-promotion -Wformat=2
        -Werror=return-type
)

set(DM_CORE_SOURCES
        src/core/curl_global.cpp
        src/core/download_manager.cpp
        src/core/http_transfer.cpp
        src/core/resume.cpp
        src/core/retry.cpp
        src/core/state_store.cpp
        src/core/speed_meter.cpp
)

include(FetchContent)

FetchContent_Declare(
        curl
        URL https://curl.se/download/curl-8.23.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        URL_HASH SHA256=85477fe11408471285f38a601e7c6f53470d13be9a5a316919b071ad02e68213
)

FetchContent_Declare(
        nlohmann_json
        URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
)

set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CURL_USE_OPENSSL OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
set(CURL_ZLIB OFF CACHE BOOL "" FORCE)
set(CURL_BROTLI OFF CACHE BOOL "" FORCE)
set(CURL_ZSTD OFF CACHE BOOL "" FORCE)
set(USE_NGHTTP2 OFF CACHE BOOL "" FORCE)
set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBSSH2 OFF CACHE BOOL "" FORCE)
set(CURL_DISABLE_FTP ON CACHE BOOL "" FORCE)
set(CURL_DISABLE_LDAP ON CACHE BOOL "" FORCE)
set(CURL_DISABLE_TELNET ON CACHE BOOL "" FORCE)
set(BUILD_LIBCURL_DOCS OFF CACHE BOOL "" FORCE)
set(BUILD_MISC_DOCS OFF CACHE BOOL "" FORCE)
set(ENABLE_CURL_MANUAL OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(curl nlohmann_json)

add_library(dm_core STATIC ${DM_CORE_SOURCES})
target_include_directories(dm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dm_core PRIVATE dm_warnings)
target_link_libraries(dm_core PRIVATE CURL::libcurl)
target_link_libraries(dm_core PRIVATE nlohmann_json::nlohmann_json)

set(DM_APP_SOURCES
        src/app/file_names.cpp
        src/app/file_names.hpp
        src/app/format.cpp
        src/app/format.hpp
        src/app/state_saver.cpp
        src/app/state_saver.hpp
        src/app/add_download.cpp
        src/app/add_download.hpp
        src/app/defaults.hpp
)
add_library(dm_app STATIC ${DM_APP_SOURCES})
target_link_libraries(dm_app PUBLIC dm_core)
target_link_libraries(dm_app PRIVATE dm_warnings)

set(DM_CLI_SOURCES
        src/cli/commands.cpp
        src/cli/commands.hpp
        src/cli/console.cpp
        src/cli/console.hpp
        src/cli/command_processor.cpp
        src/cli/command_processor.hpp
)
add_library(dm_cli STATIC ${DM_CLI_SOURCES})
target_link_libraries(dm_cli PUBLIC dm_app)
target_link_libraries(dm_cli PRIVATE dm_warnings)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()
qt_add_executable(dm_gui WIN32
        src/gui/main.cpp
        src/gui/main_window.cpp
        src/gui/main_window.hpp
        src/gui/task_table_model.cpp
        src/gui/task_table_model.hpp
        src/gui/progress_delegate.cpp
        src/gui/progress_delegate.hpp
)
target_link_libraries(dm_gui PRIVATE dm_app Qt6::Widgets dm_warnings)

add_executable(download-manager src/main.cpp)
target_link_options(download-manager PRIVATE
            $<$<CONFIG:Release>:-static-libgcc -static-libstdc++>)
target_link_libraries(download-manager PRIVATE dm_cli)
target_link_libraries(download-manager PRIVATE dm_warnings)

if (MINGW)
    get_filename_component(MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    add_custom_command(TARGET download-manager POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MINGW_BIN}/libwinpthread-1.dll"
            "$<TARGET_FILE_DIR:download-manager>")
endif ()

enable_testing()
add_subdirectory(tests)