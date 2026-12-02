#include "music_core/song_director.h"

namespace music {

	namespace {

		uint32_t SanitizeSeed(uint32_t seed) noexcept {
			return (seed == 0u) ? 0x9E3779B9u : seed;
		}

	} // namespace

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

		const GenrePack& pack = GetGenrePack(genre);
		state_ = SongDirectorState{};
		state_.genre = pack.id;
		state_.activeKey = pack.defaultKey;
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
		state_.autoOctaveShift = 0;
		state_.barCounter = 0u;
		state_.pendingTurnaroundFill = false;
		state_.melodicTurnaroundHint = false;
		hasSelectedBreakdown_ = false;
	}

	void SongDirector::SetKey(Key key) noexcept {
		state_.activeKey = key;
	}

	void SongDirector::OnBarStart([[maybe_unused]] uint32_t barNumber, bool inBreakdown) noexcept {
		++state_.barCounter;
		if (inBreakdown) {
			return;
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
