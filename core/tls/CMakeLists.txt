add_library(zeyqen_tls STATIC
    src/certificate_verifier.cpp
    src/tls_error.cpp
    src/tls_session.cpp
)

target_include_directories(zeyqen_tls PUBLIC include)
target_compile_features(zeyqen_tls PUBLIC cxx_std_20)

target_compile_definitions(zeyqen_tls PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(zeyqen_tls
    PUBLIC zeyqen_network zeyqen_platform_windows
    PRIVATE secur32 crypt32
)

zeyqen_set_warnings(zeyqen_tls)
