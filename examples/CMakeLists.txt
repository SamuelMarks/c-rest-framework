foreach(_crf_example_dir IN ITEMS
    app_node_style
    app_threaded
    app_https_server
    notes
    app_openapi
    app_websockets
    app_http23)
    add_subdirectory(${_crf_example_dir})
endforeach()

if(C_REST_FRAMEWORK_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING)
    add_subdirectory(app_template_engine)
endif()
if(C_REST_FRAMEWORK_ENABLE_GRAPHQL)
    add_subdirectory(app_graphql_api)
endif()
if(C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE)
    add_subdirectory(app_jwt_json_w)
endif()
if(C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING)
    add_subdirectory(app_full_multi)
endif()
if(C_REST_ENABLE_SERVER_SENT_EVENTS_SSE AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    add_subdirectory(app_server_sent_events_sse)
endif()
if(C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART AND NOT EMSCRIPTEN AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    add_subdirectory(app_hot_reload)
endif()
if(NOT EMSCRIPTEN AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    add_subdirectory(app_multi_process)
    if(TARGET c-orm)
        add_subdirectory(oauth2)
    endif()
endif()
