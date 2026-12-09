#include "music_core/stage_blueprint.h"

namespace music {

	const StageSectionSpan* StageBlueprint::FindSectionAtBar(uint8_t bar,
															 bool midBossDefeated) const noexcept {
		if (bar >= totalBars) {
			return nullptr;
		}
		const uint8_t count = (sectionCount > kMaxStageSections)
			? static_cast<uint8_t>(kMaxStageSections)
			: sectionCount;

		for (uint8_t i = 0u; i < count; ++i) {
			const StageSectionSpan& span = sections[i];
			if (!span.ContainsBar(bar)) {
				continue;
			}
			if (span.kind == StageSectionKind::BreakdownBonus && !midBossDefeated) {
				continue;
			}
			if (span.kind == StageSectionKind::BreakdownFallback && midBossDefeated) {
				continue;
			}
			return &span;
		}
		return nullptr;
	}

	const StageSectionSpan* StageBlueprint::FindSectionByKind(StageSectionKind kind) const noexcept {
		const uint8_t count = (sectionCount > kMaxStageSections)
			? static_cast<uint8_t>(kMaxStageSections)
			: sectionCount;

		for (uint8_t i = 0u; i < count; ++i) {
			if (sections[i].kind == kind) {
				return &sections[i];
			}
		}
		return nullptr;
	}

	const TransitionContour* StageBlueprint::FindTransitionContourAtBar(uint8_t bar,
																		  bool midBossDefeated) const noexcept {
		const uint8_t count = (transitionContourCount > kMaxTransitionContours)
			? static_cast<uint8_t>(kMaxTransitionContours)
			: transitionContourCount;

		for (uint8_t i = 0u; i < count; ++i) {
			const TransitionContour& contour = transitionContours[i];
			if (contour.bar != bar) {
				continue;
			}
			const bool applies = midBossDefeated
				? contour.appliesToBreakdownBonus
				: contour.appliesToBreakdownFallback;
			if (applies) {
				return &contour;
			}
		}
		return nullptr;
	}

	bool StageBlueprint::IsBusUnlockedAtBar(MixerBusId bus, uint8_t bar) const noexcept {
		const size_t idx = static_cast<size_t>(bus);
		if (idx >= kMixerBusCount) {
			return false;
		}
		return bar >= mixer.buses[idx].unlockBar;
	}

	bool StageBlueprint::ValidateTimelineContinuity() const noexcept {
		if (totalBars == 0u || sectionCount == 0u || sectionCount > kMaxStageSections) {
			return false;
		}

		for (uint8_t i = 0u; i < sectionCount; ++i) {
			const StageSectionSpan& span = sections[i];
			if (span.lengthBars == 0u) {
				return false;
			}
			const uint16_t endBar = static_cast<uint16_t>(span.startBar) + static_cast<uint16_t>(span.lengthBars);
			if (endBar > static_cast<uint16_t>(totalBars)) {
				return false;
			}
		}

		for (uint8_t bar = 0u; bar < totalBars; ++bar) {
			if (FindSectionAtBar(bar, true) == nullptr) {
				return false;
			}
			if (FindSectionAtBar(bar, false) == nullptr) {
				return false;
			}
		}

		return true;
	}

	const char* StageSectionKindName(StageSectionKind kind) noexcept {
		switch (kind) {
		case StageSectionKind::Intro: return "INTRO";
		case StageSectionKind::GrooveBuild: return "GROOVE BUILD";
		case StageSectionKind::MidBoss: return "MID-BOSS";
		case StageSectionKind::BreakdownBonus: return "BREAKDOWN BONUS";
		case StageSectionKind::BreakdownFallback: return "BREAKDOWN FALLBACK";
		case StageSectionKind::PeakDrop: return "PEAK DROP";
		case StageSectionKind::ApexBoss: return "APEX BOSS";
		case StageSectionKind::Outro: return "OUTRO";
		}
		return "UNKNOWN";
	}

	const char* InstrumentName(InstrumentId id) noexcept {
		switch (id) {
		case InstrumentId::Kit909: return "909 KIT";
		case InstrumentId::Kit808: return "808 KIT";
		case InstrumentId::RumbleSub: return "RUMBLE SUB";
		case InstrumentId::RollingSubBass: return "ROLLING SUB";
		case InstrumentId::Acid303: return "ACID 303";
		case InstrumentId::WarehouseStab: return "WAREHOUSE STAB";
		case InstrumentId::SawArp: return "SAW ARP";
		case InstrumentId::DarkPad: return "DARK PAD";
		}
		return "UNKNOWN";
	}

	const char* FxCardName(FxCardId id) noexcept {
		switch (id) {
		case FxCardId::None: return "NONE";
		case FxCardId::LiveFilter: return "LIVE FILTER";
		case FxCardId::ArpMutator: return "ARP MUTATOR";
		case FxCardId::QuantizedFill: return "QUANTIZED FILL";
		case FxCardId::Phaser: return "PHASER";
		case FxCardId::HeavyDistortion: return "HEAVY DISTORTION";
		case FxCardId::PingPongDelay: return "PING-PONG DELAY";
		}
		return "UNKNOWN";
	}

	const char* WeaponArchetypeName(WeaponArchetype weapon) noexcept {
		switch (weapon) {
		case WeaponArchetype::AoEPulseRing: return "AOE PULSE RING";
		case WeaponArchetype::RapidPinpointStream: return "RAPID PINPOINT STREAM";
		case WeaponArchetype::PiercingBassBeam: return "PIERCING BASS BEAM";
		case WeaponArchetype::WaveformZigZag: return "WAVEFORM ZIG-ZAG";
		}
		return "UNKNOWN";
	}

} // namespace music
