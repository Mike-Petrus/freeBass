#include "music_core/clock.h"

#include <algorithm>
#include <cmath>

namespace music {
	namespace {

		double SanitizeSampleRate(double sampleRate) noexcept {
			return (sampleRate > 0.0) ? sampleRate : BpmClock::kDefaultSampleRate;
		}

		double ClampBpm(double bpm) noexcept {
			return std::clamp(bpm, BpmClock::kMinBpm, BpmClock::kMaxBpm);
		}

		double ClampNormalizedPhase(double phase) noexcept {
			if (phase < 0.0) {
				return 0.0;
			}
			if (phase >= 1.0) {
				return 0.999999999999;
			}
			return phase;
		}

	} // namespace

	BpmClock::BpmClock(double sampleRate, double bpm) noexcept
		: sampleRate_(SanitizeSampleRate(sampleRate))
		, bpm_(ClampBpm(bpm)) {
	}

	void BpmClock::Reset() noexcept {
		currentSample_ = 0;
		segmentStartSample_ = 0;
		segmentStartStep_ = 0;
		segmentStartPhase_ = 0.0;
		nextStepToEmit_ = 0;
	}

	double BpmClock::SamplesPerSixteenth() const noexcept {
		return (60.0 / bpm_) * sampleRate_ / static_cast<double>(kStepsPerBeat);
	}

	double BpmClock::ContinuousStepAt(uint64_t sample) const noexcept {
		const double sps = SamplesPerSixteenth();
		const double elapsedSamples = static_cast<double>(sample - segmentStartSample_);
		return static_cast<double>(segmentStartStep_) + segmentStartPhase_ + (elapsedSamples / sps);
	}

	void BpmClock::SetBpm(double newBpm) noexcept {
		const double clamped = ClampBpm(newBpm);
		if (clamped == bpm_) {
			return;
		}

		const double continuousStep = ContinuousStepAt(currentSample_);
		const double wholeFloor = std::floor(continuousStep);
		const uint64_t newStep = (wholeFloor <= 0.0) ? 0u : static_cast<uint64_t>(wholeFloor);
		const double frac = ClampNormalizedPhase(continuousStep - wholeFloor);

		segmentStartSample_ = currentSample_;
		segmentStartStep_ = newStep;
		segmentStartPhase_ = frac;
		bpm_ = clamped;
	}

	void BpmClock::SetTimeSignature(TimeSignature sig) noexcept {
		timeSignature_ = sig.IsValid() ? sig : TimeSignature{ 4u, 4u };
	}

	size_t BpmClock::Advance(uint32_t frameCount,
							 std::array<StepEvent, 16>& outEvents) noexcept {
		if (frameCount == 0u) {
			return 0u;
		}

		const uint64_t startSample = currentSample_;
		const uint64_t endSample = startSample + static_cast<uint64_t>(frameCount);
		const double sps = SamplesPerSixteenth();
		size_t emitted = 0u;

		while (true) {
			const uint64_t k = nextStepToEmit_;
			const double stepDelta = (static_cast<double>(k) - static_cast<double>(segmentStartStep_)) -
				segmentStartPhase_;
			const double exactRel = stepDelta * sps;
			const uint64_t eventSample = (exactRel <= 1e-9)
				? segmentStartSample_
				: segmentStartSample_ + static_cast<uint64_t>(std::ceil(exactRel - 1e-9));

			if (eventSample >= endSample) {
				break;
			}

			const uint32_t frameOffset = (eventSample >= startSample)
				? static_cast<uint32_t>(eventSample - startSample)
				: 0u;

			if (emitted < outEvents.size()) {
				const uint8_t stepsPerBar = StepsPerBar();
				outEvents[emitted++] = StepEvent{
					k,
					static_cast<uint32_t>(k / stepsPerBar),
					static_cast<uint8_t>(k % stepsPerBar),
					frameOffset
				};
			}

			++nextStepToEmit_;
		}

		currentSample_ = endSample;
		return emitted;
	}

	double BpmClock::SixteenthPhase() const noexcept {
		const double sps = SamplesPerSixteenth();
		const double totalSteps = segmentStartPhase_ +
			(static_cast<double>(currentSample_ - segmentStartSample_) / sps);
		const double frac = totalSteps - std::floor(totalSteps);
		return ClampNormalizedPhase(frac);
	}

	double BpmClock::BeatPhase() const noexcept {
		const double sps = SamplesPerSixteenth();
		const double totalSteps = segmentStartPhase_ +
			(static_cast<double>(currentSample_ - segmentStartSample_) / sps);
		const double wholeFloor = std::floor(totalSteps);
		const double frac = ClampNormalizedPhase(totalSteps - wholeFloor);
		const uint64_t wholeSteps = (wholeFloor <= 0.0) ? 0u : static_cast<uint64_t>(wholeFloor);
		const uint64_t stepInBeat = (segmentStartStep_ + wholeSteps) % kStepsPerBeat;
		return ClampNormalizedPhase((static_cast<double>(stepInBeat) + frac) /
									static_cast<double>(kStepsPerBeat));
	}

	uint64_t BpmClock::CurrentGlobalStep() const noexcept {
		const double continuousStep = ContinuousStepAt(currentSample_);
		const double wholeFloor = std::floor(continuousStep + 1e-12);
		return (wholeFloor <= 0.0) ? 0u : static_cast<uint64_t>(wholeFloor);
	}

	uint32_t BpmClock::CurrentBar() const noexcept {
		return static_cast<uint32_t>(CurrentGlobalStep() / StepsPerBar());
	}

	uint8_t BpmClock::CurrentStepInBar() const noexcept {
		return static_cast<uint8_t>(CurrentGlobalStep() % StepsPerBar());
	}

	uint64_t BpmClock::QuantizeNext(GridDivision div) const noexcept {
		return QuantizeNext(div, quantizeThresholdSamples_);
	}

	uint64_t BpmClock::QuantizeNext(GridDivision div, uint64_t thresholdSamples) const noexcept {
		const double sps = SamplesPerSixteenth();
		const double pos = ContinuousStepAt(currentSample_);
		const uint64_t divSteps = static_cast<uint64_t>(div);
		const double floorStep = std::floor(pos);
		const uint64_t intStep = (floorStep <= 0.0) ? 0u : static_cast<uint64_t>(floorStep);

		const uint64_t prevGridStep = (intStep / divSteps) * divSteps;
		const uint64_t nextGridStep = prevGridStep + divSteps;

		const double samplesSincePrev = (pos - static_cast<double>(prevGridStep)) * sps;
		if (samplesSincePrev <= static_cast<double>(thresholdSamples) + 1e-9) {
			return 0u;
		}

		const double samplesUntilNext = (static_cast<double>(nextGridStep) - pos) * sps;
		const uint64_t delay = (samplesUntilNext <= 1e-9)
			? 0u
			: static_cast<uint64_t>(std::ceil(samplesUntilNext - 1e-9));

		if (delay <= thresholdSamples) {
			return 0u;
		}
		return delay;
	}

} // namespace music
