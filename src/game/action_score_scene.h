#pragma once

#include "audio_engine/dj_audio_engine.h"
#include "audio_engine/dj_telemetry.h"
#include "game/action_score_game.h"
#include "game/input_state.h"
#include "game/scene_mode.h"
#include "game/vfx_renderer.h"

#include <cstdint>

namespace game {

	// Playable v3.0 Action-Score Arcade Mode (--action default).
	class ActionScoreScene final : public ISceneMode {
	public:
		ActionScoreScene(audio::DjAudioEngine& audioEngine, int screenWidth, int screenHeight);
		~ActionScoreScene() override;

		void Shutdown();
		void OnActivated() noexcept;

		const char* Name() const override;
		void HandleEvent(const SDL_Event& event) override;
		void Update(float deltaTime, const bool* keyState) override;
		void Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) override;

	private:
		void RenderHud(Framebuffer& fb) const noexcept;

		audio::DjAudioEngine& audio_;
		int screenWidth_ = 1280;
		int screenHeight_ = 720;

		InputController input_{};
		VfxRenderer vfx_;
		ActionScoreGame game_;

		audio::DjTelemetry latestTelemetry_{};
		uint32_t currentSeed_ = 1u;
		bool playing_ = true;
	};

} // namespace game
