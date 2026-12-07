#pragma once

#include "audio_engine/dj_audio_engine.h"
#include "audio_engine/dj_telemetry.h"
#include "audio_engine/sample_bank.h"
#include "game/dj_stage_game.h"
#include "game/input_state.h"
#include "game/scene_mode.h"
#include "game/vfx_renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace game {

	// Playable v2.0 Phase 3 Ship-as-Mixer Dark Techno Arcade Stage scene.
	class DjStageScene final : public ISceneMode {
	public:
		DjStageScene(audio::DjAudioEngine& audioEngine, int screenWidth, int screenHeight);
		~DjStageScene() override;

		void Shutdown();

		const char* Name() const override;
		void HandleEvent(const SDL_Event& event) override;
		void Update(float deltaTime, const bool* keyState) override;
		void Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) override;

	private:
		audio::SampleCategory CurrentCategoryForBus(uint8_t busIdx) const noexcept;
		void CycleCategoryForActiveBus() noexcept;
		void RenderHud(Framebuffer& fb) const noexcept;

		audio::DjAudioEngine& audio_;
		int screenWidth_ = 1280;
		int screenHeight_ = 720;

		InputController input_{};
		VfxRenderer vfx_;
		DjStageGame game_;

		audio::DjTelemetry latestTelemetry_{};
		std::array<size_t, audio::kDjBusCount> busCatCursor_{ 0u, 0u, 0u, 0u };
		uint32_t currentSeed_ = 1u;
		bool playing_ = true;
	};

} // namespace game
