#pragma once

#include "music_core/genre_library.h"
#include "music_core/pitch.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace music {

	struct SongDirectorState {
		GenreId genre = GenreId::DarkTechno;
		Key activeKey{ PitchClass::D, ScaleType::Phrygian };
		uint8_t drumIdx = 0;
		uint8_t bassIdx = 0;
		uint8_t leadIdx = 0;
		uint8_t progIdx = 0;
		uint8_t breakdownIdx = 0;
		uint8_t fillIdx = 0;
		int8_t autoOctaveShift = 0;
		uint32_t barCounter = 0;
		bool pendingTurnaroundFill = false;
		bool melodicTurnaroundHint = false;
	};

	static_assert(std::is_trivially_copyable_v<SongDirectorState>,
				  "SongDirectorState must be trivially copyable");

	// Deterministic, zero-allocation combinatorial song director that mixes and matches
	// genre drum/bass/lead/progression pools, injects 4/8-bar breathing variations,
	// rotates layers cleanly on player evolution, and rotates non-repeating breakdowns.
	class SongDirector {
	public:
		static constexpr uint32_t kDefaultSeed = 0x506D1234u;

		explicit SongDirector(uint32_t seed = kDefaultSeed) noexcept;

		void Reset(GenreId genre, uint32_t seed = 0u) noexcept;
		void SetSeed(uint32_t seed) noexcept;
		void SetGenre(GenreId genre) noexcept;
		void SetKey(Key key) noexcept;

		// Advances bar state and injects automatic 4-bar octave/accent & 8-bar turnaround fills.
		void OnBarStart(uint32_t barNumber, bool inBreakdown) noexcept;

		// Rotates 1-2 active layers cleanly (never repeating the exact same 4-tuple)
		// and queues a 1-bar turnaround fill.
		void EvolveTrack(uint8_t energyHint = 2u) noexcept;

		// Modulates the active Key cleanly by semitoneDelta (wrapping mod 12).
		void ShiftKey(int semitoneDelta) noexcept;

		// Pivots between relative minor/major/harmonic-minor/phrygian modes cleanly.
		void PivotRelativeMode() noexcept;

		// Selects a non-repeating Breakdown Template from the genre's 3 templates.
		uint8_t SelectNextBreakdown() noexcept;

		void QueueTurnaroundFill(bool melodicHint = false) noexcept;
		bool ConsumeTurnaroundFill(uint8_t& outFillIdx, bool& outMelodicHint) noexcept;

		// Active pattern accessors
		const GenrePack& ActivePack() const noexcept;
		const DrumKitPattern& ActiveDrums() const noexcept;
		const MelodicPattern& ActiveBass() const noexcept;
		const MelodicPattern& ActiveLead() const noexcept;
		const ChordProgression& ActiveProgression() const noexcept;
		const BreakdownTemplate& ActiveBreakdown() const noexcept;
		const GenreFillPattern& ActiveFill() const noexcept;

		const SongDirectorState& State() const noexcept { return state_; }
		GenreId ActiveGenre() const noexcept { return state_.genre; }
		Key ActiveKey() const noexcept { return state_.activeKey; }
		uint8_t DrumIndex() const noexcept { return state_.drumIdx; }
		uint8_t BassIndex() const noexcept { return state_.bassIdx; }
		uint8_t LeadIndex() const noexcept { return state_.leadIdx; }
		uint8_t ProgIndex() const noexcept { return state_.progIdx; }
		uint8_t BreakdownIndex() const noexcept { return state_.breakdownIdx; }
		uint8_t FillIndex() const noexcept { return state_.fillIdx; }
		bool HasPendingFill() const noexcept { return state_.pendingTurnaroundFill; }
		int8_t AutoOctaveShift() const noexcept { return state_.autoOctaveShift; }
		bool AccentBoostActive() const noexcept { return (state_.barCounter % 4u) == 3u; }

	private:
		uint32_t NextRand() noexcept;
		uint8_t PickDistinctIndex(uint8_t currentIdx, size_t poolCount) noexcept;

		SongDirectorState state_{};
		uint32_t initialSeed_ = kDefaultSeed;
		uint32_t rngState_ = kDefaultSeed;
		bool hasSelectedBreakdown_ = false;
	};

} // namespace music
