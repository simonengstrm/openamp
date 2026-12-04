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
    cabinet/cabinet_folder.cpp
    cabinet/cabinet_folder.h
    cabinet/cabinet_models.cpp
    cabinet/cabinet_models.h
    cabinet/wav_file.cpp
    cabinet/wav_file.h
    engine/amp.cpp
    engine/amp.h
    engine/cabinet.cpp
    engine/cabinet.h
    engine/decibel.h
    engine/engine.cpp
    engine/engine.h
    engine/latency_probe.cpp
    engine/latency_probe.h
    engine/limiter.h
    engine/oversampler.h
    engine/pedal.cpp
    engine/pedal.h
    engine/pedal_chain.cpp
    engine/pedal_chain.h
    engine/pedals.cpp
    engine/pedals.h
    engine/smoothed_value.h
    engine/soft_clip.h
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
    gui/board_edits.cpp
    gui/board_edits.h
    gui/board_view.cpp
    gui/board_view.h
    gui/level_bar.cpp
    gui/level_bar.h
    gui/library_panel.cpp
    gui/library_panel.h
    gui/pedal_card.cpp
    gui/pedal_card.h
    gui/pedalboard_window.cpp
    gui/pedalboard_window.h
    gui/preset_panel.cpp
    gui/preset_panel.h
    gui/settings.cpp
    gui/settings.h
    gui/theme.cpp
    gui/theme.h
    gui/widgets.cpp
    gui/widgets.h
)
target_link_libraries(amp_playground PRIVATE amp_engine amp_warnings portaudio raylib imgui)
