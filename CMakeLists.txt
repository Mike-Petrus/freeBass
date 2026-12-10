cmake_minimum_required(VERSION 3.20)

project(freebass VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

find_package(SDL3 CONFIG REQUIRED)

function(freebass_apply_warnings target_name)
	if(MSVC)
		target_compile_options(${target_name} PRIVATE /W4)
	else()
		target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
	endif()
endfunction()

# 1. Pure C++20 music theory & timing library (zero external dependencies)
add_library(music_core STATIC
	src/music_core/music_core.cpp
	src/music_core/pitch.cpp
	src/music_core/chords.cpp
	src/music_core/rhythm.cpp
	src/music_core/clock.cpp
	src/music_core/timing_theory.cpp
	src/music_core/harmony_theory.cpp
	src/music_core/motif_composer.cpp
	src/music_core/stage_blueprint.cpp
	src/music_core/dark_techno_stage.cpp
	src/music_core/genre_library.cpp
	src/music_core/song_director.cpp
	src/music_core/theory_composer.cpp
)
target_include_directories(music_core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_compile_features(music_core PUBLIC cxx_std_20)
freebass_apply_warnings(music_core)

# 2. Lightweight unit test executables
add_executable(music_core_tests
	tests/music_core_tests.cpp
)
target_link_libraries(music_core_tests PRIVATE music_core)
freebass_apply_warnings(music_core_tests)

add_test(NAME music_core_tests COMMAND music_core_tests)

add_executable(audio_engine_tests
	tests/audio_engine_tests.cpp
	src/audio_engine/audio_engine.cpp
	src/audio_engine/dj_audio_engine.cpp
	src/audio_engine/dsp_synth.cpp
	src/audio_engine/edm_synth.cpp
	src/audio_engine/guitar_amp.cpp
	src/audio_engine/sample_bank.cpp
	src/audio_engine/tsf_impl.cpp
)
target_link_libraries(audio_engine_tests PRIVATE music_core SDL3::SDL3)
target_include_directories(audio_engine_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_include_directories(audio_engine_tests SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party)
target_compile_definitions(audio_engine_tests PRIVATE
	FREEBASS_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/assets/samples"
)
freebass_apply_warnings(audio_engine_tests)

add_test(NAME audio_engine_tests COMMAND audio_engine_tests)

add_executable(game_tests
	tests/game_tests.cpp
	src/game/action_score_game.cpp
	src/game/arena_game.cpp
	src/game/color_palette.cpp
	src/game/dj_stage_game.cpp
	src/game/enemy_system.cpp
	src/game/riff_builder.cpp
	src/game/special_system.cpp
	src/game/vfx_renderer.cpp
	src/game/wing_visualizer.cpp
	src/audio_engine/audio_engine.cpp
	src/audio_engine/dj_audio_engine.cpp
	src/audio_engine/dsp_synth.cpp
	src/audio_engine/edm_synth.cpp
	src/audio_engine/guitar_amp.cpp
	src/audio_engine/sample_bank.cpp
	src/audio_engine/tsf_impl.cpp
	renderer/draw.cpp
	renderer/rasterizer.cpp
	scene/mesh.cpp
)
target_link_libraries(game_tests PRIVATE music_core SDL3::SDL3)
target_include_directories(game_tests PRIVATE
	${CMAKE_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/src
)
target_include_directories(game_tests SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party)
target_compile_definitions(game_tests PRIVATE
	FREEBASS_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/assets/samples"
)
freebass_apply_warnings(game_tests)

add_test(NAME game_tests COMMAND game_tests)

# 3. Main executable: SDL3 host, TinySoundFont audio engine, game scenes, and untouched renderer core
add_executable(freebass
	src/main.cpp
	src/audio_engine/audio_engine.cpp
	src/audio_engine/dj_audio_engine.cpp
	src/audio_engine/dsp_synth.cpp
	src/audio_engine/edm_synth.cpp
	src/audio_engine/guitar_amp.cpp
	src/audio_engine/sample_bank.cpp
	src/audio_engine/tsf_impl.cpp
	src/game/action_score_game.cpp
	src/game/action_score_scene.cpp
	src/game/arena_game.cpp
	src/game/color_palette.cpp
	src/game/demo_sandbox_scene.cpp
	src/game/dj_audition_scene.cpp
	src/game/dj_stage_game.cpp
	src/game/dj_stage_scene.cpp
	src/game/enemy_system.cpp
	src/game/input_state.cpp
	src/game/riff_builder.cpp
	src/game/special_system.cpp
	src/game/vfx_renderer.cpp
	src/game/visualizer_scene.cpp
	src/game/wing_visualizer.cpp
	renderer/draw.cpp
	renderer/rasterizer.cpp
	scene/camera.cpp
	scene/mesh.cpp
)
target_link_libraries(freebass PRIVATE music_core SDL3::SDL3)
target_include_directories(freebass PRIVATE
	${CMAKE_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/src
)
target_include_directories(freebass SYSTEM PRIVATE
	${CMAKE_SOURCE_DIR}/third_party
)
target_compile_definitions(freebass PRIVATE
	FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
	FREEBASS_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/assets/samples"
)
freebass_apply_warnings(freebass)

# Copies SDL3.dll to output directory on Windows
if(WIN32)
	add_custom_command(TARGET freebass POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:SDL3::SDL3>
		$<TARGET_FILE_DIR:freebass>
		VERBATIM
	)
endif()
