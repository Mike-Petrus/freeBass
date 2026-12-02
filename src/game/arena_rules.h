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

	// Track Evolution & Multiplier Ladder rules
	inline constexpr int kGatesForEvolution = 3;
	inline constexpr int kBreakdownMultiplier = 20;
	inline constexpr uint8_t kTrackSectionCount = 4u;
	inline constexpr float kBreakdownChargeTarget = 100.0f;
	inline constexpr std::array<int, 4> kMultiplierTiers = { 1, 2, 4, 8 };
	inline constexpr std::array<int, 4> kMultiplierStepThresholds = { 6, 10, 14, 0 };

	// Pure C++ progression & scoring state machine for the 1x->2x->4x->8x->20x Breakdown loop.
	struct TrackProgressionState {
		int64_t score = 0;
		int multiplierTier = 0; // 0..3 -> 1x, 2x, 4x, 8x
		int tierProgress = 0;
		float breakdownCharge = 0.0f; // [0, 100] unlocked at 8x
		bool inBreakdown = false;
		int consecutiveGates = 0;
		uint8_t trackSection = 0;
		int totalEvolutions = 0;

		void Reset() noexcept {
			score = 0;
			multiplierTier = 0;
			tierProgress = 0;
			breakdownCharge = 0.0f;
			inBreakdown = false;
			consecutiveGates = 0;
			trackSection = 0;
			totalEvolutions = 0;
		}

		int ActiveMultiplier() const noexcept {
			if (inBreakdown) {
				return kBreakdownMultiplier;
			}
			const size_t idx = static_cast<size_t>(std::clamp(multiplierTier, 0, 3));
			return kMultiplierTiers[idx];
		}

		bool IsAtMaxLadderTier() const noexcept {
			return !inBreakdown && multiplierTier >= 3;
		}

		float TierProgressNorm() const noexcept {
			if (inBreakdown) {
				return 1.0f;
			}
			if (multiplierTier >= 3) {
				return std::clamp(breakdownCharge / kBreakdownChargeTarget, 0.0f, 1.0f);
			}
			const int needed = kMultiplierStepThresholds[static_cast<size_t>(multiplierTier)];
			if (needed <= 0) {
				return 1.0f;
			}
			return std::clamp(static_cast<float>(tierProgress) / static_cast<float>(needed), 0.0f, 1.0f);
		}

		void AddScore(int basePoints) noexcept {
			if (basePoints <= 0) {
				return;
			}
			score += static_cast<int64_t>(basePoints) * static_cast<int64_t>(ActiveMultiplier());
		}

		// Advances ladder progress or charges the 8x Breakdown Meter.
		// Returns true if charging at 8x just reached 100% and triggered the 20x Breakdown.
		bool AdvanceMultiplierProgress(int progressPoints, float breakdownChargeBonus = 0.0f) noexcept {
			if (inBreakdown) {
				return false;
			}
			if (multiplierTier < 3) {
				tierProgress += std::max(0, progressPoints);
				while (multiplierTier < 3) {
					const int threshold = kMultiplierStepThresholds[static_cast<size_t>(multiplierTier)];
					if (tierProgress < threshold) {
						break;
					}
					tierProgress -= threshold;
					++multiplierTier;
				}
				if (multiplierTier >= 3) {
					tierProgress = 0;
					breakdownCharge = std::clamp(breakdownCharge + std::max(0.0f, breakdownChargeBonus), 0.0f, kBreakdownChargeTarget);
					if (breakdownCharge >= kBreakdownChargeTarget) {
						StartBreakdown();
						return true;
					}
				}
				return false;
			}

			const float delta = (breakdownChargeBonus > 0.0f)
				? breakdownChargeBonus
				: static_cast<float>(std::max(0, progressPoints)) * 7.5f;
			breakdownCharge = std::clamp(breakdownCharge + delta, 0.0f, kBreakdownChargeTarget);
			if (breakdownCharge >= kBreakdownChargeTarget) {
				StartBreakdown();
				return true;
			}
			return false;
		}

		void StartBreakdown() noexcept {
			inBreakdown = true;
			breakdownCharge = kBreakdownChargeTarget;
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
			tierProgress = 0;
			breakdownCharge = 0.0f;
		}

		void OnShieldDamage() noexcept {
			if (!inBreakdown) {
				multiplierTier = std::max(0, multiplierTier - 1);
				tierProgress = 0;
				breakdownCharge = 0.0f;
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

} // namespace game
