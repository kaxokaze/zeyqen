add_library(zeyqen_common STATIC
    src/interval_set.cpp
    src/version.cpp
)

target_include_directories(zeyqen_common
    PUBLIC include
    PRIVATE src
)

target_compile_features(zeyqen_common PUBLIC cxx_std_20)

zeyqen_set_warnings(zeyqen_common)

set(ZEYQEN_BUILD_COMMIT "unknown")
execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE ZEYQEN_BUILD_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT ZEYQEN_BUILD_COMMIT)
    set(ZEYQEN_BUILD_COMMIT "unknown")
endif()

set(ZEYQEN_GENERATED_DIR ${CMAKE_BINARY_DIR}/generated)
configure_file(
    include/zeyqen/common/build_info.h.in
    ${ZEYQEN_GENERATED_DIR}/zeyqen/common/build_info.h
    @ONLY
)
target_include_directories(zeyqen_common PUBLIC ${ZEYQEN_GENERATED_DIR})
