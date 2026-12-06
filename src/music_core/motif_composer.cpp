#include "music_core/motif_composer.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace music {
	namespace {

		struct MotifSlot {
			NoteDivision division = NoteDivision::Quarter;
			RhythmModifier modifier = RhythmModifier::Normal;
		};

		struct MotifTemplate {
			std::array<MotifSlot, 10> slots{};
			uint8_t count = 0u;
		};

		inline constexpr std::array<MotifTemplate, 5> kMotifTemplates = {
			// 0: Dotted eighth + 16th pickup groove
			MotifTemplate{
				{
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Dotted },
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Dotted },
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal }
				},
				7u
			},
			// 1: Quarter statement + triplet turnaround
			MotifTemplate{
				{
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Triplet },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Triplet },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Triplet },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal }
				},
				7u
			},
			// 2: Sixteenth flurry + quarter breath
			MotifTemplate{
				{
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal }
				},
				8u
			},
			// 3: Warehouse offbeat bounce
			MotifTemplate{
				{
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Dotted },
					MotifSlot{ NoteDivision::Sixteenth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal }
				},
				7u
			},
			// 4: Triplet pulse + half/quarter answer
			MotifTemplate{
				{
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Triplet },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Triplet },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Triplet },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Eighth, RhythmModifier::Normal },
					MotifSlot{ NoteDivision::Quarter, RhythmModifier::Normal }
				},
				7u
			}
		};

		uint32_t NextRng(uint32_t& state) noexcept {
			if (state == 0u) {
				state = 0x9E3779B9u;
			}
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;
			return state;
		}

		uint8_t StrictInKeyAndLane(Key key, uint8_t midi, RegisterLane lane) noexcept {
			const RegisterRange range = GetRegisterRange(lane);
			const uint8_t snapped = SnapToScale(key, midi);
			const uint8_t fitted = FitNoteToLane(snapped, lane);
			if (IsInScale(key, fitted)) {
				return fitted;
			}
			// Search within lane for nearest in-scale note if boundary clamping shifted pitch class.
			for (int d = 0; d <= 12; ++d) {
				const int up = static_cast<int>(fitted) + d;
				if (up <= static_cast<int>(range.maxMidi) && IsInScale(key, static_cast<uint8_t>(up))) {
					return static_cast<uint8_t>(up);
				}
				const int down = static_cast<int>(fitted) - d;
				if (down >= static_cast<int>(range.minMidi) && IsInScale(key, static_cast<uint8_t>(down))) {
					return static_cast<uint8_t>(down);
				}
			}
			return fitted;
		}

		uint8_t StepwiseInScaleAndLane(Key key, uint8_t fromMidi, int scaleStepDelta, RegisterLane lane) noexcept {
			const RegisterRange range = GetRegisterRange(lane);
			const int current = static_cast<int>(fromMidi);
			const int dir = (scaleStepDelta >= 0) ? 1 : -1;
			int stepsRemaining = (scaleStepDelta >= 0) ? scaleStepDelta : -scaleStepDelta;
			int candidate = current;

			while (stepsRemaining > 0) {
				int next = candidate + dir;
				while (next >= static_cast<int>(range.minMidi) &&
					   next <= static_cast<int>(range.maxMidi) &&
					   !IsInScale(key, static_cast<uint8_t>(next))) {
					next += dir;
				}
				if (next < static_cast<int>(range.minMidi) || next > static_cast<int>(range.maxMidi)) {
					break;
				}
				candidate = next;
				--stepsRemaining;
			}

			return StrictInKeyAndLane(key, static_cast<uint8_t>(candidate), lane);
		}

		bool IsStrongBeat(double beat) noexcept {
			const double nearest = std::round(beat);
			return std::fabs(beat - nearest) < 0.02;
		}

	} // namespace

	FourBarPhrase ComposeCallAndResponsePhrase(Key key,
											   const std::array<Chord, 4>& chords,
											   RegisterLane lane,
											   uint32_t seed,
											   float restRatio) noexcept {
		FourBarPhrase phrase{};
		uint32_t rng = (seed == 0u) ? 0x6D2B79F5u : seed;
		const float clampedRest = std::clamp(restRatio, 0.0f, 0.85f);

		const uint8_t baseTplIdx = static_cast<uint8_t>(NextRng(rng) % kMotifTemplates.size());
		const uint8_t altTplIdx = static_cast<uint8_t>((baseTplIdx + 1u + (NextRng(rng) % 3u)) % kMotifTemplates.size());

		Chord fallbackChord = FitChordToLane(BuildDiatonicChord(key, 0, 3, false), lane);
		uint8_t lastPitch = StrictInKeyAndLane(key, fallbackChord.notes[0], lane);

		for (uint8_t barIdx = 0u; barIdx < 4u; ++barIdx) {
			BarPattern& bar = phrase.bars[barIdx];
			bar.meter = TimeSignature{ 4u, 4u };
			bar.lane = lane;

			Chord barChord = (chords[barIdx].count > 0u)
				? FitChordToLane(chords[barIdx], lane)
				: fallbackChord;
			for (uint8_t ci = 0u; ci < barChord.count; ++ci) {
				barChord.notes[ci] = StrictInKeyAndLane(key, barChord.notes[ci], lane);
			}

			// Bars 0 & 2 form the Call motif; Bars 1 & 3 answer with call-and-response variation.
			const bool isResponseBar = (barIdx == 1u || barIdx == 3u);
			const MotifTemplate& tpl = isResponseBar
				? kMotifTemplates[altTplIdx]
				: kMotifTemplates[baseTplIdx];

			double beatCursor = 0.0;
			bool hasActiveInBar = false;
			bool hasRestInBar = false;

			for (uint8_t i = 0u; i < tpl.count; ++i) {
				const MotifSlot& slot = tpl.slots[i];
				const double dur = DivisionDurationBeats(slot.division, slot.modifier);
				const bool strong = IsStrongBeat(beatCursor);
				const bool isDownbeat = (i == 0u);

				uint8_t pitch = lastPitch;
				if (strong && barChord.count > 0u) {
					const uint8_t toneIdx = static_cast<uint8_t>((NextRng(rng) + barIdx + i) % barChord.count);
					pitch = barChord.notes[toneIdx];
				} else {
					const int delta = isResponseBar
						? ((NextRng(rng) % 2u == 0u) ? -1 : -2)
						: ((NextRng(rng) % 3u == 0u) ? 2 : 1);
					pitch = StepwiseInScaleAndLane(key, lastPitch, delta, lane);
				}
				pitch = StrictInKeyAndLane(key, pitch, lane);

				const float roll = static_cast<float>(NextRng(rng) & 0xFFFFu) / 65535.0f;
				const float barRestBias = isResponseBar ? std::min(0.88f, clampedRest + 0.12f) : clampedRest;
				bool makeRest = !isDownbeat && (roll < barRestBias);
				if (isResponseBar && i + 1u == tpl.count && !hasRestInBar && clampedRest > 0.05f) {
					makeRest = true;
				}
				if (i + 1u == tpl.count && !hasActiveInBar) {
					makeRest = false;
				}

				ScoredNote note{};
				note.midiNote = pitch;
				note.startBeat = static_cast<float>(beatCursor);
				note.durationBeats = static_cast<float>(dur);
				note.division = slot.division;
				note.modifier = slot.modifier;
				note.isRest = makeRest;

				if (makeRest) {
					note.velocity = 0u;
					note.accent = false;
					note.slide = false;
					hasRestInBar = true;
				} else {
					const bool accent = isDownbeat || (strong && (NextRng(rng) % 3u == 0u)) ||
										(slot.modifier == RhythmModifier::Dotted);
					const uint8_t baseVel = accent ? 114u : 86u;
					const uint8_t jitter = static_cast<uint8_t>(NextRng(rng) % 12u);
					note.velocity = static_cast<uint8_t>(std::min<int>(127, static_cast<int>(baseVel) + jitter));
					note.accent = accent;
					note.slide = (!strong && slot.division == NoteDivision::Sixteenth && (NextRng(rng) % 3u == 0u));
					hasActiveInBar = true;
					lastPitch = pitch;
				}

				bar.AddEvent(note);
				beatCursor += dur;
			}
		}

		return phrase;
	}

} // namespace music
