#pragma once

#include "audio_engine/audio_engine.h"
#include "game/arena_game.h"
#include "game/input_state.h"
#include "game/scene_mode.h"
#include "game/vfx_renderer.h"

#include <cstddef>

namespace game {

	// Playable vertical-scrolling music-reactive arena visualizer & interactive audio harness.
	class VisualizerScene final : public ISceneMode {
	public:
		VisualizerScene(audio::AudioEngine& audioEngine, int screenWidth, int screenHeight);

		void Shutdown();

		const char* Name() const override;
		void HandleEvent(const SDL_Event& event) override;
		void Update(float deltaTime, const bool* keyState) override;
		void Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) override;

	private:
		audio::AudioEngine& audio_;
		InputController input_{};
		VfxRenderer vfx_;
		ArenaGame arena_;

		bool playing_ = true;
		double bpm_ = 132.0;
		int chordDegree_ = 0;
		size_t drumPresetIndex_ = 3; // EuclideanTechno
		size_t scaleIndex_ = 2;      // Phrygian
		size_t genreIndex_ = 0;      // DarkTechno
		uint8_t auditionBuildStep_ = 0u;
	};

} // namespace game
