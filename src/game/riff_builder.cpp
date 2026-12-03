#include "game/riff_builder.h"

#include <algorithm>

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

	} // namespace

	void RiffBuilder::BeginBuild(music::GenreId genre, int totalWalls, bool isEvolutionBridge) noexcept {
		genre_ = genre;
		totalWalls_ = std::max(1, totalWalls);
		isEvolutionBridge_ = isEvolutionBridge;
		recordedGateCount_ = 0;
		recordedRiff_.Clear();
	}

	RiffWallPlan RiffBuilder::PlanWall(int wallNumber) const noexcept {
		const int wNum = std::clamp(wallNumber, 1, totalWalls_);
		const bool complexOnRight = (((wNum - 1) / 2) % 2) == 0;
		const bool isFinalBar = (wNum == totalWalls_);
		const bool isPreFinalBar = (wNum == totalWalls_ - 1);
		const bool isEarlySparse = (!isEvolutionBridge_ && wNum <= 2);

		RiffWallPlan plan{};
		plan.safeSlot = complexOnRight ? 0 : 2;
		plan.complexSlot = complexOnRight ? 2 : 0;

		if (isFinalBar) {
			// Final Buildup Bar always offers a blazing LeadFlourish lane alongside Straight & Complex
			plan.extraSlot = 1;
			plan.extraKind = BuildGateLaneKind::LeadFlourish;
			plan.hasLeadFlourishLane = true;
		} else if (!isEarlySparse && (wNum == 3 || (wNum % 2) == 0 || isEvolutionBridge_)) {
			plan.extraSlot = 1;
			plan.extraKind = BuildGateLaneKind::ChordShift;
		} else {
			plan.extraSlot = -1;
		}

		// Sub-gates only spawn between non-final walls
		if (wNum >= totalWalls_) {
			return plan;
		}

		auto addSub = [&](float frac, BuildWallKind kind, bool rightSide, uint8_t subIdx) noexcept {
			if (plan.subGateCount >= static_cast<int>(plan.subGates.size())) {
				return;
			}
			plan.subGates[static_cast<size_t>(plan.subGateCount++)] = RiffSubGateSpec{
				frac, kind, rightSide, subIdx, true
			};
		};

		if (isEarlySparse) {
			// Early Bars (Raining Blood / Sandstorm style): sparse, breathing isolated bursts
			if (wNum == 1) {
				if (genre_ == music::GenreId::GrooveMetal || genre_ == music::GenreId::SymphonicMetal) {
					// Isolated 3-note triplet burst on Complex side, wide space after
					addSub(0.28f, BuildWallKind::PartialComplexSub, complexOnRight, 1u);
					addSub(0.42f, BuildWallKind::PartialComplexSub, complexOnRight, 2u);
				} else {
					// Spaced single offbeat pulse
					addSub(0.50f, BuildWallKind::PartialSimpleSub, !complexOnRight, 1u);
				}
			} else {
				// Wall 2: gentle contrast between Simple half-bar pulse & isolated Complex triplet
				addSub(0.38f, BuildWallKind::PartialComplexSub, complexOnRight, 1u);
				addSub(0.66f, BuildWallKind::PartialSimpleSub, !complexOnRight, 1u);
			}
		} else if (isPreFinalBar) {
			// Pre-final buildup bar: driving groove + glowing Lead Flourish teaser sub-gate
			addSub(0.33f, BuildWallKind::PartialComplexSub, complexOnRight, 1u);
			addSub(0.50f, BuildWallKind::PartialSimpleSub, !complexOnRight, 1u);
			addSub(0.72f, BuildWallKind::PartialLeadFlourishSub, complexOnRight, 2u);
		} else {
			// Mid-bars: full driving polyrhythmic choices tailored to genre
			if (genre_ == music::GenreId::Dubstep) {
				addSub(0.35f, BuildWallKind::PartialComplexSub, complexOnRight, 1u);
				addSub(0.68f, BuildWallKind::PartialSimpleSub, !complexOnRight, 1u);
			} else {
				addSub(1.0f / 3.0f, BuildWallKind::PartialComplexSub, complexOnRight, 1u);
				addSub(0.50f, BuildWallKind::PartialSimpleSub, !complexOnRight, 1u);
				addSub(2.0f / 3.0f, BuildWallKind::PartialComplexSub, complexOnRight, 2u);
			}
		}

		return plan;
	}

	void RiffBuilder::RecordGateChoice(int wallNumber,
									   uint8_t subdivisionIndex,
									   BuildGateLaneKind kind,
									   bool onBeat) noexcept {
		const int wNum = std::clamp(wallNumber, 1, totalWalls_);
		const music::BuildLaneStyle style = ToBuildLaneStyle(kind);

		// Map wall/subdivision choices into a 16-step groove template weighted toward the player's latest buildup bars
		uint8_t baseStep = 0u;
		if (subdivisionIndex == 0u) {
			baseStep = static_cast<uint8_t>(((wNum - 1) * 4) % 16);
		} else if (kind == BuildGateLaneKind::Complex || kind == BuildGateLaneKind::LeadFlourish) {
			baseStep = static_cast<uint8_t>(((wNum - 1) * 4 + static_cast<int>(subdivisionIndex) * 3) % 16);
		} else {
			baseStep = static_cast<uint8_t>(((wNum - 1) * 4 + 2) % 16);
		}

		const bool accented = onBeat || (subdivisionIndex == 0u) || (kind == BuildGateLaneKind::LeadFlourish);
		recordedRiff_.RecordStep(baseStep, style, accented);

		// On final buildup bars or Complex/Flourish choices, mirror complementary groove accent so the 16-step riff locks tightly
		if (wNum >= std::max(1, totalWalls_ - 1)) {
			const uint8_t mirrorStep = static_cast<uint8_t>((baseStep + ((kind == BuildGateLaneKind::Complex) ? 6u : 8u)) % 16u);
			recordedRiff_.RecordStep(mirrorStep, style, kind == BuildGateLaneKind::LeadFlourish);
		}
		++recordedGateCount_;
	}

} // namespace game
