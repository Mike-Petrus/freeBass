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

		// 4 Dark Techno progression tables (0-based diatonic degrees)
		constexpr std::array<std::array<int, 4>, kTrackSectionCount> kSectionProgressions = { {
			{ 0, 5, 6, 0 }, // Section 0: i - VI - VII - i
			{ 0, 3, 4, 5 }, // Section 1: i - iv - v - VI
			{ 0, 1, 0, 6 }, // Section 2: i - II - i - VII (Phrygian tension)
			{ 0, 2, 5, 6 }  // Section 3: i - III - VI - VII
		} };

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

		// Initialize sequencer and native Dark Techno DSP state before starting audio callback.
		const StyleSoundProfile profile = MakeDarkTechnoProfile();
		commandQueue_.Reset();
		clock_ = music::BpmClock(static_cast<double>(kSampleRate), profile.defaultBpm);
		activeKey_ = profile.defaultKey;
		activeChordDegree_ = 0;
		drumPattern_ = music::MakeDrumPreset(profile.defaultDrumPreset);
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
		fillPendingOnNextBar_ = false;
		fillActiveThisBar_ = false;
		sectionBarStep_ = 0;

		dspSynth_.SetProfile(profile);
		dspSynth_.SetBpm(profile.defaultBpm);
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
		telemetryBuffer_.Reset(initialTelemetry);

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
				activeChordDegree_ = cmd.intValue;
				RebuildArpChord();
				break;

			case AudioCommandType::SetDrumPreset: {
				const size_t idx = static_cast<size_t>(cmd.intValue >= 0 ? cmd.intValue : 0) % kDrumPresetCount;
				drumPattern_ = music::MakeDrumPreset(kDrumPresets[idx]);
				break;
			}

			case AudioCommandType::SetIntensityLayer:
				intensityLayer_ = ClampIntensityLayer(cmd.intValue);
				failMode_ = false;
				dspSynth_.SetIntensityLayer(intensityLayer_);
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
				dspSynth_.SetDroneChord(cmd.flag, activeKey_, cmd.intValue, cmd.floatValue);
				break;

			case AudioCommandType::TriggerTrackEvolution: {
				trackSection_ = static_cast<uint8_t>(cmd.intValue & 3);
				fillPendingOnNextBar_ = true;
				sectionBarStep_ = 0u;
				activeChordDegree_ = kSectionProgressions[trackSection_][0];
				RebuildArpChord();
				break;
			}

			case AudioCommandType::TriggerBreakdown:
				failMode_ = false;
				dspSynth_.SetDroneChord(false, activeKey_, activeChordDegree_, 0.0f);
				dspSynth_.TriggerBreakdown();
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

		if (step.stepInBar == 0u) {
			if (fillPendingOnNextBar_) {
				fillPendingOnNextBar_ = false;
				fillActiveThisBar_ = true;
				TriggerNote(music::kDrumChannel, music::kCrash, 90u, DurationFromSixteenths(4.0));
			} else {
				fillActiveThisBar_ = false;
			}

			if (!failMode_ && bdPhase != kBreakdownPhaseTension) {
				if ((step.bar % 2u) == 0u) {
					const size_t progIdx = static_cast<size_t>(sectionBarStep_ & 3u);
					activeChordDegree_ = kSectionProgressions[trackSection_ % kTrackSectionCount][progIdx];
					++sectionBarStep_;
					RebuildArpChord();
				}
			}
		}

		const music::MidiNote bassRoot = music::DegreeToMidi(activeKey_, activeChordDegree_, 2);
		const music::MidiNote bassOct = music::ClampMidiNote(static_cast<int>(bassRoot) + 12);
		const music::MidiNote bassFifth = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 2);
		const music::MidiNote bassPhrygian = music::DegreeToMidi(activeKey_, activeChordDegree_ + 1, 2);

		if (failMode_) {
			if (step.stepInBar == 0u) {
				TriggerNote(music::kDrumChannel, music::kKick, 88u, drumGate);
				TriggerNote(kBassChannel, bassRoot, 72u, DurationFromSixteenths(4.0));
			} else if (step.stepInBar == 2u) {
				TriggerNote(music::kDrumChannel, music::kKick, 54u, drumGate);
			} else if (step.stepInBar == 8u) {
				TriggerNote(music::kDrumChannel, music::kKick, 70u, drumGate);
			}
		} else if (bdPhase == kBreakdownPhaseTension) {
			// 2-bar tension buildup: kick drops out (riser & snare/hat roll handled sample-accurately in DspSynth),
			// tense pedal sub on downbeat + ascending shimmering arp on even steps.
			if (step.stepInBar == 0u) {
				TriggerNote(kBassChannel, bassRoot, 84u, DurationFromSixteenths(6.0));
				autoArp_.Reset();
			}
			if ((step.stepInBar & 1u) == 0u && arpRemainingSteps_ == 0u) {
				const uint8_t note = autoArp_.NextNote();
				if (note > 0u) {
					TriggerNote(kLeadChannel, note, 86u, DurationFromSixteenths(1.2));
				}
			}
		} else if (bdPhase == kBreakdownPhaseDrop) {
			// 6-bar chaotic 20x drop climax: slamming 4x4 kick, aggressive 16th acid bass, energetic arp runs & fills
			if (step.stepInBar == 0u || step.stepInBar == 4u ||
				step.stepInBar == 8u || step.stepInBar == 12u) {
				TriggerNote(music::kDrumChannel, music::kKick, 127u, drumGate);
			}
			if (step.stepInBar == 4u || step.stepInBar == 12u) {
				TriggerNote(music::kDrumChannel, music::kClap, 118u, drumGate);
			}
			if (step.stepInBar == 2u || step.stepInBar == 6u ||
				step.stepInBar == 10u || step.stepInBar == 14u) {
				TriggerNote(music::kDrumChannel, music::kOpenHat, 98u, drumGate);
			} else {
				TriggerNote(music::kDrumChannel, music::kClosedHat, 88u, drumGate);
			}
			if (step.stepInBar == 0u) {
				TriggerNote(music::kDrumChannel, music::kCrash, 108u, DurationFromSixteenths(4.0));
				autoArp_.Reset();
				const music::Chord dropChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(dropChord);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], 96u, DurationFromSixteenths(4.0));
				}
			}
			if ((step.bar % 2u) == 1u && step.stepInBar >= 12u) {
				TriggerNote(music::kDrumChannel,
							(step.stepInBar == 15u) ? music::kSnare : music::kRimshot,
							static_cast<uint8_t>(94u + (step.stepInBar - 12u) * 8u),
							drumGate);
			}

			// Aggressive 16th-note acid bass run
			music::MidiNote dropBass = bassRoot;
			uint8_t bassVel = 114u;
			switch (step.stepInBar & 3u) {
			case 0u:
				dropBass = bassRoot;
				bassVel = 122u;
				break;
			case 1u:
				dropBass = (step.stepInBar == 13u) ? bassPhrygian : bassRoot;
				bassVel = 96u;
				break;
			case 2u:
				dropBass = bassOct;
				bassVel = 118u;
				break;
			case 3u:
			default:
				dropBass = (step.stepInBar == 15u) ? bassFifth : bassOct;
				bassVel = 104u;
				break;
			}
			TriggerNote(kBassChannel, dropBass, bassVel, DurationFromSixteenths(0.75));

			if (arpRemainingSteps_ == 0u) {
				const uint8_t autoNote = autoArp_.NextNote();
				if (autoNote > 0u) {
					TriggerNote(kLeadChannel, autoNote, 102u, DurationFromSixteenths(0.7));
				}
			}
		} else if (intensityLayer_ == 0u) {
			// Layer 0 (Calm / Dark Techno Intro): 4-on-the-floor kick + moody sub pulse under dark LP filter
			if (step.stepInBar == 0u || step.stepInBar == 4u ||
				step.stepInBar == 8u || step.stepInBar == 12u) {
				const uint8_t kickVel = (step.stepInBar == 0u || step.stepInBar == 8u) ? 112u : 96u;
				TriggerNote(music::kDrumChannel, music::kKick, kickVel, drumGate);
			}
			if (step.stepInBar == 0u || step.stepInBar == 8u || step.stepInBar == 14u) {
				const uint8_t subVel = (step.stepInBar == 14u) ? 74u : 92u;
				TriggerNote(kBassChannel, bassRoot, subVel, DurationFromSixteenths(1.75));
			}
		} else {
			// Layers 1..4: Full active drum pattern
			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = drumPattern_.CollectStepHits(step.stepInBar, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			// 1-bar snare/percussion fill triggered on Track Evolution boundary
			if (fillActiveThisBar_) {
				if (step.stepInBar == 8u || step.stepInBar == 10u) {
					TriggerNote(music::kDrumChannel, music::kRimshot, 92u, drumGate);
				} else if (step.stepInBar == 12u || step.stepInBar == 13u) {
					TriggerNote(music::kDrumChannel, music::kSnare, 96u, drumGate);
				} else if (step.stepInBar == 14u) {
					TriggerNote(music::kDrumChannel, music::kClap, 108u, drumGate);
				} else if (step.stepInBar == 15u) {
					TriggerNote(music::kDrumChannel, music::kSnare, 118u, drumGate);
				}
			}

			// Layer 4 (Overdrive): Fuller percussion accents
			if (intensityLayer_ >= 4u) {
				if (step.stepInBar == 2u || step.stepInBar == 6u ||
					step.stepInBar == 10u || step.stepInBar == 14u) {
					TriggerNote(music::kDrumChannel, music::kOpenHat, 74u, drumGate);
				}
				if (step.stepInBar == 4u || step.stepInBar == 12u) {
					TriggerNote(music::kDrumChannel, music::kClap, 96u, drumGate);
				}
				if (step.stepInBar == 0u && (step.bar % 2u == 0u)) {
					TriggerNote(music::kDrumChannel, music::kCrash, 78u, DurationFromSixteenths(4.0));
				}
			}

			// Section-varied Dark Techno bassline motifs (4 distinct motifs across trackSection_ 0..3)
			switch (trackSection_ & 3u) {
			case 0u:
				// Classic rolling offbeat dark techno bass
				switch (step.stepInBar) {
				case 0: case 4: case 8: case 12:
					TriggerNote(kBassChannel, bassRoot, 110u, DurationFromSixteenths(1.1));
					break;
				case 2: case 6: case 10: case 14:
					TriggerNote(kBassChannel, (intensityLayer_ >= 2u) ? bassOct : bassRoot,
								(intensityLayer_ >= 2u) ? 106u : 86u, DurationFromSixteenths(0.8));
					break;
				case 3: case 11:
					TriggerNote(kBassChannel, bassRoot, 88u, DurationFromSixteenths(0.65));
					break;
				case 15:
					TriggerNote(kBassChannel, bassFifth, 96u, DurationFromSixteenths(0.75));
					break;
				default:
					break;
				}
				break;

			case 1u:
				// Syncopated acid gallop
				switch (step.stepInBar) {
				case 0: case 6: case 12:
					TriggerNote(kBassChannel, bassRoot, 112u, DurationFromSixteenths(1.0));
					break;
				case 3: case 9: case 14:
					TriggerNote(kBassChannel, bassOct, 108u, DurationFromSixteenths(0.75));
					break;
				case 7: case 15:
					TriggerNote(kBassChannel, bassFifth, 96u, DurationFromSixteenths(0.7));
					break;
				default:
					break;
				}
				break;

			case 2u:
				// Phrygian tension staccato (flat-II accent)
				switch (step.stepInBar) {
				case 0: case 2: case 8: case 10:
					TriggerNote(kBassChannel, bassRoot, 110u, DurationFromSixteenths(0.85));
					break;
				case 4: case 12:
					TriggerNote(kBassChannel, bassOct, 104u, DurationFromSixteenths(0.8));
					break;
				case 6: case 14:
					TriggerNote(kBassChannel, bassPhrygian, 102u, DurationFromSixteenths(0.9));
					break;
				case 15:
					TriggerNote(kBassChannel, bassFifth, 94u, DurationFromSixteenths(0.65));
					break;
				default:
					break;
				}
				break;

			case 3u:
			default:
				// Warehouse 16th octave surge
				if ((step.stepInBar & 1u) == 0u) {
					const bool highHit = ((step.stepInBar % 4u) == 2u);
					TriggerNote(kBassChannel, highHit ? bassOct : bassRoot, highHit ? 108u : 114u, DurationFromSixteenths(0.8));
				} else if (step.stepInBar == 5u || step.stepInBar == 13u || step.stepInBar == 15u) {
					TriggerNote(kBassChannel, (step.stepInBar == 15u) ? bassFifth : bassRoot, 94u, DurationFromSixteenths(0.65));
				}
				break;
			}

			// Layer 2+ (Momentum / Flow / Overdrive): Subtle chord stabs on bar boundaries
			if (intensityLayer_ >= 2u && step.stepInBar == 0u) {
				const music::Chord baseChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 3, true);
				const music::Chord voiced = music::SpreadVoicing(baseChord);
				const uint8_t stabVel = (intensityLayer_ >= 4u) ? 84u : 66u;
				const uint32_t stabDur = DurationFromSixteenths((intensityLayer_ >= 4u) ? 5.0 : 4.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], stabVel, stabDur);
				}
			}

			// Layer 4 (Overdrive): Mid-bar heightened harmonic stab
			if (intensityLayer_ >= 4u && step.stepInBar == 8u) {
				const music::Chord upperChord = music::BuildDiatonicChord(activeKey_, activeChordDegree_, 4, true);
				const music::Chord voiced = music::SpreadVoicing(upperChord);
				const uint32_t stabDur = DurationFromSixteenths(3.0);
				for (uint8_t i = 0; i < voiced.count; ++i) {
					TriggerNote(kPadChannel, voiced.notes[i], 68u, stabDur);
				}
			}

			// Layer 3+ (Flow / Overdrive): Automatic melodic arpeggiator phrases
			if (intensityLayer_ >= 3u) {
				if (step.stepInBar == 0u) {
					autoArp_.Reset();
				}
				const bool playAutoArpStep = (intensityLayer_ >= 4u)
					? ((step.stepInBar % 4u) != 1u)
					: ((step.stepInBar & 1u) == 0u);
				if (playAutoArpStep && arpRemainingSteps_ == 0u) {
					const uint8_t autoNote = autoArp_.NextNote();
					if (autoNote > 0u) {
						const uint8_t autoVel = (intensityLayer_ >= 4u) ? 84u : 74u;
						TriggerNote(kLeadChannel, autoNote, autoVel, DurationFromSixteenths(0.75));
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
