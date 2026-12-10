#pragma once

#include <array>
#include <cstdint>
#include <type_traits>

namespace audio {

	inline constexpr uint8_t kDjBusCount = 4u;

	enum class BreakdownSubPhase : uint8_t {
		None = 0,
		TensionRiser = 1,
		HeavyDrop = 2
	};

	enum class BusLoopState : uint8_t {
		Idle = 0,
		WaitingForBar = 1,
		CountIn = 2,
		Recording = 3,
		Playing = 4
	};

	// POD snapshot published from the real-time DJ audio thread to the main/render thread.
	struct DjTelemetry {
		float rmsEnergy = 0.0f;
		float bassEnergy = 0.0f;
		float midEnergy = 0.0f;
		float highEnergy = 0.0f;
		float kickPulse = 0.0f;
		float beatPhase = 0.0f;
		float sixteenthPhase = 0.0f;

		uint32_t currentBar = 0u;
		uint32_t absoluteBar = 0u;
		float barProgress01 = 0.0f;
		uint8_t barInPhrase = 0u;
		uint8_t totalBars = 64u;
		double bpm = 132.0;

		uint8_t sectionKind = 0u; // music::StageSectionKind cast to uint8_t
		BreakdownSubPhase breakdownSubPhase = BreakdownSubPhase::None;
		float breakdownProgress01 = 0.0f;
		bool breakdownMergeActive = false;
		bool liveFilterActive = false;
		bool fillArmed = false;
		uint8_t fillTargetBus = 0u;
		bool midBossDefeated = false;
		bool playing = true;
		uint8_t activeBus = 0u;
		uint32_t stageSeed = 1u;
		uint8_t keyRoot = 2u;  // PitchClass::D
		uint8_t keyScale = 3u; // ScaleType::Phrygian
		float nearMissDipEnv = 0.0f;
		bool autoMixEnabled = false;

		uint8_t activeLoopCountInBeat = 0u;      // 1..4 during CountIn, else 0
		float activeLoopRecProgress01 = 0.0f;    // 0.0..1.0 during 2-bar Recording
		uint32_t activeLoopRecordStartBar = 0u;  // Absolute bar index where 2-bar recording starts
		uint32_t activeLoopRecordEndBar = 0u;    // Absolute bar index where 2-bar recording ends (exclusive)

		std::array<float, kDjBusCount> busVolume{ 0.65f, 0.0f, 0.0f, 0.0f };
		std::array<float, kDjBusCount> busPeakGauge{ 0.0f, 0.0f, 0.0f, 0.0f };
		std::array<bool, kDjBusCount> busUnlocked{ true, false, false, false };
		std::array<bool, kDjBusCount> busCoolingDown{ false, false, false, false };
		std::array<bool, kDjBusCount> busWeaponOverheated{ false, false, false, false };
		std::array<bool, kDjBusCount> busFilterLatched{ false, false, false, false };
		std::array<bool, kDjBusCount> busAltActive{ false, false, false, false };
		std::array<bool, kDjBusCount> busLoopLocked{ false, false, false, false };
		std::array<BusLoopState, kDjBusCount> busLoopState{
			BusLoopState::Idle, BusLoopState::Idle, BusLoopState::Idle, BusLoopState::Idle
		};
		std::array<uint32_t, kDjBusCount> busHitCounter{ 0u, 0u, 0u, 0u };

		std::array<float, 256> waveform{};
		std::array<float, 32> spectrum{};
	};

	static_assert(std::is_trivially_copyable_v<DjTelemetry>,
				  "DjTelemetry must be trivially copyable");

} // namespace audio
