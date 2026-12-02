#include "music_core/chords.h"

#include <algorithm>

namespace music {
	namespace {

		uint8_t ClampChordCount(uint8_t count) noexcept {
			return (count > 8u) ? uint8_t{ 8u } : count;
		}

		void SortChordNotes(Chord& chord) noexcept {
			const uint8_t count = ClampChordCount(chord.count);
			chord.count = count;
			std::sort(chord.notes.begin(), chord.notes.begin() + count);
		}

		uint8_t ClampOctaveSpan(uint8_t span) noexcept {
			if (span < 1u) {
				return 1u;
			}
			if (span > 3u) {
				return 3u;
			}
			return span;
		}

		uint32_t SanitizeSeed(uint32_t seed) noexcept {
			return (seed == 0u) ? 0x6D2B79F5u : seed;
		}

	} // namespace

	Chord BuildDiatonicChord(Key key, int scaleDegree, int baseOctave, bool seventh) noexcept {
		Chord chord{};
		const uint8_t count = seventh ? uint8_t{ 4u } : uint8_t{ 3u };
		chord.count = count;
		for (uint8_t i = 0; i < count; ++i) {
			chord.notes[i] = DegreeToMidi(key, scaleDegree + static_cast<int>(i) * 2, baseOctave);
		}
		return chord;
	}

	Chord ApplyInversion(Chord chord, int inversion) noexcept {
		chord.count = ClampChordCount(chord.count);
		if (chord.count <= 1u || inversion == 0) {
			return chord;
		}

		SortChordNotes(chord);

		const int maxSteps = static_cast<int>(chord.count) * 12;
		const int steps = (inversion > 0)
			? std::min(inversion, maxSteps)
			: std::min(-inversion, maxSteps);

		if (inversion > 0) {
			for (int i = 0; i < steps; ++i) {
				chord.notes[0] = ClampMidiNote(static_cast<int>(chord.notes[0]) + 12);
				SortChordNotes(chord);
			}
		} else {
			const size_t topIdx = static_cast<size_t>(chord.count - 1u);
			for (int i = 0; i < steps; ++i) {
				chord.notes[topIdx] = ClampMidiNote(static_cast<int>(chord.notes[topIdx]) - 12);
				SortChordNotes(chord);
			}
		}

		return chord;
	}

	Chord SpreadVoicing(Chord chord) noexcept {
		chord.count = ClampChordCount(chord.count);
		if (chord.count <= 1u) {
			return chord;
		}

		SortChordNotes(chord);

		if (chord.count == 2u) {
			chord.notes[1] = ClampMidiNote(static_cast<int>(chord.notes[1]) + 12);
		} else if (chord.count == 3u) {
			// Open triad voicing: raise middle voice by an octave while keeping root in bass.
			chord.notes[1] = ClampMidiNote(static_cast<int>(chord.notes[1]) + 12);
		} else {
			// Drop-2 voicing: drop the 2nd-highest voice down an octave.
			const size_t dropIdx = static_cast<size_t>(chord.count - 2u);
			chord.notes[dropIdx] = ClampMidiNote(static_cast<int>(chord.notes[dropIdx]) - 12);
		}

		SortChordNotes(chord);
		return chord;
	}

	Arpeggiator::Arpeggiator(const Chord& chord,
							 ArpMode mode,
							 uint8_t octaveSpan,
							 uint32_t seed) noexcept
		: chord_(chord)
		, mode_(mode)
		, octaveSpan_(ClampOctaveSpan(octaveSpan))
		, seed_(seed)
		, rngState_(SanitizeSeed(seed)) {
		RebuildSequence();
	}

	void Arpeggiator::SetChord(const Chord& chord) noexcept {
		chord_ = chord;
		RebuildSequence();
	}

	void Arpeggiator::SetMode(ArpMode mode) noexcept {
		if (mode_ != mode) {
			mode_ = mode;
			RebuildSequence();
		}
	}

	void Arpeggiator::SetOctaveSpan(uint8_t octaveSpan) noexcept {
		const uint8_t clamped = ClampOctaveSpan(octaveSpan);
		if (octaveSpan_ != clamped) {
			octaveSpan_ = clamped;
			RebuildSequence();
		}
	}

	void Arpeggiator::SetSeed(uint32_t seed) noexcept {
		seed_ = seed;
		rngState_ = SanitizeSeed(seed);
	}

	void Arpeggiator::Reset() noexcept {
		stepIndex_ = 0;
		rngState_ = SanitizeSeed(seed_);
	}

	uint8_t Arpeggiator::NextNote() noexcept {
		if (sequenceLength_ == 0u) {
			return 0u;
		}

		const uint32_t len = static_cast<uint32_t>(sequenceLength_);
		uint32_t idx = 0;

		switch (mode_) {
		case ArpMode::Up:
		case ArpMode::OctaveUp:
			idx = stepIndex_ % len;
			++stepIndex_;
			break;

		case ArpMode::Down:
			idx = (len - 1u) - (stepIndex_ % len);
			++stepIndex_;
			break;

		case ArpMode::UpDown:
			if (len == 1u) {
				idx = 0u;
			} else {
				const uint32_t period = 2u * (len - 1u);
				const uint32_t pos = stepIndex_ % period;
				idx = (pos < len) ? pos : (period - pos);
			}
			++stepIndex_;
			break;

		case ArpMode::Random:
			idx = NextRandom() % len;
			++stepIndex_;
			break;
		}

		return sequence_[static_cast<size_t>(idx)];
	}

	void Arpeggiator::RebuildSequence() noexcept {
		const uint8_t baseCount = ClampChordCount(chord_.count);
		if (baseCount == 0u) {
			sequenceLength_ = 0u;
			return;
		}

		std::array<uint8_t, 8> sortedBase{};
		for (uint8_t i = 0; i < baseCount; ++i) {
			sortedBase[i] = ClampMidiNote(chord_.notes[i]);
		}
		std::sort(sortedBase.begin(), sortedBase.begin() + baseCount);

		uint8_t outLen = 0u;
		if (mode_ == ArpMode::OctaveUp) {
			const uint8_t effectiveSpan = (octaveSpan_ < 2u) ? uint8_t{ 2u } : octaveSpan_;
			for (uint8_t i = 0; i < baseCount && outLen < kMaxSequenceNotes; ++i) {
				for (uint8_t oct = 0; oct < effectiveSpan && outLen < kMaxSequenceNotes; ++oct) {
					const int raw = static_cast<int>(sortedBase[i]) + static_cast<int>(oct) * 12;
					sequence_[outLen++] = ClampMidiNote(raw);
				}
			}
		} else {
			for (uint8_t oct = 0; oct < octaveSpan_ && outLen < kMaxSequenceNotes; ++oct) {
				for (uint8_t i = 0; i < baseCount && outLen < kMaxSequenceNotes; ++i) {
					const int raw = static_cast<int>(sortedBase[i]) + static_cast<int>(oct) * 12;
					sequence_[outLen++] = ClampMidiNote(raw);
				}
			}
		}

		sequenceLength_ = outLen;
	}

	uint32_t Arpeggiator::NextRandom() noexcept {
		uint32_t x = rngState_;
		if (x == 0u) {
			x = SanitizeSeed(seed_);
		}
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = x;
		return x;
	}

} // namespace music
