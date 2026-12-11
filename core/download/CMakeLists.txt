add_library(zeyqen_download STATIC
    src/resource_probe.cpp
)

target_include_directories(zeyqen_download PUBLIC include)
target_compile_features(zeyqen_download PUBLIC cxx_std_20)

target_compile_definitions(zeyqen_download PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(zeyqen_download
    PUBLIC zeyqen_http zeyqen_network zeyqen_tls zeyqen_platform_windows
)

zeyqen_set_warnings(zeyqen_download)
