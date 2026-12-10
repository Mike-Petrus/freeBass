#pragma once

#include "audio_engine/dj_telemetry.h"
#include "audio_engine/edm_synth.h"
#include "audio_engine/fft.h"
#include "audio_engine/sample_bank.h"
#include "audio_engine/spsc_queue.h"
#include "audio_engine/telemetry.h"
#include "music_core/clock.h"
#include "music_core/dark_techno_stage.h"
#include "music_core/stage_blueprint.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string_view>

struct SDL_AudioStream;

namespace audio {

	// 4-Bus Ship-as-Mixer real-time EDM audio engine driving music::StageBlueprint.
	// Completely decoupled from TinySoundFont and legacy metal code.
	class DjAudioEngine {
	public:
		static constexpr uint32_t kSampleRate = kTargetSampleRate;
		static constexpr int kChannels = 2;
		static constexpr uint32_t kRenderChunkFrames = 256;
		static constexpr float kDriveZoneThreshold = 0.75f;
		static constexpr float kOverheatCoolThreshold = 0.65f;
		static constexpr float kOverheatCoolBars = 2.0f;
		static constexpr float kDefaultBusVolume = 0.65f;
		static constexpr size_t kLoopStepsPerBus = 32u; // 2 bars x 16 sixteenths

		DjAudioEngine() = default;
		~DjAudioEngine();

		DjAudioEngine(const DjAudioEngine&) = delete;
		DjAudioEngine& operator=(const DjAudioEngine&) = delete;

		// Initializes SampleBank from disk on the main thread and opens the SDL3 audio stream.
		bool Init(uint32_t seed = 1u);

		// Initializes deterministically without opening an SDL audio device (for unit tests).
		void InitOffline(uint32_t seed = 1u, bool loadDefaultSamples = true);

		void Shutdown();

		bool IsAudioReady() const noexcept { return audioReady_; }

		// Lock-free commands pushed from main/game thread to audio thread.
		void SetPlaying(bool playing) noexcept;
		void SetActiveBus(uint8_t busIdx) noexcept;
		void SetBusVolume(uint8_t busIdx, float vol01) noexcept;
		void NudgeActiveBusVolume(float delta) noexcept;
		void ToggleActiveBusFilter() noexcept;
		void SetActiveBusPerfPadHeld(bool held) noexcept;
		void PressActiveBusLooper() noexcept;
		void ArmQuantizedFillForActiveBus() noexcept;
		void NotifyMidBossDefeated() noexcept;
		void TriggerBonusPickup(uint8_t tier) noexcept;
		void UnlockAllBuses() noexcept;
		void StartNewStage(uint32_t seed) noexcept;
		void CycleSample(SampleCategory cat, int delta) noexcept;
		void TriggerNearMissFilterDip(float intensity01 = 0.85f) noexcept;
		void SetAutoMixTargets(float bus0, float bus1, float bus2, float bus3, float masterEnergy01) noexcept;
		void SetAutoMixEnabled(bool enabled) noexcept;

		// Wait-free telemetry read (main/render thread).
		DjTelemetry ReadTelemetry() const noexcept;

		// Main-thread accessors for loaded sample UI display.
		std::string_view GetActiveSampleName(SampleCategory cat) const noexcept;
		size_t GetCategorySampleCount(SampleCategory cat) const noexcept;
		const music::StageBlueprint& CurrentBlueprint() const noexcept { return mainBlueprint_; }
		const SampleBank& Samples() const noexcept { return sampleBank_; }

		// Audio-thread / offline deterministic chunk rendering (zero allocations, zero locks).
		void RenderChunk(float* outInterleavedStereo, uint32_t frameCount) noexcept;

	private:
		enum class DjCommandType : uint8_t {
			SetPlaying = 0,
			SetActiveBus,
			SetBusVolume,
			NudgeActiveBusVolume,
			ToggleActiveBusFilter,
			SetActiveBusPerfPadHeld,
			PressActiveBusLooper,
			ArmQuantizedFillForActiveBus,
			NotifyMidBossDefeated,
			TriggerBonusPickup,
			UnlockAllBuses,
			StartNewStage,
			SetSampleIndex,
			TriggerNearMissFilterDip,
			SetAutoMixTargets,
			SetAutoMixEnabled
		};

		struct DjCommand {
			DjCommandType type = DjCommandType::SetPlaying;
			uint8_t busIdx = 0u;
			uint8_t category = 0u;
			bool flag = false;
			float floatValue = 0.0f;
			uint32_t u32Value = 0u;
			std::array<float, kDjBusCount> busTargets{};
		};

		void InitSequencerState(uint32_t seed) noexcept;
		void ProcessCommands() noexcept;
		void OnSixteenthStepBoundary(uint8_t stepInBar) noexcept;
		void UpdateBreakdownSubPhase() noexcept;
		void HandleBarDownbeat(uint32_t absoluteBar) noexcept;
		void TriggerEventsInBeatWindow(float beatStart, float beatEnd, bool inclusiveStart) noexcept;
		void UpdatePeakAndCooldown(float barsElapsed) noexcept;
		void PublishTelemetry(float blockSumSq, uint32_t frameCount) noexcept;

		SampleBank sampleBank_{};
		EdmSynth edmSynth_{ kSampleRate };
		SDL_AudioStream* stream_ = nullptr;
		bool audioReady_ = false;

		SpscQueue<DjCommand, 128> commandQueue_{};
		TripleBuffer<DjTelemetry> telemetryBuffer_{};

		// Main-thread mirror for immediate HUD queries
		music::StageBlueprint mainBlueprint_{};
		std::array<std::atomic<size_t>, kSampleCategoryCount> mainSampleIndices_{};

		// Audio-thread sequencer & mixer state
		music::StageBlueprint blueprint_{};
		music::BpmClock clock_{ static_cast<double>(kSampleRate), 132.0 };
		bool playing_ = true;
		bool midBossDefeated_ = false;
		bool manualUnlockAll_ = false;
		bool fillArmed_ = false;
		uint8_t fillTargetBus_ = 0u;
		uint8_t activeFillBus_ = 0u;
		bool fillActiveThisBar_ = false;
		bool riserTriggeredThisFill_ = false;

		uint32_t currentAbsBar_ = 0u;
		uint8_t barMod_ = 0u;
		uint8_t barInPhrase_ = 0u;
		uint8_t activeBus_ = 0u;
		music::StageSectionKind activeSectionKind_ = music::StageSectionKind::Intro;
		BreakdownSubPhase breakdownSubPhase_ = BreakdownSubPhase::None;
		float breakdownProgress01_ = 0.0f;
		bool breakdownMergeActive_ = false;

		double barBeatCursor_ = 0.0;

		std::array<float, kDjBusCount> busVolume_{ kDefaultBusVolume, 0.0f, 0.0f, 0.0f };
		std::array<float, kDjBusCount> busPeakGauge_{ 0.0f, 0.0f, 0.0f, 0.0f };
		std::array<bool, kDjBusCount> busUnlocked_{ true, false, false, false };
		std::array<bool, kDjBusCount> busWeaponOverheated_{ false, false, false, false };
		std::array<bool, kDjBusCount> peakTransitionArmed_{ false, false, false, false };
		std::array<bool, kDjBusCount> busFilterLatched_{ false, false, false, false };
		std::array<bool, kDjBusCount> busPerfPadHeld_{ false, false, false, false };
		std::array<bool, kDjBusCount> busAltActive_{ false, false, false, false };
		std::array<BusLoopState, kDjBusCount> busLoopState_{
			BusLoopState::Idle, BusLoopState::Idle, BusLoopState::Idle, BusLoopState::Idle
		};
		std::array<std::array<bool, kLoopStepsPerBus>, kDjBusCount> recordedPerfSteps_{};
		std::array<uint32_t, kDjBusCount> busLoopRecordStartBar_{ 0u, 0u, 0u, 0u };
		std::array<uint8_t, kDjBusCount> busLoopRecStep_{ 0u, 0u, 0u, 0u };
		std::array<uint8_t, kDjBusCount> busLoopPlayStep_{ 0u, 0u, 0u, 0u };
		uint8_t lastSixteenthInBar_ = 255u;
		bool breathCutTriggeredThisBar_ = false;
		const music::TransitionContour* activeContour_ = nullptr;
		std::array<uint32_t, kDjBusCount> busHitCounter_{ 0u, 0u, 0u, 0u };
		std::array<uint32_t, kDjBusCount> grooveShiftCount_{ 0u, 0u, 0u, 0u };

		// v3.0 Action-Score Auto-Mix state
		bool autoMixEnabled_ = false;
		std::array<float, kDjBusCount> autoMixTargetVol_{ 0.72f, 0.56f, 0.24f, 0.28f };
		float autoMixTargetEnergy_ = 0.35f;
		float autoMixEnergySmooth_ = 0.35f;

		// Telemetry DSP analysis state
		Fft256 fft_{};
		std::array<float, 256> waveformRing_{};
		size_t waveformWritePos_ = 0u;
		std::array<float, 32> smoothedSpectrum_{};
		float bassLpfState_ = 0.0f;
		float midLpfState_ = 0.0f;
		float smoothedRms_ = 0.0f;
		float smoothedBass_ = 0.0f;
		float smoothedMid_ = 0.0f;
		float smoothedHigh_ = 0.0f;
	};

} // namespace audio
