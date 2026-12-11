add_library(zeyqen_network STATIC
    src/dns_resolver.cpp
    src/endpoint.cpp
    src/socket_connection.cpp
    src/winsock_runtime.cpp
)

target_include_directories(zeyqen_network PUBLIC include)
target_compile_features(zeyqen_network PUBLIC cxx_std_20)

target_compile_definitions(zeyqen_network PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(zeyqen_network
    PUBLIC zeyqen_platform_windows ws2_32
    PRIVATE mswsock
)

zeyqen_set_warnings(zeyqen_network)
