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

add_executable(zeyqen_tests_http http/http_parser_test.cpp)
target_link_libraries(zeyqen_tests_http PRIVATE zeyqen_http)
target_include_directories(zeyqen_tests_http PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
zeyqen_set_warnings(zeyqen_tests_http)
add_test(NAME http_parser_test COMMAND zeyqen_tests_http)

add_executable(zeyqen_tests_journal journal/journal_test.cpp)
target_link_libraries(zeyqen_tests_journal PRIVATE zeyqen_journal)
target_include_directories(zeyqen_tests_journal PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
zeyqen_set_warnings(zeyqen_tests_journal)
add_test(NAME journal_test COMMAND zeyqen_tests_journal)

add_executable(zeyqen_tests_storage storage/storage_test.cpp)
target_link_libraries(zeyqen_tests_storage PRIVATE zeyqen_writer zeyqen_storage)
target_include_directories(zeyqen_tests_storage PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
zeyqen_set_warnings(zeyqen_tests_storage)
add_test(NAME storage_test COMMAND zeyqen_tests_storage)

find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    add_executable(zeyqen_tests_tls tls/schannel_test.cpp)
    target_link_libraries(zeyqen_tests_tls PRIVATE zeyqen_tls)
    target_include_directories(zeyqen_tests_tls PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(zeyqen_tests_tls PRIVATE
        "ZEYQEN_TEST_CERT_DIR=\"${CMAKE_SOURCE_DIR}/tests/data/tls\""
    )
    zeyqen_set_warnings(zeyqen_tests_tls)
    add_test(NAME schannel_test
        COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/harness/tls-run.mjs $<TARGET_FILE:zeyqen_tests_tls>
    )

    add_executable(zeyqen_tests_probe download/probe_test.cpp)
    target_link_libraries(zeyqen_tests_probe PRIVATE zeyqen_download)
    target_include_directories(zeyqen_tests_probe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    zeyqen_set_warnings(zeyqen_tests_probe)

    foreach(scenario S01 S06 S07 S08)
        add_test(NAME probe_${scenario}
            COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/harness/http-run.mjs ${scenario} $<TARGET_FILE:zeyqen_tests_probe>
        )
    endforeach()
endif()
