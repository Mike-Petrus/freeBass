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

} // namespace game
