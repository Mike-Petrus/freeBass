#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace music {

	// General MIDI Percussion Key Map (Channel 10 / 0-indexed kDrumChannel = 9)
	inline constexpr uint8_t kKick = 36;
	inline constexpr uint8_t kRimshot = 37;
	inline constexpr uint8_t kSnare = 38;
	inline constexpr uint8_t kClap = 39;
	inline constexpr uint8_t kElectricSnare = 40;
	inline constexpr uint8_t kClosedHat = 42;
	inline constexpr uint8_t kLowTom = 45;
	inline constexpr uint8_t kOpenHat = 46;
	inline constexpr uint8_t kMidTom = 47;
	inline constexpr uint8_t kCrash = 49;
	inline constexpr uint8_t kHighTom = 50;
	inline constexpr uint8_t kRide = 51;
	inline constexpr uint8_t kChina = 52;

	inline constexpr uint8_t kMaxPatternSteps = 32;
	inline constexpr size_t kMaxDrumTracks = 8;

	struct StepPattern {
		std::array<uint8_t, kMaxPatternSteps> velocity{};
		uint8_t length = 16;

		// Effective pattern length clamped to [1, 32].
		uint8_t EffectiveLength() const noexcept;

		// Returns clamped MIDI velocity [0, 127] at wrapped stepIndex.
		uint8_t VelocityAt(uint32_t stepIndex) const noexcept;

		// Returns true if VelocityAt(stepIndex) > 0.
		bool IsActive(uint32_t stepIndex) const noexcept;

		// Bitmask of active steps (bit i set iff velocity[i] > 0 for i < EffectiveLength()).
		uint32_t Mask() const noexcept;

		// Number of active steps within EffectiveLength().
		uint8_t ActiveCount() const noexcept;

		// Sets step velocity (clamped to [0, 127]) if step < EffectiveLength().
		void SetStep(uint8_t step, uint8_t vel) noexcept;
	};

	// Generates a maximally even Euclidean rhythm using Bjorklund's algorithm
	// for 1 <= steps <= 32 and 0 <= pulses <= steps, rotated cyclically to the right.
	StepPattern GenerateEuclidean(uint8_t pulses,
								  uint8_t steps,
								  int rotation = 0,
								  uint8_t hitVelocity = 100) noexcept;

	struct DrumHit {
		uint8_t note = 0;
		uint8_t velocity = 0;
	};

	struct DrumTrack {
		uint8_t note = kKick;
		StepPattern pattern{};
	};

	struct DrumKitPattern {
		std::array<DrumTrack, kMaxDrumTracks> tracks{};
		uint8_t trackCount = 0;

		// Populates outHits with all active drum hits at stepIndex and returns hit count.
		size_t CollectStepHits(uint32_t stepIndex,
							   std::array<DrumHit, kMaxDrumTracks>& outHits) const noexcept;
	};

	enum class DrumPreset : uint8_t {
		FourOnTheFloor = 0,
		SynthwaveDrive,
		Breakbeat,
		EuclideanTechno
	};

	// Returns a built-in velocity-accented electronic drum kit pattern.
	DrumKitPattern MakeDrumPreset(DrumPreset preset) noexcept;

} // namespace music
