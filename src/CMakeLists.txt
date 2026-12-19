# Everything that turns samples into samples. Deliberately free of PortAudio and
# any UI, so tests and offline rendering run the same code as a live guitar.
add_library(amp_engine STATIC
    board/home_folder.cpp
    board/home_folder.h
    board/pedal_library.cpp
    board/pedal_library.h
    board/placement.cpp
    board/placement.h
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
    engine/looper.cpp
    engine/looper.h
    engine/oversampler.h
    engine/pedal.cpp
    engine/pedal.h
    engine/pedal_chain.cpp
    engine/pedal_chain.h
    engine/pedals.cpp
    engine/pedals.h
    engine/pitch_shifter.cpp
    engine/pitch_shifter.h
    engine/recent_samples.h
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
    text/parse_number.h
    text/print.h
    tuner/level_check.cpp
    tuner/level_check.h
    tuner/pitch_detector.cpp
    tuner/pitch_detector.h
    tuner/tuner.cpp
    tuner/tuner.h
    tuner/tunings.cpp
    tuner/tunings.h
)
target_include_directories(amp_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(amp_engine PRIVATE amp_warnings)

# The window and the sound card. Separate from the app so that a test can open it.
add_library(amp_gui STATIC
    audio/audio_io.cpp
    audio/audio_io.h
    gui/board_edits.cpp
    gui/board_edits.h
    gui/board_view.cpp
    gui/board_view.h
    gui/level_bar.cpp
    gui/level_bar.h
    gui/level_panel.cpp
    gui/level_panel.h
    gui/library_panel.cpp
    gui/library_panel.h
    gui/looper_controls.cpp
    gui/looper_controls.h
    gui/message_window.cpp
    gui/message_window.h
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
    gui/tuner_panel.cpp
    gui/tuner_panel.h
    gui/widgets.cpp
    gui/widgets.h
)
target_link_libraries(amp_gui PUBLIC amp_engine portaudio raylib imgui PRIVATE amp_warnings)

add_executable(amp_playground main.cpp)
target_compile_definitions(amp_playground PRIVATE AMP_VERSION="${PROJECT_VERSION}")
target_link_libraries(amp_playground PRIVATE amp_gui amp_warnings)
