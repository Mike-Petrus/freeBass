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

		const std::string resolvedPath = ResolveSoundFontPath(soundFontPath);
		if (resolvedPath.empty()) {
			std::cerr << "[AudioEngine] SoundFont '" << kSoundFontFilename
					  << "' not found (checked explicit path, ./assets/, SDL_GetBasePath(), and FREEBASS_ASSETS_DIR). "
					  << "Continuing without audio.\n";
			return false;
		}

		synth_ = tsf_load_filename(resolvedPath.c_str());
		if (synth_ == nullptr) {
			std::cerr << "[AudioEngine] Failed to load SoundFont from '" << resolvedPath
					  << "'. Continuing without audio.\n";
			return false;
		}

		tsf_set_output(synth_, TSF_STEREO_INTERLEAVED, kSampleRate, kGlobalGainDb);
		tsf_set_max_voices(synth_, kMaxSynthVoices);

		// Pre-initialize all 16 GM channels up front so the audio thread never allocates channels.
		for (int ch = 0; ch < 16; ++ch) {
			tsf_channel_set_presetnumber(synth_, ch, 0, 0);
		}
		tsf_channel_set_presetnumber(synth_, kBassChannel, 38, 0); // Synth Bass 1
		tsf_channel_set_volume(synth_, kBassChannel, 0.95f);

		tsf_channel_set_presetnumber(synth_, kLeadChannel, 81, 0); // Sawtooth Lead
		tsf_channel_set_volume(synth_, kLeadChannel, 0.75f);

		tsf_channel_set_presetnumber(synth_, kPadChannel, 62, 0); // Synth Brass 1
		tsf_channel_set_volume(synth_, kPadChannel, 0.75f);

		tsf_channel_set_presetnumber(synth_, music::kDrumChannel, 0, 1); // GM Percussion (Bank 128)
		tsf_channel_set_volume(synth_, music::kDrumChannel, 1.0f);

		// Initialize sequencer and DSP state before spawning the audio callback thread.
		commandQueue_.Reset();
		clock_ = music::BpmClock(static_cast<double>(kSampleRate), music::BpmClock::kDefaultBpm);
		activeKey_ = music::Key{ music::PitchClass::D, music::ScaleType::NaturalMinor };
		activeChordDegree_ = 0;
		drumPattern_ = music::MakeDrumPreset(kDrumPresets[0]);
		arpeggiator_.SetMode(music::ArpMode::UpDown);
		arpeggiator_.SetOctaveSpan(2);
		autoArp_.SetMode(music::ArpMode::UpDown);
		autoArp_.SetOctaveSpan(2);
		RebuildArpChord();
		playing_ = true;
		failMode_ = false;
		intensityLayer_ = 0;
		arpRemainingSteps_ = 0;

		activeNotes_.fill(ActiveNote{});
		pendingEvents_.fill(PendingEvent{});
		bassLpfState_ = 0.0f;
		smoothedRms_ = 0.0f;
		smoothedBass_ = 0.0f;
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
			tsf_close(synth_);
			synth_ = nullptr;
			return false;
		}

		if (!SDL_ResumeAudioStreamDevice(stream_)) {
			std::cerr << "[AudioEngine] SDL_ResumeAudioStreamDevice failed: " << SDL_GetError()
					  << ". Continuing without audio.\n";
			SDL_DestroyAudioStream(stream_);
			stream_ = nullptr;
			tsf_close(synth_);
			synth_ = nullptr;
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
		if (synth_ == nullptr || outStereo == nullptr || chunkFrames == 0u) {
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
					tsf_channel_note_off(synth_, static_cast<int>(note.channel), static_cast<int>(note.note));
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

			// 5. Render exact sub-slice via TinySoundFont
			tsf_render_float(synth_, outStereo + (cursor * kChannels), static_cast<int>(nextSplit), 0);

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
				}
				break;

			case AudioCommandType::SetBpm:
				clock_.SetBpm(cmd.doubleValue);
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
				break;

			case AudioCommandType::TriggerFailPulse: {
				failMode_ = true;
				intensityLayer_ = 0;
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
		const music::MidiNote bassRoot = music::DegreeToMidi(activeKey_, activeChordDegree_, 2);
		const music::MidiNote bassOct = music::ClampMidiNote(static_cast<int>(bassRoot) + 12);
		const music::MidiNote bassFifth = music::DegreeToMidi(activeKey_, activeChordDegree_ + 4, 2);
		const uint32_t drumGate = DurationFromSixteenths(1.5);

		if (failMode_) {
			if (step.stepInBar == 0u) {
				TriggerNote(music::kDrumChannel, music::kKick, 88u, drumGate);
				TriggerNote(kBassChannel, bassRoot, 72u, DurationFromSixteenths(4.0));
			} else if (step.stepInBar == 2u) {
				TriggerNote(music::kDrumChannel, music::kKick, 54u, drumGate);
			} else if (step.stepInBar == 8u) {
				TriggerNote(music::kDrumChannel, music::kKick, 70u, drumGate);
			}
		} else if (intensityLayer_ == 0u) {
			// Layer 0 (Calm / Recovery): Sparse kick + subtle low root pulse
			if (step.stepInBar == 0u || step.stepInBar == 8u) {
				TriggerNote(music::kDrumChannel, music::kKick, (step.stepInBar == 0u) ? 96u : 90u, drumGate);
				TriggerNote(kBassChannel, bassRoot, 82u, DurationFromSixteenths(2.0));
			} else if (step.stepInBar == 4u || step.stepInBar == 12u) {
				TriggerNote(music::kDrumChannel, music::kKick, 72u, drumGate);
			}
		} else {
			// Layers 1..4: Full active drum pattern
			std::array<music::DrumHit, music::kMaxDrumTracks> hits{};
			const size_t hitCount = drumPattern_.CollectStepHits(step.stepInBar, hits);
			for (size_t i = 0; i < hitCount; ++i) {
				TriggerNote(music::kDrumChannel, hits[i].note, hits[i].velocity, drumGate);
			}

			// Layer 4 (Overdrive): Fuller percussion accents
			if (intensityLayer_ >= 4u) {
				if (step.stepInBar == 2u || step.stepInBar == 6u ||
					step.stepInBar == 10u || step.stepInBar == 14u) {
					TriggerNote(music::kDrumChannel, music::kOpenHat, 70u, drumGate);
				}
				if (step.stepInBar == 4u || step.stepInBar == 12u) {
					TriggerNote(music::kDrumChannel, music::kClap, 92u, drumGate);
				}
				if (step.stepInBar == 0u && (step.bar % 2u == 0u)) {
					TriggerNote(music::kDrumChannel, music::kCrash, 76u, DurationFromSixteenths(4.0));
				}
			}

			// Driving electronic bassline (Layer 1 base + Layer 2+ octave syncopation)
			switch (step.stepInBar) {
			case 0:
			case 4:
			case 8:
			case 12:
				TriggerNote(kBassChannel, bassRoot, 112u, DurationFromSixteenths(1.35));
				break;
			case 2:
			case 6:
			case 10:
			case 14:
				if (intensityLayer_ >= 2u) {
					TriggerNote(kBassChannel, bassOct, 96u, DurationFromSixteenths(0.8));
				}
				break;
			case 3:
			case 11:
				TriggerNote(kBassChannel, bassRoot, 82u, DurationFromSixteenths(0.65));
				break;
			case 15:
				TriggerNote(kBassChannel, bassFifth, 88u, DurationFromSixteenths(0.75));
				break;
			default:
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
		if (synth_ == nullptr || velocity == 0u) {
			return;
		}

		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const uint8_t clampedVel = (velocity > 127u) ? 127u : velocity;
		const float velNorm = static_cast<float>(clampedVel) / 127.0f;
		const uint32_t safeDuration = (durationSamples > 0u) ? durationSamples : 1u;

		// Reuse existing slot if the same note is already sounding on this channel
		ActiveNote* freeSlot = nullptr;
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active && slot.channel == channel && slot.note == clampedNote) {
				tsf_channel_note_off(synth_, static_cast<int>(channel), static_cast<int>(clampedNote));
				freeSlot = &slot;
				break;
			}
			if (!slot.active && freeSlot == nullptr) {
				freeSlot = &slot;
			}
		}

		if (freeSlot == nullptr) {
			// Pool full: steal slot 0 cleanly without allocating
			tsf_channel_note_off(synth_,
								 static_cast<int>(activeNotes_[0].channel),
								 static_cast<int>(activeNotes_[0].note));
			freeSlot = &activeNotes_[0];
		}

		tsf_channel_note_on(synth_, static_cast<int>(channel), static_cast<int>(clampedNote), velNorm);
		freeSlot->channel = channel;
		freeSlot->note = clampedNote;
		freeSlot->remainingSamples = safeDuration;
		freeSlot->active = true;
	}

	void AudioEngine::StopAllActiveNotes() noexcept {
		if (synth_ == nullptr) {
			return;
		}
		for (ActiveNote& slot : activeNotes_) {
			if (slot.active) {
				tsf_channel_note_off(synth_, static_cast<int>(slot.channel), static_cast<int>(slot.note));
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
		snapshot.beatPhase = static_cast<float>(clock_.BeatPhase());
		snapshot.sixteenthPhase = static_cast<float>(clock_.SixteenthPhase());
		snapshot.globalStep = clock_.CurrentGlobalStep();
		snapshot.bar = clock_.CurrentBar();
		snapshot.stepInBar = clock_.CurrentStepInBar();
		snapshot.intensityLayer = intensityLayer_;
		snapshot.bpm = clock_.Bpm();

		for (size_t i = 0; i < snapshot.waveform.size(); ++i) {
			snapshot.waveform[i] = waveformRing_[(waveformWritePos_ + i) & 255u];
		}

		telemetryBuffer_.Publish(snapshot);
	}

} // namespace audio
