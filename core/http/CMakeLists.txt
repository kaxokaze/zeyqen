add_library(zeyqen_http STATIC
    src/chunked_decoder.cpp
    src/content_range.cpp
    src/parser.cpp
    src/url.cpp
)

target_include_directories(zeyqen_http PUBLIC include)
target_compile_features(zeyqen_http PUBLIC cxx_std_20)

# Pure module: no Winsock or Windows headers.
target_link_libraries(zeyqen_http PUBLIC zeyqen_common)

zeyqen_set_warnings(zeyqen_http)
