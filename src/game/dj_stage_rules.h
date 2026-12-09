#pragma once

#include "audio_engine/dj_telemetry.h"
#include "audio_engine/telemetry.h"
#include "game/vfx_renderer.h"
#include "music_core/stage_blueprint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace game {

	inline constexpr int kDjMaxShields = 3;
	inline constexpr float kDjRailY = -5.6f;
	inline constexpr float kDjRailHalfWidth = kArenaHalfW - 0.72f;
	inline constexpr float kDjShipSpeed = 10.5f;
	inline constexpr float kDjBonusShipSpeed = 12.6f;
	inline constexpr float kDjBonusHalfW = 13.4f;
	inline constexpr float kDjBonusMinY = -6.7f;
	inline constexpr float kDjBonusMaxY = 6.7f;
	inline constexpr float kDjVolumeRatePerSec = 0.65f;
	inline constexpr float kDjShipFlipDuration = 0.16f;
	inline constexpr float kDjInvulnDuration = 1.35f;
	inline constexpr float kDjMinFireVolume = 0.08f;
	inline constexpr float kDjDriveZoneThreshold = 0.75f;
	inline constexpr float kDjChannelMatchMultiplier = 1.6f;
	inline constexpr float kDjBossVulnerableMultiplier = 1.5f;
	inline constexpr float kDjMidBossMaxHp = 132.0f;
	inline constexpr float kDjApexBossMaxHp = 204.0f;
	inline constexpr int64_t kDjMidBossJackpot = 2500;
	inline constexpr int64_t kDjApexBossJackpot = 5000;
	inline constexpr int64_t kDjBonusPulseOrbPoints = 100;
	inline constexpr int64_t kDjBonusStandardPoints = kDjBonusPulseOrbPoints;
	inline constexpr int64_t kDjBonusGoldPrismPoints = 300;
	inline constexpr int64_t kDjBonusHyperStarPoints = 600;
	inline constexpr int64_t kDjBonusNovaCorePoints = 1000;
	inline constexpr int64_t kDjShockwaveCrushScore = 50;
	inline constexpr uint8_t kDjMidBossStartBar = 24u;
	inline constexpr uint8_t kDjMidBossEndBar = 32u;
	inline constexpr uint8_t kDjApexBossStartBar = 48u;
	inline constexpr uint8_t kDjApexBossEndBar = 56u;

	enum class DjBonusOrbKind : uint8_t {
		PulseOrb = 0,
		Standard = 0,
		GoldPrism = 1,
		HyperStar = 2,
		NovaCore = 3
	};

	enum class StageOutcome : uint8_t {
		Playing = 0,
		Completed,
		Failed
	};

	enum class DjEnemyKind : uint8_t {
		SwarmCluster = 0,
		ArmoredCruiser,
		WeavingPhantom
	};

	enum class DjBossKind : uint8_t {
		None = 0,
		MidBoss,
		ApexBoss
	};

	enum class DjWeaponKind : uint8_t {
		AoEPulseRing = 0,
		RapidPinpointStream,
		PiercingBassBeam,
		WaveformZigZag
	};

	struct BusVisualTheme {
		const char* shortName = "KICK";
		const char* shipFormName = "HEX-CORE";
		uint32_t primaryColor = 0xFF2E54FFu;
		uint32_t overdriveColor = 0xFFF6E8FFu;
		uint32_t glowColor = 0xFF607CFFu;
	};

	struct ShipGlowMetrics {
		float emissive01 = 0.2f;
		float coreScale = 0.35f;
		float haloRadiusWorld = 0.65f;
		float trailIntensity01 = 0.2f;
		float sparkRate = 0.0f;
		bool inDriveZone = false;
	};

	inline constexpr std::array<BusVisualTheme, audio::kDjBusCount> kBusVisualThemes = { {
		{ "KICK",  "HEX-CORE",    0xFF3428FFu, 0xFFF6DCFFu, 0xFF5E34FFu },
		{ "HATS",  "TWIN-DART",   0x18F4FFFFu, 0xE8FFFFFFu, 0x58FAFFFFu },
		{ "BASS",  "RESONATOR",   0x39FF6AFFu, 0xE0FFE8FFu, 0x00FF7FFFu },
		{ "SYNTH", "DELTA PRISM", 0xE03CFFFFu, 0xFFE8FFFFu, 0xF27CFFFFu }
	} };

	inline const BusVisualTheme& GetBusVisualTheme(uint8_t busIdx) noexcept {
		return kBusVisualThemes[std::min<uint8_t>(busIdx, static_cast<uint8_t>(audio::kDjBusCount - 1u))];
	}

	inline constexpr DjWeaponKind WeaponForBus(uint8_t busIdx) noexcept {
		switch (busIdx) {
		case 0u: return DjWeaponKind::AoEPulseRing;
		case 1u: return DjWeaponKind::RapidPinpointStream;
		case 2u: return DjWeaponKind::PiercingBassBeam;
		case 3u:
		default: return DjWeaponKind::WaveformZigZag;
		}
	}

	// Lightweight adapter mapping v2 DjTelemetry onto v1 AudioTelemetry for VfxRenderer / WingVisualizer reuse.
	inline audio::AudioTelemetry ToVisualTelemetry(const audio::DjTelemetry& dj) noexcept {
		audio::AudioTelemetry v{};
		v.rmsEnergy = dj.rmsEnergy;
		v.bassEnergy = dj.bassEnergy;
		v.midEnergy = dj.midEnergy;
		v.highEnergy = dj.highEnergy;
		v.kickPulse = dj.kickPulse;
		v.beatPhase = dj.beatPhase;
		v.sixteenthPhase = dj.sixteenthPhase;
		v.bar = dj.currentBar;
		v.barInPhrase = dj.barInPhrase;
		v.bpm = dj.bpm;
		v.activeKeyRoot = dj.keyRoot;
		v.activeKeyScale = dj.keyScale;
		v.trackSection = static_cast<uint8_t>(dj.sectionKind & 3u);
		v.waveform = dj.waveform;
		v.spectrum = dj.spectrum;

		const auto sec = static_cast<music::StageSectionKind>(dj.sectionKind);
		uint8_t layer = 1u;
		switch (sec) {
		case music::StageSectionKind::Intro:
			layer = (dj.currentBar >= 8u) ? 1u : 0u;
			break;
		case music::StageSectionKind::GrooveBuild:
			layer = 2u;
			break;
		case music::StageSectionKind::MidBoss:
		case music::StageSectionKind::ApexBoss:
			layer = 3u;
			break;
		case music::StageSectionKind::PeakDrop:
			layer = 4u;
			break;
		case music::StageSectionKind::BreakdownBonus:
		case music::StageSectionKind::BreakdownFallback:
			layer = 2u;
			break;
		case music::StageSectionKind::Outro:
		default:
			layer = 0u;
			break;
		}

		const uint8_t activeBus = std::min<uint8_t>(dj.activeBus, static_cast<uint8_t>(audio::kDjBusCount - 1u));
		if (dj.busUnlocked[activeBus] && dj.busVolume[activeBus] >= kDjDriveZoneThreshold &&
			!dj.busWeaponOverheated[activeBus] && !dj.busCoolingDown[activeBus]) {
			layer = static_cast<uint8_t>(std::min<int>(4, static_cast<int>(layer) + 1));
		}
		v.intensityLayer = layer;

		if (dj.breakdownSubPhase == audio::BreakdownSubPhase::TensionRiser) {
			v.breakdownPhase = audio::kBreakdownPhaseTension;
			v.breakdownProgress = std::clamp(dj.breakdownProgress01, 0.0f, 1.0f);
		} else if (dj.breakdownSubPhase == audio::BreakdownSubPhase::HeavyDrop) {
			v.breakdownPhase = audio::kBreakdownPhaseDrop;
			v.breakdownProgress = std::clamp(dj.breakdownProgress01, 0.0f, 1.0f);
		} else if (sec == music::StageSectionKind::BreakdownBonus) {
			if (dj.currentBar < 34u) {
				v.breakdownPhase = audio::kBreakdownPhaseTension;
				const float prog = (static_cast<float>(dj.currentBar) - 32.0f) / 2.0f;
				v.breakdownProgress = std::clamp(prog, 0.0f, 1.0f);
			} else {
				v.breakdownPhase = audio::kBreakdownPhaseDrop;
				const float prog = (static_cast<float>(dj.currentBar) - 33.5f) / 6.5f;
				v.breakdownProgress = std::clamp(prog, 0.05f, 1.0f);
			}
		} else {
			v.breakdownPhase = audio::kBreakdownPhaseNone;
			v.breakdownProgress = 0.0f;
		}

		return v;
	}

	// Cycles across only currently unlocked buses; returns currentBus if no other bus is unlocked.
	inline uint8_t FindNextUnlockedBus(uint8_t currentBus,
										 int delta,
										 const std::array<bool, audio::kDjBusCount>& unlocked) noexcept {
		const uint8_t clampedCur = std::min<uint8_t>(currentBus, static_cast<uint8_t>(audio::kDjBusCount - 1u));
		if (delta == 0) {
			if (unlocked[clampedCur]) {
				return clampedCur;
			}
		}
		const int step = (delta < 0) ? -1 : 1;
		for (int offset = 1; offset <= static_cast<int>(audio::kDjBusCount); ++offset) {
			const int raw = static_cast<int>(clampedCur) + step * offset;
			const uint8_t cand = static_cast<uint8_t>((raw % static_cast<int>(audio::kDjBusCount) + static_cast<int>(audio::kDjBusCount)) %
													  static_cast<int>(audio::kDjBusCount));
			if (unlocked[cand]) {
				return cand;
			}
		}
		return clampedCur;
	}

	inline ShipGlowMetrics ComputeShipGlow(float busVolume, float peakGauge, bool coolingDown) noexcept {
		const float vol = std::clamp(busVolume, 0.0f, 1.0f);
		const float peak = std::clamp(peakGauge, 0.0f, 1.0f);
		const bool inDrive = (!coolingDown && vol >= kDjDriveZoneThreshold);
		const float driveNorm = inDrive
			? std::clamp((vol - kDjDriveZoneThreshold) / (1.0f - kDjDriveZoneThreshold), 0.0f, 1.0f)
			: 0.0f;
		const float coolAtten = coolingDown ? 0.68f : 1.0f;

		ShipGlowMetrics m{};
		m.inDriveZone = inDrive;
		m.emissive01 = std::clamp((0.18f + vol * 0.72f + (inDrive ? (0.14f + peak * 0.16f) : 0.0f)) * coolAtten, 0.10f, 1.0f);
		m.coreScale = (0.24f + vol * 0.34f + (inDrive ? (0.08f + driveNorm * 0.08f + peak * 0.06f) : 0.0f)) * (coolingDown ? 0.85f : 1.0f);
		m.haloRadiusWorld = (0.58f + vol * 0.46f + (inDrive ? (0.18f + peak * 0.22f) : 0.0f)) * (coolingDown ? 0.85f : 1.0f);
		m.trailIntensity01 = std::clamp((0.14f + vol * 0.76f + (inDrive ? 0.20f : 0.0f)) * coolAtten, 0.08f, 1.0f);
		m.sparkRate = inDrive ? (10.0f + 22.0f * driveNorm + 28.0f * peak) : 0.0f;
		return m;
	}

	inline float ComputeWeaponDamage(DjWeaponKind weapon,
									   float busVolume,
									   bool altActive,
									   bool overheated) noexcept {
		if (overheated || weapon == DjWeaponKind::AoEPulseRing) {
			// Bus 0 Kick shockwave is strictly defensive (parries projectiles, zero enemy/boss damage)
			return 0.0f;
		}
		const float vol = std::clamp(busVolume, 0.0f, 1.0f);
		if (vol <= kDjMinFireVolume) {
			return 0.0f;
		}
		const float volScale = 0.55f + vol * 0.95f + ((vol >= kDjDriveZoneThreshold) ? 0.25f : 0.0f);
		const float altMul = altActive ? 1.12f : 1.0f;

		float base = 1.0f;
		switch (weapon) {
		case DjWeaponKind::RapidPinpointStream: base = 0.72f; break;
		case DjWeaponKind::PiercingBassBeam:    base = 2.2f; break;
		case DjWeaponKind::WaveformZigZag:      base = 1.35f; break;
		default:                                base = 0.0f; break;
		}
		return base * volScale * altMul;
	}

	inline float ComputeAoERadius(float busVolume, bool overheated) noexcept {
		const float vol = std::clamp(busVolume, 0.0f, 1.0f);
		const float driveBoost = (!overheated && vol >= kDjDriveZoneThreshold)
			? (0.28f * (vol - kDjDriveZoneThreshold) / (1.0f - kDjDriveZoneThreshold))
			: 0.0f;
		return (0.90f + vol * 0.42f + driveBoost) * (overheated ? 0.86f : 1.0f);
	}

	inline float ComputeEnemyDamageMultiplier(DjEnemyKind enemy, uint8_t weaponBus) noexcept {
		switch (enemy) {
		case DjEnemyKind::SwarmCluster:
			return (weaponBus == 1u) ? 1.35f : 1.0f;
		case DjEnemyKind::ArmoredCruiser:
			return (weaponBus == 2u) ? kDjChannelMatchMultiplier : 1.0f;
		case DjEnemyKind::WeavingPhantom:
			return (weaponBus == 3u) ? kDjChannelMatchMultiplier : 1.0f;
		default:
			return 1.0f;
		}
	}

	inline uint8_t ComputeBossVulnerableBus(uint32_t currentBar,
											uint8_t bossStartBar,
											const std::array<bool, audio::kDjBusCount>& unlocked) noexcept {
		const uint32_t relBar = (currentBar >= bossStartBar) ? (currentBar - bossStartBar) : 0u;
		const uint32_t phaseIdx = relBar / 2u;

		// Rotate boss stem vulnerability exclusively across the 3 offensive buses (Hats, Bass, Synth)
		std::array<uint8_t, audio::kDjBusCount> activeList{};
		uint8_t count = 0u;
		for (uint8_t b = 1u; b < audio::kDjBusCount; ++b) {
			if (unlocked[b]) {
				activeList[count++] = b;
			}
		}
		if (count == 0u) {
			return 1u;
		}
		return activeList[phaseIdx % count];
	}

} // namespace game
