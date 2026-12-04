# Everything that turns samples into samples. Deliberately free of PortAudio and
# any UI, so tests and offline rendering run the same code as a live guitar.
add_library(amp_engine STATIC
    board/pedal_library.cpp
    board/pedal_library.h
    board/preset.cpp
    board/preset.h
    board/preset_folder.cpp
    board/preset_folder.h
    board/session.cpp
    board/session.h
    engine/decibel.h
    engine/engine.cpp
    engine/engine.h
    engine/latency_probe.cpp
    engine/latency_probe.h
    engine/limiter.h
    engine/pedal.cpp
    engine/pedal.h
    engine/pedal_chain.cpp
    engine/pedal_chain.h
    engine/pedals.cpp
    engine/pedals.h
    engine/smoothed_value.h
    script/compiler.cpp
    script/parser.cpp
    script/program.h
    script/script_folder.cpp
    script/script_folder.h
    script/script_pedal.cpp
    script/script_pedal.h
    script/syntax.h
)
target_include_directories(amp_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(amp_engine PRIVATE amp_warnings)

add_executable(amp_playground
    main.cpp
    audio/audio_io.cpp
    audio/audio_io.h
    gui/pedalboard_window.cpp
    gui/pedalboard_window.h
    gui/preset_panel.cpp
    gui/preset_panel.h
    gui/theme.cpp
    gui/theme.h
)
target_link_libraries(amp_playground PRIVATE amp_engine amp_warnings portaudio raylib imgui)
