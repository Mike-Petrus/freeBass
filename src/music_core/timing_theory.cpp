#include "music_core/timing_theory.h"

#include <algorithm>

namespace music {

	double DivisionDurationBeats(NoteDivision div, RhythmModifier mod) noexcept {
		double baseBeats = 1.0;
		switch (div) {
		case NoteDivision::Whole:
			baseBeats = 4.0;
			break;
		case NoteDivision::Half:
			baseBeats = 2.0;
			break;
		case NoteDivision::Quarter:
			baseBeats = 1.0;
			break;
		case NoteDivision::Eighth:
			baseBeats = 0.5;
			break;
		case NoteDivision::Sixteenth:
			baseBeats = 0.25;
			break;
		case NoteDivision::ThirtySecond:
			baseBeats = 0.125;
			break;
		}

		switch (mod) {
		case RhythmModifier::Normal:
			return baseBeats;
		case RhythmModifier::Dotted:
			return baseBeats * 1.5;
		case RhythmModifier::Triplet:
			return baseBeats * (2.0 / 3.0);
		}

		return baseBeats;
	}

	double DivisionDurationSamples(NoteDivision div,
								   RhythmModifier mod,
								   double bpm,
								   double sampleRate) noexcept {
		if (bpm <= 0.0 || sampleRate <= 0.0) {
			return 0.0;
		}
		const double beats = DivisionDurationBeats(div, mod);
		const double secondsPerBeat = 60.0 / bpm;
		return beats * secondsPerBeat * sampleRate;
	}

	double ComputeSwingOffsetSamples(uint8_t stepInBar,
									 float swingAmount01,
									 double samplesPerSixteenth) noexcept {
		if ((stepInBar & 1u) == 0u || samplesPerSixteenth <= 0.0) {
			return 0.0;
		}
		const float clamped = std::clamp(swingAmount01, 0.0f, 1.0f);
		return static_cast<double>(clamped) * (samplesPerSixteenth / 3.0);
	}

} // namespace music
