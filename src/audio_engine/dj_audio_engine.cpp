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
		liveFilterHeld_ = false;
		fillArmed_ = false;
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
		busCoolingDown_.fill(false);
		cooldownBarsRemaining_.fill(0u);
		peakTransitionArmed_.fill(false);
		busAltActive_.fill(false);
		busLoopLocked_.fill(false);
		for (auto& h : beatHistory_) h.fill(false);
		for (auto& p : lockedPattern_) p.fill(false);
		lastQuarterSlot_ = 255u;
		breathCutTriggeredThisBar_ = false;
		activeContour_ = nullptr;
		busHitCounter_.fill(0u);
		grooveShiftCount_.fill(0u);

		edmSynth_.Reset();
		edmSynth_.SetBpm(blueprint_.bpm);
		edmSynth_.SetBusStates(busVolume_, busUnlocked_, busCoolingDown_, busAltActive_, activeBus_);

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

	void DjAudioEngine::SetLiveFilterHeld(bool held) noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::SetLiveFilterHeld;
		cmd.flag = held;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::ToggleActiveBusMutator() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::ToggleActiveBusMutator;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::ToggleActiveBusLoopLock() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::ToggleActiveBusLoopLock;
		commandQueue_.Push(cmd);
	}

	void DjAudioEngine::ArmQuantizedFill() noexcept {
		DjCommand cmd{};
		cmd.type = DjCommandType::ArmQuantizedFill;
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

			case DjCommandType::SetActiveBus:
				activeBus_ = std::min<uint8_t>(cmd.busIdx, static_cast<uint8_t>(kDjBusCount - 1u));
				break;

			case DjCommandType::SetBusVolume: {
				const uint8_t b = std::min<uint8_t>(cmd.busIdx, static_cast<uint8_t>(kDjBusCount - 1u));
				if (busUnlocked_[b]) {
					const float cap = busCoolingDown_[b] ? kDriveZoneThreshold : 1.0f;
					busVolume_[b] = std::clamp(cmd.floatValue, 0.0f, cap);
				}
				break;
			}

			case DjCommandType::NudgeActiveBusVolume: {
				const uint8_t b = activeBus_;
				if (busUnlocked_[b]) {
					const float cap = busCoolingDown_[b] ? kDriveZoneThreshold : 1.0f;
					busVolume_[b] = std::clamp(busVolume_[b] + cmd.floatValue, 0.0f, cap);
				}
				break;
			}

			case DjCommandType::SetLiveFilterHeld:
				liveFilterHeld_ = cmd.flag;
				edmSynth_.SetLiveFilterHeld(liveFilterHeld_);
				break;

			case DjCommandType::ToggleActiveBusMutator:
				if (busUnlocked_[activeBus_]) {
					busLoopLocked_[activeBus_] = false;
					busAltActive_[activeBus_] = !busAltActive_[activeBus_];
					const uint8_t beatInBar = static_cast<uint8_t>(std::clamp(static_cast<int>(barBeatCursor_), 0, 3));
					const uint8_t slot8 = static_cast<uint8_t>(((currentAbsBar_ & 1u) * 4u) + beatInBar);
					beatHistory_[activeBus_][slot8] = busAltActive_[activeBus_];
				}
				break;

			case DjCommandType::ToggleActiveBusLoopLock:
				if (busUnlocked_[activeBus_]) {
					if (busLoopLocked_[activeBus_]) {
						busLoopLocked_[activeBus_] = false;
					} else {
						const auto& hist = beatHistory_[activeBus_];
						bool hasVariation = false;
						for (size_t s = 1u; s < kLoopSlotsPerBus; ++s) {
							if (hist[s] != hist[0]) {
								hasVariation = true;
								break;
							}
						}
						if (hasVariation) {
							lockedPattern_[activeBus_] = hist;
						} else {
							const bool base = busAltActive_[activeBus_];
							lockedPattern_[activeBus_] = {
								base, base, !base, !base,
								base, base, !base, !base
							};
						}
						busLoopLocked_[activeBus_] = true;
						const uint8_t beatInBar = static_cast<uint8_t>(std::clamp(static_cast<int>(barBeatCursor_), 0, 3));
						const uint8_t slot8 = static_cast<uint8_t>(((currentAbsBar_ & 1u) * 4u) + beatInBar);
						busAltActive_[activeBus_] = lockedPattern_[activeBus_][slot8];
					}
				}
				break;

			case DjCommandType::ArmQuantizedFill:
				fillArmed_ = true;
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

	void DjAudioEngine::OnQuarterBeatBoundary(uint8_t slot8) noexcept {
		const uint8_t slot = static_cast<uint8_t>(slot8 % kLoopSlotsPerBus);
		if (slot == lastQuarterSlot_) {
			return;
		}
		lastQuarterSlot_ = slot;
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			if (!busUnlocked_[b]) {
				continue;
			}
			if (busLoopLocked_[b]) {
				busAltActive_[b] = lockedPattern_[b][slot];
			} else {
				beatHistory_[b][slot] = busAltActive_[b];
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

		OnQuarterBeatBoundary(static_cast<uint8_t>((absoluteBar & 1u) * 4u));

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

		// Decrement active 4-bar Cool-Off counters on every bar downbeat
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			if (busCoolingDown_[b]) {
				if (cooldownBarsRemaining_[b] > 0u) {
					--cooldownBarsRemaining_[b];
				}
				if (cooldownBarsRemaining_[b] == 0u) {
					busCoolingDown_[b] = false;
					busVolume_[b] = kDefaultBusVolume;
				} else {
					const float t = static_cast<float>(4u - cooldownBarsRemaining_[b]) / 4.0f;
					busVolume_[b] = std::min(busVolume_[b],
											 kDriveZoneThreshold - (kDriveZoneThreshold - kDefaultBusVolume) * t);
				}
			}
		}

		// Phrase boundary (Bar 0 of every 4-bar phrase): land armed Overdrive transitions + start 4-bar Cool-Off
		bool firedBoundaryImpact = false;
		if (barInPhrase_ == 0u && absoluteBar > 0u) {
			bool anyTransitionLanded = fillActiveThisBar_;
			for (size_t b = 0u; b < kDjBusCount; ++b) {
				if (peakTransitionArmed_[b]) {
					peakTransitionArmed_[b] = false;
					busPeakGauge_[b] = 0.0f;
					busCoolingDown_[b] = true;
					cooldownBarsRemaining_[b] = 4u;
					busVolume_[b] = std::min(busVolume_[b], kDriveZoneThreshold);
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

		// Final bar of 4-bar phrase: activate quantized fill & riser if armed by Overdrive or Deck Slot 3
		if (barInPhrase_ == 3u) {
			bool anyArmed = fillArmed_;
			for (size_t b = 0u; b < kDjBusCount; ++b) {
				if (peakTransitionArmed_[b]) {
					anyArmed = true;
				}
			}
			if (activeSectionKind_ == music::StageSectionKind::BreakdownBonus && barMod_ == 39u) {
				fillActiveThisBar_ = true;
			} else if (anyArmed) {
				fillActiveThisBar_ = true;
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
		}
	}

	void DjAudioEngine::UpdatePeakAndCooldown(float barsElapsed) noexcept {
		for (size_t b = 0u; b < kDjBusCount; ++b) {
			if (!busUnlocked_[b]) {
				continue;
			}

			if (busCoolingDown_[b]) {
				busVolume_[b] = std::min(busVolume_[b], kDriveZoneThreshold);
				const float target = kDefaultBusVolume;
				busVolume_[b] += (target - busVolume_[b]) * std::min(1.0f, barsElapsed * 0.65f);
				continue;
			}

			if (peakTransitionArmed_[b]) {
				busPeakGauge_[b] = 1.0f;
				continue;
			}

			if (busVolume_[b] >= kDriveZoneThreshold) {
				// Fills steadily over ~4.5 to 6.0 bars while in Drive Zone
				const float driveNorm = (busVolume_[b] - kDriveZoneThreshold) / (1.0f - kDriveZoneThreshold);
				const float ratePerBar = 0.165f + 0.065f * std::clamp(driveNorm, 0.0f, 1.0f);
				busPeakGauge_[b] = std::min(1.0f, busPeakGauge_[b] + barsElapsed * ratePerBar);
				if (busPeakGauge_[b] >= 1.0f) {
					peakTransitionArmed_[b] = true;
					// If already inside bar 3 of phrase before beat 2, trigger riser right away
					if (barInPhrase_ == 3u && !riserTriggeredThisFill_ && barBeatCursor_ < 2.0) {
						fillActiveThisBar_ = true;
						riserTriggeredThisFill_ = true;
						edmSynth_.TriggerOneShot(SampleCategory::Riser, 0.85f, 3u, 1.0f, 0.45f, 0.25f);
					}
				}
			} else if (busPeakGauge_[b] > 0.0f) {
				busPeakGauge_[b] = std::max(0.0f, busPeakGauge_[b] - barsElapsed * 0.05f);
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
						const float vel = (static_cast<float>(n.velocity) / 127.0f) * 0.92f;
						const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.85);
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, true, false, false);
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(std::min(96, shifted + 7)), vel * 0.75f, gateSec, true, false, false);
						++busHitCounter_[3];
					}
				}
			}
			return;
		}

		const bool preBreakdownTaper = (activeContour_ != nullptr &&
										activeContour_->kind == music::TransitionContourKind::PreBreakdownTaper);
		const float taperBeat = preBreakdownTaper ? activeContour_->densityTaperStartBeat : 4.0f;

		// Bus 0: Kick & Rumble
		if (busAllowed(0u)) {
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
					// RumbleSub alt mode adds subtle low ghost thump on off-steps
					const float vel = (static_cast<float>(n.velocity) / 127.0f) * 0.36f;
					edmSynth_.TriggerOneShot(SampleCategory::Kick, vel, 0u, 0.78f, 0.0f, 0.0f);
					++busHitCounter_[0];
				}
			}
		}

		// Bus 1: Hats & Perc (+ backbeat Clap & Fill snare rolls)
		if (busAllowed(1u)) {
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
				const float vel = std::min(1.1f, (static_cast<float>(n.velocity) / 127.0f) * grooveAccentShift1);
				if (n.accent) {
					if (busAltActive_[1] && n.midiNote < 78u) {
						edmSynth_.TriggerOneShot(SampleCategory::Perc, vel * 0.85f, 1u, 1.0f, 0.14f, 0.08f);
					} else {
						edmSynth_.TriggerOneShot(SampleCategory::HatOpen, vel * 0.78f, 1u, 1.0f, 0.16f, 0.04f);
					}
				} else {
					edmSynth_.TriggerOneShot(SampleCategory::HatClosed, vel * 0.72f, 1u, 1.0f, 0.06f, 0.0f);
				}
				++busHitCounter_[1];
			}

			// Warehouse Clap on Beats 2 and 4 (1.0f and 3.0f) when out of Intro/Outro or alt active
			const bool enableClap = (activeSectionKind_ != music::StageSectionKind::Intro &&
									 activeSectionKind_ != music::StageSectionKind::Outro) ||
									busAltActive_[1];
			if (enableClap) {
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
			} else if (fillActiveThisBar_ && barInPhrase_ == 3u) {
				// Quantized Bar-4 transition fill snare/perc roll on Bus 1
				const music::BarPattern& fill = blueprint_.bar4TransitionFill;
				for (uint8_t i = 0u; i < fill.count && i < 32u; ++i) {
					const music::ScoredNote& n = fill.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const float vel = (static_cast<float>(n.velocity) / 127.0f) * 0.88f;
					edmSynth_.TriggerOneShot(SampleCategory::Snare, vel, 1u, 0.96f + 0.02f * static_cast<float>(i % 4u), 0.28f, 0.18f);
					++busHitCounter_[1];
				}
			}
		}

		// Bus 2: Acid / Rolling Sub Bass
		if (busAllowed(2u)) {
			const bool acidMode = busAltActive_[2];
			const music::FourBarPhrase& phrase = acidMode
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
				const int shifted = std::clamp(static_cast<int>(n.midiNote) + (acidMode ? octaveShift2 : 0), 24, 72);
				const float vel = static_cast<float>(n.velocity) / 127.0f;
				const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.88);
				edmSynth_.TriggerBassNote(static_cast<uint8_t>(shifted), vel, gateSec, n.accent, n.slide, acidMode);
				++busHitCounter_[2];
			}
		}

		// Bus 3: Warehouse Synth (Stabs / Saw Arp / Breakdown Pad)
		if (busAllowed(3u)) {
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

			if (fillActiveThisBar_ && barInPhrase_ == 3u) {
				const music::BarPattern& fill = blueprint_.bar4TransitionFill;
				for (uint8_t i = 0u; i < fill.count && i < 32u; ++i) {
					const music::ScoredNote& n = fill.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const int shifted = std::clamp(static_cast<int>(n.midiNote) + octaveShift3, 48, 96);
					const float vel = static_cast<float>(n.velocity) / 127.0f;
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * 0.82);
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, n.accent, true, false);
					++busHitCounter_[3];
				}
			} else if (!isBreakdown || busAltActive_[3]) {
				const bool isArp = busAltActive_[3];
				const music::FourBarPhrase& phrase = isArp
					? blueprint_.leadArpAltPattern
					: blueprint_.leadStabPattern;
				const music::BarPattern& pat = phrase.bars[barInPhrase_];
				for (uint8_t i = 0u; i < pat.count && i < 32u; ++i) {
					const music::ScoredNote& n = pat.events[i];
					if (n.isRest || n.velocity == 0u || !inWindow(n.startBeat)) {
						continue;
					}
					const int shifted = std::clamp(static_cast<int>(n.midiNote) + octaveShift3, 48, 96);
					const float vel = (static_cast<float>(n.velocity) / 127.0f) * (isBreakdown ? 0.65f : 1.0f);
					const float gateSec = static_cast<float>(static_cast<double>(n.durationBeats) * secPerBeat * (isArp ? 0.72 : 0.85));
					edmSynth_.TriggerSynthNote(static_cast<uint8_t>(shifted), vel, gateSec, n.accent, isArp, false);
					if (!isArp && n.accent) {
						// Warehouse chord stab fifth layering
						edmSynth_.TriggerSynthNote(static_cast<uint8_t>(std::min(96, shifted + 7)), vel * 0.72f, gateSec, true, false, false);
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
				const uint8_t beatInBar = static_cast<uint8_t>(std::clamp(static_cast<int>(prevBeat), 0, 3));
				const uint8_t slot8 = static_cast<uint8_t>(((currentAbsBar_ & 1u) * 4u) + beatInBar);
				OnQuarterBeatBoundary(slot8);

				TriggerEventsInBeatWindow(static_cast<float>(prevBeat), static_cast<float>(nextBeat), prevBeat <= 1e-6);
				barBeatCursor_ = nextBeat;

				const float barsElapsed = static_cast<float>((static_cast<double>(sliceFrames) * beatsPerFrame) / beatsPerBar);
				UpdatePeakAndCooldown(barsElapsed);
				UpdateBreakdownSubPhase();

				edmSynth_.SetBusStates(busVolume_, busUnlocked_, busCoolingDown_, busAltActive_, activeBus_);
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

		t.currentBar = static_cast<uint32_t>(barMod_);
		t.barInPhrase = barInPhrase_;
		t.totalBars = blueprint_.totalBars;
		t.bpm = blueprint_.bpm;

		t.sectionKind = static_cast<uint8_t>(activeSectionKind_);
		t.breakdownSubPhase = breakdownSubPhase_;
		t.breakdownProgress01 = breakdownProgress01_;
		t.breakdownMergeActive = breakdownMergeActive_;
		t.liveFilterActive = edmSynth_.LiveFilterActive();
		t.fillArmed = fillArmed_ || fillActiveThisBar_;
		t.midBossDefeated = midBossDefeated_;
		t.playing = playing_;
		t.activeBus = activeBus_;
		t.stageSeed = blueprint_.seed;
		t.keyRoot = static_cast<uint8_t>(blueprint_.key.root);
		t.keyScale = static_cast<uint8_t>(blueprint_.key.scale);

		t.busVolume = busVolume_;
		t.busPeakGauge = busPeakGauge_;
		t.busUnlocked = busUnlocked_;
		t.busCoolingDown = busCoolingDown_;
		t.busAltActive = busAltActive_;
		t.busLoopLocked = busLoopLocked_;
		t.busHitCounter = busHitCounter_;
		t.waveform = orderedWave;
		t.spectrum = smoothedSpectrum_;

		telemetryBuffer_.Publish(t);
	}

} // namespace audio
