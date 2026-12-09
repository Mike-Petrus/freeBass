#pragma once

#include "music_core/chords.h"
#include "music_core/harmony_theory.h"
#include "music_core/motif_composer.h"
#include "music_core/pitch.h"
#include "music_core/timing_theory.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace music {

	inline constexpr size_t kMixerBusCount = 4;
	inline constexpr size_t kDefaultFxDeckSlots = 3;
	inline constexpr size_t kMaxStageSections = 8;
	inline constexpr size_t kMaxTransitionContours = 8;

	enum class MixerBusId : uint8_t {
		Bus0 = 0,
		Bus1 = 1,
		Bus2 = 2,
		Bus3 = 3
	};

	enum class InstrumentId : uint8_t {
		Kit909 = 0,
		Kit808,
		RumbleSub,
		RollingSubBass,
		Acid303,
		WarehouseStab,
		SawArp,
		DarkPad
	};

	enum class FxCardId : uint8_t {
		None = 0,
		LiveFilter,
		ArpMutator,
		QuantizedFill,
		Phaser,
		HeavyDistortion,
		PingPongDelay
	};

	enum class WeaponArchetype : uint8_t {
		AoEPulseRing = 0,
		RapidPinpointStream,
		PiercingBassBeam,
		WaveformZigZag
	};

	struct BusConfig {
		const char* displayName = "BUS";
		RegisterLane lane = RegisterLane::Chords;
		InstrumentId defaultInstrument = InstrumentId::WarehouseStab;
		InstrumentId altInstrument = InstrumentId::SawArp;
		WeaponArchetype weapon = WeaponArchetype::AoEPulseRing;
		uint8_t unlockBar = 0u;
	};

	struct StageMixerConfig {
		std::array<BusConfig, kMixerBusCount> buses{};
		std::array<FxCardId, kDefaultFxDeckSlots> defaultDeckSlots{};
	};

	enum class StageSectionKind : uint8_t {
		Intro = 0,
		GrooveBuild,
		MidBoss,
		BreakdownBonus,
		BreakdownFallback,
		PeakDrop,
		ApexBoss,
		Outro
	};

	struct StageSectionSpan {
		StageSectionKind kind = StageSectionKind::Intro;
		uint8_t startBar = 0u;
		uint8_t lengthBars = 8u;
		std::array<bool, kMixerBusCount> busActiveMask{ true, false, false, false };
		float targetEnergy01 = 0.5f;
		bool triggersBoss = false;
		bool unlocksVisualizerMerge = false;

		constexpr uint8_t EndBarExclusive() const noexcept {
			return static_cast<uint8_t>(startBar + lengthBars);
		}

		constexpr bool ContainsBar(uint8_t bar) const noexcept {
			return bar >= startBar && bar < EndBarExclusive();
		}
	};

	enum class TransitionContourKind : uint8_t {
		None = 0,
		PreBreakdownTaper,
		TensionCadenceBreath,
		PostBreakdownBridge
	};

	struct TransitionContour {
		uint8_t bar = 0u;
		TransitionContourKind kind = TransitionContourKind::None;
		bool appliesToBreakdownBonus = true;
		bool appliesToBreakdownFallback = true;
		float densityTaperStartBeat = 4.0f;
		float breathStartBeat = 4.0f;
		float breathEndBeat = 4.0f;
		float targetGainMul = 1.0f;
		float reverbSendBoost = 0.0f;
		float exitSmoothSeconds = 0.45f;
		bool triggerTurnaroundFill = false;
		bool triggerDownbeatImpactNextBar = false;
		Chord cadenceChord{};
	};

	struct StageBlueprint {
		// Locked Stage DNA
		const char* worldName = "WORLD 1: DARK TECHNO";
		const char* stageName = "STAGE 1: WAREHOUSE PULSE";
		double bpm = 132.0;
		TimeSignature meter{ 4u, 4u };
		uint8_t totalBars = 64u;
		StageMixerConfig mixer{};
		std::array<StageSectionSpan, kMaxStageSections> sections{};
		uint8_t sectionCount = 0u;

		// Seeded Per-Run Composition
		uint32_t seed = 1u;
		Key key{ PitchClass::D, ScaleType::Phrygian };
		std::array<Chord, 4> mainProgression{};
		std::array<Chord, 4> breakdownProgression{};
		FourBarPhrase kickRumblePattern{};
		FourBarPhrase hatsPercPattern{};
		FourBarPhrase hatsPercAltPattern{};
		FourBarPhrase bassMainPattern{};
		FourBarPhrase bassAcidAltPattern{};
		FourBarPhrase leadStabPattern{};
		FourBarPhrase leadArpAltPattern{};
		BarPattern bar4TransitionFill{};
		BarPattern breakdownPadPattern{};
		std::array<TransitionContour, kMaxTransitionContours> transitionContours{};
		uint8_t transitionContourCount = 0u;

		const StageSectionSpan* FindSectionAtBar(uint8_t bar,
												 bool midBossDefeated = true) const noexcept;
		const StageSectionSpan* FindSectionByKind(StageSectionKind kind) const noexcept;
		const TransitionContour* FindTransitionContourAtBar(uint8_t bar,
															  bool midBossDefeated = true) const noexcept;
		bool IsBusUnlockedAtBar(MixerBusId bus, uint8_t bar) const noexcept;
		bool ValidateTimelineContinuity() const noexcept;
	};

	static_assert(std::is_trivially_copyable_v<BusConfig>,
				  "BusConfig must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<StageMixerConfig>,
				  "StageMixerConfig must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<StageSectionSpan>,
				  "StageSectionSpan must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<TransitionContour>,
				  "TransitionContour must be trivially copyable");
	static_assert(std::is_trivially_copyable_v<StageBlueprint>,
				  "StageBlueprint must be trivially copyable");

	const char* StageSectionKindName(StageSectionKind kind) noexcept;
	const char* InstrumentName(InstrumentId id) noexcept;
	const char* FxCardName(FxCardId id) noexcept;
	const char* WeaponArchetypeName(WeaponArchetype weapon) noexcept;

} // namespace music
