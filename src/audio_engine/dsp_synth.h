#pragma once

#include "audio_engine/telemetry.h"
#include "music_core/chords.h"
#include "music_core/pitch.h"
#include "music_core/rhythm.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace audio {

	// Declarative sound-design profile allowing Phase 3C styles (Dark Techno,
	// Melodic House, Dubstep, Groove-Metal) to configure the DSP engine cleanly.
	struct StyleSoundProfile {
		// Musical defaults
		double defaultBpm = 132.0;
		music::Key defaultKey{ music::PitchClass::D, music::ScaleType::Phrygian };
		music::DrumPreset defaultDrumPreset = music::DrumPreset::EuclideanTechno;

		// Kick voice
		float kickStartHz = 165.0f;
		float kickEndHz = 46.0f;
		float kickPitchDecaySec = 0.042f;
		float kickAmpDecaySec = 0.30f;
		float kickClickGain = 0.38f;
		float kickDrive = 1.65f;
		float kickLevel = 0.92f;

		// Snare / Clap / Hats
		float snareClapLevel = 0.56f;
		float hatLevel = 0.34f;
		float hatHpHz = 7200.0f;

		// Acid / Sub Bass (monophonic channel 0)
		float bassSubMix = 0.62f;
		float bassSawMix = 0.55f;
		float bassSquareMix = 0.25f;
		float bassGlideSec = 0.042f;
		float bassCutoffMinHz = 220.0f;
		float bassCutoffMaxHz = 2600.0f;
		float bassEnvDepthHz = 2400.0f;
		float bassEnvDecaySec = 0.16f;
		float bassResonance = 0.58f;
		float bassDrive = 2.10f;
		float bassLevel = 0.68f;

		// Polyphonic Detuned Supersaw / Dark Pluck (channels 1 & 2)
		float polyDetuneCents = 14.0f;
		float polyStereoSpread = 0.78f;
		float polyCutoffMinHz = 600.0f;
		float polyCutoffMaxHz = 9500.0f;
		float polyResonance = 0.34f;
		float polyEnvDepthHz = 2800.0f;
		float polyLeadLevel = 0.44f;
		float polyPadLevel = 0.42f;

		// Bus Dynamics, Delay & Master Glue
		float sidechainDepth = 0.65f;
		float sidechainReleaseBeats = 0.55f;
		float delaySendLead = 0.34f;
		float delaySendPad = 0.42f;
		float delayBeats = 0.75f; // Dotted 8th
		float delayFeedback = 0.36f;
		float delayHighCutHz = 3600.0f;
		float masterDrive = 1.25f;
		float masterCeiling = 0.89125f; // ~ -1.0 dBFS
	};

	StyleSoundProfile MakeDarkTechnoProfile() noexcept;

	// Allocation-free (during Render/control calls) pure-C++ stereo DSP synthesizer.
	// Note: DelayBuffer is allocated once in the constructor to avoid stack overflow.
	class DspSynth {
	public:
		static constexpr size_t kMaxPolyVoices = 12;
		static constexpr size_t kMaxDelaySamples = 66150; // 1.5s @ 44.1 kHz

		explicit DspSynth(int sampleRate = 44100);
		~DspSynth() = default;

		DspSynth(const DspSynth&) = delete;
		DspSynth& operator=(const DspSynth&) = delete;
		DspSynth(DspSynth&&) = delete;
		DspSynth& operator=(DspSynth&&) = delete;

		void Reset() noexcept;
		void SetProfile(const StyleSoundProfile& profile) noexcept;
		const StyleSoundProfile& Profile() const noexcept { return profile_; }

		void SetBpm(double bpm) noexcept;
		void SetIntensityLayer(uint8_t layer, bool snapSmoothing = false) noexcept;

		void TriggerDrum(uint8_t gmNote, uint8_t velocity) noexcept;
		void NoteOn(uint8_t channel, uint8_t midiNote, uint8_t velocity) noexcept;
		void NoteOff(uint8_t channel, uint8_t midiNote) noexcept;
		void AllNotesOff() noexcept;
		void TriggerDashWhoosh(bool onBeat) noexcept;

		// Continuous stereo drone pad voice for Drone Tunnel gameplay
		void SetDroneChord(bool active, music::Key key, int chordDegree, float swellTarget) noexcept;
		void SetDroneState(bool active, const std::array<uint8_t, 4>& midiNotes, uint8_t noteCount, float swellTarget) noexcept;

		// Autonomous 8-bar Breakdown sequence (2 bars tension riser + 6 bars chaotic drop)
		void TriggerBreakdown() noexcept;
		void CancelBreakdown() noexcept;
		uint8_t BreakdownPhase() const noexcept { return breakdown_.phase; }
		float BreakdownProgress() const noexcept;

		void Render(float* outStereo, uint32_t frameCount) noexcept;
		float KickPulse() const noexcept { return kickPulse_; }

	private:
		struct SvfFilter {
			float ic1eq = 0.0f;
			float ic2eq = 0.0f;
			float a1 = 0.0f;
			float a2 = 0.0f;
			float a3 = 0.0f;
			float k = 1.0f;

			void Reset() noexcept;
			void SetParams(float cutoffHz, float resonance, float sampleRate) noexcept;
			void Process(float in, float& outLow, float& outBand, float& outHigh) noexcept;
		};

		struct KickVoice {
			bool active = false;
			float phase = 0.0f;
			float timeSec = 0.0f;
			float ampEnv = 0.0f;
			float velocity = 1.0f;
		};

		struct SnareClapVoice {
			enum class Kind : uint8_t { Snare = 0, Clap, Rimshot };
			bool active = false;
			Kind kind = Kind::Clap;
			float timeSec = 0.0f;
			float bodyPhase = 0.0f;
			float bodyPhase2 = 0.0f;
			float velocity = 1.0f;
			SvfFilter noiseFilter{};
		};

		struct HiHatVoice {
			bool active = false;
			bool isOpen = false;
			bool isCymbal = false;
			float env = 0.0f;
			float decayCoeff = 0.99f;
			float velocity = 1.0f;
			std::array<float, 6> metalPhases{};
			SvfFilter hpFilter{};
		};

		struct DashWhooshVoice {
			bool active = false;
			bool onBeat = false;
			float timeSec = 0.0f;
			float durationSec = 0.18f;
			SvfFilter bpFilter{};
		};

		struct AcidBassVoice {
			enum class Stage : uint8_t { Idle = 0, Attack, Sustain, Release };
			Stage stage = Stage::Idle;
			uint8_t currentNote = 0;
			float currentFreqHz = 73.42f;
			float targetFreqHz = 73.42f;
			float subPhase = 0.0f;
			float oscPhase = 0.0f;
			float ampEnv = 0.0f;
			float filterEnv = 0.0f;
			float accent = 0.0f;
			float velocity = 1.0f;
			SvfFilter svf{};
		};

		struct PolyVoice {
			enum class Stage : uint8_t { Idle = 0, Attack, Decay, Sustain, Release };
			Stage stage = Stage::Idle;
			uint8_t channel = 1;
			uint8_t note = 0;
			uint64_t ageOrder = 0;
			float baseFreqHz = 220.0f;
			std::array<float, 3> phases{};
			float ampEnv = 0.0f;
			float filterEnv = 0.0f;
			float velocity = 1.0f;
			float pan = 0.0f;
		};

		struct DelayBuffer {
			std::array<float, kMaxDelaySamples> left{};
			std::array<float, kMaxDelaySamples> right{};
		};

		struct DroneVoice {
			bool active = false;
			uint8_t noteCount = 0;
			std::array<float, 4> targetFreqsHz{ 146.83f, 174.61f, 220.0f, 261.63f };
			std::array<float, 4> currentFreqsHz{ 146.83f, 174.61f, 220.0f, 261.63f };
			std::array<std::array<float, 2>, 4> oscPhases{};
			float subPhase = 0.0f;
			float lfoPhase = 0.0f;
			float ampEnv = 0.0f;
			float targetSwell = 0.0f;
			float smoothedSwell = 0.0f;
			SvfFilter svfL{};
			SvfFilter svfR{};
		};

		struct BreakdownState {
			bool active = false;
			uint8_t phase = kBreakdownPhaseNone;
			double elapsedBeats = 0.0;
			double nextRollBeat = 0.0;
			uint32_t rollStepCount = 0;
			SvfFilter riserFilter{};
		};

		float NextNoise() noexcept;
		float RenderKick() noexcept;
		float RenderSnareClap() noexcept;
		float RenderHiHat(HiHatVoice& hat) noexcept;
		float RenderDashWhoosh() noexcept;
		float RenderAcidBass(float layerNorm, bool updateFilterCoeffs, float cutoffBoostHz = 0.0f) noexcept;
		void RenderPolyVoices(float& outDryL, float& outDryR, float& outSendL, float& outSendR, float& outPeakEnv) noexcept;
		void RenderDroneVoice(float& outDryL, float& outDryR, float& outSendL, float& outSendR, bool updateFilterCoeffs) noexcept;
		float RenderBreakdownRiser(bool updateFilterCoeffs) noexcept;
		void UpdateBreakdownState() noexcept;
		void UpdateBusFilters(float layerNorm, float peakPolyEnv) noexcept;

		float sampleRate_ = 44100.0f;
		float invSampleRate_ = 1.0f / 44100.0f;
		double bpm_ = 132.0;
		uint8_t targetLayer_ = 0;
		float smoothedLayer_ = 0.0f;
		float layerSmoothCoeff_ = 0.0002f;

		StyleSoundProfile profile_{};
		uint32_t rngState_ = 0x5A17C0DEu;
		uint64_t voiceOrderCounter_ = 0;
		uint32_t coeffUpdateCounter_ = 0;

		KickVoice kick_{};
		SnareClapVoice snareClap_{};
		HiHatVoice closedHat_{};
		HiHatVoice openHat_{};
		DashWhooshVoice whoosh_{};
		AcidBassVoice bass_{};
		std::array<PolyVoice, kMaxPolyVoices> polyVoices_{};
		DroneVoice drone_{};
		BreakdownState breakdown_{};

		SvfFilter polyBusFilterL_{};
		SvfFilter polyBusFilterR_{};

		float sidechainEnv_ = 0.0f;
		float sidechainDecayCoeff_ = 0.999f;
		float kickPulse_ = 0.0f;
		float kickPulseDecayCoeff_ = 0.999f;

		std::unique_ptr<DelayBuffer> delayBuffer_;
		size_t delayWriteIdx_ = 0;
		float delayLpfL_ = 0.0f;
		float delayLpfR_ = 0.0f;
	};

} // namespace audio
