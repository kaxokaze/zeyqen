add_executable(zeyqen-host main.cpp)

target_link_libraries(zeyqen-host PRIVATE zeyqen_common)

zeyqen_set_warnings(zeyqen-host)
