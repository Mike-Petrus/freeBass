#include "audio_engine/audio_engine.h"

#include <SDL3/SDL.h>
#include "tsf.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>

namespace audio {

	namespace {

		constexpr const char* kSoundFontFilename = "GeneralUser-GS.sf2";
		constexpr int kMaxSynthVoices = 96;
		constexpr float kGlobalGainDb = 0.0f;
		constexpr float kBassLpfAlpha = 0.021144f; // 1 - exp(-2*pi*150 / 44100)
		constexpr float kEnergyGain = 2.5f;
		constexpr float kAttackCoeff = 0.60f;
		constexpr float kReleaseCoeff = 0.15f;

		constexpr std::array<music::DrumPreset, AudioEngine::kDrumPresetCount> kDrumPresets = {
			music::DrumPreset::FourOnTheFloor,
			music::DrumPreset::SynthwaveDrive,
			music::DrumPreset::Breakbeat,
			music::DrumPreset::EuclideanTechno
		};

		constexpr music::SongSection SectionFromTrackIndex(uint8_t sectionIdx) noexcept {
			switch (sectionIdx & 3u) {
			case 0u: return music::SongSection::MainGroove;
			case 1u: return music::SongSection::EvolutionA;
			case 2u: return music::SongSection::EvolutionB;
			case 3u:
			default: return music::SongSection::EvolutionA;
			}
		}

		constexpr std::array<int8_t, 24> kGrooveShredMotif = {
			0, 2, 3, 4, 7, 4, 3, 2,
			4, 5, 7, 9, 11, 9, 7, 4,
			0, 4, 7, 4, 10, 7, 4, 0
		};

		constexpr std::array<int8_t, 24> kSymphonicCadenzaMotif = {
			0, 2, 4, 6, 7, 6, 4, 2,
			4, 6, 7, 9, 11, 13, 14, 11,
			7, 6, 4, 2, 4, 6, 7, 14
		};

		music::ArrangementMix MakeGenreSpecialMix(music::GenreId genre) noexcept {
			music::ArrangementMix mix{};
			switch (genre) {
			case music::GenreId::MelodicHouse:
				mix.drumsGain = 0.22f;
				mix.bassGain = 0.55f;
				mix.chordGain = 1.12f;
				mix.leadGain = 0.96f;
				mix.orchestraGain = 0.92f;
				mix.filterBias = -0.10f;
				break;
			case music::GenreId::GrooveMetal:
				mix.drumsGain = 0.92f;
				mix.bassGain = 0.85f;
				mix.chordGain = 0.25f;
				mix.leadGain = 1.15f;
				mix.orchestraGain = 0.15f;
				mix.filterBias = 0.10f;
				break;
			case music::GenreId::SymphonicMetal:
				mix.drumsGain = 0.86f;
				mix.bassGain = 0.80f;
				mix.chordGain = 0.72f;
				mix.leadGain = 1.15f;
				mix.orchestraGain = 1.22f;
				mix.filterBias = 0.12f;
				break;
			case music::GenreId::DarkTechno:
				mix.drumsGain = 1.00f;
				mix.bassGain = 1.12f;
				mix.chordGain = 0.45f;
				mix.leadGain = 1.00f;
				mix.orchestraGain = 0.10f;
				mix.filterBias = 0.15f;
				break;
			case music::GenreId::Dubstep:
			default:
				mix.drumsGain = 1.05f;
				mix.bassGain = 1.15f;
				mix.chordGain = 0.35f;
				mix.leadGain = 0.82f;
				mix.orchestraGain = 0.20f;
				mix.filterBias = 0.18f;
				break;
			}
			return mix;
		}

		// Resolves GeneralUser-GS.sf2 across explicit path, working dir, SDL_GetBasePath(),
		// and compile-time FREEBASS_ASSETS_DIR. Called on the main thread during Init() only.
		std::string ResolveSoundFontPath(const std::string& explicitPath) {
			std::error_code ec;

			if (!explicitPath.empty()) {
				const std::filesystem::path candidate(explicitPath);
				if (std::filesystem::is_regular_file(candidate, ec)) {
					return candidate.string();
				}
			}

			{
				const std::filesystem::path cwdAsset = std::filesystem::path("assets") / kSoundFontFilename;
				if (std::filesystem::is_regular_file(cwdAsset, ec)) {
					return cwdAsset.string();
				}
			}

			if (const char* basePath = SDL_GetBasePath()) {
				const std::filesystem::path baseDir(basePath);
				const std::filesystem::path baseAssets = baseDir / "assets" / kSoundFontFilename;
				if (std::filesystem::is_regular_file(baseAssets, ec)) {
					return baseAssets.string();
				}
				const std::filesystem::path baseDirect = baseDir / kSoundFontFilename;
				if (std::filesystem::is_regular_file(baseDirect, ec)) {
					return baseDirect.string();
				}
			}

#ifdef FREEBASS_ASSETS_DIR
			{
				const std::filesystem::path compileAssets = std::filesystem::path(FREEBASS_ASSETS_DIR) / kSoundFontFilename;
				if (std::filesystem::is_regular_file(compileAssets, ec)) {
					return compileAssets.string();
				}
			}
#endif

			return {};
		}

		// SDL3 real-time audio stream callback: zero heap allocations, mutexes, file I/O, or logging.
		void SDLCALL AudioStreamCallback(void* userdata, SDL_AudioStream* stream, int additional_amount, [[maybe_unused]] int total_amount) {
			if (userdata == nullptr || stream == nullptr || additional_amount <= 0) {
				return;
			}

			auto* engine = static_cast<AudioEngine*>(userdata);
			constexpr int kBytesPerFrame = AudioEngine::kChannels * static_cast<int>(sizeof(float));
			int framesRemaining = (additional_amount + kBytesPerFrame - 1) / kBytesPerFrame;

			float chunk[AudioEngine::kRenderChunkFrames * AudioEngine::kChannels];
			while (framesRemaining > 0) {
				const uint32_t framesToRender = static_cast<uint32_t>(
					(framesRemaining > static_cast<int>(AudioEngine::kRenderChunkFrames))
						? static_cast<int>(AudioEngine::kRenderChunkFrames)
						: framesRemaining);

				engine->RenderChunk(chunk, framesToRender);
				SDL_PutAudioStreamData(stream, chunk, static_cast<int>(framesToRender) * kBytesPerFrame);
				framesRemaining -= static_cast<int>(framesToRender);
			}
		}

	} // namespace

	AudioEngine::~AudioEngine() {
		Shutdown();
	}

	bool AudioEngine::Init(const std::string& soundFontPath) {
		Shutdown();

		// Optionally load SoundFont for legacy GM layering (default tsfMixGain_ == 0.0f).
		const std::string resolvedPath = ResolveSoundFontPath(soundFontPath);
		if (!resolvedPath.empty()) {
			synth_ = tsf_load_filename(resolvedPath.c_str());
			if (synth_ != nullptr) {
				tsf_set_output(synth_, TSF_STEREO_INTERLEAVED, kSampleRate, kGlobalGainDb);
				tsf_set_max_voices(synth_, kMaxSynthVoices);

				// Pre-initialize all 16 GM channels up front so the audio thread never allocates channels.
				for (int ch = 0; ch < 16; ++ch) {
					tsf_channel_set_presetnumber(synth_, ch, 0, 0);
				}
				tsf_channel_set_presetnumber(synth_, kBassChannel, 38, 0);
				tsf_channel_set_volume(synth_, kBassChannel, 0.95f);

				tsf_channel_set_presetnumber(synth_, kLeadChannel, 81, 0);
				tsf_channel_set_volume(synth_, kLeadChannel, 0.75f);

				tsf_channel_set_presetnumber(synth_, kPadChannel, 62, 0);
				tsf_channel_set_volume(synth_, kPadChannel, 0.75f);

				// Hybrid Orchestral Bus (pre-initialized at startup so audio callback never allocates)
				tsf_channel_set_presetnumber(synth_, kOrchStringsChannel, 48, 0);        // String Ensemble 1
				tsf_channel_set_volume(synth_, kOrchStringsChannel, 0.95f);
				tsf_channel_set_pan(synth_, kOrchStringsChannel, 0.42f);

				tsf_channel_set_presetnumber(synth_, kOrchTremoloStringsChannel, 44, 0); // Tremolo Strings
				tsf_channel_set_volume(synth_, kOrchTremoloStringsChannel, 0.98f);
				tsf_channel_set_pan(synth_, kOrchTremoloStringsChannel, 0.58f);

				tsf_channel_set_presetnumber(synth_, kOrchChoirChannel, 52, 0);          // Choir Aahs
				tsf_channel_set_volume(synth_, kOrchChoirChannel, 0.96f);
				tsf_channel_set_pan(synth_, kOrchChoirChannel, 0.52f);

				tsf_channel_set_presetnumber(synth_, kOrchBrassChannel, 61, 0);          // Brass Section
				tsf_channel_set_volume(synth_, kOrchBrassChannel, 0.98f);
				tsf_channel_set_pan(synth_, kOrchBrassChannel, 0.46f);

				tsf_channel_set_presetnumber(synth_, kOrchTimpaniChannel, 47, 0);        // Timpani
				tsf_channel_set_volume(synth_, kOrchTimpaniChannel, 1.00f);
				tsf_channel_set_pan(synth_, kOrchTimpaniChannel, 0.50f);

				tsf_channel_set_presetnumber(synth_, kOrchMarcatoStringsChannel, 45, 0); // Pizzicato Strings (instant attack)
				tsf_channel_set_volume(synth_, kOrchMarcatoStringsChannel, 0.92f);
				tsf_channel_set_pan(synth_, kOrchMarcatoStringsChannel, 0.50f);

				tsf_channel_set_presetnumber(synth_, kOrchSynthStringsChannel, 50, 0);   // Synth Strings 1 (bright ostinato)
				tsf_channel_set_volume(synth_, kOrchSynthStringsChannel, 0.86f);
				tsf_channel_set_pan(synth_, kOrchSynthStringsChannel, 0.54f);

				tsf_channel_set_presetnumber(synth_, music::kDrumChannel, 0, 1);
				tsf_channel_set_volume(synth_, music::kDrumChannel, 1.0f);

				// Dedicated Sampled Electric Guitar instance (rendered separately through DSP tube amp + cabinet EQ)
				guitarSynth_ = tsf_copy(synth_);
				if (guitarSynth_ != nullptr) {
					tsf_set_output(guitarSynth_, TSF_STEREO_INTERLEAVED, kSampleRate, kGlobalGainDb);
					tsf_set_max_voices(guitarSynth_, 32);
					for (int ch = 0; ch < 16; ++ch) {
						tsf_channel_set_presetnumber(guitarSynth_, ch, 0, 0);
					}
					tsf_channel_set_presetnumber(guitarSynth_, kGuitarOverdriveChannel, 29, 0);   // Overdriven Guitar
					tsf_channel_set_volume(guitarSynth_, kGuitarOverdriveChannel, 1.0f);
					tsf_channel_set_pitchrange(guitarSynth_, kGuitarOverdriveChannel, 2.0f);

					tsf_channel_set_presetnumber(guitarSynth_, kGuitarDistortionChannel, 30, 0);  // Distortion Guitar
					tsf_channel_set_volume(guitarSynth_, kGuitarDistortionChannel, 1.0f);
					tsf_channel_set_pitchrange(guitarSynth_, kGuitarDistortionChannel, 2.0f);
				}

				// Dedicated Sampled Electric Bass instance for GrooveMetal & SymphonicMetal (GM 34: Picked Bass)
				bassSynth_ = tsf_copy(synth_);
				if (bassSynth_ != nullptr) {
					tsf_set_output(bassSynth_, TSF_STEREO_INTERLEAVED, kSampleRate, kGlobalGainDb);
					tsf_set_max_voices(bassSynth_, 12);
					for (int ch = 0; ch < 16; ++ch) {
						tsf_channel_set_presetnumber(bassSynth_, ch, 0, 0);
					}
					tsf_channel_set_presetnumber(bassSynth_, kMetalBassChannel, 34, 0); // Electric Bass (pick)
					tsf_channel_set_volume(bassSynth_, kMetalBassChannel, 1.0f);
				}
			}
		}

		// Pre-initialize static genre pack library on the main thread before starting the audio callback.
		InitSequencerState(music::GenreId::DarkTechno);

		SDL_AudioSpec spec{};
		spec.format = SDL_AUDIO_F32;
		spec.channels = kChannels;
		spec.freq = kSampleRate;

		stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, AudioStreamCallback, this);
		if (stream_ == nullptr) {
			std::cerr << "[AudioEngine] SDL_OpenAudioDeviceStream failed: " << SDL_GetError()
					  << ". Continuing without audio.\n";
			if (bassSynth_ != nullptr) {
				tsf_close(bassSynth_);
				bassSynth_ = nullptr;
			}
			if (guitarSynth_ != nullptr) {
				tsf_close(guitarSynth_);
				guitarSynth_ = nullptr;
			}
			if (synth_ != nullptr) {
				tsf_close(synth_);
				synth_ = nullptr;
			}
			return false;
		}

		if (!SDL_ResumeAudioStreamDevice(stream_)) {
			std::cerr << "[AudioEngine] SDL_ResumeAudioStreamDevice failed: " << SDL_GetError()
					  << ". Continuing without audio.\n";
			SDL_DestroyAudioStream(stream_);
			stream_ = nullptr;
			if (bassSynth_ != nullptr) {
				tsf_close(bassSynth_);
				bassSynth_ = nullptr;
			}
			if (guitarSynth_ != nullptr) {
				tsf_close(guitarSynth_);
				guitarSynth_ = nullptr;
			}
			if (synth_ != nullptr) {
				tsf_close(synth_);
				synth_ = nullptr;
			}
			return false;
		}

		audioReady_ = true;
		return true;
	}

	void AudioEngine::InitOffline(music::GenreId genre) noexcept {
		Shutdown();
		InitSequencerState(genre);
	}

	void AudioEngine::InitSequencerState(music::GenreId genre) noexcept {
		activeGenre_ = genre;
		activeSection_ = music::SongSection::MainGroove;
		songDirector_.Reset(activeGenre_);
		const music::GenrePack& initialPack = songDirector_.ActivePack();
		const music::SectionArrangement& initialSection = initialPack.Section(activeSection_);

		commandQueue_.Reset();
		clock_ = music::BpmClock(static_cast<double>(kSampleRate), initialPack.bpm);
		activeKey_ = songDirector_.ActiveKey();
		activeChordIndex_ = 0;
		chordBarCounter_ = 0;
		activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
		drumPattern_ = songDirector_.ActiveDrums();
		arpeggiator_.SetMode(music::ArpMode::UpDown);
		arpeggiator_.SetOctaveSpan(2);
		autoArp_.SetMode(music::ArpMode::UpDown);
		autoArp_.SetOctaveSpan(2);
		RebuildArpChord();
		playing_ = true;
		failMode_ = false;
		intensityLayer_ = 0;
		arpRemainingSteps_ = 0;
		trackSection_ = 0;
		activeArpMotifIndex_ = 0;
		activeFillIndex_ = 0;
		prevBreakdownPhase_ = kBreakdownPhaseNone;
		customDrumPresetOverride_ = false;
		fillPendingOnNextBar_ = false;
		fillActiveThisBar_ = false;
		fillMelodicHint_ = false;
		sigBreakPending_ = false;
		sigBreakActive_ = false;
		sigBreakIdx_ = 0;
		sigBreakBar_ = 0;
		sectionBarStep_ = 0;
		staggeredPayoffCounter_ = 0;
		spotlightFillStepsRemaining_ = 0;
		spotlightFillStepIdx_ = 0;
		spotlightFillPatternIdx_ = 0;
		spotlightFillType_ = FillSpotlightType::Drum;
		spotlightFillBrief_ = false;
		spotlightFillPending_ = false;
		pendingSpotlightFillType_ = FillSpotlightType::Drum;
		pendingSpotlightFillBrief_ = false;
		pendingSpotlightTargetStep_ = 0u;
		gateCompletionPendingOnBar_ = false;
		buildUnlockedFullGroove_ = false;
		pendingBreakdownExit_ = false;
		leadFlourishStepsRemaining_ = 0u;
		leadFlourishStepIdx_ = 0u;
		genreSpecialActive_ = false;
		genreSpecialEndPending_ = false;
		genreSpecialGenre_ = genre;
		genreSpecialBarsRemaining_ = 0u;
		genreSpecialElapsedBars_ = 0u;
		soloLeadMuteSteps_ = 0u;
		railWasActive_ = false;
		lastRailProgress_ = 0.0f;
		unisonHitCounter_ = 0u;
		guitarExpr_ = TsfGuitarExpr{};

		dspSynth_.ApplyGenreProfile(activeGenre_);
		dspSynth_.SetSectionFilterOpenness(initialSection.filterOpenness);
		dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
		dspSynth_.SetIntensityLayer(0, true);
		dspSynth_.Reset();

		activeNotes_.fill(ActiveNote{});
		pendingEvents_.fill(PendingEvent{});
		bassLpfState_ = 0.0f;
		smoothedRms_ = 0.0f;
		smoothedBass_ = 0.0f;
		smoothedMid_ = 0.0f;
		smoothedHigh_ = 0.0f;
		smoothedSpectrum_.fill(0.0f);
		waveformRing_.fill(0.0f);
		waveformWritePos_ = 0;

		dspSynth_.SetDubstepCleanSubOnly(false);

		AudioTelemetry initialTelemetry{};
		initialTelemetry.bpm = clock_.Bpm();
		initialTelemetry.activeGenre = static_cast<uint8_t>(activeGenre_);
		initialTelemetry.activeChordProgLength = songDirector_.ActiveProgression().length;
		initialTelemetry.activeChordIndex = 0;
		initialTelemetry.activeKeyRoot = static_cast<uint8_t>(activeKey_.root);
		initialTelemetry.activeKeyScale = static_cast<uint8_t>(activeKey_.scale);
		initialTelemetry.songMode = static_cast<uint8_t>(songDirector_.CurrentSongMode());
		initialTelemetry.buildStage = songDirector_.BuildStage();
		telemetryBuffer_.Reset(initialTelemetry);
	}

	void AudioEngine::Shutdown() {
		// Destroy stream first so the audio callback cannot run after synth_ is freed.
		if (stream_ != nullptr) {
			SDL_DestroyAudioStream(stream_);
			stream_ = nullptr;
		}
		if (bassSynth_ != nullptr) {
			tsf_close(bassSynth_);
			bassSynth_ = nullptr;
		}
		if (guitarSynth_ != nullptr) {
			tsf_close(guitarSynth_);
			guitarSynth_ = nullptr;
		}
		if (synth_ != nullptr) {
			tsf_close(synth_);
			synth_ = nullptr;
		}
		audioReady_ = false;
	}

	void AudioEngine::SetPlaying(bool playing) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetPlaying;
		cmd.flag = playing;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetBpm(double bpm) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetBpm;
		cmd.doubleValue = bpm;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetKey(music::Key key) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetKey;
		cmd.key = key;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetChordDegree(int degree) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetChordDegree;
		cmd.intValue = degree;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetDrumPreset(size_t index) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetDrumPreset;
		cmd.intValue = static_cast<int>(index % kDrumPresetCount);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetIntensityLayer(uint8_t layer) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetIntensityLayer;
		cmd.intValue = static_cast<int>(ClampIntensityLayer(static_cast<int>(layer)));
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerFailPulse() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerFailPulse;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerDashWhoosh(bool onBeat) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerDashWhoosh;
		cmd.flag = onBeat;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetDroneState(bool active, int chordDegree, float swellTarget) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetDroneState;
		cmd.flag = active;
		cmd.intValue = chordDegree;
		cmd.floatValue = std::clamp(swellTarget, 0.0f, 1.0f);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerTrackEvolution(uint8_t sectionIndex) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerTrackEvolution;
		cmd.intValue = static_cast<int>(sectionIndex % kTrackSectionCount);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerBreakdown() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerBreakdown;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetGenre(music::GenreId genre) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetGenre;
		cmd.intValue = static_cast<int>(genre);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetArpMotif(uint8_t motifIndex) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetArpMotif;
		cmd.intValue = static_cast<int>(motifIndex % music::kArpMotifCount);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerGenreFill() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerGenreFill;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerSignatureBreak() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerSignatureBreak;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetTsfMixGain(float gain) noexcept {
		tsfMixGain_ = std::clamp(gain, 0.0f, 1.0f);
	}

	void AudioEngine::TriggerStaggeredGateStep(int chordDegree, uint8_t stepIndex, uint8_t totalSteps) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerStaggeredGateStep;
		cmd.intValue = chordDegree;
		cmd.stepCount = stepIndex;
		cmd.durationSixteenths = (totalSteps > 0u) ? totalSteps : 1u;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetRailModulation(bool active, float progress01) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetRailModulation;
		cmd.flag = active;
		cmd.floatValue = std::isfinite(progress01) ? std::clamp(progress01, 0.0f, 1.0f) : 0.0f;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerBarrierChoice(bool dashedThrough) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerBarrierChoice;
		cmd.flag = dashedThrough;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerHeavyDestroyFill(bool melodicFill) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerHeavyDestroyFill;
		cmd.flag = melodicFill;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerSpotlightFill(FillSpotlightType type) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerSpotlightFill;
		cmd.intValue = static_cast<int>(type);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::EnterLockInBuild(bool evolveNewRiff) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::EnterLockInBuild;
		cmd.flag = evolveNewRiff;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::EnterEvolutionBridge() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::EnterEvolutionBridge;
		cmd.flag = true;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::CommitBuildGate(music::BuildLaneStyle style, bool laneSwitched) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::CommitBuildGate;
		cmd.buildStyle = style;
		cmd.flag = laneSwitched;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerBuildRhythmHit(music::BuildLaneStyle style, uint8_t subdivisionIndex) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerBuildRhythmHit;
		cmd.buildStyle = style;
		cmd.stepCount = subdivisionIndex;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerUnisonBreak() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerUnisonBreak;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::CommitRecordedRiff(const music::RecordedRiffPattern& riff) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::CommitRecordedRiff;
		cmd.recordedRiff = riff;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerLeadFlourishGate() noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerLeadFlourishGate;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::SetGenreSpecialActive(bool active, music::GenreId genre) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::SetGenreSpecialActive;
		cmd.flag = active;
		cmd.intValue = static_cast<int>(genre);
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerSoloRibbonNote(uint8_t noteIndex, bool hit, uint8_t midiNote, bool isSustainedClimax) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerSoloRibbonNote;
		cmd.stepCount = noteIndex;
		cmd.flag = hit;
		cmd.midiNote = midiNote;
		cmd.durationSixteenths = isSustainedClimax ? 6u : 2u;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerBuildNote(uint8_t midiNote,
									   music::GateGroupRole role,
									   bool palmMute,
									   uint8_t velocity) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerBuildNote;
		cmd.midiNote = midiNote;
		cmd.gateRole = role;
		cmd.flag = palmMute;
		cmd.velocity = velocity;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerQuantizedNote(uint8_t channel,
										   uint8_t midiNote,
										   uint8_t velocity,
										   uint8_t durationSixteenths,
										   music::GridDivision div) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerQuantizedNote;
		cmd.channel = channel;
		cmd.midiNote = midiNote;
		cmd.velocity = velocity;
		cmd.durationSixteenths = (durationSixteenths > 0u) ? durationSixteenths : 1u;
		cmd.division = div;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerQuantizedChordStab(int degree, music::GridDivision div) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerQuantizedChordStab;
		cmd.intValue = degree;
		cmd.division = div;
		commandQueue_.Push(cmd);
	}

	void AudioEngine::TriggerQuantizedArpBurst(uint8_t stepCount, music::GridDivision div) noexcept {
		AudioCommand cmd{};
		cmd.type = AudioCommandType::TriggerQuantizedArpBurst;
		cmd.stepCount = stepCount;
		cmd.division = div;
		commandQueue_.Push(cmd);
	}

	AudioTelemetry AudioEngine::ReadTelemetry() const noexcept {
		return telemetryBuffer_.Read();
	}

	void AudioEngine::RenderChunk(float* outStereo, uint32_t chunkFrames) noexcept {
		if (outStereo == nullptr || chunkFrames == 0u) {
			return;
		}

		ProcessCommands();

		std::array<music::StepEvent, 16> stepEvents{};
		size_t stepEventCount = 0;
		if (playing_) {
			stepEventCount = clock_.Advance(chunkFrames, stepEvents);
		}

		uint32_t cursor = 0;
		size_t nextStepIdx = 0;
		float tsfChunk[kRenderChunkFrames * kChannels];
		float tsfGuitarChunk[kRenderChunkFrames * kChannels];
		float tsfBassChunk[kRenderChunkFrames * kChannels];

		while (cursor < chunkFrames) {
			// Advance step index past any already-processed events
			while (nextStepIdx < stepEventCount && stepEvents[nextStepIdx].frameOffset < cursor) {
				++nextStepIdx;
			}
			const bool hasStepAtCursor =
				(nextStepIdx < stepEventCount && stepEvents[nextStepIdx].frameOffset == cursor);

			// 1. Fire any beat-quantized pending events whose sample countdown hit zero
			for (PendingEvent& ev : pendingEvents_) {
				if (ev.active && ev.delaySamples == 0ull) {
					ExecutePendingEvent(ev, hasStepAtCursor);
					ev.active = false;
				}
			}

			// 2. Fire any 16th-note sequencer step events at this exact frame offset
			while (nextStepIdx < stepEventCount && stepEvents[nextStepIdx].frameOffset == cursor) {
				HandleStepEvent(stepEvents[nextStepIdx]);
				++nextStepIdx;
			}

			// 3. Turn off any active notes whose sample duration just expired
			for (ActiveNote& note : activeNotes_) {
				if (note.active && note.remainingSamples == 0u) {
					if (note.isGuitarSynth) {
						if (guitarSynth_ != nullptr) {
							tsf_channel_note_off(guitarSynth_, static_cast<int>(note.channel), static_cast<int>(note.note));
						}
					} else if (note.isBassSynth) {
						dspSynth_.NoteOffMetalBass(note.note);
						if (bassSynth_ != nullptr) {
							tsf_channel_note_off(bassSynth_, static_cast<int>(note.channel), static_cast<int>(note.note));
						}
					} else {
						if (note.channel <= kPadChannel) {
							dspSynth_.NoteOff(note.channel, note.note);
						}
						if (synth_ != nullptr) {
							tsf_channel_note_off(synth_, static_cast<int>(note.channel), static_cast<int>(note.note));
						}
					}
					note.active = false;
					note.isGuitarSynth = false;
					note.isBassSynth = false;
				}
			}

			// 4. Determine the next sample split within this chunk
			uint32_t nextSplit = chunkFrames - cursor;

			if (nextStepIdx < stepEventCount) {
				const uint32_t distToStep = stepEvents[nextStepIdx].frameOffset - cursor;
				if (distToStep > 0u && distToStep < nextSplit) {
					nextSplit = distToStep;
				}
			}

			for (const PendingEvent& ev : pendingEvents_) {
				if (ev.active && ev.delaySamples > 0ull && ev.delaySamples < static_cast<uint64_t>(nextSplit)) {
					nextSplit = static_cast<uint32_t>(ev.delaySamples);
				}
			}

			for (const ActiveNote& note : activeNotes_) {
				if (note.active && note.remainingSamples > 0u && note.remainingSamples < nextSplit) {
					nextSplit = note.remainingSamples;
				}
			}

			// 5. Render optional Hybrid Orchestral Bus, Sampled TSF Guitar Bus & Metal Bass Bus ONLY when active
			float* sliceOut = outStereo + (cursor * kChannels);
			const uint32_t capped = (nextSplit <= kRenderChunkFrames) ? nextSplit : kRenderChunkFrames;
			const bool hasActiveTsf = (synth_ != nullptr && tsf_active_voice_count(synth_) > 0);
			const float* orchPtr = nullptr;
			float orchGain = 0.0f;
			if (hasActiveTsf) {
				tsf_render_float(synth_, tsfChunk, static_cast<int>(capped), 0);
				orchPtr = tsfChunk;
				const float genreOrchGain = (activeGenre_ == music::GenreId::SymphonicMetal) ? 2.0f : 1.05f;
				orchGain = std::max(genreOrchGain, tsfMixGain_);
			}

			UpdateGuitarPitchWheel(capped);
			const bool hasActiveGuitar = (guitarSynth_ != nullptr && tsf_active_voice_count(guitarSynth_) > 0);
			const float* guitarPtr = nullptr;
			float guitarGain = 0.0f;
			if (hasActiveGuitar) {
				tsf_render_float(guitarSynth_, tsfGuitarChunk, static_cast<int>(capped), 0);
				guitarPtr = tsfGuitarChunk;
				guitarGain = (activeGenre_ == music::GenreId::GrooveMetal) ? 1.15f : 1.05f;
			}

			const bool hasActiveBass = (bassSynth_ != nullptr && tsf_active_voice_count(bassSynth_) > 0);
			const float* bassPtr = nullptr;
			float bassGain = 0.0f;
			if (hasActiveBass) {
				tsf_render_float(bassSynth_, tsfBassChunk, static_cast<int>(capped), 0);
				bassPtr = tsfBassChunk;
				bassGain = (activeGenre_ == music::GenreId::GrooveMetal) ? 1.25f : 1.15f;
			}

			dspSynth_.Render(sliceOut, nextSplit, orchPtr, orchGain, guitarPtr, guitarGain, bassPtr, bassGain);

			cursor += nextSplit;
			for (PendingEvent& ev : pendingEvents_) {
				if (ev.active) {
					ev.delaySamples = (ev.delaySamples >= nextSplit) ? (ev.delaySamples - nextSplit) : 0ull;
				}
			}
			for (ActiveNote& note : activeNotes_) {
				if (note.active) {
					note.remainingSamples = (note.remainingSamples >= nextSplit) ? (note.remainingSamples - nextSplit) : 0u;
				}
			}
		}

		PublishTelemetry(outStereo, chunkFrames);
	}

	void AudioEngine::ProcessCommands() noexcept {
		const bool atStartupDownbeat = (clock_.CurrentGlobalStep() == 0ull && clock_.CurrentStepInBar() == 0u);
		AudioCommand cmd{};
		while (commandQueue_.Pop(cmd)) {
			switch (cmd.type) {
			case AudioCommandType::SetPlaying:
				playing_ = cmd.flag;
				if (!playing_) {
					StopAllActiveNotes();
					pendingEvents_.fill(PendingEvent{});
					arpRemainingSteps_ = 0;
					dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
				}
				break;

			case AudioCommandType::SetBpm:
				clock_.SetBpm(cmd.doubleValue);
				dspSynth_.SetBpm(clock_.Bpm());
				break;

			case AudioCommandType::SetKey:
				songDirector_.SetKey(cmd.key);
				activeKey_ = songDirector_.ActiveKey();
				RebuildArpChord();
				break;

			case AudioCommandType::SetChordDegree:
				if (!IsBreakdownActive()) {
					activeChordDegree_ = cmd.intValue;
					RebuildArpChord();
				}
				break;

			case AudioCommandType::SetDrumPreset: {
				const size_t idx = static_cast<size_t>(cmd.intValue >= 0 ? cmd.intValue : 0) % kDrumPresetCount;
				drumPattern_ = music::MakeDrumPreset(kDrumPresets[idx]);
				customDrumPresetOverride_ = true;
				break;
			}

			case AudioCommandType::SetIntensityLayer:
				intensityLayer_ = ClampIntensityLayer(cmd.intValue);
				buildUnlockedFullGroove_ = false;
				failMode_ = false;
				if (!IsBreakdownActive()) {
					dspSynth_.SetIntensityLayer(intensityLayer_);
				}
				break;

			case AudioCommandType::TriggerFailPulse: {
				failMode_ = true;
				intensityLayer_ = 0;
				buildUnlockedFullGroove_ = false;
				spotlightFillStepsRemaining_ = 0;
				spotlightFillPending_ = false;
				gateCompletionPendingOnBar_ = false;
				genreSpecialActive_ = false;
				genreSpecialEndPending_ = false;
				genreSpecialBarsRemaining_ = 0u;
				genreSpecialElapsedBars_ = 0u;
				soloLeadMuteSteps_ = 0u;
				dspSynth_.ClearSpotlightMode();
				dspSynth_.SetIntensityLayer(0);
				dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
				dspSynth_.CancelBreakdown();
				dspSynth_.SetDubstepCleanSubOnly(false);
				arpRemainingSteps_ = 0;
				for (PendingEvent& ev : pendingEvents_) {
					if (ev.active && ev.type == PendingEventType::ArpBurst) {
						ev.active = false;
					}
				}
				const music::MidiNote subRoot = music::DegreeToMidi(activeKey_, activeChordDegree_, 1);
				TriggerNote(kBassChannel, subRoot, 105u, DurationFromSixteenths(6.0));
				TriggerNote(music::kDrumChannel, music::kKick, 112u, DurationFromSixteenths(2.0));
				break;
			}

			case AudioCommandType::TriggerDashWhoosh:
				dspSynth_.TriggerDashWhoosh(cmd.flag);
				break;

			case AudioCommandType::SetDroneState:
				if (IsBreakdownActive()) {
					dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
				} else {
					dspSynth_.SetDroneChord(cmd.flag, activeKey_, cmd.intValue, cmd.floatValue);
				}
				break;

			case AudioCommandType::TriggerTrackEvolution: {
				const uint8_t targetSec = static_cast<uint8_t>(cmd.intValue & 3);
				if (!IsBreakdownActive()) {
					songDirector_.QueueTransition(music::PendingTransitionType::TrackEvolution,
												  clock_.CurrentStepInBar(),
												  targetSec);
				}
				break;
			}

			case AudioCommandType::TriggerBreakdown:
				if (atStartupDownbeat || !playing_) {
					failMode_ = false;
					fillPendingOnNextBar_ = false;
					fillActiveThisBar_ = false;
					sigBreakPending_ = false;
					sigBreakActive_ = false;
					spotlightFillStepsRemaining_ = 0;
					spotlightFillPending_ = false;
					gateCompletionPendingOnBar_ = false;
					buildUnlockedFullGroove_ = false;
					pendingBreakdownExit_ = false;
					leadFlourishStepsRemaining_ = 0u;
					genreSpecialActive_ = false;
					genreSpecialEndPending_ = false;
					genreSpecialBarsRemaining_ = 0u;
					genreSpecialElapsedBars_ = 0u;
					soloLeadMuteSteps_ = 0u;
					dspSynth_.ClearSpotlightMode();
					dspSynth_.SetDubstepCleanSubOnly(false);
					prevBreakdownPhase_ = kBreakdownPhaseNone;
					songDirector_.SelectNextBreakdown();
					songDirector_.EnterBreakdown();
					dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
					dspSynth_.SetIntensityLayer(4u);
					dspSynth_.TriggerBreakdown();
				} else if (!IsBreakdownActive()) {
					songDirector_.QueueTransition(music::PendingTransitionType::BreakdownStart,
												  clock_.CurrentStepInBar());
				}
				break;

			case AudioCommandType::SetGenre: {
				const size_t gIdx = static_cast<size_t>(cmd.intValue >= 0 ? cmd.intValue : 0);
				activeGenre_ = music::GenreFromIndex(gIdx);
				activeSection_ = music::SongSection::MainGroove;
				trackSection_ = 0u;
				activeArpMotifIndex_ = 0u;
				activeFillIndex_ = 0u;
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				sectionBarStep_ = 0u;
				staggeredPayoffCounter_ = 0u;
				customDrumPresetOverride_ = false;
				fillPendingOnNextBar_ = false;
				fillActiveThisBar_ = false;
				fillMelodicHint_ = false;
				sigBreakPending_ = false;
				sigBreakActive_ = false;
				sigBreakIdx_ = 0u;
				sigBreakBar_ = 0u;
				spotlightFillStepsRemaining_ = 0u;
				spotlightFillStepIdx_ = 0u;
				spotlightFillPatternIdx_ = 0u;
				spotlightFillBrief_ = false;
				spotlightFillPending_ = false;
				gateCompletionPendingOnBar_ = false;
				buildUnlockedFullGroove_ = false;
				pendingBreakdownExit_ = false;
				leadFlourishStepsRemaining_ = 0u;
				leadFlourishStepIdx_ = 0u;
				genreSpecialActive_ = false;
				genreSpecialEndPending_ = false;
				genreSpecialGenre_ = activeGenre_;
				genreSpecialBarsRemaining_ = 0u;
				genreSpecialElapsedBars_ = 0u;
				soloLeadMuteSteps_ = 0u;
				railWasActive_ = false;
				lastRailProgress_ = 0.0f;
				failMode_ = false;
				prevBreakdownPhase_ = kBreakdownPhaseNone;
				dspSynth_.ClearSpotlightMode();
				dspSynth_.CancelBreakdown();
				dspSynth_.SetRailModulation(false, 0.0f);
				StopAllActiveNotes();

				songDirector_.SetGenre(activeGenre_);
				const music::GenrePack& pack = songDirector_.ActivePack();
				const music::SectionArrangement& sec = pack.Section(activeSection_);
				clock_.SetBpm(pack.bpm);
				activeKey_ = songDirector_.ActiveKey();
				drumPattern_ = songDirector_.ActiveDrums();
				activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
				dspSynth_.ApplyGenreProfile(activeGenre_);
				dspSynth_.SetSectionFilterOpenness(sec.filterOpenness);
				dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
				dspSynth_.SetDubstepCleanSubOnly(false);
				dspSynth_.SetDoubleBassKickMode(false);
				RebuildArpChord();
				break;
			}

			case AudioCommandType::SetArpMotif:
				activeArpMotifIndex_ = static_cast<uint8_t>(
					(cmd.intValue >= 0 ? cmd.intValue : 0) % static_cast<int>(music::kArpMotifCount));
				break;

			case AudioCommandType::TriggerGenreFill:
				if (!IsBreakdownActive()) {
					songDirector_.QueueTurnaroundFill(false);
					fillPendingOnNextBar_ = true;
					activeFillIndex_ = songDirector_.FillIndex();
				}
				break;

			case AudioCommandType::TriggerSignatureBreak:
				if (!IsBreakdownActive() && !sigBreakActive_) {
					if (atStartupDownbeat || !playing_) {
						sigBreakIdx_ = songDirector_.TriggerSignatureBreak();
						sigBreakPending_ = true;
					} else {
						songDirector_.QueueTransition(music::PendingTransitionType::SignatureBreak,
													  clock_.CurrentStepInBar());
					}
				}
				break;

			case AudioCommandType::EnterLockInBuild:
				if (!IsBreakdownActive()) {
					failMode_ = false;
					sigBreakPending_ = false;
					sigBreakActive_ = false;
					spotlightFillStepsRemaining_ = 0u;
					spotlightFillPending_ = false;
					gateCompletionPendingOnBar_ = false;
					buildUnlockedFullGroove_ = false;
					pendingBreakdownExit_ = false;
					leadFlourishStepsRemaining_ = 0u;
					leadFlourishStepIdx_ = 0u;
					genreSpecialActive_ = false;
					genreSpecialEndPending_ = false;
					genreSpecialBarsRemaining_ = 0u;
					genreSpecialElapsedBars_ = 0u;
					soloLeadMuteSteps_ = 0u;
					dspSynth_.ClearSpotlightMode();
					songDirector_.EnterLockInBuild(cmd.flag);
					activeKey_ = songDirector_.ActiveKey();
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
					const music::BuildStageProfile& stageProf = songDirector_.ActiveBuildStageProfile();
					dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
					dspSynth_.SetSectionFilterOpenness(stageProf.filterOpenness);
					dspSynth_.SetDubstepCleanSubOnly(activeGenre_ == music::GenreId::Dubstep && stageProf.cleanSubOnly);
					RebuildArpChord();
				}
				break;

			case AudioCommandType::EnterEvolutionBridge:
				if (!IsBreakdownActive()) {
					if (atStartupDownbeat || !playing_ || cmd.flag == false) {
						failMode_ = false;
						sigBreakPending_ = false;
						sigBreakActive_ = false;
						spotlightFillStepsRemaining_ = 0u;
						spotlightFillPending_ = false;
						gateCompletionPendingOnBar_ = false;
						buildUnlockedFullGroove_ = false;
						pendingBreakdownExit_ = false;
						leadFlourishStepsRemaining_ = 0u;
						leadFlourishStepIdx_ = 0u;
						genreSpecialActive_ = false;
						genreSpecialEndPending_ = false;
						genreSpecialBarsRemaining_ = 0u;
						genreSpecialElapsedBars_ = 0u;
						soloLeadMuteSteps_ = 0u;
						dspSynth_.ClearSpotlightMode();
						songDirector_.EnterEvolutionBridge();
						activeKey_ = songDirector_.ActiveKey();
						drumPattern_ = songDirector_.ActiveDrums();
						activeChordIndex_ = 0u;
						chordBarCounter_ = 0u;
						activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
						dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
						dspSynth_.SetSectionFilterOpenness(0.58f);
						dspSynth_.SetDubstepCleanSubOnly(false);
						RebuildArpChord();
					} else {
						songDirector_.QueueTransition(music::PendingTransitionType::EnterEvolutionBridge,
													  clock_.CurrentStepInBar());
					}
				}
				break;

			case AudioCommandType::CommitBuildGate:
				if (!IsBreakdownActive()) {
					failMode_ = false;
					songDirector_.CommitBuildGate(cmd.buildStyle, cmd.flag);
					if (songDirector_.IsBuildUnlockPending()) {
						songDirector_.ExtendUnlockPickupIfLate(clock_.CurrentStepInBar());
					}
					activeKey_ = songDirector_.ActiveKey();
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(activeChordIndex_);
					const music::BuildStageProfile& stageProf = songDirector_.ActiveBuildStageProfile();
					const bool evoBridge = songDirector_.IsEvolutionBridgeActive();
					const float bridgeOpen = std::clamp(0.58f + static_cast<float>(songDirector_.BuildStepsCommitted()) * 0.14f, 0.58f, 0.90f);
					dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
					dspSynth_.SetSectionFilterOpenness(evoBridge ? bridgeOpen : stageProf.filterOpenness);
					dspSynth_.SetDubstepCleanSubOnly(!evoBridge && activeGenre_ == music::GenreId::Dubstep && stageProf.cleanSubOnly);
					RebuildArpChord();

					// Audible gate lock-in punctuation matching active genre and stage progression
					const uint8_t ackDrum = songDirector_.IsBuildUnlockPending() ? music::kCrash : music::kClap;
					TriggerNote(music::kDrumChannel, ackDrum, songDirector_.IsBuildUnlockPending() ? 116u : 98u, DurationFromSixteenths(2.0));
					if (cmd.flag || cmd.buildStyle == music::BuildLaneStyle::ChordShift || cmd.buildStyle == music::BuildLaneStyle::LeadFlourish) {
						const music::MidiNote motifNote = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 4);
						TriggerNote(kLeadChannel, motifNote, 94u, DurationFromSixteenths(1.5));
					}
				}
				break;

			case AudioCommandType::TriggerBuildRhythmHit:
				if (!IsBreakdownActive()) {
					const bool isMetal = (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal);
					if (cmd.buildStyle == music::BuildLaneStyle::LeadFlourish) {
						const uint8_t remSteps = static_cast<uint8_t>(16u - (clock_.CurrentStepInBar() & 15u));
						leadFlourishStepsRemaining_ = std::clamp<uint8_t>(remSteps, 8u, 16u);
						leadFlourishStepIdx_ = 0u;
						dspSynth_.ChokeSustainForStopTime();
						ChokeTsfGuitarNotes();
						ChokeTsfBassNotes();
						const music::MidiNote leadHit = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 5);
						if (isMetal) {
							TriggerGuitarLeadNote(leadHit, 118u, DurationFromSixteenths(2.0), true, true);
						} else {
							TriggerNote(kLeadChannel, leadHit, 118u, DurationFromSixteenths(2.0));
						}
						break;
					}
					const bool isComplex = (cmd.buildStyle != music::BuildLaneStyle::Straight);
					const uint8_t subIdx = cmd.stepCount;
					const std::array<int, 3> complexIntervals = { 0, 4, 7 };
					const uint8_t triIdx = (subIdx > 0u) ? static_cast<uint8_t>((subIdx - 1u) % complexIntervals.size()) : 0u;
					const int degreeOffset = isComplex ? complexIntervals[triIdx] : 0;

					if (isComplex) {
						// Crisp triplet/syncopated sub-gate rhythmic chug or stab
						const music::MidiNote subBassMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + (subIdx >= 3u ? 4 : 0), 2);
						const music::MidiNote stabMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + degreeOffset, 4);
						TriggerBassNote(subBassMidi, 108u, DurationFromSixteenths(1.15), true, isMetal, music::WobbleRate::None, isMetal);
						if (!isMetal) {
							dspSynth_.NoteOnForegroundStab(stabMidi, static_cast<uint8_t>(std::min<int>(106, 88 + static_cast<int>(triIdx) * 6)));
						}
						TriggerNote(music::kDrumChannel,
									(triIdx == 0u) ? music::kSnare : music::kClosedHat,
									static_cast<uint8_t>((triIdx == 0u) ? 98u : 92u),
									DurationFromSixteenths(0.8));
						if (activeGenre_ == music::GenreId::SymphonicMetal) {
							TriggerOrchestralNote(kOrchMarcatoStringsChannel, stabMidi, 96u, DurationFromSixteenths(1.0));
						}
					} else {
						// Simple quarter-note lane: broad sustained chord stab + heavy low root punch
						const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
						const music::Chord voiced = music::SpreadVoicing(baseChord);
						const music::MidiNote rootMidi = music::DegreeToMidi(activeKey_, activeChordDegree_, 2);
						TriggerBassNote(rootMidi, 112u, DurationFromSixteenths(3.2), !isMetal, isMetal, music::WobbleRate::None, isMetal);
						TriggerNote(music::kDrumChannel, music::kOpenHat, 88u, DurationFromSixteenths(2.0));
						if (!isMetal) {
							for (uint8_t c = 0; c < voiced.count; ++c) {
								dspSynth_.NoteOnForegroundStab(voiced.notes[c], 96u);
								TriggerNote(kPadChannel, voiced.notes[c], 82u, DurationFromSixteenths(4.0));
								if (activeGenre_ == music::GenreId::MelodicHouse) {
									TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[c], 86u, DurationFromSixteenths(4.5));
								}
							}
						} else if (activeGenre_ == music::GenreId::SymphonicMetal) {
							for (uint8_t c = 0; c < voiced.count; ++c) {
								TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[c], 92u, DurationFromSixteenths(2.5));
							}
						}
					}
				}
				break;

			case AudioCommandType::TriggerBuildNote:
				if (!IsBreakdownActive()) {
					const music::MidiNote noteMidi = music::ClampMidiNote(cmd.midiNote);
					const uint8_t vel = std::clamp<uint8_t>(cmd.velocity, 50u, 127u);
					const bool palmMute = cmd.flag;
					const bool isMetal = (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal);
					const music::GateGroupRole role = cmd.gateRole;

					if (role == music::GateGroupRole::LeadFlourish) {
						const uint8_t remSteps = static_cast<uint8_t>(16u - (clock_.CurrentStepInBar() & 15u));
						leadFlourishStepsRemaining_ = std::clamp<uint8_t>(remSteps, 8u, 16u);
						leadFlourishStepIdx_ = 0u;
						dspSynth_.ChokeSustainForStopTime();
						ChokeTsfGuitarNotes();
						ChokeTsfBassNotes();
						if (isMetal) {
							TriggerGuitarLeadNote(noteMidi, vel, DurationFromSixteenths(3.0), true, true);
							if (activeGenre_ == music::GenreId::SymphonicMetal) {
								TriggerOrchestralNote(kOrchTremoloStringsChannel, noteMidi, 106u, DurationFromSixteenths(3.5));
							}
						} else {
							TriggerNote(kLeadChannel, noteMidi, vel, DurationFromSixteenths(3.0));
							if (activeGenre_ == music::GenreId::MelodicHouse) {
								TriggerOrchestralNote(kOrchStringsChannel, noteMidi, 92u, DurationFromSixteenths(4.0));
							} else if (activeGenre_ == music::GenreId::Dubstep) {
								const music::MidiNote subMidi = music::ClampMidiNote(static_cast<int>(noteMidi) - 24);
								TriggerBassNote(subMidi, 114u, DurationFromSixteenths(2.5), true, false, music::WobbleRate::Sixteenth, false);
							}
						}
						break;
					}

					if (isMetal) {
						if (role == music::GateGroupRole::HeavyChord) {
							// Open ringing power chord (no synth stab)
							TriggerBassNote(noteMidi, vel, DurationFromSixteenths(3.5), true, false, music::WobbleRate::None, true);
							TriggerNote(music::kDrumChannel, music::kOpenHat, 90u, DurationFromSixteenths(2.0));
							if (activeGenre_ == music::GenreId::SymphonicMetal) {
								const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
								const music::Chord voiced = music::SpreadVoicing(baseChord);
								for (uint8_t c = 0; c < voiced.count; ++c) {
									TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[c], 96u, DurationFromSixteenths(3.5));
									TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[c], 88u, DurationFromSixteenths(4.0));
								}
							}
						} else {
							// ChugCluster / TripletGallop / QuarterAnchor -> pure double-tracked palm-muted GuitarAmp chug
							const double durSixteenths = palmMute ? 0.95 : 1.85;
							TriggerBassNote(noteMidi, vel, DurationFromSixteenths(durSixteenths), !palmMute, palmMute, music::WobbleRate::None, true);
							TriggerNote(music::kDrumChannel,
										palmMute ? music::kClosedHat : music::kSnare,
										palmMute ? 92u : 104u,
										DurationFromSixteenths(0.8));
							if (activeGenre_ == music::GenreId::SymphonicMetal && role == music::GateGroupRole::TripletGallop) {
								const music::MidiNote marcMidi = music::ClampMidiNote(static_cast<int>(noteMidi) + 24);
								TriggerOrchestralNote(kOrchMarcatoStringsChannel, marcMidi, 90u, DurationFromSixteenths(0.9));
							}
						}
					} else if (activeGenre_ == music::GenreId::Dubstep) {
						const music::WobbleRate wRate = (role == music::GateGroupRole::WobbleBurst)
							? music::WobbleRate::Sixteenth
							: music::WobbleRate::Eighth;
						const double dur = (role == music::GateGroupRole::HeavyChord) ? 3.5 : 1.8;
						TriggerBassNote(noteMidi, vel, DurationFromSixteenths(dur), true, false, wRate, false);
						if (role == music::GateGroupRole::HeavyChord) {
							const music::MidiNote stabMidi = music::ClampMidiNote(static_cast<int>(noteMidi) + 24);
							dspSynth_.NoteOnForegroundStab(stabMidi, 96u);
							TriggerNote(music::kDrumChannel, music::kSnare, 108u, DurationFromSixteenths(1.2));
						}
					} else if (activeGenre_ == music::GenreId::MelodicHouse) {
						if (role == music::GateGroupRole::HeavyChord) {
							const music::MidiNote subRoot = music::ClampMidiNote(static_cast<int>(noteMidi) - 12);
							TriggerBassNote(subRoot, 102u, DurationFromSixteenths(3.2), false, false, music::WobbleRate::None, false);
							const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
							const music::Chord voiced = music::SpreadVoicing(baseChord);
							for (uint8_t c = 0; c < voiced.count; ++c) {
								dspSynth_.NoteOnForegroundStab(voiced.notes[c], 94u);
								TriggerNote(kPadChannel, voiced.notes[c], 84u, DurationFromSixteenths(4.5));
								TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[c], 82u, DurationFromSixteenths(4.5));
							}
						} else {
							// ArpCluster / SyncopatedPulse melodic pluck
							TriggerNote(kLeadChannel, noteMidi, vel, DurationFromSixteenths(1.8));
							dspSynth_.NoteOnForegroundStab(noteMidi, static_cast<uint8_t>(std::max<int>(70, vel - 12)));
						}
					} else {
						// DarkTechno: acid pulse / hypnotic arp
						const bool isAccent = (role == music::GateGroupRole::SyncopatedPulse || role == music::GateGroupRole::ArpCluster);
						TriggerBassNote(noteMidi, vel, DurationFromSixteenths(1.25), isAccent, false, music::WobbleRate::None, false);
						if (role == music::GateGroupRole::ArpCluster) {
							const music::MidiNote highPluck = music::ClampMidiNote(static_cast<int>(noteMidi) + 24);
							TriggerNote(kLeadChannel, highPluck, static_cast<uint8_t>(std::max<int>(72, vel - 10)), DurationFromSixteenths(1.2));
						}
					}
				}
				break;

			case AudioCommandType::TriggerUnisonBreak:
				if (!IsBreakdownActive() && !sigBreakActive_) {
					if (atStartupDownbeat || !playing_) {
						sigBreakIdx_ = songDirector_.TriggerUnisonBreak();
						sigBreakPending_ = true;
					} else {
						songDirector_.QueueTransition(music::PendingTransitionType::UnisonBreak,
													  clock_.CurrentStepInBar());
					}
				}
				break;

			case AudioCommandType::CommitRecordedRiff:
				songDirector_.SetRecordedRiff(cmd.recordedRiff);
				if (songDirector_.CurrentSongMode() == music::SongMode::FreeFlightGroove && !IsBreakdownActive()) {
					drumPattern_ = songDirector_.ActiveDrums();
				}
				break;

			case AudioCommandType::TriggerLeadFlourishGate:
				if (!IsBreakdownActive()) {
					const uint8_t remSteps = static_cast<uint8_t>(16u - (clock_.CurrentStepInBar() & 15u));
					leadFlourishStepsRemaining_ = std::clamp<uint8_t>(remSteps, 8u, 16u);
					leadFlourishStepIdx_ = 0u;
					dspSynth_.ChokeSustainForStopTime();
					ChokeTsfGuitarNotes();
					ChokeTsfBassNotes();
				}
				break;

			case AudioCommandType::SetGenreSpecialActive: {
				if (IsBreakdownActive() || failMode_) {
					break;
				}
				if (cmd.flag) {
					genreSpecialActive_ = true;
					genreSpecialEndPending_ = false;
					genreSpecialGenre_ = music::GenreFromIndex(static_cast<size_t>(std::max(0, cmd.intValue)));
					genreSpecialBarsRemaining_ = 8u;
					genreSpecialElapsedBars_ = 0u;
					soloLeadMuteSteps_ = 0u;
					dspSynth_.SetArrangementMix(MakeGenreSpecialMix(genreSpecialGenre_));
					dspSynth_.SetDubstepCleanSubOnly(false);

					const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
					const music::Chord voiced = music::SpreadVoicing(baseChord);
					const music::MidiNote bassRoot = music::DegreeToMidi(activeKey_, activeChordDegree_, 2);

					switch (genreSpecialGenre_) {
					case music::GenreId::MelodicHouse:
						for (uint8_t i = 0; i < voiced.count; ++i) {
							TriggerNote(kPadChannel, voiced.notes[i], 96u, DurationFromSixteenths(14.0));
							TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 88u, DurationFromSixteenths(14.0));
						}
						break;
					case music::GenreId::GrooveMetal:
						TriggerNote(music::kDrumChannel, music::kCrash, 118u, DurationFromSixteenths(4.0));
						break;
					case music::GenreId::SymphonicMetal:
						TriggerNote(music::kDrumChannel, music::kCrash, 118u, DurationFromSixteenths(4.0));
						TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 118u, DurationFromSixteenths(4.0));
						for (uint8_t i = 0; i < voiced.count; ++i) {
							TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], 108u, DurationFromSixteenths(14.0));
							TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 102u, DurationFromSixteenths(14.0));
						}
						break;
					case music::GenreId::DarkTechno:
						dspSynth_.TriggerDashWhoosh(true);
						TriggerNote(music::kDrumChannel, music::kCrash, 112u, DurationFromSixteenths(3.0));
						break;
					case music::GenreId::Dubstep:
					default:
						TriggerNote(music::kDrumChannel, music::kKick, 127u, DurationFromSixteenths(2.0));
						TriggerBassNote(bassRoot, 124u, DurationFromSixteenths(4.0), true, false, music::WobbleRate::Eighth, false);
						break;
					}
				} else if (genreSpecialActive_) {
					if (!playing_ || clock_.CurrentStepInBar() == 0u) {
						genreSpecialActive_ = false;
						genreSpecialEndPending_ = false;
						genreSpecialBarsRemaining_ = 0u;
						soloLeadMuteSteps_ = 0u;
						dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
						TriggerNote(music::kDrumChannel, music::kCrash, 120u, DurationFromSixteenths(5.0));
						TriggerNote(music::kDrumChannel, music::kKick, 124u, DurationFromSixteenths(2.0));
					} else {
						genreSpecialEndPending_ = true;
					}
				}
				break;
			}

			case AudioCommandType::TriggerSoloRibbonNote: {
				if (IsBreakdownActive() || failMode_) {
					break;
				}
				if (cmd.flag) {
					soloLeadMuteSteps_ = 0u;
					const bool isSymphonic = (activeGenre_ == music::GenreId::SymphonicMetal ||
											  genreSpecialGenre_ == music::GenreId::SymphonicMetal);
					const auto& motif = isSymphonic ? kSymphonicCadenzaMotif : kGrooveShredMotif;
					const int degOffset = static_cast<int>(motif[cmd.stepCount % motif.size()]);
					const int octave = 4 + (((cmd.stepCount % 8u) >= 4u) ? 1 : 0);
					const music::MidiNote soloMidi = (cmd.midiNote != 0u)
						? music::ClampMidiNote(cmd.midiNote)
						: music::DegreeToMidi(activeKey_, activeChordDegree_ + degOffset, octave);
					const bool sustainedClimax = (cmd.durationSixteenths >= 4u);
					const bool accent = sustainedClimax || ((cmd.stepCount & 3u) == 3u);
					const uint8_t vel = sustainedClimax ? 127u : (accent ? 122u : 110u);
					const uint32_t dur = DurationFromSixteenths(sustainedClimax ? 6.0 : (accent ? 2.4 : 1.5));
					if (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal) {
						TriggerGuitarLeadNote(soloMidi, vel, dur, accent, true);
						if (activeGenre_ == music::GenreId::SymphonicMetal) {
							TriggerOrchestralNote(kOrchTremoloStringsChannel, soloMidi, 108u, DurationFromSixteenths(sustainedClimax ? 6.0 : 2.0));
						}
					} else {
						TriggerNote(kLeadChannel, soloMidi, vel, dur);
					}
				} else {
					soloLeadMuteSteps_ = 4u;
					ChokeTsfGuitarNotes();
					for (ActiveNote& slot : activeNotes_) {
						if (slot.active && !slot.isGuitarSynth && !slot.isBassSynth && slot.channel == kLeadChannel) {
							dspSynth_.NoteOff(kLeadChannel, slot.note);
							if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
								tsf_channel_note_off(synth_, static_cast<int>(kLeadChannel), static_cast<int>(slot.note));
							}
							slot.active = false;
						}
					}
				}
				break;
			}

			case AudioCommandType::TriggerStaggeredGateStep: {
				// Integrated harmonic bloom: update live chord degree & blend smoothly into the active band mix
				// without cutting/muting drums, bass, or rhythm guitars.
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, cmd.intValue, 4, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t stepIdx = cmd.stepCount;
				const uint8_t totalSteps = (cmd.durationSixteenths > 0u) ? cmd.durationSixteenths : 1u;
				const uint8_t bloomVel = static_cast<uint8_t>(std::min<int>(98, 76 + static_cast<int>(stepIdx) * 6));
				const bool isFinalStep = (static_cast<uint32_t>(stepIdx) + 1u >= static_cast<uint32_t>(totalSteps));
				const uint32_t padDur = DurationFromSixteenths(isFinalStep ? 6.0 : 4.0);

				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], bloomVel, padDur);
				}

				switch (activeGenre_) {
				case music::GenreId::GrooveMetal: {
					const music::MidiNote stabRoot = music::DegreeToMidi(activeKey_, cmd.intValue, 3);
					const music::MidiNote stabFifth = music::DegreeToMidi(activeKey_, cmd.intValue + 4, 3);
					dspSynth_.NoteOnForegroundStab(stabRoot, bloomVel);
					dspSynth_.NoteOnForegroundStab(stabFifth, static_cast<uint8_t>(std::max<int>(64, bloomVel - 8)));

					const std::array<int, 3> lickOffsets = ((stepIdx & 1u) == 0u)
						? std::array<int, 3>{ 2, 4, 7 }
						: std::array<int, 3>{ 4, 2, 0 };
					const double sixteenthSamples = clock_.SamplesPerSixteenth();
					for (size_t m = 0; m < lickOffsets.size(); ++m) {
						PendingEvent ev{};
						ev.type = PendingEventType::GuitarLeadNote;
						ev.delaySamples = static_cast<uint64_t>(std::llround(sixteenthSamples * static_cast<double>(m + 1u)));
						ev.midiNote = music::DegreeToMidi(activeKey_, cmd.intValue + lickOffsets[m], 4);
						ev.velocity = static_cast<uint8_t>(std::min<int>(106, 82 + static_cast<int>(m) * 6));
						ev.durationSixteenths = (m == 2u) ? 2u : 1u;
						ev.accent = (m == 2u) || isFinalStep;
						ev.useDistortion = true;
						ev.active = true;
						SchedulePendingEvent(ev);
					}
					break;
				}

				case music::GenreId::SymphonicMetal: {
					for (uint8_t i = 0; i < voiced.count; ++i) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], bloomVel, DurationFromSixteenths(8.0));
						TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], static_cast<uint8_t>(std::max<int>(68, bloomVel - 4)), DurationFromSixteenths(8.0));
						dspSynth_.NoteOnForegroundStab(voiced.notes[i], static_cast<uint8_t>(bloomVel * 3 / 4));
					}
					const std::array<int, 3> runOffsets = { 2, 4, 6 };
					const double sixteenthSamples = clock_.SamplesPerSixteenth();
					for (size_t m = 0; m < runOffsets.size(); ++m) {
						PendingEvent ev{};
						ev.type = PendingEventType::OrchestralNote;
						ev.channel = kOrchTremoloStringsChannel;
						ev.delaySamples = static_cast<uint64_t>(std::llround(sixteenthSamples * static_cast<double>(m + 1u)));
						ev.midiNote = music::DegreeToMidi(activeKey_, cmd.intValue + runOffsets[m], (m == 2u) ? 5 : 4);
						ev.velocity = static_cast<uint8_t>(std::min<int>(108, 84 + static_cast<int>(m) * 6));
						ev.durationSixteenths = (m == 2u) ? 2u : 1u;
						ev.active = true;
						SchedulePendingEvent(ev);
					}
					break;
				}

				case music::GenreId::MelodicHouse: {
					for (uint8_t i = 0; i < voiced.count; ++i) {
						dspSynth_.NoteOnForegroundStab(voiced.notes[i], bloomVel);
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], static_cast<uint8_t>(bloomVel * 3 / 4), DurationFromSixteenths(6.0));
					}
					const std::array<int, 3> pluckOffsets = ((stepIdx & 1u) == 0u)
						? std::array<int, 3>{ 4, 6, 7 }
						: std::array<int, 3>{ 7, 4, 2 };
					const double sixteenthSamples = clock_.SamplesPerSixteenth();
					for (size_t m = 0; m < pluckOffsets.size(); ++m) {
						PendingEvent ev{};
						ev.type = PendingEventType::Note;
						ev.channel = kLeadChannel;
						ev.delaySamples = static_cast<uint64_t>(std::llround(sixteenthSamples * static_cast<double>(m + 1u)));
						ev.midiNote = music::DegreeToMidi(activeKey_, cmd.intValue + pluckOffsets[m], 5);
						ev.velocity = static_cast<uint8_t>(84 + static_cast<int>(m) * 5);
						ev.durationSixteenths = 2u;
						ev.active = true;
						SchedulePendingEvent(ev);
					}
					break;
				}

				case music::GenreId::Dubstep: {
					const music::Chord lowChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, cmd.intValue, 3, true));
					for (uint8_t i = 0; i < lowChord.count; ++i) {
						dspSynth_.NoteOnForegroundStab(lowChord.notes[i], bloomVel);
					}
					const std::array<int, 2> growlAnswer = { 0, 3 };
					const double sixteenthSamples = clock_.SamplesPerSixteenth();
					for (size_t m = 0; m < growlAnswer.size(); ++m) {
						PendingEvent ev{};
						ev.type = PendingEventType::Note;
						ev.channel = kLeadChannel;
						ev.delaySamples = static_cast<uint64_t>(std::llround(sixteenthSamples * static_cast<double>(m * 2u + 2u)));
						ev.midiNote = music::DegreeToMidi(activeKey_, cmd.intValue + growlAnswer[m], 4);
						ev.velocity = static_cast<uint8_t>(88 + static_cast<int>(m) * 6);
						ev.durationSixteenths = 2u;
						ev.active = true;
						SchedulePendingEvent(ev);
					}
					break;
				}

				case music::GenreId::DarkTechno:
				default: {
					const music::Chord darkChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, cmd.intValue, 3, false));
					for (uint8_t i = 0; i < darkChord.count; ++i) {
						dspSynth_.NoteOnForegroundStab(darkChord.notes[i], bloomVel);
					}
					const std::array<int, 3> acidOffsets = { 0, 2, 4 };
					const double sixteenthSamples = clock_.SamplesPerSixteenth();
					for (size_t m = 0; m < acidOffsets.size(); ++m) {
						PendingEvent ev{};
						ev.type = PendingEventType::Note;
						ev.channel = kLeadChannel;
						ev.delaySamples = static_cast<uint64_t>(std::llround(sixteenthSamples * static_cast<double>(m + 1u)));
						ev.midiNote = music::DegreeToMidi(activeKey_, cmd.intValue + acidOffsets[m], 4);
						ev.velocity = static_cast<uint8_t>(80 + static_cast<int>(m) * 6);
						ev.durationSixteenths = 1u;
						ev.active = true;
						SchedulePendingEvent(ev);
					}
					break;
				}
				}

				if (!IsBreakdownActive()) {
					activeChordDegree_ = cmd.intValue;
					RebuildArpChord();
					if (isFinalStep) {
						TriggerNote(music::kDrumChannel, music::kCrash, 108u, DurationFromSixteenths(4.0));
						if ((staggeredPayoffCounter_ & 1u) == 0u) {
							// Payoff A: Key Shift + Arrangement Hook Surge (progression swap aligns cleanly to next bar downbeat)
							const int baseRoot = static_cast<int>(songDirector_.ActivePack().defaultKey.root) % 12;
							const int curRoot = static_cast<int>(songDirector_.ActiveKey().root) % 12;
							const int rel = (curRoot - baseRoot + 12) % 12;
							const int delta = (rel >= 7) ? -7 : ((((staggeredPayoffCounter_ / 2u) & 1u) == 0u) ? 2 : 5);
							songDirector_.ShiftKey(delta);
							songDirector_.ForceHookSurge();
							dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
							activeKey_ = songDirector_.ActiveKey();
							songDirector_.QueueTurnaroundFill(true);
							fillPendingOnNextBar_ = true;
							activeFillIndex_ = songDirector_.FillIndex();
							RebuildArpChord();
						} else {
							// Payoff B: Genre Signature Break + fresh pool rotation aligned on next bar
							songDirector_.EvolveTrack(intensityLayer_);
							sigBreakIdx_ = songDirector_.TriggerSignatureBreak();
							sigBreakPending_ = true;
						}
						gateCompletionPendingOnBar_ = true;
						++staggeredPayoffCounter_;
					}
				}
				break;
			}

			case AudioCommandType::SetRailModulation: {
				const float prog = std::clamp(cmd.floatValue, 0.0f, 1.0f);
				if (cmd.flag) {
					dspSynth_.SetRailModulation(true, prog);
					railWasActive_ = true;
					lastRailProgress_ = prog;
				} else {
					const float releaseProg = std::max(lastRailProgress_, prog);
					if (railWasActive_ && releaseProg >= 0.85f) {
						if (playing_) {
							dspSynth_.SetRailModulationHold(true, releaseProg);
							PendingEvent snapEv{};
							snapEv.type = PendingEventType::RailReleaseSnap;
							snapEv.delaySamples = clock_.QuantizeNext(music::GridDivision::Eighth);
							snapEv.active = true;
							SchedulePendingEvent(snapEv);
						} else {
							dspSynth_.ReleaseRailWithImpact();
						}
					} else {
						dspSynth_.SetRailModulation(false, 0.0f);
					}
					railWasActive_ = false;
					lastRailProgress_ = 0.0f;
				}
				break;
			}

			case AudioCommandType::TriggerBarrierChoice: {
				dspSynth_.TriggerBarrierChoiceFx(cmd.flag);
				if (cmd.flag) {
					// Dashed through: punchy quantized percussive fill + crash
					PendingEvent evClap{};
					evClap.type = PendingEventType::Note;
					evClap.delaySamples = playing_ ? clock_.QuantizeNext(music::GridDivision::Sixteenth) : 0ull;
					evClap.channel = music::kDrumChannel;
					evClap.midiNote = music::kClap;
					evClap.velocity = 118u;
					evClap.durationSixteenths = 1u;
					evClap.active = true;
					SchedulePendingEvent(evClap);

					PendingEvent evCrash = evClap;
					evCrash.midiNote = music::kCrash;
					evCrash.velocity = 110u;
					evCrash.durationSixteenths = 4u;
					SchedulePendingEvent(evCrash);

					if (!IsBreakdownActive() && !sigBreakActive_) {
						QueueBarAlignedSpotlightFill(FillSpotlightType::Drum, true);
					}
				} else {
					// Weaved cleanly through gap: sparkly harmonic hi-hat + bright ping
					PendingEvent evHat{};
					evHat.type = PendingEventType::Note;
					evHat.delaySamples = playing_ ? clock_.QuantizeNext(music::GridDivision::Sixteenth) : 0ull;
					evHat.channel = music::kDrumChannel;
					evHat.midiNote = music::kOpenHat;
					evHat.velocity = 96u;
					evHat.durationSixteenths = 1u;
					evHat.active = true;
					SchedulePendingEvent(evHat);

					PendingEvent evPing{};
					evPing.type = PendingEventType::Note;
					evPing.delaySamples = evHat.delaySamples;
					evPing.channel = kLeadChannel;
					evPing.midiNote = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 5);
					evPing.velocity = 104u;
					evPing.durationSixteenths = 2u;
					evPing.active = true;
					SchedulePendingEvent(evPing);
				}
				break;
			}

			case AudioCommandType::TriggerHeavyDestroyFill: {
				if (cmd.flag) {
					const music::MidiNote highLead = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 5);
					TriggerNote(kLeadChannel, highLead, 118u, DurationFromSixteenths(2.0));
				} else {
					TriggerNote(music::kDrumChannel, music::kCrash, 116u, DurationFromSixteenths(4.0));
					TriggerNote(music::kDrumChannel, music::kSnare, 120u, DurationFromSixteenths(1.5));
				}
				QueueBarAlignedSpotlightFill(cmd.flag ? FillSpotlightType::GuitarLead : FillSpotlightType::Drum, true);
				break;
			}

			case AudioCommandType::TriggerSpotlightFill: {
				const int raw = (cmd.intValue >= 0) ? (cmd.intValue % 3) : 0;
				QueueBarAlignedSpotlightFill(static_cast<FillSpotlightType>(raw), false);
				break;
			}

			case AudioCommandType::TriggerQuantizedNote: {
				PendingEvent ev{};
				ev.type = PendingEventType::Note;
				ev.delaySamples = playing_ ? clock_.QuantizeNext(cmd.division) : 0ull;
				ev.channel = cmd.channel;
				ev.midiNote = cmd.midiNote;
				ev.velocity = cmd.velocity;
				ev.durationSixteenths = cmd.durationSixteenths;
				ev.active = true;
				SchedulePendingEvent(ev);
				break;
			}

			case AudioCommandType::TriggerQuantizedChordStab: {
				PendingEvent ev{};
				ev.type = PendingEventType::ChordStab;
				ev.delaySamples = playing_ ? clock_.QuantizeNext(cmd.division) : 0ull;
				ev.degree = cmd.intValue;
				ev.active = true;
				SchedulePendingEvent(ev);
				break;
			}

			case AudioCommandType::TriggerQuantizedArpBurst: {
				PendingEvent ev{};
				ev.type = PendingEventType::ArpBurst;
				ev.delaySamples = playing_ ? clock_.QuantizeNext(cmd.division) : 0ull;
				ev.stepCount = cmd.stepCount;
				ev.active = true;
				SchedulePendingEvent(ev);
				break;
			}
			}
		}
	}

	void AudioEngine::SchedulePendingEvent(const PendingEvent& ev) noexcept {
		for (PendingEvent& slot : pendingEvents_) {
			if (!slot.active) {
				slot = ev;
				return;
			}
		}
		// Fixed-capacity fallback without allocating: replace slot 0.
		pendingEvents_[0] = ev;
	}

	void AudioEngine::ExecutePendingEvent(const PendingEvent& ev, bool hasStepAtCursor) noexcept {
		switch (ev.type) {
		case PendingEventType::Note:
			TriggerNote(ev.channel,
						ev.midiNote,
						ev.velocity,
						DurationFromSixteenths(static_cast<double>(ev.durationSixteenths)));
			break;

		case PendingEventType::ChordStab: {
			const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, ev.degree, 3, true);
			const music::Chord voiced = music::SpreadVoicing(baseChord);
			const uint32_t stabDuration = DurationFromSixteenths(4.0);
			for (uint8_t i = 0; i < voiced.count; ++i) {
				TriggerNote(kPadChannel, voiced.notes[i], 92u, stabDuration);
			}
			break;
		}

		case PendingEventType::ArpBurst:
			arpeggiator_.Reset();
			if (hasStepAtCursor) {
				arpRemainingSteps_ = ev.stepCount;
			} else if (ev.stepCount > 0u) {
				const uint8_t note = arpeggiator_.NextNote();
				if (note > 0u) {
					TriggerNote(kLeadChannel, note, 96u, DurationFromSixteenths(0.8));
				}
				arpRemainingSteps_ = static_cast<uint8_t>(ev.stepCount - 1u);
			} else {
				arpRemainingSteps_ = 0u;
			}
			break;

		case PendingEventType::GuitarLeadNote:
			TriggerGuitarLeadNote(ev.midiNote,
								  ev.velocity,
								  DurationFromSixteenths(static_cast<double>(ev.durationSixteenths)),
								  ev.accent,
								  ev.useDistortion);
			break;

		case PendingEventType::OrchestralNote:
			TriggerOrchestralNote(ev.channel,
								  ev.midiNote,
								  ev.velocity,
								  DurationFromSixteenths(static_cast<double>(ev.durationSixteenths)));
			break;

		case PendingEventType::RailReleaseSnap:
			dspSynth_.ReleaseRailWithImpact();
			TriggerNote(music::kDrumChannel, music::kCrash, 122u, DurationFromSixteenths(6.0));
			TriggerNote(music::kDrumChannel, music::kKick, 124u, DurationFromSixteenths(2.0));
			break;
		}
	}

	void AudioEngine::HandleStepEvent(const music::StepEvent& step) noexcept {
		const uint32_t drumGate = DurationFromSixteenths(1.5);
		const uint8_t bdPhase = dspSynth_.BreakdownPhase();
		const music::GenrePack& pack = songDirector_.ActivePack();
		const music::BreakdownTemplate& activeBd = songDirector_.ActiveBreakdown();

		// Detect breakdown phase transitions cleanly to sync progressions and return to active song state
		if (bdPhase != prevBreakdownPhase_) {
			if (bdPhase == kBreakdownPhaseNone && prevBreakdownPhase_ != kBreakdownPhaseNone) {
				if (step.stepInBar == 0u) {
					activeSection_ = music::SongSection::MainGroove;
					trackSection_ = 0u;
					customDrumPresetOverride_ = false;
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					songDirector_.ReturnToVerseAfterBreakdown(intensityLayer_);
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
					dspSynth_.BeginBreakdownExitRamp();
					dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
					dspSynth_.SetIntensityLayer(intensityLayer_);
					RebuildArpChord();

					// Ringing crash + orchestral/chord resolution tail on beat 1 of returning MainGroove
					TriggerNote(music::kDrumChannel, music::kCrash, 122u, DurationFromSixteenths(6.0));
					const music::Chord resChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true));
					for (uint8_t c = 0; c < resChord.count; ++c) {
						TriggerNote(kPadChannel, resChord.notes[c], 84u, DurationFromSixteenths(8.0));
						if (activeGenre_ == music::GenreId::SymphonicMetal || activeGenre_ == music::GenreId::MelodicHouse) {
							TriggerOrchestralNote(kOrchStringsChannel, resChord.notes[c], 88u, DurationFromSixteenths(10.0));
						}
					}
				} else {
					pendingBreakdownExit_ = true;
				}
			} else if (bdPhase == kBreakdownPhaseTension || bdPhase == kBreakdownPhaseDrop) {
				pendingBreakdownExit_ = false;
				const music::SectionArrangement& bdSec = (bdPhase == kBreakdownPhaseTension)
					? activeBd.tension
					: activeBd.drop;
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				activeChordDegree_ = bdSec.progression.DegreeAt(0);
				RebuildArpChord();
			}
			prevBreakdownPhase_ = bdPhase;
		}

		const bool inBreakdown = (bdPhase == kBreakdownPhaseTension || bdPhase == kBreakdownPhaseDrop);
		const music::SectionArrangement& legacySection = pack.Section(activeSection_);
		const music::SectionArrangement& bdSection = (bdPhase == kBreakdownPhaseTension) ? activeBd.tension : activeBd.drop;
		const music::ChordProgression& activeProg = inBreakdown ? bdSection.progression : songDirector_.ActiveProgression();
		float sectionFilterOpen = inBreakdown ? bdSection.filterOpenness : legacySection.filterOpenness;
		const bool halfTimeFeel = inBreakdown ? bdSection.halfTimeFeel : pack.defaultHalfTimeFeel;

		if (step.stepInBar == 0u) {
			if (pendingBreakdownExit_ && !inBreakdown) {
				pendingBreakdownExit_ = false;
				activeSection_ = music::SongSection::MainGroove;
				trackSection_ = 0u;
				customDrumPresetOverride_ = false;
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				songDirector_.ReturnToVerseAfterBreakdown(intensityLayer_);
				drumPattern_ = songDirector_.ActiveDrums();
				activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
				dspSynth_.BeginBreakdownExitRamp();
				dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
				dspSynth_.SetIntensityLayer(intensityLayer_);
				RebuildArpChord();

				TriggerNote(music::kDrumChannel, music::kCrash, 122u, DurationFromSixteenths(6.0));
				TriggerNote(music::kDrumChannel, music::kKick, 122u, drumGate);
				const music::Chord resChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true));
				for (uint8_t c = 0; c < resChord.count; ++c) {
					TriggerNote(kPadChannel, resChord.notes[c], 84u, DurationFromSixteenths(8.0));
					if (activeGenre_ == music::GenreId::SymphonicMetal || activeGenre_ == music::GenreId::MelodicHouse) {
						TriggerOrchestralNote(kOrchStringsChannel, resChord.notes[c], 88u, DurationFromSixteenths(10.0));
					}
				}
			}

			if (gateCompletionPendingOnBar_) {
				gateCompletionPendingOnBar_ = false;
				if (!inBreakdown && !failMode_) {
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
					RebuildArpChord();
				}
			}

			songDirector_.OnBarStart(step.bar, inBreakdown, intensityLayer_);

			uint8_t execParam = 0u;
			const music::PendingTransitionType execTrans = songDirector_.ConsumeExecutedTransition(execParam);
			if (execTrans != music::PendingTransitionType::None && !failMode_) {
				switch (execTrans) {
				case music::PendingTransitionType::TrackEvolution:
					trackSection_ = execParam;
					activeSection_ = SectionFromTrackIndex(trackSection_);
					customDrumPresetOverride_ = false;
					activeFillIndex_ = songDirector_.FillIndex();
					sectionBarStep_ = 0u;
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
					dspSynth_.SetSectionFilterOpenness(songDirector_.ActivePack().Section(activeSection_).filterOpenness);
					RebuildArpChord();
					TriggerNote(music::kDrumChannel, music::kCrash, 120u, DurationFromSixteenths(6.0));
					TriggerNote(music::kDrumChannel, music::kKick, 124u, drumGate);
					break;

				case music::PendingTransitionType::BreakdownStart:
					failMode_ = false;
					fillPendingOnNextBar_ = false;
					fillActiveThisBar_ = false;
					sigBreakPending_ = false;
					sigBreakActive_ = false;
					spotlightFillStepsRemaining_ = 0u;
					spotlightFillPending_ = false;
					gateCompletionPendingOnBar_ = false;
					buildUnlockedFullGroove_ = false;
					pendingBreakdownExit_ = false;
					leadFlourishStepsRemaining_ = 0u;
					genreSpecialActive_ = false;
					genreSpecialEndPending_ = false;
					genreSpecialBarsRemaining_ = 0u;
					genreSpecialElapsedBars_ = 0u;
					soloLeadMuteSteps_ = 0u;
					dspSynth_.ClearSpotlightMode();
					dspSynth_.SetDubstepCleanSubOnly(false);
					prevBreakdownPhase_ = kBreakdownPhaseNone;
					dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
					dspSynth_.SetIntensityLayer(4u);
					dspSynth_.TriggerBreakdown();
					break;

				case music::PendingTransitionType::EnterEvolutionBridge:
					failMode_ = false;
					sigBreakPending_ = false;
					sigBreakActive_ = false;
					spotlightFillStepsRemaining_ = 0u;
					spotlightFillPending_ = false;
					gateCompletionPendingOnBar_ = false;
					buildUnlockedFullGroove_ = false;
					leadFlourishStepsRemaining_ = 0u;
					dspSynth_.ClearSpotlightMode();
					activeKey_ = songDirector_.ActiveKey();
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
					dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
					dspSynth_.SetSectionFilterOpenness(0.58f);
					dspSynth_.SetDubstepCleanSubOnly(false);
					RebuildArpChord();
					TriggerNote(music::kDrumChannel, music::kCrash, 114u, DurationFromSixteenths(4.0));
					break;

				case music::PendingTransitionType::SignatureBreak:
				case music::PendingTransitionType::UnisonBreak:
					sigBreakIdx_ = songDirector_.SignatureBreakIndex();
					sigBreakPending_ = true;
					TriggerNote(music::kDrumChannel, music::kCrash, 118u, DurationFromSixteenths(4.0));
					break;

				default:
					break;
				}
			}

			if (songDirector_.ConsumeBuildDropImpact() && !inBreakdown && !failMode_) {
				buildUnlockedFullGroove_ = true;
				drumPattern_ = songDirector_.ActiveDrums();
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
				dspSynth_.SetDubstepCleanSubOnly(false);
				dspSynth_.SetIntensityLayer(4u);
				RebuildArpChord();

				TriggerNote(music::kDrumChannel, music::kCrash, 127u, DurationFromSixteenths(6.0));
				TriggerNote(music::kDrumChannel, music::kKick, 127u, drumGate);
				const music::Chord dropChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true));
				for (uint8_t i = 0; i < dropChord.count; ++i) {
					TriggerNote(kPadChannel, dropChord.notes[i], 96u, DurationFromSixteenths(8.0));
					if (activeGenre_ == music::GenreId::SymphonicMetal) {
						TriggerOrchestralNote(kOrchBrassChannel, dropChord.notes[i], 112u, DurationFromSixteenths(4.0));
						TriggerOrchestralNote(kOrchChoirChannel, dropChord.notes[i], 106u, DurationFromSixteenths(8.0));
					}
				}
			}

			if (!inBreakdown && !failMode_) {
				if (sigBreakActive_) {
					++sigBreakBar_;
					if (sigBreakBar_ >= 2u) {
						sigBreakActive_ = false;
						sigBreakBar_ = 0u;
						TriggerNote(music::kDrumChannel, music::kCrash, 118u, DurationFromSixteenths(4.0));
					}
				} else {
					uint8_t breakIdx = sigBreakIdx_;
					if (songDirector_.ConsumeSignatureBreak(breakIdx) || sigBreakPending_) {
						sigBreakPending_ = false;
						sigBreakActive_ = true;
						sigBreakIdx_ = breakIdx;
						sigBreakBar_ = 0u;
						fillPendingOnNextBar_ = false;
						fillActiveThisBar_ = false;
						spotlightFillPending_ = false;
						if (pack.Break(breakIdx).unisonStaccato) {
							dspSynth_.ChokeLeadAndPadForUnison();
							ChokeTsfGuitarNotes();
							arpRemainingSteps_ = 0u;
						}
					}
				}
			} else {
				sigBreakPending_ = false;
				sigBreakActive_ = false;
				sigBreakBar_ = 0u;
			}

			if (!inBreakdown && !sigBreakActive_) {
				uint8_t dirFillIdx = activeFillIndex_;
				bool dirMelodicHint = false;
				if (songDirector_.ConsumeTurnaroundFill(dirFillIdx, dirMelodicHint)) {
					fillPendingOnNextBar_ = false;
					fillActiveThisBar_ = true;
					activeFillIndex_ = dirFillIdx;
					fillMelodicHint_ = dirMelodicHint;
					TriggerNote(music::kDrumChannel, music::kCrash, 102u, DurationFromSixteenths(4.0));
				} else if (fillPendingOnNextBar_) {
					fillPendingOnNextBar_ = false;
					fillActiveThisBar_ = true;
					TriggerNote(music::kDrumChannel, music::kCrash, 98u, DurationFromSixteenths(4.0));
				} else {
					fillActiveThisBar_ = false;
					fillMelodicHint_ = false;
				}
			} else {
				fillPendingOnNextBar_ = false;
				fillActiveThisBar_ = false;
			}

			if (inBreakdown || sigBreakActive_) {
				genreSpecialActive_ = false;
				genreSpecialEndPending_ = false;
				genreSpecialBarsRemaining_ = 0u;
				genreSpecialElapsedBars_ = 0u;
				soloLeadMuteSteps_ = 0u;
				music::ArrangementMix fullMix{};
				fullMix.drumsGain = 1.0f;
				fullMix.bassGain = 1.0f;
				if (sigBreakActive_ && pack.Break(sigBreakIdx_).unisonStaccato) {
					fullMix.chordGain = 0.0f;
					fullMix.leadGain = 0.0f;
					fullMix.orchestraGain = pack.Break(sigBreakIdx_).orchestralSurge ? 0.90f : 0.0f;
					fullMix.filterBias = 0.22f;
				} else {
					fullMix.chordGain = 1.0f;
					fullMix.leadGain = 1.0f;
					fullMix.orchestraGain = 1.0f;
					fullMix.filterBias = sigBreakActive_ ? 0.14f : 0.0f;
				}
				dspSynth_.SetArrangementMix(fullMix);
				dspSynth_.SetDubstepCleanSubOnly(false);
			} else {
				if (genreSpecialActive_ && !failMode_ && songDirector_.CurrentSongMode() == music::SongMode::FreeFlightGroove) {
					if (genreSpecialEndPending_ || genreSpecialBarsRemaining_ == 0u) {
						const music::GenreId endedGenre = genreSpecialGenre_;
						genreSpecialActive_ = false;
						genreSpecialEndPending_ = false;
						genreSpecialBarsRemaining_ = 0u;
						genreSpecialElapsedBars_ = 0u;
						soloLeadMuteSteps_ = 0u;
						dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
						TriggerNote(music::kDrumChannel, music::kCrash, 122u, DurationFromSixteenths(6.0));
						TriggerNote(music::kDrumChannel, music::kKick, 124u, drumGate);
						if (endedGenre == music::GenreId::DarkTechno) {
							const music::MidiNote slamRoot = music::DegreeToMidi(activeKey_, activeChordDegree_, 2);
							TriggerBassNote(slamRoot, 126u, DurationFromSixteenths(4.0), true, false, music::WobbleRate::None, false);
						}
					} else {
						++genreSpecialElapsedBars_;
						--genreSpecialBarsRemaining_;
						dspSynth_.SetArrangementMix(MakeGenreSpecialMix(genreSpecialGenre_));
					}
				} else {
					dspSynth_.SetArrangementMix(songDirector_.CurrentMix());
				}
				if (songDirector_.CurrentSongMode() == music::SongMode::LockInBuild) {
					const music::BuildStageProfile& stageProf = songDirector_.ActiveBuildStageProfile();
					dspSynth_.SetDubstepCleanSubOnly(!songDirector_.IsEvolutionBridgeActive() &&
													activeGenre_ == music::GenreId::Dubstep &&
													stageProf.cleanSubOnly);
				} else {
					dspSynth_.SetDubstepCleanSubOnly(false);
				}
			}

			if (!failMode_) {
				const uint8_t barsPerChord = (activeProg.barsPerChord > 0u) ? activeProg.barsPerChord : 1u;
				const uint8_t progLen = (activeProg.length > 0u) ? activeProg.length : 1u;
				if (chordBarCounter_ >= barsPerChord) {
					chordBarCounter_ = 0u;
					activeChordIndex_ = static_cast<uint8_t>((activeChordIndex_ + 1u) % progLen);
					activeChordDegree_ = activeProg.DegreeAt(activeChordIndex_);
					RebuildArpChord();
				}
				++chordBarCounter_;
			}
		}

		if (spotlightFillPending_ && step.stepInBar == pendingSpotlightTargetStep_ && !inBreakdown && !failMode_ && !sigBreakActive_) {
			spotlightFillPending_ = false;
			StartSpotlightFillInternal(pendingSpotlightFillType_, pendingSpotlightFillBrief_, step.stepInBar);
		}

		const music::SignatureBreak& activeBreak = pack.Break(sigBreakIdx_);
		const bool transitionCueNow = !failMode_ && !sigBreakActive_ &&
			(songDirector_.IsTransitionCueActive() || pendingBreakdownExit_ ||
			 (bdPhase == kBreakdownPhaseDrop && dspSynth_.IsInBreakdownFinalBar()));
		const bool harmonicPullBack = transitionCueNow && (step.stepInBar >= 14u);

		if (sigBreakActive_ && !inBreakdown && !failMode_) {
			const float frac = static_cast<float>(sigBreakBar_ * 16u + step.stepInBar) / 31.0f;
			sectionFilterOpen = activeBreak.filterSweepStart + (activeBreak.filterSweepEnd - activeBreak.filterSweepStart) * frac;
		} else if (genreSpecialActive_ && !inBreakdown && !failMode_ && songDirector_.CurrentSongMode() == music::SongMode::FreeFlightGroove) {
			const float spFrac = std::clamp(
				(static_cast<float>(genreSpecialElapsedBars_ > 0u ? (genreSpecialElapsedBars_ - 1u) : 0u) * 16.0f + static_cast<float>(step.stepInBar)) / 127.0f,
				0.0f,
				1.0f);
			if (genreSpecialGenre_ == music::GenreId::DarkTechno) {
				sectionFilterOpen = 0.38f + spFrac * 0.60f;
			} else if (genreSpecialGenre_ == music::GenreId::MelodicHouse) {
				sectionFilterOpen = 0.42f + spFrac * 0.46f;
			} else {
				sectionFilterOpen = std::max(sectionFilterOpen, 0.72f);
			}
		} else if (!inBreakdown && !failMode_ && songDirector_.CurrentSongMode() == music::SongMode::LockInBuild) {
			if (songDirector_.IsEvolutionBridgeActive()) {
				sectionFilterOpen = std::clamp(0.58f + static_cast<float>(songDirector_.BuildStepsCommitted()) * 0.14f, 0.58f, 0.90f);
			} else {
				sectionFilterOpen = songDirector_.ActiveBuildStageProfile().filterOpenness;
			}
		}
		if (transitionCueNow && step.stepInBar >= 8u) {
			const float cueLift = static_cast<float>(step.stepInBar - 8u) / 7.0f * 0.16f;
			sectionFilterOpen = std::min(1.0f, sectionFilterOpen + cueLift);
		}
		dspSynth_.SetSectionFilterOpenness(sectionFilterOpen);
		const bool spotlightActive = (spotlightFillStepsRemaining_ > 0u) && !inBreakdown && !failMode_ && !sigBreakActive_;
		const bool spotlightDrum = spotlightActive && (spotlightFillType_ == FillSpotlightType::Drum);
		const bool spotlightBass = spotlightActive && (spotlightFillType_ == FillSpotlightType::Bass);
		const bool spotlightLead = spotlightActive && (spotlightFillType_ == FillSpotlightType::GuitarLead);
		const bool isMetalGenre = (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal);
		const bool lockInDoubleBass = (!inBreakdown && !sigBreakActive_ &&
									   songDirector_.CurrentSongMode() == music::SongMode::LockInBuild &&
									   songDirector_.ActiveBuildStageProfile().doubleBassKick);

		if (transitionCueNow && !inBreakdown && step.stepInBar == 12u) {
			if (isMetalGenre) {
				TriggerNote(music::kDrumChannel, music::kChina, 98u, DurationFromSixteenths(3.5));
			} else {
				dspSynth_.TriggerDashWhoosh(true);
			}
		}
		if (transitionCueNow && !inBreakdown && step.stepInBar >= 12u) {
			const uint8_t cueDrum = (step.stepInBar == 12u)
				? music::kHighTom
				: ((step.stepInBar == 13u) ? music::kMidTom : music::kSnare);
			const uint8_t cueVel = static_cast<uint8_t>(88u + (step.stepInBar - 12u) * 11u);
			TriggerNote(music::kDrumChannel, cueDrum, cueVel, drumGate);
			if (step.stepInBar == 15u) {
				TriggerNote(music::kDrumChannel, music::kLowTom, 114u, drumGate);
			}
		}
		if (harmonicPullBack) {
			dspSynth_.ChokeSustainForStopTime();
			ChokeTsfGuitarNotes();
		}

		dspSynth_.SetDoubleBassKickMode(
			(bdPhase == kBreakdownPhaseDrop && activeBd.doubleBassDrop) ||
			(sigBreakActive_ && activeBreak.doubleBassBar1 && sigBreakBar_ == 0u) ||
			(spotlightDrum && isMetalGenre) ||
			lockInDoubleBass ||
			(activeGenre_ == music::GenreId::SymphonicMetal && (intensityLayer_ >= 3u || buildUnlockedFullGroove_) && !inBreakdown));

		const uint32_t patStep = static_cast<uint32_t>((step.bar & 3u) * 16u + step.stepInBar);
		const music::MidiNote bassRoot = music::DegreeToMidi(activeKey_, activeChordDegree_, 2);

		auto triggerNoteStep = [&](uint8_t channel, const music::NoteStep& ns, int baseOctave, double durScale) {
			if (ns.velocity == 0u) {
				return;
			}
			const int targetOct = baseOctave + static_cast<int>(ns.octaveOffset);
			const music::MidiNote midi = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(ns.scaleDegree), targetOct);
			const uint32_t dur = DurationFromSixteenths(static_cast<double>(std::max<uint8_t>(1u, ns.gateSixteenths)) * durScale);
			if (channel == kBassChannel) {
				TriggerBassNote(midi, ns.velocity, dur, ns.accent, ns.palmMute, ns.wobbleRate);
			} else if (channel == kLeadChannel && dspSynth_.Profile().metalLeadGuitarMode) {
				TriggerGuitarLeadNote(midi, ns.velocity, dur, ns.accent, ns.accent);
			} else {
				TriggerNote(channel, midi, ns.velocity, dur);
			}
		};

		if (failMode_) {
			if (step.stepInBar == 0u) {
				TriggerNote(music::kDrumChannel, music::kKick, 88u, drumGate);
				TriggerBassNote(bassRoot, 72u, DurationFromSixteenths(4.0), false, false, music::WobbleRate::None);
			} else if (step.stepInBar == 2u) {
				TriggerNote(music::kDrumChannel, music::kKick, 54u, drumGate);
			} else if (step.stepInBar == 8u) {
				TriggerNote(music::kDrumChannel, music::kKick, 70u, drumGate);
			}
		} else if (bdPhase == kBreakdownPhaseTension) {
			// Genre-authentic Breakdown Tension arrangement
			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = bdSection.drums.CollectStepHits(patStep, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			const music::NoteStep& bassStep = bdSection.bass.StepAt(patStep);
			triggerNoteStep(kBassChannel, bassStep, 2, 0.90);

			// Lush sustained chords / orchestral choir + string swells in atmospheric breakdowns
			if (step.stepInBar == 0u &&
				(activeGenre_ == music::GenreId::MelodicHouse ||
				 activeGenre_ == music::GenreId::Dubstep ||
				 activeGenre_ == music::GenreId::SymphonicMetal ||
				 activeBd.orchestralFocus)) {
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t padVel = (activeGenre_ == music::GenreId::MelodicHouse) ? 94u : 76u;
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], padVel, DurationFromSixteenths(12.0));
					if (activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) {
						TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], 96u, DurationFromSixteenths(14.0));
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 90u, DurationFromSixteenths(14.0));
					} else if (activeGenre_ == music::GenreId::MelodicHouse) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 74u, DurationFromSixteenths(12.0));
					}
				}
				if (activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) {
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 114u, DurationFromSixteenths(6.0));
				}
			}

			// Symphonic Metal breakdown tension tremolo + marcato string ostinato
			if ((activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) && (step.stepInBar % 2u) == 0u) {
				const music::NoteStep& leadStep = bdSection.lead.StepAt(patStep);
				if (leadStep.velocity > 0u) {
					const music::MidiNote ostinatoMidi = music::DegreeToMidi(
						activeKey_, activeChordDegree_ + static_cast<int>(leadStep.scaleDegree), 4);
					TriggerOrchestralNote(kOrchTremoloStringsChannel, ostinatoMidi, 96u, DurationFromSixteenths(2.0));
					TriggerOrchestralNote(kOrchMarcatoStringsChannel, ostinatoMidi, 88u, DurationFromSixteenths(1.2));
				}
			}

			if (arpRemainingSteps_ == 0u) {
				const music::NoteStep& leadStep = bdSection.lead.StepAt(patStep);
				triggerNoteStep(kLeadChannel, leadStep, 4, 0.90);
			}
		} else if (bdPhase == kBreakdownPhaseDrop) {
			// Genre-authentic Breakdown Drop climax (1-bar turnaround fill on final bar)
			const bool inFinalBdBar = dspSynth_.IsInBreakdownFinalBar();
			const music::DrumKitPattern& dropDrums = inFinalBdBar
				? pack.fills[activeFillIndex_ % music::kGenreFillCount].drums
				: bdSection.drums;
			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = dropDrums.CollectStepHits(patStep, hits);
			const music::NoteStep& bassStep = bdSection.bass.StepAt(patStep);
			const music::NoteStep& leadStep = bdSection.lead.StepAt(patStep);

			// Crushing metal breakdown silence between syncopated chugs & unison slams
			if (isMetalGenre && hitCount == 0u && bassStep.velocity == 0u && leadStep.velocity == 0u) {
				dspSynth_.ChokeSustainForStopTime();
				ChokeTsfGuitarNotes();
				ChokeTsfBassNotes();
			}

			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			triggerNoteStep(kBassChannel, bassStep, 2, isMetalGenre ? 0.88 : 0.92);

			// Drop chord stabs + brass/choir/timpani epic hits
			const bool fireDropChord = (activeGenre_ == music::GenreId::MelodicHouse)
				? (step.stepInBar == 0u || step.stepInBar == 6u || step.stepInBar == 12u)
				: (isMetalGenre ? (bassStep.velocity > 0u && bassStep.accent) : (step.stepInBar == 0u));
			if (fireDropChord) {
				const music::Chord dropChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(dropChord);
				const double stabSixteenths = (activeGenre_ == music::GenreId::MelodicHouse) ? 3.5 : (isMetalGenre ? 2.0 : 4.5);
				const uint8_t stabVel = isMetalGenre ? 68u : 98u;
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, DurationFromSixteenths(stabSixteenths));
					if (activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) {
						TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], 108u, DurationFromSixteenths(isMetalGenre ? 3.5 : 12.0));
						TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[i], 114u, DurationFromSixteenths(2.2));
					} else if (activeGenre_ == music::GenreId::MelodicHouse) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 82u, DurationFromSixteenths(6.0));
					}
				}
				if (activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) {
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 122u, DurationFromSixteenths(2.5));
				}
			}

			if (isMetalGenre) {
				// Ground-pounding metal breakdowns use tight high-register Distortion Guitar / Heavy Octave-Fifth Power Accents
				if (leadStep.velocity > 0u) {
					const int accentOct = 4 + static_cast<int>(leadStep.octaveOffset);
					const music::MidiNote accentMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(leadStep.scaleDegree), accentOct);
					if (guitarSynth_ != nullptr) {
						const uint32_t accentSamples = DurationFromSixteenths(static_cast<double>(std::max<uint8_t>(1u, leadStep.gateSixteenths)));
						TriggerGuitarLeadNote(accentMidi, leadStep.velocity, accentSamples, false, true);
					} else {
						const float accentDurSec = std::clamp(
							static_cast<float>(std::max<uint8_t>(1u, leadStep.gateSixteenths)) *
								static_cast<float>(clock_.SamplesPerSixteenth()) / static_cast<float>(kSampleRate),
							0.10f,
							0.24f);
						dspSynth_.TriggerPinchHarmonic(accentMidi, leadStep.velocity, accentDurSec);
					}
				}
			} else {
				if (arpRemainingSteps_ == 0u) {
					triggerNoteStep(kLeadChannel, leadStep, 4, 0.85);
				}
			}
		} else if (sigBreakActive_) {
			// 2-bar Genre Signature Break (tight synchronized drums, riff, lead & orchestral/stop-time hits)
			const uint32_t breakStep = static_cast<uint32_t>(sigBreakBar_ * 16u + step.stepInBar);

			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = activeBreak.drums.CollectStepHits(breakStep, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			const music::NoteStep& riffStep = activeBreak.riff.StepAt(breakStep);
			const music::NoteStep& leadStep = activeBreak.lead.StepAt(breakStep);

			if ((activeBreak.stopTimeHits || activeBreak.unisonStaccato) &&
				hitCount == 0u && riffStep.velocity == 0u &&
				(activeBreak.unisonStaccato || leadStep.velocity == 0u)) {
				// Razor-sharp dead silence between stop-time / unison staccato hits
				dspSynth_.ChokeSustainForStopTime();
				if (activeBreak.unisonStaccato) {
					dspSynth_.ChokeLeadAndPadForUnison();
					ChokeTsfBassNotes();
				}
				ChokeTsfGuitarNotes();
			}

			triggerNoteStep(kBassChannel, riffStep, 2, activeBreak.unisonStaccato ? 0.78 : 0.90);

			if (activeBreak.unisonStaccato && hitCount > 0u && riffStep.velocity > 0u) {
				++unisonHitCounter_;
			}

			if (!activeBreak.unisonStaccato) {
				if (activeBreak.orchestralSurge && leadStep.velocity > 0u) {
					const int targetOct = 4 + static_cast<int>(leadStep.octaveOffset);
					const music::MidiNote orchNote = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(leadStep.scaleDegree), targetOct);
					const uint32_t orchDur = DurationFromSixteenths(static_cast<double>(std::max<uint8_t>(1u, leadStep.gateSixteenths)));
					TriggerOrchestralNote(kOrchTremoloStringsChannel, orchNote, 110u, orchDur);
					TriggerOrchestralNote(kOrchMarcatoStringsChannel, orchNote, 102u, DurationFromSixteenths(1.0));
					if (leadStep.accent) {
						TriggerOrchestralNote(kOrchBrassChannel, orchNote, 114u, orchDur);
						TriggerOrchestralNote(kOrchChoirChannel, orchNote, 108u, DurationFromSixteenths(4.0));
					}
				}

				if (activeBreak.orchestralSurge && (step.stepInBar == 0u || (activeBreak.stopTimeHits && leadStep.velocity > 0u))) {
					const music::Chord surgeChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true));
					for (uint8_t i = 0; i < surgeChord.count; ++i) {
						TriggerOrchestralNote(kOrchStringsChannel, surgeChord.notes[i], 104u, DurationFromSixteenths(4.0));
						if (activeGenre_ == music::GenreId::SymphonicMetal) {
							TriggerOrchestralNote(kOrchChoirChannel, surgeChord.notes[i], 106u, DurationFromSixteenths(4.0));
						}
					}
					if (activeGenre_ == music::GenreId::SymphonicMetal) {
						TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 122u, DurationFromSixteenths(3.0));
					}
				}

				if (arpRemainingSteps_ == 0u) {
					triggerNoteStep(kLeadChannel, leadStep, 4, 0.88);
				}
			} else if (activeBreak.orchestralSurge && riffStep.velocity > 0u && riffStep.accent) {
				// Pure unison percussion/brass slam locked strictly to the staccato hit (zero melody)
				TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 124u, DurationFromSixteenths(1.5));
			}
		} else if (songDirector_.CurrentSongMode() == music::SongMode::LockInBuild && !spotlightActive) {
			// Progressive State-Driven Build Stage (0 -> 5) OR 3-step Seamless Evolution Bridge
			const music::BuildStageProfile& stageProf = songDirector_.ActiveBuildStageProfile();
			const bool inEvoBridge = songDirector_.IsEvolutionBridgeActive();
			const bool stopPocket = !inEvoBridge && stageProf.stopTimeEndPocket && (step.stepInBar >= 12u) && ((step.bar & 1u) != 0u);
			const bool callResponse = songDirector_.BuildCallResponseActive();
			const uint8_t callRespKind = songDirector_.BuildCallResponseKind();

			if (stopPocket) {
				dspSynth_.ChokeSustainForStopTime();
				dspSynth_.ChokeLeadAndPadForUnison();
				ChokeTsfGuitarNotes();
				ChokeTsfBassNotes();
			} else {
				const music::DrumKitPattern& stageDrums = (inEvoBridge || stageProf.usePoolDrums) ? songDirector_.ActiveDrums() : stageProf.drums;
				std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
				const size_t hitCount = stageDrums.CollectStepHits(step.stepInBar, hits);
				for (size_t i = 0; i < hitCount; ++i) {
					TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
				}
				if (callResponse && (step.bar & 1u) != 0u && step.stepInBar == 14u) {
					TriggerNote(music::kDrumChannel, music::kSnare, 108u, drumGate);
				}

				const bool flourishActive = (leadFlourishStepsRemaining_ > 0u);
				if ((inEvoBridge || stageProf.enableBass) && !flourishActive) {
					const music::MelodicPattern& stageBassPat = (inEvoBridge || stageProf.usePoolBass) ? songDirector_.ActiveBass() : stageProf.bass;
					music::NoteStep bassStep = stageBassPat.StepAt(patStep);
					if (bassStep.velocity > 0u) {
						if (callResponse && (step.bar & 1u) != 0u && step.stepInBar >= 8u) {
							if (callRespKind == 0u) {
								bassStep.octaveOffset = static_cast<int8_t>(bassStep.octaveOffset + 1);
							} else if (callRespKind == 1u && (step.stepInBar & 2u) != 0u) {
								bassStep.accent = true;
							}
						}
						const int targetOct = 2 + static_cast<int>(bassStep.octaveOffset);
						const music::MidiNote midi = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(bassStep.scaleDegree), targetOct);
						const uint32_t dur = DurationFromSixteenths(static_cast<double>(std::max<uint8_t>(1u, bassStep.gateSixteenths)) * 0.90);
						TriggerBassNote(midi, bassStep.velocity, dur, bassStep.accent, bassStep.palmMute, bassStep.wobbleRate, inEvoBridge ? isMetalGenre : stageProf.enableMetalBass);
					}
				}

				if ((inEvoBridge || stageProf.enableChords) && (step.stepInBar == 0u || (songDirector_.BuildStage() >= 4u && step.stepInBar == 8u))) {
					const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
					const music::Chord voiced = music::SpreadVoicing(baseChord);
					const uint8_t padVel = static_cast<uint8_t>(std::min<int>(104, 68 + static_cast<int>(songDirector_.BuildStage()) * 8));
					for (uint8_t c = 0; c < voiced.count; ++c) {
						TriggerNote(kPadChannel, voiced.notes[c], padVel, DurationFromSixteenths(10.0));
						if (stageProf.enableTremoloStrings || (inEvoBridge && activeGenre_ == music::GenreId::SymphonicMetal)) {
							TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[c], 86u, DurationFromSixteenths(12.0));
						}
						if (stageProf.enableChoir) {
							TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[c], 96u, DurationFromSixteenths(12.0));
						}
						if (stageProf.enableBrass) {
							TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[c], 106u, DurationFromSixteenths(4.0));
						}
					}
				}

				if (stageProf.enableTimpani && (step.stepInBar == 0u || (songDirector_.BuildStage() >= 3u && step.stepInBar == 8u))) {
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 108u, DurationFromSixteenths(4.0));
				}

				if (!inEvoBridge && stageProf.enableTremoloStrings && (step.stepInBar % 2u) == 0u) {
					const music::NoteStep& ostStep = songDirector_.ActiveLead().StepAt(patStep);
					if (ostStep.velocity > 0u) {
						const music::MidiNote ostMidi = music::DegreeToMidi(
							activeKey_, activeChordDegree_ + static_cast<int>(ostStep.scaleDegree), 4 + static_cast<int>(ostStep.octaveOffset));
						TriggerOrchestralNote(kOrchTremoloStringsChannel, ostMidi, 96u, DurationFromSixteenths(1.8));
						if (songDirector_.BuildStage() >= 3u) {
							TriggerOrchestralNote(kOrchMarcatoStringsChannel, ostMidi, 88u, DurationFromSixteenths(1.0));
						}
					}
				}

				// Clean lead pull-back during Evolution Bridge until final step / normal pre-drop buildup stages
				// OR blazing genre-authentic Lead Flourish solo when LeadFlourishGate is active
				const bool allowBridgePreDropLead = inEvoBridge && (songDirector_.BuildStepsCommitted() >= 2u);
				if (flourishActive && !harmonicPullBack) {
					const music::MelodicPattern& flPat = songDirector_.ActiveComposed().leadFlourish;
					const music::NoteStep& flStep = flPat.StepAt(leadFlourishStepIdx_);
					if (flStep.velocity > 0u) {
						const int flOct = 4 + static_cast<int>(flStep.octaveOffset);
						const music::MidiNote flMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(flStep.scaleDegree), flOct);
						const uint32_t flDur = DurationFromSixteenths(static_cast<double>(std::max<uint8_t>(1u, flStep.gateSixteenths)) * 0.92);
						if (activeGenre_ == music::GenreId::SymphonicMetal) {
							TriggerGuitarLeadNote(flMidi, flStep.velocity, flDur, flStep.accent, true);
							TriggerOrchestralNote(kOrchTremoloStringsChannel, flMidi, flStep.velocity, flDur);
							TriggerOrchestralNote(kOrchMarcatoStringsChannel, flMidi, 102u, DurationFromSixteenths(1.0));
						} else if (activeGenre_ == music::GenreId::GrooveMetal) {
							TriggerGuitarLeadNote(flMidi, flStep.velocity, flDur, flStep.accent, true);
						} else if (activeGenre_ == music::GenreId::Dubstep) {
							TriggerNote(kLeadChannel, flMidi, flStep.velocity, flDur);
							const music::MidiNote growlMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(flStep.scaleDegree), 2);
							TriggerBassNote(growlMidi, 114u, flDur, true, false, music::WobbleRate::Sixteenth, false);
						} else if (activeGenre_ == music::GenreId::MelodicHouse) {
							TriggerNote(kLeadChannel, flMidi, flStep.velocity, flDur);
							TriggerOrchestralNote(kOrchStringsChannel, flMidi, 92u, DurationFromSixteenths(2.0));
						} else {
							TriggerNote(kLeadChannel, flMidi, flStep.velocity, flDur);
						}
					}
					++leadFlourishStepIdx_;
					--leadFlourishStepsRemaining_;
				} else if (!harmonicPullBack && arpRemainingSteps_ == 0u && ((stageProf.enableLead || stageProf.enableArp) && (!inEvoBridge || allowBridgePreDropLead))) {
					const music::MelodicPattern& motif = (stageProf.enableLead || allowBridgePreDropLead)
						? songDirector_.ActiveLead()
						: pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount];
					music::NoteStep leadStep = motif.StepAt(patStep);
					if (leadStep.velocity > 0u) {
						if (callResponse && (step.bar & 1u) != 0u && callRespKind == 2u && step.stepInBar >= 12u) {
							leadStep.octaveOffset = static_cast<int8_t>(leadStep.octaveOffset + 1);
							leadStep.accent = true;
						}
						triggerNoteStep(kLeadChannel, leadStep, 4 + static_cast<int>(songDirector_.AutoOctaveShift()), 0.85);
					}
				}
			}
		} else if (genreSpecialActive_ && !spotlightActive && songDirector_.CurrentSongMode() == music::SongMode::FreeFlightGroove) {
			const uint8_t sBar = (genreSpecialElapsedBars_ > 0u) ? static_cast<uint8_t>(genreSpecialElapsedBars_ - 1u) : 0u;
			switch (genreSpecialGenre_) {
			case music::GenreId::MelodicHouse: {
				// VELVET BRIDGE: strip drums back to lush atmospheric chords & echoing plucks before crisp bar-end re-entry
				if (sBar >= 4u && (step.stepInBar == 0u || step.stepInBar == 8u)) {
					TriggerNote(music::kDrumChannel, music::kKick, static_cast<uint8_t>(76u + (sBar - 4u) * 8u), drumGate);
				}
				if (sBar >= 6u && (step.stepInBar % 4u) == 2u) {
					TriggerNote(music::kDrumChannel, music::kClosedHat, 72u, drumGate);
				}
				if (sBar == 7u && step.stepInBar >= 12u) {
					TriggerNote(music::kDrumChannel, music::kSnare, static_cast<uint8_t>(84u + (step.stepInBar - 12u) * 10u), drumGate);
				}
				if (step.stepInBar == 0u || step.stepInBar == 8u) {
					const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
					const music::Chord voiced = music::SpreadVoicing(baseChord);
					for (uint8_t i = 0; i < voiced.count; ++i) {
						TriggerNote(kPadChannel, voiced.notes[i], 92u, DurationFromSixteenths(10.0));
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 82u, DurationFromSixteenths(12.0));
					}
					TriggerBassNote(bassRoot, 86u, DurationFromSixteenths(6.0), false, false, music::WobbleRate::None, false);
				}
				if (step.stepInBar == 0u || step.stepInBar == 3u || step.stepInBar == 6u || step.stepInBar == 10u || step.stepInBar == 14u) {
					static constexpr std::array<int, 5> kPluckDegrees = { 4, 6, 7, 9, 4 };
					const int deg = kPluckDegrees[step.stepInBar % kPluckDegrees.size()];
					const music::MidiNote pluckMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + deg, 5);
					TriggerNote(kLeadChannel, pluckMidi, 96u, DurationFromSixteenths(2.0));
				}
				break;
			}

			case music::GenreId::GrooveMetal: {
				// SHRED SOLO: tight rhythm pocket while TriggerSoloRibbonNote drives lead guitar
				std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
				const size_t hitCount = songDirector_.ActiveDrums().CollectStepHits(step.stepInBar, hits);
				for (size_t i = 0; i < hitCount; ++i) {
					TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
				}
				music::NoteStep pocketBass = songDirector_.ActiveBass().StepAt(patStep);
				if (pocketBass.velocity > 0u) {
					pocketBass.palmMute = true;
					pocketBass.velocity = static_cast<uint8_t>(std::min<int>(108, static_cast<int>(pocketBass.velocity)));
					triggerNoteStep(kBassChannel, pocketBass, 2, 0.85);
				}
				break;
			}

			case music::GenreId::SymphonicMetal: {
				// VIRTUOSO CADENZA: sweeping choir + tremolo strings under neoclassical player-driven solo
				std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
				const size_t hitCount = songDirector_.ActiveDrums().CollectStepHits(step.stepInBar, hits);
				for (size_t i = 0; i < hitCount; ++i) {
					TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
				}
				const music::NoteStep& bassStep = songDirector_.ActiveBass().StepAt(patStep);
				triggerNoteStep(kBassChannel, bassStep, 2, 0.88);
				if (step.stepInBar == 0u || step.stepInBar == 8u) {
					const music::Chord symChord = music::SpreadVoicing(music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true));
					for (uint8_t i = 0; i < symChord.count; ++i) {
						TriggerOrchestralNote(kOrchChoirChannel, symChord.notes[i], 106u, DurationFromSixteenths(10.0));
						TriggerOrchestralNote(kOrchStringsChannel, symChord.notes[i], 100u, DurationFromSixteenths(10.0));
					}
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 114u, DurationFromSixteenths(3.0));
				}
				if ((step.stepInBar % 2u) == 0u && soloLeadMuteSteps_ == 0u) {
					const music::NoteStep& ostStep = songDirector_.ActiveLead().StepAt(patStep);
					if (ostStep.velocity > 0u) {
						const music::MidiNote ostMidi = music::DegreeToMidi(
							activeKey_, activeChordDegree_ + static_cast<int>(ostStep.scaleDegree), 4 + static_cast<int>(ostStep.octaveOffset));
						TriggerOrchestralNote(kOrchTremoloStringsChannel, ostMidi, 98u, DurationFromSixteenths(1.8));
					}
				}
				break;
			}

			case music::GenreId::DarkTechno: {
				// ACID HYPNOSIS: hypnotic rising 16th-note resonant acid build into heavy bar-end bass slam
				if ((step.stepInBar & 3u) == 0u) {
					TriggerNote(music::kDrumChannel, music::kKick, 124u, drumGate);
				} else if ((step.stepInBar & 3u) == 2u) {
					TriggerNote(music::kDrumChannel, music::kOpenHat, 94u, drumGate);
				}
				if (sBar == 7u && step.stepInBar >= 12u) {
					TriggerNote(music::kDrumChannel, music::kSnare, static_cast<uint8_t>(96u + (step.stepInBar - 12u) * 9u), drumGate);
				}
				static constexpr std::array<int, 8> kAcidSeq = { 0, 0, 7, 0, 3, 5, 0, 10 };
				const int deg = kAcidSeq[step.stepInBar % kAcidSeq.size()];
				const int oct = ((step.stepInBar % 5u) == 4u) ? 3 : 2;
				const music::MidiNote acidMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + deg, oct);
				const bool acidAccent = ((step.stepInBar % 3u) == 0u) || (sBar >= 6u);
				const uint8_t vel = static_cast<uint8_t>(std::min<int>(126, 94 + static_cast<int>(sBar) * 4));
				TriggerBassNote(acidMidi, vel, DurationFromSixteenths(0.90), acidAccent, false, music::WobbleRate::None, false);
				if ((step.stepInBar & 1u) == 0u) {
					const music::MidiNote highSeq = music::DegreeToMidi(activeKey_, activeChordDegree_ + deg, 4);
					TriggerNote(kLeadChannel, highSeq, static_cast<uint8_t>(74u + sBar * 4u), DurationFromSixteenths(0.8));
				}
				break;
			}

			case music::GenreId::Dubstep:
			default: {
				// RIDDIM OVERLOAD: heavy half-time FM vowel growl & clean sub impacts
				if (step.stepInBar == 0u) {
					TriggerNote(music::kDrumChannel, music::kKick, 127u, drumGate);
				} else if (step.stepInBar == 8u) {
					TriggerNote(music::kDrumChannel, music::kSnare, 124u, drumGate);
					TriggerNote(music::kDrumChannel, music::kClap, 118u, drumGate);
				} else if ((step.stepInBar & 1u) == 0u) {
					TriggerNote(music::kDrumChannel, music::kClosedHat, 92u, drumGate);
				}
				if (step.stepInBar == 0u || step.stepInBar == 4u || step.stepInBar == 6u ||
					step.stepInBar == 8u || step.stepInBar == 12u || step.stepInBar == 14u) {
					const int degOff = (step.stepInBar == 6u || step.stepInBar == 14u) ? 3 : 0;
					const music::MidiNote growlMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + degOff, 2);
					const music::WobbleRate rate = (step.stepInBar >= 12u) ? music::WobbleRate::EighthTriplet : music::WobbleRate::Eighth;
					TriggerBassNote(growlMidi, 124u, DurationFromSixteenths(2.0), true, false, rate, false);
				}
				if (step.stepInBar == 0u || step.stepInBar == 8u) {
					const music::MidiNote hitLead = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 4);
					TriggerNote(kLeadChannel, hitLead, 96u, DurationFromSixteenths(2.0));
				}
				break;
			}
			}
		} else if (intensityLayer_ == 0u && !spotlightActive && !buildUnlockedFullGroove_) {
			// Layer 0 (Calm Intro): stripped genre groove keeping authentic half-time vs 4x4 feel
			const bool playKick = halfTimeFeel
				? (step.stepInBar == 0u || step.stepInBar == 10u)
				: (step.stepInBar == 0u || step.stepInBar == 4u || step.stepInBar == 8u || step.stepInBar == 12u);
			if (playKick) {
				const uint8_t kickVel = (step.stepInBar == 0u || step.stepInBar == 8u) ? 112u : 94u;
				TriggerNote(music::kDrumChannel, music::kKick, kickVel, drumGate);
			}
			const music::NoteStep& bassStep = songDirector_.ActiveBass().StepAt(patStep);
			if (bassStep.velocity > 0u && (step.stepInBar == 0u || step.stepInBar == 8u || bassStep.accent)) {
				music::NoteStep calmStep = bassStep;
				calmStep.velocity = static_cast<uint8_t>(std::min<int>(96, static_cast<int>(bassStep.velocity) * 3 / 4));
				triggerNoteStep(kBassChannel, calmStep, 2, 0.90);
			}
		} else {
			// Layers 1..4 (or active Spotlight Fill / LockInBuild Drop): Combinatorial SongDirector drums + bass/riff + lead + orchestral bus
			const uint8_t effectiveLayer = buildUnlockedFullGroove_
				? static_cast<uint8_t>(std::max<uint8_t>(intensityLayer_, 4u))
				: intensityLayer_;
			if (spotlightBass) {
				// Bass Spotlight: thin drums to a clean kick/hat pulse only so the bass solo owns the mix
				if (step.stepInBar == 0u || step.stepInBar == 8u) {
					TriggerNote(music::kDrumChannel, music::kKick, 108u, drumGate);
				} else if (step.stepInBar == 2u || step.stepInBar == 6u || step.stepInBar == 10u || step.stepInBar == 14u) {
					TriggerNote(music::kDrumChannel, music::kClosedHat, 84u, drumGate);
				}
			} else {
				const music::GenreFillPattern& fillPat = pack.fills[activeFillIndex_ % music::kGenreFillCount];
				const music::DrumKitPattern& activeDrums = spotlightDrum
					? pack.fills[spotlightFillPatternIdx_ % music::kGenreFillCount].drums
					: (fillActiveThisBar_
						? fillPat.drums
						: (customDrumPresetOverride_ ? drumPattern_ : songDirector_.ActiveDrums()));
				const uint32_t drumStep = spotlightDrum ? static_cast<uint32_t>(spotlightFillStepIdx_) : static_cast<uint32_t>(step.stepInBar);

				std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
				const size_t hitCount = activeDrums.CollectStepHits(drumStep, hits);
				const int accentBoost = songDirector_.AccentBoostActive() ? 6 : 0;
				for (size_t i = 0; i < hitCount; ++i) {
					const uint8_t v = static_cast<uint8_t>(std::min<int>(127, static_cast<int>(hits[i].velocity) + accentBoost));
					TriggerNote(music::kDrumChannel, hits[i].note, v, drumGate);
				}
			}

			// Layer 4 (Overdrive): Extra percussion punctuation when not already in a fill
			if (effectiveLayer >= 4u && !fillActiveThisBar_ && !spotlightActive) {
				if (step.stepInBar == 0u && (step.bar % 2u) == 0u &&
					activeGenre_ != music::GenreId::GrooveMetal &&
					activeGenre_ != music::GenreId::SymphonicMetal) {
					TriggerNote(music::kDrumChannel, music::kCrash, 82u, DurationFromSixteenths(4.0));
				}
			}

			// Active combinatorial bass / wobble / distorted guitar riff (or 1-bar Bass Spotlight Fill)
			if (spotlightBass) {
				const music::MelodicPattern& bassFillPat = pack.BassFill(spotlightFillPatternIdx_);
				const music::NoteStep& bfStep = bassFillPat.StepAt(spotlightFillStepIdx_);
				if (bfStep.velocity > 0u) {
					if (isMetalGenre) {
						const int targetOct = 2 + static_cast<int>(bfStep.octaveOffset);
						const music::MidiNote gtrMidi = music::DegreeToMidi(activeKey_, activeChordDegree_ + static_cast<int>(bfStep.scaleDegree), targetOct);
						const uint32_t dur = DurationFromSixteenths(static_cast<double>(std::max<uint8_t>(1u, bfStep.gateSixteenths)) * 0.92);
						TriggerMetalBassNote(gtrMidi, bfStep.velocity, dur, bfStep.accent, bfStep.palmMute);
					} else {
						triggerNoteStep(kBassChannel, bfStep, 2, 0.92);
					}
				}
			} else {
				const music::GenreFillPattern& fillPat = pack.fills[activeFillIndex_ % music::kGenreFillCount];
				const music::MelodicPattern& activeBassPat = fillActiveThisBar_ ? fillPat.riff : songDirector_.ActiveBass();
				const music::NoteStep& bassStep = activeBassPat.StepAt(patStep);
				triggerNoteStep(kBassChannel, bassStep, 2, 0.90);
			}

			const music::ArrangementPhase arrPhase = songDirector_.CurrentPhase();

			// Layer 2+ (Momentum / Flow / Overdrive): Harmonic chord stabs & orchestral bus swells
			if (effectiveLayer >= 2u && step.stepInBar == 0u && !spotlightActive) {
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t stabVel = (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal)
					? 58u
					: ((effectiveLayer >= 4u) ? 86u : 68u);
				const uint32_t stabDur = DurationFromSixteenths((effectiveLayer >= 4u) ? 5.0 : 4.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, stabDur);
					if (activeGenre_ == music::GenreId::SymphonicMetal) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 106u, DurationFromSixteenths(14.0));
						if (effectiveLayer >= 3u || arrPhase == music::ArrangementPhase::Hook) {
							TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], 106u, DurationFromSixteenths(14.0));
						}
						if (effectiveLayer >= 4u || arrPhase == music::ArrangementPhase::Hook || (step.bar % 2u) == 0u) {
							TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[i], 110u, DurationFromSixteenths(4.0));
						}
					} else if (activeGenre_ == music::GenreId::MelodicHouse && (effectiveLayer >= 3u || arrPhase == music::ArrangementPhase::StripBack)) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 82u, DurationFromSixteenths(12.0));
					} else if (activeGenre_ == music::GenreId::GrooveMetal && effectiveLayer >= 4u) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 74u, DurationFromSixteenths(10.0));
					}
				}
				if (activeGenre_ == music::GenreId::SymphonicMetal || (activeGenre_ == music::GenreId::GrooveMetal && effectiveLayer >= 4u)) {
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 118u, DurationFromSixteenths(4.0));
				}
			}

			// Symphonic Metal fast minor string ostinatos on Tremolo + Marcato/Synth Strings (instant attack)
			if (activeGenre_ == music::GenreId::SymphonicMetal && effectiveLayer >= 1u && arrPhase != music::ArrangementPhase::StripBack && !spotlightActive) {
				const bool useArpOst = (effectiveLayer >= 3u && arrPhase == music::ArrangementPhase::Hook && (step.bar & 1u) != 0u);
				const music::MelodicPattern& ostPat = useArpOst
					? pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount]
					: songDirector_.ActiveLead();
				const music::NoteStep& ostStep = ostPat.StepAt(patStep);
				if (ostStep.velocity > 0u) {
					const music::MidiNote ostMidi = music::DegreeToMidi(
						activeKey_, activeChordDegree_ + static_cast<int>(ostStep.scaleDegree), 4 + static_cast<int>(ostStep.octaveOffset));
					const uint8_t ostVel = static_cast<uint8_t>(std::min<int>(122, 84 + static_cast<int>(effectiveLayer) * 8));
					TriggerOrchestralNote(kOrchTremoloStringsChannel, ostMidi, ostVel, DurationFromSixteenths(1.8));
					TriggerOrchestralNote(kOrchMarcatoStringsChannel, ostMidi, static_cast<uint8_t>(std::max<int>(74, ostVel - 12)), DurationFromSixteenths(1.0));
					if (effectiveLayer >= 3u) {
						TriggerOrchestralNote(kOrchSynthStringsChannel, ostMidi, static_cast<uint8_t>(std::max<int>(70, ostVel - 16)), DurationFromSixteenths(1.4));
					}
				}
			}

			// Layer 4 (Overdrive): Mid-bar heightened harmonic stab
			if (effectiveLayer >= 4u && step.stepInBar == 8u && !spotlightActive &&
				activeGenre_ != music::GenreId::GrooveMetal &&
				activeGenre_ != music::GenreId::SymphonicMetal) {
				const music::Chord upperChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 4, true);
				const music::Chord voiced = music::SpreadVoicing(upperChord);
				const uint32_t stabDur = DurationFromSixteenths(3.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], 70u, stabDur);
				}
			}

			// Storytelling 4-Bar Call-and-Response Lead & Hook Layering (or 1-bar Guitar/Lead Spotlight Fill)
			if (arpRemainingSteps_ == 0u && !harmonicPullBack) {
				if (spotlightLead) {
					const music::MelodicPattern& leadFillPat = pack.LeadFill(spotlightFillPatternIdx_);
					const music::NoteStep& lfStep = leadFillPat.StepAt(spotlightFillStepIdx_);
					if (lfStep.velocity > 0u) {
						triggerNoteStep(kLeadChannel, lfStep, 4, 0.90);
					}
				} else if (fillActiveThisBar_ && fillMelodicHint_) {
					const music::GenreFillPattern& fillPat = pack.fills[activeFillIndex_ % music::kGenreFillCount];
					const music::NoteStep& fillStep = fillPat.riff.StepAt(patStep);
					if (fillStep.velocity > 0u) {
						triggerNoteStep(kLeadChannel, fillStep, 4, 0.85);
					}
				} else if (arrPhase == music::ArrangementPhase::StripBack) {
					// Breathing StripBack: sparse soft call-and-response echoes only on accented notes
					if (effectiveLayer >= 2u) {
						const music::NoteStep& leadStep = songDirector_.ActiveLead().StepAt(patStep);
						if (leadStep.velocity > 0u && leadStep.accent) {
							music::NoteStep breathLead = leadStep;
							breathLead.velocity = static_cast<uint8_t>(std::max(44, static_cast<int>(leadStep.velocity) - 24));
							triggerNoteStep(kLeadChannel, breathLead, 4, 0.90);
						}
					}
				} else if (effectiveLayer >= 3u) {
					const bool useSongLead = (arrPhase == music::ArrangementPhase::Hook) ||
											 (dspSynth_.Profile().metalLeadGuitarMode) ||
											 ((step.bar & 1u) == 0u);
					const music::MelodicPattern& motif = useSongLead
						? songDirector_.ActiveLead()
						: pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount];
					const music::NoteStep& arpStep = motif.StepAt(patStep);
					if (arpStep.velocity > 0u) {
						music::NoteStep scaled = arpStep;
						if (!useSongLead && effectiveLayer == 3u) {
							scaled.velocity = static_cast<uint8_t>(std::max(40, static_cast<int>(arpStep.velocity) - 14));
						}
						const int octBase = 4 + static_cast<int>(songDirector_.AutoOctaveShift());
						triggerNoteStep(kLeadChannel, scaled, octBase, 0.88);
					}
				} else if (effectiveLayer >= 1u) {
					// Verse & PreHook feature spacious 4-bar storytelling lead phrases
					const music::NoteStep& leadStep = songDirector_.ActiveLead().StepAt(patStep);
					if (leadStep.velocity > 0u && (effectiveLayer >= 2u || leadStep.accent)) {
						music::NoteStep softLead = leadStep;
						softLead.velocity = static_cast<uint8_t>(std::max(42, static_cast<int>(leadStep.velocity) - (effectiveLayer == 1u ? 22 : 10)));
						triggerNoteStep(kLeadChannel, softLead, 4 + static_cast<int>(songDirector_.AutoOctaveShift()), 0.88);
					}
				}
			}

			if (spotlightActive) {
				++spotlightFillStepIdx_;
				--spotlightFillStepsRemaining_;
				if (spotlightFillStepsRemaining_ == 0u && spotlightDrum) {
					TriggerNote(music::kDrumChannel, music::kCrash, 118u, DurationFromSixteenths(4.0));
				}
			}
		}

		// Manual quantized arpeggio burst on channel 1 works seamlessly on top of any layer
		if (arpRemainingSteps_ > 0u) {
			const uint8_t arpNote = arpeggiator_.NextNote();
			if (arpNote > 0u) {
				TriggerNote(kLeadChannel, arpNote, 100u, DurationFromSixteenths(0.8));
			}
			--arpRemainingSteps_;
		}
		if (soloLeadMuteSteps_ > 0u) {
			--soloLeadMuteSteps_;
		}
	}

	void AudioEngine::TriggerBassNote(uint8_t midiNote,
									  uint8_t velocity,
									  uint32_t durationSamples,
									  bool accent,
									  bool palmMute,
									  music::WobbleRate wobbleRate,
									  bool triggerMetalBass) noexcept {
		if (velocity == 0u) {
			return;
		}
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const uint8_t clampedVel = (velocity > 127u) ? 127u : velocity;
		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		const uint32_t safeDuration = (durationSamples > 0u) ? durationSamples : 1u;

		// Reuse existing monophonic bass slot cleanly for legato/wobble/riff transitions
		ActiveNote* bassSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && !slot.isGuitarSynth && !slot.isBassSynth && slot.channel == kBassChannel) {
				if (synth_ != nullptr && tsfMixGain_ > 0.0001f && slot.note != clampedNote) {
					tsf_channel_note_off(synth_, static_cast<int>(kBassChannel), static_cast<int>(slot.note));
				}
				bassSlot = &slot;
				break;
			}
			if (!slot.active && bassSlot == nullptr) {
				bassSlot = &slot;
			}
		}

		if (bassSlot == nullptr) {
			if (activeNotes_[0].isGuitarSynth) {
				if (guitarSynth_ != nullptr) {
					tsf_channel_note_off(guitarSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			} else if (activeNotes_[0].isBassSynth) {
				dspSynth_.NoteOffMetalBass(activeNotes_[0].note);
				if (bassSynth_ != nullptr) {
					tsf_channel_note_off(bassSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			} else {
				dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
				if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
					tsf_channel_note_off(synth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			}
			bassSlot = &activeNotes_[0];
		}

		dspSynth_.NoteOnBassEx(clampedNote, clampedVel, accent, palmMute, wobbleRate);
		if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
			tsf_channel_note_on(synth_, static_cast<int>(kBassChannel), static_cast<int>(clampedNote), velNorm);
		}
		bassSlot->channel = kBassChannel;
		bassSlot->note = clampedNote;
		bassSlot->remainingSamples = safeDuration;
		bassSlot->isGuitarSynth = false;
		bassSlot->isBassSynth = false;
		bassSlot->active = true;

		if (triggerMetalBass && (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal)) {
			TriggerMetalBassNote(clampedNote, clampedVel, safeDuration, accent, palmMute);
		}
	}

	void AudioEngine::TriggerMetalBassNote(uint8_t midiNote,
										   uint8_t velocity,
										   uint32_t durationSamples,
										   bool accent,
										   bool palmMute) noexcept {
		if (velocity == 0u) {
			return;
		}
		// One octave below rhythm guitar chugs, clamped safely to [26, 60] (D1..C4)
		const int shifted = static_cast<int>(midiNote) - 12;
		const uint8_t bassNote = static_cast<uint8_t>(std::clamp(shifted, 26, 60));
		const uint8_t clampedVel = (velocity > 127u) ? 127u : velocity;
		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		const uint32_t safeDuration = (durationSamples > 0u) ? durationSamples : 1u;

		ActiveNote* metalBassSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && slot.isBassSynth) {
				if (bassSynth_ != nullptr && slot.note != bassNote) {
					tsf_channel_note_off(bassSynth_, static_cast<int>(kMetalBassChannel), static_cast<int>(slot.note));
				}
				metalBassSlot = &slot;
				break;
			}
			if (!slot.active && metalBassSlot == nullptr) {
				metalBassSlot = &slot;
			}
		}

		if (metalBassSlot == nullptr) {
			if (activeNotes_[0].isGuitarSynth) {
				if (guitarSynth_ != nullptr) {
					tsf_channel_note_off(guitarSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			} else if (activeNotes_[0].isBassSynth) {
				dspSynth_.NoteOffMetalBass(activeNotes_[0].note);
				if (bassSynth_ != nullptr) {
					tsf_channel_note_off(bassSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			} else {
				dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
				if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
					tsf_channel_note_off(synth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			}
			metalBassSlot = &activeNotes_[0];
		}

		if (bassSynth_ != nullptr) {
			tsf_channel_note_on(bassSynth_, static_cast<int>(kMetalBassChannel), static_cast<int>(bassNote), velNorm);
			// Add tight sub-octave weight underneath sampled picked bass
			dspSynth_.NoteOnMetalBass(bassNote, static_cast<uint8_t>(clampedVel * 2 / 3), accent, palmMute);
		} else {
			dspSynth_.NoteOnMetalBass(bassNote, clampedVel, accent, palmMute);
		}
		metalBassSlot->channel = kMetalBassChannel;
		metalBassSlot->note = bassNote;
		metalBassSlot->remainingSamples = safeDuration;
		metalBassSlot->isGuitarSynth = false;
		metalBassSlot->isBassSynth = true;
		metalBassSlot->active = true;
	}

	void AudioEngine::TriggerNote(uint8_t channel,
								  uint8_t midiNote,
								  uint8_t velocity,
								  uint32_t durationSamples) noexcept {
		if (velocity == 0u) {
			return;
		}

		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const uint8_t clampedVel = (velocity > 127u) ? 127u : velocity;

		if (channel == music::kDrumChannel) {
			dspSynth_.TriggerDrum(clampedNote, clampedVel);
			if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
				const float velNorm = static_cast<float>(clampedVel) / 127.0f;
				tsf_channel_note_on(synth_, static_cast<int>(channel), static_cast<int>(clampedNote), velNorm);
			}
			return;
		}

		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		const uint32_t safeDuration = (durationSamples > 0u) ? durationSamples : 1u;

		// Reuse existing slot if the same note is already sounding on this channel
		ActiveNote* freeSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && !slot.isGuitarSynth && slot.channel == channel && slot.note == clampedNote) {
				dspSynth_.NoteOff(channel, clampedNote);
				if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
					tsf_channel_note_off(synth_, static_cast<int>(channel), static_cast<int>(clampedNote));
				}
				freeSlot = &slot;
				break;
			}
			if (!slot.active && freeSlot == nullptr) {
				freeSlot = &slot;
			}
		}

		if (freeSlot == nullptr) {
			// Pool full: steal slot 0 cleanly without allocating
			if (activeNotes_[0].isGuitarSynth) {
				if (guitarSynth_ != nullptr) {
					tsf_channel_note_off(guitarSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			} else {
				dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
				if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
					tsf_channel_note_off(synth_,
										 static_cast<int>(activeNotes_[0].channel),
										 static_cast<int>(activeNotes_[0].note));
				}
			}
			freeSlot = &activeNotes_[0];
		}

		dspSynth_.NoteOn(channel, clampedNote, clampedVel);
		if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
			tsf_channel_note_on(synth_, static_cast<int>(channel), static_cast<int>(clampedNote), velNorm);
		}
		freeSlot->channel = channel;
		freeSlot->note = clampedNote;
		freeSlot->remainingSamples = safeDuration;
		freeSlot->isGuitarSynth = false;
		freeSlot->active = true;
	}

	void AudioEngine::TriggerOrchestralNote(uint8_t orchChannel,
											  uint8_t midiNote,
											  uint8_t velocity,
											  uint32_t durationSamples) noexcept {
		if (velocity == 0u) {
			return;
		}
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const uint8_t clampedVel = (velocity > 127u) ? 127u : velocity;
		const uint32_t safeDuration = (durationSamples > 0u) ? durationSamples : 1u;

		if (synth_ == nullptr) {
			// Graceful offline / missing SoundFont fallback using native DSP synth
			if (orchChannel == kOrchTimpaniChannel) {
				dspSynth_.TriggerDrum(music::kKick, static_cast<uint8_t>(std::max<int>(76, clampedVel * 4 / 5)));
			} else if (orchChannel == kOrchTremoloStringsChannel || orchChannel == kOrchMarcatoStringsChannel) {
				const uint8_t leadVel = static_cast<uint8_t>(std::max<int>(56, clampedVel * 3 / 4));
				TriggerNote(kLeadChannel, clampedNote, leadVel, safeDuration);
			} else {
				const uint8_t padVel = static_cast<uint8_t>(std::max<int>(54, clampedVel * 3 / 4));
				TriggerNote(kPadChannel, clampedNote, padVel, safeDuration);
			}
			return;
		}

		ActiveNote* freeSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && !slot.isGuitarSynth && slot.channel == orchChannel && slot.note == clampedNote) {
				tsf_channel_note_off(synth_, static_cast<int>(orchChannel), static_cast<int>(clampedNote));
				freeSlot = &slot;
				break;
			}
			if (!slot.active && freeSlot == nullptr) {
				freeSlot = &slot;
			}
		}

		if (freeSlot == nullptr) {
			if (activeNotes_[0].isGuitarSynth) {
				if (guitarSynth_ != nullptr) {
					tsf_channel_note_off(guitarSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			} else {
				if (activeNotes_[0].channel <= kPadChannel) {
					dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
				}
				tsf_channel_note_off(synth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
			}
			freeSlot = &activeNotes_[0];
		}

		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		tsf_channel_note_on(synth_, static_cast<int>(orchChannel), static_cast<int>(clampedNote), velNorm);
		freeSlot->channel = orchChannel;
		freeSlot->note = clampedNote;
		freeSlot->remainingSamples = safeDuration;
		freeSlot->isGuitarSynth = false;
		freeSlot->active = true;
	}

	void AudioEngine::TriggerGuitarLeadNote(uint8_t midiNote,
											  uint8_t velocity,
											  uint32_t durationSamples,
											  bool accent,
											  bool useDistortion) noexcept {
		if (velocity == 0u) {
			return;
		}
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const uint8_t clampedVel = (velocity > 127u) ? 127u : velocity;
		const uint32_t safeDuration = (durationSamples > 0u) ? durationSamples : 1u;

		if (guitarSynth_ == nullptr) {
			// Seamless offline fallback to DSP MetalLeadVoice
			TriggerNote(kLeadChannel, clampedNote, clampedVel, safeDuration);
			dspSynth_.NoteOnLeadEx(clampedNote, clampedVel, accent);
			return;
		}

		const uint8_t gtrChan = (useDistortion || accent) ? kGuitarDistortionChannel : kGuitarOverdriveChannel;
		if (guitarExpr_.active && guitarExpr_.channel != gtrChan) {
			tsf_channel_set_pitchwheel(guitarSynth_, static_cast<int>(guitarExpr_.channel), 8192);
		}

		ActiveNote* freeSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && slot.isGuitarSynth && slot.channel == gtrChan && slot.note == clampedNote) {
				tsf_channel_note_off(guitarSynth_, static_cast<int>(gtrChan), static_cast<int>(clampedNote));
				freeSlot = &slot;
				break;
			}
			if (!slot.active && freeSlot == nullptr) {
				freeSlot = &slot;
			}
		}

		if (freeSlot == nullptr) {
			if (activeNotes_[0].isGuitarSynth) {
				tsf_channel_note_off(guitarSynth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
			} else {
				if (activeNotes_[0].channel <= kPadChannel) {
					dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
				}
				if (synth_ != nullptr) {
					tsf_channel_note_off(synth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
				}
			}
			freeSlot = &activeNotes_[0];
		}

		guitarExpr_.active = true;
		guitarExpr_.channel = gtrChan;
		guitarExpr_.bendSemitones = accent ? -1.4f : -0.35f;
		guitarExpr_.sustainTimeSec = 0.0f;
		UpdateGuitarPitchWheel(1u);

		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		tsf_channel_note_on(guitarSynth_, static_cast<int>(gtrChan), static_cast<int>(clampedNote), velNorm);
		freeSlot->channel = gtrChan;
		freeSlot->note = clampedNote;
		freeSlot->remainingSamples = safeDuration;
		freeSlot->isGuitarSynth = true;
		freeSlot->active = true;
	}

	void AudioEngine::ChokeTsfGuitarNotes() noexcept {
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && slot.isGuitarSynth) {
				if (guitarSynth_ != nullptr) {
					tsf_channel_note_off(guitarSynth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
				}
				slot.active = false;
				slot.isGuitarSynth = false;
				slot.remainingSamples = 0u;
			}
		}
		guitarExpr_.active = false;
		ChokeTsfBassNotes();
	}

	void AudioEngine::ChokeTsfBassNotes() noexcept {
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && slot.isBassSynth) {
				dspSynth_.NoteOffMetalBass(slot.note);
				if (bassSynth_ != nullptr) {
					tsf_channel_note_off(bassSynth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
				}
				slot.active = false;
				slot.isBassSynth = false;
				slot.remainingSamples = 0u;
			}
		}
	}

	void AudioEngine::QueueBarAlignedSpotlightFill(FillSpotlightType type, bool brief) noexcept {
		if (IsBreakdownActive() || sigBreakActive_) {
			return;
		}
		if (!playing_) {
			StartSpotlightFillInternal(type, brief, 0u);
			return;
		}
		const uint8_t curStep = clock_.CurrentStepInBar();
		if (curStep == 0u && !brief) {
			StartSpotlightFillInternal(type, false, 0u);
			return;
		}
		if (curStep == 8u && brief) {
			StartSpotlightFillInternal(type, true, 8u);
			return;
		}
		pendingSpotlightFillType_ = type;
		if (curStep < 8u) {
			// Quantize to Beat 3 of the current bar (final 2 beats turnaround into Beat 1)
			pendingSpotlightFillBrief_ = true;
			pendingSpotlightTargetStep_ = 8u;
		} else {
			// Quantize cleanly to Beat 1 of the next bar
			pendingSpotlightFillBrief_ = brief;
			pendingSpotlightTargetStep_ = 0u;
		}
		spotlightFillPending_ = true;
	}

	void AudioEngine::StartSpotlightFillInternal(FillSpotlightType type, bool brief, uint8_t startStep) noexcept {
		if (IsBreakdownActive() || sigBreakActive_) {
			return;
		}
		const float barSec = static_cast<float>(4.0 * 60.0 / std::clamp(clock_.Bpm(), 40.0, 240.0));
		const float durSec = brief ? (barSec * 0.50f) : barSec;

		spotlightFillType_ = type;
		spotlightFillBrief_ = brief;
		spotlightFillStepsRemaining_ = brief ? 8u : 16u;
		spotlightFillStepIdx_ = static_cast<uint8_t>(startStep % 16u);

		switch (type) {
		case FillSpotlightType::Drum:
			spotlightFillPatternIdx_ = songDirector_.SelectNextDrumFill();
			dspSynth_.SetSpotlightMode(SpotlightMode::DrumFill, durSec);
			break;
		case FillSpotlightType::Bass:
			spotlightFillPatternIdx_ = songDirector_.SelectNextBassFill();
			dspSynth_.SetSpotlightMode(SpotlightMode::BassFill, durSec);
			break;
		case FillSpotlightType::GuitarLead:
			spotlightFillPatternIdx_ = songDirector_.SelectNextLeadFill();
			dspSynth_.SetSpotlightMode(SpotlightMode::GuitarLeadFill, durSec);
			break;
		}
	}

	void AudioEngine::UpdateGuitarPitchWheel(uint32_t sliceFrames) noexcept {
		if (guitarSynth_ == nullptr || !guitarExpr_.active) {
			return;
		}
		const float sliceSec = static_cast<float>(sliceFrames) / static_cast<float>(kSampleRate);
		guitarExpr_.bendSemitones *= std::exp(-sliceSec / 0.022f);
		guitarExpr_.sustainTimeSec += sliceSec;
		guitarExpr_.vibratoPhase += 5.5f * sliceSec;
		if (guitarExpr_.vibratoPhase >= 1.0f) {
			guitarExpr_.vibratoPhase -= std::floor(guitarExpr_.vibratoPhase);
		}
		const float vibRamp = std::clamp((guitarExpr_.sustainTimeSec - 0.11f) / 0.08f, 0.0f, 1.0f);
		const float vibSemis = 0.18f * vibRamp * std::sin(6.2831853f * guitarExpr_.vibratoPhase);
		const float totalSemis = std::clamp(guitarExpr_.bendSemitones + vibSemis, -2.0f, 2.0f);
		const int wheel = std::clamp(static_cast<int>(std::lround(8192.0f + (totalSemis / 2.0f) * 8191.0f)), 0, 16383);
		tsf_channel_set_pitchwheel(guitarSynth_, static_cast<int>(guitarExpr_.channel), wheel);
	}

	void AudioEngine::StopAllActiveNotes() noexcept {
		dspSynth_.AllNotesOff();
		guitarExpr_.active = false;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active) {
				if (slot.isGuitarSynth) {
					if (guitarSynth_ != nullptr) {
						tsf_channel_note_off(guitarSynth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
					}
				} else if (slot.isBassSynth) {
					if (bassSynth_ != nullptr) {
						tsf_channel_note_off(bassSynth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
					}
				} else if (synth_ != nullptr) {
					tsf_channel_note_off(synth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
				}
				slot.active = false;
				slot.isGuitarSynth = false;
				slot.isBassSynth = false;
				slot.remainingSamples = 0;
			}
		}
	}

	const music::ChordProgression& AudioEngine::ActiveProgression() const noexcept {
		const uint8_t bdPhase = dspSynth_.BreakdownPhase();
		if (bdPhase == kBreakdownPhaseTension) {
			return songDirector_.ActiveBreakdown().tension.progression;
		}
		if (bdPhase == kBreakdownPhaseDrop) {
			return songDirector_.ActiveBreakdown().drop.progression;
		}
		return songDirector_.ActiveProgression();
	}

	void AudioEngine::RebuildArpChord() noexcept {
		const music::Chord chord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 4, true);
		arpeggiator_.SetChord(chord);
		autoArp_.SetChord(chord);
	}

	uint32_t AudioEngine::DurationFromSixteenths(double sixteenths) const noexcept {
		const double samples = clock_.SamplesPerSixteenth() * sixteenths;
		if (samples <= 1.0) {
			return 1u;
		}
		return static_cast<uint32_t>(samples + 0.5);
	}

	void AudioEngine::PublishTelemetry(const float* stereoSamples, uint32_t frameCount) noexcept {
		float rmsSumSq = 0.0f;
		float bassSumSq = 0.0f;

		for (uint32_t i = 0; i < frameCount; ++i) {
			const float l = stereoSamples[i * 2u];
			const float r = stereoSamples[i * 2u + 1u];
			const float mono = 0.5f * (l + r);

			bassLpfState_ += kBassLpfAlpha * (mono - bassLpfState_);
			rmsSumSq += mono * mono;
			bassSumSq += bassLpfState_ * bassLpfState_;

			waveformRing_[waveformWritePos_ & 255u] = mono;
			++waveformWritePos_;
		}

		const float invFrames = 1.0f / static_cast<float>(frameCount);
		const float chunkRms = std::clamp(std::sqrt(rmsSumSq * invFrames) * kEnergyGain, 0.0f, 1.0f);
		const float chunkBass = std::clamp(std::sqrt(bassSumSq * invFrames) * kEnergyGain * 1.35f, 0.0f, 1.0f);

		const float rmsCoeff = (chunkRms > smoothedRms_) ? kAttackCoeff : kReleaseCoeff;
		const float bassCoeff = (chunkBass > smoothedBass_) ? kAttackCoeff : kReleaseCoeff;
		smoothedRms_ += rmsCoeff * (chunkRms - smoothedRms_);
		smoothedBass_ += bassCoeff * (chunkBass - smoothedBass_);

		AudioTelemetry snapshot{};
		snapshot.rmsEnergy = smoothedRms_;
		snapshot.bassEnergy = smoothedBass_;
		snapshot.kickPulse = dspSynth_.KickPulse();
		snapshot.beatPhase = static_cast<float>(clock_.BeatPhase());
		snapshot.sixteenthPhase = static_cast<float>(clock_.SixteenthPhase());
		snapshot.globalStep = clock_.CurrentGlobalStep();
		snapshot.bar = clock_.CurrentBar();
		snapshot.stepInBar = clock_.CurrentStepInBar();
		snapshot.intensityLayer = intensityLayer_;
		snapshot.breakdownPhase = pendingBreakdownExit_ ? kBreakdownPhaseDrop : dspSynth_.BreakdownPhase();
		snapshot.breakdownProgress = dspSynth_.BreakdownProgress();
		snapshot.trackSection = trackSection_;
		snapshot.activeGenre = static_cast<uint8_t>(activeGenre_);
		snapshot.activeChordProgLength = ActiveProgression().length;
		snapshot.activeChordIndex = activeChordIndex_;
		snapshot.activeKeyRoot = static_cast<uint8_t>(activeKey_.root);
		snapshot.activeKeyScale = static_cast<uint8_t>(activeKey_.scale);
		snapshot.arrangementPhase = static_cast<uint8_t>(songDirector_.CurrentPhase());
		snapshot.signatureBreakActive = sigBreakActive_ ? 2u : (sigBreakPending_ ? 1u : 0u);
		snapshot.signatureBreakIndex = sigBreakIdx_;
		snapshot.songMode = static_cast<uint8_t>(songDirector_.CurrentSongMode());
		snapshot.buildStage = songDirector_.BuildStage();
		snapshot.evolutionBridgeActive = songDirector_.IsEvolutionBridgeActive() ? 1u : 0u;
		snapshot.buildTargetSteps = songDirector_.BuildTargetSteps();
		snapshot.unisonHitCounter = unisonHitCounter_;
		snapshot.barInPhrase = songDirector_.BarInPhrase();
		snapshot.pendingTransition = static_cast<uint8_t>(songDirector_.PendingTransition());
		snapshot.customRiffActive = songDirector_.IsUsingCustomRiff() ? 1u : 0u;
		snapshot.leadFlourishActive = (leadFlourishStepsRemaining_ > 0u) ? 1u : 0u;
		snapshot.genreSpecialActive = genreSpecialActive_ ? (genreSpecialEndPending_ ? 2u : 1u) : 0u;
		snapshot.genreSpecialGenre = static_cast<uint8_t>(genreSpecialGenre_);
		snapshot.genreSpecialBarsRemaining = genreSpecialBarsRemaining_;
		snapshot.activeSpotlightMode = static_cast<uint8_t>(dspSynth_.ActiveSpotlightMode());
		snapshot.bpm = clock_.Bpm();

		for (size_t i = 0; i < snapshot.waveform.size(); ++i) {
			snapshot.waveform[i] = waveformRing_[(waveformWritePos_ + i) & 255u];
		}

		// Real-time 256-point Hann-windowed FFT & 32-band log spectrum
		std::array<float, kFftBins> mags{};
		std::array<float, kSpectrumBands> rawBands{};
		fft_.ComputeMagnitudes(snapshot.waveform, mags);
		fft_.ComputeLogSpectrumBands(mags, static_cast<float>(kSampleRate), rawBands);

		// Sub-kick coupling on lowest band so 46 Hz fundamentals cleanly drive the bottom wing bar
		rawBands[0] = std::clamp(rawBands[0] + 0.35f * smoothedBass_, 0.0f, 1.0f);

		constexpr float kSpecAttack = 0.65f;
		constexpr float kSpecRelease = 0.18f;
		for (size_t b = 0; b < kSpectrumBands; ++b) {
			const float target = rawBands[b];
			const float coeff = (target > smoothedSpectrum_[b]) ? kSpecAttack : kSpecRelease;
			smoothedSpectrum_[b] += coeff * (target - smoothedSpectrum_[b]);
			snapshot.spectrum[b] = smoothedSpectrum_[b];
		}

		// Mid (~340 Hz .. 2.6 kHz, bins 2..15) and High (~2.7 kHz .. 14 kHz, bins 16..82) energy
		float midSum = 0.0f;
		for (size_t k = 2; k <= 15; ++k) {
			midSum += mags[k];
		}
		float highSum = 0.0f;
		for (size_t k = 16; k <= 82; ++k) {
			highSum += mags[k];
		}
		const float chunkMid = std::clamp(midSum * 1.15f, 0.0f, 1.0f);
		const float chunkHigh = std::clamp(highSum * 0.95f, 0.0f, 1.0f);
		smoothedMid_ += ((chunkMid > smoothedMid_) ? kAttackCoeff : kReleaseCoeff) * (chunkMid - smoothedMid_);
		smoothedHigh_ += ((chunkHigh > smoothedHigh_) ? kAttackCoeff : kReleaseCoeff) * (chunkHigh - smoothedHigh_);
		snapshot.midEnergy = smoothedMid_;
		snapshot.highEnergy = smoothedHigh_;

		telemetryBuffer_.Publish(snapshot);
	}

} // namespace audio
