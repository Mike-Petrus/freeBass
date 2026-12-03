#include "game/riff_builder.h"

#include <algorithm>
#include <cmath>

namespace game {

	namespace {

		music::BuildLaneStyle ToBuildLaneStyle(BuildGateLaneKind kind) noexcept {
			switch (kind) {
			case BuildGateLaneKind::Complex: return music::BuildLaneStyle::Complex;
			case BuildGateLaneKind::ChordShift: return music::BuildLaneStyle::ChordShift;
			case BuildGateLaneKind::LeadFlourish: return music::BuildLaneStyle::LeadFlourish;
			case BuildGateLaneKind::Safe:
			default: return music::BuildLaneStyle::Straight;
			}
		}

		BuildWallKind SubWallKindForOption(const music::BuildGateOption& opt) noexcept {
			if (opt.role == music::GateGroupRole::LeadFlourish || opt.style == music::BuildLaneStyle::LeadFlourish) {
				return BuildWallKind::PartialLeadFlourishSub;
			}
			if (opt.style == music::BuildLaneStyle::Complex ||
				opt.role == music::GateGroupRole::ChugCluster ||
				opt.role == music::GateGroupRole::TripletGallop ||
				opt.role == music::GateGroupRole::ArpCluster ||
				opt.role == music::GateGroupRole::SyncopatedPulse ||
				opt.role == music::GateGroupRole::WobbleBurst) {
				return BuildWallKind::PartialComplexSub;
			}
			return BuildWallKind::PartialSimpleSub;
		}

	} // namespace

	void RiffBuilder::BeginBuild(music::GenreId genre, int totalWalls, bool isEvolutionBridge) noexcept {
		const music::GenrePack& pack = music::GetGenrePack(genre);
		BeginBuild(genre,
				   pack.defaultKey,
				   pack.Section(music::SongSection::MainGroove).progression,
				   totalWalls,
				   isEvolutionBridge,
				   0x52494646u + static_cast<uint32_t>(genre) * 977u);
	}

	void RiffBuilder::BeginBuild(music::GenreId genre,
								 music::Key key,
								 const music::ChordProgression& prog,
								 int totalWalls,
								 bool isEvolutionBridge,
								 uint32_t seed) noexcept {
		genre_ = genre;
		key_ = key;
		prog_ = prog;
		seed_ = (seed != 0u) ? seed : 0x52494646u;
		totalWalls_ = std::max(1, totalWalls);
		isEvolutionBridge_ = isEvolutionBridge;
		recordedGateCount_ = 0;
		recordedRiff_.Clear();
	}

	RiffWallPlan RiffBuilder::PlanWall(int wallNumber) const noexcept {
		const int wNum = std::clamp(wallNumber, 1, totalWalls_);
		const uint8_t barIdx = static_cast<uint8_t>(wNum - 1);
		const bool isFinalBar = (wNum == totalWalls_);
		const bool isEarlySparse = (!isEvolutionBridge_ && wNum <= 2);

		RiffWallPlan plan{};
		plan.barPlan = music::TheoryComposer::GenerateBuildBar(
			genre_,
			key_,
			prog_,
			barIdx,
			static_cast<uint8_t>(totalWalls_),
			seed_);

		const music::BuildGateOption& leftOpt = plan.barPlan.lanes[0];
		const music::BuildGateOption& rightOpt = plan.barPlan.lanes[1];
		const bool rightIsComplex = (rightOpt.style == music::BuildLaneStyle::Complex ||
									 rightOpt.style == music::BuildLaneStyle::LeadFlourish ||
									 rightOpt.noteCount > leftOpt.noteCount);

		plan.safeSlot = rightIsComplex ? 0 : 2;
		plan.complexSlot = rightIsComplex ? 2 : 0;

		const music::BuildGateOption& safeOpt = rightIsComplex ? leftOpt : rightOpt;
		const music::BuildGateOption& compOpt = rightIsComplex ? rightOpt : leftOpt;

		plan.safeRole = safeOpt.role;
		plan.safeMidiNote = safeOpt.notes[0].midiNote;
		plan.safeVelocity = safeOpt.notes[0].velocity;
		plan.safePalmMute = safeOpt.notes[0].palmMute;

		plan.complexRole = compOpt.role;
		plan.complexMidiNote = compOpt.notes[0].midiNote;
		plan.complexVelocity = compOpt.notes[0].velocity;
		plan.complexPalmMute = compOpt.notes[0].palmMute;

		if (isFinalBar) {
			plan.extraSlot = 1;
			plan.extraKind = BuildGateLaneKind::LeadFlourish;
			plan.hasLeadFlourishLane = true;
			plan.extraRole = music::GateGroupRole::LeadFlourish;
			const music::BuildGateOption& flOpt = (leftOpt.role == music::GateGroupRole::LeadFlourish) ? leftOpt : rightOpt;
			plan.extraMidiNote = flOpt.notes[0].midiNote;
			plan.extraVelocity = flOpt.notes[0].velocity;
			plan.extraPalmMute = false;
		} else if (!isEarlySparse && (wNum == 3 || (wNum % 2) == 0 || isEvolutionBridge_)) {
			plan.extraSlot = 1;
			plan.extraKind = BuildGateLaneKind::ChordShift;
			plan.extraRole = music::GateGroupRole::HeavyChord;
			plan.extraMidiNote = music::DegreeToMidi(key_, static_cast<int>(prog_.DegreeAt(barIdx)) + 4, 3);
			plan.extraVelocity = 114u;
			plan.extraPalmMute = false;
		} else {
			plan.extraSlot = -1;
		}

		// Sub-gates only spawn between non-final walls, matching BuildBarPlan's exact noteCount per lane
		if (wNum >= totalWalls_) {
			return plan;
		}

		const float beatsPerWall = isEvolutionBridge_ ? 4.0f : 5.0f;
		const float baseLeadInBeats = 0.65f;

		auto emitLane = [&](const music::BuildGateOption& opt, bool rightSide) noexcept {
			const uint8_t count = std::min<uint8_t>(opt.noteCount, static_cast<uint8_t>(opt.notes.size()));
			const BuildWallKind subKind = SubWallKindForOption(opt);
			for (uint8_t k = 0u; k < count; ++k) {
				if (plan.subGateCount >= static_cast<int>(plan.subGates.size())) {
					return;
				}
				const music::BuildGateNote& gn = opt.notes[k];
				const float frac = std::clamp((baseLeadInBeats + gn.beatOffset) / beatsPerWall, 0.14f, 0.88f);
				plan.subGates[static_cast<size_t>(plan.subGateCount++)] = RiffSubGateSpec{
					frac,
					gn.beatOffset,
					subKind,
					opt.role,
					opt.style,
					rightSide,
					static_cast<uint8_t>(k + 1u),
					k,
					count,
					gn.midiNote,
					gn.velocity,
					gn.palmMute,
					true
				};
			}
		};

		// Emit Left lane (0) and Right lane (1) in strict BuildBarPlan order
		emitLane(leftOpt, false);
		emitLane(rightOpt, true);
		return plan;
	}

	void RiffBuilder::RecordGateChoice(int wallNumber,
									   uint8_t subdivisionIndex,
									   BuildGateLaneKind kind,
									   bool onBeat) noexcept {
		const int wNum = std::clamp(wallNumber, 1, totalWalls_);
		const music::BuildLaneStyle style = ToBuildLaneStyle(kind);

		uint8_t baseStep = 0u;
		if (subdivisionIndex == 0u) {
			baseStep = static_cast<uint8_t>(((wNum - 1) * 4) % 16);
		} else if (kind == BuildGateLaneKind::Complex || kind == BuildGateLaneKind::LeadFlourish) {
			baseStep = static_cast<uint8_t>(((wNum - 1) * 4 + static_cast<int>(subdivisionIndex)) % 16);
		} else {
			baseStep = static_cast<uint8_t>(((wNum - 1) * 4 + 2) % 16);
		}

		const bool accented = onBeat || (subdivisionIndex == 0u) || (subdivisionIndex == 3u) || (kind == BuildGateLaneKind::LeadFlourish);
		recordedRiff_.RecordStep(baseStep, style, accented);

		if (subdivisionIndex == 0u && wNum >= std::max(1, totalWalls_ - 1)) {
			const uint8_t mirrorStep = static_cast<uint8_t>((baseStep + ((kind == BuildGateLaneKind::Complex) ? 6u : 8u)) % 16u);
			recordedRiff_.RecordStep(mirrorStep, style, kind == BuildGateLaneKind::LeadFlourish);
		}
		++recordedGateCount_;
	}

	void RiffBuilder::RecordGateNote(int wallNumber,
									 float beatOffset,
									 uint8_t midiNote,
									 BuildGateLaneKind kind,
									 bool palmMute,
									 bool onBeat) noexcept {
		const int wNum = std::clamp(wallNumber, 1, totalWalls_);
		const music::BuildLaneStyle style = ToBuildLaneStyle(kind);
		const int barStepBase = ((wNum - 1) * 4) % 16;
		const int sub16 = std::clamp(static_cast<int>(std::lround(std::max(0.0f, beatOffset) * 4.0f)), 0, 15);
		const uint8_t step16 = static_cast<uint8_t>((barStepBase + sub16) & 15);
		const bool accented = onBeat || !palmMute || (kind == BuildGateLaneKind::LeadFlourish);

		recordedRiff_.RecordNote(step16, midiNote, style, accented, palmMute);
		if (sub16 == 0 && wNum >= std::max(1, totalWalls_ - 1)) {
			const uint8_t mirrorStep = static_cast<uint8_t>((step16 + ((kind == BuildGateLaneKind::Complex) ? 6u : 8u)) & 15);
			recordedRiff_.RecordNote(mirrorStep, midiNote, style, kind == BuildGateLaneKind::LeadFlourish, palmMute);
		}
		++recordedGateCount_;
	}

} // namespace game
