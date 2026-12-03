#pragma once

#include "audio_engine/dsp_synth.h"
#include "audio_engine/fft.h"
#include "audio_engine/spsc_queue.h"
#include "audio_engine/telemetry.h"
#include "music_core/music_core.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

struct SDL_AudioStream;
struct tsf;

namespace audio {

	enum class FillSpotlightType : uint8_t {
		Drum = 0,
		Bass,
		GuitarLead
	};

	enum class AudioCommandType : uint8_t {
		SetPlaying = 0,
		SetBpm,
		SetKey,
		SetChordDegree,
		SetDrumPreset,
		SetIntensityLayer,
		TriggerFailPulse,
		TriggerDashWhoosh,
		TriggerQuantizedNote,
		TriggerQuantizedChordStab,
		TriggerQuantizedArpBurst,
		SetDroneState,
		TriggerTrackEvolution,
		TriggerBreakdown,
		SetGenre,
		SetArpMotif,
		TriggerGenreFill,
		TriggerStaggeredGateStep,
		SetRailModulation,
		TriggerBarrierChoice,
		TriggerHeavyDestroyFill,
		TriggerSpotlightFill,
		TriggerSignatureBreak,
		EnterLockInBuild,
		EnterEvolutionBridge,
		CommitBuildGate,
		TriggerBuildRhythmHit,
		TriggerUnisonBreak,
		CommitRecordedRiff,
		TriggerLeadFlourishGate,
		SetGenreSpecialActive,
		TriggerSoloRibbonNote,
		TriggerBuildNote
	};

	struct AudioCommand {
		AudioCommandType type = AudioCommandType::SetPlaying;
		bool flag = false;
		uint8_t channel = 0;
		uint8_t midiNote = 0;
		uint8_t velocity = 0;
		uint8_t durationSixteenths = 1;
		uint8_t stepCount = 0;
		music::GridDivision division = music::GridDivision::Sixteenth;
		music::BuildLaneStyle buildStyle = music::BuildLaneStyle::Straight;
		music::GateGroupRole gateRole = music::GateGroupRole::QuarterAnchor;
		music::Key key{};
		music::RecordedRiffPattern recordedRiff{};
		int intValue = 0;
		float floatValue = 0.0f;
		double doubleValue = 0.0;
	};

	static_assert(std::is_trivially_copyable_v<AudioCommand>,
				  "AudioCommand must be trivially copyable");

	// Real-time audio engine bridging SDL3 audio output, TinySoundFont synthesis,
	// and music_core sample-accurate sequencing via lock-free queues and triple buffering.
	class AudioEngine {
	public:
		static constexpr int kSampleRate = 44100;
		static constexpr int kChannels = 2;
		static constexpr uint32_t kRenderChunkFrames = 256;
		static constexpr size_t kCommandQueueCapacity = 256;
		static constexpr size_t kMaxActiveNotes = 96;
		static constexpr size_t kMaxPendingEvents = 64;

		static constexpr uint8_t kBassChannel = 0;
		static constexpr uint8_t kLeadChannel = 1;
		static constexpr uint8_t kPadChannel = 2;
		static constexpr uint8_t kOrchStringsChannel = 3;        // GM 48: String Ensemble 1
		static constexpr uint8_t kOrchTremoloStringsChannel = 4; // GM 44: Tremolo Strings
		static constexpr uint8_t kOrchChoirChannel = 5;          // GM 52: Choir Aahs
		static constexpr uint8_t kOrchBrassChannel = 6;          // GM 61: Brass Section
		static constexpr uint8_t kOrchTimpaniChannel = 7;        // GM 47: Timpani
		static constexpr uint8_t kGuitarOverdriveChannel = 8;    // GM 29: Overdriven Guitar
		static constexpr uint8_t kGuitarDistortionChannel = 10;  // GM 30: Distortion Guitar
		static constexpr uint8_t kOrchMarcatoStringsChannel = 11;// GM 45: Pizzicato Strings
		static constexpr uint8_t kOrchSynthStringsChannel = 12;  // GM 50: Synth Strings 1
		static constexpr uint8_t kMetalBassChannel = 13;         // GM 34: Electric Bass (pick)
		static constexpr size_t kDrumPresetCount = 4;

		AudioEngine() noexcept = default;
		~AudioEngine();

		AudioEngine(const AudioEngine&) = delete;
		AudioEngine& operator=(const AudioEngine&) = delete;
		AudioEngine(AudioEngine&&) = delete;
		AudioEngine& operator=(AudioEngine&&) = delete;

		// Initializes TinySoundFont, loads the SoundFont, and starts the SDL3 audio stream.
		// If the SoundFont is missing or audio fails to open, logs once and returns false
		// so the application can continue running visually.
		bool Init(const std::string& soundFontPath = "");

		// Initializes sequencer & DSP state for deterministic offline rendering/testing without SDL audio.
		void InitOffline(music::GenreId genre = music::GenreId::DarkTechno) noexcept;

		// Stops the SDL3 audio stream and releases TinySoundFont resources.
		void Shutdown();

		bool IsAudioReady() const noexcept { return audioReady_; }
		bool IsBreakdownActive() const noexcept { return (dspSynth_.BreakdownPhase() != kBreakdownPhaseNone) || pendingBreakdownExit_; }

		// Main-thread lock-free control API
		void SetPlaying(bool playing) noexcept;
		void SetBpm(double bpm) noexcept;
		void SetKey(music::Key key) noexcept;
		void SetChordDegree(int degree) noexcept;
		void SetDrumPreset(size_t index) noexcept;
		void SetIntensityLayer(uint8_t layer) noexcept;
		void TriggerFailPulse() noexcept;
		void TriggerDashWhoosh(bool onBeat) noexcept;
		void SetDroneState(bool active, int chordDegree, float swellTarget) noexcept;
		void TriggerTrackEvolution(uint8_t sectionIndex) noexcept;
		void TriggerBreakdown() noexcept;
		void SetGenre(music::GenreId genre) noexcept;
		void SetArpMotif(uint8_t motifIndex) noexcept;
		void TriggerGenreFill() noexcept;
		void TriggerSignatureBreak() noexcept;
		void SetTsfMixGain(float gain) noexcept;

		// Phase 5C Expressive Gameplay Audio Hooks (lock-free, breakdown-safe)
		void TriggerStaggeredGateStep(int chordDegree, uint8_t stepIndex, uint8_t totalSteps) noexcept;
		void SetRailModulation(bool active, float progress01) noexcept;
		void TriggerBarrierChoice(bool dashedThrough) noexcept;
		void TriggerHeavyDestroyFill(bool melodicFill) noexcept;
		void TriggerSpotlightFill(FillSpotlightType type) noexcept;

		// Phase 6A/6B.2 State-Driven Progressive Song Engine & Unison Breaks (lock-free)
		void EnterLockInBuild(bool evolveNewRiff = true) noexcept;
		void EnterEvolutionBridge() noexcept;
		void CommitBuildGate(music::BuildLaneStyle style, bool laneSwitched) noexcept;
		void TriggerBuildRhythmHit(music::BuildLaneStyle style, uint8_t subdivisionIndex = 0u) noexcept;
		void TriggerUnisonBreak() noexcept;

		// Phase 7A Custom Riff Lock & Lead Flourish Gate (lock-free)
		void CommitRecordedRiff(const music::RecordedRiffPattern& riff) noexcept;
		void TriggerLeadFlourishGate() noexcept;

		// Phase 7B Genre Specials & Solo Note Ribbon Hooks (lock-free, breakdown-safe)
		void SetGenreSpecialActive(bool active, music::GenreId genre) noexcept;
		void TriggerSoloRibbonNote(uint8_t noteIndex, bool hit, uint8_t midiNote = 0u, bool isSustainedClimax = false) noexcept;

		// Phase 8 Theory-Driven Build Note Trigger (lock-free, breakdown-safe)
		void TriggerBuildNote(uint8_t midiNote, music::GateGroupRole role, bool palmMute, uint8_t velocity = 112u) noexcept;

		void TriggerQuantizedNote(uint8_t channel,
								  uint8_t midiNote,
								  uint8_t velocity,
								  uint8_t durationSixteenths,
								  music::GridDivision div = music::GridDivision::Sixteenth) noexcept;
		void TriggerQuantizedChordStab(int degree,
									   music::GridDivision div = music::GridDivision::Eighth) noexcept;
		void TriggerQuantizedArpBurst(uint8_t stepCount = 8,
									  music::GridDivision div = music::GridDivision::Sixteenth) noexcept;

		// Returns the latest lock-free telemetry snapshot from the audio thread.
		AudioTelemetry ReadTelemetry() const noexcept;
		float CurrentDrumSpotlightGain() const noexcept { return dspSynth_.CurrentSpotlightGains().drums; }

		// Internal audio-thread render entrypoint called by the SDL3 stream callback.
		void RenderChunk(float* outStereo, uint32_t chunkFrames) noexcept;

	private:
		struct ActiveNote {
			uint8_t channel = 0;
			uint8_t note = 0;
			uint32_t remainingSamples = 0;
			bool isGuitarSynth = false;
			bool isBassSynth = false;
			bool active = false;
		};

		struct TsfGuitarExpr {
			bool active = false;
			uint8_t channel = kGuitarOverdriveChannel;
			float bendSemitones = 0.0f;
			float sustainTimeSec = 0.0f;
			float vibratoPhase = 0.0f;
		};

		enum class PendingEventType : uint8_t {
			Note = 0,
			ChordStab,
			ArpBurst,
			GuitarLeadNote,
			OrchestralNote,
			RailReleaseSnap
		};

		struct PendingEvent {
			PendingEventType type = PendingEventType::Note;
			uint64_t delaySamples = 0;
			uint8_t channel = 0;
			uint8_t midiNote = 0;
			uint8_t velocity = 0;
			uint8_t durationSixteenths = 1;
			uint8_t stepCount = 0;
			int degree = 0;
			bool accent = false;
			bool useDistortion = false;
			bool active = false;
		};

		void InitSequencerState(music::GenreId genre) noexcept;
		void ProcessCommands() noexcept;
		void SchedulePendingEvent(const PendingEvent& ev) noexcept;
		void ExecutePendingEvent(const PendingEvent& ev, bool hasStepAtCursor) noexcept;
		void HandleStepEvent(const music::StepEvent& step) noexcept;
		void TriggerNote(uint8_t channel, uint8_t midiNote, uint8_t velocity, uint32_t durationSamples) noexcept;
		void TriggerBassNote(uint8_t midiNote,
							 uint8_t velocity,
							 uint32_t durationSamples,
							 bool accent,
							 bool palmMute,
							 music::WobbleRate wobbleRate,
							 bool triggerMetalBass = true) noexcept;
		void TriggerMetalBassNote(uint8_t midiNote,
								  uint8_t velocity,
								  uint32_t durationSamples,
								  bool accent,
								  bool palmMute) noexcept;
		void TriggerOrchestralNote(uint8_t orchChannel,
								   uint8_t midiNote,
								   uint8_t velocity,
								   uint32_t durationSamples) noexcept;
		void TriggerGuitarLeadNote(uint8_t midiNote,
								   uint8_t velocity,
								   uint32_t durationSamples,
								   bool accent,
								   bool useDistortion) noexcept;
		void ChokeTsfGuitarNotes() noexcept;
		void ChokeTsfBassNotes() noexcept;
		void QueueBarAlignedSpotlightFill(FillSpotlightType type, bool brief) noexcept;
		void StartSpotlightFillInternal(FillSpotlightType type, bool brief, uint8_t startStep = 0u) noexcept;
		void UpdateGuitarPitchWheel(uint32_t sliceFrames) noexcept;
		void StopAllActiveNotes() noexcept;
		void RebuildArpChord() noexcept;
		const music::ChordProgression& ActiveProgression() const noexcept;
		uint32_t DurationFromSixteenths(double sixteenths) const noexcept;
		void PublishTelemetry(const float* stereoSamples, uint32_t frameCount) noexcept;

		tsf* synth_ = nullptr;
		tsf* guitarSynth_ = nullptr;
		tsf* bassSynth_ = nullptr;
		SDL_AudioStream* stream_ = nullptr;
		bool audioReady_ = false;
		float tsfMixGain_ = 0.0f;

		SpscQueue<AudioCommand, kCommandQueueCapacity> commandQueue_{};
		TripleBuffer<AudioTelemetry> telemetryBuffer_{};

		// Audio-thread-owned sequencer & DSP state
		DspSynth dspSynth_{ kSampleRate };
		Fft256 fft_{};
		music::BpmClock clock_{ static_cast<double>(kSampleRate), 132.0 };
		music::Key activeKey_{ music::PitchClass::D, music::ScaleType::Phrygian };
		int activeChordDegree_ = 0;
		music::Arpeggiator arpeggiator_{};
		music::Arpeggiator autoArp_{};
		music::SongDirector songDirector_{};
		music::DrumKitPattern drumPattern_{};
		bool playing_ = true;
		bool failMode_ = false;
		uint8_t intensityLayer_ = 0;
		uint8_t arpRemainingSteps_ = 0;
		uint8_t trackSection_ = 0;
		music::GenreId activeGenre_ = music::GenreId::DarkTechno;
		music::SongSection activeSection_ = music::SongSection::MainGroove;
		uint8_t activeArpMotifIndex_ = 0;
		uint8_t activeFillIndex_ = 0;
		uint8_t activeChordIndex_ = 0;
		uint32_t chordBarCounter_ = 0;
		uint8_t prevBreakdownPhase_ = kBreakdownPhaseNone;
		bool customDrumPresetOverride_ = false;
		bool fillPendingOnNextBar_ = false;
		bool fillActiveThisBar_ = false;
		bool fillMelodicHint_ = false;
		bool sigBreakPending_ = false;
		bool sigBreakActive_ = false;
		uint8_t sigBreakIdx_ = 0;
		uint8_t sigBreakBar_ = 0;
		uint32_t sectionBarStep_ = 0;
		uint32_t staggeredPayoffCounter_ = 0;
		uint8_t spotlightFillStepsRemaining_ = 0;
		uint8_t spotlightFillStepIdx_ = 0;
		uint8_t spotlightFillPatternIdx_ = 0;
		FillSpotlightType spotlightFillType_ = FillSpotlightType::Drum;
		bool spotlightFillBrief_ = false;
		bool spotlightFillPending_ = false;
		FillSpotlightType pendingSpotlightFillType_ = FillSpotlightType::Drum;
		bool pendingSpotlightFillBrief_ = false;
		uint8_t pendingSpotlightTargetStep_ = 0;
		bool gateCompletionPendingOnBar_ = false;
		bool buildUnlockedFullGroove_ = false;
		bool pendingBreakdownExit_ = false;
		uint8_t leadFlourishStepsRemaining_ = 0u;
		uint8_t leadFlourishStepIdx_ = 0u;
		bool genreSpecialActive_ = false;
		bool genreSpecialEndPending_ = false;
		music::GenreId genreSpecialGenre_ = music::GenreId::DarkTechno;
		uint8_t genreSpecialBarsRemaining_ = 0u;
		uint8_t genreSpecialElapsedBars_ = 0u;
		uint8_t soloLeadMuteSteps_ = 0u;
		bool railWasActive_ = false;
		float lastRailProgress_ = 0.0f;
		uint32_t unisonHitCounter_ = 0u;
		TsfGuitarExpr guitarExpr_{};

		std::array<ActiveNote, kMaxActiveNotes> activeNotes_{};
		std::array<PendingEvent, kMaxPendingEvents> pendingEvents_{};

		float bassLpfState_ = 0.0f;
		float smoothedRms_ = 0.0f;
		float smoothedBass_ = 0.0f;
		float smoothedMid_ = 0.0f;
		float smoothedHigh_ = 0.0f;
		std::array<float, kSpectrumBands> smoothedSpectrum_{};
		std::array<float, 256> waveformRing_{};
		size_t waveformWritePos_ = 0;
	};

} // namespace audio
