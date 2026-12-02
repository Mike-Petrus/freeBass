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
		constexpr int kMaxSynthVoices = 64;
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
		const music::GenrePack& initialPack = music::GetGenrePack(activeGenre_);
		const music::SectionArrangement& initialSection = initialPack.Section(activeSection_);

		commandQueue_.Reset();
		clock_ = music::BpmClock(static_cast<double>(kSampleRate), initialPack.bpm);
		activeKey_ = initialPack.defaultKey;
		activeChordIndex_ = 0;
		chordBarCounter_ = 0;
		activeChordDegree_ = initialSection.progression.DegreeAt(0);
		drumPattern_ = initialSection.drums;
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
		sectionBarStep_ = 0;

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
		initialTelemetry.activeChordProgLength = initialSection.progression.length;
		initialTelemetry.activeChordIndex = 0;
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
		const bool mixTsf = (synth_ != nullptr && tsfMixGain_ > 0.0001f);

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
					if (note.channel != music::kDrumChannel) {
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

			// 5. Render exact sub-slice via primary Dark Techno DSP synth (+ optional TSF mix)
			float* sliceOut = outStereo + (cursor * kChannels);
			dspSynth_.Render(sliceOut, nextSplit);

			if (mixTsf) {
				float tsfBuf[kRenderChunkFrames * kChannels];
				const uint32_t capped = (nextSplit <= kRenderChunkFrames) ? nextSplit : kRenderChunkFrames;
				tsf_render_float(synth_, tsfBuf, static_cast<int>(capped), 0);
				for (uint32_t i = 0; i < capped * kChannels; ++i) {
					sliceOut[i] = std::clamp(sliceOut[i] + tsfMixGain_ * tsfBuf[i], -1.0f, 1.0f);
				}
			}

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
				activeKey_ = cmd.key;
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
					fillPendingOnNextBar_ = true;
					activeFillIndex_ = static_cast<uint8_t>((activeFillIndex_ + 1u) % music::kGenreFillCount);
					sectionBarStep_ = 0u;
					activeChordIndex_ = 0u;
					chordBarCounter_ = 0u;
					const music::SectionArrangement& sec = music::GetGenrePack(activeGenre_).Section(activeSection_);
					drumPattern_ = sec.drums;
					activeChordDegree_ = sec.progression.DegreeAt(0);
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
				customDrumPresetOverride_ = false;
				fillPendingOnNextBar_ = false;
				fillActiveThisBar_ = false;
				failMode_ = false;
				prevBreakdownPhase_ = kBreakdownPhaseNone;
				dspSynth_.CancelBreakdown();
				StopAllActiveNotes();

				const music::GenrePack& pack = music::GetGenrePack(activeGenre_);
				const music::SectionArrangement& sec = pack.Section(activeSection_);
				clock_.SetBpm(pack.bpm);
				activeKey_ = pack.defaultKey;
				drumPattern_ = sec.drums;
				activeChordDegree_ = sec.progression.DegreeAt(0);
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
					fillPendingOnNextBar_ = true;
					activeFillIndex_ = static_cast<uint8_t>((activeFillIndex_ + 1u) % music::kGenreFillCount);
				}
				break;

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
		const music::GenrePack& pack = music::GetGenrePack(activeGenre_);

		// Detect breakdown phase transitions cleanly to sync progressions and return to MainGroove
		if (bdPhase != prevBreakdownPhase_) {
			if (bdPhase == kBreakdownPhaseNone && prevBreakdownPhase_ != kBreakdownPhaseNone) {
				activeSection_ = music::SongSection::MainGroove;
				trackSection_ = 0u;
				customDrumPresetOverride_ = false;
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				const music::SectionArrangement& mainSec = pack.Section(activeSection_);
				drumPattern_ = mainSec.drums;
				activeChordDegree_ = mainSec.progression.DegreeAt(0);
				dspSynth_.SetIntensityLayer(intensityLayer_);
				RebuildArpChord();
			} else if (bdPhase == kBreakdownPhaseTension || bdPhase == kBreakdownPhaseDrop) {
				const music::SongSection bdSecId = (bdPhase == kBreakdownPhaseTension)
					? music::SongSection::BreakdownTension
					: music::SongSection::BreakdownDrop;
				const music::SectionArrangement& bdSec = pack.Section(bdSecId);
				activeChordIndex_ = 0u;
				chordBarCounter_ = 0u;
				activeChordDegree_ = bdSec.progression.DegreeAt(0);
				RebuildArpChord();
			}
			prevBreakdownPhase_ = bdPhase;
		}

		music::SongSection effectiveSection = activeSection_;
		if (bdPhase == kBreakdownPhaseTension) {
			effectiveSection = music::SongSection::BreakdownTension;
		} else if (bdPhase == kBreakdownPhaseDrop) {
			effectiveSection = music::SongSection::BreakdownDrop;
		}

		const music::SectionArrangement& section = pack.Section(effectiveSection);
		dspSynth_.SetSectionFilterOpenness(section.filterOpenness);
		dspSynth_.SetDoubleBassKickMode(
			activeGenre_ == music::GenreId::GrooveMetal &&
			effectiveSection == music::SongSection::BreakdownDrop);

		if (step.stepInBar == 0u) {
			if (fillPendingOnNextBar_) {
				fillPendingOnNextBar_ = false;
				fillActiveThisBar_ = true;
				if (bdPhase != kBreakdownPhaseTension) {
					TriggerNote(music::kDrumChannel, music::kCrash, 96u, DurationFromSixteenths(4.0));
				}
			} else {
				fillActiveThisBar_ = false;
			}

			if (!failMode_) {
				const uint8_t barsPerChord = (section.progression.barsPerChord > 0u) ? section.progression.barsPerChord : 1u;
				const uint8_t progLen = (section.progression.length > 0u) ? section.progression.length : 1u;
				if (chordBarCounter_ >= barsPerChord) {
					chordBarCounter_ = 0u;
					activeChordIndex_ = static_cast<uint8_t>((activeChordIndex_ + 1u) % progLen);
					activeChordDegree_ = section.progression.DegreeAt(activeChordIndex_);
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
			const size_t hitCount = section.drums.CollectStepHits(step.stepInBar, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			const music::NoteStep& bassStep = section.bass.StepAt(patStep);
			triggerNoteStep(kBassChannel, bassStep, 2, 0.90);

			// Lush sustained chords in MelodicHouse & Dubstep atmospheric tension
			if (step.stepInBar == 0u &&
				(activeGenre_ == music::GenreId::MelodicHouse || activeGenre_ == music::GenreId::Dubstep)) {
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t padVel = (activeGenre_ == music::GenreId::MelodicHouse) ? 94u : 76u;
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], padVel, DurationFromSixteenths(12.0));
				}
			}

			if (arpRemainingSteps_ == 0u) {
				const music::NoteStep& leadStep = section.lead.StepAt(patStep);
				triggerNoteStep(kLeadChannel, leadStep, 4, 0.90);
			}
		} else if (bdPhase == kBreakdownPhaseDrop) {
			// Genre-authentic Breakdown Drop climax
			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = section.drums.CollectStepHits(step.stepInBar, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			const music::NoteStep& bassStep = section.bass.StepAt(patStep);
			triggerNoteStep(kBassChannel, bassStep, 2, 0.92);

			// Drop chord stabs (syncopated supersaws for MelodicHouse, downbeat power stabs for others)
			const bool fireDropChord = (activeGenre_ == music::GenreId::MelodicHouse)
				? (step.stepInBar == 0u || step.stepInBar == 6u || step.stepInBar == 12u)
				: (step.stepInBar == 0u);
			if (fireDropChord) {
				const music::Chord dropChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(dropChord);
				const double stabSixteenths = (activeGenre_ == music::GenreId::MelodicHouse) ? 3.5 : 4.5;
				const uint8_t stabVel = (activeGenre_ == music::GenreId::GrooveMetal) ? 74u : 98u;
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, DurationFromSixteenths(stabSixteenths));
				}
			}

			if (arpRemainingSteps_ == 0u) {
				const music::NoteStep& leadStep = section.lead.StepAt(patStep);
				triggerNoteStep(kLeadChannel, leadStep, 4, 0.85);
			}
		} else if (intensityLayer_ == 0u) {
			// Layer 0 (Calm Intro): stripped genre groove keeping authentic half-time vs 4x4 feel
			const bool playKick = section.halfTimeFeel
				? (step.stepInBar == 0u || step.stepInBar == 10u)
				: (step.stepInBar == 0u || step.stepInBar == 4u || step.stepInBar == 8u || step.stepInBar == 12u);
			if (playKick) {
				const uint8_t kickVel = (step.stepInBar == 0u || step.stepInBar == 8u) ? 112u : 94u;
				TriggerNote(music::kDrumChannel, music::kKick, kickVel, drumGate);
			}
			const music::NoteStep& bassStep = section.bass.StepAt(patStep);
			if (bassStep.velocity > 0u && (step.stepInBar == 0u || step.stepInBar == 8u || bassStep.accent)) {
				music::NoteStep calmStep = bassStep;
				calmStep.velocity = static_cast<uint8_t>(std::min<int>(96, static_cast<int>(bassStep.velocity) * 3 / 4));
				triggerNoteStep(kBassChannel, calmStep, 2, 0.90);
			}
		} else {
			// Layers 1..4: Full active genre drum pattern (or 1-bar genre fill / manual preset override)
			const music::GenreFillPattern& fillPat = pack.fills[activeFillIndex_ % music::kGenreFillCount];
			const music::DrumKitPattern& activeDrums = fillActiveThisBar_
				? fillPat.drums
				: (customDrumPresetOverride_ ? drumPattern_ : section.drums);

			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = activeDrums.CollectStepHits(step.stepInBar, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			// Layer 4 (Overdrive): Extra percussion punctuation when not already in a fill
			if (intensityLayer_ >= 4u && !fillActiveThisBar_) {
				if (step.stepInBar == 0u && (step.bar % 2u) == 0u && activeGenre_ != music::GenreId::GrooveMetal) {
					TriggerNote(music::kDrumChannel, music::kCrash, 82u, DurationFromSixteenths(4.0));
				}
			}

			// Active genre bass / wobble / distorted guitar riff (or fill riff)
			const music::MelodicPattern& activeBassPat = fillActiveThisBar_ ? fillPat.riff : section.bass;
			const music::NoteStep& bassStep = activeBassPat.StepAt(patStep);
			triggerNoteStep(kBassChannel, bassStep, 2, 0.90);

			// Layer 2+ (Momentum / Flow / Overdrive): Harmonic chord stabs on bar boundaries
			if (intensityLayer_ >= 2u && step.stepInBar == 0u) {
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t stabVel = (activeGenre_ == music::GenreId::GrooveMetal)
					? 56u
					: ((intensityLayer_ >= 4u) ? 86u : 68u);
				const uint32_t stabDur = DurationFromSixteenths((intensityLayer_ >= 4u) ? 5.0 : 4.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, stabDur);
				}
			}

			// Layer 4 (Overdrive): Mid-bar heightened harmonic stab
			if (intensityLayer_ >= 4u && step.stepInBar == 8u && activeGenre_ != music::GenreId::GrooveMetal) {
				const music::Chord upperChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 4, true);
				const music::Chord voiced = music::SpreadVoicing(upperChord);
				const uint32_t stabDur = DurationFromSixteenths(3.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], 70u, stabDur);
				}
			}

			// Layer 2: subtle section lead motif; Layer 3+: selectable genre Arp Motif
			if (arpRemainingSteps_ == 0u) {
				if (intensityLayer_ >= 3u) {
					const music::MelodicPattern& motif = pack.arpMotifs[activeArpMotifIndex_ % music::kArpMotifCount];
					const music::NoteStep& arpStep = motif.StepAt(patStep);
					if (arpStep.velocity > 0u) {
						music::NoteStep scaled = arpStep;
						if (intensityLayer_ == 3u) {
							scaled.velocity = static_cast<uint8_t>(std::max(40, static_cast<int>(arpStep.velocity) - 14));
						}
						triggerNoteStep(kLeadChannel, scaled, 4, 0.80);
					}
				} else if (intensityLayer_ == 2u) {
					const music::NoteStep& leadStep = section.lead.StepAt(patStep);
					if (leadStep.velocity > 0u) {
						music::NoteStep softLead = leadStep;
						softLead.velocity = static_cast<uint8_t>(std::max(36, static_cast<int>(leadStep.velocity) - 18));
						triggerNoteStep(kLeadChannel, softLead, 4, 0.80);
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
		music::SongSection sec = activeSection_;
		if (bdPhase == kBreakdownPhaseTension) {
			sec = music::SongSection::BreakdownTension;
		} else if (bdPhase == kBreakdownPhaseDrop) {
			sec = music::SongSection::BreakdownDrop;
		}
		return music::GetGenrePack(activeGenre_).Section(sec).progression;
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
