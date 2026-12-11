add_library(zeyqen_planner STATIC
    src/planner.cpp
)

target_include_directories(zeyqen_planner PUBLIC include)
target_compile_features(zeyqen_planner PUBLIC cxx_std_20)
target_link_libraries(zeyqen_planner PUBLIC zeyqen_common)

zeyqen_set_warnings(zeyqen_planner)
