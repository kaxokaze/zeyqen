add_executable(zeyqen main.cpp)

target_link_libraries(zeyqen PRIVATE zeyqen_common)

zeyqen_set_warnings(zeyqen)
