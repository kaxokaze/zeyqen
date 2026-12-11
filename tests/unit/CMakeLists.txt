add_executable(zeyqen_tests_common common/version_test.cpp)

target_link_libraries(zeyqen_tests_common PRIVATE zeyqen_common)
target_include_directories(zeyqen_tests_common PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

zeyqen_set_warnings(zeyqen_tests_common)

add_test(NAME version_test COMMAND zeyqen_tests_common)
add_test(NAME app_smoke COMMAND zeyqen)
add_test(NAME host_smoke COMMAND zeyqen-host)

add_executable(zeyqen_tests_network
    network/iocp_socket_test.cpp
    network/test_server.cpp
)

target_link_libraries(zeyqen_tests_network PRIVATE zeyqen_network zeyqen_platform_windows)
target_include_directories(zeyqen_tests_network PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

zeyqen_set_warnings(zeyqen_tests_network)

add_test(NAME iocp_socket_test COMMAND zeyqen_tests_network)
