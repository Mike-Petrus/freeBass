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
		RefreshArrangementState(2u);
	}

	void SongDirector::SetSeed(uint32_t seed) noexcept {
		initialSeed_ = SanitizeSeed(seed);
		rngState_ = initialSeed_;
	}

	void SongDirector::SetGenre(GenreId genre) noexcept {
		const GenrePack& pack = GetGenrePack(genre);
		state_.genre = pack.id;
		state_.activeKey = pack.defaultKey;
		state_.drumIdx = 0u;
		state_.bassIdx = 0u;
		state_.leadIdx = 0u;
		state_.progIdx = 0u;
		state_.breakdownIdx = 0u;
		state_.fillIdx = 0u;
		state_.bassFillIdx = 0u;
		state_.leadFillIdx = 0u;
		state_.signatureBreakIdx = 0u;
		state_.autoOctaveShift = 0;
		state_.barCounter = 0u;
		state_.arcBarCounter = 0u;
		state_.pendingTurnaroundFill = false;
		state_.melodicTurnaroundHint = false;
		state_.pendingSignatureBreak = false;
		hasSelectedBreakdown_ = false;
		hasSelectedBreak_ = false;
		RefreshArrangementState(2u);
	}

	void SongDirector::SetKey(Key key) noexcept {
		state_.activeKey = key;
	}

	void SongDirector::RefreshArrangementState(uint8_t energyHint) noexcept {
		const uint8_t arcStep = static_cast<uint8_t>(state_.arcBarCounter % 12u);
		if (arcStep < 4u) {
			state_.arrangementPhase = ArrangementPhase::Verse;
			state_.phaseBarIndex = arcStep;
		} else if (arcStep < 6u) {
			state_.arrangementPhase = ArrangementPhase::PreHook;
			state_.phaseBarIndex = static_cast<uint8_t>(arcStep - 4u);
		} else if (arcStep < 10u) {
			state_.arrangementPhase = ArrangementPhase::Hook;
			state_.phaseBarIndex = static_cast<uint8_t>(arcStep - 6u);
		} else {
			state_.arrangementPhase = ArrangementPhase::StripBack;
			state_.phaseBarIndex = static_cast<uint8_t>(arcStep - 10u);
		}
		state_.arrangementMix = ComputeMixForPhase(state_.arrangementPhase, state_.phaseBarIndex, energyHint);
	}

	void SongDirector::OnBarStart([[maybe_unused]] uint32_t barNumber, bool inBreakdown, uint8_t energyHint) noexcept {
		++state_.barCounter;
		if (inBreakdown) {
			return;
		}

		// Advance 12-bar organic arrangement arc (4 Verse -> 2 PreHook -> 4 Hook -> 2 StripBack)
		state_.arcBarCounter = static_cast<uint8_t>((state_.arcBarCounter + 1u) % 12u);
		RefreshArrangementState(energyHint);

		// Entering Hook from PreHook: subtly refresh lead/drum energy when on bar 6
		if (state_.arrangementPhase == ArrangementPhase::PreHook && state_.phaseBarIndex == 1u && !state_.pendingTurnaroundFill) {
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
		if (!hasSelectedBreak_) {
			hasSelectedBreak_ = true;
			state_.signatureBreakIdx = 0u;
		} else {
			state_.signatureBreakIdx = PickDistinctIndex(state_.signatureBreakIdx, kSignatureBreakCount);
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
		state_.arcBarCounter = 6u; // Start of 4-bar Hook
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
		state_.arcBarCounter = 0u;
		RefreshArrangementState(energyHint);
	}

	const GenrePack& SongDirector::ActivePack() const noexcept {
		return GetGenrePack(state_.genre);
	}

	const DrumKitPattern& SongDirector::ActiveDrums() const noexcept {
		return ActivePack().drumPool[state_.drumIdx % kDrumPoolCount];
	}

	const MelodicPattern& SongDirector::ActiveBass() const noexcept {
		return ActivePack().bassPool[state_.bassIdx % kBassPoolCount];
	}

	const MelodicPattern& SongDirector::ActiveLead() const noexcept {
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
		return ActivePack().LeadFill(state_.leadFillIdx);
	}

	const SignatureBreak& SongDirector::ActiveSignatureBreak() const noexcept {
		return ActivePack().Break(state_.signatureBreakIdx);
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

} // namespace music
