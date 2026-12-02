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
		constexpr float kGlobalGainDb = -6.0f;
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
				tsf_channel_set_volume(synth_, kOrchStringsChannel, 0.86f);

				tsf_channel_set_presetnumber(synth_, kOrchTremoloStringsChannel, 44, 0); // Tremolo Strings
				tsf_channel_set_volume(synth_, kOrchTremoloStringsChannel, 0.84f);

				tsf_channel_set_presetnumber(synth_, kOrchChoirChannel, 52, 0);          // Choir Aahs
				tsf_channel_set_volume(synth_, kOrchChoirChannel, 0.82f);

				tsf_channel_set_presetnumber(synth_, kOrchBrassChannel, 61, 0);          // Brass Section
				tsf_channel_set_volume(synth_, kOrchBrassChannel, 0.88f);

				tsf_channel_set_presetnumber(synth_, kOrchTimpaniChannel, 47, 0);        // Timpani
				tsf_channel_set_volume(synth_, kOrchTimpaniChannel, 0.96f);

				tsf_channel_set_presetnumber(synth_, music::kDrumChannel, 0, 1);
				tsf_channel_set_volume(synth_, music::kDrumChannel, 1.0f);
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
		sectionBarStep_ = 0;
		staggeredPayoffCounter_ = 0;

		dspSynth_.ApplyGenreProfile(activeGenre_);
		dspSynth_.SetSectionFilterOpenness(initialSection.filterOpenness);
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

		AudioTelemetry initialTelemetry{};
		initialTelemetry.bpm = clock_.Bpm();
		initialTelemetry.activeGenre = static_cast<uint8_t>(activeGenre_);
		initialTelemetry.activeChordProgLength = songDirector_.ActiveProgression().length;
		initialTelemetry.activeChordIndex = 0;
		initialTelemetry.activeKeyRoot = static_cast<uint8_t>(activeKey_.root);
		initialTelemetry.activeKeyScale = static_cast<uint8_t>(activeKey_.scale);
		telemetryBuffer_.Reset(initialTelemetry);
	}

	void AudioEngine::Shutdown() {
		// Destroy stream first so the audio callback cannot run after synth_ is freed.
		if (stream_ != nullptr) {
			SDL_DestroyAudioStream(stream_);
			stream_ = nullptr;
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
					if (note.channel <= kPadChannel) {
						dspSynth_.NoteOff(note.channel, note.note);
					}
					if (synth_ != nullptr) {
						tsf_channel_note_off(synth_, static_cast<int>(note.channel), static_cast<int>(note.note));
					}
					note.active = false;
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

			// 5. Render optional Hybrid Orchestral Bus (GeneralUser-GS.sf2) ONLY when voices are active,
			// then route it directly through our DSP sidechain, delay, and master bus.
			float* sliceOut = outStereo + (cursor * kChannels);
			const bool hasActiveTsf = (synth_ != nullptr && tsf_active_voice_count(synth_) > 0);
			const float* orchPtr = nullptr;
			float orchGain = 0.0f;
			if (hasActiveTsf) {
				const uint32_t capped = (nextSplit <= kRenderChunkFrames) ? nextSplit : kRenderChunkFrames;
				tsf_render_float(synth_, tsfChunk, static_cast<int>(capped), 0);
				orchPtr = tsfChunk;
				const float genreOrchGain = (activeGenre_ == music::GenreId::SymphonicMetal) ? 1.15f : 0.72f;
				orchGain = std::max(genreOrchGain, tsfMixGain_);
			}
			dspSynth_.Render(sliceOut, nextSplit, orchPtr, orchGain);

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
				failMode_ = false;
				if (!IsBreakdownActive()) {
					dspSynth_.SetIntensityLayer(intensityLayer_);
				}
				break;

			case AudioCommandType::TriggerFailPulse: {
				failMode_ = true;
				intensityLayer_ = 0;
				dspSynth_.SetIntensityLayer(0);
				dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
				dspSynth_.CancelBreakdown();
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
				trackSection_ = static_cast<uint8_t>(cmd.intValue & 3);
				if (!IsBreakdownActive()) {
					activeSection_ = SectionFromTrackIndex(trackSection_);
					customDrumPresetOverride_ = false;
					songDirector_.EvolveTrack(intensityLayer_);
					fillPendingOnNextBar_ = true;
					activeFillIndex_ = songDirector_.FillIndex();
					sectionBarStep_ = 0u;
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					drumPattern_ = songDirector_.ActiveDrums();
					activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
					const music::SectionArrangement& sec = songDirector_.ActivePack().Section(activeSection_);
					dspSynth_.SetSectionFilterOpenness(sec.filterOpenness);
					RebuildArpChord();
				}
				break;
			}

			case AudioCommandType::TriggerBreakdown:
				failMode_ = false;
				fillPendingOnNextBar_ = false;
				fillActiveThisBar_ = false;
				prevBreakdownPhase_ = kBreakdownPhaseNone;
				songDirector_.SelectNextBreakdown();
				dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
				dspSynth_.SetIntensityLayer(4u);
				dspSynth_.TriggerBreakdown();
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
				failMode_ = false;
				prevBreakdownPhase_ = kBreakdownPhaseNone;
				dspSynth_.CancelBreakdown();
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

			case AudioCommandType::TriggerStaggeredGateStep: {
				dspSynth_.TriggerForegroundDuck(0.18f, 0.54f);
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, cmd.intValue, 4, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t stepIdx = cmd.stepCount;
				const uint8_t totalSteps = (cmd.durationSixteenths > 0u) ? cmd.durationSixteenths : 1u;
				const uint8_t stabVel = static_cast<uint8_t>(std::min<int>(126, 98 + static_cast<int>(stepIdx) * 8));
				const uint32_t fgDur = DurationFromSixteenths(3.5);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					dspSynth_.NoteOnForegroundStab(voiced.notes[i], stabVel);
					if (activeGenre_ == music::GenreId::SymphonicMetal ||
						activeGenre_ == music::GenreId::GrooveMetal ||
						activeGenre_ == music::GenreId::MelodicHouse) {
						TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[i], stabVel, fgDur);
					}
				}
				const bool isFinalStep = (static_cast<uint32_t>(stepIdx) + 1u >= static_cast<uint32_t>(totalSteps));
				if (isFinalStep) {
					const music::MidiNote highOct = music::DegreeToMidi(activeKey_, cmd.intValue, 5);
					dspSynth_.NoteOnForegroundStab(highOct, 122u);
				}

				if (!IsBreakdownActive()) {
					activeChordDegree_ = cmd.intValue;
					RebuildArpChord();
					if (isFinalStep) {
						TriggerNote(music::kDrumChannel, music::kCrash, 114u, DurationFromSixteenths(4.0));
						if ((staggeredPayoffCounter_ & 1u) == 0u) {
							const int baseRoot = static_cast<int>(songDirector_.ActivePack().defaultKey.root) % 12;
							const int curRoot = static_cast<int>(songDirector_.ActiveKey().root) % 12;
							const int rel = (curRoot - baseRoot + 12) % 12;
							const int delta = (rel >= 7) ? -7 : ((((staggeredPayoffCounter_ / 2u) & 1u) == 0u) ? 2 : 5);
							songDirector_.ShiftKey(delta);
							activeKey_ = songDirector_.ActiveKey();
							songDirector_.QueueTurnaroundFill(true);
							fillPendingOnNextBar_ = true;
							activeFillIndex_ = songDirector_.FillIndex();
							RebuildArpChord();
						} else {
							songDirector_.EvolveTrack(intensityLayer_);
							fillPendingOnNextBar_ = true;
							activeFillIndex_ = songDirector_.FillIndex();
							drumPattern_ = songDirector_.ActiveDrums();
							activeChordIndex_ = 0u;
							chordBarCounter_ = 0u;
							activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
							RebuildArpChord();
						}
						++staggeredPayoffCounter_;
					}
				}
				break;
			}

			case AudioCommandType::SetRailModulation:
				dspSynth_.SetRailModulation(cmd.flag, cmd.floatValue);
				break;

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

					if (!IsBreakdownActive()) {
						songDirector_.QueueTurnaroundFill(false);
						fillPendingOnNextBar_ = true;
						activeFillIndex_ = songDirector_.FillIndex();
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
				if (!IsBreakdownActive()) {
					songDirector_.QueueTurnaroundFill(cmd.flag);
					fillPendingOnNextBar_ = true;
					activeFillIndex_ = songDirector_.FillIndex();
					if (cmd.flag) {
						PendingEvent evArp{};
						evArp.type = PendingEventType::ArpBurst;
						evArp.delaySamples = playing_ ? clock_.QuantizeNext(music::GridDivision::Sixteenth) : 0ull;
						evArp.stepCount = 8u;
						evArp.active = true;
						SchedulePendingEvent(evArp);
					}
				}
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
				activeSection_ = music::SongSection::MainGroove;
				trackSection_ = 0u;
				customDrumPresetOverride_ = false;
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				drumPattern_ = songDirector_.ActiveDrums();
				activeChordDegree_ = songDirector_.ActiveProgression().DegreeAt(0);
				dspSynth_.SetIntensityLayer(intensityLayer_);
				RebuildArpChord();
			} else if (bdPhase == kBreakdownPhaseTension || bdPhase == kBreakdownPhaseDrop) {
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
		const float sectionFilterOpen = inBreakdown ? bdSection.filterOpenness : legacySection.filterOpenness;
		const bool halfTimeFeel = inBreakdown ? bdSection.halfTimeFeel : pack.defaultHalfTimeFeel;

		dspSynth_.SetSectionFilterOpenness(sectionFilterOpen);
		dspSynth_.SetDoubleBassKickMode(
			(bdPhase == kBreakdownPhaseDrop && activeBd.doubleBassDrop) ||
			(activeGenre_ == music::GenreId::SymphonicMetal && intensityLayer_ >= 3u && !inBreakdown));

		if (step.stepInBar == 0u) {
			songDirector_.OnBarStart(step.bar, inBreakdown);
			if (!inBreakdown) {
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

		const uint32_t patStep = static_cast<uint32_t>((step.bar & 1u) * 16u + step.stepInBar);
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
				// Track note-off slot cleanly while passing expressive accent bend to MetalLeadVoice
				TriggerNote(channel, midi, ns.velocity, dur);
				dspSynth_.NoteOnLeadEx(midi, ns.velocity, ns.accent);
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
			const size_t hitCount = bdSection.drums.CollectStepHits(step.stepInBar, hits);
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

			// Symphonic Metal breakdown tension tremolo string ostinato
			if ((activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) && (step.stepInBar % 2u) == 0u) {
				const music::NoteStep& leadStep = bdSection.lead.StepAt(patStep);
				if (leadStep.velocity > 0u) {
					const music::MidiNote ostinatoMidi = music::DegreeToMidi(
						activeKey_, activeChordDegree_ + static_cast<int>(leadStep.scaleDegree), 4);
					TriggerOrchestralNote(kOrchTremoloStringsChannel, ostinatoMidi, 88u, DurationFromSixteenths(2.0));
				}
			}

			if (arpRemainingSteps_ == 0u) {
				const music::NoteStep& leadStep = bdSection.lead.StepAt(patStep);
				triggerNoteStep(kLeadChannel, leadStep, 4, 0.90);
			}
		} else if (bdPhase == kBreakdownPhaseDrop) {
			// Genre-authentic Breakdown Drop climax
			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = bdSection.drums.CollectStepHits(step.stepInBar, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			const music::NoteStep& bassStep = bdSection.bass.StepAt(patStep);
			triggerNoteStep(kBassChannel, bassStep, 2, 0.92);

			// Drop chord stabs + brass/choir/timpani epic hits
			const bool fireDropChord = (activeGenre_ == music::GenreId::MelodicHouse)
				? (step.stepInBar == 0u || step.stepInBar == 6u || step.stepInBar == 12u)
				: (step.stepInBar == 0u);
			if (fireDropChord) {
				const music::Chord dropChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(dropChord);
				const double stabSixteenths = (activeGenre_ == music::GenreId::MelodicHouse) ? 3.5 : 4.5;
				const uint8_t stabVel = (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal) ? 74u : 98u;
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, DurationFromSixteenths(stabSixteenths));
					if (activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) {
						TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], 108u, DurationFromSixteenths(12.0));
						TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[i], 112u, DurationFromSixteenths(4.0));
					} else if (activeGenre_ == music::GenreId::MelodicHouse) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 82u, DurationFromSixteenths(6.0));
					}
				}
				if (activeGenre_ == music::GenreId::SymphonicMetal || activeBd.orchestralFocus) {
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 120u, DurationFromSixteenths(4.0));
				}
			}

			if (activeGenre_ == music::GenreId::SymphonicMetal) {
				const music::NoteStep& ostStep = pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount].StepAt(patStep);
				if (ostStep.velocity > 0u) {
					const music::MidiNote ostMidi = music::DegreeToMidi(
						activeKey_, activeChordDegree_ + static_cast<int>(ostStep.scaleDegree), 4 + static_cast<int>(ostStep.octaveOffset));
					TriggerOrchestralNote(kOrchTremoloStringsChannel, ostMidi, 96u, DurationFromSixteenths(1.2));
				}
			}

			if (arpRemainingSteps_ == 0u) {
				const music::NoteStep& leadStep = bdSection.lead.StepAt(patStep);
				triggerNoteStep(kLeadChannel, leadStep, 4, 0.85);
			}
		} else if (intensityLayer_ == 0u) {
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
			// Layers 1..4: Combinatorial SongDirector drums + bass/riff + lead + orchestral bus
			const music::GenreFillPattern& fillPat = pack.fills[activeFillIndex_ % music::kGenreFillCount];
			const music::DrumKitPattern& activeDrums = fillActiveThisBar_
				? fillPat.drums
				: (customDrumPresetOverride_ ? drumPattern_ : songDirector_.ActiveDrums());

			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = activeDrums.CollectStepHits(step.stepInBar, hits);
			const int accentBoost = songDirector_.AccentBoostActive() ? 6 : 0;
			for (size_t i = 0; i < hitCount; ++i) {
				const uint8_t v = static_cast<uint8_t>(std::min<int>(127, static_cast<int>(hits[i].velocity) + accentBoost));
				TriggerNote(music::kDrumChannel, hits[i].note, v, drumGate);
			}

			// Layer 4 (Overdrive): Extra percussion punctuation when not already in a fill
			if (intensityLayer_ >= 4u && !fillActiveThisBar_) {
				if (step.stepInBar == 0u && (step.bar % 2u) == 0u &&
					activeGenre_ != music::GenreId::GrooveMetal &&
					activeGenre_ != music::GenreId::SymphonicMetal) {
					TriggerNote(music::kDrumChannel, music::kCrash, 82u, DurationFromSixteenths(4.0));
				}
			}

			// Active combinatorial bass / wobble / distorted guitar riff (or 1-bar fill riff)
			const music::MelodicPattern& activeBassPat = fillActiveThisBar_ ? fillPat.riff : songDirector_.ActiveBass();
			const music::NoteStep& bassStep = activeBassPat.StepAt(patStep);
			triggerNoteStep(kBassChannel, bassStep, 2, 0.90);

			// Layer 2+ (Momentum / Flow / Overdrive): Harmonic chord stabs & orchestral bus swells
			if (intensityLayer_ >= 2u && step.stepInBar == 0u) {
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t stabVel = (activeGenre_ == music::GenreId::GrooveMetal || activeGenre_ == music::GenreId::SymphonicMetal)
					? 58u
					: ((intensityLayer_ >= 4u) ? 86u : 68u);
				const uint32_t stabDur = DurationFromSixteenths((intensityLayer_ >= 4u) ? 5.0 : 4.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, stabDur);
					if (activeGenre_ == music::GenreId::SymphonicMetal) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 94u, DurationFromSixteenths(12.0));
						if (intensityLayer_ >= 3u) {
							TriggerOrchestralNote(kOrchChoirChannel, voiced.notes[i], 96u, DurationFromSixteenths(12.0));
						}
						if (intensityLayer_ >= 4u || (step.bar % 2u) == 0u) {
							TriggerOrchestralNote(kOrchBrassChannel, voiced.notes[i], 102u, DurationFromSixteenths(4.0));
						}
					} else if (activeGenre_ == music::GenreId::MelodicHouse && intensityLayer_ >= 3u) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 72u, DurationFromSixteenths(12.0));
					} else if (activeGenre_ == music::GenreId::GrooveMetal && intensityLayer_ >= 4u) {
						TriggerOrchestralNote(kOrchStringsChannel, voiced.notes[i], 68u, DurationFromSixteenths(10.0));
					}
				}
				if (activeGenre_ == music::GenreId::SymphonicMetal || (activeGenre_ == music::GenreId::GrooveMetal && intensityLayer_ >= 4u)) {
					TriggerOrchestralNote(kOrchTimpaniChannel, bassRoot, 112u, DurationFromSixteenths(4.0));
				}
			}

			// Symphonic Metal fast minor string ostinatos on Tremolo Strings (Channel 4)
			if (activeGenre_ == music::GenreId::SymphonicMetal && intensityLayer_ >= 1u) {
				const music::MelodicPattern& ostPat = (intensityLayer_ >= 3u)
					? pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount]
					: songDirector_.ActiveLead();
				const music::NoteStep& ostStep = ostPat.StepAt(patStep);
				if (ostStep.velocity > 0u) {
					const music::MidiNote ostMidi = music::DegreeToMidi(
						activeKey_, activeChordDegree_ + static_cast<int>(ostStep.scaleDegree), 4 + static_cast<int>(ostStep.octaveOffset));
					const uint8_t ostVel = static_cast<uint8_t>(std::min<int>(112, 74 + static_cast<int>(intensityLayer_) * 8));
					TriggerOrchestralNote(kOrchTremoloStringsChannel, ostMidi, ostVel, DurationFromSixteenths(1.2));
				}
			}

			// Layer 4 (Overdrive): Mid-bar heightened harmonic stab
			if (intensityLayer_ >= 4u && step.stepInBar == 8u &&
				activeGenre_ != music::GenreId::GrooveMetal &&
				activeGenre_ != music::GenreId::SymphonicMetal) {
				const music::Chord upperChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 4, true);
				const music::Chord voiced = music::SpreadVoicing(upperChord);
				const uint32_t stabDur = DurationFromSixteenths(3.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], 70u, stabDur);
				}
			}

			// Layer 2: combinatorial lead motif; Layer 3+: selectable Arp Motif / soaring lead guitar
			if (arpRemainingSteps_ == 0u) {
				if (fillActiveThisBar_ && fillMelodicHint_) {
					const music::NoteStep& fillStep = fillPat.riff.StepAt(patStep);
					if (fillStep.velocity > 0u) {
						triggerNoteStep(kLeadChannel, fillStep, 4, 0.85);
					}
				} else if (intensityLayer_ >= 3u) {
					const bool useSongLead = (dspSynth_.Profile().metalLeadGuitarMode && (step.bar & 1u) == 0u);
					const music::MelodicPattern& motif = useSongLead
						? songDirector_.ActiveLead()
						: pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount];
					const music::NoteStep& arpStep = motif.StepAt(patStep);
					if (arpStep.velocity > 0u) {
						music::NoteStep scaled = arpStep;
						if (!useSongLead && intensityLayer_ == 3u) {
							scaled.velocity = static_cast<uint8_t>(std::max(40, static_cast<int>(arpStep.velocity) - 14));
						}
						const int octBase = 4 + static_cast<int>(songDirector_.AutoOctaveShift());
						triggerNoteStep(kLeadChannel, scaled, octBase, 0.85);
					}
				} else if (intensityLayer_ == 2u) {
					const music::NoteStep& leadStep = songDirector_.ActiveLead().StepAt(patStep);
					if (leadStep.velocity > 0u) {
						music::NoteStep softLead = leadStep;
						softLead.velocity = static_cast<uint8_t>(std::max(36, static_cast<int>(leadStep.velocity) - 14));
						triggerNoteStep(kLeadChannel, softLead, 4 + static_cast<int>(songDirector_.AutoOctaveShift()), 0.85);
					}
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
	}

	void AudioEngine::TriggerBassNote(uint8_t midiNote,
									  uint8_t velocity,
									  uint32_t durationSamples,
									  bool accent,
									  bool palmMute,
									  music::WobbleRate wobbleRate) noexcept {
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
			if (slot.active && slot.channel == kBassChannel) {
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
			dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
			if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
				tsf_channel_note_off(synth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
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
		bassSlot->active = true;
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
			if (slot.active && slot.channel == channel && slot.note == clampedNote) {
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
			dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
			if (synth_ != nullptr && tsfMixGain_ > 0.0001f) {
				tsf_channel_note_off(synth_,
									 static_cast<int>(activeNotes_[0].channel),
									 static_cast<int>(activeNotes_[0].note));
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
				dspSynth_.TriggerDrum(music::kKick, static_cast<uint8_t>(std::max<int>(64, clampedVel * 3 / 4)));
			} else {
				const uint8_t padVel = static_cast<uint8_t>(std::max<int>(42, clampedVel * 2 / 3));
				TriggerNote(kPadChannel, clampedNote, padVel, safeDuration);
			}
			return;
		}

		ActiveNote* freeSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && slot.channel == orchChannel && slot.note == clampedNote) {
				tsf_channel_note_off(synth_, static_cast<int>(orchChannel), static_cast<int>(clampedNote));
				freeSlot = &slot;
				break;
			}
			if (!slot.active && freeSlot == nullptr) {
				freeSlot = &slot;
			}
		}

		if (freeSlot == nullptr) {
			if (activeNotes_[0].channel <= kPadChannel) {
				dspSynth_.NoteOff(activeNotes_[0].channel, activeNotes_[0].note);
			}
			tsf_channel_note_off(synth_, static_cast<int>(activeNotes_[0].channel), static_cast<int>(activeNotes_[0].note));
			freeSlot = &activeNotes_[0];
		}

		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		tsf_channel_note_on(synth_, static_cast<int>(orchChannel), static_cast<int>(clampedNote), velNorm);
		freeSlot->channel = orchChannel;
		freeSlot->note = clampedNote;
		freeSlot->remainingSamples = safeDuration;
		freeSlot->active = true;
	}

	void AudioEngine::StopAllActiveNotes() noexcept {
		dspSynth_.AllNotesOff();
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active) {
				if (synth_ != nullptr) {
					tsf_channel_note_off(synth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
				}
				slot.active = false;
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
		snapshot.breakdownPhase = dspSynth_.BreakdownPhase();
		snapshot.breakdownProgress = dspSynth_.BreakdownProgress();
		snapshot.trackSection = trackSection_;
		snapshot.activeGenre = static_cast<uint8_t>(activeGenre_);
		snapshot.activeChordProgLength = ActiveProgression().length;
		snapshot.activeChordIndex = activeChordIndex_;
		snapshot.activeKeyRoot = static_cast<uint8_t>(activeKey_.root);
		snapshot.activeKeyScale = static_cast<uint8_t>(activeKey_.scale);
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
