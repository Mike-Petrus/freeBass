#pragma once

#include "game/vfx_renderer.h"

#include <algorithm>
#include <cstdint>

namespace game {

	// 1. Spacious Arcade Scale Constants inside the 3:4 corridor (12.30 x 16.40 world units)
	inline constexpr float kActionCorridorWidth = 2.0f * kArenaHalfW; // 12.30f
	inline constexpr float kActionPlayerMeshScale = 0.36f;            // 1.70 * 0.36 = 0.612u (~4.98% of corridor width)
	inline constexpr float kActionPlayerVisualHalfWidth = 0.85f * kActionPlayerMeshScale; // 0.306f
	inline constexpr float kActionPlayerVisualWidth = 2.0f * kActionPlayerVisualHalfWidth; // 0.612f
	inline constexpr float kActionPlayerHitboxRadius = 0.19f;         // diameter 0.38u (~62.1% of visual hull width)
	inline constexpr float kActionPlayerGrazeRadius = kActionPlayerHitboxRadius * 2.4f; // 0.456f

	inline constexpr float kActionPlayMinX = -kArenaHalfW + 0.48f;
	inline constexpr float kActionPlayMaxX = kArenaHalfW - 0.48f;
	inline constexpr float kActionPlayMinY = -kArenaHalfH + 0.55f;
	inline constexpr float kActionPlayMaxY = kArenaHalfH - 0.55f;

	inline constexpr float kActionPlayerSpeed = 9.8f;
	inline constexpr float kActionPlayerAccel = 56.0f;
	inline constexpr int kActionMaxShields = 5;
	inline constexpr float kActionHitInvulnDuration = 1.20f;

	inline constexpr float kBarrelRollDuration = 0.28f;
	inline constexpr float kBarrelRollInvulnDuration = 0.24f;
	inline constexpr float kBarrelRollCooldown = 0.90f;
	inline constexpr float kBarrelRollBurstSpeed = 13.5f;

	inline constexpr uint8_t kMaxMissileLevel = 2u;
	inline constexpr float kActionPickupRadius = 0.38f;
	inline constexpr float kActionEnemyBulletRadius = 0.13f;
	inline constexpr float kActionMineRadius = 0.24f;

	enum class PrimaryWeaponType : uint8_t {
		MachineGun = 0,
		WaveEmitter = 1
	};

	enum class SpreadTier : uint8_t {
		X1 = 0,
		X3 = 1,
		X5 = 2,
		X7 = 3
	};

	enum class ActionPickupKind : uint8_t {
		SpreadUpgrade = 0,
		SwapToWave = 1,
		SwapToMachineGun = 2,
		BassMissileUpgrade = 3,
		ShieldCell = 4
	};

	enum class ActionEncounterPhase : uint8_t {
		OpeningScoutDuel = 0,
		SwarmAndFlankRaiders = 1,
		MinefieldClusters = 2,
		RivalMiniBoss = 3,
		Breather = 4
	};

	enum class ActionEnemyKind : uint8_t {
		ScoutDuelist = 0,
		SwarmDrone = 1,
		FlankRaider = 2,
		RivalMiniBoss = 3
	};

	inline constexpr int SpreadShotCount(SpreadTier tier) noexcept {
		switch (tier) {
		case SpreadTier::X1: return 1;
		case SpreadTier::X3: return 3;
		case SpreadTier::X5: return 5;
		case SpreadTier::X7:
		default:             return 7;
		}
	}

	inline constexpr SpreadTier NextSpreadTier(SpreadTier tier) noexcept {
		switch (tier) {
		case SpreadTier::X1: return SpreadTier::X3;
		case SpreadTier::X3: return SpreadTier::X5;
		case SpreadTier::X5:
		case SpreadTier::X7:
		default:             return SpreadTier::X7;
		}
	}

	inline constexpr const char* SpreadTierTag(SpreadTier tier) noexcept {
		switch (tier) {
		case SpreadTier::X1: return "X1";
		case SpreadTier::X3: return "X3";
		case SpreadTier::X5: return "X5";
		case SpreadTier::X7:
		default:             return "X7";
		}
	}

	inline constexpr const char* PrimaryWeaponName(PrimaryWeaponType weapon) noexcept {
		return (weapon == PrimaryWeaponType::WaveEmitter) ? "WAVE" : "MGUN";
	}

	inline constexpr const char* PickupMicroTag(ActionPickupKind kind, SpreadTier currentSpread) noexcept {
		switch (kind) {
		case ActionPickupKind::SpreadUpgrade:
			return SpreadTierTag(NextSpreadTier(currentSpread));
		case ActionPickupKind::SwapToWave:
			return "WAV";
		case ActionPickupKind::SwapToMachineGun:
			return "MGN";
		case ActionPickupKind::BassMissileUpgrade:
			return "MSL";
		case ActionPickupKind::ShieldCell:
		default:
			return "HP";
		}
	}

	inline constexpr const char* EncounterPhaseLabel(ActionEncounterPhase phase) noexcept {
		switch (phase) {
		case ActionEncounterPhase::OpeningScoutDuel:    return "SCOUT DUEL";
		case ActionEncounterPhase::SwarmAndFlankRaiders:return "SWARM RAIDERS";
		case ActionEncounterPhase::MinefieldClusters:   return "MINEFIELD";
		case ActionEncounterPhase::RivalMiniBoss:       return "RIVAL BOSS";
		case ActionEncounterPhase::Breather:
		default:                                        return "BREATHER";
		}
	}

	struct AutoMixTargets {
		float bus0 = 0.72f;
		float bus1 = 0.56f;
		float bus2 = 0.14f;
		float bus3 = 0.24f;
		float masterEnergy01 = 0.32f;
	};

	inline AutoMixTargets ComputeAutoMixTargets(PrimaryWeaponType weapon,
												SpreadTier spread,
												uint8_t missileLevel,
												float combatIntensity01) noexcept {
		const float spreadFrac = static_cast<float>(static_cast<uint8_t>(spread)) / 3.0f;
		const float intensity = std::clamp(combatIntensity01, 0.0f, 1.0f);
		const float missileFrac = static_cast<float>(std::min<uint8_t>(missileLevel, kMaxMissileLevel)) /
								  static_cast<float>(kMaxMissileLevel);

		AutoMixTargets t{};
		t.bus0 = 0.68f + 0.16f * intensity;
		if (weapon == PrimaryWeaponType::MachineGun) {
			t.bus1 = 0.62f + 0.28f * spreadFrac + 0.06f * intensity;
			t.bus3 = 0.30f + 0.18f * spreadFrac + 0.18f * intensity;
		} else {
			t.bus1 = 0.44f + 0.16f * intensity;
			t.bus3 = 0.60f + 0.30f * spreadFrac + 0.08f * intensity;
		}
		t.bus2 = (missileLevel == 0u)
			? (0.14f + 0.12f * intensity)
			: (0.52f + 0.34f * missileFrac + 0.08f * intensity);
		t.masterEnergy01 = std::clamp(0.22f + 0.36f * spreadFrac + 0.22f * missileFrac + 0.20f * intensity, 0.0f, 1.0f);
		return t;
	}

} // namespace game
