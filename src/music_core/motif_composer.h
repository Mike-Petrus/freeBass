#pragma once

#include "music_core/chords.h"
#include "music_core/harmony_theory.h"
#include "music_core/pitch.h"
#include "music_core/timing_theory.h"

#include <array>
#include <cstdint>
#include <type_traits>

namespace music {

	struct ScoredNote {
		uint8_t midiNote = 60u;
		uint8_t velocity = 100u;
		float startBeat = 0.0f;
		float durationBeats = 0.25f;
		NoteDivision division = NoteDivision::Sixteenth;
		RhythmModifier modifier = RhythmModifier::Normal;
		bool isRest = false;
		bool accent = false;
		bool slide = false;
	};

	struct BarPattern {
		std::array<ScoredNote, 32> events{};
		uint8_t count = 0u;
		TimeSignature meter{ 4u, 4u };
		RegisterLane lane = RegisterLane::Lead;

		bool AddEvent(const ScoredNote& note) noexcept {
			if (count >= 32u) {
				return false;
			}
			events[count++] = note;
			return true;
		}

		uint8_t ActiveNoteCount() const noexcept {
			uint8_t active = 0u;
			for (uint8_t i = 0u; i < count && i < 32u; ++i) {
				if (!events[i].isRest && events[i].velocity > 0u) {
					++active;
				}
			}
			return active;
		}
	};

	struct FourBarPhrase {
		std::array<BarPattern, 4> bars{};

		uint16_t TotalActiveNotes() const noexcept {
			uint16_t total = 0u;
			for (const BarPattern& bar : bars) {
				total = static_cast<uint16_t>(total + bar.ActiveNoteCount());
			}
			return total;
		}
	};

	static_assert(std::is_trivially_copyable_v<ScoredNote>,
				  "ScoredNote must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<BarPattern>,
				  "BarPattern must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<FourBarPhrase>,
				  "FourBarPhrase must be trivially copyable");

	// Deterministically builds a 4-bar call-and-response phrase anchored to chord tones on
	// strong beats, with stepwise variations, velocity accents, slides, and deliberate rests.
	FourBarPhrase ComposeCallAndResponsePhrase(Key key,
											   const std::array<Chord, 4>& chords,
											   RegisterLane lane,
											   uint32_t seed,
											   float restRatio = 0.30f) noexcept;

} // namespace music
