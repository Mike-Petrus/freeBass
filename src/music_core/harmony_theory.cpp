#include "music_core/harmony_theory.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace music {
	namespace {

		uint8_t FitMidiToRange(int midi, uint8_t minMidi, uint8_t maxMidi) noexcept {
			int val = std::clamp(midi, 0, 127);
			while (val < static_cast<int>(minMidi) && (val + 12) <= 127) {
				val += 12;
			}
			while (val > static_cast<int>(maxMidi) && (val - 12) >= 0) {
				val -= 12;
			}
			return static_cast<uint8_t>(std::clamp(val, static_cast<int>(minMidi), static_cast<int>(maxMidi)));
		}

		void SortVoicesAscending(std::array<int, 8>& voices, uint8_t count) noexcept {
			std::sort(voices.begin(), voices.begin() + count);
		}

		uint8_t CountCommonTones(const Chord& a, const Chord& b) noexcept {
			uint8_t common = 0u;
			std::array<bool, 8> used{};
			for (uint8_t i = 0u; i < a.count && i < 8u; ++i) {
				for (uint8_t j = 0u; j < b.count && j < 8u; ++j) {
					if (!used[j] && a.notes[i] == b.notes[j]) {
						used[j] = true;
						++common;
						break;
					}
				}
			}
			return common;
		}

	} // namespace

	HarmonicFunction ClassifyDegreeFunction(ScaleType scale, int scaleDegree) noexcept {
		const ScaleSpec& spec = GetScaleSpec(scale);
		const int count = (spec.count > 0u) ? static_cast<int>(spec.count) : 7;
		int deg = scaleDegree % count;
		if (deg < 0) {
			deg += count;
		}

		if (count == 5) {
			if (scale == ScaleType::MinorPentatonic) {
				if (deg == 0 || deg == 1) {
					return HarmonicFunction::Tonic;
				}
				if (deg == 2) {
					return HarmonicFunction::Subdominant;
				}
				return HarmonicFunction::Dominant;
			}
			// MajorPentatonic
			if (deg == 0 || deg == 2 || deg == 4) {
				return HarmonicFunction::Tonic;
			}
			if (deg == 1) {
				return HarmonicFunction::Subdominant;
			}
			return HarmonicFunction::Dominant;
		}

		if (scale == ScaleType::Phrygian || scale == ScaleType::PhrygianDominant) {
			if (deg == 0 || deg == 2) {
				return HarmonicFunction::Tonic;
			}
			if (deg == 3 || deg == 5) {
				return HarmonicFunction::Subdominant;
			}
			// bII (deg 1), v/V (deg 4), bVII (deg 6) act as dominant-tension colors in Phrygian.
			return HarmonicFunction::Dominant;
		}

		// Standard heptatonic functional harmony: I/iii/vi Tonic, ii/IV Subdominant, V/vii Dominant.
		if (deg == 0 || deg == 2 || deg == 5) {
			return HarmonicFunction::Tonic;
		}
		if (deg == 1 || deg == 3) {
			return HarmonicFunction::Subdominant;
		}
		return HarmonicFunction::Dominant;
	}

	bool IsSmoothResolution(HarmonicFunction from, HarmonicFunction to) noexcept {
		// Standard retrogressive skip (Dominant -> Subdominant) is avoided in smooth cadential motion.
		return !(from == HarmonicFunction::Dominant && to == HarmonicFunction::Subdominant);
	}

	int ChordVoiceDistance(const Chord& a, const Chord& b) noexcept {
		const uint8_t countA = (a.count > 8u) ? uint8_t{ 8u } : a.count;
		const uint8_t countB = (b.count > 8u) ? uint8_t{ 8u } : b.count;
		if (countA == 0u || countB == 0u) {
			return 0;
		}

		std::array<uint8_t, 8> sortedA = a.notes;
		std::array<uint8_t, 8> sortedB = b.notes;
		std::sort(sortedA.begin(), sortedA.begin() + countA);
		std::sort(sortedB.begin(), sortedB.begin() + countB);

		const uint8_t commonCount = (countA < countB) ? countA : countB;
		int distance = 0;
		for (uint8_t i = 0u; i < commonCount; ++i) {
			distance += std::abs(static_cast<int>(sortedA[i]) - static_cast<int>(sortedB[i]));
		}

		if (countA > countB) {
			for (uint8_t i = commonCount; i < countA; ++i) {
				int minD = 128;
				for (uint8_t j = 0u; j < countB; ++j) {
					minD = std::min(minD, std::abs(static_cast<int>(sortedA[i]) - static_cast<int>(sortedB[j])));
				}
				distance += minD;
			}
		} else if (countB > countA) {
			for (uint8_t i = commonCount; i < countB; ++i) {
				int minD = 128;
				for (uint8_t j = 0u; j < countA; ++j) {
					minD = std::min(minD, std::abs(static_cast<int>(sortedB[i]) - static_cast<int>(sortedA[j])));
				}
				distance += minD;
			}
		}

		return distance;
	}

	Chord VoiceLeadChord(const Chord& prev,
						 const Chord& target,
						 uint8_t minMidi,
						 uint8_t maxMidi) noexcept {
		if (minMidi > maxMidi) {
			std::swap(minMidi, maxMidi);
		}
		minMidi = ClampMidiNote(minMidi);
		maxMidi = ClampMidiNote(maxMidi);

		const uint8_t count = (target.count > 8u) ? uint8_t{ 8u } : target.count;
		if (count == 0u) {
			return Chord{};
		}

		std::array<int, 8> baseVoices{};
		for (uint8_t i = 0u; i < count; ++i) {
			baseVoices[i] = static_cast<int>(ClampMidiNote(target.notes[i]));
		}
		SortVoicesAscending(baseVoices, count);

		// Compact any wide chord into close-position span before searching inversions.
		while (count > 1u && (baseVoices[count - 1u] - baseVoices[0]) > 12) {
			baseVoices[count - 1u] -= 12;
			SortVoicesAscending(baseVoices, count);
		}

		int prevSum = 0;
		const uint8_t prevCount = (prev.count > 8u) ? uint8_t{ 8u } : prev.count;
		for (uint8_t i = 0u; i < prevCount; ++i) {
			prevSum += static_cast<int>(prev.notes[i]);
		}
		const int rangeMid = (static_cast<int>(minMidi) + static_cast<int>(maxMidi)) / 2;

		bool foundValid = false;
		Chord bestChord{};
		int bestDistance = 1000000;
		uint8_t bestCommon = 0u;
		int bestSpan = 1000000;
		int bestCentroidDist = 1000000;

		for (uint8_t inv = 0u; inv < count; ++inv) {
			std::array<int, 8> invVoices = baseVoices;
			for (uint8_t step = 0u; step < inv; ++step) {
				invVoices[0] += 12;
				SortVoicesAscending(invVoices, count);
			}

			for (int oct = -6; oct <= 6; ++oct) {
				const int shift = oct * 12;
				const int low = invVoices[0] + shift;
				const int high = invVoices[count - 1u] + shift;
				if (low < static_cast<int>(minMidi) || high > static_cast<int>(maxMidi)) {
					continue;
				}

				Chord cand{};
				cand.count = count;
				int candSum = 0;
				for (uint8_t i = 0u; i < count; ++i) {
					const int v = invVoices[i] + shift;
					cand.notes[i] = static_cast<uint8_t>(v);
					candSum += v;
				}

				const int dist = (prevCount > 0u) ? ChordVoiceDistance(prev, cand) : 0;
				const uint8_t common = (prevCount > 0u) ? CountCommonTones(prev, cand) : 0u;
				const int span = high - low;
				const int centroidDist = (prevCount > 0u)
					? std::abs(candSum * static_cast<int>(prevCount) - prevSum * static_cast<int>(count))
					: std::abs(candSum - rangeMid * static_cast<int>(count));

				const bool better = !foundValid ||
					(dist < bestDistance) ||
					(dist == bestDistance && common > bestCommon) ||
					(dist == bestDistance && common == bestCommon && span < bestSpan) ||
					(dist == bestDistance && common == bestCommon && span == bestSpan && centroidDist < bestCentroidDist);

				if (better) {
					foundValid = true;
					bestChord = cand;
					bestDistance = dist;
					bestCommon = common;
					bestSpan = span;
					bestCentroidDist = centroidDist;
				}
			}
		}

		if (foundValid) {
			return bestChord;
		}

		// Fallback if [minMidi, maxMidi] is narrower than the close chord span.
		Chord fallback{};
		fallback.count = count;
		for (uint8_t i = 0u; i < count; ++i) {
			fallback.notes[i] = FitMidiToRange(baseVoices[i], minMidi, maxMidi);
		}
		std::sort(fallback.notes.begin(), fallback.notes.begin() + count);
		return fallback;
	}

	uint8_t FitNoteToLane(uint8_t midi, RegisterLane lane) noexcept {
		const RegisterRange range = GetRegisterRange(lane);
		return FitMidiToRange(static_cast<int>(midi), range.minMidi, range.maxMidi);
	}

	Chord FitChordToLane(Chord chord, RegisterLane lane) noexcept {
		const uint8_t count = (chord.count > 8u) ? uint8_t{ 8u } : chord.count;
		chord.count = count;
		if (count == 0u) {
			return chord;
		}

		const RegisterRange range = GetRegisterRange(lane);
		std::sort(chord.notes.begin(), chord.notes.begin() + count);

		const int midTarget = (static_cast<int>(range.minMidi) + static_cast<int>(range.maxMidi)) / 2;
		bool foundUniform = false;
		Chord bestShift{};
		int bestCentroidDist = 1000000;

		for (int oct = -8; oct <= 8; ++oct) {
			const int shift = oct * 12;
			const int low = static_cast<int>(chord.notes[0]) + shift;
			const int high = static_cast<int>(chord.notes[count - 1u]) + shift;
			if (low < static_cast<int>(range.minMidi) || high > static_cast<int>(range.maxMidi)) {
				continue;
			}

			Chord cand{};
			cand.count = count;
			int sum = 0;
			for (uint8_t i = 0u; i < count; ++i) {
				const int shifted = static_cast<int>(chord.notes[i]) + shift;
				cand.notes[i] = static_cast<uint8_t>(shifted);
				sum += shifted;
			}
			const int cDist = std::abs(sum - midTarget * static_cast<int>(count));
			if (!foundUniform || cDist < bestCentroidDist) {
				foundUniform = true;
				bestShift = cand;
				bestCentroidDist = cDist;
			}
		}

		if (foundUniform) {
			return bestShift;
		}

		for (uint8_t i = 0u; i < count; ++i) {
			chord.notes[i] = FitMidiToRange(static_cast<int>(chord.notes[i]), range.minMidi, range.maxMidi);
		}
		std::sort(chord.notes.begin(), chord.notes.begin() + count);
		return chord;
	}

} // namespace music
