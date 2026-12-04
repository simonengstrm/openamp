add_executable(engine_test engine_test.cpp)
target_link_libraries(engine_test PRIVATE amp_engine amp_warnings)

add_test(NAME engine COMMAND engine_test)

add_executable(script_test script_test.cpp)
target_link_libraries(script_test PRIVATE amp_engine amp_warnings)

add_test(NAME script COMMAND script_test ${PROJECT_SOURCE_DIR}/pedals)

add_executable(board_test board_test.cpp)
target_link_libraries(board_test PRIVATE amp_engine amp_warnings)

add_test(NAME board COMMAND board_test ${PROJECT_SOURCE_DIR}/pedals ${PROJECT_SOURCE_DIR}/presets)

add_executable(amp_test amp_test.cpp)
target_link_libraries(amp_test PRIVATE amp_engine amp_warnings)

add_test(NAME amp COMMAND amp_test)

add_executable(tuner_test tuner_test.cpp)
target_link_libraries(tuner_test PRIVATE amp_engine amp_warnings)

add_test(NAME tuner COMMAND tuner_test)

add_executable(looper_test looper_test.cpp)
target_link_libraries(looper_test PRIVATE amp_engine amp_warnings)

add_test(NAME looper COMMAND looper_test)

# Not among the others because it opens a window.
add_executable(window_test window_test.cpp)
target_link_libraries(window_test PRIVATE amp_gui amp_warnings)
