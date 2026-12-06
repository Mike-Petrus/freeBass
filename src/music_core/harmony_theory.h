#pragma once

#include "music_core/chords.h"
#include "music_core/pitch.h"

#include <cstdint>
#include <type_traits>

namespace music {

	enum class HarmonicFunction : uint8_t {
		Tonic = 0,
		Subdominant,
		Dominant
	};

	enum class CadenceType : uint8_t {
		Authentic = 0,
		Plagal,
		Half,
		PhrygianHalf,
		Deceptive
	};

	enum class RegisterLane : uint8_t {
		Sub = 0,
		Bass,
		Chords,
		Lead
	};

	struct RegisterRange {
		uint8_t minMidi = 0u;
		uint8_t maxMidi = 127u;
	};

	static_assert(std::is_trivially_copyable_v<RegisterRange>,
				  "RegisterRange must be trivially copyable");

	// Strict octave boundaries per register lane (anti-mud by construction):
	// Sub: C1-B1 [24..35], Bass: C2-B2 [36..47], Chords: C3-B4 [48..71], Lead: C4-C6 [60..84].
	constexpr RegisterRange GetRegisterRange(RegisterLane lane) noexcept {
		switch (lane) {
		case RegisterLane::Sub:
			return RegisterRange{ 24u, 35u };
		case RegisterLane::Bass:
			return RegisterRange{ 36u, 47u };
		case RegisterLane::Chords:
			return RegisterRange{ 48u, 71u };
		case RegisterLane::Lead:
			return RegisterRange{ 60u, 84u };
		}
		return RegisterRange{ 48u, 71u };
	}

	// Classifies a scale degree (0-based) into Tonic / Subdominant / Dominant function.
	HarmonicFunction ClassifyDegreeFunction(ScaleType scale, int scaleDegree) noexcept;

	// Returns true when transitioning from `from` to `to` forms a smooth functional progression.
	bool IsSmoothResolution(HarmonicFunction from, HarmonicFunction to) noexcept;

	// Computes total semitone voice-movement distance between two chords.
	int ChordVoiceDistance(const Chord& a, const Chord& b) noexcept;

	// Evaluates inversions and octave shifts of `target` within [minMidi, maxMidi]
	// to select the voicing with minimum total semitone movement from `prev`.
	Chord VoiceLeadChord(const Chord& prev,
						 const Chord& target,
						 uint8_t minMidi,
						 uint8_t maxMidi) noexcept;

	// Shifts a MIDI note by octaves (+-12) so it falls strictly inside the lane's octave range.
	uint8_t FitNoteToLane(uint8_t midi, RegisterLane lane) noexcept;

	// Shifts/folds a chord so all of its notes fall strictly inside the lane's octave range.
	Chord FitChordToLane(Chord chord, RegisterLane lane) noexcept;

} // namespace music
