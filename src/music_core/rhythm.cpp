#include "music_core/rhythm.h"

#include <algorithm>

namespace music {
	namespace {

		uint8_t ClampVelocity(uint8_t vel) noexcept {
			return (vel > 127u) ? uint8_t{ 127u } : vel;
		}

		uint8_t ClampHitVelocity(uint8_t vel) noexcept {
			if (vel == 0u) {
				return 1u;
			}
			return ClampVelocity(vel);
		}

		struct BjorklundGroup {
			uint32_t bits = 0;
			uint8_t len = 0;
		};

		StepPattern MakePatternFromSteps(const std::array<uint8_t, 16>& vels) noexcept {
			StepPattern p{};
			p.length = 16;
			for (size_t i = 0; i < 16; ++i) {
				p.velocity[i] = ClampVelocity(vels[i]);
			}
			return p;
		}

	} // namespace

	uint8_t StepPattern::EffectiveLength() const noexcept {
		if (length < 1u) {
			return 1u;
		}
		if (length > kMaxPatternSteps) {
			return kMaxPatternSteps;
		}
		return length;
	}

	uint8_t StepPattern::VelocityAt(uint32_t stepIndex) const noexcept {
		const uint32_t len = static_cast<uint32_t>(EffectiveLength());
		const uint32_t wrapped = stepIndex % len;
		return ClampVelocity(velocity[wrapped]);
	}

	bool StepPattern::IsActive(uint32_t stepIndex) const noexcept {
		return VelocityAt(stepIndex) > 0u;
	}

	uint32_t StepPattern::Mask() const noexcept {
		const uint8_t len = EffectiveLength();
		uint32_t mask = 0u;
		for (uint8_t i = 0; i < len; ++i) {
			if (velocity[i] > 0u) {
				mask |= (uint32_t{ 1u } << i);
			}
		}
		return mask;
	}

	uint8_t StepPattern::ActiveCount() const noexcept {
		const uint8_t len = EffectiveLength();
		uint8_t count = 0u;
		for (uint8_t i = 0; i < len; ++i) {
			if (velocity[i] > 0u) {
				++count;
			}
		}
		return count;
	}

	void StepPattern::SetStep(uint8_t step, uint8_t vel) noexcept {
		if (step < EffectiveLength()) {
			velocity[step] = ClampVelocity(vel);
		}
	}

	StepPattern GenerateEuclidean(uint8_t pulses,
								  uint8_t steps,
								  int rotation,
								  uint8_t hitVelocity) noexcept {
		StepPattern pattern{};
		const uint8_t clampedSteps = std::clamp<uint8_t>(steps, 1u, kMaxPatternSteps);
		const uint8_t clampedPulses = (pulses > clampedSteps) ? clampedSteps : pulses;
		const uint8_t vel = ClampHitVelocity(hitVelocity);

		pattern.length = clampedSteps;

		if (clampedPulses == 0u) {
			return pattern;
		}
		if (clampedPulses == clampedSteps) {
			for (uint8_t i = 0; i < clampedSteps; ++i) {
				pattern.velocity[i] = vel;
			}
			return pattern;
		}

		std::array<BjorklundGroup, kMaxPatternSteps> groups{};
		for (uint8_t i = 0; i < clampedPulses; ++i) {
			groups[i] = BjorklundGroup{ 1u, 1u };
		}
		for (uint8_t i = clampedPulses; i < clampedSteps; ++i) {
			groups[i] = BjorklundGroup{ 0u, 1u };
		}

		uint8_t leftCount = clampedPulses;
		uint8_t rightCount = static_cast<uint8_t>(clampedSteps - clampedPulses);

		while (rightCount > 1u) {
			const uint8_t pairs = std::min(leftCount, rightCount);
			for (uint8_t i = 0; i < pairs; ++i) {
				const BjorklundGroup& tail = groups[static_cast<size_t>(leftCount + i)];
				groups[i].bits |= (tail.bits << groups[i].len);
				groups[i].len = static_cast<uint8_t>(groups[i].len + tail.len);
			}

			if (leftCount > rightCount) {
				// Excess left groups become the new remainder tail.
				const uint8_t newRight = static_cast<uint8_t>(leftCount - pairs);
				leftCount = pairs;
				rightCount = newRight;
			} else {
				// Shift remaining un-paired right groups down right after `pairs`.
				const uint8_t remainingRight = static_cast<uint8_t>(rightCount - pairs);
				for (uint8_t i = 0; i < remainingRight; ++i) {
					groups[static_cast<size_t>(pairs + i)] =
						groups[static_cast<size_t>(leftCount + pairs + i)];
				}
				leftCount = pairs;
				rightCount = remainingRight;
			}
		}

		const uint8_t totalGroups = static_cast<uint8_t>(leftCount + rightCount);
		uint32_t linearBits = 0u;
		uint8_t bitPos = 0u;
		for (uint8_t i = 0; i < totalGroups; ++i) {
			linearBits |= (groups[i].bits << bitPos);
			bitPos = static_cast<uint8_t>(bitPos + groups[i].len);
		}

		const int stepsInt = static_cast<int>(clampedSteps);
		int normRot = rotation % stepsInt;
		if (normRot < 0) {
			normRot += stepsInt;
		}

		for (uint8_t i = 0; i < clampedSteps; ++i) {
			if ((linearBits & (uint32_t{ 1u } << i)) != 0u) {
				const uint8_t dest = static_cast<uint8_t>((static_cast<int>(i) + normRot) % stepsInt);
				pattern.velocity[dest] = vel;
			}
		}

		return pattern;
	}

	size_t DrumKitPattern::CollectStepHits(uint32_t stepIndex,
										   std::array<DrumHit, kMaxDrumTracks>& outHits) const noexcept {
		const uint8_t count = (trackCount > kMaxDrumTracks)
			? static_cast<uint8_t>(kMaxDrumTracks)
			: trackCount;

		size_t hitCount = 0;
		for (uint8_t i = 0; i < count; ++i) {
			const uint8_t vel = tracks[i].pattern.VelocityAt(stepIndex);
			if (vel > 0u) {
				outHits[hitCount++] = DrumHit{ tracks[i].note, vel };
			}
		}
		return hitCount;
	}

	DrumKitPattern MakeDrumPreset(DrumPreset preset) noexcept {
		DrumKitPattern kit{};

		switch (preset) {
		case DrumPreset::FourOnTheFloor: {
			kit.trackCount = 4;
			kit.tracks[0] = DrumTrack{
				kKick,
				MakePatternFromSteps({ 127, 0, 0, 0, 118, 0, 0, 0, 124, 0, 0, 0, 118, 0, 0, 0 })
			};
			kit.tracks[1] = DrumTrack{
				kClap,
				MakePatternFromSteps({ 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0, 116, 0, 0, 48 })
			};
			kit.tracks[2] = DrumTrack{
				kClosedHat,
				MakePatternFromSteps({ 55, 42, 92, 48, 58, 42, 95, 45, 55, 42, 92, 48, 58, 42, 88, 52 })
			};
			kit.tracks[3] = DrumTrack{
				kOpenHat,
				MakePatternFromSteps({ 0, 0, 88, 0, 0, 0, 84, 0, 0, 0, 88, 0, 0, 0, 94, 0 })
			};
			break;
		}

		case DrumPreset::SynthwaveDrive: {
			kit.trackCount = 5;
			kit.tracks[0] = DrumTrack{
				kKick,
				MakePatternFromSteps({ 127, 0, 0, 0, 116, 0, 0, 0, 124, 0, 0, 0, 116, 0, 74, 0 })
			};
			kit.tracks[1] = DrumTrack{
				kElectricSnare,
				MakePatternFromSteps({ 0, 0, 0, 0, 122, 0, 0, 0, 0, 0, 0, 0, 125, 0, 0, 56 })
			};
			kit.tracks[2] = DrumTrack{
				kClosedHat,
				MakePatternFromSteps({ 92, 46, 86, 52, 92, 46, 86, 52, 92, 46, 86, 52, 92, 46, 86, 62 })
			};
			kit.tracks[3] = DrumTrack{
				kOpenHat,
				MakePatternFromSteps({ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 96, 0 })
			};
			kit.tracks[4] = DrumTrack{
				kRimshot,
				MakePatternFromSteps({ 0, 0, 0, 68, 0, 0, 72, 0, 0, 0, 68, 0, 0, 0, 0, 0 })
			};
			break;
		}

		case DrumPreset::Breakbeat: {
			kit.trackCount = 4;
			kit.tracks[0] = DrumTrack{
				kKick,
				MakePatternFromSteps({ 127, 0, 0, 88, 0, 0, 108, 0, 0, 0, 122, 0, 0, 82, 0, 0 })
			};
			kit.tracks[1] = DrumTrack{
				kSnare,
				MakePatternFromSteps({ 0, 0, 0, 0, 120, 0, 0, 48, 0, 54, 0, 0, 124, 0, 0, 66 })
			};
			kit.tracks[2] = DrumTrack{
				kClosedHat,
				MakePatternFromSteps({ 96, 44, 84, 52, 96, 44, 84, 52, 96, 44, 84, 52, 96, 44, 84, 58 })
			};
			kit.tracks[3] = DrumTrack{
				kOpenHat,
				MakePatternFromSteps({ 0, 0, 0, 0, 0, 0, 0, 82, 0, 0, 0, 0, 0, 0, 90, 0 })
			};
			break;
		}

		case DrumPreset::EuclideanTechno: {
			kit.trackCount = 4;

			StepPattern kick = GenerateEuclidean(4, 16, 0, 122);
			kick.SetStep(0, 127);

			StepPattern clap = GenerateEuclidean(2, 16, 4, 114);
			clap.SetStep(15, 45);

			StepPattern hat = GenerateEuclidean(11, 16, 1, 74);
			for (uint8_t i = 0; i < 16; ++i) {
				if (hat.velocity[i] > 0u && (i % 4u) == 2u) {
					hat.SetStep(i, 102);
				}
			}

			StepPattern rim = GenerateEuclidean(5, 16, 2, 78);
			rim.SetStep(14, 96);

			kit.tracks[0] = DrumTrack{ kKick, kick };
			kit.tracks[1] = DrumTrack{ kClap, clap };
			kit.tracks[2] = DrumTrack{ kClosedHat, hat };
			kit.tracks[3] = DrumTrack{ kRimshot, rim };
			break;
		}
		}

		return kit;
	}

} // namespace music
