#pragma once

#include "music_core/timing_theory.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace music {

	enum class GridDivision : uint8_t {
		Quarter = 4,
		Eighth = 2,
		Sixteenth = 1
	};

	struct StepEvent {
		uint64_t globalStep = 0;
		uint32_t bar = 0;
		uint8_t stepInBar = 0;
		uint32_t frameOffset = 0;
	};

	// Sample-accurate 16th-note BPM clock and grid quantizer with zero heap allocation
	// and smooth phase preservation across runtime BPM changes.
	class BpmClock {
	public:
		static constexpr double kDefaultSampleRate = 44100.0;
		static constexpr double kDefaultBpm = 128.0;
		static constexpr double kMinBpm = 40.0;
		static constexpr double kMaxBpm = 240.0;
		static constexpr uint64_t kDefaultQuantizeThresholdSamples = 64;
		static constexpr uint8_t kStepsPerBar = 16;
		static constexpr uint8_t kStepsPerBeat = 4;

		explicit BpmClock(double sampleRate = kDefaultSampleRate,
						  double bpm = kDefaultBpm) noexcept;

		void Reset() noexcept;
		void SetBpm(double newBpm) noexcept;
		void SetTimeSignature(TimeSignature sig) noexcept;

		double Bpm() const noexcept { return bpm_; }
		double SampleRate() const noexcept { return sampleRate_; }
		uint64_t CurrentSample() const noexcept { return currentSample_; }
		TimeSignature GetTimeSignature() const noexcept { return timeSignature_; }
		uint8_t StepsPerBar() const noexcept { return timeSignature_.StepsPerBar(); }

		void SetQuantizeThresholdSamples(uint64_t thresholdSamples) noexcept {
			quantizeThresholdSamples_ = thresholdSamples;
		}
		uint64_t QuantizeThresholdSamples() const noexcept {
			return quantizeThresholdSamples_;
		}

		// Number of audio frames per 16th-note step at the current sample rate and BPM.
		double SamplesPerSixteenth() const noexcept;

		// Advances the clock by frameCount samples and emits up to 16 StepEvents for
		// 16th-note boundaries falling in [currentSample, currentSample + frameCount).
		size_t Advance(uint32_t frameCount,
					   std::array<StepEvent, 16>& outEvents) noexcept;

		// Normalized [0.0, 1.0) progress within the current quarter-note beat.
		double BeatPhase() const noexcept;

		// Normalized [0.0, 1.0) progress within the current 16th-note step.
		double SixteenthPhase() const noexcept;

		uint64_t CurrentGlobalStep() const noexcept;
		uint32_t CurrentBar() const noexcept;
		uint8_t CurrentStepInBar() const noexcept;

		// Returns exact sample delay until the next matching grid boundary,
		// or 0 if already within the configured tight threshold of a grid boundary.
		uint64_t QuantizeNext(GridDivision div) const noexcept;
		uint64_t QuantizeNext(GridDivision div, uint64_t thresholdSamples) const noexcept;

	private:
		double ContinuousStepAt(uint64_t sample) const noexcept;

		double sampleRate_ = kDefaultSampleRate;
		double bpm_ = kDefaultBpm;
		uint64_t currentSample_ = 0;
		uint64_t segmentStartSample_ = 0;
		uint64_t segmentStartStep_ = 0;
		double segmentStartPhase_ = 0.0;
		uint64_t nextStepToEmit_ = 0;
		uint64_t quantizeThresholdSamples_ = kDefaultQuantizeThresholdSamples;
		TimeSignature timeSignature_{ 4u, 4u };
	};

} // namespace music
