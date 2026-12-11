add_library(zeyqen_storage STATIC
    src/placement.cpp
    src/volume_probe.cpp
)

target_include_directories(zeyqen_storage PUBLIC include)
target_compile_features(zeyqen_storage PUBLIC cxx_std_20)

target_compile_definitions(zeyqen_storage PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(zeyqen_storage PUBLIC zeyqen_common zeyqen_platform_windows)

zeyqen_set_warnings(zeyqen_storage)
