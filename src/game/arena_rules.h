#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace game {

	inline constexpr std::array<int, 5> kLayerComboThresholds = { 0, 5, 12, 22, 35 };

	// Maps player combo count to AudioEngine intensity layer [0, 4].
	constexpr uint8_t ComboToIntensityLayer(int combo) noexcept {
		if (combo >= kLayerComboThresholds[4]) {
			return 4u;
		}
		if (combo >= kLayerComboThresholds[3]) {
			return 3u;
		}
		if (combo >= kLayerComboThresholds[2]) {
			return 2u;
		}
		if (combo >= kLayerComboThresholds[1]) {
			return 1u;
		}
		return 0u;
	}

	// Normalized [0.0, 1.0] progress within the current intensity layer toward the next threshold.
	constexpr float ComboProgressInTier(int combo) noexcept {
		if (combo <= 0) {
			return 0.0f;
		}
		if (combo >= kLayerComboThresholds[4]) {
			return 1.0f;
		}
		const uint8_t layer = ComboToIntensityLayer(combo);
		const int low = kLayerComboThresholds[layer];
		const int high = kLayerComboThresholds[layer + 1u];
		const float span = static_cast<float>(high - low);
		return static_cast<float>(combo - low) / span;
	}

	// Returns true when beatPhase [0, 1) falls within halfWindow of a quarter (0.0) or eighth (0.5) beat.
	inline bool IsOnBeatWindow(float beatPhase, float halfWindow = 0.14f) noexcept {
		float wrapped = beatPhase - std::floor(beatPhase);
		if (wrapped < 0.0f) {
			wrapped += 1.0f;
		}
		const float distQuarter = std::min(wrapped, 1.0f - wrapped);
		const float distEighth = std::abs(wrapped - 0.5f);
		return (distQuarter <= halfWindow) || (distEighth <= halfWindow);
	}

	// Computes vertical world scroll speed (world units/sec) proportional to BPM.
	inline float ComputeScrollSpeed(double bpm) noexcept {
		const double clampedBpm = std::clamp(bpm, 40.0, 240.0);
		return 4.6f * static_cast<float>(clampedBpm / 128.0);
	}

	// Ship scale tuning: 15% reduction for tighter, snappier weaving
	inline constexpr float kPlayerScaleFactor = 0.85f;
	inline constexpr float kPlayerHitRadius = 0.44f * kPlayerScaleFactor;
	inline constexpr float kPlayerMeshScale = 0.78f * kPlayerScaleFactor;
	inline constexpr float kPlayerAfterimageScale = 0.75f * kPlayerScaleFactor;
	inline constexpr float kDashCooldownSec = 1.05f;

	// Track Evolution & Multiplier Ladder rules
	inline constexpr int kGatesForEvolution = 3;
	inline constexpr int kMaxMultiplierTier = 5;
	inline constexpr int kBreakdownMultiplier = 20;
	inline constexpr uint8_t kTrackSectionCount = 4u;
	inline constexpr float kBreakdownChargeTarget = 100.0f;
	inline constexpr float kBreakdownReadyInitialBuffer = 55.0f;
	inline constexpr float kComboDecayGraceSec = 2.5f;
	inline constexpr float kTierDrainRateUnitsPerSec = 4.2f;
	inline constexpr float kBreakdownChargeDrainPerSec = 22.0f;
	inline constexpr std::array<int, 6> kMultiplierTiers = { 1, 2, 4, 8, 12, 20 };
	inline constexpr std::array<int, 6> kMultiplierStepThresholds = { 12, 16, 20, 24, 28, 0 };

	// Multi-tier orb scoring
	inline constexpr int kBaseOrbPoints = 10;

	enum class OrbTier : uint8_t {
		Standard = 0,
		GoldPrism = 1,
		HyperStar = 2
	};

	constexpr int ComputeOrbBasePoints(OrbTier tier) noexcept {
		switch (tier) {
		case OrbTier::GoldPrism: return kBaseOrbPoints * 3;
		case OrbTier::HyperStar: return kBaseOrbPoints * 6;
		case OrbTier::Standard:
		default: return kBaseOrbPoints;
		}
	}

	// Pure C++ progression & scoring state machine for the 1x->2x->4x->8x->12x->20x Breakdown loop.
	struct TrackProgressionState {
		int64_t score = 0;
		int multiplierTier = 0; // 0..5 -> 1x, 2x, 4x, 8x, 12x, 20x
		float tierProgress = 0.0f;
		float breakdownCharge = 0.0f; // [0, 100] stability buffer unlocked at 20x
		float inactivityTimer = 0.0f;
		bool inBreakdown = false;
		int consecutiveGates = 0;
		uint8_t trackSection = 0;
		int totalEvolutions = 0;

		void Reset() noexcept {
			score = 0;
			multiplierTier = 0;
			tierProgress = 0.0f;
			breakdownCharge = 0.0f;
			inactivityTimer = 0.0f;
			inBreakdown = false;
			consecutiveGates = 0;
			trackSection = 0;
			totalEvolutions = 0;
		}

		void TouchActivity() noexcept {
			inactivityTimer = 0.0f;
		}

		int ActiveMultiplier() const noexcept {
			if (inBreakdown) {
				return kBreakdownMultiplier;
			}
			const size_t idx = static_cast<size_t>(std::clamp(multiplierTier, 0, kMaxMultiplierTier));
			return kMultiplierTiers[idx];
		}

		bool IsAtMaxLadderTier() const noexcept {
			return !inBreakdown && multiplierTier >= kMaxMultiplierTier;
		}

		bool CanSpawnBreakdownCore() const noexcept {
			return !inBreakdown && ActiveMultiplier() >= kBreakdownMultiplier;
		}

		float TierProgressNorm() const noexcept {
			if (inBreakdown) {
				return 1.0f;
			}
			if (multiplierTier >= kMaxMultiplierTier) {
				return std::clamp(breakdownCharge / kBreakdownChargeTarget, 0.0f, 1.0f);
			}
			const int needed = kMultiplierStepThresholds[static_cast<size_t>(multiplierTier)];
			if (needed <= 0) {
				return 1.0f;
			}
			return std::clamp(tierProgress / static_cast<float>(needed), 0.0f, 1.0f);
		}

		void AddScore(int basePoints) noexcept {
			if (basePoints <= 0) {
				return;
			}
			score += static_cast<int64_t>(basePoints) * static_cast<int64_t>(ActiveMultiplier());
		}

		// Advances ladder progress or tops up the 20x stability buffer.
		// Never auto-starts Breakdown; returns true only on the exact transition into 20x.
		bool AdvanceMultiplierProgress(int progressPoints, float breakdownChargeBonus = 0.0f) noexcept {
			if (inBreakdown) {
				return false;
			}
			TouchActivity();
			if (multiplierTier < kMaxMultiplierTier) {
				tierProgress += static_cast<float>(std::max(0, progressPoints));
				while (multiplierTier < kMaxMultiplierTier) {
					const float threshold = static_cast<float>(kMultiplierStepThresholds[static_cast<size_t>(multiplierTier)]);
					if (tierProgress < threshold) {
						break;
					}
					tierProgress -= threshold;
					++multiplierTier;
				}
				if (multiplierTier >= kMaxMultiplierTier) {
					tierProgress = 0.0f;
					breakdownCharge = std::clamp(kBreakdownReadyInitialBuffer + std::max(0.0f, breakdownChargeBonus), 0.0f, kBreakdownChargeTarget);
					return true;
				}
				return false;
			}

			const float delta = (breakdownChargeBonus > 0.0f)
				? breakdownChargeBonus
				: static_cast<float>(std::max(0, progressPoints)) * 6.0f;
			breakdownCharge = std::clamp(breakdownCharge + delta, 0.0f, kBreakdownChargeTarget);
			return false;
		}

		void UpdateInactivityDecay(float dt, bool decayAllowed) noexcept {
			if (!decayAllowed || inBreakdown || dt <= 0.0f) {
				return;
			}
			if (multiplierTier == 0 && tierProgress <= 0.0f && breakdownCharge <= 0.0f) {
				return;
			}
			inactivityTimer += dt;
			if (inactivityTimer <= kComboDecayGraceSec) {
				return;
			}
			const float activeDt = std::min(dt, inactivityTimer - kComboDecayGraceSec);
			if (multiplierTier >= kMaxMultiplierTier) {
				breakdownCharge -= kBreakdownChargeDrainPerSec * activeDt;
				if (breakdownCharge < 0.0f) {
					const float overflowSec = -breakdownCharge / kBreakdownChargeDrainPerSec;
					breakdownCharge = 0.0f;
					multiplierTier = kMaxMultiplierTier - 1;
					tierProgress = std::max(0.0f, static_cast<float>(kMultiplierStepThresholds[static_cast<size_t>(multiplierTier)]) - overflowSec * kTierDrainRateUnitsPerSec);
				}
			} else {
				tierProgress -= kTierDrainRateUnitsPerSec * activeDt;
				while (tierProgress < 0.0f && multiplierTier > 0) {
					--multiplierTier;
					tierProgress += static_cast<float>(kMultiplierStepThresholds[static_cast<size_t>(multiplierTier)]);
				}
				tierProgress = std::max(0.0f, tierProgress);
			}
		}

		void StartBreakdown() noexcept {
			inBreakdown = true;
			multiplierTier = kMaxMultiplierTier;
			breakdownCharge = kBreakdownChargeTarget;
			inactivityTimer = 0.0f;
		}

		bool ForceTriggerBreakdown() noexcept {
			if (inBreakdown) {
				return false;
			}
			StartBreakdown();
			return true;
		}

		void FinishBreakdown(int bonusBasePoints = 250) noexcept {
			if (bonusBasePoints > 0) {
				score += static_cast<int64_t>(bonusBasePoints) * static_cast<int64_t>(kBreakdownMultiplier);
			}
			inBreakdown = false;
			multiplierTier = 0;
			tierProgress = 0.0f;
			breakdownCharge = 0.0f;
			inactivityTimer = 0.0f;
		}

		void OnShieldDamage() noexcept {
			if (!inBreakdown) {
				multiplierTier = std::max(0, multiplierTier - 1);
				tierProgress = 0.0f;
				breakdownCharge = 0.0f;
				inactivityTimer = 0.0f;
			}
		}

		// Returns true when kGatesForEvolution consecutive gates are completed and a Track Evolution triggers.
		bool OnGateCompleted() noexcept {
			++consecutiveGates;
			if (consecutiveGates >= kGatesForEvolution) {
				consecutiveGates = 0;
				trackSection = static_cast<uint8_t>((trackSection + 1u) % kTrackSectionCount);
				++totalEvolutions;
				return true;
			}
			return false;
		}

		void OnGateMissed() noexcept {
			consecutiveGates = 0;
		}
	};

	// Tracks a staggered multi-gate chord progression sequence (3 or 4 sequential gates).
	struct ChordGateSequenceState {
		int id = 0;
		int totalSteps = 0;
		int nextExpectedStep = 0;
		int clearedCount = 0;
		uint8_t clearedMask = 0u;
		bool failed = false;
		bool missHandled = false;
		bool completed = false;
		bool active = false;

		void Start(int seqId, int steps) noexcept {
			id = seqId;
			totalSteps = std::clamp(steps, 1, 4);
			nextExpectedStep = 0;
			clearedCount = 0;
			clearedMask = 0u;
			failed = false;
			missHandled = false;
			completed = false;
			active = true;
		}

		// Marks stepIndex as cleared; returns true on the exact step that completes all gates cleanly.
		bool OnGateCleared(int stepIndex) noexcept {
			if (!active || completed || stepIndex < 0 || stepIndex >= totalSteps) {
				return false;
			}
			const uint8_t bit = static_cast<uint8_t>(1u << static_cast<uint8_t>(stepIndex));
			if ((clearedMask & bit) != 0u) {
				return false;
			}
			clearedMask |= bit;
			++clearedCount;
			while (nextExpectedStep < totalSteps &&
				   (clearedMask & static_cast<uint8_t>(1u << static_cast<uint8_t>(nextExpectedStep))) != 0u) {
				++nextExpectedStep;
			}
			if (!failed && clearedCount >= totalSteps) {
				completed = true;
				return true;
			}
			return false;
		}

		// Marks the sequence as failed; returns true only on the first miss so streak resets once.
		bool OnGateMissed() noexcept {
			if (!active || completed) {
				return false;
			}
			failed = true;
			if (!missHandled) {
				missHandled = true;
				return true;
			}
			return false;
		}
	};

	enum class PowerUpType : uint8_t {
		Overclock = 0,
		PulseMagnet,
		ShieldCell
	};

	struct WeaponStats {
		float fireInterval = 0.20f;
		int baseDamage = 1;
		int beatSyncedDamage = 2;
		int projectileCount = 1;
		float spreadAngleRad = 0.0f;
		float projectileSpeed = 22.0f;
	};

	// Timed collectible power-up state controlling Overclock weapon upgrade and PulseMagnet orb pull.
	struct PowerUpState {
		static constexpr float kOverclockDuration = 12.0f;
		static constexpr float kPulseMagnetDuration = 10.0f;
		static constexpr float kWarningThreshold = 2.0f;

		float overclockTimer = 0.0f;
		float magnetTimer = 0.0f;

		void Reset() noexcept {
			overclockTimer = 0.0f;
			magnetTimer = 0.0f;
		}

		void Update(float dt) noexcept {
			const float clampedDt = std::max(0.0f, dt);
			overclockTimer = std::max(0.0f, overclockTimer - clampedDt);
			magnetTimer = std::max(0.0f, magnetTimer - clampedDt);
		}

		void ActivateOverclock() noexcept {
			overclockTimer = std::min(kOverclockDuration * 1.5f, std::max(overclockTimer + 6.0f, kOverclockDuration));
		}

		void ActivatePulseMagnet() noexcept {
			magnetTimer = std::min(kPulseMagnetDuration * 1.5f, std::max(magnetTimer + 5.0f, kPulseMagnetDuration));
		}

		bool IsOverclockActive() const noexcept { return overclockTimer > 0.0f; }
		bool IsMagnetActive() const noexcept { return magnetTimer > 0.0f; }
		bool IsOverclockWarning() const noexcept { return overclockTimer > 0.0f && overclockTimer <= kWarningThreshold; }
		bool IsMagnetWarning() const noexcept { return magnetTimer > 0.0f && magnetTimer <= kWarningThreshold; }

		float OverclockFrac() const noexcept {
			return std::clamp(overclockTimer / kOverclockDuration, 0.0f, 1.0f);
		}

		float MagnetFrac() const noexcept {
			return std::clamp(magnetTimer / kPulseMagnetDuration, 0.0f, 1.0f);
		}

		WeaponStats CurrentWeaponStats() const noexcept {
			if (IsOverclockActive()) {
				return WeaponStats{ 0.115f, 1, 2, 3, 0.135f, 27.5f };
			}
			return WeaponStats{ 0.20f, 1, 2, 1, 0.0f, 22.0f };
		}
	};

	inline constexpr float kPulseMineBlastRadius = 3.85f;

	constexpr bool IsWithinBlastRadius(float originX,
									   float originY,
									   float targetX,
									   float targetY,
									   float radius = kPulseMineBlastRadius) noexcept {
		const float dx = targetX - originX;
		const float dy = targetY - originY;
		return (dx * dx + dy * dy) <= (radius * radius);
	}

	template <typename HazardRange, typename OnVaporize>
	int DetonatePulseMineBlast(float mineX,
							   float mineY,
							   HazardRange& hazards,
							   OnVaporize&& onVaporize,
							   float blastRadius = kPulseMineBlastRadius) noexcept {
		int clearedCount = 0;
		for (auto& h : hazards) {
			if (!h.active) {
				continue;
			}
			if (IsWithinBlastRadius(mineX, mineY, h.x, h.y, blastRadius)) {
				h.active = false;
				++clearedCount;
				onVaporize(h);
			}
		}
		return clearedCount;
	}

	template <typename HazardRange>
	int DetonatePulseMineBlast(float mineX,
							   float mineY,
							   HazardRange& hazards,
							   float blastRadius = kPulseMineBlastRadius) noexcept {
		return DetonatePulseMineBlast(mineX, mineY, hazards, [](const auto&) noexcept {}, blastRadius);
	}

	enum class BarrierCollisionResult : uint8_t {
		None = 0,
		CleanWeaveThroughGap,
		ShatteredByDash,
		DamagedPlayer
	};

	// Gap-aware swept relative-Y overlap check between the player and a gapped PhaseSweepBarrier.
	constexpr BarrierCollisionResult EvaluatePhaseBarrierCollision(float prevPlayerX,
																 float currPlayerX,
																 float prevPlayerY,
																 float currPlayerY,
																 float playerHitRadius,
																 float prevBarrierY,
																 float currBarrierY,
																 float barrierHalfThickness,
																 float gapCenterX,
																 float gapHalfWidth,
																 bool isWarning,
																 bool alreadyShattered,
																 bool alreadyHitPlayer,
																 bool alreadyWeaved,
																 bool isDashing) noexcept {
		if (isWarning || alreadyShattered) {
			return BarrierCollisionResult::None;
		}
		const float hitSum = std::max(0.0f, playerHitRadius) + std::max(0.0f, barrierHalfThickness);
		const float d0 = prevPlayerY - prevBarrierY;
		const float d1 = currPlayerY - currBarrierY;
		const float dMin = (d0 < d1) ? d0 : d1;
		const float dMax = (d0 > d1) ? d0 : d1;
		if (dMin > hitSum || dMax < -hitSum) {
			return BarrierCollisionResult::None;
		}

		// Estimate crossing X at the moment relative Y crosses 0 (or midpoint if already overlapping)
		float crossFrac = 0.5f;
		const float denom = d1 - d0;
		if ((d0 * d1 <= 0.0f) && (denom > 1e-5f || denom < -1e-5f)) {
			crossFrac = std::clamp(-d0 / denom, 0.0f, 1.0f);
		} else if ((d1 < 0.0f ? -d1 : d1) < (d0 < 0.0f ? -d0 : d0)) {
			crossFrac = 1.0f;
		} else {
			crossFrac = 0.0f;
		}
		const float crossX = prevPlayerX + (currPlayerX - prevPlayerX) * crossFrac;
		const float safeGapHalf = std::max(0.0f, gapHalfWidth - std::max(0.0f, playerHitRadius) * 0.25f);
		const float dxGap = (crossX >= gapCenterX) ? (crossX - gapCenterX) : (gapCenterX - crossX);
		if (gapHalfWidth > 0.0f && dxGap <= safeGapHalf) {
			return alreadyWeaved ? BarrierCollisionResult::None : BarrierCollisionResult::CleanWeaveThroughGap;
		}

		if (isDashing) {
			return BarrierCollisionResult::ShatteredByDash;
		}
		if (alreadyHitPlayer) {
			return BarrierCollisionResult::None;
		}
		return BarrierCollisionResult::DamagedPlayer;
	}

	// Swept relative-Y overlap check between the player and a full-lane horizontal PhaseSweepBarrier.
	constexpr BarrierCollisionResult EvaluatePhaseBarrierCollision(float prevPlayerY,
																 float currPlayerY,
																 float playerHitRadius,
																 float prevBarrierY,
																 float currBarrierY,
																 float barrierHalfThickness,
																 bool isWarning,
																 bool alreadyShattered,
																 bool alreadyHitPlayer,
																 bool isDashing) noexcept {
		return EvaluatePhaseBarrierCollision(0.0f,
											 0.0f,
											 prevPlayerY,
											 currPlayerY,
											 playerHitRadius,
											 prevBarrierY,
											 currBarrierY,
											 barrierHalfThickness,
											 0.0f,
											 0.0f,
											 isWarning,
											 alreadyShattered,
											 alreadyHitPlayer,
											 false,
											 isDashing);
	}

	constexpr BarrierCollisionResult EvaluatePhaseBarrierCollision(float playerY,
																 float playerHitRadius,
																 float barrierY,
																 float barrierHalfThickness,
																 bool isWarning,
																 bool alreadyShattered,
																 bool alreadyHitPlayer,
																 bool isDashing) noexcept {
		return EvaluatePhaseBarrierCollision(playerY,
											 playerY,
											 playerHitRadius,
											 barrierY,
											 barrierY,
											 barrierHalfThickness,
											 isWarning,
											 alreadyShattered,
											 alreadyHitPlayer,
											 isDashing);
	}

	// Bezier Lock-On Modulation Rail helpers
	struct BezierPoint2D {
		float x = 0.0f;
		float y = 0.0f;
	};

	inline constexpr float kBezierRailCompletionT = 0.94f;
	inline constexpr float kBezierChainLaunchMinT = 0.72f;
	inline constexpr float kBezierEntryRingRadius = 1.12f;
	inline constexpr float kBezierChainCaptureRadius = 3.15f;
	inline constexpr float kBezierChainCaptureConeDot = 0.62f;
	inline constexpr float kBezierChainGapY = 3.70f;
	inline constexpr float kBezierExitTargetY = 0.15f;
	inline constexpr float kBezierMidBandHalfSpan = 2.46f;
	inline constexpr float kBezierLockedScrollScale = 0.35f;

	inline bool CanMagneticChainCapture(BezierPoint2D shipPos,
										BezierPoint2D travelDir,
										BezierPoint2D nextEntryRing,
										float maxRadius = kBezierChainCaptureRadius,
										float minConeDot = kBezierChainCaptureConeDot) noexcept {
		const float dx = nextEntryRing.x - shipPos.x;
		const float dy = nextEntryRing.y - shipPos.y;
		const float distSq = dx * dx + dy * dy;
		const float innerSnapSq = 0.78f * 0.78f;
		if (distSq <= innerSnapSq) {
			return true;
		}
		if (distSq > maxRadius * maxRadius || distSq <= 1e-6f) {
			return false;
		}
		const float dirLenSq = travelDir.x * travelDir.x + travelDir.y * travelDir.y;
		if (dirLenSq <= 1e-6f) {
			return false;
		}
		const float invDist = 1.0f / std::sqrt(distSq);
		const float invDir = 1.0f / std::sqrt(dirLenSq);
		const float dot = (dx * invDist) * (travelDir.x * invDir) + (dy * invDist) * (travelDir.y * invDir);
		return dot >= minConeDot;
	}

	constexpr float ComputeRailChainProgress(int chainIndex, int chainTotal, float segmentT) noexcept {
		const int total = (chainTotal > 0) ? chainTotal : 1;
		const int idx = std::clamp(chainIndex, 0, total - 1);
		const float seg = std::clamp(segmentT, 0.0f, 1.0f);
		return std::clamp((static_cast<float>(idx) + seg) / static_cast<float>(total), 0.0f, 1.0f);
	}

	// Lock-In Rhythm-Build vs. Free-Flight Shooter mode & Build Gate Wall helpers
	enum class ArenaPlayMode : uint8_t {
		LockInBuild = 0,
		FreeFlight = 1
	};

	inline constexpr float kLockInRailY = -4.6f;
	inline constexpr int kLockInInitialWalls = 6;
	inline constexpr int kEvolutionBridgeWalls = 3;
	inline constexpr int kLockInTotalWalls = kLockInInitialWalls;

	enum class BuildWallKind : uint8_t {
		FullDownbeat = 0,
		PartialComplexSub = 1,
		PartialSimpleSub = 2,
		PartialLeadFlourishSub = 3
	};

	enum class BuildGateLaneKind : uint8_t {
		Safe = 0,
		Complex = 1,
		ChordShift = 2,
		LeadFlourish = 3
	};

	struct BuildWallLane {
		float centerX = 0.0f;
		float halfWidth = 1.25f;
		BuildGateLaneKind kind = BuildGateLaneKind::Safe;
		int laneSlot = 0;
		bool active = false;
	};

	enum class BuildWallEvalResult : uint8_t {
		None = 0,
		PassedLane,
		HitSolidWall
	};

	enum class PartialGateEvalResult : uint8_t {
		None = 0,
		PassedSubGate,
		SideBypassedNoPenalty
	};

	constexpr BuildWallEvalResult EvaluateBuildWallCrossing(float playerX,
														  float playerHitRadius,
														  const std::array<BuildWallLane, 3>& lanes,
														  int laneCount,
														  int& outLaneIndex) noexcept {
		outLaneIndex = -1;
		const int count = std::clamp(laneCount, 0, 3);
		const float margin = std::max(0.0f, playerHitRadius) * 0.20f;
		for (int i = 0; i < count; ++i) {
			const BuildWallLane& l = lanes[static_cast<size_t>(i)];
			if (!l.active) {
				continue;
			}
			const float safeHalf = std::max(0.15f, l.halfWidth - margin);
			const float dx = (playerX >= l.centerX) ? (playerX - l.centerX) : (l.centerX - playerX);
			if (dx <= safeHalf) {
				outLaneIndex = i;
				return BuildWallEvalResult::PassedLane;
			}
		}
		return BuildWallEvalResult::HitSolidWall;
	}

	constexpr PartialGateEvalResult EvaluatePartialSubGateCrossing(float playerX,
																   float playerHitRadius,
																   float spanMinX,
																   float spanMaxX,
																   const std::array<BuildWallLane, 3>& lanes,
																   int laneCount,
																   int& outLaneIndex) noexcept {
		outLaneIndex = -1;
		const int count = std::clamp(laneCount, 0, 3);
		const float margin = std::max(0.0f, playerHitRadius) * 0.35f;
		for (int i = 0; i < count; ++i) {
			const BuildWallLane& l = lanes[static_cast<size_t>(i)];
			if (!l.active) {
				continue;
			}
			const float dx = (playerX >= l.centerX) ? (playerX - l.centerX) : (l.centerX - playerX);
			if (dx <= l.halfWidth + margin) {
				outLaneIndex = i;
				return PartialGateEvalResult::PassedSubGate;
			}
		}
		if (playerX >= spanMinX - margin && playerX <= spanMaxX + margin && count > 0) {
			outLaneIndex = 0;
			return PartialGateEvalResult::PassedSubGate;
		}
		return PartialGateEvalResult::SideBypassedNoPenalty;
	}

	constexpr int ComputeUnisonMissileCount(int evolutionCount) noexcept {
		const int evo = (evolutionCount > 0) ? evolutionCount : 0;
		return std::clamp(2 + evo, 2, 5);
	}

	constexpr int ComputeUnisonPillarCount(int evolutionCount) noexcept {
		return (evolutionCount >= 2) ? 2 : 1;
	}

	constexpr BezierPoint2D EvalCubicBezier(BezierPoint2D p0,
											BezierPoint2D p1,
											BezierPoint2D p2,
											BezierPoint2D p3,
											float t) noexcept {
		const float u = (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
		const float inv = 1.0f - u;
		const float inv2 = inv * inv;
		const float u2 = u * u;
		const float b0 = inv2 * inv;
		const float b1 = 3.0f * inv2 * u;
		const float b2 = 3.0f * inv * u2;
		const float b3 = u2 * u;
		return BezierPoint2D{
			b0 * p0.x + b1 * p1.x + b2 * p2.x + b3 * p3.x,
			b0 * p0.y + b1 * p1.y + b2 * p2.y + b3 * p3.y
		};
	}

	constexpr BezierPoint2D EvalCubicBezierTangent(BezierPoint2D p0,
												   BezierPoint2D p1,
												   BezierPoint2D p2,
												   BezierPoint2D p3,
												   float t) noexcept {
		const float u = (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
		const float inv = 1.0f - u;
		const float b0 = 3.0f * inv * inv;
		const float b1 = 6.0f * inv * u;
		const float b2 = 3.0f * u * u;
		return BezierPoint2D{
			b0 * (p1.x - p0.x) + b1 * (p2.x - p1.x) + b2 * (p3.x - p2.x),
			b0 * (p1.y - p0.y) + b1 * (p2.y - p1.y) + b2 * (p3.y - p2.y)
		};
	}

	// Rhythmic horizontal oscillation for SweepingSentinel clamped strictly inside corridor bounds.
	inline float EvaluateSentinelSweepX(float anchorX,
										float sweepAmp,
										float phaseOffset,
										float rhythmicPhaseRad,
										float arenaHalfW,
										float marginX = 0.72f) noexcept {
		const float rawX = anchorX + std::sin(rhythmicPhaseRad + phaseOffset) * sweepAmp;
		const float minX = -arenaHalfW + marginX;
		const float maxX = arenaHalfW - marginX;
		return std::clamp(rawX, minX, maxX);
	}

} // namespace game
