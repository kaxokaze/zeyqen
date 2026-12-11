add_executable(zeyqen main.cpp tui.cpp)

target_link_libraries(zeyqen PRIVATE zeyqen_common zeyqen_download)

if(MSVC OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_link_options(zeyqen PRIVATE /ENTRY:wmainCRTStartup)
endif()

zeyqen_set_warnings(zeyqen)
