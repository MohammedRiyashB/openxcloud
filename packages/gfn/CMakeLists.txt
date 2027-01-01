# Isolated GeForce NOW provider package. No Xbox protocol dependencies.
add_library(xc_gfn STATIC
    src/transport_readiness.cpp
    src/gfn_auth_client.cpp
    src/gfn_session_client.cpp
    src/gfn_catalog_client.cpp
    src/gfn_artwork_client.cpp
    src/gfn_signaling_protocol.cpp
    src/gfn_sdp.cpp
    src/gfn_input_codec.cpp)
target_include_directories(xc_gfn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(xc_gfn PUBLIC xc_core PRIVATE xc_json Threads::Threads)
target_compile_options(xc_gfn PRIVATE ${XC_WARN_FLAGS})

if (XC_BUILD_HOST_TESTS)
    xc_add_host_test(test_gfn_transport_readiness
        SOURCES tests/test_transport_readiness.cpp
        LIBS xc_gfn)

    xc_add_host_test(test_gfn_auth_client
        SOURCES tests/test_gfn_auth_client.cpp
        LIBS xc_gfn xc_json)

    xc_add_host_test(test_gfn_session_client
        SOURCES tests/test_gfn_session_client.cpp
        LIBS xc_gfn xc_json)

    xc_add_host_test(test_gfn_catalog_client
        SOURCES tests/test_gfn_catalog_client.cpp
        LIBS xc_gfn xc_json)

    xc_add_host_test(test_gfn_artwork_client
        SOURCES tests/test_gfn_artwork_client.cpp
        LIBS xc_gfn)

    xc_add_host_test(test_gfn_signaling_protocol
        SOURCES tests/test_gfn_signaling_protocol.cpp
        LIBS xc_gfn xc_json)

    xc_add_host_test(test_gfn_sdp
        SOURCES tests/test_gfn_sdp.cpp
        LIBS xc_gfn)

    xc_add_host_test(test_gfn_input_codec
        SOURCES tests/test_gfn_input_codec.cpp
        LIBS xc_gfn)
endif ()
