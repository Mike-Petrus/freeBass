#pragma once

#include "music_core/pitch.h"

#include <array>
#include <cstdint>

namespace music {

	struct Chord {
		std::array<uint8_t, 8> notes{};
		uint8_t count = 0;
	};

	enum class ArpMode : uint8_t {
		Up = 0,
		Down,
		UpDown,
		Random,
		OctaveUp
	};

	// Builds a diatonic triad (seventh = false) or 7th chord (seventh = true)
	// strictly from scale degrees of the given Key.
	Chord BuildDiatonicChord(Key key, int scaleDegree, int baseOctave, bool seventh = false) noexcept;

	// Sorts chord notes ascending and applies positive (upward) or negative (downward)
	// octave inversions without heap allocation.
	Chord ApplyInversion(Chord chord, int inversion) noexcept;

	// Applies wide voicing to a chord: open triad for 3 notes (middle note +12),
	// drop-2 voicing for 4+ notes (2nd highest note -12), or octave spread for 2 notes.
	Chord SpreadVoicing(Chord chord) noexcept;

	// Zero-allocation stateful arpeggiator supporting Up, Down, UpDown, Random, and OctaveUp.
	class Arpeggiator {
	public:
		static constexpr size_t kMaxSequenceNotes = 24;

		Arpeggiator() noexcept = default;
		Arpeggiator(const Chord& chord,
					ArpMode mode = ArpMode::Up,
					uint8_t octaveSpan = 1,
					uint32_t seed = 1u) noexcept;

		void SetChord(const Chord& chord) noexcept;
		void SetMode(ArpMode mode) noexcept;
		void SetOctaveSpan(uint8_t octaveSpan) noexcept;
		void SetSeed(uint32_t seed) noexcept;

		const Chord& GetChord() const noexcept { return chord_; }
		ArpMode Mode() const noexcept { return mode_; }
		uint8_t OctaveSpan() const noexcept { return octaveSpan_; }
		uint32_t Seed() const noexcept { return seed_; }
		uint8_t SequenceLength() const noexcept { return sequenceLength_; }

		void Reset() noexcept;
		uint8_t NextNote() noexcept;

	private:
		void RebuildSequence() noexcept;
		uint32_t NextRandom() noexcept;

		Chord chord_{};
		ArpMode mode_ = ArpMode::Up;
		uint8_t octaveSpan_ = 1;
		uint32_t seed_ = 1u;
		uint32_t rngState_ = 1u;
		uint32_t stepIndex_ = 0;
		std::array<uint8_t, kMaxSequenceNotes> sequence_{};
		uint8_t sequenceLength_ = 0;
	};

} // namespace music
