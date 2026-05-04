# Top-level CMake for the Algorithm Visualizer.
#
# This project deliberately keeps third-party dependencies *header-only* so a
# clean build needs only a C++17 compiler and CMake. The two libraries we use:
#
#   * Crow                 (https://github.com/CrowCpp/Crow) - HTTP / WebSocket
#   * nlohmann/json        (https://github.com/nlohmann/json) - JSON
#
# Both are fetched via FetchContent at configure time so the repo has no
# vendored sources. If you prefer system packages or a vendored copy, set:
#   -DALGOVIZ_USE_FETCHCONTENT=OFF
# and ensure `find_package(Crow CONFIG REQUIRED)` and
# `find_package(nlohmann_json CONFIG REQUIRED)` succeed.
#
# Crow itself depends on Asio (standalone) and (optionally) OpenSSL/zlib for
# TLS / per-message-deflate. For local dev, plain Asio is enough.
cmake_minimum_required(VERSION 3.16)
project(algoviz CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ALGOVIZ_USE_FETCHCONTENT "Fetch Crow and nlohmann_json via FetchContent" ON)
option(ALGOVIZ_BUILD_TESTS      "Build the headless algorithm tests"            ON)

if(ALGOVIZ_USE_FETCHCONTENT)
    include(FetchContent)

    FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG        v3.11.3
    )
    FetchContent_MakeAvailable(nlohmann_json)

    # Crow uses standalone Asio. The CrowCpp/Crow CMake package will pull it in
    # transitively if you have it; otherwise install libasio-dev (Debian) or
    # equivalent. We declare Crow this way for simplicity.
    FetchContent_Declare(
        Crow
        GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
        GIT_TAG        v1.2.0
    )
    set(CROW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CROW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(Crow)
else()
    find_package(nlohmann_json CONFIG REQUIRED)
    find_package(Crow CONFIG REQUIRED)
endif()

add_subdirectory(backend)
