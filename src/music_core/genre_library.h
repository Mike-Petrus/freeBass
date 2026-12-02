#pragma once

#include "music_core/pitch.h"
#include "music_core/rhythm.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace music {

	enum class GenreId : uint8_t {
		DarkTechno = 0,
		MelodicHouse,
		Dubstep,
		GrooveMetal,
		SymphonicMetal
	};

	inline constexpr size_t kGenreCount = 5;

	enum class SongSection : uint8_t {
		MainGroove = 0,
		EvolutionA,
		EvolutionB,
		BreakdownTension,
		BreakdownDrop
	};

	inline constexpr size_t kSectionCount = 5;
	inline constexpr size_t kArpMotifCount = 4;
	inline constexpr size_t kGenreFillCount = 3;
	inline constexpr size_t kPoolSize = 6;
	inline constexpr size_t kDrumPoolCount = kPoolSize;
	inline constexpr size_t kBassPoolCount = kPoolSize;
	inline constexpr size_t kLeadPoolCount = kPoolSize;
	inline constexpr size_t kProgPoolCount = kPoolSize;
	inline constexpr size_t kBreakdownTemplateCount = 3;
	inline constexpr size_t kSignatureBreakCount = 3;
	inline constexpr uint8_t kMaxMelodicSteps = 64;

	enum class WobbleRate : uint8_t {
		None = 0,
		Quarter,
		Eighth,
		EighthTriplet,
		Sixteenth
	};

	struct ChordProgression {
		std::array<int8_t, 8> degrees{};
		uint8_t length = 4;
		uint8_t barsPerChord = 2;

		constexpr int8_t DegreeAt(uint32_t index) const noexcept {
			const uint8_t clampedLen = (length < 1u) ? 1u : ((length > 8u) ? 8u : length);
			return degrees[static_cast<size_t>(index % clampedLen)];
		}
	};

	struct NoteStep {
		int8_t scaleDegree = 0;
		int8_t octaveOffset = 0;
		uint8_t velocity = 0;
		uint8_t gateSixteenths = 1;
		bool accent = false;
		bool palmMute = false;
		WobbleRate wobbleRate = WobbleRate::None;
	};

	struct MelodicPattern {
		std::array<NoteStep, kMaxMelodicSteps> steps{};
		uint8_t length = 16;

		uint8_t EffectiveLength() const noexcept;
		const NoteStep& StepAt(uint32_t stepIndex) const noexcept;
		uint8_t ActiveNoteCount() const noexcept;
	};

	struct SectionArrangement {
		DrumKitPattern drums{};
		MelodicPattern bass{};
		MelodicPattern lead{};
		ChordProgression progression{};
		bool halfTimeFeel = false;
		uint8_t drumFillMode = 0;
		float filterOpenness = 0.5f;
	};

	struct GenreFillPattern {
		DrumKitPattern drums{};
		MelodicPattern riff{};
	};

	struct BreakdownTemplate {
		SectionArrangement tension{};
		SectionArrangement drop{};
		bool orchestralFocus = false;
		bool doubleBassDrop = false;
	};

	struct SignatureBreak {
		const char* name = "SIGNATURE BREAK";
		DrumKitPattern drums{}; // 2 bars = 32 steps
		MelodicPattern riff{};  // 2 bars = 32 steps (bass/guitar chug)
		MelodicPattern lead{};  // 2 bars = 32 steps (lead/orchestral accent)
		bool stopTimeHits = false;
		bool doubleBassBar1 = false;
		bool orchestralSurge = false;
		float filterSweepStart = 0.55f;
		float filterSweepEnd = 1.0f;
	};

	struct GenrePack {
		GenreId id = GenreId::DarkTechno;
		const char* name = "DARK TECHNO";
		double bpm = 132.0;
		Key defaultKey{ PitchClass::D, ScaleType::Phrygian };
		uint8_t breakdownTensionBars = 2;
		uint8_t breakdownDropBars = 6;
		bool defaultHalfTimeFeel = false;
		std::array<SectionArrangement, kSectionCount> sections{};
		std::array<MelodicPattern, kArpMotifCount> arpMotifs{};
		std::array<GenreFillPattern, kGenreFillCount> fills{};
		std::array<MelodicPattern, kGenreFillCount> bassFills{};
		std::array<MelodicPattern, kGenreFillCount> leadFills{};
		std::array<DrumKitPattern, kDrumPoolCount> drumPool{};
		std::array<MelodicPattern, kBassPoolCount> bassPool{};
		std::array<MelodicPattern, kLeadPoolCount> leadPool{};
		std::array<ChordProgression, kProgPoolCount> progPool{};
		std::array<BreakdownTemplate, kBreakdownTemplateCount> breakdowns{};
		std::array<SignatureBreak, kSignatureBreakCount> signatureBreaks{};

		const SectionArrangement& Section(SongSection s) const noexcept;
		const BreakdownTemplate& Breakdown(size_t index) const noexcept;
		const SignatureBreak& Break(size_t index) const noexcept;
		const MelodicPattern& BassFill(size_t index) const noexcept;
		const MelodicPattern& LeadFill(size_t index) const noexcept;
	};

	static_assert(std::is_trivially_copyable_v<ChordProgression>, "ChordProgression must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<NoteStep>, "NoteStep must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<MelodicPattern>, "MelodicPattern must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<SectionArrangement>, "SectionArrangement must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<GenreFillPattern>, "GenreFillPattern must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<BreakdownTemplate>, "BreakdownTemplate must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<SignatureBreak>, "SignatureBreak must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<GenrePack>, "GenrePack must be trivially copyable");

	constexpr GenreId GenreFromIndex(size_t index) noexcept {
		switch (index % kGenreCount) {
		case 0: return GenreId::DarkTechno;
		case 1: return GenreId::MelodicHouse;
		case 2: return GenreId::Dubstep;
		case 3: return GenreId::GrooveMetal;
		case 4:
		default: return GenreId::SymphonicMetal;
		}
	}

	const GenrePack& GetGenrePack(GenreId genre) noexcept;
	const char* GenreName(GenreId genre) noexcept;

} // namespace music
