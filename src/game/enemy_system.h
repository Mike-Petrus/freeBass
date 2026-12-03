#pragma once

#include "game/arena_rules.h"
#include "game/vfx_renderer.h"

#include <array>
#include <cstdint>

namespace game {

	enum class EnemyType : uint8_t {
		SwarmDrone = 0,
		FlankSkimmer,
		BeatTurret
	};

	struct Enemy {
		EnemyType type = EnemyType::SwarmDrone;
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float angle = 0.0f;
		float rotX = 0.0f;
		float rotY = 0.0f;
		int hp = 1;
		int maxHp = 1;
		float hitFlash = 0.0f;
		float stateTimer = 0.0f;
		float targetY = 4.2f;
		float dashDirX = 0.0f;
		float dashDirY = -1.0f;
		uint8_t aiPhase = 0u;
		uint8_t beatsUntilFire = 2u;
		bool grazed = false;
		bool active = false;
	};

	struct EnemyBolt {
		float x = 0.0f;
		float y = 0.0f;
		float vx = 0.0f;
		float vy = 0.0f;
		float life = 3.5f;
		bool grazed = false;
		bool active = false;
	};

	struct EnemyFrameEvents {
		int scoreAwarded = 0;
		int comboAwarded = 0;
		int progressPoints = 0;
		float breakdownCharge = 0.0f;
		bool playerDamaged = false;
		bool triggerTurretKillAccent = false;
		bool triggerDroneKillTick = false;
		bool triggerGrazeTick = false;
		std::array<BezierPoint2D, 4> orbDrops{};
		int orbDropCount = 0;
	};

	// Self-contained Geometry-Wars-inspired Free-Flight enemy & plasma-bolt simulation.
	// Uses fixed-size pools with zero heap allocations on update or render paths.
	class EnemySystem {
	public:
		static constexpr size_t kMaxEnemies = 32;
		static constexpr size_t kMaxBolts = 32;

		void Reset() noexcept;
		void Clear(VfxRenderer& vfx, bool spawnParticles) noexcept;
		void ClearProjectiles() noexcept;

		void SpawnSwarmFormation(int count, float centerX, float startY, int hp, bool flankArc) noexcept;
		bool SpawnSwarmDrone(float x, float y, int hp = 1) noexcept;
		bool SpawnFlankSkimmer(float x, float y, int hp = 2) noexcept;
		bool SpawnBeatTurret(float x, float y, int hp = 4, float hoverY = 4.4f) noexcept;

		void Update(float dt,
					float scrollSpeed,
					float playerX,
					float playerY,
					bool isDashing,
					float beatPhase,
					bool quarterBeatPulse,
					int evolutionCount,
					VfxRenderer& vfx,
					EnemyFrameEvents& outEvents) noexcept;

		bool CheckProjectileHit(float prevX,
								float prevY,
								float currX,
								float currY,
								int damage,
								VfxRenderer& vfx,
								EnemyFrameEvents& outEvents) noexcept;

		int DetonateInRadius(float originX,
							 float originY,
							 float radius,
							 VfxRenderer& vfx,
							 EnemyFrameEvents& outEvents) noexcept;

		int ClearBoltsInRadius(float originX,
							   float originY,
							   float radius,
							   VfxRenderer& vfx) noexcept;

		void Render(Framebuffer& fb,
					Depthbuffer& db,
					VfxRenderer& vfx,
					float beatPhase,
					float elapsedSeconds) const noexcept;

		int ActiveEnemyCount() const noexcept;
		int ActiveBoltCount() const noexcept;
		int CountByType(EnemyType type) const noexcept;
		bool AllEnemiesWithinCorridor() const noexcept;

	private:
		Enemy* AllocateEnemySlot() noexcept;
		void SpawnBolt(float x, float y, float dirX, float dirY, float speed) noexcept;
		void KillEnemy(Enemy& enemy, VfxRenderer& vfx, EnemyFrameEvents& outEvents) noexcept;
		void EmitOrbDrop(float x, float y, EnemyFrameEvents& outEvents) noexcept;
		float NextRand01() noexcept;

		std::array<Enemy, kMaxEnemies> enemies_{};
		std::array<EnemyBolt, kMaxBolts> bolts_{};
		uint32_t rngState_ = 0xD4A7E291u;
	};

} // namespace game
