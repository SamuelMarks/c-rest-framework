set(_crf_test_srcs
    test_main.c
    test_log.c
    test_endian.c
    test_pool.c
    test_greatest_oom.c
    test_full_multipart_form_streaming.c
    test_examples.c
)

if(C_REST_ENABLE_SERVER_SENT_EVENTS_SSE)
    list(APPEND _crf_test_srcs test_server_sent_events_sse.c)
endif()
if(C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE)
    list(APPEND _crf_test_srcs test_jwt_json_web_tokens_authentication_middleware.c)
endif()
if(C_REST_FRAMEWORK_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING)
    list(APPEND _crf_test_srcs test_template.c)
endif()
if(C_REST_FRAMEWORK_ENABLE_RESPONSE_COMPRESSION_GZIP_BROTLI)
    list(APPEND _crf_test_srcs test_response_compression_gzip_brotli.c)
endif()
if(C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART
   AND C_REST_FRAMEWORK_THREADING
   AND NOT EMSCRIPTEN
   AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    list(APPEND _crf_test_srcs test_hot_reload.c)
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    list(APPEND _crf_test_srcs
        test_time.c
        test_list.c
        test_string.c
        test_tls_context.c
        test_multiplatform.c
        test_base64.c
        test_str_utils.c
        test_hashmap.c
        test_middleware.c
        test_platform.c
        test_rate_limiting_throttling_middleware.c
        test_mem.c
        test_ts_queue.c
        test_parser.c
        test_multipart.c
        test_orm_integration.c
        test_crypto.c
        test_oauth2.c
        test_openapi.c
        test_router.c
        test_request_response.c
        test_modality.c
    )
    if(C_REST_FRAMEWORK_ENABLE_GRAPHQL)
        list(APPEND _crf_test_srcs test_graphql.c test_graphql_ext.c)
    endif()
    if(NOT EMSCRIPTEN)
        list(APPEND _crf_test_srcs
            test_client.c
            test_tls_integration.c
            test_websocket.c
            test_http23.c
        )
    endif()
endif()

c_rest_add_test(c-rest-framework-tests
    SOURCES ${_crf_test_srcs}
    INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}"
    PTHREAD_POOL_SIZE 8
    TIMEOUT 300
)

if(WIN32 AND MSVC AND MSVC_VERSION LESS 1500)
    target_compile_options(c-rest-framework-tests PRIVATE /Od /Ob0 /Z7)
    target_link_options(c-rest-framework-tests PRIVATE /DEBUG /OPT:NOREF /OPT:NOICF)
endif()

set(_crf_mock_suites
    "test-response-mock:test_response_mock.c:response_mock_suite"
    "test-crypto-mock:test_crypto_mock.c:crypto_mock_suite"
    "test-orm-crud-mock:test_orm_crud_mock.c:orm_crud_mock_suite"
    "test-http23-mock:test_http23_mock.c:http23_mock_suite"
    "test-misc-mock:test_misc_mock.c:misc_mock_suite"
    "test-platform-dos-mock:test_platform_dos_mock.c:platform_dos_suite"
    "test-mem-mock:test_mem_mock.c:mem_mock_suite"
)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    list(APPEND _crf_mock_suites "test-openapi-mock:test_openapi_mock.c:openapi_mock_suite")
endif()

if(C_REST_FRAMEWORK_ENABLE_GRAPHQL)
    list(APPEND _crf_mock_suites "test-graphql-mock:test_graphql_mock.c:graphql_mock_suite")
endif()
if(C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE)
    list(APPEND _crf_mock_suites "test-jwt-middleware-mock:test_jwt_middleware_mock.c:jwt_middleware_mock_suite")
endif()
if(C_REST_ENABLE_SERVER_SENT_EVENTS_SSE)
    list(APPEND _crf_mock_suites "test-sse-mock:test_sse_mock.c:sse_mock_suite")
endif()
if(C_REST_ENABLE_RATE_LIMITING_THROTTLING_MIDDLEWARE)
    list(APPEND _crf_mock_suites "test-rate-limit-mock:test_rate_limit_mock.c:rate_limit_mock_suite")
endif()
if(C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART AND NOT EMSCRIPTEN)
    list(APPEND _crf_mock_suites "test-hot-reload-mock:test_hot_reload_mock.c:hot_reload_mock_suite")
endif()

foreach(_entry IN LISTS _crf_mock_suites)
    string(REPLACE ":" ";" _parts "${_entry}")
    list(GET _parts 0 _tgt)
    list(GET _parts 1 _src)
    list(GET _parts 2 _suite)
    c_rest_add_test(${_tgt}
        SOURCES "${_src}"
        SUITE "${_suite}"
        INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}"
        PTHREAD_POOL_SIZE 4
    )
endforeach()

if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    c_rest_add_test(test-platform-win32-mock
        SOURCES test_platform_win32_mock.c
        SUITE platform_win32_suite
        INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}"
        PTHREAD_POOL_SIZE 4
    )
    target_include_directories(test-platform-win32-mock BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/mock_win32")
endif()
