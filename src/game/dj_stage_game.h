#pragma once

#include "audio_engine/dj_audio_engine.h"
#include "audio_engine/dj_telemetry.h"
#include "game/dj_stage_rules.h"
#include "game/input_state.h"
#include "game/vfx_renderer.h"
#include "renderer/depthbuffer.h"
#include "renderer/framebuffer.h"

#include <array>
#include <cstdint>

namespace game {

	struct DjProjectile {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float baseX = 0.0f;
		float age = 0.0f;
		float damage = 1.0f;
		float width = 0.14f;
		float zigAmp = 0.0f;
		float zigFreq = 0.0f;
		float zigPhase = 0.0f;
		uint32_t color = 0xFFFFFFFFu;
		uint32_t pierceId = 0u;
		uint8_t weaponBus = 1u;
		DjWeaponKind kind = DjWeaponKind::RapidPinpointStream;
		bool piercing = false;
		bool jaggedAlt = false;
		bool active = false;
	};

	struct DjPulseRing {
		float x = 0.0f;
		float y = 0.0f;
		float startY = 0.0f;
		float speedY = 16.0f;
		float radius = 0.85f;
		float maxRadius = 4.6f;
		float halfWidth = 0.85f;
		float maxHalfWidth = 4.6f;
		float thickness = 0.55f;
		float age = 0.0f;
		float duration = 1.25f;
		float damage = 2.5f;
		uint32_t color = 0xFF3428FFu;
		uint32_t ringId = 0u;
		uint8_t weaponBus = 0u;
		bool inDriveZone = false;
		bool rollingSubAlt = false;
		float crushRadiusScale = 1.0f;
		bool active = false;
	};

	struct DjEnemy {
		DjEnemyKind kind = DjEnemyKind::SwarmCluster;
		float x = 0.0f;
		float y = 0.0f;
		float anchorX = 0.0f;
		float vy = -2.2f;
		float weaveAmp = 0.0f;
		float weaveFreq = 2.5f;
		float phase = 0.0f;
		float radius = 0.42f;
		float hp = 2.0f;
		float maxHp = 2.0f;
		float hitFlash = 0.0f;
		int64_t scoreValue = 100;
		uint32_t lastHitPierceId = 0u;
		uint32_t lastHitRingId = 0u;
		bool active = false;
	};

	struct DjBonusOrb {
		DjBonusOrbKind kind = DjBonusOrbKind::Standard;
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = -3.4f;
		float anchorX = 0.0f;
		float anchorY = 0.0f;
		float waveAmp = 0.25f;
		float waveAmpY = 0.0f;
		float waveFreq = 3.4f;
		float phase = 0.0f;
		float rotAngle = 0.0f;
		int64_t value = 100;
		uint32_t color = 0x38FF9CFFu;
		bool highValue = false;
		bool fullScreen = false;
		bool active = false;
	};

	struct DjBossAttack {
		enum class Kind : uint8_t {
			PlasmaColumn = 0,
			OrbBolt
		};

		Kind kind = Kind::PlasmaColumn;
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float halfWidth = 0.42f;
		float telegraphBeats = 1.5f;
		float elapsedBeats = 0.0f;
		float activeTimer = 0.0f;
		float activeDuration = 0.35f;
		bool firing = false;
		bool active = false;
	};

	struct DjBossState {
		DjBossKind kind = DjBossKind::None;
		float x = 0.0f;
		float y = 9.5f;
		float targetY = 4.6f;
		float hp = 0.0f;
		float maxHp = 100.0f;
		float hitFlash = 0.0f;
		float spinAngle = 0.0f;
		uint8_t startBar = 24u;
		uint8_t endBar = 32u;
		uint8_t vulnerableBus = 0u;
		bool retreating = false;
		bool active = false;
		uint32_t lastHitPierceId = 0u;
		uint32_t lastHitRingId = 0u;
	};

	struct DjFillSweepWave {
		float y = kDjRailY;
		float speed = 19.0f;
		float damage = 3.2f;
		uint32_t sweepId = 0u;
		uint32_t color = 0xFF42D0FFu;
		bool active = false;
	};

	struct DjPeakShockwave {
		float progress = 0.0f;
		float duration = 0.65f;
		uint32_t color = 0xFFFFFFFFu;
		bool active = false;
	};

	// Playable v2.0 Phase 3 Ship-as-Mixer simulation & 3D software-rendered playfield.
	class DjStageGame {
	public:
		static constexpr size_t kMaxProjectiles = 96;
		static constexpr size_t kMaxPulseRings = 16;
		static constexpr size_t kMaxEnemies = 48;
		static constexpr size_t kMaxBonusOrbs = 256;
		static constexpr size_t kMaxBossAttacks = 32;

		explicit DjStageGame(audio::DjAudioEngine& audioEngine);

		void Reset(VfxRenderer& vfx);
		void Update(float dt,
					const InputState& input,
					const audio::DjTelemetry& telemetry,
					VfxRenderer& vfx);
		void Render(Framebuffer& fb,
					Depthbuffer& db,
					const VfxRenderer& vfx,
					const audio::DjTelemetry& telemetry,
					float elapsedSeconds) const;

		// Read-only accessors for HUD & unit tests
		StageOutcome Outcome() const noexcept { return outcome_; }
		int Shields() const noexcept { return shields_; }
		int64_t Score() const noexcept { return score_; }
		uint8_t ActiveBus() const noexcept { return activeBus_; }
		float FlipProgress() const noexcept { return flipProgress_; }
		float ShipX() const noexcept { return shipX_; }
		float ShipY() const noexcept { return shipY_; }
		float ShipHeadingAngle() const noexcept { return shipHeadingAngle_; }
		bool IsBonusFlightActive() const noexcept { return bonusFlightActive_; }
		float InvulnTimer() const noexcept { return invulnTimer_; }
		bool MidBossDefeated() const noexcept { return midBossDefeated_; }
		int BossesDefeated() const noexcept { return bossesDefeated_; }
		const DjBossState& Boss() const noexcept { return boss_; }
		const char* BannerText() const noexcept { return bannerText_; }
		float BannerTimer() const noexcept { return bannerTimer_; }
		const char* CalloutText() const noexcept { return calloutText_; }
		float CalloutTimer() const noexcept { return calloutTimer_; }
		float LastShipEmissive() const noexcept { return lastShipGlow_.emissive01; }
		DjWeaponKind LastSpawnedWeapon() const noexcept { return lastSpawnedWeapon_; }
		float LastSpawnedDamage() const noexcept { return lastSpawnedDamage_; }
		float LastSpawnedAoERadius() const noexcept { return lastSpawnedAoERadius_; }
		bool LastSpawnedPulseRollingSub() const noexcept { return lastSpawnedPulseRollingSub_; }

		size_t ActiveProjectileCount() const noexcept;
		size_t ActivePulseRingCount() const noexcept;
		size_t ActiveEnemyCount() const noexcept;
		size_t ActiveBonusOrbCount() const noexcept;
		size_t ActiveBonusOrbCountByKind(DjBonusOrbKind kind) const noexcept;
		size_t ActiveBossAttackCount() const noexcept;
		float HighestActivePulseRingY() const noexcept;
		const Mesh& ShipSolidMesh(uint8_t busIdx) const noexcept {
			return shipSolidMeshes_[std::min<uint8_t>(busIdx, static_cast<uint8_t>(audio::kDjBusCount - 1u))];
		}

		// Deterministic test helpers
		bool SpawnEnemyForTest(DjEnemyKind kind, float x, float y, float hp) noexcept;
		bool SpawnBossOrbBoltForTest(float x, float y, float vx, float vy) noexcept;
		void DamageBossForTest(float baseDamage, uint8_t weaponBus, VfxRenderer& vfx) noexcept;
		void SetShieldsForTest(int shields) noexcept;

	private:
		void BuildShipMeshes();
		void HandleBusUnlockAndSectionEvents(const audio::DjTelemetry& telemetry, VfxRenderer& vfx) noexcept;
		void HandleControls(float dt,
							const InputState& input,
							const audio::DjTelemetry& telemetry,
							VfxRenderer& vfx) noexcept;
		void FireBeatSyncedWeapon(uint8_t busIdx,
								  const audio::DjTelemetry& telemetry,
								  VfxRenderer& vfx) noexcept;
		void SpawnFillSweepWave(uint32_t color) noexcept;
		void SpawnPeakShockwave(uint32_t color) noexcept;

		void SpawnWaveForBar(uint32_t bar,
							 music::StageSectionKind sec,
							 const audio::DjTelemetry& telemetry) noexcept;
		void SpawnIntroProjectileVolley(uint32_t bar, uint8_t subStep) noexcept;
		void SpawnBonusOrb(float x,
						   float y,
						   DjBonusOrbKind kind,
						   bool fullScreen = false,
						   float vx = 0.0f,
						   float vy = -3.2f,
						   float waveAmp = 0.25f,
						   float waveAmpY = 0.0f,
						   float waveFreq = 3.4f) noexcept;
		void SpawnBonusConstellation(uint32_t waveIndex) noexcept;
		void SpawnBonusStreamPulse(uint32_t pulseIndex) noexcept;
		void ClearBonusOrbsWithFadeSparks(VfxRenderer& vfx) noexcept;
		void StartBossEncounter(DjBossKind kind,
								const audio::DjTelemetry& telemetry,
								VfxRenderer& vfx) noexcept;
		void UpdateBoss(float dt,
						double bpm,
						const audio::DjTelemetry& telemetry,
						VfxRenderer& vfx) noexcept;
		void UpdateIncomingAttacks(float dt, double bpm, VfxRenderer& vfx) noexcept;
		void RenderScrollingBarLines(Framebuffer& fb,
									 const VfxRenderer& vfx,
									 const audio::DjTelemetry& telemetry,
									 float railVisibility) const noexcept;
		void DamageBoss(float baseDamage,
						uint8_t weaponBus,
						VfxRenderer& vfx) noexcept;
		void DamagePlayer(VfxRenderer& vfx) noexcept;
		void ClearActiveHazards() noexcept;
		void SetBanner(const char* text, uint32_t color, float duration = 2.0f) noexcept;
		void SetCallout(const char* text, uint32_t color, float duration = 1.4f) noexcept;
		float NextRand01() noexcept;

		audio::DjAudioEngine& audio_;

		std::array<Mesh, audio::kDjBusCount> shipSolidMeshes_{};
		std::array<DjProjectile, kMaxProjectiles> projectiles_{};
		std::array<DjPulseRing, kMaxPulseRings> pulseRings_{};
		std::array<DjEnemy, kMaxEnemies> enemies_{};
		std::array<DjBonusOrb, kMaxBonusOrbs> bonusOrbs_{};
		std::array<DjBossAttack, kMaxBossAttacks> bossAttacks_{};
		std::array<DjFillSweepWave, 4> fillSweeps_{};
		std::array<DjPeakShockwave, 4> peakShockwaves_{};

		DjBossState boss_{};
		StageOutcome outcome_ = StageOutcome::Playing;
		int shields_ = kDjMaxShields;
		int64_t score_ = 0;
		bool midBossDefeated_ = false;
		int bossesDefeated_ = 0;

		float shipX_ = 0.0f;
		float shipY_ = kDjRailY;
		float shipTilt_ = 0.0f;
		float shipHeadingAngle_ = 0.0f;
		float shipBankRoll_ = 0.0f;
		float shipVx_ = 0.0f;
		float shipVy_ = 0.0f;
		bool bonusFlightActive_ = false;
		bool midBarBonusWaveSpawned_ = false;
		uint8_t bonusBeatInBar_ = 0u;
		audio::BreakdownSubPhase prevBreakdownSubPhase_ = audio::BreakdownSubPhase::None;
		uint8_t activeBus_ = 0u;
		uint8_t prevShipBus_ = 0u;
		bool hasPendingBusSync_ = false;
		uint8_t pendingBusSyncTarget_ = 0u;
		float flipProgress_ = 1.0f;
		float flipDir_ = 1.0f;
		ShipGlowMetrics lastShipGlow_{};

		float invulnTimer_ = 0.0f;
		float damageFlash_ = 0.0f;
		float beatDashFlash_ = 0.0f;
		float shakeTimer_ = 0.0f;
		float shakeIntensity_ = 0.0f;
		float sparkAccum_ = 0.0f;
		float filterHoldAmount_ = 0.0f;
		bool prevPerfPadHeld_ = false;
		uint8_t introBeatInBar_ = 0u;

		uint32_t prevBar_ = 0u;
		uint8_t prevBarInPhrase_ = 0u;
		bool fillExecutedThisBar_ = false;
		uint8_t prevSectionKind_ = 0u;
		bool telemetryPrimed_ = false;
		uint32_t bossAttackBeatCounter_ = 0u;
		float prevBeatPhase_ = 0.0f;
		bool hasTriggeredBreakdownWing_ = false;

		std::array<bool, audio::kDjBusCount> prevBusUnlocked_{ true, false, false, false };
		std::array<bool, audio::kDjBusCount> prevBusOverheated_{ false, false, false, false };
		std::array<uint32_t, audio::kDjBusCount> prevBusHitCounter_{ 0u, 0u, 0u, 0u };

		uint32_t nextPierceId_ = 1u;
		uint32_t nextRingId_ = 1u;
		uint32_t nextSweepId_ = 1u;
		uint32_t rngState_ = 0x2468ACE1u;

		DjWeaponKind lastSpawnedWeapon_ = DjWeaponKind::AoEPulseRing;
		float lastSpawnedDamage_ = 0.0f;
		float lastSpawnedAoERadius_ = 0.0f;
		bool lastSpawnedPulseRollingSub_ = false;

		char bannerText_[48]{};
		uint32_t bannerColor_ = 0xFFFFFFFFu;
		float bannerTimer_ = 0.0f;

		char calloutText_[48]{};
		uint32_t calloutColor_ = 0xFFFFFFFFu;
		float calloutTimer_ = 0.0f;
	};

} // namespace game
