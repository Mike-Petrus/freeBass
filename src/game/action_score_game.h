#pragma once

#include "audio_engine/dj_audio_engine.h"
#include "audio_engine/dj_telemetry.h"
#include "game/action_score_rules.h"
#include "game/input_state.h"
#include "game/vfx_renderer.h"
#include "renderer/depthbuffer.h"
#include "renderer/framebuffer.h"
#include "scene/mesh.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace game {

	struct ActionProjectile {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float baseX = 0.0f;
		float age = 0.0f;
		float damage = 1.0f;
		float radius = 0.11f;
		float waveAmp = 0.0f;
		float waveFreq = 0.0f;
		float wavePhase = 0.0f;
		uint32_t color = 0x24F0FFFFu;
		bool isWave = false;
		bool active = false;
	};

	struct ActionMissile {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float age = 0.0f;
		float damage = 3.0f;
		float turnRate = 7.5f;
		bool active = false;
	};

	struct ActionEnemy {
		ActionEnemyKind kind = ActionEnemyKind::ScoutDuelist;
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float hp = 3.0f;
		float maxHp = 3.0f;
		float radius = 0.30f;
		float phase = 0.0f;
		float fireTimer = 0.8f;
		float hitFlash = 0.0f;
		int64_t scoreValue = 150;
		bool grazed = false;
		bool active = false;
	};

	struct ActionMine {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float radius = kActionMineRadius;
		float pulsePhase = 0.0f;
		float hp = 2.0f;
		float hitFlash = 0.0f;
		bool grazed = false;
		bool active = false;
	};

	struct ActionEnemyBolt {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float radius = kActionEnemyBulletRadius;
		uint32_t color = 0xFF4268FFu;
		bool grazed = false;
		bool active = false;
	};

	struct ActionPickup {
		ActionPickupKind kind = ActionPickupKind::SpreadUpgrade;
		float x = 0.0f;
		float y = 0.0f;
		float vy = -1.65f;
		float radius = kActionPickupRadius;
		float rotAngle = 0.0f;
		uint32_t forkGroupId = 0u;
		bool active = false;
	};

	struct BarrelRollAfterimage {
		float x = 0.0f;
		float y = 0.0f;
		float rollAngle = 0.0f;
		float age = 0.0f;
		float lifetime = 0.24f;
		bool active = false;
	};

	// v3.0 Action-Score Arcade Simulation (Step 1):
	// Spacious 3:4 corridor, top-down 2D ship, Star-Fox barrel-roll evade,
	// classic spread ladder + Bass Missiles, Left/Right pickup forks, and Near-Miss feedback.
	class ActionScoreGame {
	public:
		static constexpr size_t kMaxProjectiles = 256;
		static constexpr size_t kMaxMissiles = 48;
		static constexpr size_t kMaxEnemies = 48;
		static constexpr size_t kMaxMines = 64;
		static constexpr size_t kMaxEnemyBolts = 192;
		static constexpr size_t kMaxPickups = 16;
		static constexpr size_t kMaxAfterimages = 8;

		explicit ActionScoreGame(audio::DjAudioEngine& audioEngine);

		void Reset(VfxRenderer& vfx);
		void Update(float dt,
					const InputState& input,
					const audio::DjTelemetry& telemetry,
					VfxRenderer& vfx) noexcept;
		void Render(Framebuffer& fb,
					Depthbuffer& db,
					VfxRenderer& vfx,
					const audio::DjTelemetry& telemetry,
					float elapsedSeconds) const noexcept;

		// Deterministic test hooks
		void SpawnMineForTest(float x, float y) noexcept;
		void SpawnEnemyBoltForTest(float x, float y, float vx, float vy) noexcept;
		void SpawnPickupForkForTest(ActionPickupKind leftKind, ActionPickupKind rightKind, float y) noexcept;

		// Accessors for HUD and tests
		bool IsGameOver() const noexcept { return gameOver_; }
		int Shields() const noexcept { return shields_; }
		int64_t Score() const noexcept { return score_; }
		uint32_t NearMissCount() const noexcept { return nearMissCount_; }
		uint32_t NearMissStreak() const noexcept { return nearMissStreak_; }
		PrimaryWeaponType ActiveWeapon() const noexcept { return primaryWeapon_; }
		SpreadTier CurrentSpread() const noexcept { return spreadTier_; }
		uint8_t MissileLevel() const noexcept { return missileLevel_; }
		bool AutoFireEnabled() const noexcept { return autoFireEnabled_; }
		bool IsBarrelRolling() const noexcept { return barrelRollTimer_ > 0.0f; }
		float BarrelRollInvulnTimer() const noexcept { return barrelRollInvulnTimer_; }
		float BarrelRollCooldown() const noexcept { return barrelRollCooldown_; }
		float HitInvulnTimer() const noexcept { return hitInvulnTimer_; }
		ActionEncounterPhase CurrentPhase() const noexcept { return phase_; }
		int EncounterCycle() const noexcept { return encounterCycle_; }
		float ShipX() const noexcept { return shipX_; }
		float ShipY() const noexcept { return shipY_; }
		const ActionEnemy* ActiveBoss() const noexcept;
		const char* BannerText() const noexcept { return bannerText_.data(); }
		uint32_t BannerColor() const noexcept { return bannerColor_; }
		float BannerTimer() const noexcept { return bannerTimer_; }

		size_t ActiveProjectileCount() const noexcept;
		size_t ActiveMissileCount() const noexcept;
		size_t ActiveEnemyCount() const noexcept;
		size_t ActiveMineCount() const noexcept;
		size_t ActiveEnemyBoltCount() const noexcept;
		size_t ActivePickupCount() const noexcept;

	private:
		void BuildMeshes();
		void SyncAudioMix(const audio::DjTelemetry& telemetry) noexcept;
		void UpdatePlayer(float dt, const InputState& input, const audio::DjTelemetry& telemetry, VfxRenderer& vfx) noexcept;
		void FirePrimarySpread() noexcept;
		void FireBassMissiles() noexcept;
		void UpdateProjectilesAndMissiles(float dt, VfxRenderer& vfx) noexcept;
		void UpdateEncounters(float dt, const audio::DjTelemetry& telemetry, VfxRenderer& vfx) noexcept;
		void UpdateEnemiesMinesBoltsPickups(float dt, const audio::DjTelemetry& telemetry, VfxRenderer& vfx) noexcept;
		void ApplyPickup(ActionPickupKind kind, float x, float y, VfxRenderer& vfx) noexcept;
		void TriggerNearMiss(float hazardX, float hazardY, float intensity01, VfxRenderer& vfx) noexcept;
		void ApplyPlayerHit(VfxRenderer& vfx) noexcept;
		void SpawnEnemy(ActionEnemyKind kind, float x, float y, float vx, float vy, float hp, int64_t scoreVal) noexcept;
		void SpawnEnemyBolt(float x, float y, float vx, float vy, uint32_t color) noexcept;
		void SpawnMine(float x, float y, float vx, float vy) noexcept;
		void SpawnPickupFork(ActionPickupKind leftKind, ActionPickupKind rightKind, float y) noexcept;
		void SpawnNextChoiceFork(float y) noexcept;
		void ClearHazards() noexcept;
		void SetBanner(const char* text, uint32_t color, float duration) noexcept;
		float NextRand01() noexcept;

		audio::DjAudioEngine& audio_;

		Mesh playerCraftMesh_{};
		Mesh scoutMesh_{};
		Mesh raiderMesh_{};
		Mesh miniBossMesh_{};
		Mesh mineMesh_{};

		std::array<ActionProjectile, kMaxProjectiles> projectiles_{};
		std::array<ActionMissile, kMaxMissiles> missiles_{};
		std::array<ActionEnemy, kMaxEnemies> enemies_{};
		std::array<ActionMine, kMaxMines> mines_{};
		std::array<ActionEnemyBolt, kMaxEnemyBolts> enemyBolts_{};
		std::array<ActionPickup, kMaxPickups> pickups_{};
		std::array<BarrelRollAfterimage, kMaxAfterimages> afterimages_{};

		float shipX_ = 0.0f;
		float shipY_ = -5.6f;
		float shipVx_ = 0.0f;
		float shipVy_ = 0.0f;
		float shipTilt_ = 0.0f;

		bool gameOver_ = false;
		int shields_ = kActionMaxShields;
		int64_t score_ = 0;
		uint32_t nearMissCount_ = 0u;
		uint32_t nearMissStreak_ = 0u;
		float grazeFlashTimer_ = 0.0f;

		PrimaryWeaponType primaryWeapon_ = PrimaryWeaponType::MachineGun;
		SpreadTier spreadTier_ = SpreadTier::X1;
		uint8_t missileLevel_ = 0u;
		bool autoFireEnabled_ = false;
		float fireCooldown_ = 0.0f;
		float missileBeatCounter_ = 0.0f;
		float prevBeatPhase_ = 0.0f;
		float prevSixteenthPhase_ = 0.0f;

		float barrelRollTimer_ = 0.0f;
		float barrelRollDir_ = 1.0f;
		float barrelRollInvulnTimer_ = 0.0f;
		float barrelRollCooldown_ = 0.0f;
		float rollRechargeFlash_ = 0.0f;
		float afterimageAccum_ = 0.0f;

		float hitInvulnTimer_ = 0.0f;
		float shakeTimer_ = 0.0f;
		float shakeIntensity_ = 0.0f;

		ActionEncounterPhase phase_ = ActionEncounterPhase::OpeningScoutDuel;
		float phaseTimer_ = 0.0f;
		float waveSpawnTimer_ = 0.0f;
		int waveStep_ = 0;
		int encounterCycle_ = 0;
		uint32_t forkCounter_ = 0u;
		uint32_t nextForkGroupId_ = 1u;
		float forkTimer_ = 0.0f;
		float audioSyncTimer_ = 0.0f;

		uint32_t rngState_ = 0x8F4C2A91u;
		std::array<char, 64> bannerText_{};
		uint32_t bannerColor_ = 0x24F0FFFFu;
		float bannerTimer_ = 0.0f;
	};

} // namespace game
