add_library(zeyqen_journal STATIC
    src/crc32c.cpp
    src/journal_codec.cpp
    src/journal_file.cpp
    src/queue_metadata.cpp
    src/recovery.cpp
)

target_include_directories(zeyqen_journal PUBLIC include)
target_compile_features(zeyqen_journal PUBLIC cxx_std_20)

target_compile_definitions(zeyqen_journal PUBLIC
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(zeyqen_journal
    PUBLIC zeyqen_common zeyqen_platform_windows
    PRIVATE advapi32
)

zeyqen_set_warnings(zeyqen_journal)
