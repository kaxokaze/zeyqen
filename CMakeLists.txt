cmake_minimum_required(VERSION 3.28)
project(zeyqen VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT is the current target; licensing and size are validated before release.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(cmake/CompilerOptions.cmake)

enable_testing()

add_subdirectory(core/common)
add_subdirectory(core/platform/windows)
add_subdirectory(core/network)
add_subdirectory(core/tls)
add_subdirectory(core/http)
add_subdirectory(core/download)
add_subdirectory(core/storage)
add_subdirectory(core/writer)
add_subdirectory(core/journal)
add_subdirectory(core/planner)
add_subdirectory(core/scheduler)
add_subdirectory(app)
add_subdirectory(host)
add_subdirectory(tests/unit)
