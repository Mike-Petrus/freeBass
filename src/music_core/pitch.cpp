#include "music_core/pitch.h"

#include <cmath>
#include <cstdio>

namespace music {
	namespace {

		template <size_t N>
		constexpr ScaleSpec MakeScaleSpec(const std::array<uint8_t, N>& ints) noexcept {
			ScaleSpec spec{};
			spec.count = static_cast<uint8_t>(N);
			uint16_t mask = 0;
			for (size_t i = 0; i < N; ++i) {
				const uint8_t interval = static_cast<uint8_t>(ints[i] % 12u);
				spec.intervals[i] = interval;
				mask = static_cast<uint16_t>(mask | static_cast<uint16_t>(1u << interval));
			}
			spec.relativeMask = mask;
			return spec;
		}

		inline constexpr std::array<ScaleSpec, 10> kScaleSpecs = {
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 2, 4, 5, 7, 9, 11 }), // Major
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 2, 3, 5, 7, 8, 10 }), // NaturalMinor
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 2, 3, 5, 7, 9, 10 }), // Dorian
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 1, 3, 5, 7, 8, 10 }), // Phrygian
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 2, 4, 6, 7, 9, 11 }), // Lydian
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 2, 4, 5, 7, 9, 10 }), // Mixolydian
			MakeScaleSpec(std::array<uint8_t, 5>{ 0, 3, 5, 7, 10 }),     // MinorPentatonic
			MakeScaleSpec(std::array<uint8_t, 5>{ 0, 2, 4, 7, 9 }),      // MajorPentatonic
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 2, 3, 5, 7, 8, 11 }), // HarmonicMinor
			MakeScaleSpec(std::array<uint8_t, 7>{ 0, 1, 4, 5, 7, 8, 10 })  // PhrygianDominant
		};

	} // namespace

	const ScaleSpec& GetScaleSpec(ScaleType scale) noexcept {
		const size_t idx = static_cast<size_t>(scale);
		if (idx >= kScaleSpecs.size()) {
			return kScaleSpecs[0];
		}
		return kScaleSpecs[idx];
	}

	uint16_t ScalePitchClassMask(Key key) noexcept {
		const uint16_t relMask = GetScaleSpec(key.scale).relativeMask;
		const unsigned shift = static_cast<unsigned>(key.root) % 12u;
		if (shift == 0u) {
			return relMask;
		}
		const uint16_t rotated = static_cast<uint16_t>(
			((relMask << shift) | (relMask >> (12u - shift))) & 0x0FFFu);
		return rotated;
	}

	double MidiToFreqHz(uint8_t note) noexcept {
		const MidiNote clamped = ClampMidiNote(note);
		const double semitonesFromA4 = static_cast<double>(clamped) - 69.0;
		return 440.0 * std::pow(2.0, semitonesFromA4 / 12.0);
	}

	MidiNote MakeMidiNote(PitchClass pc, int octave) noexcept {
		const int pcVal = static_cast<int>(pc) % 12;
		const int raw = (octave + 1) * 12 + pcVal;
		return ClampMidiNote(raw);
	}

	PitchClass NotePitchClass(uint8_t note) noexcept {
		const MidiNote clamped = ClampMidiNote(note);
		return static_cast<PitchClass>(clamped % 12u);
	}

	int NoteOctave(uint8_t note) noexcept {
		const MidiNote clamped = ClampMidiNote(note);
		return static_cast<int>(clamped / 12u) - 1;
	}

	bool IsInScale(Key key, uint8_t midiNote) noexcept {
		if (midiNote > kMaxMidiNote) {
			return false;
		}
		const uint16_t mask = ScalePitchClassMask(key);
		const unsigned pc = static_cast<unsigned>(midiNote % 12u);
		return (mask & static_cast<uint16_t>(1u << pc)) != 0u;
	}

	MidiNote SnapToScale(Key key, uint8_t midiNote) noexcept {
		const int clamped = static_cast<int>(ClampMidiNote(midiNote));
		if (IsInScale(key, static_cast<uint8_t>(clamped))) {
			return static_cast<MidiNote>(clamped);
		}

		for (int d = 1; d <= 11; ++d) {
			const int down = clamped - d;
			if (down >= static_cast<int>(kMinMidiNote) &&
				IsInScale(key, static_cast<uint8_t>(down))) {
				return static_cast<MidiNote>(down);
			}
			const int up = clamped + d;
			if (up <= static_cast<int>(kMaxMidiNote) &&
				IsInScale(key, static_cast<uint8_t>(up))) {
				return static_cast<MidiNote>(up);
			}
		}

		return static_cast<MidiNote>(clamped);
	}

	MidiNote DegreeToMidi(Key key, int degree, int baseOctave) noexcept {
		const ScaleSpec& spec = GetScaleSpec(key.scale);
		const int n = static_cast<int>(spec.count);
		int octOffset = degree / n;
		int rem = degree % n;
		if (rem < 0) {
			rem += n;
			--octOffset;
		}

		const int rootPc = static_cast<int>(key.root) % 12;
		const int interval = static_cast<int>(spec.intervals[static_cast<size_t>(rem)]);
		const int raw = (baseOctave + octOffset + 1) * 12 + rootPc + interval;
		return ClampMidiNote(raw);
	}

	const char* PitchClassName(PitchClass pc) noexcept {
		static constexpr std::array<const char*, 12> kNames = {
			"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
		};
		return kNames[static_cast<size_t>(pc) % 12u];
	}

	const char* ScaleShortName(ScaleType scale) noexcept {
		static constexpr std::array<const char*, 10> kScaleNames = {
			"MAJOR",
			"NATURAL MIN",
			"DORIAN",
			"PHRYGIAN",
			"LYDIAN",
			"MIXOLYDIAN",
			"MIN PENT",
			"MAJ PENT",
			"HARMONIC MIN",
			"PHRYG DOM"
		};
		const size_t idx = static_cast<size_t>(scale);
		return (idx < kScaleNames.size()) ? kScaleNames[idx] : kScaleNames[0];
	}

	void FormatKeyName(Key key, char* outBuf, size_t outSize) noexcept {
		if (outBuf == nullptr || outSize == 0u) {
			return;
		}
		std::snprintf(outBuf, outSize, "%s %s", PitchClassName(key.root), ScaleShortName(key.scale));
	}

} // namespace music
