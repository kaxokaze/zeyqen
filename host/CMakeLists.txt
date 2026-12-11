add_library(zeyqen_host_lib STATIC
    caller_validation.cpp
    core_pipe_client.cpp
    native_messaging.cpp
)

target_include_directories(zeyqen_host_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(zeyqen_host_lib PUBLIC cxx_std_20)
target_compile_definitions(zeyqen_host_lib PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)
target_link_libraries(zeyqen_host_lib PUBLIC zeyqen_common zeyqen_platform_windows)
zeyqen_set_warnings(zeyqen_host_lib)

add_executable(zeyqen-host main.cpp)
target_link_libraries(zeyqen-host PRIVATE zeyqen_host_lib)
zeyqen_set_warnings(zeyqen-host)

if(MSVC OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_link_options(zeyqen-host PRIVATE /ENTRY:wmainCRTStartup)
endif()
