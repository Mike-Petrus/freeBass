#pragma once

#include "music_core/genre_library.h"
#include "music_core/pitch.h"
#include "music_core/rhythm.h"

#include <array>
#include <cstdint>
#include <type_traits>

namespace music {

	enum class BuildLaneStyle : uint8_t {
		Straight = 0,
		Complex,
		ChordShift,
		LeadFlourish
	};

	enum class GateGroupRole : uint8_t {
		ChugCluster = 0,
		TripletGallop,
		QuarterAnchor,
		HeavyChord,
		SyncopatedPulse,
		ArpCluster,
		WobbleBurst,
		LeadFlourish
	};

	// Fixed-size POD rhythm capture of player build-gate choices across 16 subdivisions.
	struct RecordedRiffPattern {
		uint16_t hitMask = 0u;
		uint16_t accentMask = 0u;
		uint16_t complexMask = 0u;
		uint16_t flourishMask = 0u;
		uint16_t palmMuteMask = 0u;
		std::array<uint8_t, 16> laneStyles{}; // 0=None, 1=Straight, 2=Complex, 3=ChordShift, 4=LeadFlourish
		std::array<uint8_t, 16> midiNotes{};  // 0 = unpitched step fallback, >0 = exact MIDI note recorded
		uint8_t straightHits = 0u;
		uint8_t complexHits = 0u;
		uint8_t chordShiftHits = 0u;
		uint8_t flourishHits = 0u;
		bool hasLeadFlourish = false;
		bool valid = false;
		uint32_t rhythmHash = 0u;

		void Clear() noexcept {
			*this = RecordedRiffPattern{};
		}

		void RecomputeHash() noexcept {
			uint32_t h = 2166136261u;
			auto mix = [&](uint32_t v) noexcept {
				h ^= v;
				h *= 16777619u;
			};
			mix(static_cast<uint32_t>(hitMask));
			mix(static_cast<uint32_t>(accentMask));
			mix(static_cast<uint32_t>(complexMask));
			mix(static_cast<uint32_t>(flourishMask));
			mix(static_cast<uint32_t>(palmMuteMask));
			for (uint8_t s : laneStyles) {
				mix(static_cast<uint32_t>(s));
			}
			for (uint8_t n : midiNotes) {
				mix(static_cast<uint32_t>(n));
			}
			mix(static_cast<uint32_t>(straightHits));
			mix(static_cast<uint32_t>(complexHits));
			mix(static_cast<uint32_t>(chordShiftHits));
			mix(static_cast<uint32_t>(flourishHits));
			rhythmHash = (h == 0u) ? 1u : h;
		}

		void RecordStep(uint8_t step16, BuildLaneStyle style, bool accented) noexcept {
			const uint8_t s = static_cast<uint8_t>(step16 & 15u);
			const uint16_t bit = static_cast<uint16_t>(1u << s);
			hitMask = static_cast<uint16_t>(hitMask | bit);
			if (accented) {
				accentMask = static_cast<uint16_t>(accentMask | bit);
			}

			switch (style) {
			case BuildLaneStyle::Straight:
				laneStyles[s] = 1u;
				++straightHits;
				break;
			case BuildLaneStyle::Complex:
				laneStyles[s] = 2u;
				complexMask = static_cast<uint16_t>(complexMask | bit);
				++complexHits;
				break;
			case BuildLaneStyle::ChordShift:
				laneStyles[s] = 3u;
				++chordShiftHits;
				break;
			case BuildLaneStyle::LeadFlourish:
				laneStyles[s] = 4u;
				flourishMask = static_cast<uint16_t>(flourishMask | bit);
				accentMask = static_cast<uint16_t>(accentMask | bit);
				++flourishHits;
				hasLeadFlourish = true;
				break;
			}
			valid = true;
			RecomputeHash();
		}

		void RecordNote(uint8_t step16, uint8_t midiNote, BuildLaneStyle style, bool accented, bool palmMute) noexcept {
			const uint8_t s = static_cast<uint8_t>(step16 & 15u);
			const uint16_t bit = static_cast<uint16_t>(1u << s);
			if (midiNote > 0u) {
				midiNotes[s] = ClampMidiNote(midiNote);
			}
			if (palmMute) {
				palmMuteMask = static_cast<uint16_t>(palmMuteMask | bit);
			} else {
				palmMuteMask = static_cast<uint16_t>(palmMuteMask & static_cast<uint16_t>(~bit));
			}
			RecordStep(s, style, accented);
		}

		uint8_t ActiveStepCount() const noexcept {
			uint8_t count = 0u;
			for (uint8_t i = 0u; i < 16u; ++i) {
				if ((hitMask & static_cast<uint16_t>(1u << i)) != 0u) {
					++count;
				}
			}
			return count;
		}

		bool HasCustomRhythm() const noexcept {
			return valid && hitMask != 0u;
		}
	};

	static_assert(std::is_trivially_copyable_v<RecordedRiffPattern>,
				  "RecordedRiffPattern must be trivially copyable");

	enum class SectionRole : uint8_t {
		IntroBuild = 0,
		FreeFlightGroove,
		LeadFlourish,
		TurnaroundFill,
		Breakdown
	};

	inline constexpr size_t kSectionRoleCount = 5;

	struct SectionRoleRules {
		float targetDensity = 0.50f;
		float restRatio = 0.35f;
		bool callAndResponse = true;
		uint8_t strongBeatChordLockPct = 100u;
	};

	struct GenreTheoryRules {
		GenreId genre = GenreId::DarkTechno;
		ScaleType primaryMode = ScaleType::Phrygian;
		ScaleType secondaryMode = ScaleType::NaturalMinor;
		std::array<int8_t, 4> tensionDegrees{ 0, 1, 3, 4 };
		std::array<int8_t, 4> strongBeatChordDegrees{ 0, 4, 7, 0 };
		uint8_t strongBeatChordDegreeCount = 3u;
		float kickToBassLockProb = 0.82f;
		bool preferOffbeatBass = false;
		bool palmMutePedal = false;
		bool halfTimeDrums = false;
		bool allowSeventhChordTone = false;
		WobbleRate defaultWobble = WobbleRate::None;
		std::array<SectionRoleRules, kSectionRoleCount> sectionRoles{};
	};

	struct ComposedArrangement {
		DrumKitPattern drums{};
		DrumKitPattern turnaroundFillDrums{};
		MelodicPattern bass{};              // 32 steps (2 bars)
		MelodicPattern lead{};              // 32 steps (2 bars)
		MelodicPattern leadFlourish{};      // 16 steps (1 bar)
		MelodicPattern turnaroundFillRiff{};// 16 steps (1 bar)
		uint32_t seedUsed = 0u;
		bool usedCustomRiff = false;
	};

	struct BuildGateNote {
		float beatOffset = 0.0f;
		uint8_t midiNote = 60u;
		uint8_t velocity = 100u;
		bool palmMute = false;
	};

	struct BuildGateOption {
		GateGroupRole role = GateGroupRole::QuarterAnchor;
		BuildLaneStyle style = BuildLaneStyle::Straight;
		std::array<BuildGateNote, 4> notes{};
		uint8_t noteCount = 1u;
	};

	struct BuildBarPlan {
		std::array<BuildGateOption, 2> lanes{};
		uint8_t laneCount = 2u;
	};

	struct SoloNoteEvent {
		float beatOffset = 0.0f;
		uint8_t midiNote = 60u;
		float durationBeats = 0.5f;
		bool isSustainedClimax = false;
		bool accent = false;
	};

	struct SoloPhrase {
		std::array<SoloNoteEvent, 32> notes{};
		uint8_t count = 0u;
		float totalBeats = 32.0f;
	};

	static_assert(std::is_trivially_copyable_v<SectionRoleRules>,
				  "SectionRoleRules must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<GenreTheoryRules>,
				  "GenreTheoryRules must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<ComposedArrangement>,
				  "ComposedArrangement must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<BuildGateNote>,
				  "BuildGateNote must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<BuildGateOption>,
				  "BuildGateOption must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<BuildBarPlan>,
				  "BuildBarPlan must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<SoloNoteEvent>,
				  "SoloNoteEvent must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<SoloPhrase>,
				  "SoloPhrase must be trivially copyable");

	// Deterministic, zero-allocation music-theory improvisation engine.
	class TheoryComposer {
	public:
		static const GenreTheoryRules& RulesFor(GenreId genre) noexcept;
		static const char* GateRoleLabel(GateGroupRole role) noexcept;

		// Returns true when chordRelativeDegree is a chord tone (root=0, 3rd=2, 5th=4, or 7th=6).
		static bool IsChordToneOffset(int8_t chordRelativeDegree, GenreId genre) noexcept;

		static ComposedArrangement ComposeVariation(GenreId genre,
													Key key,
													const ChordProgression& progression,
													uint32_t seed,
													uint8_t energyTier,
													const RecordedRiffPattern* customRiff = nullptr) noexcept;

		static BuildBarPlan GenerateBuildBar(GenreId genre,
											 Key key,
											 const ChordProgression& prog,
											 uint8_t barIndex,
											 uint8_t totalBars,
											 uint32_t seed) noexcept;

		static SoloPhrase GenerateSoloPhrase(GenreId genre,
											 Key key,
											 const ChordProgression& prog,
											 uint32_t seed) noexcept;
	};

} // namespace music
