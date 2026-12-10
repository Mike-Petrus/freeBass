#include "audio_engine/dj_audio_engine.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace audio {
	namespace {

		constexpr uint32_t kSubBlockFrames = 64u;
		constexpr float kEnergyGain = 2.6f;

		void SDLCALL DjAudioStreamCallback(void* userdata,
										   SDL_AudioStream* stream,
										   int additional_amount,
										   [[maybe_unused]] int total_amount) {
			if (userdata == nullptr || stream == nullptr || additional_amount <= 0) {
				return;
			}

			auto* engine = static_cast<DjAudioEngine*>(userdata);
			constexpr int kBytesPerFrame = DjAudioEngine::kChannels * static_cast<int>(sizeof(float));
			int framesRemaining = (additional_amount + kBytesPerFrame - 1) / kBytesPerFrame;

			float chunk[DjAudioEngine::kRenderChunkFrames * DjAudioEngine::kChannels];
			while (framesRemaining > 0) {
				const uint32_t framesToRender = static_cast<uint32_t>(
					(framesRemaining > static_cast<int>(DjAudioEngine::kRenderChunkFrames))
						? static_cast<int>(DjAudioEngine::kRenderChunkFrames)
						: framesRemaining);

				engine->RenderChunk(chunk, framesToRender);
				SDL_PutAudioStreamData(stream, chunk, static_cast<int>(framesToRender) * kBytesPerFrame);
				framesRemaining -= static_cast<int>(framesToRender);
			}
		}

	} // namespace

	DjAudioEngine::~DjAudioEngine() {
		Shutdown();
	}

	bool DjAudioEngine::Init(uint32_t seed) {
		Shutdown();

		sampleBank_.LoadDefaultDirectories();
		edmSynth_.SetSampleBank(&sampleBank_);
		for (size_t i = 0u; i < kSampleCategoryCount; ++i) {
			mainSampleIndices_[i].store(0u, std::memory_order_relaxed);
			edmSynth_.SetActiveSampleIndex(static_cast<SampleCategory>(i), 0u);
		}

		InitSequencerState(seed);

		SDL_AudioSpec spec{};
		spec.format = SDL_AUDIO_F32;
		spec.channels = kChannels;
		spec.freq = static_cast<int>(kSampleRate);

		stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, DjAudioStreamCallback, this);
		if (stream_ == nullptr) {
			std::cerr << "[DjAudioEngine] SDL_OpenAudioDeviceStream failed: " << SDL_GetError()
					  << ". Continuing without audio.\n";
			return false;
		}

		if (!SDL_ResumeAudioStreamDevice(stream_)) {
			std::cerr << "[DjAudioEngine] SDL_ResumeAudioStreamDevice failed: " << SDL_GetError()
					  << ". Continuing without audio.\n";
			SDL_DestroyAudioStream(stream_);
			stream_ = nullptr;
			return false;
		}

		audioReady_ = true;
		return true;
	}

	void DjAudioEngine::InitOffline(uint32_t seed, bool loadDefaultSamples) {
		Shutdown();
		if (loadDefaultSamples) {
			sampleBank_.LoadDefaultDirectories();
		} else {
			sampleBank_.Clear();
		}
		edmSynth_.SetSampleBank(&sampleBank_);
		for (size_t i = 0u; i < kSampleCategoryCount; ++i) {
			mainSampleIndices_[i].store(0u, std::memory_order_relaxed);
			edmSynth_.SetActiveSampleIndex(static_cast<SampleCategory>(i), 0u);
		}
		InitSequencerState(seed);
	}

	void DjAudioEngine::Shutdown() {
		if (stream_ != nullptr) {
			SDL_DestroyAudioStream(stream_);
			stream_ = nullptr;
		}
		audioReady_ = false;
	}

	void DjAudioEngine::InitSequencerState(uint32_t seed) noexcept {
		commandQueue_.Reset();

		blueprint_ = music::ComposeDarkTechnoStage(seed);
		mainBlueprint_ = blueprint_;

		clock_ = music::BpmClock(static_cast<double>(kSampleRate), blueprint_.bpm);
		clock_.SetTimeSignature(blueprint_.meter);

		playing_ = true;
		midBossDefeated_ = false;
		manualUnlockAll_ = false;
		fillArmed_ = false;
		fillTargetBus_ = 0u;
		activeFillBus_ = 0u;
		fillActiveThisBar_ = false;
		riserTriggeredThisFill_ = false;

		currentAbsBar_ = 0u;
		barMod_ = 0u;
		barInPhrase_ = 0u;
		activeBus_ = 0u;
		barBeatCursor_ = 0.0;

		busVolume_ = { kDefaultBusVolume, 0.0f, 0.0f, 0.0f };
		busPeakGauge_.fill(0.0f);
		busUnlocked_ = { true, false, false, false };
		busWeaponOverheated_.fill(false);
		peakTransitionArmed_.fill(false);
		busFilterLatched_.fill(false);
		busPerfPadHeld_.fill(false);
		busAltActive_.fill(false);
		busLoopState_.fill(BusLoopState::Idle);
		for (auto& rec : recordedPerfSteps_) rec.fill(false);
		busLoopRecordStartBar_.fill(0u);
		busLoopRecStep_.fill(0u);
		busLoopPlayStep_.fill(0u);
		lastSixteenthInBar_ = 255u;
		breathCutTriggeredThisBar_ = false;
		activeContour_ = nullptr;
		busHitCounter_.fill(0u);
		grooveShiftCount_.fill(0u);

		// Preserve autoMixEnabled_ mode across NewStage / Restart if active, but reset targets cleanly
		autoMixTargetVol_ = { 0.72f, 0.56f, 0.24f, 0.28f };
		autoMixTargetEnergy_ = 0.35f;
		autoMixEnergySmooth_ = 0.35f;
		if (autoMixEnabled_) {
			manualUnlockAll_ = true;
			busUnlocked_ = { true, true, true, true };
			busVolume_ = autoMixTargetVol_;
		}

		edmSynth_.Reset();
		edmSynth_.SetBpm(blueprint_.bpm);
		edmSynth_.SetBusFilterLatched(busFilterLatched_);
		edmSynth_.SetSynthFillSweep(0.0f);
		edmSynth_.SetAutoMixState(autoMixEnabled_, autoMixEnergySmooth_);
		edmSynth_.SetBusStates(busVolume_, busUnlocked_, busWeaponOverheated_, busAltActive_, activeBus_);

		if (const music::StageSectionSpan* sec = blueprint_.FindSectionAtBar(0u, midBossDefeated_)) {
			activeSectionKind_ = sec->kind;
			breakdownMergeActive_ = sec->unlocksVisualizerMerge;
		} else {
			activeSectionKind_ = music::StageSectionKind::Intro;
			breakdownMergeActive_ = false;
		}
		breakdownSubPhase_ = BreakdownSubPhase::None;
		breakdownProgress01_ = 0.0f;

		waveformRing_.fill(0.0f);
		waveformWritePos_ = 0u;
		smoothedSpectrum_.fill(0.0f);
		bassLpfState_ = 0.0f;
		midLpfState_ = 0.0f;
		smoothedRms_ = 0.0f;
		smoothedBass_ = 0.0f;
		smoothedMid_ = 0.0f;
		smoothedHigh_ = 0.0f;

		// Trigger Bar 0 downbeat setup cleanly (RenderChunk triggers beat 0 notes once at barBeatCursor_ == 0.0)
		HandleBarDownbeat(0u);
		PublishTelemetry(0.0f, 1u);
	}

	void DjAudioEngine::SetPlaying(bool playing) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetPlaying;
		cmd.flag = playing;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::SetActiveBus(uint8_t busIdx) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetActiveBus;
		cmd.busIdx = std::min<uint8_t>(busIdx, static_cast<uint8_t>(kDjBusCount - 1u));
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::SetBusVolume(uint8_t busIdx, float vol01) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetBusVolume;
		cmd.busIdx = std::min<uint8_t>(busIdx, static_cast<uint8_t>(kDjBusCount - 1u));
		cmd.floatValue = std::clamp(vol01, 0.0f, 1.0f);
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::NudgeActiveBusVolume(float delta) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::NudgeActiveBusVolume;
		cmd.floatValue = delta;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::ToggleActiveBusFilter() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::ToggleActiveBusFilter;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::SetActiveBusPerfPadHeld(bool held) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetActiveBusPerfPadHeld;
		cmd.flag = held;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::PressActiveBusLooper() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::PressActiveBusLooper;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::ArmQuantizedFillForActiveBus() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::ArmQuantizedFillForActiveBus;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::NotifyMidBossDefeated() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::NotifyMidBossDefeated;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::TriggerBonusPickup(uint8_t tier) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::TriggerBonusPickup;
		cmd.category = tier;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::UnlockAllBuses() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::UnlockAllBuses;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::StartNewStage(uint32_t seed) noexcept {
		mainBlueprint_ = music::ComposeDarkTechnoStage(seed);
		DjCommand cmd{};
		cmd.type = DjCommandType::StartNewStage;
		cmd.u32Value = seed;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::CycleSample(SampleCategory cat, int delta) noexcept {
		const size_t count = sampleBank_.Count(cat);
		const size_t catIdx = static_cast<size_t>(cat);
		if (count == 0u || catIdx >= kSampleCategoryCount) {
			return;
		}
		const size_t cur = mainSampleIndices_[catIdx].load(std::memory_order_relaxed);
		const int shifted = (static_cast<int>(cur) + delta) % static_cast<int>(count);
		const size_t next = static_cast<size_t>(shifted < 0 ? (shifted + static_cast<int>(count)) : shifted);
		mainSampleIndices_[catIdx].store(next, std::memory_order_release);

		DjCommand cmd{};
		cmd.type = DjCommandType::SetSampleIndex;
		cmd.category = static_cast<uint8_t>(cat);
		cmd.u32Value = static_cast<uint32_t>(next);
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::TriggerNearMissFilterDip(float intensity01) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::TriggerNearMissFilterDip;
		cmd.floatValue = std::clamp(intensity01, 0.25f, 1.0f);
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::SetAutoMixTargets(float bus0,
										  float bus1,
										  float bus2,
										  float bus3,
										  float masterEnergy01) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetAutoMixTargets;
		cmd.busTargets = {
			std::clamp(bus0, 0.0f, 1.0f),
			std::clamp(bus1, 0.0f, 1.0f),
			std::clamp(bus2, 0.0f, 1.0f),
			std::clamp(bus3, 0.0f, 1.0f)
		};
		cmd.floatValue = std::clamp(masterEnergy01, 0.0f, 1.0f);
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::SetAutoMixEnabled(bool enabled) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetAutoMixEnabled;
		cmd.flag = enabled;
		commandQueue_.Push(cmd);
	}

	std::string_view DjAudioEngine::GetActiveSampleName(SampleCategory cat) const noexcept {
		const size_t count = sampleBank_.Count(cat);
		const size_t catIdx = static_cast<size_t>(cat);
		if (count == 0u || catIdx >= kSampleCategoryCount) {
			return "DSP FALLBACK";
		}
		const size_t idx = mainSampleIndices_[catIdx].load(std::memory_order_acquire) % count;
		return sampleBank_.GetDisplayName(cat, idx);
	}

	size_t DjAudioEngine::GetCategorySampleCount(SampleCategory cat) const noexcept {
		return sampleBank_.Count(cat);
	}

	DjTelemetry DjAudioEngine::ReadTelemetry() const noexcept {
		return telemetryBuffer_.Read();
	}

	void DjAudioEngine::ProcessCommands() noexcept {
		DjCommand cmd{};
		while (commandQueue_.Pop(cmd)) {
			switch (cmd.type) {
			case DjCommandType::SetPlaying:
				playing_ = cmd.flag;
				break;

			case DjCommandType::SetActiveBus: {
				const uint8_t nextBus = std::min<uint8_t>(cmd.busIdx, static_cast<uint8_t>(kDjBusCount - 1u));
				if (nextBus != activeBus_) {
					busPerfPadHeld_[activeBus_] = false;
					if (busLoopState_[activeBus_] != BusLoopState::Playing) {
						busAltActive_[activeBus_] = false;
					}
					activeBus_ = nextBus;
				}
				break;
			}

			case DjCommandType::SetBusVolume: {
				const uint8_t b = std::min<uint8_t>(cmd.busIdx, static_cast<uint8_t>(kDjBusCount - 1u));
				if (busUnlocked_[b]) {
					// DJ always keeps 100% manual fader control (weapon-only overheat)
					busVolume_[b] = std::clamp(cmd.floatValue, 0.0f, 1.0f);
				}
				break;
			}

			case DjCommandType::NudgeActiveBusVolume: {
				const uint8_t b = activeBus_;
				if (busUnlocked_[b]) {
					// DJ always keeps 100% manual fader control (weapon-only overheat)
					busVolume_[b] = std::clamp(busVolume_[b] + cmd.floatValue, 0.0f, 1.0f);
				}
				break;
			}

			case DjCommandType::ToggleActiveBusFilter:
				if (busUnlocked_[activeBus_]) {
					busFilterLatched_[activeBus_] = !busFilterLatched_[activeBus_];
					edmSynth_.SetBusFilterLatched(busFilterLatched_);
				}
				break;

			case DjCommandType::SetActiveBusPerfPadHeld:
				if (busUnlocked_[activeBus_]) {
					busPerfPadHeld_[activeBus_] = cmd.flag;
					if (busLoopState_[activeBus_] != BusLoopState::Playing) {
						busAltActive_[activeBus_] = cmd.flag;
					}
					if (busLoopState_[activeBus_] == BusLoopState::Recording && cmd.flag) {
						const uint8_t recIdx = std::min<uint8_t>(busLoopRecStep_[activeBus_], static_cast<uint8_t>(kLoopStepsPerBus - 1u));
						recordedPerfSteps_[activeBus_][recIdx] = true;
					}
				}
				break;

			case DjCommandType::PressActiveBusLooper:
				if (busUnlocked_[activeBus_]) {
					if (busLoopState_[activeBus_] == BusLoopState::Idle) {
						busLoopState_[activeBus_] = BusLoopState::WaitingForBar;
						busLoopRecordStartBar_[activeBus_] = currentAbsBar_ + 2u;
						recordedPerfSteps_[activeBus_].fill(false);
						busLoopRecStep_[activeBus_] = 0u;
						busLoopPlayStep_[activeBus_] = 0u;
					} else {
						// Cancel / clear loop cleanly back to Idle
						busLoopState_[activeBus_] = BusLoopState::Idle;
						recordedPerfSteps_[activeBus_].fill(false);
						busLoopRecStep_[activeBus_] = 0u;
						busLoopPlayStep_[activeBus_] = 0u;
						busAltActive_[activeBus_] = busPerfPadHeld_[activeBus_];
					}
				}
				break;

			case DjCommandType::ArmQuantizedFillForActiveBus:
				fillArmed_ = true;
				fillTargetBus_ = activeBus_;
				break;

			case DjCommandType::NotifyMidBossDefeated:
				midBossDefeated_ = true;
				break;

			case DjCommandType::TriggerBonusPickup: {
				const uint8_t tier = cmd.category;
				const double secPerBeat = 60.0 / blueprint_.bpm;
				if (tier >= 3u) {
					const uint8_t root = music::FitNoteToLane(
						music::DegreeToMidi(blueprint_.key, 0, 4), music::RegisterLane::Lead);
					const uint8_t fifth = music::FitNoteToLane(
						music::DegreeToMidi(blueprint_.key, 4, 4), music::RegisterLane::Lead);
					const uint8_t seventh = music::FitNoteToLane(
						music::DegreeToMidi(blueprint_.key, 6, 5), music::RegisterLane::Lead);
					const float gate = static_cast<float>(secPerBeat * 1.45);
					edmSynth_.TriggerSynthNote(root, 0.85f, gate, true, true, false);
					edmSynth_.TriggerSynthNote(fifth, 0.72f, gate, true, true, false);
					edmSynth_.TriggerSynthNote(seventh, 0.66f, gate, true, false, true);
					edmSynth_.TriggerOneShot(SampleCategory::Impact, 0.40f, 3u, 1.15f, 0.38f, 0.18f);
				} else if (tier == 2u) {
					const uint8_t fifth = music::FitNoteToLane(
						music::DegreeToMidi(blueprint_.key, 4, 4), music::RegisterLane::Lead);
					const uint8_t octave = music::FitNoteToLane(
						music::DegreeToMidi(blueprint_.key, 0, 5), music::RegisterLane::Lead);
					const float gate = static_cast<float>(secPerBeat * 0.75);
					edmSynth_.TriggerSynthNote(fifth, 0.72f, gate, true, true, false);
					edmSynth_.TriggerSynthNote(octave, 0.62f, gate, true, true, false);
				}
				break;
			}

			case DjCommandType::UnlockAllBuses:
				manualUnlockAll_ = true;
				for (size_t b = 0u; b < kDjBusCount; ++b) {
					if (!busUnlocked_[b]) {
						busUnlocked_[b] = true;
						busVolume_[b] = kDefaultBusVolume;
					}
				}
				break;

			case DjCommandType::StartNewStage:
				InitSequencerState(cmd.u32Value);
				break;

			case DjCommandType::SetSampleIndex:
				if (cmd.category < static_cast<uint8_t>(SampleCategory::Count)) {
					edmSynth_.SetActiveSampleIndex(
						static_cast<SampleCategory>(cmd.category),
						static_cast<size_t>(cmd.u32Value));
				}
				break;

			case DjCommandType::TriggerNearMissFilterDip:
				edmSynth_.TriggerNearMissFilterDip(cmd.floatValue);
				break;

			case DjCommandType::SetAutoMixTargets:
				autoMixEnabled_ = true;
				manualUnlockAll_ = true;
				busUnlocked_ = { true, true, true, true };
				for (size_t b = 0u; b < kDjBusCount; ++b) {
					autoMixTargetVol_[b] = std::clamp(cmd.busTargets[b], 0.0f, 1.0f);
				}
				autoMixTargetEnergy_ = std::clamp(cmd.floatValue, 0.0f, 1.0f);
				break;

			case DjCommandType::SetAutoMixEnabled:
				autoMixEnabled_ = cmd.flag;
				if (autoMixEnabled_) {
					manualUnlockAll_ = true;
					busUnlocked_ = { true, true, true, true };
					busWeaponOverheated_.fill(false);
					busPeakGauge_.fill(0.0f);
					peakTransitionArmed_.fill(false);
				} else {
					edmSynth_.SetAutoMixState(false, 0.0f);
				}
				break;
			}
		}
	}

	void DjAudioEngine::UpdateBreakdownSubPhase() noexcept {
		const double beatsPerBar = std::max(1.0,
			static_cast<double>(blueprint_.meter.numerator) *
			(4.0 / static_cast<double>(blueprint_.meter.denominator)));
		const float beatFrac = std::clamp(static_cast<float>(barBeatCursor_ / beatsPerBar), 0.0f, 1.0f);

		if (activeSectionKind_ == music::StageSectionKind::BreakdownBonus) {
			if (barMod_ < 34u) {
				breakdownSubPhase_ = BreakdownSubPhase::TensionRiser;
				const float barOffset = static_cast<float>((barMod_ >= 32u) ? (barMod_ - 32u) : 0u);
				breakdownProgress01_ = std::clamp((barOffset + beatFrac) / 2.0f, 0.0f, 1.0f);
			} else if (barMod_ < 40u) {
				breakdownSubPhase_ = BreakdownSubPhase::HeavyDrop;
				const float barOffset = static_cast<float>(barMod_ - 34u);
				breakdownProgress01_ = std::clamp((barOffset + beatFrac) / 6.0f, 0.0f, 1.0f);
			} else {
				breakdownSubPhase_ = BreakdownSubPhase::None;
				breakdownProgress01_ = 0.0f;
			}
		} else if (activeSectionKind_ == music::StageSectionKind::BreakdownFallback) {
			if (barMod_ >= 38u && barMod_ < 40u) {
				breakdownSubPhase_ = BreakdownSubPhase::TensionRiser;
				const float barOffset = static_cast<float>(barMod_ - 38u);
				breakdownProgress01_ = std::clamp((barOffset + beatFrac) / 2.0f, 0.0f, 1.0f);
			} else {
				breakdownSubPhase_ = BreakdownSubPhase::None;
				breakdownProgress01_ = 0.0f;
			}
		} else {
			breakdownSubPhase_ = BreakdownSubPhase::None;
			breakdownProgress01_ = 0.0f;
		}

		const bool isBreakdown = (activeSectionKind_ == music::StageSectionKind::BreakdownBonus ||
								  activeSectionKind_ == music::StageSectionKind::BreakdownFallback);
		edmSynth_.SetBreakdownState(isBreakdown, breakdownMergeActive_, breakdownSubPhase_, breakdownProgress01_);
	}

	void DjAudioEngine::OnSixteenthStepBoundary(uint8_t stepInBar) noexcept {
		const uint8_t step = std::min<uint8_t>(stepInBar, 15u);
		if (step == lastSixteenthInBar_) {
			return;
		}
		lastSixteenthInBar_ = step;

		for (size_t b = 0u; b < kDjBusCount; ++b) {
			if (!busUnlocked_[b]) {
				continue;
			}
			switch (busLoopState_[b]) {
			case BusLoopState::Recording: {
				const uint32_t barOffset = (currentAbsBar_ >= busLoopRecordStartBar_[b])
					? (currentAbsBar_ - busLoopRecordStartBar_[b])
					: 0u;
				if (barOffset < 2u) {
					const uint8_t recIdx = static_cast<uint8_t>(barOffset * 16u + step);
					recordedPerfSteps_[b][recIdx] = busPerfPadHeld_[b];
					busLoopRecStep_[b] = recIdx;
				}
				busAltActive_[b] = busPerfPadHeld_[b];
				break;
			}
			case BusLoopState::Playing: {
				const uint32_t barOffset = (currentAbsBar_ >= busLoopRecordStartBar_[b])
					? ((currentAbsBar_ - busLoopRecordStartBar_[b]) & 1u)
					: (currentAbsBar_ & 1u);
				const uint8_t playIdx = static_cast<uint8_t>(barOffset * 16u + step);
				busLoopPlayStep_[b] = playIdx;
				busAltActive_[b] = recordedPerfSteps_[b][playIdx];
				break;
			}
			case BusLoopState::Idle:
			case BusLoopState::WaitingForBar:
			case BusLoopState::CountIn:
			default:
				busAltActive_[b] = busPerfPadHeld_[b];
				break;
			}
		}
	}

	void DjAudioEngine::HandleBarDownbeat(uint32_t absoluteBar) noexcept {
		const music::TransitionContour* prevContour = activeContour_;
		currentAbsBar_ = absoluteBar;
		const uint8_t totalBars = std::max<uint8_t>(1u, blueprint_.totalBars);
		barMod_ = static_cast<uint8_t>(absoluteBar % static_cast<uint32_t>(totalBars));
		barInPhrase_ = static_cast<uint8_t>(barMod_ % 4u);
		breathCutTriggeredThisBar_ = false;
		lastSixteenthInBar_ = 255u;

		// Advance Count-In Looper state transitions on exact bar downbeats
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			switch (busLoopState_[b]) {
			case BusLoopState::WaitingForBar:
				busLoopState_[b] = BusLoopState::CountIn;
				busLoopRecordStartBar_[b] = absoluteBar + 1u;
				break;
			case BusLoopState::CountIn:
				busLoopState_[b] = BusLoopState::Recording;
				busLoopRecordStartBar_[b] = absoluteBar;
				recordedPerfSteps_[b].fill(false);
				busLoopRecStep_[b] = 0u;
				break;
			case BusLoopState::Recording:
				if (absoluteBar >= busLoopRecordStartBar_[b] + 2u) {
					busLoopState_[b] = BusLoopState::Playing;
					busLoopPlayStep_[b] = 0u;
				}
				break;
			case BusLoopState::Idle:
			case BusLoopState::Playing:
			default:
				break;
			}
		}

		OnSixteenthStepBoundary(0u);

		// Auto-unlock buses cleanly on bar downbeat when reaching their unlockBar
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			if (!busUnlocked_[b] && barMod_ >= blueprint_.mixer.buses[b].unlockBar) {
				busUnlocked_[b] = true;
				busVolume_[b] = kDefaultBusVolume;
			}
		}

		// Reset mid-boss flag when looping cleanly back to Bar 0 after Bar 63
		if (absoluteBar > 0u && barMod_ == 0u) {
			midBossDefeated_ = false;
		}

		const music::StageSectionSpan* sec = blueprint_.FindSectionAtBar(barMod_, midBossDefeated_);
		if (sec != nullptr) {
			activeSectionKind_ = sec->kind;
			breakdownMergeActive_ = sec->unlocksVisualizerMerge;
		} else {
			activeSectionKind_ = music::StageSectionKind::Intro;
			breakdownMergeActive_ = false;
		}

		UpdateBreakdownSubPhase();

		activeContour_ = blueprint_.FindTransitionContourAtBar(barMod_, midBossDefeated_);
		if (activeContour_ != nullptr) {
			edmSynth_.SetTransitionEnvelope(
				activeContour_->targetGainMul,
				activeContour_->reverbSendBoost,
				activeContour_->exitSmoothSeconds);
		} else {
			const float exitSmooth = (prevContour != nullptr)
				? std::max(0.55f, prevContour->exitSmoothSeconds)
				: 0.55f;
			edmSynth_.SetTransitionEnvelope(1.0f, 0.0f, exitSmooth);
		}

		// Phrase boundary (Bar 0 of every 4-bar phrase): land armed Overdrive transitions without capping DJ volume
		bool firedBoundaryImpact = false;
		if (barInPhrase_ == 0u && absoluteBar > 0u) {
			bool anyTransitionLanded = fillActiveThisBar_;
			for (size_t b = 0u; b < kDjBusCount; ++b) {
				if (peakTransitionArmed_[b]) {
					peakTransitionArmed_[b] = false;
					++grooveShiftCount_[b];
					anyTransitionLanded = true;
				}
			}

			if (anyTransitionLanded) {
				edmSynth_.TriggerOneShot(SampleCategory::Impact, 0.96f, 3u, 1.0f, 0.45f, 0.25f);
				firedBoundaryImpact = true;
			}
			fillActiveThisBar_ = false;
			riserTriggeredThisFill_ = false;
			edmSynth_.SetSynthFillSweep(0.0f);
		}

		// Phase 4: Breakdown Bonus & Fallback dramatic riser/drop cues
		if (activeSectionKind_ == music::StageSectionKind::BreakdownBonus) {
			if (barMod_ == 32u) {
				edmSynth_.TriggerOneShot(SampleCategory::Riser, 0.94f, 3u, 1.0f, 0.62f, 0.28f);
			} else if (barMod_ == 34u) {
				edmSynth_.TriggerOneShot(SampleCategory::Impact, 1.10f, 3u, 1.0f, 0.60f, 0.30f);
				edmSynth_.TriggerOneShot(SampleCategory::Cymbal, 0.78f, 1u, 1.0f, 0.55f, 0.25f);
			}
		} else if (activeSectionKind_ == music::StageSectionKind::BreakdownFallback && barMod_ == 38u) {
			edmSynth_.TriggerOneShot(SampleCategory::Riser, 0.90f, 3u, 1.0f, 0.55f, 0.25f);
		} else if (activeSectionKind_ == music::StageSectionKind::PeakDrop && barMod_ == 40u) {
			if (!firedBoundaryImpact) {
				edmSynth_.TriggerOneShot(SampleCategory::Impact, 1.06f, 3u, 1.0f, 0.52f, 0.25f);
			}
			edmSynth_.TriggerOneShot(SampleCategory::Cymbal, 0.72f, 1u, 1.0f, 0.45f, 0.20f);
		}

		// Final bar of 4-bar phrase: activate track-specific quantized fill & riser if armed by Overdrive or Deck Slot 3
		if (barInPhrase_ == 3u) {
			bool anyArmed = fillArmed_;
			uint8_t chosenFillBus = fillTargetBus_;
			if (!fillArmed_) {
				for (size_t b = 0u; b < kDjBusCount; ++b) {
					if (peakTransitionArmed_[b]) {
						anyArmed = true;
						chosenFillBus = static_cast<uint8_t>(b);
						break;
					}
				}
			}
			if (activeSectionKind_ == music::StageSectionKind::BreakdownBonus && barMod_ == 39u) {
				fillActiveThisBar_ = true;
				activeFillBus_ = 1u;
			} else if (anyArmed) {
				fillActiveThisBar_ = true;
				activeFillBus_ = chosenFillBus;
				fillArmed_ = false;
				if (!riserTriggeredThisFill_) {
					riserTriggeredThisFill_ = true;
					edmSynth_.TriggerOneShot(SampleCategory::Riser, 0.85f, 3u, 1.0f, 0.45f, 0.25f);
				}
			} else {
				fillActiveThisBar_ = false;
			}
		} else {
			fillActiveThisBar_ = false;
			riserTriggeredThisFill_ = false;
			edmSynth_.SetSynthFillSweep(0.0f);
		}
	}

	void DjAudioEngine::UpdatePeakAndCooldown(float barsElapsed) noexcept {
		if (autoMixEnabled_) {
			busWeaponOverheated_.fill(false);
			busPeakGauge_.fill(0.0f);
			peakTransitionArmed_.fill(false);
			return;
		}
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			if (!busUnlocked_[b]) {
				continue;
			}

			if (busWeaponOverheated_[b]) {
				// Weapon-only overheat: audio stays 100% under DJ manual fader control;
				// heat drains smoothly over ~2 bars ONLY while volume <= 65%.
				if (busVolume_[b] <= kOverheatCoolThreshold + 1e-5f) {
					busPeakGauge_[b] = std::max(0.0f, busPeakGauge_[b] - barsElapsed / kOverheatCoolBars);
					if (busPeakGauge_[b] <= 0.0f) {
						busPeakGauge_[b] = 0.0f;
						busWeaponOverheated_[b] = false;
						peakTransitionArmed_[b] = false;
					}
				}
				continue;
			}

			if (busVolume_[b] >= kDriveZoneThreshold) {
				// Fills steadily over ~4.5 to 6.0 bars while in Drive Zone
				const float driveNorm = (busVolume_[b] - kDriveZoneThreshold) / (1.0f - kDriveZoneThreshold);
				const float ratePerBar = 0.165f + 0.065f * std::clamp(driveNorm, 0.0f, 1.0f);
				busPeakGauge_[b] = std::min(1.0f, busPeakGauge_[b] + barsElapsed * ratePerBar);
				if (busPeakGauge_[b] >= 1.0f) {
					busPeakGauge_[b] = 1.0f;
					busWeaponOverheated_[b] = true;
					peakTransitionArmed_[b] = true;
					// If already inside bar 3 of phrase before beat 2, trigger riser right away
					if (barInPhrase_ == 3u && !riserTriggeredThisFill_ && barBeatCursor_ < 2.0) {
						fillActiveThisBar_ = true;
						activeFillBus_ = static_cast<uint8_t>(b);
						riserTriggeredThisFill_ = true;
						edmSynth_.TriggerOneShot(SampleCategory::Riser, 0.85f, 3u, 1.0f, 0.45f, 0.25f);
					}
				}
			} else if (busPeakGauge_[b] > 0.0f) {
				const float drainRate = (busVolume_[b] <= kOverheatCoolThreshold + 1e-5f) ? 0.25f : 0.05f;
				busPeakGauge_[b] = std::max(0.0f, busPeakGauge_[b] - barsElapsed * drainRate);
			}
		}
	}

	void DjAudioEngine::TriggerEventsInBeatWindow(float beatStart, float beatEnd, bool inclusiveStart) noexcept {
		const music::StageSectionSpan* sec = blueprint_.FindSectionAtBar(barMod_, midBossDefeated_);
		const bool isBreakdown = (activeSectionKind_ == music::StageSectionKind::BreakdownBonus ||
								  activeSectionKind_ == music::StageSectionKind::BreakdownFallback);
		const double secPerBeat = 60.0 / blueprint_.bpm;

		const auto inWindow = [&](float noteBeat) noexcept -> bool {
			return inclusiveStart ? (noteBeat >= beatStart && noteBeat < beatEnd)
								  : (noteBeat > beatStart && noteBeat < beatEnd);
		};

		const auto busAllowed = [&](size_t b) noexcept -> bool {
			if (!busUnlocked_[b]) {
				return false;
			}
			if (isBreakdown) {
				return (sec != nullptr) ? sec->busActiveMask[b] : false;
			}
			if (manualUnlockAll_) {
				return true;
			}
			return (sec != nullptr) ? sec->busActiveMask[b] : (b == 0u);
		};

		const float grooveAccentShift0 = ((grooveShiftCount_[0] & 1u) != 0u) ? 1.08f : 1.0f;
		const float grooveAccentShift1 = ((grooveShiftCount_[1] & 1u) != 0u) ? 1.10f : 1.0f;
		const int8_t octaveShift2 = ((grooveShiftCount_[2] & 1u) != 0u) ? 12 : 0;
		const int8_t octaveShift3 = ((grooveShiftCount_[3] & 1u) != 0u) ? 12 : 0;

		// Phase 4 & 5: 2-Bar Tension Riser (Bars 32-33 BreakdownBonus, or Bars 38-39 BreakdownFallback)
		if (breakdownSubPhase_ == BreakdownSubPhase::TensionRiser) {
			const bool isSecondRiserBar = (barMod_ == 33u || barMod_ == 39u);
			const float breathStart = (activeContour_ != nullptr &&
									   activeContour_->kind == music::TransitionContourKind::TensionCadenceBreath)
				? activeContour_->breathStartBeat
				: 3.0f;

			// Trigger Phrygian bII / Dominant cadence chord on Beat 1 of Bar 33 / Bar 39
			if (isSecondRiserBar && activeContour_ != nullptr && activeContour_->cadenceChord.count > 0u &&
				busUnlocked_[3] && inWindow(0.0f)) {
				const float gateSec = static_cast<float>(std::max(1.0f, breathStart - 0.15f) * secPerBeat);
				const uint8_t voiceN = std::min<uint8_t>(activeContour_->cadenceChord.count, 3u);
				for (uint8_t c = 0u; c < voiceN; ++c) {
					edmSynth_.TriggerSynthNote(activeContour_->cadenceChord.notes[c],
											   0.64f - 0.06f * static_cast<float>(c),
											   gateSec,
											   c == 0u,
											   false,
											   true);
				}
				++busHitCounter_[3];
			}

			// Fade out riser cleanly right at the breath pocket so Bar 34/40 Beat 1 lands without colliding noise
			if (isSecondRiserBar && !breathCutTriggeredThisBar_ && beatEnd >= breathStart) {
				breathCutTriggeredThisBar_ = true;
				edmSynth_.FadeOutRisers(0.06f);
			}

			// Accelerating 909 snare/clap tension roll (8ths -> 16ths -> 32nd-note sprint + crisp breath pocket)
			if (busUnlocked_[1]) {
				if (!isSecondRiserBar) {
					for (uint8_t step = 0u; step < 8u; ++step) {
						const float beat = static_cast<float>(step) * 0.5f;
						if (!inWindow(beat)) {
							continue;
						}
						const float t = static_cast<float>(step) / 7.0f;
						const float vel = 0.50f + 0.20f * t;
						const float pitch = 0.96f + 0.09f * t;
						edmSynth_.TriggerOneShot(SampleCategory::Snare, vel, 1u, pitch, 0.44f, 0.20f);
						if (step == 2u || step == 6u) {
							edmSynth_.TriggerOneShot(SampleCategory::Clap, vel * 0.82f, 1u, 1.0f, 0.52f, 0.22f);
						}
						++busHitCounter_[1];
					}
				} else {
					for (uint8_t step = 0u; step < 8u; ++step) {
						const float beat = static_cast<float>(step) * 0.25f;
						if (beat >= breathStart || !inWindow(beat)) {
							continue;
						}
						const float t = static_cast<float>(step) / 7.0f;
						const float vel = 0.72f + 0.16f * t;
						const float pitch = 1.05f + 0.09f * t;
						edmSynth_.TriggerOneShot(SampleCategory::Snare, vel, 1u, pitch, 0.46f, 0.22f);
						if ((step & 1u) == 0u) {
							edmSynth_.TriggerOneShot(SampleCategory::Clap, vel * 0.74f, 1u, 1.02f, 0.52f, 0.22f);
						}
						++busHitCounter_[1];
					}
					for (uint8_t step = 0u; step < 4u; ++step) {
						const float beat = 2.0f + static_cast<float>(step) * 0.125f;
						if (beat >= breathStart || !inWindow(beat)) {
							continue;
						}
						const float t = static_cast<float>(step) / 3.0f;
						const float vel = 0.86f + 0.12f * t;
						const float pitch = 1.14f + 0.10f * t;
						edmSynth_.TriggerOneShot(SampleCategory::Snare, vel, 1u, pitch, 0.48f, 0.24f);
						if (step == 0u || step == 2u) {
							edmSynth_.TriggerOneShot(SampleCategory::Clap, vel * 0.84f, 1u, 1.04f, 0.54f, 0.24f);
						}
						++busHitCounter_[1];
					}
				}
			}

			// Lush soaring breakdown pad across the 2-bar riser (decays cleanly into breath pocket)
			if (busUnlocked_[3] && !isSecondRiserBar) {
				const music::BarPattern& pad = blueprint_.breakdownPadPattern;
				for (uint8_t i = 0u; i < pad.count && i < 32u; ++i) {
					const music::ScoredNote& n = pad.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const float vel = static_cast<float>(n.velocity) / 127.0f;
					const float gateSec = static_cast<float>(6.0 * secPerBeat);
					edmSynth_.TriggerSynthNote(n.midiNote, vel, gateSec, true, false, true);
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(std::min(96, static_cast<int>(n.midiNote) + 7)),
											   vel * 0.78f, gateSec, true, false, true);
					++busHitCounter_[3];
				}
			}
			return;
		}

		// Phase 4: 6-Bar Heavy Warehouse Drop during BreakdownBonus (Bars 34-39)
		if (breakdownSubPhase_ == BreakdownSubPhase::HeavyDrop) {
			// Bus 0: Crushing heavy half-time / industrial warehouse kick
			if (busUnlocked_[0]) {
				if (barMod_ <= 35u) {
					// Bars 34-35: Heavy half-time warehouse stomp + saturated sub ghosts
					static constexpr std::array<float, 3> kHalfTimeBeats = { 0.0f, 1.5f, 2.5f };
					static constexpr std::array<float, 3> kHalfTimeVels  = { 1.15f, 1.05f, 1.12f };
					for (size_t k = 0u; k < kHalfTimeBeats.size(); ++k) {
						if (inWindow(kHalfTimeBeats[k])) {
							edmSynth_.TriggerOneShot(SampleCategory::Kick, kHalfTimeVels[k], 0u, 0.96f, 0.0f, 0.0f);
							++busHitCounter_[0];
						}
					}
					if (inWindow(0.75f)) {
						edmSynth_.TriggerOneShot(SampleCategory::Kick, 0.56f, 0u, 0.76f, 0.0f, 0.0f);
					}
					if (inWindow(3.25f)) {
						edmSynth_.TriggerOneShot(SampleCategory::Kick, 0.62f, 0u, 0.76f, 0.0f, 0.0f);
					}
				} else if (barMod_ <= 38u) {
					// Bars 36-38: Pounding industrial 4-on-floor + syncopated double-kicks
					for (uint8_t beatIdx = 0u; beatIdx < 4u; ++beatIdx) {
						const float beat = static_cast<float>(beatIdx);
						if (inWindow(beat)) {
							edmSynth_.TriggerOneShot(SampleCategory::Kick, 1.15f, 0u, 1.0f, 0.0f, 0.0f);
							++busHitCounter_[0];
						}
					}
					if (inWindow(1.5f) || inWindow(3.5f)) {
						edmSynth_.TriggerOneShot(SampleCategory::Kick, 0.98f, 0u, 0.88f, 0.0f, 0.0f);
						++busHitCounter_[0];
					}
				} else {
					// Bar 39: Turnaround kicks on beats 0, 1, 2 before fill into Bar 40
					for (uint8_t beatIdx = 0u; beatIdx < 3u; ++beatIdx) {
						const float beat = static_cast<float>(beatIdx);
						if (inWindow(beat)) {
							edmSynth_.TriggerOneShot(SampleCategory::Kick, 1.12f, 0u, 1.0f, 0.0f, 0.0f);
							++busHitCounter_[0];
						}
					}
				}
			}

			// Bus 1: Massive warehouse clap + driving hats/perc + Bar 39 turnaround fill
			if (busUnlocked_[1]) {
				const music::FourBarPhrase& phrase = busAltActive_[1]
					? blueprint_.hatsPercAltPattern
					: blueprint_.hatsPercPattern;
				const music::BarPattern& pat = phrase.bars[barInPhrase_];
				for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
					const music::ScoredNote& n = pat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const float vel = std::min(1.15f, (static_cast<float>(n.velocity) / 127.0f) * 1.15f);
					if (n.accent) {
						edmSynth_.TriggerOneShot(SampleCategory::HatOpen, vel * 0.88f, 1u, 1.0f, 0.28f, 0.14f);
					} else {
						edmSynth_.TriggerOneShot(SampleCategory::HatClosed, vel * 0.82f, 1u, 1.0f, 0.14f, 0.05f);
					}
					++busHitCounter_[1];
				}

				if (inWindow(2.0f)) {
					edmSynth_.TriggerOneShot(SampleCategory::Clap, 0.98f, 1u, 1.0f, 0.58f, 0.32f);
					edmSynth_.TriggerOneShot(SampleCategory::Snare, 0.82f, 1u, 0.94f, 0.45f, 0.20f);
					++busHitCounter_[1];
				} else if (barMod_ >= 36u && barMod_ <= 38u && (inWindow(1.0f) || inWindow(3.0f))) {
					edmSynth_.TriggerOneShot(SampleCategory::Clap, 0.86f, 1u, 1.02f, 0.48f, 0.24f);
					++busHitCounter_[1];
				}

				if (barMod_ == 39u) {
					// Post-Breakdown Resolution Bridge (Bar 39 beats 2..4): restrained turnaround snare + chord resolution
					static constexpr std::array<float, 5> kBridgeFillBeats = { 2.25f, 2.5f, 2.75f, 3.0f, 3.5f };
					static constexpr std::array<float, 5> kBridgeFillVels  = { 0.56f, 0.64f, 0.72f, 0.80f, 0.88f };
					for (size_t f = 0u; f < kBridgeFillBeats.size(); ++f) {
						if (inWindow(kBridgeFillBeats[f])) {
							edmSynth_.TriggerOneShot(SampleCategory::Snare, kBridgeFillVels[f], 1u,
													 0.98f + 0.03f * static_cast<float>(f), 0.36f, 0.22f);
							++busHitCounter_[1];
						}
					}
				}
			}

			// Bus 2: Heavy saturated Acid/Sub bassline (tapered on Bar 39 beats 3-4 for seamless bridge)
			if (busUnlocked_[2]) {
				const music::BarPattern& pat = blueprint_.bassAcidAltPattern.bars[barInPhrase_];
				for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
					const music::ScoredNote& n = pat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					if (barMod_ == 39u && n.startBeat >= 3.0f) {
						continue;
					}
					const int shifted = std::clamp(static_cast<int>(n.midiNote) + octaveShift2, 24, 72);
					const float vel = std::min(1.10f, (static_cast<float>(n.velocity) / 127.0f) * 1.08f);
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.90);
					edmSynth_.TriggerBassNote(static_cast<uint8_t>(shifted), vel, gateSec, true, n.slide, true);
					++busHitCounter_[2];
				}
			}

			// Bus 3: Wide-open resonant Saw Arp + accented Warehouse Stabs + Bar 39 resolution bridge chord
			if (busUnlocked_[3]) {
				const music::BarPattern& arpPat = blueprint_.leadArpAltPattern.bars[barInPhrase_];
				for (uint8_t i = 0u; i < arpPat.count && i < 32u; ++i) {
					const music::ScoredNote& n = arpPat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					if (barMod_ == 39u && n.startBeat >= 2.0f) {
						continue;
					}
					const int shifted = std::clamp(static_cast<int>(n.midiNote) + octaveShift3, 48, 96);
					const float vel = std::min(1.08f, (static_cast<float>(n.velocity) / 127.0f) * 1.04f);
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.78);
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, n.accent, true, false);
					++busHitCounter_[3];
				}

				if (barMod_ == 39u && activeContour_ != nullptr && activeContour_->cadenceChord.count > 0u &&
					inWindow(2.0f)) {
					const float gateSec = static_cast<float>(1.95 * secPerBeat);
					const uint8_t voiceN = std::min<uint8_t>(activeContour_->cadenceChord.count, 3u);
					for (uint8_t c = 0u; c < voiceN; ++c) {
						edmSynth_.TriggerSynthNote(activeContour_->cadenceChord.notes[c],
												   0.78f - 0.08f * static_cast<float>(c),
												   gateSec,
												   c == 0u,
												   false,
												   true);
					}
					++busHitCounter_[3];
				}

				if (barMod_ < 39u) {
					const music::BarPattern& stabPat = blueprint_.leadStabPattern.bars[barInPhrase_];
					for (uint8_t i = 0u; i < stabPat.count && i < 32u; ++i) {
						const music::ScoredNote& n = stabPat.events[i];
						if (n.isRest || n.velocity == 0u || !n.accent || !inWindow(n.startBeat)) {
							continue;
						}
						const int shifted = std::clamp(static_cast<int>(n.midiNote) + octaveShift3, 48, 96);
						const float vel = (static_cast<float>(n.velocity) / 127.0f) * 0.85f;
						const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.80);
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, true, true, false);
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(std::min(96, shifted + 7)), vel * 0.65f, gateSec, true, true, false);
						++busHitCounter_[3];
					}
				}
			}
			return;
		}

		const bool preBreakdownTaper = (activeContour_ != nullptr &&
										activeContour_->kind == music::TransitionContourKind::PreBreakdownTaper);
		const float taperBeat = preBreakdownTaper ? activeContour_->densityTaperStartBeat : 4.0f;

		// Bus 0: Kick & Rumble (2: Rolling Sub momentary layer, 3: Industrial kick-stutter + snare build)
		if (busAllowed(0u)) {
			if (fillActiveThisBar_ && barInPhrase_ == 3u && activeFillBus_ == 0u && !preBreakdownTaper) {
				static constexpr std::array<float, 11> kKickStutterBeats = {
					0.0f, 1.0f, 1.5f, 2.0f, 2.25f, 2.5f, 2.75f, 3.0f, 3.25f, 3.5f, 3.75f
				};
				static constexpr std::array<float, 11> kKickStutterVels = {
					1.05f, 1.05f, 0.92f, 0.98f, 0.78f, 0.98f, 0.80f, 1.02f, 0.86f, 1.04f, 0.92f
				};
				for (size_t k = 0u; k < kKickStutterBeats.size(); ++k) {
					if (inWindow(kKickStutterBeats[k])) {
						edmSynth_.TriggerOneShot(SampleCategory::Kick, kKickStutterVels[k], 0u,
												 0.96f + 0.015f * static_cast<float>(k), 0.0f, 0.0f);
						++busHitCounter_[0];
					}
				}
				static constexpr std::array<float, 6> kKickFillSnares = { 2.0f, 2.5f, 3.0f, 3.25f, 3.5f, 3.75f };
				static constexpr std::array<float, 6> kKickFillSnareVels = { 0.56f, 0.64f, 0.74f, 0.82f, 0.90f, 0.98f };
				const uint8_t snareBus = busUnlocked_[1] ? 1u : 0u;
				for (size_t s = 0u; s < kKickFillSnares.size(); ++s) {
					if (inWindow(kKickFillSnares[s])) {
						edmSynth_.TriggerOneShot(SampleCategory::Snare, kKickFillSnareVels[s], snareBus,
												 0.96f + 0.03f * static_cast<float>(s), 0.24f, 0.14f);
					}
				}
			} else {
				const music::BarPattern& pat = blueprint_.kickRumblePattern.bars[barInPhrase_];
				for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
					const music::ScoredNote& n = pat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					if (preBreakdownTaper && n.startBeat >= 2.75f) {
						continue;
					}
					if (n.accent) {
						const float vel = std::min(1.1f, (static_cast<float>(n.velocity) / 127.0f) * grooveAccentShift0);
						edmSynth_.TriggerOneShot(SampleCategory::Kick, vel, 0u, 1.0f, 0.0f, 0.0f);
						++busHitCounter_[0];
					} else if (busAltActive_[0]) {
						// Rolling Sub performance layer alternating cleanly with 4-on-floor kick
						const float vel = std::min(0.62f, (static_cast<float>(n.velocity) / 127.0f) * 0.68f);
						edmSynth_.TriggerOneShot(SampleCategory::Kick, vel, 0u, 0.78f, 0.0f, 0.0f);
						++busHitCounter_[0];
					}
				}
			}
		}

		// Bus 1: Hats & Perc (2: Open-Hat Lift + Offbeat 16th Ride/Shaker Accent, 3: 32nd-note hi-hat + clap snare-rush)
		if (busAllowed(1u)) {
			const bool isBus1Fill = (fillActiveThisBar_ && barInPhrase_ == 3u && activeFillBus_ == 1u && !preBreakdownTaper);
			const music::FourBarPhrase& phrase = busAltActive_[1]
				? blueprint_.hatsPercAltPattern
				: blueprint_.hatsPercPattern;
			const music::BarPattern& pat = phrase.bars[barInPhrase_];
			for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
				const music::ScoredNote& n = pat.events[i];
				if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
					continue;
				}
				if (preBreakdownTaper && n.startBeat >= taperBeat) {
					continue;
				}
				if (isBus1Fill && n.startBeat >= 2.0f) {
					continue;
				}
				const float vel = std::min(1.1f, (static_cast<float>(n.velocity) / 127.0f) * grooveAccentShift1);
				if (n.accent) {
					const float openPitch = busAltActive_[1] ? 1.04f : 1.0f;
					const float openVel = busAltActive_[1] ? vel * 0.86f : vel * 0.78f;
					edmSynth_.TriggerOneShot(SampleCategory::HatOpen, openVel, 1u, openPitch,
											 busAltActive_[1] ? 0.22f : 0.16f,
											 busAltActive_[1] ? 0.12f : 0.04f);
				} else if (busAltActive_[1]) {
					// Clean crisp offbeat 16th ride/shaker accent (zero harsh perc clank)
					edmSynth_.TriggerOneShot(SampleCategory::HatClosed, vel * 0.64f, 1u, 1.14f, 0.10f, 0.08f);
					if (n.velocity >= 76u) {
						edmSynth_.TriggerOneShot(SampleCategory::Cymbal, vel * 0.22f, 1u, 1.28f, 0.16f, 0.10f);
					}
				} else {
					edmSynth_.TriggerOneShot(SampleCategory::HatClosed, vel * 0.72f, 1u, 1.0f, 0.06f, 0.0f);
				}
				++busHitCounter_[1];
			}

			// Warehouse Clap on Beats 2 and 4 (1.0f and 3.0f) when out of Intro/Outro or perf pad active
			const bool enableClap = (activeSectionKind_ != music::StageSectionKind::Intro &&
									 activeSectionKind_ != music::StageSectionKind::Outro) ||
									busAltActive_[1];
			if (enableClap && !isBus1Fill) {
				if (inWindow(1.0f) || (!preBreakdownTaper && inWindow(3.0f))) {
					edmSynth_.TriggerOneShot(SampleCategory::Clap, 0.82f, 1u, 1.0f, 0.34f, 0.22f);
					++busHitCounter_[1];
				}
			}

			if (preBreakdownTaper) {
				// Restrained pre-breakdown turnaround fill leading cleanly into Bar 32
				static constexpr std::array<float, 3> kPreFillBeats = { 2.5f, 3.0f, 3.5f };
				static constexpr std::array<float, 3> kPreFillVels  = { 0.56f, 0.66f, 0.76f };
				for (size_t f = 0u; f < kPreFillBeats.size(); ++f) {
					if (inWindow(kPreFillBeats[f])) {
						edmSynth_.TriggerOneShot(SampleCategory::Snare, kPreFillVels[f], 1u,
												 0.96f + 0.03f * static_cast<float>(f), 0.34f, 0.20f);
						++busHitCounter_[1];
					}
				}
			} else if (isBus1Fill) {
				// Bus 1 Track Fill: Tight accelerating 32nd-note hi-hat + clap snare-rush turnaround
				for (uint8_t s = 0u; s < 16u; ++s) {
					const float beat = 2.0f + static_cast<float>(s) * 0.125f;
					if (!inWindow(beat)) {
						continue;
					}
					const float frac = static_cast<float>(s) / 15.0f;
					edmSynth_.TriggerOneShot(SampleCategory::HatClosed, 0.52f + 0.36f * frac, 1u,
											 1.02f + 0.18f * frac, 0.16f, 0.10f);
					if ((s % 2u) == 0u || s >= 10u) {
						edmSynth_.TriggerOneShot(SampleCategory::Snare, 0.48f + 0.44f * frac, 1u,
												 0.98f + 0.12f * frac, 0.26f, 0.16f);
					}
					if (s == 0u || s == 8u || s == 12u || s == 14u) {
						edmSynth_.TriggerOneShot(SampleCategory::Clap, 0.72f + 0.24f * frac, 1u, 1.04f, 0.38f, 0.24f);
					}
					++busHitCounter_[1];
				}
			}
		}

		// Bus 2: Acid / Rolling Sub Bass (2: Octave-Jump / Acid Slide Accent bursts, 3: Deep resonant bass pitch-dive & sub-drop)
		if (busAllowed(2u)) {
			const bool isBus2Fill = (fillActiveThisBar_ && barInPhrase_ == 3u && activeFillBus_ == 2u && !preBreakdownTaper);
			if (isBus2Fill) {
				const music::BarPattern& basePat = blueprint_.bassMainPattern.bars[barInPhrase_];
				const uint8_t baseRoot = (basePat.count > 0u) ? basePat.events[0].midiNote : 38u;
				const uint8_t highRoot = static_cast<uint8_t>(std::clamp(static_cast<int>(baseRoot) + 12, 36, 72));
				const uint8_t subRoot = static_cast<uint8_t>(std::clamp(static_cast<int>(baseRoot) - 12, 24, 48));

				for (uint8_t s = 0u; s < 4u; ++s) {
					const float beat = static_cast<float>(s) * 0.5f;
					if (inWindow(beat)) {
						edmSynth_.TriggerBassNote(highRoot, 0.92f, static_cast<float>(0.40 * secPerBeat), true, s > 0u, true);
						++busHitCounter_[2];
					}
				}
				if (inWindow(2.0f)) {
					edmSynth_.TriggerBassPitchDive(highRoot, subRoot, 1.06f, static_cast<float>(1.65 * secPerBeat));
					++busHitCounter_[2];
				}
				if (inWindow(3.5f)) {
					edmSynth_.TriggerBassNote(subRoot, 1.08f, static_cast<float>(0.48 * secPerBeat), true, false, true);
					++busHitCounter_[2];
				}
			} else {
				const bool perfPad = busAltActive_[2];
				const bool acidTone = perfPad || busFilterLatched_[2];
				const music::FourBarPhrase& phrase = perfPad
					? blueprint_.bassAcidAltPattern
					: blueprint_.bassMainPattern;
				const music::BarPattern& pat = phrase.bars[barInPhrase_];
				for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
					const music::ScoredNote& n = pat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					if (preBreakdownTaper && n.startBeat >= taperBeat) {
						continue;
					}
					const int octJump = perfPad ? ((n.accent || n.slide) ? 12 : 0) : 0;
					const int shifted = std::clamp(static_cast<int>(n.midiNote) + octJump + (perfPad ? octaveShift2 : 0), 24, 76);
					const float vel = std::min(1.12f, (static_cast<float>(n.velocity) / 127.0f) * (perfPad ? 1.06f : 1.0f));
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.88);
					const bool doSlide = perfPad ? (n.slide || ((i & 1u) != 0u)) : n.slide;
					edmSynth_.TriggerBassNote(static_cast<uint8_t>(shifted), vel, gateSec, n.accent || perfPad, doSlide, acidTone);
					++busHitCounter_[2];
				}
			}
		}

		// Bus 3: Warehouse Synth (Base: Warm Hypnotic Filtered Pluck/Arp, 2: Octave-up Dark Warehouse Chord Accent / Arp Lift, 3: Ascending resonant arp climax cascade)
		if (busAllowed(3u)) {
			const bool isBus3Fill = (fillActiveThisBar_ && barInPhrase_ == 3u && activeFillBus_ == 3u && !preBreakdownTaper);
			if (preBreakdownTaper) {
				if (activeContour_->cadenceChord.count > 0u && inWindow(2.0f)) {
					const float gateSec = static_cast<float>(2.4 * secPerBeat);
					const uint8_t voiceN = std::min<uint8_t>(activeContour_->cadenceChord.count, 3u);
					for (uint8_t c = 0u; c < voiceN; ++c) {
						edmSynth_.TriggerSynthNote(activeContour_->cadenceChord.notes[c],
												   0.74f - 0.08f * static_cast<float>(c),
												   gateSec,
												   c == 0u,
												   false,
												   true);
					}
					++busHitCounter_[3];
				}
			} else if (isBreakdown) {
				const music::BarPattern& pad = blueprint_.breakdownPadPattern;
				for (uint8_t i = 0u; i < pad.count && i < 32u; ++i) {
					const music::ScoredNote& n = pad.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const float vel = static_cast<float>(n.velocity) / 127.0f;
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.95);
					edmSynth_.TriggerSynthNote(n.midiNote, vel, gateSec, false, false, true);
					// Lush dark minor-third/fifth pad voicing
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(n.midiNote + 7u), vel * 0.72f, gateSec, false, false, true);
					++busHitCounter_[3];
				}
			}

			if (isBus3Fill) {
				const music::Chord& ch = blueprint_.mainProgression[barInPhrase_];
				const uint8_t chordSize = std::max<uint8_t>(1u, ch.count);
				for (uint8_t step = 0u; step < 16u; ++step) {
					const float beat = static_cast<float>(step) * 0.25f;
					if (!inWindow(beat)) {
						continue;
					}
					const float frac = static_cast<float>(step) / 15.0f;
					edmSynth_.SetSynthFillSweep(frac);
					const uint8_t baseNote = ch.notes[step % chordSize];
					const int climbSemitones = (step / chordSize) * 12;
					const int shifted = std::clamp(static_cast<int>(baseNote) + climbSemitones, 52, 96);
					const float vel = 0.68f + 0.40f * frac;
					const float gateSec = static_cast<float>(0.22 * secPerBeat);
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, step >= 8u, true, false);
					if (step >= 12u) {
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(std::min(96, shifted + 7)), vel * 0.72f, gateSec, true, true, false);
					}
					++busHitCounter_[3];
				}
			} else if (!isBreakdown || busAltActive_[3]) {
				edmSynth_.SetSynthFillSweep(0.0f);
				const bool perfLift = busAltActive_[3];
				const music::FourBarPhrase& phrase = perfLift
					? blueprint_.leadArpAltPattern
					: blueprint_.leadStabPattern;
				const music::BarPattern& pat = phrase.bars[barInPhrase_];
				for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
					const music::ScoredNote& n = pat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const int liftSemis = perfLift ? (n.accent ? 12 : 0) : 0;
					const int shifted = std::clamp(static_cast<int>(n.midiNote) + liftSemis + octaveShift3, 48, 96);
					const float vel = (static_cast<float>(n.velocity) / 127.0f) * (isBreakdown ? 0.65f : 1.0f);
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * (perfLift ? 0.72 : 0.78));
					// Base track uses warm hypnotic filtered arp/pluck (isArp=true, isPad=false)
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, n.accent, true, false);
					if (perfLift && n.accent) {
						// Punchy dark warehouse chord accent burst
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(std::min(96, shifted + 7)), vel * 0.72f, gateSec, true, true, false);
					}
					++busHitCounter_[3];
				}
			}
		}
	}

	void DjAudioEngine::RenderChunk(float* outInterleavedStereo, uint32_t frameCount) noexcept {
		if (outInterleavedStereo == nullptr || frameCount == 0u) {
			return;
		}

		ProcessCommands();

		if (!playing_) {
			std::fill(outInterleavedStereo, outInterleavedStereo + static_cast<size_t>(frameCount) * 2u, 0.0f);
			PublishTelemetry(0.0f, frameCount);
			return;
		}

		const double beatsPerBar = static_cast<double>(blueprint_.meter.numerator) *
								   (4.0 / static_cast<double>(blueprint_.meter.denominator));
		const double beatsPerFrame = blueprint_.bpm / (60.0 * static_cast<double>(kSampleRate));

		uint32_t framesRendered = 0u;
		while (framesRendered < frameCount) {
			const uint32_t subFrames = std::min<uint32_t>(kSubBlockFrames, frameCount - framesRendered);

			std::array<music::StepEvent, 16> stepEvents{};
			const size_t stepCount = clock_.Advance(subFrames, stepEvents);

			// Check if a bar downbeat occurred inside this sub-block
			uint32_t barSplitFrame = subFrames;
			uint32_t nextBarNumber = currentAbsBar_;
			bool hasBarBoundary = false;
			for (size_t s = 0u; s < stepCount; ++s) {
				if (stepEvents[s].stepInBar == 0u && stepEvents[s].bar > currentAbsBar_) {
					barSplitFrame = std::min(subFrames, stepEvents[s].frameOffset);
					nextBarNumber = stepEvents[s].bar;
					hasBarBoundary = true;
					break;
				}
			}

			const auto processSubSlice = [&](uint32_t sliceFrames, float* sliceOut) noexcept {
				if (sliceFrames == 0u) {
					return;
				}
				const double prevBeat = barBeatCursor_;
				const double nextBeat = std::min(beatsPerBar, prevBeat + static_cast<double>(sliceFrames) * beatsPerFrame);
				const uint8_t stepInBar = static_cast<uint8_t>(std::clamp(static_cast<int>(prevBeat * 4.0 + 1e-6), 0, 15));
				OnSixteenthStepBoundary(stepInBar);

				TriggerEventsInBeatWindow(static_cast<float>(prevBeat), static_cast<float>(nextBeat), prevBeat <= 1e-6);
				barBeatCursor_ = nextBeat;

				const float barsElapsed = static_cast<float>((static_cast<double>(sliceFrames) * beatsPerFrame) / beatsPerBar);
				UpdatePeakAndCooldown(barsElapsed);
				UpdateBreakdownSubPhase();

				if (autoMixEnabled_) {
					const float sliceSec = static_cast<float>(sliceFrames) / static_cast<float>(kSampleRate);
					const float mixAlpha = 1.0f - std::exp(-sliceSec / 0.45f);
					for (size_t b = 0u; b < kDjBusCount; ++b) {
						busVolume_[b] += (autoMixTargetVol_[b] - busVolume_[b]) * mixAlpha;
					}
					autoMixEnergySmooth_ += (autoMixTargetEnergy_ - autoMixEnergySmooth_) * mixAlpha;
				}

				edmSynth_.SetAutoMixState(autoMixEnabled_, autoMixEnergySmooth_);
				edmSynth_.SetBusFilterLatched(busFilterLatched_);
				edmSynth_.SetBusStates(busVolume_, busUnlocked_, busWeaponOverheated_, busAltActive_, activeBus_);
				edmSynth_.ProcessStereo(sliceOut, sliceFrames);
			};

			if (!hasBarBoundary) {
				processSubSlice(subFrames, outInterleavedStereo + static_cast<size_t>(framesRendered) * 2u);
			} else {
				// Pre-boundary slice in old bar
				processSubSlice(barSplitFrame, outInterleavedStereo + static_cast<size_t>(framesRendered) * 2u);

				// Bar downbeat transition
				barBeatCursor_ = 0.0;
				HandleBarDownbeat(nextBarNumber);

				// Post-boundary slice in new bar
				const uint32_t remFrames = subFrames - barSplitFrame;
				if (remFrames > 0u) {
					processSubSlice(remFrames, outInterleavedStereo + static_cast<size_t>(framesRendered + barSplitFrame) * 2u);
				}
			}

			framesRendered += subFrames;
		}

		// Accumulate telemetry waveform, RMS, and 3-band energy
		double sumSq = 0.0;
		for (uint32_t i = 0u; i < frameCount; ++i) {
			const float l = outInterleavedStereo[i * 2u];
			const float r = outInterleavedStereo[i * 2u + 1u];
			const float mono = 0.5f * (l + r);
			sumSq += static_cast<double>(mono * mono);

			waveformRing_[waveformWritePos_] = mono;
			waveformWritePos_ = (waveformWritePos_ + 1u) & 255u;

			bassLpfState_ += (mono - bassLpfState_) * 0.021144f; // ~150 Hz
			midLpfState_ += (mono - midLpfState_) * 0.28f;      // ~2.4 kHz
		}

		PublishTelemetry(static_cast<float>(sumSq), frameCount);
	}

	void DjAudioEngine::PublishTelemetry(float blockSumSq, uint32_t frameCount) noexcept {
		const float rms = (frameCount > 0u)
			? std::min(1.0f, std::sqrt(blockSumSq / static_cast<float>(frameCount)) * kEnergyGain)
			: 0.0f;

		// Unwrap ring buffer chronologically into FFT input
		std::array<float, 256> orderedWave{};
		for (size_t i = 0u; i < 256u; ++i) {
			orderedWave[i] = waveformRing_[(waveformWritePos_ + i) & 255u];
		}

		std::array<float, kFftBins> mags{};
		std::array<float, kSpectrumBands> bands{};
		fft_.ComputeMagnitudes(orderedWave, mags);
		fft_.ComputeLogSpectrumBands(mags, static_cast<float>(kSampleRate), bands);

		float bassAcc = 0.0f;
		float midAcc = 0.0f;
		float highAcc = 0.0f;
		for (size_t b = 0u; b < kSpectrumBands; ++b) {
			const float rate = (bands[b] > smoothedSpectrum_[b]) ? 0.65f : 0.22f;
			smoothedSpectrum_[b] += (bands[b] - smoothedSpectrum_[b]) * rate;
			if (b < 6u) {
				bassAcc += smoothedSpectrum_[b];
			} else if (b < 20u) {
				midAcc += smoothedSpectrum_[b];
			} else {
				highAcc += smoothedSpectrum_[b];
			}
		}

		const float bassAvg = std::clamp(bassAcc / 6.0f, 0.0f, 1.0f);
		const float midAvg = std::clamp(midAcc / 14.0f, 0.0f, 1.0f);
		const float highAvg = std::clamp(highAcc / 12.0f, 0.0f, 1.0f);

		smoothedRms_ += (rms - smoothedRms_) * 0.45f;
		smoothedBass_ += (bassAvg - smoothedBass_) * 0.48f;
		smoothedMid_ += (midAvg - smoothedMid_) * 0.45f;
		smoothedHigh_ += (highAvg - smoothedHigh_) * 0.45f;

		DjTelemetry t{};
		t.rmsEnergy = playing_ ? smoothedRms_ : 0.0f;
		t.bassEnergy = playing_ ? smoothedBass_ : 0.0f;
		t.midEnergy = playing_ ? smoothedMid_ : 0.0f;
		t.highEnergy = playing_ ? smoothedHigh_ : 0.0f;
		t.kickPulse = playing_ ? edmSynth_.KickPulse() : 0.0f;
		t.beatPhase = static_cast<float>(clock_.BeatPhase());
		t.sixteenthPhase = static_cast<float>(clock_.SixteenthPhase());

		const double beatsPerBar = std::max(1.0,
			static_cast<double>(blueprint_.meter.numerator) *
			(4.0 / static_cast<double>(blueprint_.meter.denominator)));

		t.currentBar = static_cast<uint32_t>(barMod_);
		t.absoluteBar = currentAbsBar_;
		t.barProgress01 = std::clamp(static_cast<float>(barBeatCursor_ / beatsPerBar), 0.0f, 1.0f);
		t.barInPhrase = barInPhrase_;
		t.totalBars = blueprint_.totalBars;
		t.bpm = blueprint_.bpm;

		t.sectionKind = static_cast<uint8_t>(activeSectionKind_);
		t.breakdownSubPhase = breakdownSubPhase_;
		t.breakdownProgress01 = breakdownProgress01_;
		t.breakdownMergeActive = breakdownMergeActive_;
		t.liveFilterActive = busFilterLatched_[activeBus_];
		t.fillArmed = fillArmed_ || fillActiveThisBar_;
		t.fillTargetBus = fillActiveThisBar_ ? activeFillBus_ : fillTargetBus_;
		t.midBossDefeated = midBossDefeated_;
		t.playing = playing_;
		t.activeBus = activeBus_;
		t.stageSeed = blueprint_.seed;
		t.keyRoot = static_cast<uint8_t>(blueprint_.key.root);
		t.keyScale = static_cast<uint8_t>(blueprint_.key.scale);
		t.nearMissDipEnv = edmSynth_.NearMissDipEnv();
		t.autoMixEnabled = autoMixEnabled_;

		const BusLoopState activeLState = busLoopState_[activeBus_];
		t.activeLoopCountInBeat = (activeLState == BusLoopState::CountIn)
			? static_cast<uint8_t>(std::clamp(static_cast<int>(barBeatCursor_) + 1, 1, 4))
			: 0u;
		if (activeLState == BusLoopState::Recording) {
			const float barOff = static_cast<float>(
				(currentAbsBar_ >= busLoopRecordStartBar_[activeBus_])
					? (currentAbsBar_ - busLoopRecordStartBar_[activeBus_])
					: 0u);
			t.activeLoopRecProgress01 = std::clamp((barOff + t.barProgress01) * 0.5f, 0.0f, 1.0f);
		} else {
			t.activeLoopRecProgress01 = 0.0f;
		}
		t.activeLoopRecordStartBar = busLoopRecordStartBar_[activeBus_];
		t.activeLoopRecordEndBar = busLoopRecordStartBar_[activeBus_] + 2u;

		t.busVolume = busVolume_;
		t.busPeakGauge = busPeakGauge_;
		t.busUnlocked = busUnlocked_;
		t.busCoolingDown = busWeaponOverheated_;
		t.busWeaponOverheated = busWeaponOverheated_;
		t.busFilterLatched = busFilterLatched_;
		t.busAltActive = busAltActive_;
		t.busLoopState = busLoopState_;
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			t.busLoopLocked[b] = (busLoopState_[b] == BusLoopState::Playing);
		}
		t.busHitCounter = busHitCounter_;
		t.waveform = orderedWave;
		t.spectrum = smoothedSpectrum_;

		telemetryBuffer_.Publish(t);
	}

} // namespace audio
