#pragma once

#include "music_core/genre_library.h"
#include "music_core/pitch.h"
#include "music_core/theory_composer.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace music {

	enum class SongMode : uint8_t {
		LockInBuild = 0,
		FreeFlightGroove = 1,
		Breakdown = 2
	};

	const char* SongModeName(SongMode mode) noexcept;

	enum class PendingTransitionType : uint8_t {
		None = 0,
		UnlockToFreeFlight,
		TrackEvolution,
		SignatureBreak,
		UnisonBreak,
		BreakdownStart,
		BreakdownExit,
		EnterEvolutionBridge
	};

	enum class ArrangementPhase : uint8_t {
		Verse = 0,
		PreHook,
		Hook,
		StripBack
	};

	const char* ArrangementPhaseName(ArrangementPhase phase) noexcept;

	struct ArrangementMix {
		float drumsGain = 1.0f;
		float bassGain = 1.0f;
		float chordGain = 0.85f;
		float leadGain = 0.75f;
		float orchestraGain = 0.80f;
		float filterBias = 0.0f;
	};

	static_assert(std::is_trivially_copyable_v<ArrangementMix>,
				  "ArrangementMix must be trivially copyable");

	struct SongDirectorState {
		GenreId genre = GenreId::DarkTechno;
		Key activeKey{ PitchClass::D, ScaleType::Phrygian };
		uint8_t drumIdx = 0;
		uint8_t bassIdx = 0;
		uint8_t leadIdx = 0;
		uint8_t progIdx = 0;
		uint8_t breakdownIdx = 0;
		uint8_t fillIdx = 0;
		uint8_t bassFillIdx = 0;
		uint8_t leadFillIdx = 0;
		uint8_t signatureBreakIdx = 0;
		int8_t autoOctaveShift = 0;
		uint32_t barCounter = 0;
		SongMode songMode = SongMode::FreeFlightGroove;
		uint8_t buildStage = 0;
		bool evolutionBridgeActive = false;
		uint8_t buildTargetSteps = static_cast<uint8_t>(kBuildStageCount);
		uint8_t buildStepsCommitted = 0u;
		BuildLaneStyle lastBuildStyle = BuildLaneStyle::Straight;
		bool buildUnlockPending = false;
		bool buildDropJustUnlocked = false;
		bool buildCallResponseActive = false;
		uint8_t buildCallResponseKind = 0;
		uint8_t groovePhaseBarsRemaining = 4;
		bool breakdownResolutionBar = false;
		ArrangementPhase arrangementPhase = ArrangementPhase::Verse;
		ArrangementMix arrangementMix{};
		uint8_t phaseBarIndex = 0;
		uint8_t arcBarCounter = 0;
		bool pendingTurnaroundFill = false;
		bool melodicTurnaroundHint = false;
		bool pendingSignatureBreak = false;
		uint8_t barInPhrase = 0;
		uint8_t phraseLengthBars = 4;
		PendingTransitionType pendingTransition = PendingTransitionType::None;
		uint8_t pendingTransitionBarsRemaining = 0;
		uint8_t pendingTransitionParam = 0;
		PendingTransitionType executedTransition = PendingTransitionType::None;
		uint8_t executedTransitionParam = 0;
		bool transitionCueActive = false;
		bool usingComposedVariation = false;
		bool customRiffActive = false;
	};

	static_assert(std::is_trivially_copyable_v<SongDirectorState>,
				  "SongDirectorState must be trivially copyable");

	// Deterministic, zero-allocation combinatorial song director with a gameplay-driven
	// Song State Machine (LockInBuild stages 0..3 -> FreeFlightGroove <-> Breakdown),
	// non-rigid organic groove breathing, 4/8-bar variations, and non-repeating breaks.
	class SongDirector {
	public:
		static constexpr uint32_t kDefaultSeed = 0x506D1234u;
		static constexpr uint8_t kInitialBuildSteps = static_cast<uint8_t>(kBuildStageCount);
		static constexpr uint8_t kEvolutionBridgeSteps = 3u;

		explicit SongDirector(uint32_t seed = kDefaultSeed) noexcept;

		void Reset(GenreId genre, uint32_t seed = 0u) noexcept;
		void SetSeed(uint32_t seed) noexcept;
		void SetGenre(GenreId genre) noexcept;
		void SetKey(Key key) noexcept;

		// Gameplay-driven progressive build & state machine controls
		void EnterLockInBuild(bool evolveNewRiff = true) noexcept;
		void EnterEvolutionBridge() noexcept;
		void CommitBuildGate(BuildLaneStyle style, bool laneSwitched) noexcept;
		uint8_t TriggerUnisonBreak() noexcept;
		bool ConsumeBuildDropImpact() noexcept;
		void EnterBreakdown() noexcept;

		// Phrase-locked transition queue & custom riff TheoryComposer integration
		void SetRecordedRiff(const RecordedRiffPattern& riff) noexcept;
		void ClearRecordedRiff() noexcept;
		void RecomposeVariation(uint8_t energyHint = 2u) noexcept;
		void QueueTransition(PendingTransitionType type, uint8_t currentStepInBar, uint8_t param = 0u) noexcept;
		void ExtendUnlockPickupIfLate(uint8_t currentStepInBar) noexcept;
		PendingTransitionType ConsumeExecutedTransition(uint8_t& outParam) noexcept;

		// Advances bar state, LockInBuild unlock downbeats, or organic FreeFlightGroove breathing.
		void OnBarStart(uint32_t barNumber, bool inBreakdown, uint8_t energyHint = 2u) noexcept;

		// Rotates 1-2 active layers cleanly (never repeating the exact same 4-tuple)
		// and queues a 1-bar turnaround fill.
		void EvolveTrack(uint8_t energyHint = 2u) noexcept;

		// Modulates the active Key cleanly by semitoneDelta (wrapping mod 12).
		void ShiftKey(int semitoneDelta) noexcept;

		// Pivots between relative minor/major/harmonic-minor/phrygian modes cleanly.
		void PivotRelativeMode() noexcept;

		// Selects a non-repeating Breakdown Template from the genre's 3 templates.
		uint8_t SelectNextBreakdown() noexcept;

		// Selects a non-repeating Signature Break, queued for next bar.
		uint8_t TriggerSignatureBreak() noexcept;
		bool ConsumeSignatureBreak(uint8_t& outBreakIdx) noexcept;
		void ForceHookSurge() noexcept;

		void QueueTurnaroundFill(bool melodicHint = false) noexcept;
		bool ConsumeTurnaroundFill(uint8_t& outFillIdx, bool& outMelodicHint) noexcept;

		uint8_t SelectNextDrumFill() noexcept;
		uint8_t SelectNextBassFill() noexcept;
		uint8_t SelectNextLeadFill() noexcept;
		void ReturnToVerseAfterBreakdown(uint8_t energyHint = 2u) noexcept;

		// Active pattern accessors
		const GenrePack& ActivePack() const noexcept;
		const DrumKitPattern& ActiveDrums() const noexcept;
		const MelodicPattern& ActiveBass() const noexcept;
		const MelodicPattern& ActiveLead() const noexcept;
		const ChordProgression& ActiveProgression() const noexcept;
		const BreakdownTemplate& ActiveBreakdown() const noexcept;
		const GenreFillPattern& ActiveFill() const noexcept;
		const MelodicPattern& ActiveBassFill() const noexcept;
		const MelodicPattern& ActiveLeadFill() const noexcept;
		const SignatureBreak& ActiveSignatureBreak() const noexcept;
		const BuildStageProfile& ActiveBuildStageProfile() const noexcept;
		const ComposedArrangement& ActiveComposed() const noexcept { return composed_; }
		const RecordedRiffPattern& ActiveRecordedRiff() const noexcept { return recordedRiff_; }

		const SongDirectorState& State() const noexcept { return state_; }
		GenreId ActiveGenre() const noexcept { return state_.genre; }
		Key ActiveKey() const noexcept { return state_.activeKey; }
		SongMode CurrentSongMode() const noexcept { return state_.songMode; }
		uint8_t BuildStage() const noexcept { return state_.buildStage; }
		bool IsEvolutionBridgeActive() const noexcept { return state_.evolutionBridgeActive; }
		uint8_t BuildTargetSteps() const noexcept { return state_.buildTargetSteps; }
		uint8_t BuildStepsCommitted() const noexcept { return state_.buildStepsCommitted; }
		bool IsBuildUnlockPending() const noexcept { return state_.buildUnlockPending; }
		BuildLaneStyle LastBuildStyle() const noexcept { return state_.lastBuildStyle; }
		bool BuildCallResponseActive() const noexcept { return state_.buildCallResponseActive; }
		uint8_t BuildCallResponseKind() const noexcept { return state_.buildCallResponseKind; }
		bool IsBreakdownResolutionBar() const noexcept { return state_.breakdownResolutionBar; }
		ArrangementPhase CurrentPhase() const noexcept { return state_.arrangementPhase; }
		const ArrangementMix& CurrentMix() const noexcept { return state_.arrangementMix; }
		uint8_t BarInPhrase() const noexcept { return state_.barInPhrase; }
		uint8_t PhraseLengthBars() const noexcept { return state_.phraseLengthBars; }
		PendingTransitionType PendingTransition() const noexcept { return state_.pendingTransition; }
		bool IsTransitionCueActive() const noexcept { return state_.transitionCueActive; }
		bool IsUsingComposedVariation() const noexcept { return state_.usingComposedVariation; }
		bool IsUsingCustomRiff() const noexcept { return state_.customRiffActive; }
		uint8_t DrumIndex() const noexcept { return state_.drumIdx; }
		uint8_t BassIndex() const noexcept { return state_.bassIdx; }
		uint8_t LeadIndex() const noexcept { return state_.leadIdx; }
		uint8_t ProgIndex() const noexcept { return state_.progIdx; }
		uint8_t BreakdownIndex() const noexcept { return state_.breakdownIdx; }
		uint8_t FillIndex() const noexcept { return state_.fillIdx; }
		uint8_t SignatureBreakIndex() const noexcept { return state_.signatureBreakIdx; }
		bool HasPendingFill() const noexcept { return state_.pendingTurnaroundFill; }
		bool HasPendingSignatureBreak() const noexcept { return state_.pendingSignatureBreak; }
		int8_t AutoOctaveShift() const noexcept { return state_.autoOctaveShift; }
		bool AccentBoostActive() const noexcept { return (state_.barCounter % 4u) == 3u; }

	private:
		void RefreshArrangementState(uint8_t energyHint) noexcept;
		void RefreshLockInBuildMix() noexcept;
		void ExecutePendingTransitionInternal(PendingTransitionType type, uint8_t param, uint8_t energyHint) noexcept;
		uint32_t NextRand() noexcept;
		uint8_t PickDistinctIndex(uint8_t currentIdx, size_t poolCount) noexcept;
		uint8_t PickParityDistinctIndex(uint8_t currentIdx, size_t poolCount, bool wantOdd) noexcept;

		SongDirectorState state_{};
		ComposedArrangement composed_{};
		RecordedRiffPattern recordedRiff_{};
		uint32_t initialSeed_ = kDefaultSeed;
		uint32_t rngState_ = kDefaultSeed;
		bool hasSelectedBreakdown_ = false;
		bool hasSelectedBreak_ = false;
	};

} // namespace music
