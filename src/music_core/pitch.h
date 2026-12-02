#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace music {

	using MidiNote = uint8_t;

	inline constexpr MidiNote kMinMidiNote = 0;
	inline constexpr MidiNote kMaxMidiNote = 127;

	inline constexpr uint8_t kMinMidiChannel = 0;
	inline constexpr uint8_t kMaxMidiChannel = 15;
	inline constexpr uint8_t kDrumChannel = 9; // GM Channel 10 (0-indexed)

	enum class PitchClass : uint8_t {
		C = 0,
		Cs = 1,
		Db = 1,
		D = 2,
		Ds = 3,
		Eb = 3,
		E = 4,
		F = 5,
		Fs = 6,
		Gb = 6,
		G = 7,
		Gs = 8,
		Ab = 8,
		A = 9,
		As = 10,
		Bb = 10,
		B = 11
	};

	enum class ScaleType : uint8_t {
		Major = 0,
		NaturalMinor,
		Dorian,
		Phrygian,
		Lydian,
		Mixolydian,
		MinorPentatonic,
		MajorPentatonic,
		HarmonicMinor,
		PhrygianDominant
	};

	struct ScaleSpec {
		std::array<uint8_t, 7> intervals{};
		uint8_t count = 0;
		uint16_t relativeMask = 0;
	};

	struct Key {
		PitchClass root = PitchClass::C;
		ScaleType scale = ScaleType::Major;
	};

	// Clamps an integer note value into the valid MIDI range [0, 127].
	constexpr MidiNote ClampMidiNote(int note) noexcept {
		if (note <= static_cast<int>(kMinMidiNote)) {
			return kMinMidiNote;
		}
		if (note >= static_cast<int>(kMaxMidiNote)) {
			return kMaxMidiNote;
		}
		return static_cast<MidiNote>(note);
	}

	// Returns the scale interval table and root-relative 12-bit mask for a ScaleType.
	const ScaleSpec& GetScaleSpec(ScaleType scale) noexcept;

	// Returns the 12-bit pitch-class bitmask for the given Key (bit 0 = C ... bit 11 = B).
	uint16_t ScalePitchClassMask(Key key) noexcept;

	// Converts a MIDI note [0, 127] to frequency in Hz (A4 = 69 = 440.0 Hz).
	double MidiToFreqHz(uint8_t note) noexcept;

	// Builds a clamped MIDI note from a PitchClass and octave (middle C = C4 = 60).
	MidiNote MakeMidiNote(PitchClass pc, int octave) noexcept;

	// Returns the PitchClass (0..11) of a MIDI note (clamped to [0, 127]).
	PitchClass NotePitchClass(uint8_t note) noexcept;

	// Returns the scientific pitch octave of a MIDI note (C4 = 60 -> 4, C-1 = 0 -> -1).
	int NoteOctave(uint8_t note) noexcept;

	// Returns true if midiNote is within [0, 127] and belongs to the given Key's scale.
	bool IsInScale(Key key, uint8_t midiNote) noexcept;

	// Snaps midiNote (clamped to [0, 127]) to the nearest in-scale MIDI note;
	// ties deterministically prefer the lower note.
	MidiNote SnapToScale(Key key, uint8_t midiNote) noexcept;

	// Maps a scale degree (supporting negative and multi-octave values) in the given Key
	// and baseOctave to a clamped MIDI note.
	MidiNote DegreeToMidi(Key key, int degree, int baseOctave) noexcept;

	// Zero-allocation human-readable pitch/scale/key formatting helpers.
	const char* PitchClassName(PitchClass pc) noexcept;
	const char* ScaleShortName(ScaleType scale) noexcept;
	void FormatKeyName(Key key, char* outBuf, size_t outSize) noexcept;

} // namespace music
