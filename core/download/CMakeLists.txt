add_library(zeyqen_download STATIC
    src/engine.cpp
    src/filename.cpp
    src/resource_probe.cpp
    src/sha256.cpp
    src/state_paths.cpp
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
           zeyqen_journal zeyqen_planner zeyqen_scheduler zeyqen_storage zeyqen_writer
    PRIVATE bcrypt
)

zeyqen_set_warnings(zeyqen_download)
