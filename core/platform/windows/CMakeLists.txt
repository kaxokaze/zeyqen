add_library(zeyqen_platform_windows STATIC
    src/completion_port.cpp
    src/utf.cpp
)

target_include_directories(zeyqen_platform_windows PUBLIC include)
target_compile_features(zeyqen_platform_windows PUBLIC cxx_std_20)

# Windows headers are only used inside this module and its consumers.
target_compile_definitions(zeyqen_platform_windows PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

zeyqen_set_warnings(zeyqen_platform_windows)
