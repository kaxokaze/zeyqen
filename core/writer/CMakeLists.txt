add_library(zeyqen_writer STATIC
    src/durability_executor.cpp
    src/positional_writer.cpp
)

target_include_directories(zeyqen_writer PUBLIC include)
target_compile_features(zeyqen_writer PUBLIC cxx_std_20)

target_compile_definitions(zeyqen_writer PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(zeyqen_writer PUBLIC zeyqen_common zeyqen_platform_windows)

zeyqen_set_warnings(zeyqen_writer)
