#pragma once

#include <cstdint>
#include <type_traits>

namespace music {

	struct TimeSignature {
		uint8_t numerator = 4u;
		uint8_t denominator = 4u;

		constexpr bool IsValid() const noexcept {
			if (numerator < 1u || numerator > 16u) {
				return false;
			}
			return denominator == 1u || denominator == 2u || denominator == 4u ||
				   denominator == 8u || denominator == 16u;
		}

		// Returns 16th-note subdivisions per bar (16 for 4/4, 12 for 3/4 and 6/8).
		constexpr uint8_t StepsPerBar() const noexcept {
			if (!IsValid()) {
				return 16u;
			}
			const uint8_t stepsPerDenomUnit = static_cast<uint8_t>(16u / denominator);
			const uint16_t raw = static_cast<uint16_t>(numerator) * static_cast<uint16_t>(stepsPerDenomUnit);
			if (raw < 1u) {
				return 1u;
			}
			return static_cast<uint8_t>(raw);
		}

		// Returns quarter-note beats per bar (4.0 for 4/4, 3.0 for 3/4 and 6/8).
		constexpr double BeatsPerBar() const noexcept {
			return static_cast<double>(StepsPerBar()) / 4.0;
		}

		constexpr bool operator==(const TimeSignature& other) const noexcept = default;
	};

	static_assert(std::is_trivially_copyable_v<TimeSignature>,
				  "TimeSignature must be trivially copyable");

	enum class NoteDivision : uint8_t {
		Whole = 0,
		Half,
		Quarter,
		Eighth,
		Sixteenth,
		ThirtySecond
	};

	enum class RhythmModifier : uint8_t {
		Normal = 0,
		Dotted,
		Triplet
	};

	// Returns duration in quarter-note beats for a note division and modifier.
	double DivisionDurationBeats(NoteDivision div,
								 RhythmModifier mod = RhythmModifier::Normal) noexcept;

	// Returns duration in audio samples for a note division and modifier at bpm and sampleRate.
	double DivisionDurationSamples(NoteDivision div,
								   RhythmModifier mod,
								   double bpm,
								   double sampleRate) noexcept;

	// Returns groove micro-timing delay in samples for offbeat 16ths without breaking bar alignment.
	double ComputeSwingOffsetSamples(uint8_t stepInBar,
									 float swingAmount01,
									 double samplesPerSixteenth) noexcept;

} // namespace music
