#pragma once

#include "audio_engine/audio_engine.h"
#include "audio_engine/telemetry.h"
#include "game/arena_rules.h"
#include "game/vfx_renderer.h"
#include "music_core/genre_library.h"

#include <array>
#include <cstdint>

namespace game {

	struct SpecialCorePickup {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float spin = 0.0f;
		bool active = false;
	};

	struct SoloRibbonOrb {
		float x = 0.0f;
		float y = 0.0f;
		float spin = 0.0f;
		float beatOffset = 0.0f;
		float durationBeats = 0.5f;
		uint8_t noteIndex = 0u;
		uint8_t midiNote = 60u;
		bool isSustainedClimax = false;
		bool accent = false;
		bool hit = false;
		bool missed = false;
		bool active = false;
	};

	struct SpecialShockwave {
		float x = 0.0f;
		float y = 0.0f;
		float radius = 0.4f;
		float maxRadius = 4.6f;
		float age = 0.0f;
		float lifetime = 0.48f;
		uint32_t color = 0xFFD850FFu;
		bool clearShards = true;
		bool clearEnemyBolts = true;
		bool active = false;
	};

	struct SpecialFrameEvents {
		int scoreAwarded = 0;
		int comboAwarded = 0;
		int progressPoints = 0;
		float breakdownCharge = 0.0f;
		bool shouldClearEnemiesForSolo = false;
		bool orchestralShockwaveFired = false;
		bool triggerSpecialActivatedBanner = false;
		bool triggerSpecialEndedBanner = false;
	};

	// Manages held, player-activated Genre Specials, SpecialCore charge pickups,
	// Solo Note Ribbons (GrooveMetal / SymphonicMetal), and Special Shockwaves.
	class SpecialSystem {
	public:
		static constexpr float kMaxCharge = 100.0f;
		static constexpr float kCorePickupCharge = 35.0f;
		static constexpr uint8_t kSpecialDurationBars = 8u;
		static constexpr size_t kMaxSpecialCores = 4;
		static constexpr size_t kMaxSoloOrbs = 32;
		static constexpr size_t kMaxShockwaves = 8;

		static const char* SpecialName(music::GenreId genre) noexcept;
		static uint32_t SpecialColor(music::GenreId genre) noexcept;

		void SetMusicContext(music::Key key, const music::ChordProgression& prog) noexcept;

		void Reset() noexcept;
		void Cancel(audio::AudioEngine& audio) noexcept;

		void AddCharge(float amount, bool allowed) noexcept;
		void InstantCharge() noexcept;
		bool SpawnSpecialCore(float x, float y) noexcept;

		bool TryActivate(music::GenreId genre,
						 double bpm,
						 uint32_t currentBar,
						 float baseScrollSpeed,
						 bool isFreeFlight,
						 bool inBreakdown,
						 audio::AudioEngine& audio,
						 VfxRenderer& vfx,
						 SpecialFrameEvents& outEvents) noexcept;

		void EmitSubShockwave(float x, float y, VfxRenderer& vfx) noexcept;

		void Update(float dt,
					float baseScrollSpeed,
					double bpm,
					float playerX,
					float playerY,
					bool isFreeFlight,
					bool inBreakdown,
					const audio::AudioTelemetry& telemetry,
					audio::AudioEngine& audio,
					VfxRenderer& vfx,
					SpecialFrameEvents& outEvents) noexcept;

		void Render(Framebuffer& fb,
					VfxRenderer& vfx,
					const audio::AudioTelemetry& telemetry,
					float elapsedSeconds) const noexcept;

		void RenderPlayerReadyAura(Framebuffer& fb,
								   const VfxRenderer& vfx,
								   float playerX,
								   float playerY,
								   music::GenreId genre,
								   float elapsedSeconds) const noexcept;

		void RenderHud(Framebuffer& fb,
					   const VfxRenderer& vfx,
					   music::GenreId genre,
					   float elapsedSeconds,
					   int x,
					   int y) const noexcept;

		float Charge() const noexcept { return charge_; }
		float ChargeNorm() const noexcept;
		bool IsReady() const noexcept { return !active_ && charge_ >= kMaxCharge; }
		bool IsActive() const noexcept { return active_; }
		music::GenreId ActiveGenre() const noexcept { return activeGenre_; }
		float DurationRemainingNorm() const noexcept;
		int SoloStreak() const noexcept { return soloStreak_; }
		int SoloNotesHit() const noexcept { return soloNotesHit_; }
		int SoloNotesMissed() const noexcept { return soloNotesMissed_; }
		int ActiveSoloOrbCount() const noexcept;
		int ActiveSpecialCoreCount() const noexcept;
		int ActiveShockwaveCount() const noexcept;
		const std::array<SoloRibbonOrb, kMaxSoloOrbs>& SoloOrbs() const noexcept { return soloOrbs_; }
		const std::array<SpecialShockwave, kMaxShockwaves>& Shockwaves() const noexcept { return shockwaves_; }

		float ScrollSpeedMultiplier() const noexcept;
		float EnemySpeedMultiplier() const noexcept;
		bool GrantsPiercingOverclock() const noexcept;
		bool TriggersSubShockwave() const noexcept;
		bool PauseHazardSpawns() const noexcept;
		bool PauseNormalCombatClutter() const noexcept;

	private:
		void SpawnSoloRibbon(music::GenreId genre, float baseScrollSpeed, double bpm) noexcept;
		void SpawnShockwaveInternal(float x,
									float y,
									float maxRadius,
									float lifetime,
									uint32_t color,
									bool clearShards,
									bool clearEnemyBolts) noexcept;

		float charge_ = 0.0f;
		bool active_ = false;
		music::GenreId activeGenre_ = music::GenreId::DarkTechno;
		uint8_t elapsedBars_ = 0u;
		uint32_t lastTelemetryBar_ = 0u;
		bool hasTelemetryBarBaseline_ = false;
		double fallbackBarAccum_ = 0.0;
		float activeTimer_ = 0.0f;
		float totalDurationEst_ = 14.5f;
		float velvetBlend_ = 0.0f;
		int soloStreak_ = 0;
		int soloNotesHit_ = 0;
		int soloNotesMissed_ = 0;
		uint32_t rngState_ = 0x7B59C3A1u;
		music::Key key_{ music::PitchClass::D, music::ScaleType::Phrygian };
		music::ChordProgression prog_{};
		bool hasMusicContext_ = false;

		std::array<SpecialCorePickup, kMaxSpecialCores> cores_{};
		std::array<SoloRibbonOrb, kMaxSoloOrbs> soloOrbs_{};
		std::array<SpecialShockwave, kMaxShockwaves> shockwaves_{};
	};

} // namespace game
