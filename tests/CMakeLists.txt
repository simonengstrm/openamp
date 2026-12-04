add_executable(engine_test engine_test.cpp)
target_link_libraries(engine_test PRIVATE amp_engine amp_warnings)

add_test(NAME engine COMMAND engine_test)

add_executable(script_test script_test.cpp)
target_link_libraries(script_test PRIVATE amp_engine amp_warnings)

add_test(NAME script COMMAND script_test ${PROJECT_SOURCE_DIR}/pedals)
