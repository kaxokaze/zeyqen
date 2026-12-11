add_executable(zeyqen_tests_common common/version_test.cpp)

target_link_libraries(zeyqen_tests_common PRIVATE zeyqen_common)
target_include_directories(zeyqen_tests_common PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

zeyqen_set_warnings(zeyqen_tests_common)

add_test(NAME version_test COMMAND zeyqen_tests_common)
add_test(NAME app_smoke COMMAND zeyqen --version)
add_test(NAME host_smoke COMMAND zeyqen-host)
# No allowlist and no origin: the host must fail closed.
set_tests_properties(host_smoke PROPERTIES WILL_FAIL TRUE)

add_executable(zeyqen_tests_host host/host_test.cpp)
target_link_libraries(zeyqen_tests_host PRIVATE zeyqen_host_lib)
target_include_directories(zeyqen_tests_host PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/host)
zeyqen_set_warnings(zeyqen_tests_host)
add_test(NAME host_test COMMAND zeyqen_tests_host)

add_test(NAME cli_version COMMAND zeyqen --version)
add_test(NAME tui_once COMMAND zeyqen tui --once)
add_test(NAME cli_usage COMMAND zeyqen)
set_tests_properties(cli_usage PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_add_requires_url COMMAND zeyqen add)
set_tests_properties(cli_add_requires_url PROPERTIES WILL_FAIL TRUE)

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

add_executable(zeyqen_tests_filename download/filename_test.cpp)
target_link_libraries(zeyqen_tests_filename PRIVATE zeyqen_download)
target_include_directories(zeyqen_tests_filename PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
zeyqen_set_warnings(zeyqen_tests_filename)
add_test(NAME filename_test COMMAND zeyqen_tests_filename)

add_executable(zeyqen_tests_planner planner/planner_test.cpp)
target_link_libraries(zeyqen_tests_planner PRIVATE zeyqen_planner)
target_include_directories(zeyqen_tests_planner PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
zeyqen_set_warnings(zeyqen_tests_planner)
add_test(NAME planner_test COMMAND zeyqen_tests_planner)

add_executable(zeyqen_tests_scheduler scheduler/scheduler_test.cpp)
target_link_libraries(zeyqen_tests_scheduler PRIVATE zeyqen_scheduler)
target_include_directories(zeyqen_tests_scheduler PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
zeyqen_set_warnings(zeyqen_tests_scheduler)
add_test(NAME scheduler_test COMMAND zeyqen_tests_scheduler)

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

    add_executable(zeyqen_tests_engine download/engine_test.cpp)
    target_link_libraries(zeyqen_tests_engine PRIVATE zeyqen_download)
    target_include_directories(zeyqen_tests_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    zeyqen_set_warnings(zeyqen_tests_engine)

    foreach(scenario S01 S06 S07 S08)
        add_test(NAME probe_${scenario}
            COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/harness/http-run.mjs ${scenario} $<TARGET_FILE:zeyqen_tests_probe>
        )
    endforeach()

    foreach(scenario S01 S06 S07)
        add_test(NAME engine_${scenario}
            COMMAND ${NODE_EXECUTABLE} ${CMAKE_SOURCE_DIR}/harness/http-run.mjs ${scenario} $<TARGET_FILE:zeyqen_tests_engine>
        )
        set_tests_properties(engine_${scenario} PROPERTIES TIMEOUT 300)
    endforeach()
endif()
