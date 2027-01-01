# Isolated GeForce NOW protocol policy. No Xbox or platform-specific dependencies.
add_library(xc_gfn STATIC src/transport_readiness.cpp)
target_include_directories(xc_gfn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(xc_gfn PRIVATE ${XC_WARN_FLAGS})

if (XC_BUILD_HOST_TESTS)
    xc_add_host_test(test_gfn_transport_readiness
        SOURCES tests/test_transport_readiness.cpp
        LIBS xc_gfn)
endif ()
