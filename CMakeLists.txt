cmake_minimum_required(VERSION 3.24)

# Audio code in an unoptimized build can miss its deadline, so optimize unless
# told otherwise. Has to come before project(), which on Windows would otherwise
# seed the cache with Debug. Multi-config generators ignore it.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build configuration")
endif()

project(amp_playground VERSION 0.1.0 LANGUAGES C CXX)

# GLFW, bundled with raylib, still asks for a CMake older than 4.x accepts.
if(NOT CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---------------------------------------------------------------------------
# PortAudio. For ASIO, configure with -DPA_USE_ASIO=ON; PortAudio then downloads
# Steinberg's SDK, which has its own license.
# ---------------------------------------------------------------------------
include(FetchContent)
set(PA_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(PA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(portaudio
    GIT_REPOSITORY https://github.com/PortAudio/portaudio.git
    GIT_TAG da2a674c4d08f6b099d2f964ba5c03905720538f
)
FetchContent_MakeAvailable(portaudio)

# ---------------------------------------------------------------------------
# raylib and Dear ImGui for the window. The rlImGui tag for raylib 5.5 needs Dear
# ImGui 1.92+, so their versions have to move together.
# ---------------------------------------------------------------------------
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.7
    GIT_SHALLOW TRUE
)
FetchContent_Declare(rlimgui
    GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
    GIT_TAG Raylib_5_5
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(raylib imgui rlimgui)

# Neither of these two ships a CMakeLists.
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${rlimgui_SOURCE_DIR}/rlImGui.cpp
)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${rlimgui_SOURCE_DIR})
target_link_libraries(imgui PUBLIC raylib)
target_compile_definitions(imgui PRIVATE NO_FONT_AWESOME)

# ---------------------------------------------------------------------------
# Our own targets
# ---------------------------------------------------------------------------
add_library(amp_warnings INTERFACE)
if(MSVC)
    target_compile_options(amp_warnings INTERFACE /W4 /permissive- /utf-8)
    # It recommends functions that only exist on Windows.
    target_compile_definitions(amp_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(amp_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

# Executables land in the binary dir root for every configuration.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
foreach(config IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config} ${CMAKE_BINARY_DIR})
endforeach()

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)

# ---------------------------------------------------------------------------
# What is in a release: cmake --install build --component app --prefix <folder>
# ---------------------------------------------------------------------------
if(APPLE)
    set(app_dir "Amp Playground.app/Contents/MacOS")
    set(examples_dir "Amp Playground.app/Contents/Resources")
    configure_file(packaging/Info.plist.in Info.plist @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Info.plist
        DESTINATION "Amp Playground.app/Contents" COMPONENT app)
else()
    set(app_dir .)
    set(examples_dir .)
endif()
install(TARGETS amp_playground RUNTIME DESTINATION ${app_dir} COMPONENT app)
install(DIRECTORY pedals DESTINATION ${examples_dir} COMPONENT app FILES_MATCHING PATTERN "*.pedal")
install(DIRECTORY presets DESTINATION ${examples_dir} COMPONENT app FILES_MATCHING PATTERN "*.preset")
install(FILES README.md LICENSE DESTINATION . COMPONENT app)
install(DIRECTORY docs DESTINATION . COMPONENT app)
install(FILES ${portaudio_SOURCE_DIR}/LICENSE.txt
    DESTINATION licenses RENAME portaudio.txt COMPONENT app)
install(FILES ${raylib_SOURCE_DIR}/LICENSE
    DESTINATION licenses RENAME raylib.txt COMPONENT app)
install(FILES ${raylib_SOURCE_DIR}/src/external/glfw/LICENSE.md
    DESTINATION licenses RENAME glfw.txt COMPONENT app)
install(FILES ${imgui_SOURCE_DIR}/LICENSE.txt
    DESTINATION licenses RENAME imgui.txt COMPONENT app)
install(FILES ${rlimgui_SOURCE_DIR}/LICENSE
    DESTINATION licenses RENAME rlimgui.txt COMPONENT app)
