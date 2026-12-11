add_library(zeyqen_scheduler STATIC
    src/hedge_policy.cpp
    src/scheduler.cpp
    src/split_coordinator.cpp
)

target_include_directories(zeyqen_scheduler PUBLIC include)
target_compile_features(zeyqen_scheduler PUBLIC cxx_std_20)
target_link_libraries(zeyqen_scheduler PUBLIC zeyqen_common)

zeyqen_set_warnings(zeyqen_scheduler)
