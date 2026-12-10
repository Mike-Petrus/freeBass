#pragma once

#include "audio_engine/dj_telemetry.h"
#include "audio_engine/sample_bank.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace audio {

	// Allocation-free (during audio processing) stereo EDM synthesizer & studio FX core.
	// Completely decoupled from TinySoundFont and legacy metal guitar code.
	// Large fixed-size FX buffers are allocated once in the constructor via unique_ptr.
	class EdmSynth {
	public:
		static constexpr size_t kMaxOneShotVoices = 16;
		static constexpr size_t kMaxSynthVoices = 10;
		static constexpr size_t kBusCount = 4;

		explicit EdmSynth(uint32_t sampleRate = kTargetSampleRate);
		~EdmSynth();

		EdmSynth(const EdmSynth&) = delete;
		EdmSynth& operator=(const EdmSynth&) = delete;
		EdmSynth(EdmSynth&&) = delete;
		EdmSynth& operator=(EdmSynth&&) = delete;

		void Reset() noexcept;

		void SetSampleBank(const SampleBank* bank) noexcept { sampleBank_ = bank; }
		void SetActiveSampleIndex(SampleCategory cat, size_t index) noexcept;
		size_t ActiveSampleIndex(SampleCategory cat) const noexcept;

		void SetBpm(double bpm) noexcept;
		void SetBusStates(const std::array<float, kBusCount>& busVolumes,
						  const std::array<bool, kBusCount>& busUnlocked,
						  const std::array<bool, kBusCount>& busCoolingDown,
						  const std::array<bool, kBusCount>& busAltActive,
						  uint8_t activeBus) noexcept;
		void SetBreakdownState(bool isBreakdown,
							   bool isVisualizerMerge,
							   BreakdownSubPhase subPhase = BreakdownSubPhase::None,
							   float subPhaseProgress01 = 0.0f) noexcept;
		void SetTransitionEnvelope(float arrangementGainMul,
								   float reverbSendBoost,
								   float smoothSeconds) noexcept;
		void FadeOutRisers(float fadeSeconds = 0.06f) noexcept;
		void SetLiveFilterHeld(bool held) noexcept;
		void SetBusFilterLatched(const std::array<bool, kBusCount>& latched) noexcept;
		void TriggerBassPitchDive(uint8_t startMidi, uint8_t endMidi, float velocity01, float durationSec) noexcept;
		void SetSynthFillSweep(float sweep01) noexcept;
		void TriggerNearMissFilterDip(float intensity01) noexcept;
		void SetAutoMixState(bool enabled, float masterEnergy01) noexcept;

		// Triggers a drum or FX one-shot (falls back to native DSP if SampleCategory is empty).
		void TriggerOneShot(SampleCategory cat,
							float velocity01,
							uint8_t busIdx,
							float pitchRatio = 1.0f,
							float reverbSend = 0.0f,
							float delaySend = 0.0f) noexcept;

		// Triggers monophonic Bus 2 Rolling Sub / Acid 303 voice.
		void TriggerBassNote(uint8_t midiNote,
							 float velocity01,
							 float gateSeconds,
							 bool accent,
							 bool slide,
							 bool acidMode) noexcept;

		// Triggers polyphonic Bus 3 Warehouse Stab / Pad / Saw Arp voice.
		void TriggerSynthNote(uint8_t midiNote,
							  float velocity01,
							  float gateSeconds,
							  bool accent,
							  bool isArp,
							  bool isPad) noexcept;

		// Renders frameCount interleaved stereo frames into outInterleavedStereo (zero allocations).
		void ProcessStereo(float* outInterleavedStereo, uint32_t frameCount) noexcept;

		float KickPulse() const noexcept { return kickPulse_; }
		float LiveFilterCutoffHz() const noexcept { return djHpfCutoffHz_; }
		bool LiveFilterActive() const noexcept { return liveFilterHeld_ || djHpfSweep01_ > 0.02f; }
		float NearMissDipEnv() const noexcept { return nearMissDipEnv_; }

	private:
		struct SvfFilter {
			float ic1eq = 0.0f;
			float ic2eq = 0.0f;

			void Reset() noexcept {
				ic1eq = 0.0f;
				ic2eq = 0.0f;
			}

			void Process(float input,
						 float cutoffHz,
						 float q,
						 float sampleRate,
						 float& outLp,
						 float& outBp,
						 float& outHp) noexcept;
		};

		struct OneShotVoice {
			bool active = false;
			bool useSample = false;
			SampleCategory category = SampleCategory::Kick;
			SampleView view{};
			double readPos = 0.0;
			double rateRatio = 1.0;
			float gain = 0.0f;
			uint8_t busIdx = 0u;
			float reverbSend = 0.0f;
			float delaySend = 0.0f;
			float ageSec = 0.0f;
			float durationSec = 0.5f;
			double phaseA = 0.0;
			double phaseB = 0.0;
			SvfFilter filter{};
			bool fadingOut = false;
			uint16_t fadeRemaining = 0u;
			uint16_t fadeTotal = 64u;
		};

		struct BassVoice {
			bool active = false;
			bool gateOpen = false;
			bool acidMode = false;
			bool accent = false;
			float currentFreqHz = 55.0f;
			float targetFreqHz = 55.0f;
			float glideTimeSec = 0.022f;
			double subPhase = 0.0;
			double bassPhase = 0.0;
			float ampEnv = 0.0f;
			float filterEnv = 0.0f;
			float gateRemainingSec = 0.0f;
			float velocity = 0.8f;
			SvfFilter svf{};

			void Reset() noexcept {
				active = false;
				gateOpen = false;
				acidMode = false;
				accent = false;
				currentFreqHz = 55.0f;
				targetFreqHz = 55.0f;
				glideTimeSec = 0.022f;
				subPhase = 0.0;
				bassPhase = 0.0;
				ampEnv = 0.0f;
				filterEnv = 0.0f;
				gateRemainingSec = 0.0f;
				velocity = 0.8f;
				svf.Reset();
			}
		};

		struct PolySynthVoice {
			bool active = false;
			bool gateOpen = false;
			bool isArp = false;
			bool isPad = false;
			bool accent = false;
			float freqHz = 220.0f;
			double phaseA = 0.0;
			double phaseB = 0.0;
			float ampEnv = 0.0f;
			float filterEnv = 0.0f;
			float gateRemainingSec = 0.0f;
			float velocity = 0.8f;
			uint32_t ageSamples = 0u;
			SvfFilter svfL{};
			SvfFilter svfR{};

			void Reset() noexcept {
				active = false;
				gateOpen = false;
				isArp = false;
				isPad = false;
				accent = false;
				freqHz = 220.0f;
				phaseA = 0.0;
				phaseB = 0.0;
				ampEnv = 0.0f;
				filterEnv = 0.0f;
				gateRemainingSec = 0.0f;
				velocity = 0.8f;
				ageSamples = 0u;
				svfL.Reset();
				svfR.Reset();
			}
		};

		// Fixed-capacity FX buffers allocated once at construction.
		struct FxBuffers;

		float NextNoise() noexcept;
		SampleView ResolveActiveSample(SampleCategory cat) const noexcept;
		float ReadWavetable(SampleCategory cat, double& phase01, double phaseInc01, bool polyBlepFallback) noexcept;
		void RenderOneShotDsp(OneShotVoice& v, float& outL, float& outR) noexcept;
		void TriggerImpactPunch() noexcept;

		uint32_t sampleRate_ = kTargetSampleRate;
		float invSampleRate_ = 1.0f / static_cast<float>(kTargetSampleRate);
		double bpm_ = 132.0;

		const SampleBank* sampleBank_ = nullptr;
		std::array<size_t, kSampleCategoryCount> activeSampleIndices_{};

		std::array<float, kBusCount> busVolumes_{ 0.65f, 0.0f, 0.0f, 0.0f };
		std::array<bool, kBusCount> busUnlocked_{ true, false, false, false };
		std::array<bool, kBusCount> busCoolingDown_{ false, false, false, false };
		std::array<bool, kBusCount> busAltActive_{ false, false, false, false };
		std::array<bool, kBusCount> busFilterLatched_{ false, false, false, false };
		std::array<float, kBusCount> busFilterSmooth_{ 0.0f, 0.0f, 0.0f, 0.0f };
		std::array<float, kBusCount> smoothedBusGain_{ 0.65f, 0.0f, 0.0f, 0.0f };
		std::array<float, kBusCount> smoothedBusDrive_{ 0.0f, 0.0f, 0.0f, 0.0f };
		float bus0AltSmooth_ = 0.0f;
		float bus2AcidSmooth_ = 0.0f;
		float fxLfoPhase_ = 0.0f;
		float synthFillSweep_ = 0.0f;
		uint8_t activeBus_ = 0u;

		bool isBreakdown_ = false;
		bool isVisualizerMerge_ = false;
		BreakdownSubPhase breakdownSubPhase_ = BreakdownSubPhase::None;
		float breakdownProgress01_ = 0.0f;
		float breakdownMixSmooth_ = 0.0f;
		float visualizerMergeSmooth_ = 0.0f;
		float tensionMixSmooth_ = 0.0f;
		float heavyDropMixSmooth_ = 0.0f;

		float targetArrangementGain_ = 1.0f;
		float arrangementGainSmooth_ = 1.0f;
		float targetReverbBoost_ = 0.0f;
		float reverbBoostSmooth_ = 0.0f;
		float arrangementSmoothSec_ = 0.55f;

		bool liveFilterHeld_ = false;
		float djHpfSweep01_ = 0.0f;
		float djHpfCutoffHz_ = 30.0f;

		bool autoMixEnabled_ = false;
		float autoMixEnergy01_ = 0.35f;
		float nearMissDipIntensity_ = 0.0f;
		float nearMissDipTimer_ = 0.0f;
		float nearMissDipDuration_ = 0.42f;
		float nearMissDipEnv_ = 0.0f;

		// Sub-impact punch triggered when releasing a deep live DJ filter sweep
		bool releasePunchActive_ = false;
		double releasePunchPhase_ = 0.0;
		float releasePunchEnv_ = 0.0f;
		float releasePunchFreq_ = 90.0f;

		float kickPulse_ = 0.0f;
		float sidechainEnv_ = 0.0f;
		uint32_t rngState_ = 0xA511E9B3u;

		std::array<OneShotVoice, kMaxOneShotVoices> oneShots_{};
		BassVoice bass_{};
		std::array<PolySynthVoice, kMaxSynthVoices> synths_{};

		// Anti-mud EQ filters for Bus 1 (Hats/Perc), Bus 2 (Bass), and Bus 3 (Warehouse Synth)
		SvfFilter bus1HpfL_{};
		SvfFilter bus1HpfR_{};
		SvfFilter bassMudEq_{};
		SvfFilter bus3HpfL_{};
		SvfFilter bus3HpfR_{};
		SvfFilter bus3MudEqL_{};
		SvfFilter bus3MudEqR_{};

		// Warehouse kick rumble LPF & per-bus latched FX filters
		SvfFilter rumbleLpf_{};
		SvfFilter bus0LatchedLpf_{};
		SvfFilter bus1FxBpL_{};
		SvfFilter bus1FxBpR_{};
		SvfFilter bus3FxL_{};
		SvfFilter bus3FxR_{};

		// Master resonant DJ HPF (Deck Slot 1) & Action-Score Near-Miss resonant LPF
		SvfFilter masterDjHpfL_{};
		SvfFilter masterDjHpfR_{};
		SvfFilter masterNearMissLpfL_{};
		SvfFilter masterNearMissLpfR_{};

		std::unique_ptr<FxBuffers> fx_;
	};

} // namespace audio
