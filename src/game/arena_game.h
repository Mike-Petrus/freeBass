#pragma once

#include "audio_engine/audio_engine.h"
#include "game/arena_rules.h"
#include "game/input_state.h"
#include "game/vfx_renderer.h"
#include "music_core/music_core.h"

#include <array>
#include <cstdint>

namespace game {

	// Vertical-scrolling music-reactive arcade simulation cleanly separated from rendering.
	class ArenaGame {
	public:
		static constexpr int kMaxShields = 4;

		explicit ArenaGame(audio::AudioEngine& audioEngine) noexcept;

		void Reset(VfxRenderer& vfx) noexcept;
		void Update(float dt,
					const InputState& input,
					const audio::AudioTelemetry& telemetry,
					VfxRenderer& vfx) noexcept;

		void Render(Framebuffer& fb,
					Depthbuffer& db,
					VfxRenderer& vfx,
					const audio::AudioTelemetry& telemetry,
					float elapsedSeconds) const noexcept;

		void SetActiveKey(music::Key key) noexcept { activeKey_ = key; }
		void SetChordDegree(int degree) noexcept { chordDegree_ = degree; }
		int ChordDegree() const noexcept { return chordDegree_; }
		void SetBpm(double bpm) noexcept { bpm_ = bpm; }

		float PlayerX() const noexcept { return playerX_; }
		float PlayerY() const noexcept { return playerY_; }
		bool IsGameOver() const noexcept { return gameOver_; }
		int Combo() const noexcept { return combo_; }
		uint8_t IntensityLayer() const noexcept { return activeLayer_; }

	private:
		struct Projectile {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float vy = 0.0f;
			float life = 0.0f;
			int damage = 1;
			bool beatSynced = false;
			bool active = false;
		};

		struct MelodicOrb {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float spin = 0.0f;
			int scaleOffset = 0;
			bool active = false;
		};

		struct RhythmGate {
			float centerX = 0.0f;
			float y = 0.0f;
			float gapHalfW = 1.65f;
			bool cleared = false;
			bool hitPylon = false;
			bool active = false;
		};

		struct HazardShard {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float rot = 0.0f;
			float rotSpeed = 2.0f;
			int hp = 2;
			bool grazed = false;
			bool active = false;
		};

		struct HarmonicCore {
			float x = 0.0f;
			float y = 0.0f;
			float rotX = 0.0f;
			float rotY = 0.0f;
			int hp = 5;
			int maxHp = 5;
			bool isOctahedron = false;
			float hitFlash = 0.0f;
			bool active = false;
		};

		struct DashAfterimage {
			float x = 0.0f;
			float y = 0.0f;
			float angle = 0.0f;
			float age = 0.0f;
			float lifetime = 0.25f;
			bool beatSynced = false;
			bool active = false;
		};

		void OnBeatStep(uint64_t step, VfxRenderer& vfx) noexcept;
		void AddCombo(int amount) noexcept;
		void ApplyDamage(VfxRenderer& vfx) noexcept;
		void SyncAudioLayer() noexcept;
		float NextRand01() noexcept;

		void SpawnProjectile(float x, float y, float dirX, float dirY, bool beatSynced) noexcept;
		void SpawnOrb(float x, float y, float vx, int scaleOffset) noexcept;
		void SpawnGate(float centerX, float y, float gapHalfW) noexcept;
		void SpawnShard(float x, float y, float vx, float rotSpeed) noexcept;
		void SpawnCore(float x, float y, bool octahedron, int hp) noexcept;
		void SpawnAfterimage(float x, float y, float angle, bool beatSynced) noexcept;

		void RenderHud(Framebuffer& fb, const VfxRenderer& vfx, const audio::AudioTelemetry& telemetry, float elapsedSeconds) const noexcept;

		audio::AudioEngine& audio_;
		music::Key activeKey_{ music::PitchClass::D, music::ScaleType::Phrygian };
		int chordDegree_ = 0;
		double bpm_ = 132.0;

		// Player state
		float playerX_ = 0.0f;
		float playerY_ = -4.8f;
		float playerVx_ = 0.0f;
		float playerVy_ = 0.0f;
		float aimX_ = 0.0f;
		float aimY_ = 1.0f;
		float playerAngle_ = 0.0f;

		int shields_ = kMaxShields;
		bool gameOver_ = false;
		float invulnTimer_ = 0.0f;
		float shootCooldown_ = 0.0f;
		float dashCooldown_ = 0.0f;
		float dashTimer_ = 0.0f;
		float dashDirX_ = 0.0f;
		float dashDirY_ = 1.0f;
		bool dashBeatSynced_ = false;
		float afterimageAccum_ = 0.0f;

		int combo_ = 0;
		float comboDecayGrace_ = 0.0f;
		float comboDecayTick_ = 0.0f;
		uint8_t activeLayer_ = 0;
		uint8_t lastSentLayer_ = 255u;

		float damageFlash_ = 0.0f;
		float beatDashFlash_ = 0.0f;
		float shakeTimer_ = 0.0f;
		float shakeMagnitude_ = 0.0f;

		uint64_t lastGlobalStep_ = 0;
		bool hasStepBaseline_ = false;
		double fallbackStepAccum_ = 0.0;
		uint64_t fallbackStepCounter_ = 0;
		uint32_t rngState_ = 0xCAFEBABEu;
		int orbWavePhase_ = 0;
		float phraseCenterX_ = 0.0f;
		float phraseDir_ = 1.0f;
		uint32_t coreHitMelodyStep_ = 0;

		std::array<Projectile, 64> projectiles_{};
		std::array<MelodicOrb, 64> orbs_{};
		std::array<RhythmGate, 12> gates_{};
		std::array<HazardShard, 64> shards_{};
		std::array<HarmonicCore, 16> cores_{};
		std::array<DashAfterimage, 12> afterimages_{};
	};

} // namespace game
