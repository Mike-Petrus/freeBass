#pragma once

#include "audio_engine/guitar_amp.h"
#include "audio_engine/telemetry.h"
#include "music_core/chords.h"
#include "music_core/genre_library.h"
#include "music_core/pitch.h"
#include "music_core/rhythm.h"
#include "music_core/song_director.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace audio {

	enum class BassSynthMode : uint8_t {
		AcidSub = 0,
		MelodicSub,
		DubstepWobble,
		MetalGuitarRiff
	};

	enum class SpotlightMode : uint8_t {
		None = 0,
		ChordCut,
		DrumFill,
		BassFill,
		GuitarLeadFill
	};

	struct SpotlightBusGains {
		float drums = 1.0f;
		float bass = 1.0f;
		float rhythmGuitar = 1.0f;
		float chords = 1.0f;
		float orchestra = 1.0f;
		float lead = 1.0f;
		float fgStab = 1.0f;
	};

	// Declarative sound-design profile allowing Phase 4A styles (Dark Techno,
	// Melodic House, Dubstep, Groove-Metal) to configure the DSP engine cleanly.
	struct StyleSoundProfile {
		// Musical defaults
		music::GenreId genreId = music::GenreId::DarkTechno;
		double defaultBpm = 132.0;
		music::Key defaultKey{ music::PitchClass::D, music::ScaleType::Phrygian };
		music::DrumPreset defaultDrumPreset = music::DrumPreset::EuclideanTechno;
		BassSynthMode bassMode = BassSynthMode::AcidSub;
		bool doubleBassKickMode = false;
		bool metalBreakdownMode = false;
		bool metalLeadGuitarMode = false;

		// Kick voice
		float kickStartHz = 165.0f;
		float kickEndHz = 46.0f;
		float kickPitchDecaySec = 0.042f;
		float kickAmpDecaySec = 0.30f;
		float kickClickGain = 0.46f;
		float kickDrive = 1.65f;
		float kickLevel = 1.04f;

		// Snare / Clap / Hats / Cymbals
		float snareClapLevel = 0.56f;
		float snareBodyHz = 140.0f;
		float snareDecaySec = 0.075f;
		float hatLevel = 0.34f;
		float hatHpHz = 7200.0f;
		float cymbalDecaySec = 0.36f;
		float cymbalLevel = 0.42f;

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

		// Dubstep Wobble Bass Voice
		float wobbleDepthHz = 2800.0f;
		float wobbleResonance = 0.72f;
		float wobbleFmAmount = 0.42f;
		float wobbleGritDrive = 3.0f;

		// Groove-Metal Distorted Guitar Riff Voice
		float guitarDrive = 4.6f;
		float guitarCabLowHz = 125.0f;
		float guitarCabHighHz = 2750.0f;
		float guitarPalmMuteDecaySec = 0.068f;
		float guitarOpenDecaySec = 0.48f;
		float guitarLevel = 0.60f;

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
	StyleSoundProfile MakeGenreProfile(music::GenreId genre) noexcept;

	// Allocation-free (during Render/control calls) pure-C++ stereo DSP synthesizer.
	// Note: DelayBuffer is allocated once in the constructor to avoid stack overflow.
	class DspSynth {
	public:
		static constexpr size_t kMaxPolyVoices = 12;
		static constexpr size_t kMaxDelaySamples = 66150; // 1.5s @ 44.1 kHz
		static constexpr size_t kFlangerBufSize = 512;
		static constexpr size_t kRailEchoBufSize = 22050; // 0.5s @ 44.1 kHz

		explicit DspSynth(int sampleRate = 44100);
		~DspSynth() = default;

		DspSynth(const DspSynth&) = delete;
		DspSynth& operator=(const DspSynth&) = delete;
		DspSynth(DspSynth&&) = delete;
		DspSynth& operator=(DspSynth&&) = delete;

		void Reset() noexcept;
		void SetProfile(const StyleSoundProfile& profile) noexcept;
		void ApplyGenreProfile(music::GenreId genre) noexcept;
		const StyleSoundProfile& Profile() const noexcept { return profile_; }

		void SetBpm(double bpm) noexcept;
		void SetIntensityLayer(uint8_t layer, bool snapSmoothing = false) noexcept;
		void SetSectionFilterOpenness(float openness) noexcept;
		void SetArrangementMix(const music::ArrangementMix& mix) noexcept;
		void ChokeSustainForStopTime() noexcept;
		void ChokeLeadAndPadForUnison() noexcept;
		void SetDubstepCleanSubOnly(bool enabled) noexcept;
		void SetDoubleBassKickMode(bool enabled) noexcept;
		void SetBreakdownBars(uint8_t tensionBars, uint8_t dropBars) noexcept;

		void TriggerDrum(uint8_t gmNote, uint8_t velocity) noexcept;
		void NoteOn(uint8_t channel, uint8_t midiNote, uint8_t velocity) noexcept;
		void NoteOnBassEx(uint8_t midiNote,
						  uint8_t velocity,
						  bool accent,
						  bool palmMute,
						  music::WobbleRate wobbleRate) noexcept;
		void NoteOnMetalBass(uint8_t midiNote,
							 uint8_t velocity,
							 bool accent,
							 bool palmMute) noexcept;
		void NoteOffMetalBass(uint8_t midiNote) noexcept;
		void NoteOnLeadEx(uint8_t midiNote, uint8_t velocity, bool accent) noexcept;
		void TriggerPinchHarmonic(uint8_t midiNote, uint8_t velocity, float durationSec = 0.18f) noexcept;
		void NoteOnForegroundStab(uint8_t midiNote, uint8_t velocity) noexcept;
		void NoteOff(uint8_t channel, uint8_t midiNote) noexcept;
		void AllNotesOff() noexcept;
		void TriggerDashWhoosh(bool onBeat) noexcept;
		void TriggerForegroundDuck(float durationSec = 0.18f, float depth = 0.52f) noexcept;
		void SetSpotlightMode(SpotlightMode mode, float durationSec = 0.45f) noexcept;
		void ClearSpotlightMode() noexcept;
		SpotlightMode ActiveSpotlightMode() const noexcept { return spotlightMode_; }
		const SpotlightBusGains& CurrentSpotlightGains() const noexcept { return spotlightGains_; }
		void SetRailModulation(bool active, float progress01) noexcept;
		void SetRailModulationHold(bool active, float progress01) noexcept;
		void ReleaseRailWithImpact() noexcept;
		void TriggerBarrierChoiceFx(bool dashedThrough) noexcept;

		// Continuous stereo drone pad voice for Drone Tunnel gameplay
		void SetDroneChord(bool active, music::Key key, int chordDegree, float swellTarget) noexcept;
		void SetDroneState(bool active, const std::array<uint8_t, 4>& midiNotes, uint8_t noteCount, float swellTarget) noexcept;

		// Autonomous 8-bar Breakdown sequence (2 bars tension riser + 6 bars chaotic drop)
		void TriggerBreakdown() noexcept;
		void CancelBreakdown() noexcept;
		void BeginBreakdownExitRamp() noexcept;
		bool IsInBreakdownFinalBar() const noexcept;
		uint8_t BreakdownPhase() const noexcept { return breakdown_.phase; }
		float BreakdownProgress() const noexcept;

		void Render(float* outStereo,
					uint32_t frameCount,
					const float* externalOrchStereo = nullptr,
					float externalOrchGain = 0.0f,
					const float* externalGuitarStereo = nullptr,
					float externalGuitarGain = 0.0f,
					const float* externalBassStereo = nullptr,
					float externalBassGain = 0.0f) noexcept;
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
			float upperThumpPhase = 0.0f;
			float timeSec = 0.0f;
			float ampEnv = 0.0f;
			float velocity = 1.0f;
			SvfFilter beaterClickFilter{};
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
			SvfFilter crackFilter{};
		};

		struct TomVoice {
			bool active = false;
			float phase = 0.0f;
			float startHz = 180.0f;
			float endHz = 82.0f;
			float timeSec = 0.0f;
			float ampEnv = 0.0f;
			float velocity = 1.0f;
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

		struct CymbalVoice {
			bool active = false;
			bool isRide = false;
			bool isChina = false;
			float env = 0.0f;
			float attackEnv = 0.0f;
			float decayCoeff = 0.99f;
			float velocity = 1.0f;
			std::array<float, 8> metalPhases{};
			SvfFilter bpFilter{};
			SvfFilter hpFilter{};
			SvfFilter shimmerBpFilter{};
			SvfFilter shimmerHpFilter{};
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
			uint8_t vowelVariant = 0;
			float currentFreqHz = 73.42f;
			float targetFreqHz = 73.42f;
			float subPhase = 0.0f;
			float oscPhase = 0.0f;
			float osc2Phase = 0.0f;
			float fmPhase = 0.0f;
			float fifthPhase = 0.0f;
			float octPhase = 0.0f;
			float detuneRootPhase = 0.0f;
			float wobbleLfoPhase = 0.0f;
			float pickTransientEnv = 0.0f;
			float ampEnv = 0.0f;
			float filterEnv = 0.0f;
			float accent = 0.0f;
			float velocity = 1.0f;
			bool palmMute = false;
			music::WobbleRate wobbleRate = music::WobbleRate::None;
			SvfFilter svf{};
			SvfFilter preHpf{};
			SvfFilter formant1Filter{};
			SvfFilter formant2Filter{};
			SvfFilter growlHpfL{};
			SvfFilter growlHpfR{};
			SvfFilter cabHpfL{};
			SvfFilter cabLpfL{};
			SvfFilter cabHpfR{};
			SvfFilter cabLpfR{};
			SvfFilter cabBodyL{};
			SvfFilter cabBodyR{};
		};

		struct PolyVoice {
			enum class Stage : uint8_t { Idle = 0, Attack, Decay, Sustain, Release };
			Stage stage = Stage::Idle;
			uint8_t channel = 1;
			uint8_t note = 0;
			bool isForeground = false;
			music::GenreId fgGenre = music::GenreId::DarkTechno;
			uint64_t ageOrder = 0;
			float baseFreqHz = 220.0f;
			std::array<float, 3> phases{};
			float ampEnv = 0.0f;
			float filterEnv = 0.0f;
			float velocity = 1.0f;
			float pan = 0.0f;
		};

		struct MetalLeadVoice {
			enum class Stage : uint8_t { Idle = 0, Attack, Sustain, Release };
			Stage stage = Stage::Idle;
			uint8_t currentNote = 0;
			float currentFreqHz = 293.66f;
			float targetFreqHz = 293.66f;
			float bendSemitones = 0.0f;
			float sustainTimeSec = 0.0f;
			float vibratoPhase = 0.0f;
			float oscPhase = 0.0f;
			float subPhase = 0.0f;
			float pluckEnv = 0.0f;
			float ampEnv = 0.0f;
			float velocity = 1.0f;
			bool accented = false;
			SvfFilter midPreFilter{};
			SvfFilter bodyFilter{};
			SvfFilter cabHpf{};
			SvfFilter cabLpf{};
		};

		struct PinchHarmonicVoice {
			bool active = false;
			float baseFreqHz = 293.66f;
			float ageSec = 0.0f;
			float durationSec = 0.18f;
			float oscPhase = 0.0f;
			float fifthPhase = 0.0f;
			float octPhase = 0.0f;
			float harmPhase = 0.0f;
			float vibratoPhase = 0.0f;
			float env = 0.0f;
			float velocity = 1.0f;
			SvfFilter screamBpFilter{};
			SvfFilter bodyFilter{};
			SvfFilter cabHpf{};
			SvfFilter cabLpf{};
		};

		struct MetalBassVoice {
			enum class Stage : uint8_t { Idle = 0, Attack, Sustain, Release };
			Stage stage = Stage::Idle;
			uint8_t currentNote = 0;
			float currentFreqHz = 36.71f;
			float targetFreqHz = 36.71f;
			float subPhase = 0.0f;
			float bodyPhase = 0.0f;
			float pickEnv = 0.0f;
			float ampEnv = 0.0f;
			float velocity = 1.0f;
			bool accent = false;
			bool palmMute = false;
			SvfFilter growlFilter{};
			SvfFilter cabLpf{};
		};

		struct DelayBuffer {
			std::array<float, kMaxDelaySamples> left{};
			std::array<float, kMaxDelaySamples> right{};
			std::array<float, kFlangerBufSize> flangerL{};
			std::array<float, kFlangerBufSize> flangerR{};
			std::array<float, kRailEchoBufSize> railEchoL{};
			std::array<float, kRailEchoBufSize> railEchoR{};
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
			double tensionBeats = 8.0;
			double dropBeats = 24.0;
			SvfFilter riserFilter{};
		};

		float NextNoise() noexcept;
		float RenderKick() noexcept;
		float RenderSnareClap() noexcept;
		float RenderTom() noexcept;
		float RenderHiHat(HiHatVoice& hat) noexcept;
		void RenderCymbal(float& outL, float& outR) noexcept;
		float RenderDashWhoosh() noexcept;
		float RenderAcidBass(float layerNorm, bool updateFilterCoeffs, float cutoffBoostHz = 0.0f) noexcept;
		void RenderWobbleBass(float layerNorm, bool updateFilterCoeffs, float cutoffBoostHz, float& outL, float& outR) noexcept;
		void RenderMetalGuitar(float layerNorm, bool updateFilterCoeffs, float& outL, float& outR) noexcept;
		float RenderMetalBass(bool updateFilterCoeffs) noexcept;
		void RenderBassOrRiff(float layerNorm, bool updateFilterCoeffs, float cutoffBoostHz, float& outL, float& outR) noexcept;
		void RenderMetalLead(bool updateFilterCoeffs, float& outL, float& outR, float& outSendL, float& outSendR) noexcept;
		void RenderPinchHarmonic(bool updateFilterCoeffs, float& outL, float& outR, float& outSendL, float& outSendR) noexcept;
		void RenderPolyVoices(float& outChordDryL,
							  float& outChordDryR,
							  float& outLeadDryL,
							  float& outLeadDryR,
							  float& outFgL,
							  float& outFgR,
							  float& outFgDuckableL,
							  float& outFgDuckableR,
							  float& outSendL,
							  float& outSendR,
							  float& outPeakEnv) noexcept;
		void RenderDroneVoice(float& outDryL, float& outDryR, float& outSendL, float& outSendR, bool updateFilterCoeffs) noexcept;
		float RenderWeaveWhoosh(bool updateFilterCoeffs) noexcept;
		float RenderBreakdownRiser(bool updateFilterCoeffs) noexcept;
		void UpdateBreakdownState() noexcept;
		void UpdateBusFilters(float layerNorm, float peakPolyEnv) noexcept;

		float sampleRate_ = 44100.0f;
		float invSampleRate_ = 1.0f / 44100.0f;
		double bpm_ = 132.0;
		uint8_t targetLayer_ = 0;
		float smoothedLayer_ = 0.0f;
		float layerSmoothCoeff_ = 0.0002f;
		float targetFilterOpenness_ = 0.5f;
		float smoothedFilterOpenness_ = 0.5f;
		music::ArrangementMix targetMix_{};
		music::ArrangementMix smoothedMix_{};
		float mixSmoothCoeff_ = 0.0003f;
		bool doubleBassKickOverride_ = false;
		bool dubstepCleanSubOnly_ = false;
		uint8_t breakdownTensionBars_ = 2;
		uint8_t breakdownDropBars_ = 6;

		StyleSoundProfile profile_{};
		uint32_t rngState_ = 0x5A17C0DEu;
		uint64_t voiceOrderCounter_ = 0;
		uint32_t coeffUpdateCounter_ = 0;

		KickVoice kick_{};
		SnareClapVoice snareClap_{};
		TomVoice tom_{};
		HiHatVoice closedHat_{};
		HiHatVoice openHat_{};
		CymbalVoice cymbal_{};
		DashWhooshVoice whoosh_{};
		AcidBassVoice bass_{};
		MetalBassVoice metalBass_{};
		MetalLeadVoice metalLead_{};
		PinchHarmonicVoice pinchHarmonic_{};
		std::array<PolyVoice, kMaxPolyVoices> polyVoices_{};
		DroneVoice drone_{};
		BreakdownState breakdown_{};

		SvfFilter polyBusFilterL_{};
		SvfFilter polyBusFilterR_{};
		SvfFilter orchHpfL_{};
		SvfFilter orchHpfR_{};
		SvfFilter orchPresenceL_{};
		SvfFilter orchPresenceR_{};
		SvfFilter extGtrBiteFilter_{};
		SvfFilter extGtrBodyFilter_{};
		SvfFilter extGtrCabHpf_{};
		SvfFilter extGtrCabLpf_{};
		SvfFilter extBassGrowlFilter_{};
		SvfFilter extBassCabLpf_{};
		SvfFilter railShimmerL_{};
		SvfFilter railShimmerR_{};
		SvfFilter railHpf1L_{};
		SvfFilter railHpf1R_{};
		SvfFilter railHpf2L_{};
		SvfFilter railHpf2R_{};
		SvfFilter weaveWhooshHp_{};

		float sidechainEnv_ = 0.0f;
		float sidechainDecayCoeff_ = 0.999f;
		float kickPulse_ = 0.0f;
		float kickPulseDecayCoeff_ = 0.999f;
		float timeSinceLastKickSec_ = 1.0f;
		float lastKickIntervalSec_ = 0.5f;
		float drumTransientDuckEnv_ = 0.0f;
		float drumTransientDuckDecayCoeff_ = 0.999f;
		float kickTransientCarveEnv_ = 0.0f;
		float kickTransientCarveDecayCoeff_ = 0.999f;
		float snareTransientDuckEnv_ = 0.0f;
		float snareTransientDuckDecayCoeff_ = 0.999f;
		float rhythmMidCarveEnv_ = 0.0f;
		float rhythmMidCarveAttackCoeff_ = 0.01f;
		float rhythmMidCarveReleaseCoeff_ = 0.999f;
		GuitarAmp guitarAmp_{};

		float fgDuckEnv_ = 0.0f;
		float fgDuckDepth_ = 0.52f;
		float fgDuckDecayCoeff_ = 0.999f;

		SpotlightMode spotlightMode_ = SpotlightMode::None;
		SpotlightBusGains spotlightGains_{};
		float spotlightRemainingSec_ = 0.0f;
		float spotlightAttackCoeff_ = 0.001f;
		float spotlightReleaseCoeff_ = 0.0001f;

		float smoothedDropBlend_ = 0.0f;
		float exitRampTimerSec_ = 0.0f;
		float exitRampSmoothCoeff_ = 0.0001f;

		bool railActive_ = false;
		float railProgressTarget_ = 0.0f;
		float railProgressSmoothed_ = 0.0f;
		float railEnv_ = 0.0f;
		float railLfoPhase_ = 0.0f;
		float railShimmerPhase_ = 0.0f;
		float railReleaseEnv_ = 0.0f;
		float railReleasePhase_ = 0.0f;
		float railDropImpactEnv_ = 0.0f;
		float railDropImpactDecayCoeff_ = 0.999f;
		float railDropSubPhase_ = 0.0f;
		size_t flangerWriteIdx_ = 0;
		size_t railEchoWriteIdx_ = 0;

		float driveSurgeEnv_ = 0.0f;
		float driveSurgeDecayCoeff_ = 0.999f;
		bool weaveWhooshActive_ = false;
		float weaveWhooshTimeSec_ = 0.0f;

		std::unique_ptr<DelayBuffer> delayBuffer_;
		size_t delayWriteIdx_ = 0;
		float delayLpfL_ = 0.0f;
		float delayLpfR_ = 0.0f;
	};

} // namespace audio
