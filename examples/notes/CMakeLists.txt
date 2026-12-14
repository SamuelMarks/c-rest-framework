c_rest_add_example(app_notes main.c)

if(C_REST_FRAMEWORK_BUILD_TESTING)
    c_rest_add_test(test_notes SOURCES test_notes.c)
endif()
