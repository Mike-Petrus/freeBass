#include "music_core/song_director.h"

#include <algorithm>

namespace music {

	namespace {

		uint32_t SanitizeSeed(uint32_t seed) noexcept {
			return (seed == 0u) ? 0x9E3779B9u : seed;
		}

		ArrangementMix ComputeMixForPhase(ArrangementPhase phase, uint8_t phaseBarIdx, uint8_t energyHint) noexcept {
			const float energyBoost = std::clamp(static_cast<float>(energyHint) / 4.0f, 0.0f, 1.0f);
			ArrangementMix mix{};

			switch (phase) {
			case ArrangementPhase::Verse:
				mix.drumsGain = 0.90f + 0.06f * energyBoost;
				mix.bassGain = 0.90f + 0.06f * energyBoost;
				mix.chordGain = 0.56f + 0.08f * energyBoost;
				mix.leadGain = 0.70f + 0.08f * energyBoost;
				mix.orchestraGain = 0.66f + 0.10f * energyBoost;
				mix.filterBias = -0.06f + 0.04f * energyBoost;
				break;

			case ArrangementPhase::PreHook: {
				const float lift = (phaseBarIdx > 0u) ? 0.08f : 0.0f;
				mix.drumsGain = 0.98f;
				mix.bassGain = 0.95f + 0.03f * energyBoost;
				mix.chordGain = 0.78f + lift;
				mix.leadGain = 0.84f + lift * 0.5f;
				mix.orchestraGain = 0.86f + lift;
				mix.filterBias = 0.06f + lift;
				break;
			}

			case ArrangementPhase::Hook:
				mix.drumsGain = 1.0f;
				mix.bassGain = 1.0f;
				mix.chordGain = 1.0f;
				mix.leadGain = 1.0f;
				mix.orchestraGain = 1.0f;
				mix.filterBias = 0.16f + 0.04f * energyBoost;
				break;

			case ArrangementPhase::StripBack:
				// Clean breathing space: pull back bass & dense lead so the next Hook/Verse hits hard
				mix.drumsGain = (phaseBarIdx == 0u) ? 0.68f : 0.76f;
				mix.bassGain = 0.50f + 0.06f * energyBoost;
				mix.chordGain = 0.86f;
				mix.leadGain = 0.36f + 0.06f * energyBoost;
				mix.orchestraGain = 0.94f;
				mix.filterBias = -0.14f;
				break;
			}

			return mix;
		}

	} // namespace

	const char* SongModeName(SongMode mode) noexcept {
		switch (mode) {
		case SongMode::LockInBuild: return "LOCK-IN BUILD";
		case SongMode::FreeFlightGroove: return "FREE FLIGHT";
		case SongMode::Breakdown: return "BREAKDOWN";
		default: return "FREE FLIGHT";
		}
	}

	const char* ArrangementPhaseName(ArrangementPhase phase) noexcept {
		switch (phase) {
		case ArrangementPhase::Verse: return "VERSE";
		case ArrangementPhase::PreHook: return "PRE-HOOK";
		case ArrangementPhase::Hook: return "HOOK";
		case ArrangementPhase::StripBack: return "STRIP BACK";
		default: return "VERSE";
		}
	}

	SongDirector::SongDirector(uint32_t seed) noexcept
		: initialSeed_(SanitizeSeed(seed)),
		  rngState_(SanitizeSeed(seed)) {
		Reset(GenreId::DarkTechno, initialSeed_);
	}

	void SongDirector::Reset(GenreId genre, uint32_t seed) noexcept {
		if (seed != 0u) {
			initialSeed_ = SanitizeSeed(seed);
		}
		rngState_ = initialSeed_;
		hasSelectedBreakdown_ = false;
		hasSelectedBreak_ = false;

		const GenrePack& pack = GetGenrePack(genre);
		state_ = SongDirectorState{};
		state_.genre = pack.id;
		state_.activeKey = pack.defaultKey;
		state_.songMode = SongMode::FreeFlightGroove;
		state_.arrangementPhase = ArrangementPhase::Verse;
		state_.groovePhaseBarsRemaining = 4u;
		state_.phraseLengthBars = 4u;
		state_.barInPhrase = 0u;
		recordedRiff_.Clear();
		RecomposeVariation(2u);
		RefreshArrangementState(2u);
	}

	void SongDirector::SetSeed(uint32_t seed) noexcept {
		initialSeed_ = SanitizeSeed(seed);
		rngState_ = initialSeed_;
	}

	void SongDirector::SetGenre(GenreId genre) noexcept {
		const GenrePack& pack = GetGenrePack(genre);
		state_ = SongDirectorState{};
		state_.genre = pack.id;
		state_.activeKey = pack.defaultKey;
		state_.songMode = SongMode::FreeFlightGroove;
		state_.arrangementPhase = ArrangementPhase::Verse;
		state_.groovePhaseBarsRemaining = 4u;
		state_.phraseLengthBars = 4u;
		state_.barInPhrase = 0u;
		hasSelectedBreakdown_ = false;
		hasSelectedBreak_ = false;
		recordedRiff_.Clear();
		RecomposeVariation(2u);
		RefreshArrangementState(2u);
	}

	void SongDirector::SetKey(Key key) noexcept {
		state_.activeKey = key;
	}

	void SongDirector::RefreshArrangementState(uint8_t energyHint) noexcept {
		state_.arrangementMix = ComputeMixForPhase(state_.arrangementPhase, state_.phaseBarIndex, energyHint);
	}

	void SongDirector::RefreshLockInBuildMix() noexcept {
		const BuildStageProfile& stage = ActiveBuildStageProfile();
		ArrangementMix mix{};
		if (state_.evolutionBridgeActive) {
			const float stepFrac = std::clamp(static_cast<float>(state_.buildStepsCommitted) / 2.0f, 0.0f, 1.0f);
			mix.drumsGain = std::max(0.90f, stage.drumsGain);
			mix.bassGain = std::max(0.86f, stage.bassGain);
			mix.chordGain = std::max(0.58f, stage.chordGain);
			mix.orchestraGain = std::max(0.55f, stage.orchestraGain);
			mix.leadGain = 0.22f + 0.52f * stepFrac;
			mix.filterBias = -0.08f + 0.24f * stepFrac;
		} else {
			mix.drumsGain = stage.drumsGain;
			mix.bassGain = stage.bassGain;
			mix.chordGain = stage.chordGain;
			mix.leadGain = stage.leadGain;
			mix.orchestraGain = stage.orchestraGain;
			mix.filterBias = stage.filterBias;
		}
		if (state_.lastBuildStyle == BuildLaneStyle::Complex) {
			mix.filterBias = std::clamp(mix.filterBias + 0.08f, -0.35f, 0.35f);
		} else if (state_.lastBuildStyle == BuildLaneStyle::ChordShift) {
			mix.chordGain = std::min(1.15f, mix.chordGain + 0.12f);
		}
		state_.arrangementMix = mix;
	}

	void SongDirector::EnterLockInBuild(bool evolveNewRiff) noexcept {
		state_.songMode = SongMode::LockInBuild;
		state_.buildStage = 0u;
		state_.evolutionBridgeActive = false;
		state_.buildTargetSteps = kInitialBuildSteps;
		state_.buildStepsCommitted = 0u;
		state_.lastBuildStyle = BuildLaneStyle::Straight;
		state_.buildUnlockPending = false;
		state_.buildDropJustUnlocked = false;
		state_.buildCallResponseActive = false;
		state_.buildCallResponseKind = 0u;
		state_.breakdownResolutionBar = false;
		state_.arrangementPhase = ArrangementPhase::Verse;
		state_.phaseBarIndex = 0u;
		state_.barInPhrase = 0u;
		state_.phraseLengthBars = 4u;
		state_.pendingTransition = PendingTransitionType::None;
		state_.pendingTransitionBarsRemaining = 0u;
		state_.transitionCueActive = false;
		state_.usingComposedVariation = false;
		state_.customRiffActive = false;
		state_.autoOctaveShift = 0;
		recordedRiff_.Clear();

		if (evolveNewRiff) {
			state_.drumIdx = PickDistinctIndex(state_.drumIdx, kDrumPoolCount);
			state_.bassIdx = PickDistinctIndex(state_.bassIdx, kBassPoolCount);
			state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
			state_.progIdx = PickDistinctIndex(state_.progIdx, kProgPoolCount);
		}
		RecomposeVariation(1u);
		RefreshLockInBuildMix();
	}

	void SongDirector::EnterEvolutionBridge() noexcept {
		state_.songMode = SongMode::LockInBuild;
		state_.evolutionBridgeActive = true;
		state_.buildStage = 3u;
		state_.buildTargetSteps = kEvolutionBridgeSteps;
		state_.buildStepsCommitted = 0u;
		state_.lastBuildStyle = BuildLaneStyle::Straight;
		state_.buildUnlockPending = false;
		state_.buildDropJustUnlocked = false;
		state_.buildCallResponseActive = false;
		state_.buildCallResponseKind = 0u;
		state_.breakdownResolutionBar = false;
		state_.arrangementPhase = ArrangementPhase::PreHook;
		state_.phaseBarIndex = 0u;
		state_.barInPhrase = 0u;
		state_.phraseLengthBars = 2u;
		state_.pendingTransition = PendingTransitionType::None;
		state_.pendingTransitionBarsRemaining = 0u;
		state_.transitionCueActive = false;
		state_.usingComposedVariation = false;
		state_.customRiffActive = false;
		state_.autoOctaveShift = 0;
		recordedRiff_.Clear();

		state_.drumIdx = PickDistinctIndex(state_.drumIdx, kDrumPoolCount);
		state_.bassIdx = PickDistinctIndex(state_.bassIdx, kBassPoolCount);
		state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
		state_.progIdx = PickDistinctIndex(state_.progIdx, kProgPoolCount);
		RecomposeVariation(2u);
		RefreshLockInBuildMix();
	}

	void SongDirector::CommitBuildGate(BuildLaneStyle style, bool laneSwitched) noexcept {
		if (state_.songMode != SongMode::LockInBuild) {
			EnterLockInBuild(false);
		}

		state_.lastBuildStyle = style;

		switch (style) {
		case BuildLaneStyle::Straight:
			state_.drumIdx = PickParityDistinctIndex(state_.drumIdx, kDrumPoolCount, false);
			state_.bassIdx = PickParityDistinctIndex(state_.bassIdx, kBassPoolCount, false);
			state_.autoOctaveShift = 0;
			break;

		case BuildLaneStyle::Complex:
			state_.drumIdx = PickParityDistinctIndex(state_.drumIdx, kDrumPoolCount, true);
			state_.bassIdx = PickParityDistinctIndex(state_.bassIdx, kBassPoolCount, true);
			state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
			break;

		case BuildLaneStyle::ChordShift: {
			state_.progIdx = PickDistinctIndex(state_.progIdx, kProgPoolCount);
			const Key defaultKey = ActivePack().defaultKey;
			if (state_.activeKey.scale == defaultKey.scale) {
				PivotRelativeMode();
			} else {
				ShiftKey(2);
				state_.activeKey.scale = defaultKey.scale;
			}
			break;
		}

		case BuildLaneStyle::LeadFlourish:
			state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
			state_.leadFillIdx = PickDistinctIndex(state_.leadFillIdx, kGenreFillCount);
			state_.autoOctaveShift = 1;
			RecomposeVariation(4u);
			break;
		}

		if (laneSwitched) {
			state_.buildCallResponseActive = true;
			state_.buildCallResponseKind = static_cast<uint8_t>((state_.buildCallResponseKind + 1u) % 3u);
			if (state_.buildCallResponseKind == 0u) {
				state_.autoOctaveShift = (state_.autoOctaveShift == 0) ? 1 : 0;
			} else if (state_.buildCallResponseKind == 2u) {
				QueueTurnaroundFill(true);
			}
		} else {
			state_.buildCallResponseActive = false;
		}

		++state_.buildStepsCommitted;
		if (state_.evolutionBridgeActive) {
			if (state_.buildStepsCommitted < state_.buildTargetSteps) {
				state_.buildStage = static_cast<uint8_t>(std::min<size_t>(kBuildStageCount - 1u, 3u + static_cast<size_t>(state_.buildStepsCommitted)));
			} else {
				state_.buildStage = static_cast<uint8_t>(kBuildStageCount - 1u);
				state_.buildUnlockPending = true;
				state_.pendingTransition = PendingTransitionType::UnlockToFreeFlight;
				state_.pendingTransitionBarsRemaining = 1u;
				state_.transitionCueActive = true;
			}
		} else {
			if (state_.buildStepsCommitted < state_.buildTargetSteps) {
				state_.buildStage = static_cast<uint8_t>(std::min<size_t>(kBuildStageCount - 1u, static_cast<size_t>(state_.buildStepsCommitted)));
			} else {
				state_.buildStage = static_cast<uint8_t>(kBuildStageCount - 1u);
				state_.buildUnlockPending = true;
				state_.pendingTransition = PendingTransitionType::UnlockToFreeFlight;
				state_.pendingTransitionBarsRemaining = 1u;
				state_.transitionCueActive = true;
			}
		}
		RefreshLockInBuildMix();
	}

	uint8_t SongDirector::TriggerUnisonBreak() noexcept {
		state_.signatureBreakIdx = static_cast<uint8_t>(kUnisonBreakIndex % kSignatureBreakCount);
		state_.pendingSignatureBreak = true;
		hasSelectedBreak_ = true;
		return state_.signatureBreakIdx;
	}

	bool SongDirector::ConsumeBuildDropImpact() noexcept {
		if (!state_.buildDropJustUnlocked) {
			return false;
		}
		state_.buildDropJustUnlocked = false;
		return true;
	}

	void SongDirector::EnterBreakdown() noexcept {
		state_.songMode = SongMode::Breakdown;
		state_.evolutionBridgeActive = false;
		state_.buildUnlockPending = false;
		state_.buildDropJustUnlocked = false;
		state_.buildCallResponseActive = false;
		state_.pendingTransition = PendingTransitionType::None;
		state_.pendingTransitionBarsRemaining = 0u;
		state_.transitionCueActive = false;
		state_.barInPhrase = 0u;
		state_.phraseLengthBars = 4u;
	}

	void SongDirector::SetRecordedRiff(const RecordedRiffPattern& riff) noexcept {
		recordedRiff_ = riff;
		state_.customRiffActive = recordedRiff_.HasCustomRhythm();
		RecomposeVariation(4u);
		if (state_.customRiffActive) {
			state_.usingComposedVariation = true;
		}
	}

	void SongDirector::ClearRecordedRiff() noexcept {
		recordedRiff_.Clear();
		state_.customRiffActive = false;
	}

	void SongDirector::RecomposeVariation(uint8_t energyHint) noexcept {
		const uint32_t varSeed = initialSeed_ ^
								 (static_cast<uint32_t>(state_.barCounter) * 0x9E3779B9u) ^
								 (static_cast<uint32_t>(state_.drumIdx) << 8) ^
								 (static_cast<uint32_t>(state_.bassIdx) << 16) ^
								 (static_cast<uint32_t>(state_.leadIdx) << 24);
		composed_ = TheoryComposer::ComposeVariation(
			state_.genre,
			state_.activeKey,
			ActivePack().progPool[state_.progIdx % kProgPoolCount],
			varSeed,
			energyHint,
			state_.customRiffActive ? &recordedRiff_ : nullptr);
	}

	void SongDirector::QueueTransition(PendingTransitionType type, uint8_t currentStepInBar, uint8_t param) noexcept {
		if (type == PendingTransitionType::None) {
			return;
		}
		state_.pendingTransition = type;
		state_.pendingTransitionParam = param;
		uint8_t barsLeft = 1u;
		if (type == PendingTransitionType::TrackEvolution) {
			const uint8_t phraseLen = std::max<uint8_t>(1u, state_.phraseLengthBars);
			const int diff = static_cast<int>(phraseLen) - static_cast<int>(state_.barInPhrase);
			barsLeft = static_cast<uint8_t>(std::max(1, diff));
			if (barsLeft == 1u && currentStepInBar > 8u) {
				barsLeft = 2u;
			}
		} else {
			barsLeft = (currentStepInBar > 8u) ? 2u : 1u;
		}
		state_.pendingTransitionBarsRemaining = barsLeft;
		state_.transitionCueActive = (barsLeft <= 1u);
	}

	void SongDirector::ExtendUnlockPickupIfLate(uint8_t currentStepInBar) noexcept {
		if (state_.buildUnlockPending && currentStepInBar > 8u) {
			state_.pendingTransition = PendingTransitionType::UnlockToFreeFlight;
			state_.pendingTransitionBarsRemaining = 2u;
			state_.transitionCueActive = false;
		}
	}

	PendingTransitionType SongDirector::ConsumeExecutedTransition(uint8_t& outParam) noexcept {
		if (state_.executedTransition == PendingTransitionType::None) {
			return PendingTransitionType::None;
		}
		const PendingTransitionType t = state_.executedTransition;
		outParam = state_.executedTransitionParam;
		state_.executedTransition = PendingTransitionType::None;
		state_.executedTransitionParam = 0u;
		return t;
	}

	void SongDirector::ExecutePendingTransitionInternal(PendingTransitionType type, uint8_t param, uint8_t energyHint) noexcept {
		state_.pendingTransition = PendingTransitionType::None;
		state_.pendingTransitionBarsRemaining = 0u;
		state_.pendingTransitionParam = 0u;
		state_.transitionCueActive = false;
		state_.barInPhrase = 0u;
		state_.executedTransition = type;
		state_.executedTransitionParam = param;

		switch (type) {
		case PendingTransitionType::UnlockToFreeFlight:
			state_.buildUnlockPending = false;
			state_.evolutionBridgeActive = false;
			state_.buildCallResponseActive = false;
			state_.songMode = SongMode::FreeFlightGroove;
			state_.phraseLengthBars = 4u;
			state_.buildDropJustUnlocked = true;
			state_.arrangementPhase = ArrangementPhase::Hook;
			state_.phaseBarIndex = 0u;
			state_.groovePhaseBarsRemaining = 4u;
			if (state_.customRiffActive) {
				RecomposeVariation(4u);
				state_.usingComposedVariation = true;
			}
			RefreshArrangementState(4u);
			break;

		case PendingTransitionType::TrackEvolution:
			EvolveTrack(energyHint);
			break;

		case PendingTransitionType::SignatureBreak:
			TriggerSignatureBreak();
			break;

		case PendingTransitionType::UnisonBreak:
			TriggerUnisonBreak();
			break;

		case PendingTransitionType::BreakdownStart:
			SelectNextBreakdown();
			EnterBreakdown();
			break;

		case PendingTransitionType::BreakdownExit:
			ReturnToVerseAfterBreakdown(energyHint);
			break;

		case PendingTransitionType::EnterEvolutionBridge:
			EnterEvolutionBridge();
			break;

		case PendingTransitionType::None:
		default:
			break;
		}
	}

	void SongDirector::OnBarStart([[maybe_unused]] uint32_t barNumber, bool inBreakdown, uint8_t energyHint) noexcept {
		++state_.barCounter;
		const uint8_t pLen = std::max<uint8_t>(1u, state_.phraseLengthBars);
		state_.barInPhrase = static_cast<uint8_t>((state_.barInPhrase + 1u) % pLen);

		if (state_.pendingTransition != PendingTransitionType::None && !inBreakdown) {
			if (state_.pendingTransitionBarsRemaining > 1u) {
				--state_.pendingTransitionBarsRemaining;
				if (state_.pendingTransitionBarsRemaining == 1u) {
					state_.transitionCueActive = true;
				}
				if (state_.songMode == SongMode::LockInBuild) {
					state_.buildCallResponseActive = false;
					RefreshLockInBuildMix();
				}
				return;
			}
			const PendingTransitionType t = state_.pendingTransition;
			const uint8_t param = state_.pendingTransitionParam;
			ExecutePendingTransitionInternal(t, param, energyHint);
			if (t == PendingTransitionType::UnlockToFreeFlight ||
				t == PendingTransitionType::BreakdownStart ||
				t == PendingTransitionType::BreakdownExit ||
				t == PendingTransitionType::EnterEvolutionBridge) {
				return;
			}
		}

		if (inBreakdown) {
			state_.songMode = SongMode::Breakdown;
			state_.evolutionBridgeActive = false;
			return;
		}

		if (state_.songMode == SongMode::LockInBuild) {
			if (state_.buildUnlockPending) {
				ExecutePendingTransitionInternal(PendingTransitionType::UnlockToFreeFlight, 0u, 4u);
				return;
			}
			state_.buildCallResponseActive = false;
			RefreshLockInBuildMix();
			if ((state_.barCounter & 1u) != 0u) {
				state_.arrangementMix.filterBias = std::clamp(state_.arrangementMix.filterBias + 0.03f, -0.35f, 0.35f);
			}
			return;
		}

		if (state_.songMode == SongMode::Breakdown) {
			ReturnToVerseAfterBreakdown(energyHint);
			return;
		}

		if (state_.breakdownResolutionBar) {
			state_.breakdownResolutionBar = false;
			state_.arrangementPhase = ArrangementPhase::Verse;
			state_.phaseBarIndex = 0u;
			RefreshArrangementState(energyHint);
			return;
		}

		// Organic non-rigid FreeFlightGroove phase transitions
		if (state_.groovePhaseBarsRemaining > 1u) {
			--state_.groovePhaseBarsRemaining;
			++state_.phaseBarIndex;
		} else {
			switch (state_.arrangementPhase) {
			case ArrangementPhase::Verse:
				state_.arrangementPhase = ArrangementPhase::PreHook;
				state_.groovePhaseBarsRemaining = static_cast<uint8_t>(1u + (NextRand() % 2u)); // 1..2 bars
				break;
			case ArrangementPhase::PreHook:
				state_.arrangementPhase = ArrangementPhase::Hook;
				state_.groovePhaseBarsRemaining = static_cast<uint8_t>(3u + (NextRand() % 3u)); // 3..5 bars
				break;
			case ArrangementPhase::Hook:
				state_.arrangementPhase = ArrangementPhase::StripBack;
				state_.groovePhaseBarsRemaining = static_cast<uint8_t>(1u + (NextRand() % 2u)); // 1..2 bars
				break;
			case ArrangementPhase::StripBack:
			default:
				state_.arrangementPhase = ArrangementPhase::Verse;
				state_.groovePhaseBarsRemaining = static_cast<uint8_t>(3u + (NextRand() % 3u)); // 3..5 bars
				if ((NextRand() & 1u) != 0u) {
					state_.drumIdx = PickDistinctIndex(state_.drumIdx, kDrumPoolCount);
				} else {
					state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
				}
				break;
			}
			state_.phaseBarIndex = 0u;
		}
		RefreshArrangementState(energyHint);

		if (state_.arrangementPhase == ArrangementPhase::PreHook &&
			state_.groovePhaseBarsRemaining == 1u &&
			!state_.pendingTurnaroundFill) {
			state_.fillIdx = PickDistinctIndex(state_.fillIdx, kGenreFillCount);
			state_.pendingTurnaroundFill = true;
			state_.melodicTurnaroundHint = true;
		}

		// Every 4 bars: subtle octave lift/drop variation so repeating riffs breathe naturally
		if ((state_.barCounter % 4u) == 0u) {
			state_.autoOctaveShift = (state_.autoOctaveShift == 0) ? 1 : 0;
		}

		// Every 8 bars: automatic 1-bar turnaround fill
		if ((state_.barCounter % 8u) == 0u) {
			if (!state_.pendingTurnaroundFill) {
				state_.fillIdx = PickDistinctIndex(state_.fillIdx, kGenreFillCount);
				state_.pendingTurnaroundFill = true;
				state_.melodicTurnaroundHint = ((state_.barCounter / 8u) & 1u) != 0u;
			}
		}
	}

	void SongDirector::EvolveTrack(uint8_t energyHint) noexcept {
		const uint8_t prevDrum = state_.drumIdx;
		const uint8_t prevBass = state_.bassIdx;
		const uint8_t prevLead = state_.leadIdx;
		const uint8_t prevProg = state_.progIdx;

		const uint32_t r = NextRand();
		const uint8_t pairSelect = static_cast<uint8_t>(r % 4u);
		const bool rotateTwo = (energyHint >= 2u) || ((r & 8u) != 0u);

		switch (pairSelect) {
		case 0u:
			state_.bassIdx = PickDistinctIndex(state_.bassIdx, kBassPoolCount);
			if (rotateTwo) {
				state_.progIdx = PickDistinctIndex(state_.progIdx, kProgPoolCount);
			}
			break;
		case 1u:
			state_.drumIdx = PickDistinctIndex(state_.drumIdx, kDrumPoolCount);
			if (rotateTwo) {
				state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
			}
			break;
		case 2u:
			state_.leadIdx = PickDistinctIndex(state_.leadIdx, kLeadPoolCount);
			if (rotateTwo) {
				state_.bassIdx = PickDistinctIndex(state_.bassIdx, kBassPoolCount);
			}
			break;
		case 3u:
		default:
			state_.progIdx = PickDistinctIndex(state_.progIdx, kProgPoolCount);
			if (rotateTwo) {
				state_.drumIdx = PickDistinctIndex(state_.drumIdx, kDrumPoolCount);
			}
			break;
		}

		// Guarantee the 4-tuple never repeats identically
		if (state_.drumIdx == prevDrum &&
			state_.bassIdx == prevBass &&
			state_.leadIdx == prevLead &&
			state_.progIdx == prevProg) {
			state_.bassIdx = PickDistinctIndex(prevBass, kBassPoolCount);
		}

		RecomposeVariation(energyHint);
		state_.usingComposedVariation = state_.customRiffActive || ((r & 1u) != 0u);
		state_.fillIdx = PickDistinctIndex(state_.fillIdx, kGenreFillCount);
		state_.pendingTurnaroundFill = true;
		state_.melodicTurnaroundHint = (energyHint >= 3u);
	}

	void SongDirector::ShiftKey(int semitoneDelta) noexcept {
		const int current = static_cast<int>(state_.activeKey.root) % 12;
		int next = (current + semitoneDelta) % 12;
		if (next < 0) {
			next += 12;
		}
		state_.activeKey.root = static_cast<PitchClass>(next);
	}

	void SongDirector::PivotRelativeMode() noexcept {
		switch (state_.activeKey.scale) {
		case ScaleType::NaturalMinor:
			ShiftKey(3);
			state_.activeKey.scale = ScaleType::Major;
			break;
		case ScaleType::Major:
			ShiftKey(-3);
			state_.activeKey.scale = ScaleType::NaturalMinor;
			break;
		case ScaleType::HarmonicMinor:
			ShiftKey(7);
			state_.activeKey.scale = ScaleType::PhrygianDominant;
			break;
		case ScaleType::PhrygianDominant:
			ShiftKey(-7);
			state_.activeKey.scale = ScaleType::HarmonicMinor;
			break;
		case ScaleType::Phrygian:
			state_.activeKey.scale = ScaleType::HarmonicMinor;
			break;
		default:
			state_.activeKey.scale = ScaleType::NaturalMinor;
			break;
		}
	}

	uint8_t SongDirector::SelectNextBreakdown() noexcept {
		if (!hasSelectedBreakdown_) {
			hasSelectedBreakdown_ = true;
			state_.breakdownIdx = 0u;
			return state_.breakdownIdx;
		}
		state_.breakdownIdx = PickDistinctIndex(state_.breakdownIdx, kBreakdownTemplateCount);
		return state_.breakdownIdx;
	}

	uint8_t SongDirector::TriggerSignatureBreak() noexcept {
		constexpr size_t kStandardBreakCount = (kSignatureBreakCount > 1u) ? (kSignatureBreakCount - 1u) : 1u;
		if (!hasSelectedBreak_) {
			hasSelectedBreak_ = true;
			state_.signatureBreakIdx = 0u;
		} else {
			state_.signatureBreakIdx = PickDistinctIndex(state_.signatureBreakIdx, kStandardBreakCount);
		}
		state_.pendingSignatureBreak = true;
		return state_.signatureBreakIdx;
	}

	bool SongDirector::ConsumeSignatureBreak(uint8_t& outBreakIdx) noexcept {
		if (!state_.pendingSignatureBreak) {
			return false;
		}
		state_.pendingSignatureBreak = false;
		outBreakIdx = state_.signatureBreakIdx;
		return true;
	}

	void SongDirector::ForceHookSurge() noexcept {
		state_.songMode = SongMode::FreeFlightGroove;
		state_.evolutionBridgeActive = false;
		state_.buildUnlockPending = false;
		state_.arrangementPhase = ArrangementPhase::Hook;
		state_.phaseBarIndex = 0u;
		state_.groovePhaseBarsRemaining = 4u;
		RefreshArrangementState(4u);
	}

	void SongDirector::QueueTurnaroundFill(bool melodicHint) noexcept {
		state_.fillIdx = PickDistinctIndex(state_.fillIdx, kGenreFillCount);
		state_.pendingTurnaroundFill = true;
		state_.melodicTurnaroundHint = melodicHint;
	}

	bool SongDirector::ConsumeTurnaroundFill(uint8_t& outFillIdx, bool& outMelodicHint) noexcept {
		if (!state_.pendingTurnaroundFill) {
			return false;
		}
		state_.pendingTurnaroundFill = false;
		outFillIdx = state_.fillIdx;
		outMelodicHint = state_.melodicTurnaroundHint;
		return true;
	}

	uint8_t SongDirector::SelectNextDrumFill() noexcept {
		state_.fillIdx = PickDistinctIndex(state_.fillIdx, kGenreFillCount);
		return state_.fillIdx;
	}

	uint8_t SongDirector::SelectNextBassFill() noexcept {
		state_.bassFillIdx = PickDistinctIndex(state_.bassFillIdx, kGenreFillCount);
		return state_.bassFillIdx;
	}

	uint8_t SongDirector::SelectNextLeadFill() noexcept {
		state_.leadFillIdx = PickDistinctIndex(state_.leadFillIdx, kGenreFillCount);
		return state_.leadFillIdx;
	}

	void SongDirector::ReturnToVerseAfterBreakdown(uint8_t energyHint) noexcept {
		state_.songMode = SongMode::FreeFlightGroove;
		state_.evolutionBridgeActive = false;
		state_.buildUnlockPending = false;
		state_.buildDropJustUnlocked = false;
		state_.buildCallResponseActive = false;
		state_.phraseLengthBars = 4u;
		state_.barInPhrase = 0u;
		state_.arrangementPhase = ArrangementPhase::Verse;
		state_.phaseBarIndex = 0u;
		state_.breakdownResolutionBar = true;
		state_.groovePhaseBarsRemaining = 3u;
		RecomposeVariation(energyHint);
		RefreshArrangementState(energyHint);
	}

	const GenrePack& SongDirector::ActivePack() const noexcept {
		return GetGenrePack(state_.genre);
	}

	const DrumKitPattern& SongDirector::ActiveDrums() const noexcept {
		if (state_.usingComposedVariation) {
			return composed_.drums;
		}
		return ActivePack().drumPool[state_.drumIdx % kDrumPoolCount];
	}

	const MelodicPattern& SongDirector::ActiveBass() const noexcept {
		if (state_.usingComposedVariation) {
			return composed_.bass;
		}
		return ActivePack().bassPool[state_.bassIdx % kBassPoolCount];
	}

	const MelodicPattern& SongDirector::ActiveLead() const noexcept {
		if (state_.usingComposedVariation) {
			return composed_.lead;
		}
		return ActivePack().leadPool[state_.leadIdx % kLeadPoolCount];
	}

	const ChordProgression& SongDirector::ActiveProgression() const noexcept {
		return ActivePack().progPool[state_.progIdx % kProgPoolCount];
	}

	const BreakdownTemplate& SongDirector::ActiveBreakdown() const noexcept {
		return ActivePack().Breakdown(state_.breakdownIdx);
	}

	const GenreFillPattern& SongDirector::ActiveFill() const noexcept {
		return ActivePack().fills[state_.fillIdx % kGenreFillCount];
	}

	const MelodicPattern& SongDirector::ActiveBassFill() const noexcept {
		return ActivePack().BassFill(state_.bassFillIdx);
	}

	const MelodicPattern& SongDirector::ActiveLeadFill() const noexcept {
		if (state_.usingComposedVariation || state_.lastBuildStyle == BuildLaneStyle::LeadFlourish) {
			return composed_.leadFlourish;
		}
		return ActivePack().LeadFill(state_.leadFillIdx);
	}

	const SignatureBreak& SongDirector::ActiveSignatureBreak() const noexcept {
		return ActivePack().Break(state_.signatureBreakIdx);
	}

	const BuildStageProfile& SongDirector::ActiveBuildStageProfile() const noexcept {
		return ActivePack().BuildStage(state_.buildStage);
	}

	uint32_t SongDirector::NextRand() noexcept {
		if (rngState_ == 0u) {
			rngState_ = 0x9E3779B9u;
		}
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = x;
		return x;
	}

	uint8_t SongDirector::PickDistinctIndex(uint8_t currentIdx, size_t poolCount) noexcept {
		if (poolCount <= 1u) {
			return 0u;
		}
		const uint8_t cur = static_cast<uint8_t>(currentIdx % poolCount);
		const uint8_t offset = static_cast<uint8_t>(1u + (NextRand() % static_cast<uint32_t>(poolCount - 1u)));
		return static_cast<uint8_t>((cur + offset) % poolCount);
	}

	uint8_t SongDirector::PickParityDistinctIndex(uint8_t currentIdx, size_t poolCount, bool wantOdd) noexcept {
		if (poolCount <= 1u) {
			return 0u;
		}
		const uint8_t targetParity = wantOdd ? 1u : 0u;
		const uint8_t cur = static_cast<uint8_t>(currentIdx % poolCount);
		const uint8_t start = static_cast<uint8_t>(NextRand() % static_cast<uint32_t>(poolCount));
		for (size_t i = 0u; i < poolCount; ++i) {
			const uint8_t cand = static_cast<uint8_t>((start + i) % poolCount);
			if (cand != cur && (cand & 1u) == targetParity) {
				return cand;
			}
		}
		return PickDistinctIndex(cur, poolCount);
	}

} // namespace music
