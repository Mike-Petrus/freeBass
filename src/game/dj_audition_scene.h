#pragma once

#include "audio_engine/dj_audio_engine.h"
#include "audio_engine/dj_telemetry.h"
#include "audio_engine/sample_bank.h"
#include "game/scene_mode.h"

#include <array>
#include <cstddef>
#include <cstdint>

struct SDL_Gamepad;

namespace game {

	// Interactive Phase 2 Dark Techno 4-Bus Mixer & Sample Audition Dashboard.
	class DjAuditionScene final : public ISceneMode {
	public:
		DjAuditionScene(audio::DjAudioEngine& audioEngine, int screenWidth, int screenHeight);
		~DjAuditionScene() override;

		void Shutdown();

		const char* Name() const override;
		void HandleEvent(const SDL_Event& event) override;
		void Update(float deltaTime, const bool* keyState) override;
		void Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) override;

	private:
		void TryAttachFirstGamepad();
		void DetachGamepad();
		audio::SampleCategory CurrentCategoryForBus(uint8_t busIdx) const noexcept;
		void CycleCategoryForActiveBus() noexcept;

		audio::DjAudioEngine& audio_;
		int screenWidth_ = 1280;
		int screenHeight_ = 720;

		SDL_Gamepad* gamepad_ = nullptr;
		uint32_t gamepadId_ = 0u;

		audio::DjTelemetry latestTelemetry_{};
		uint8_t selectedBus_ = 0u;
		uint32_t currentSeed_ = 1u;
		bool playing_ = true;
		bool filterKeyHeld_ = false;

		std::array<size_t, audio::kDjBusCount> busCatCursor_{ 0u, 0u, 0u, 0u };
		std::array<uint32_t, audio::kDjBusCount> prevHitCounts_{ 0u, 0u, 0u, 0u };
		std::array<float, audio::kDjBusCount> busHitFlashes_{ 0.0f, 0.0f, 0.0f, 0.0f };
		float transitionFlash_ = 0.0f;
	};

} // namespace game
