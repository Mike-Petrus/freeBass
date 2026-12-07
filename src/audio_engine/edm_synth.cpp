#include "audio_engine/edm_synth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;
		constexpr float kDriveZoneThreshold = 0.75f;
		constexpr float kLimiterCeiling = 0.94406f; // -0.5 dB

		float MidiToFreqHz(uint8_t midiNote) noexcept {
			return 440.0f * std::pow(2.0f, (static_cast<float>(midiNote) - 69.0f) / 12.0f);
		}

		float PolyBlep(float t, float dt) noexcept {
			if (dt <= 0.0f) {
				return 0.0f;
			}
			if (t < dt) {
				const float x = t / dt;
				return x + x - x * x - 1.0f;
			}
			if (t > 1.0f - dt) {
				const float x = (t - 1.0f) / dt;
				return x * x + x + x + 1.0f;
			}
			return 0.0f;
		}

		float FastTanh(float x) noexcept {
			return std::tanh(x);
		}

		float SoftKneeGlue(float x) noexcept {
			const float absX = std::abs(x);
			if (absX <= 0.70f) {
				return x;
			}
			const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
			const float excess = absX - 0.70f;
			return sign * (0.70f + std::tanh(excess * 1.4f) * 0.30f);
		}

		float BrickwallLimit(float x) noexcept {
			if (!std::isfinite(x)) {
				return 0.0f;
			}
			if (x > kLimiterCeiling) {
				return kLimiterCeiling;
			}
			if (x < -kLimiterCeiling) {
				return -kLimiterCeiling;
			}
			return x;
		}

		// Fixed prime delay lengths (at 44.1 kHz) for Freeverb-style stereo algorithmic reverb
		constexpr std::array<size_t, 8> kCombLengthsBase = {
			1116u, 1188u, 1277u, 1356u, 1422u, 1491u, 1557u, 1617u
		};
		constexpr std::array<size_t, 4> kAllpassLengthsBase = {
			556u, 441u, 341u, 225u
		};
		constexpr size_t kStereoSpreadSamples = 23u;
		constexpr size_t kMaxCombSamples = 2048u;
		constexpr size_t kMaxAllpassSamples = 1024u;
		constexpr size_t kMaxDelayFrames = 72000u; // ~1.63s at 44.1 kHz
		constexpr size_t kMaxRumbleDelayFrames = 12000u;

	} // namespace

	struct EdmSynth::FxBuffers {
		// Stereo Freeverb comb & allpass rings
		std::array<std::array<float, kMaxCombSamples>, 8> combL{};
		std::array<std::array<float, kMaxCombSamples>, 8> combR{};
		std::array<size_t, 8> combIdxL{};
		std::array<size_t, 8> combIdxR{};
		std::array<float, 8> combDampL{};
		std::array<float, 8> combDampR{};
		std::array<size_t, 8> combLenL{};
		std::array<size_t, 8> combLenR{};

		std::array<std::array<float, kMaxAllpassSamples>, 4> apL{};
		std::array<std::array<float, kMaxAllpassSamples>, 4> apR{};
		std::array<size_t, 4> apIdxL{};
		std::array<size_t, 4> apIdxR{};
		std::array<size_t, 4> apLenL{};
		std::array<size_t, 4> apLenR{};

		SvfFilter reverbInputHpfL{};
		SvfFilter reverbInputHpfR{};

		// Dotted-8th stereo ping-pong delay
		std::array<float, kMaxDelayFrames> delayL{};
		std::array<float, kMaxDelayFrames> delayR{};
		size_t delayWritePos = 0u;
		float smoothDelayFrames = 15000.0f;
		float delayLpStateL = 0.0f;
		float delayLpStateR = 0.0f;

		// Warehouse kick rumble multi-tap delay line (strictly mono)
		std::array<float, kMaxRumbleDelayFrames> rumbleRing{};
		size_t rumbleWritePos = 0u;

		void ConfigureForSampleRate(uint32_t sampleRate) noexcept {
			const double srScale = static_cast<double>(sampleRate) / 44100.0;
			for (size_t i = 0u; i < 8u; ++i) {
				const size_t base = static_cast<size_t>(std::llround(static_cast<double>(kCombLengthsBase[i]) * srScale));
				const size_t spread = static_cast<size_t>(std::llround(static_cast<double>(kStereoSpreadSamples) * srScale));
				combLenL[i] = std::clamp<size_t>(base, 64u, kMaxCombSamples - 1u);
				combLenR[i] = std::clamp<size_t>(base + spread, 64u, kMaxCombSamples - 1u);
			}
			for (size_t i = 0u; i < 4u; ++i) {
				const size_t base = static_cast<size_t>(std::llround(static_cast<double>(kAllpassLengthsBase[i]) * srScale));
				const size_t spread = static_cast<size_t>(std::llround(static_cast<double>(kStereoSpreadSamples) * srScale));
				apLenL[i] = std::clamp<size_t>(base, 32u, kMaxAllpassSamples - 1u);
				apLenR[i] = std::clamp<size_t>(base + spread, 32u, kMaxAllpassSamples - 1u);
			}
		}

		void Reset() noexcept {
			for (auto& c : combL) c.fill(0.0f);
			for (auto& c : combR) c.fill(0.0f);
			combIdxL.fill(0u);
			combIdxR.fill(0u);
			combDampL.fill(0.0f);
			combDampR.fill(0.0f);
			for (auto& a : apL) a.fill(0.0f);
			for (auto& a : apR) a.fill(0.0f);
			apIdxL.fill(0u);
			apIdxR.fill(0u);
			reverbInputHpfL.Reset();
			reverbInputHpfR.Reset();
			delayL.fill(0.0f);
			delayR.fill(0.0f);
			delayWritePos = 0u;
			delayLpStateL = 0.0f;
			delayLpStateR = 0.0f;
			rumbleRing.fill(0.0f);
			rumbleWritePos = 0u;
		}
	};

	void EdmSynth::SvfFilter::Process(float input,
									  float cutoffHz,
									  float q,
									  float sampleRate,
									  float& outLp,
									  float& outBp,
									  float& outHp) noexcept {
		const float clampedHz = std::clamp(cutoffHz, 20.0f, sampleRate * 0.45f);
		const float clampedQ = std::max(0.5f, q);
		const float g = std::tan(kPi * clampedHz / sampleRate);
		const float k = 1.0f / clampedQ;
		const float a1 = 1.0f / (1.0f + g * (g + k));
		const float a2 = g * a1;
		const float a3 = g * a2;

		const float v3 = input - ic2eq;
		const float v1 = a1 * ic1eq + a2 * v3;
		const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
		ic1eq = 2.0f * v1 - ic1eq;
		ic2eq = 2.0f * v2 - ic2eq;

		outLp = v2;
		outBp = v1;
		outHp = input - k * v1 - v2;
	}

	EdmSynth::EdmSynth(uint32_t sampleRate)
		: sampleRate_(std::max<uint32_t>(8000u, sampleRate))
		, invSampleRate_(1.0f / static_cast<float>(sampleRate_))
		, fx_(std::make_unique<FxBuffers>()) {
		fx_->ConfigureForSampleRate(sampleRate_);
		Reset();
	}

	EdmSynth::~EdmSynth() = default;

	void EdmSynth::Reset() noexcept {
		bpm_ = 132.0;
		busVolumes_ = { 0.65f, 0.0f, 0.0f, 0.0f };
		busUnlocked_ = { true, false, false, false };
		busCoolingDown_ = { false, false, false, false };
		busAltActive_ = { false, false, false, false };
		activeBus_ = 0u;

		isBreakdown_ = false;
		isVisualizerMerge_ = false;
		breakdownSubPhase_ = BreakdownSubPhase::None;
		breakdownProgress01_ = 0.0f;
		breakdownMixSmooth_ = 0.0f;
		tensionMixSmooth_ = 0.0f;
		heavyDropMixSmooth_ = 0.0f;

		liveFilterHeld_ = false;
		djHpfSweep01_ = 0.0f;
		djHpfCutoffHz_ = 30.0f;
		releasePunchActive_ = false;
		releasePunchPhase_ = 0.0;
		releasePunchEnv_ = 0.0f;

		kickPulse_ = 0.0f;
		sidechainEnv_ = 0.0f;

		for (auto& v : oneShots_) {
			v = OneShotVoice{};
		}
		bass_.Reset();
		for (auto& s : synths_) {
			s.Reset();
		}

		bus1HpfL_.Reset();
		bus1HpfR_.Reset();
		bus3HpfL_.Reset();
		bus3HpfR_.Reset();
		rumbleLpf_.Reset();
		masterDjHpfL_.Reset();
		masterDjHpfR_.Reset();

		if (fx_) {
			fx_->Reset();
			const float dotted8thFrames = static_cast<float>(
				(0.75 * 60.0 / bpm_) * static_cast<double>(sampleRate_));
			fx_->smoothDelayFrames = std::clamp(dotted8thFrames, 64.0f, static_cast<float>(kMaxDelayFrames - 4u));
		}
	}

	void EdmSynth::SetActiveSampleIndex(SampleCategory cat, size_t index) noexcept {
		const size_t catIdx = static_cast<size_t>(cat);
		if (catIdx >= kSampleCategoryCount) {
			return;
		}
		if (sampleBank_ != nullptr && sampleBank_->Count(cat) > 0u) {
			activeSampleIndices_[catIdx] = index % sampleBank_->Count(cat);
		} else {
			activeSampleIndices_[catIdx] = 0u;
		}
	}

	size_t EdmSynth::ActiveSampleIndex(SampleCategory cat) const noexcept {
		const size_t catIdx = static_cast<size_t>(cat);
		if (catIdx >= kSampleCategoryCount) {
			return 0u;
		}
		return activeSampleIndices_[catIdx];
	}

	void EdmSynth::SetBpm(double bpm) noexcept {
		bpm_ = std::clamp(bpm, 40.0, 240.0);
	}

	void EdmSynth::SetBusStates(const std::array<float, kBusCount>& busVolumes,
								const std::array<bool, kBusCount>& busUnlocked,
								const std::array<bool, kBusCount>& busCoolingDown,
								const std::array<bool, kBusCount>& busAltActive,
								uint8_t activeBus) noexcept {
		busVolumes_ = busVolumes;
		busUnlocked_ = busUnlocked;
		busCoolingDown_ = busCoolingDown;
		busAltActive_ = busAltActive;
		activeBus_ = std::min<uint8_t>(activeBus, static_cast<uint8_t>(kBusCount - 1u));
	}

	void EdmSynth::SetBreakdownState(bool isBreakdown,
								   bool isVisualizerMerge,
								   BreakdownSubPhase subPhase,
								   float subPhaseProgress01) noexcept {
		isBreakdown_ = isBreakdown;
		isVisualizerMerge_ = isVisualizerMerge;
		breakdownSubPhase_ = subPhase;
		breakdownProgress01_ = std::clamp(subPhaseProgress01, 0.0f, 1.0f);
	}

	void EdmSynth::SetLiveFilterHeld(bool held) noexcept {
		if (liveFilterHeld_ && !held && djHpfSweep01_ > 0.28f) {
			TriggerImpactPunch();
		}
		liveFilterHeld_ = held;
	}

	void EdmSynth::TriggerImpactPunch() noexcept {
		releasePunchActive_ = true;
		releasePunchPhase_ = 0.0;
		releasePunchEnv_ = 1.0f;
		releasePunchFreq_ = 98.0f;
	}

	float EdmSynth::NextNoise() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = (x == 0u) ? 0xA511E9B3u : x;
		const float norm = static_cast<float>(rngState_ & 0x00FFFFFFu) / static_cast<float>(0x00800000u);
		return norm - 1.0f;
	}

	SampleView EdmSynth::ResolveActiveSample(SampleCategory cat) const noexcept {
		if (sampleBank_ == nullptr) {
			return SampleView{};
		}
		const size_t count = sampleBank_->Count(cat);
		if (count == 0u) {
			return SampleView{};
		}
		const size_t catIdx = static_cast<size_t>(cat);
		const size_t idx = activeSampleIndices_[catIdx] % count;
		return sampleBank_->GetView(cat, idx);
	}

	float EdmSynth::ReadWavetable(SampleCategory cat,
								  double& phase01,
								  double phaseInc01,
								  bool polyBlepFallback) noexcept {
		const SampleView wt = ResolveActiveSample(cat);
		float out = 0.0f;
		if (wt.Valid()) {
			const double tableSize = static_cast<double>(wt.frameCount);
			const double pos = phase01 * tableSize;
			const size_t i0 = static_cast<size_t>(pos) % wt.frameCount;
			const size_t i1 = (i0 + 1u) % wt.frameCount;
			const float frac = static_cast<float>(pos - std::floor(pos));
			out = wt.data[i0] + (wt.data[i1] - wt.data[i0]) * frac;
		} else if (polyBlepFallback) {
			const float t = static_cast<float>(phase01);
			const float dt = static_cast<float>(phaseInc01);
			out = (2.0f * t - 1.0f) - PolyBlep(t, dt);
		} else {
			out = std::sin(kTwoPi * static_cast<float>(phase01));
		}

		phase01 += phaseInc01;
		if (phase01 >= 1.0) {
			phase01 -= std::floor(phase01);
		}
		return out;
	}

	void EdmSynth::TriggerOneShot(SampleCategory cat,
								  float velocity01,
								  uint8_t busIdx,
								  float pitchRatio,
								  float reverbSend,
								  float delaySend) noexcept {
		if (cat == SampleCategory::Kick) {
			kickPulse_ = 1.0f;
			sidechainEnv_ = 1.0f;
		}

		size_t chosenIdx = kMaxOneShotVoices;
		float oldestAge = -1.0f;
		size_t oldestIdx = 0u;
		for (size_t i = 0u; i < kMaxOneShotVoices; ++i) {
			if (!oneShots_[i].active) {
				chosenIdx = i;
				break;
			}
			if (oneShots_[i].ageSec > oldestAge) {
				oldestAge = oneShots_[i].ageSec;
				oldestIdx = i;
			}
		}
		if (chosenIdx >= kMaxOneShotVoices) {
			chosenIdx = oldestIdx;
		}

		OneShotVoice& v = oneShots_[chosenIdx];
		v = OneShotVoice{};
		v.active = true;
		v.category = cat;
		v.gain = std::clamp(velocity01, 0.0f, 1.2f);
		v.busIdx = std::min<uint8_t>(busIdx, static_cast<uint8_t>(kBusCount - 1u));
		v.reverbSend = std::clamp(reverbSend, 0.0f, 1.0f);
		v.delaySend = std::clamp(delaySend, 0.0f, 1.0f);

		const SampleView sv = ResolveActiveSample(cat);
		if (sv.Valid()) {
			v.useSample = true;
			v.view = sv;
			v.readPos = 0.0;
			v.rateRatio = std::clamp(static_cast<double>(pitchRatio), 0.25, 4.0) *
						  (static_cast<double>(sv.sampleRate) / static_cast<double>(sampleRate_));
			v.durationSec = static_cast<float>(sv.frameCount) / static_cast<float>(sv.sampleRate);
		} else {
			v.useSample = false;
			switch (cat) {
			case SampleCategory::Kick:      v.durationSec = 0.42f; break;
			case SampleCategory::Clap:      v.durationSec = 0.34f; break;
			case SampleCategory::Snare:     v.durationSec = 0.28f; break;
			case SampleCategory::HatClosed: v.durationSec = 0.075f; break;
			case SampleCategory::HatOpen:   v.durationSec = 0.34f; break;
			case SampleCategory::Perc:      v.durationSec = 0.16f; break;
			case SampleCategory::Cymbal:    v.durationSec = 1.10f; break;
			case SampleCategory::Riser:
				v.durationSec = (breakdownSubPhase_ == BreakdownSubPhase::TensionRiser)
					? static_cast<float>(7.5 * 60.0 / bpm_)
					: 1.80f;
				break;
			case SampleCategory::Impact:    v.durationSec = 1.35f; break;
			default:                        v.durationSec = 0.25f; break;
			}
		}
	}

	void EdmSynth::RenderOneShotDsp(OneShotVoice& v, float& outL, float& outR) noexcept {
		const float t = v.ageSec;
		const float noise = NextNoise();
		float sampleMono = 0.0f;
		float stereoSpread = 0.0f;

		switch (v.category) {
		case SampleCategory::Kick: {
			const float pitchEnv = std::exp(-t * 42.0f);
			const float freq = 46.0f + 120.0f * pitchEnv;
			v.phaseA += static_cast<double>(freq) * static_cast<double>(invSampleRate_);
			if (v.phaseA >= 1.0) v.phaseA -= 1.0;
			const float body = std::sin(kTwoPi * static_cast<float>(v.phaseA)) * std::exp(-t * 7.2f);
			const float click = noise * std::exp(-t * 280.0f) * 0.28f;
			sampleMono = FastTanh((body * 1.15f + click) * 1.35f) * 0.92f;
			break;
		}
		case SampleCategory::Clap: {
			const float t1 = (t < 0.014f) ? std::exp(-t * 220.0f) : 0.0f;
			const float t2 = (t >= 0.011f && t < 0.025f) ? std::exp(-(t - 0.011f) * 220.0f) : 0.0f;
			const float t3 = (t >= 0.022f) ? std::exp(-(t - 0.022f) * 12.5f) : 0.0f;
			float lp = 0.0f, bp = 0.0f, hp = 0.0f;
			v.filter.Process(noise, 1350.0f, 1.4f, static_cast<float>(sampleRate_), lp, bp, hp);
			sampleMono = bp * (t1 + t2 + t3 * 0.85f) * 1.45f;
			stereoSpread = noise * t3 * 0.12f;
			break;
		}
		case SampleCategory::Snare: {
			const float toneFreq = 185.0f + 60.0f * std::exp(-t * 35.0f);
			v.phaseA += static_cast<double>(toneFreq) * static_cast<double>(invSampleRate_);
			if (v.phaseA >= 1.0) v.phaseA -= 1.0;
			const float tone = std::sin(kTwoPi * static_cast<float>(v.phaseA)) * std::exp(-t * 18.0f) * 0.6f;
			float lp = 0.0f, bp = 0.0f, hp = 0.0f;
			v.filter.Process(noise, 1900.0f, 0.9f, static_cast<float>(sampleRate_), lp, bp, hp);
			sampleMono = (tone + hp * std::exp(-t * 14.0f) * 0.75f);
			break;
		}
		case SampleCategory::HatClosed:
		case SampleCategory::HatOpen: {
			const float decay = (v.category == SampleCategory::HatOpen) ? 9.5f : 56.0f;
			v.phaseA += 540.0 * static_cast<double>(invSampleRate_);
			v.phaseB += 813.0 * static_cast<double>(invSampleRate_);
			if (v.phaseA >= 1.0) v.phaseA -= 1.0;
			if (v.phaseB >= 1.0) v.phaseB -= 1.0;
			const float metal = ((v.phaseA < 0.5 ? 1.0f : -1.0f) * (v.phaseB < 0.5 ? 1.0f : -1.0f)) * 0.35f + noise * 0.65f;
			float lp = 0.0f, bp = 0.0f, hp = 0.0f;
			v.filter.Process(metal, 6800.0f, 1.2f, static_cast<float>(sampleRate_), lp, bp, hp);
			sampleMono = hp * std::exp(-t * decay) * 0.85f;
			break;
		}
		case SampleCategory::Perc: {
			const float freq = 340.0f + 160.0f * std::exp(-t * 40.0f);
			v.phaseA += static_cast<double>(freq) * static_cast<double>(invSampleRate_);
			v.phaseB += 515.0 * static_cast<double>(invSampleRate_);
			if (v.phaseA >= 1.0) v.phaseA -= 1.0;
			if (v.phaseB >= 1.0) v.phaseB -= 1.0;
			const float fm = std::sin(kTwoPi * static_cast<float>(v.phaseA) +
									  1.2f * std::sin(kTwoPi * static_cast<float>(v.phaseB)) * std::exp(-t * 28.0f));
			sampleMono = fm * std::exp(-t * 24.0f) * 0.75f;
			break;
		}
		case SampleCategory::Cymbal: {
			v.phaseA += 630.0 * static_cast<double>(invSampleRate_);
			if (v.phaseA >= 1.0) v.phaseA -= 1.0;
			const float src = noise * 0.75f + (v.phaseA < 0.5 ? 0.25f : -0.25f);
			float lp = 0.0f, bp = 0.0f, hp = 0.0f;
			v.filter.Process(src, 4200.0f, 0.9f, static_cast<float>(sampleRate_), lp, bp, hp);
			sampleMono = hp * std::exp(-t * 3.8f) * 0.72f;
			stereoSpread = noise * std::exp(-t * 4.2f) * 0.14f;
			break;
		}
		case SampleCategory::Riser: {
			const float progress = std::clamp(t / std::max(0.1f, v.durationSec), 0.0f, 1.0f);
			const float sweepHz = 220.0f + 5380.0f * progress * progress;
			float lp = 0.0f, bp = 0.0f, hp = 0.0f;
			v.filter.Process(noise, sweepHz, 2.8f, static_cast<float>(sampleRate_), lp, bp, hp);
			const float env = (0.12f + 0.88f * progress * progress) * (1.0f - std::max(0.0f, (progress - 0.94f) / 0.06f));
			sampleMono = (bp * 0.95f + hp * 0.35f) * env * 0.98f;
			stereoSpread = noise * env * 0.20f;
			break;
		}
		case SampleCategory::Impact:
		default: {
			const float freq = 32.0f + 78.0f * std::exp(-t * 10.5f);
			v.phaseA += static_cast<double>(freq) * static_cast<double>(invSampleRate_);
			if (v.phaseA >= 1.0) v.phaseA -= 1.0;
			const float sub = std::sin(kTwoPi * static_cast<float>(v.phaseA)) * std::exp(-t * 2.5f);
			float lp = 0.0f, bp = 0.0f, hp = 0.0f;
			v.filter.Process(noise, 1100.0f, 0.9f, static_cast<float>(sampleRate_), lp, bp, hp);
			const float crash = (bp * 0.55f + hp * 0.45f) * std::exp(-t * 4.2f);
			sampleMono = FastTanh((sub * 0.96f + lp * std::exp(-t * 2.2f) * 0.72f + crash * 0.65f) * 1.30f) * 0.92f;
			stereoSpread = noise * std::exp(-t * 4.0f) * 0.14f;
			break;
		}
		}

		outL = sampleMono + stereoSpread;
		outR = sampleMono - stereoSpread;
	}

	void EdmSynth::TriggerBassNote(uint8_t midiNote,
								   float velocity01,
								   float gateSeconds,
								   bool accent,
								   bool slide,
								   bool acidMode) noexcept {
		const float freq = MidiToFreqHz(midiNote);
		if (!bass_.active || !slide) {
			bass_.currentFreqHz = freq;
		}
		bass_.targetFreqHz = freq;
		bass_.active = true;
		bass_.gateOpen = true;
		bass_.acidMode = acidMode;
		bass_.accent = accent;
		bass_.velocity = std::clamp(velocity01, 0.0f, 1.2f);
		bass_.gateRemainingSec = std::max(0.02f, gateSeconds);
		if (!slide) {
			bass_.filterEnv = accent ? 1.0f : 0.72f;
		} else if (accent) {
			bass_.filterEnv = std::max(bass_.filterEnv, 0.90f);
		}
	}

	void EdmSynth::TriggerSynthNote(uint8_t midiNote,
									float velocity01,
									float gateSeconds,
									bool accent,
									bool isArp,
									bool isPad) noexcept {
		size_t slot = kMaxSynthVoices;
		uint32_t oldestAge = 0u;
		size_t oldestIdx = 0u;

		for (size_t i = 0u; i < kMaxSynthVoices; ++i) {
			if (!synths_[i].active) {
				slot = i;
				break;
			}
			if (synths_[i].ageSamples >= oldestAge) {
				oldestAge = synths_[i].ageSamples;
				oldestIdx = i;
			}
		}
		if (slot >= kMaxSynthVoices) {
			slot = oldestIdx;
		}

		PolySynthVoice& v = synths_[slot];
		v.Reset();
		v.active = true;
		v.gateOpen = true;
		v.isArp = isArp;
		v.isPad = isPad;
		v.accent = accent;
		v.freqHz = MidiToFreqHz(midiNote);
		v.velocity = std::clamp(velocity01, 0.0f, 1.2f);
		v.gateRemainingSec = std::max(0.03f, gateSeconds);
		v.filterEnv = accent ? 1.0f : 0.76f;
	}

	void EdmSynth::ProcessStereo(float* outInterleavedStereo, uint32_t frameCount) noexcept {
		if (outInterleavedStereo == nullptr || frameCount == 0u) {
			return;
		}

		const float sr = static_cast<float>(sampleRate_);
		const float dt = invSampleRate_;

		// Tempo-scaled sidechain release (~0.52 beats)
		const float beatSec = static_cast<float>(60.0 / bpm_);
		const float scReleaseSec = std::clamp(beatSec * 0.52f, 0.08f, 0.55f);
		const float scReleaseCoeff = std::exp(-dt / scReleaseSec);
		const float kickPulseCoeff = std::exp(-dt / 0.14f);

		// Dotted-8th ping-pong delay target in frames
		const float targetDelayFrames = std::clamp(
			static_cast<float>((0.75 * 60.0 / bpm_) * static_cast<double>(sampleRate_)),
			64.0f,
			static_cast<float>(kMaxDelayFrames - 4u));

		// Warehouse rumble tap offsets (~83ms, ~127ms, ~173ms scaled to sampleRate)
		const size_t rTap1 = std::clamp<size_t>(static_cast<size_t>(0.083f * sr), 64u, kMaxRumbleDelayFrames - 1u);
		const size_t rTap2 = std::clamp<size_t>(static_cast<size_t>(0.127f * sr), 64u, kMaxRumbleDelayFrames - 1u);
		const size_t rTap3 = std::clamp<size_t>(static_cast<size_t>(0.173f * sr), 64u, kMaxRumbleDelayFrames - 1u);

		// Per-bus gains: unlocked + volume + spotlight (+2.0 dB active / -1.5 dB inactive)
		std::array<float, kBusCount> busGain{};
		std::array<bool, kBusCount> busInDrive{};
		for (size_t b = 0u; b < kBusCount; ++b) {
			if (!busUnlocked_[b]) {
				busGain[b] = 0.0f;
				busInDrive[b] = false;
				continue;
			}
			const float vol = std::clamp(busVolumes_[b], 0.0f, 1.0f);
			const float spotlight = (b == static_cast<size_t>(activeBus_)) ? 1.2589f : 0.8414f;
			// Musical taper with clear zero at 0.0
			busGain[b] = vol * spotlight;
			busInDrive[b] = (vol >= kDriveZoneThreshold && !busCoolingDown_[b]);
		}

		// Reverb parameters smoothly respond to Breakdown + BreakdownBonus merge
		const float targetBreakdown = isBreakdown_ ? 1.0f : 0.0f;
		const float targetTension = (breakdownSubPhase_ == BreakdownSubPhase::TensionRiser) ? 1.0f : 0.0f;
		const float targetHeavyDrop = (breakdownSubPhase_ == BreakdownSubPhase::HeavyDrop) ? 1.0f : 0.0f;

		for (uint32_t frame = 0u; frame < frameCount; ++frame) {
			kickPulse_ *= kickPulseCoeff;
			sidechainEnv_ *= scReleaseCoeff;
			breakdownMixSmooth_ += (targetBreakdown - breakdownMixSmooth_) * 0.0008f;
			tensionMixSmooth_ += (targetTension - tensionMixSmooth_) * 0.0012f;
			heavyDropMixSmooth_ += (targetHeavyDrop - heavyDropMixSmooth_) * 0.0012f;

			// Master DJ HPF sweep (40 Hz -> 2600 Hz while held, quick smooth snap on release)
			if (liveFilterHeld_) {
				djHpfSweep01_ = std::min(1.0f, djHpfSweep01_ + dt * 1.15f);
			} else {
				djHpfSweep01_ = std::max(0.0f, djHpfSweep01_ - dt * 9.5f);
			}
			djHpfCutoffHz_ = 36.0f * std::pow(72.0f, djHpfSweep01_); // 36 Hz -> ~2592 Hz

			float bus0L = 0.0f, bus0R = 0.0f;
			float bus1L = 0.0f, bus1R = 0.0f;
			float bus2L = 0.0f, bus2R = 0.0f;
			float bus3L = 0.0f, bus3R = 0.0f;
			float fxL = 0.0f, fxR = 0.0f;
			float kickDryMono = 0.0f;
			float reverbInL = 0.0f, reverbInR = 0.0f;
			float delayInL = 0.0f, delayInR = 0.0f;

			// 1. One-Shot Pool (Drums & FX)
			for (OneShotVoice& v : oneShots_) {
				if (!v.active) {
					continue;
				}
				float sL = 0.0f;
				float sR = 0.0f;
				if (v.useSample && v.view.Valid()) {
					const size_t idx0 = static_cast<size_t>(v.readPos);
					if (idx0 >= v.view.frameCount) {
						v.active = false;
						continue;
					}
					const size_t idx1 = std::min(idx0 + 1u, v.view.frameCount - 1u);
					const float frac = static_cast<float>(v.readPos - static_cast<double>(idx0));
					if (v.view.channels == 1u) {
						const float m = v.view.data[idx0] + (v.view.data[idx1] - v.view.data[idx0]) * frac;
						sL = m;
						sR = m;
					} else {
						const float l0 = v.view.data[idx0 * 2u];
						const float r0 = v.view.data[idx0 * 2u + 1u];
						const float l1 = v.view.data[idx1 * 2u];
						const float r1 = v.view.data[idx1 * 2u + 1u];
						sL = l0 + (l1 - l0) * frac;
						sR = r0 + (r1 - r0) * frac;
					}
					v.readPos += v.rateRatio;
					if (v.view.frameCount <= 8u || (static_cast<size_t>(v.readPos) >= v.view.frameCount - 8u)) {
						if (!v.fadingOut) {
							v.fadingOut = true;
							v.fadeRemaining = 64u;
						}
					}
				} else {
					RenderOneShotDsp(v, sL, sR);
					if (v.ageSec >= v.durationSec && !v.fadingOut) {
						v.fadingOut = true;
						v.fadeRemaining = 64u;
					}
				}

				if (v.fadingOut) {
					const float fade = static_cast<float>(v.fadeRemaining) / 64.0f;
					sL *= fade;
					sR *= fade;
					if (v.fadeRemaining > 0u) {
						--v.fadeRemaining;
					} else {
						v.active = false;
						continue;
					}
				}

				v.ageSec += dt;
				sL *= v.gain;
				sR *= v.gain;

				if (v.category == SampleCategory::Riser || v.category == SampleCategory::Impact) {
					fxL += sL;
					fxR += sR;
					reverbInL += sL * v.reverbSend;
					reverbInR += sR * v.reverbSend;
					delayInL += sL * v.delaySend;
					delayInR += sR * v.delaySend;
				} else if (v.busIdx == 0u) {
					const float mono = 0.5f * (sL + sR);
					kickDryMono += mono;
					bus0L += mono;
					bus0R += mono;
				} else if (v.busIdx == 1u) {
					bus1L += sL;
					bus1R += sR;
					reverbInL += sL * v.reverbSend * busGain[1];
					reverbInR += sR * v.reverbSend * busGain[1];
					delayInL += sL * v.delaySend * busGain[1];
					delayInR += sR * v.delaySend * busGain[1];
				} else {
					bus3L += sL;
					bus3R += sR;
					reverbInL += sL * v.reverbSend * busGain[3];
					reverbInR += sR * v.reverbSend * busGain[3];
					delayInL += sL * v.delaySend * busGain[3];
					delayInR += sR * v.delaySend * busGain[3];
				}
			}

			// 2. Warehouse Kick Rumble (Bus 0 parallel sub-rumble, strictly mono, sidechained by kick)
			{
				const size_t wPos = fx_->rumbleWritePos;
				const float tap1 = fx_->rumbleRing[(wPos + kMaxRumbleDelayFrames - rTap1) % kMaxRumbleDelayFrames];
				const float tap2 = fx_->rumbleRing[(wPos + kMaxRumbleDelayFrames - rTap2) % kMaxRumbleDelayFrames];
				const float tap3 = fx_->rumbleRing[(wPos + kMaxRumbleDelayFrames - rTap3) % kMaxRumbleDelayFrames];
				const float rumbleFb = (tap1 * 0.45f + tap2 * 0.35f + tap3 * 0.25f) * 0.62f;

				fx_->rumbleRing[wPos] = FastTanh((kickDryMono * 0.85f + rumbleFb) * 1.15f);
				fx_->rumbleWritePos = (wPos + 1u) % kMaxRumbleDelayFrames;

				float rLp = 0.0f, rBp = 0.0f, rHp = 0.0f;
				const float rumbleCut = (busInDrive[0] ? 148.0f : 132.0f) + 20.0f * heavyDropMixSmooth_;
				rumbleLpf_.Process(rumbleFb, rumbleCut, 0.85f, sr, rLp, rBp, rHp);
				const float rumbleDuck = std::max(0.08f, 1.0f - sidechainEnv_ * 0.88f);
				const float rumbleBoost = (busAltActive_[0] ? 0.82f : 0.62f) + 0.24f * heavyDropMixSmooth_;
				const float rumbleOut = FastTanh(rLp * (1.35f + 0.30f * heavyDropMixSmooth_)) * rumbleDuck * rumbleBoost;

				bus0L += rumbleOut;
				bus0R += rumbleOut;
				if (busInDrive[0] || heavyDropMixSmooth_ > 0.05f) {
					const float driveAmt0 = (busInDrive[0] ? 1.25f : 1.0f) * (1.0f + 0.32f * heavyDropMixSmooth_);
					bus0L = FastTanh(bus0L * driveAmt0) * (1.0f + 0.16f * heavyDropMixSmooth_);
					bus0R = FastTanh(bus0R * driveAmt0) * (1.0f + 0.16f * heavyDropMixSmooth_);
				}
			}

			// 3. Bus 1 Anti-Mud EQ (strict ~122 Hz 2-pole HPF)
			{
				float lp = 0.0f, bp = 0.0f, hpL = 0.0f, hpR = 0.0f;
				bus1HpfL_.Process(bus1L, 122.0f, 0.707f, sr, lp, bp, hpL);
				bus1HpfR_.Process(bus1R, 122.0f, 0.707f, sr, lp, bp, hpR);
				bus1L = hpL;
				bus1R = hpR;
				if (busInDrive[1]) {
					bus1L = FastTanh(bus1L * 1.25f);
					bus1R = FastTanh(bus1R * 1.25f);
				}
			}

			// 4. Bus 2 Monophonic Rolling Sub / Acid 303 Voice
			if (bass_.active) {
				if (bass_.gateOpen) {
					bass_.gateRemainingSec -= dt;
					if (bass_.gateRemainingSec <= 0.0f) {
						bass_.gateOpen = false;
					}
				}

				const float glideCoeff = 1.0f - std::exp(-dt / 0.022f);
				bass_.currentFreqHz += (bass_.targetFreqHz - bass_.currentFreqHz) * glideCoeff;

				const float ampTarget = bass_.gateOpen ? 1.0f : 0.0f;
				const float ampRate = bass_.gateOpen ? (1.0f - std::exp(-dt / 0.004f))
													 : (1.0f - std::exp(-dt / (bass_.acidMode ? 0.055f : 0.085f)));
				bass_.ampEnv += (ampTarget - bass_.ampEnv) * ampRate;
				bass_.filterEnv *= std::exp(-dt / (bass_.acidMode ? 0.12f : 0.18f));

				if (!bass_.gateOpen && bass_.ampEnv < 0.0005f) {
					bass_.active = false;
				} else {
					const double subInc = static_cast<double>(bass_.currentFreqHz * 0.5f) * static_cast<double>(dt);
					const double bassInc = static_cast<double>(bass_.currentFreqHz) * static_cast<double>(dt);
					const float subSample = ReadWavetable(SampleCategory::SubWavetable, bass_.subPhase, subInc, false);
					const float bassSample = ReadWavetable(SampleCategory::BassWavetable, bass_.bassPhase, bassInc, true);

					const float rawMix = bass_.acidMode
						? (subSample * 0.42f + bassSample * 0.78f)
						: (subSample * 0.72f + bassSample * 0.48f);

					const float spotlightLift = (activeBus_ == 2u) ? 1.28f : 1.0f;
					const float driveLift = (busInDrive[2] ? 1.45f : 1.0f) * (1.0f + 0.42f * heavyDropMixSmooth_);
					const float baseCut = bass_.acidMode ? 190.0f : 230.0f;
					const float envSpan = bass_.acidMode ? 2900.0f : 720.0f;
					const float tensionSweep = 1200.0f * breakdownProgress01_ * tensionMixSmooth_;
					const float cutoff = baseCut + envSpan * bass_.filterEnv * spotlightLift * driveLift + tensionSweep;
					const float q = (bass_.acidMode ? (bass_.accent ? 6.2f : 4.6f) : 1.5f) + 0.8f * tensionMixSmooth_;

					float lp = 0.0f, bp = 0.0f, hp = 0.0f;
					bass_.svf.Process(rawMix, cutoff, q, sr, lp, bp, hp);

					const float driveAmt = (bass_.acidMode ? 1.65f : 1.25f) * (busInDrive[2] ? 1.35f : 1.0f) * (1.0f + 0.28f * heavyDropMixSmooth_);
					const float shaped = FastTanh(lp * driveAmt);
					const float duck = std::max(0.24f, 1.0f - sidechainEnv_ * 0.68f);
					const float accentMul = bass_.accent ? 1.18f : 1.0f;
					const float bassMono = shaped * bass_.ampEnv * bass_.velocity * accentMul * duck * 0.78f;

					// Sub & bass pocket kept strictly mono for clean low-end punch
					bus2L = bassMono;
					bus2R = bassMono;
				}
			}

			// 5. Bus 3 Polyphonic Warehouse Stabs & Saw Arp
			for (PolySynthVoice& sv : synths_) {
				if (!sv.active) {
					continue;
				}
				++sv.ageSamples;
				if (sv.gateOpen) {
					sv.gateRemainingSec -= dt;
					if (sv.gateRemainingSec <= 0.0f) {
						sv.gateOpen = false;
					}
				}

				const float attackSec = sv.isPad ? 0.045f : 0.005f;
				const float releaseSec = sv.isPad ? 0.42f : (sv.isArp ? 0.11f : 0.19f);
				const float ampTarget = sv.gateOpen ? 1.0f : 0.0f;
				const float ampRate = sv.gateOpen ? (1.0f - std::exp(-dt / attackSec))
												  : (1.0f - std::exp(-dt / releaseSec));
				sv.ampEnv += (ampTarget - sv.ampEnv) * ampRate;
				sv.filterEnv *= std::exp(-dt / (sv.isPad ? 0.55f : 0.16f));

				if (!sv.gateOpen && sv.ampEnv < 0.0005f) {
					sv.active = false;
					continue;
				}

				const SampleCategory wtCat = sv.isArp ? SampleCategory::LeadWavetable : SampleCategory::PadWavetable;
				const float detune = sv.isArp ? 1.0038f : 1.0052f;
				const double incA = static_cast<double>(sv.freqHz * detune) * static_cast<double>(dt);
				const double incB = static_cast<double>(sv.freqHz / detune) * static_cast<double>(dt);

				const float oscA = ReadWavetable(wtCat, sv.phaseA, incA, true);
				const float oscB = ReadWavetable(wtCat, sv.phaseB, incB, true);

				const float spotlightLift = (activeBus_ == 3u) ? 1.25f : 1.0f;
				const float driveLift = (busInDrive[3] ? 1.35f : 1.0f) * (1.0f + 0.38f * heavyDropMixSmooth_);
				const float baseCut = (sv.isPad ? 520.0f : 420.0f) + 2800.0f * breakdownProgress01_ * breakdownProgress01_ * tensionMixSmooth_;
				const float envSpan = (sv.isArp ? 3600.0f : 2600.0f) * spotlightLift * driveLift;
				const float cutoff = baseCut + envSpan * sv.filterEnv;
				const float q = (sv.accent ? 2.4f : 1.4f) + 1.1f * tensionMixSmooth_;

				float lpL = 0.0f, bpL = 0.0f, hpL = 0.0f;
				float lpR = 0.0f, bpR = 0.0f, hpR = 0.0f;
				sv.svfL.Process(oscA * 0.65f + oscB * 0.35f, cutoff, q, sr, lpL, bpL, hpL);
				sv.svfR.Process(oscB * 0.65f + oscA * 0.35f, cutoff, q, sr, lpR, bpR, hpR);

				const float voiceGain = sv.ampEnv * sv.velocity * (sv.isPad ? 0.26f : 0.30f);
				const float outL = lpL * voiceGain;
				const float outR = lpR * voiceGain;

				bus3L += outL;
				bus3R += outR;
			}

			// Bus 3 Anti-Mud EQ (strict ~120 Hz HPF), sidechain ducking, and reverb/delay sends
			{
				float lp = 0.0f, bp = 0.0f, hpL = 0.0f, hpR = 0.0f;
				bus3HpfL_.Process(bus3L, 120.0f, 0.707f, sr, lp, bp, hpL);
				bus3HpfR_.Process(bus3R, 120.0f, 0.707f, sr, lp, bp, hpR);

				const float duck = std::max(0.46f, 1.0f - sidechainEnv_ * 0.48f);
				bus3L = hpL * duck;
				bus3R = hpR * duck;
				if (busInDrive[3]) {
					bus3L = FastTanh(bus3L * 1.25f);
					bus3R = FastTanh(bus3R * 1.25f);
				}

				const float bus3RevBase = isBreakdown_
					? std::max(isVisualizerMerge_ ? 0.72f : 0.52f, std::max(0.86f * tensionMixSmooth_, 0.78f * heavyDropMixSmooth_))
					: 0.26f;
				const float bus3DelBase = isBreakdown_
					? std::max(0.42f, 0.46f * heavyDropMixSmooth_)
					: 0.28f;
				const float bus3WetRev = bus3RevBase * busGain[3];
				const float bus3WetDel = bus3DelBase * busGain[3];
				reverbInL += bus3L * bus3WetRev;
				reverbInR += bus3R * bus3WetRev;
				delayInL += bus3L * bus3WetDel;
				delayInR += bus3R * bus3WetDel;
			}

			// 6. Algorithmic Stereo Reverb (8 damped parallel combs + 4 series allpass filters per channel)
			float revOutL = 0.0f, revOutR = 0.0f;
			{
				float lp = 0.0f, bp = 0.0f, hpL = 0.0f, hpR = 0.0f;
				fx_->reverbInputHpfL.Process(reverbInL, 185.0f, 0.707f, sr, lp, bp, hpL);
				fx_->reverbInputHpfR.Process(reverbInR, 185.0f, 0.707f, sr, lp, bp, hpR);

				const float roomFeedback = 0.80f + 0.11f * std::max(breakdownMixSmooth_, std::max(tensionMixSmooth_, heavyDropMixSmooth_)) + 0.02f * tensionMixSmooth_;
				const float damp = 0.30f;
				const float dampInv = 1.0f - damp;
				const float inMix = (hpL + hpR) * 0.09f;

				float accL = 0.0f;
				float accR = 0.0f;
				for (size_t i = 0u; i < 8u; ++i) {
					const size_t idxL = fx_->combIdxL[i];
					const float outL = fx_->combL[i][idxL];
					fx_->combDampL[i] = outL * dampInv + fx_->combDampL[i] * damp;
					fx_->combL[i][idxL] = inMix + hpL * 0.04f + fx_->combDampL[i] * roomFeedback;
					fx_->combIdxL[i] = (idxL + 1u) % fx_->combLenL[i];
					accL += outL;

					const size_t idxR = fx_->combIdxR[i];
					const float outR = fx_->combR[i][idxR];
					fx_->combDampR[i] = outR * dampInv + fx_->combDampR[i] * damp;
					fx_->combR[i][idxR] = inMix + hpR * 0.04f + fx_->combDampR[i] * roomFeedback;
					fx_->combIdxR[i] = (idxR + 1u) % fx_->combLenR[i];
					accR += outR;
				}

				for (size_t i = 0u; i < 4u; ++i) {
					const size_t idxL = fx_->apIdxL[i];
					const float bufL = fx_->apL[i][idxL];
					fx_->apL[i][idxL] = accL + bufL * 0.5f;
					accL = bufL - accL;
					fx_->apIdxL[i] = (idxL + 1u) % fx_->apLenL[i];

					const size_t idxR = fx_->apIdxR[i];
					const float bufR = fx_->apR[i][idxR];
					fx_->apR[i][idxR] = accR + bufR * 0.5f;
					accR = bufR - accR;
					fx_->apIdxR[i] = (idxR + 1u) % fx_->apLenR[i];
				}

				const float wetScale = 0.24f + 0.16f * std::max(breakdownMixSmooth_, heavyDropMixSmooth_) + 0.22f * tensionMixSmooth_;
				revOutL = accL * wetScale;
				revOutR = accR * wetScale;
			}

			// 7. Tempo-Synced Dotted-8th Stereo Ping-Pong Delay
			float delOutL = 0.0f, delOutR = 0.0f;
			{
				fx_->smoothDelayFrames += (targetDelayFrames - fx_->smoothDelayFrames) * 0.002f;
				const size_t dFrames = static_cast<size_t>(fx_->smoothDelayFrames);
				const size_t wPos = fx_->delayWritePos;
				const size_t rPos = (wPos + kMaxDelayFrames - dFrames) % kMaxDelayFrames;

				const float tapL = fx_->delayL[rPos];
				const float tapR = fx_->delayR[rPos];

				// Dark damping filter in feedback path
				fx_->delayLpStateL += (tapL - fx_->delayLpStateL) * 0.28f;
				fx_->delayLpStateR += (tapR - fx_->delayLpStateR) * 0.28f;

				const float fb = isBreakdown_ ? 0.44f : 0.34f;
				// Cross-coupled ping-pong write
				fx_->delayL[wPos] = delayInL + fx_->delayLpStateR * fb;
				fx_->delayR[wPos] = delayInR + fx_->delayLpStateL * fb;
				fx_->delayWritePos = (wPos + 1u) % kMaxDelayFrames;

				delOutL = tapL * 0.42f;
				delOutR = tapR * 0.42f;
			}

			// 8. Sum 4 Buses + FX One-Shots + Studio FX + Sub Release Punch
			float mixL = bus0L * busGain[0] + bus1L * busGain[1] + bus2L * busGain[2] + bus3L * busGain[3] + fxL + revOutL + delOutL;
			float mixR = bus0R * busGain[0] + bus1R * busGain[1] + bus2R * busGain[2] + bus3R * busGain[3] + fxR + revOutR + delOutR;

			// 9. Master Resonant DJ High-Pass Filter (Deck Slot 1)
			if (djHpfSweep01_ > 0.005f) {
				float lpL = 0.0f, bpL = 0.0f, hpL = 0.0f;
				float lpR = 0.0f, bpR = 0.0f, hpR = 0.0f;
				const float hpfQ = 1.6f + 1.4f * djHpfSweep01_;
				masterDjHpfL_.Process(mixL, djHpfCutoffHz_, hpfQ, sr, lpL, bpL, hpL);
				masterDjHpfR_.Process(mixR, djHpfCutoffHz_, hpfQ, sr, lpR, bpR, hpR);
				const float wetBlend = std::clamp(djHpfSweep01_ * 8.0f, 0.0f, 1.0f);
				mixL = mixL * (1.0f - wetBlend) + hpL * wetBlend;
				mixR = mixR * (1.0f - wetBlend) + hpR * wetBlend;
			} else {
				// Keep filter state tracking cleanly near zero without coloring dry low end
				float lpL = 0.0f, bpL = 0.0f, hpL = 0.0f;
				float lpR = 0.0f, bpR = 0.0f, hpR = 0.0f;
				masterDjHpfL_.Process(mixL, 25.0f, 0.707f, sr, lpL, bpL, hpL);
				masterDjHpfR_.Process(mixR, 25.0f, 0.707f, sr, lpR, bpR, hpR);
			}

			if (releasePunchActive_) {
				releasePunchPhase_ += static_cast<double>(releasePunchFreq_) * static_cast<double>(dt);
				if (releasePunchPhase_ >= 1.0) releasePunchPhase_ -= 1.0;
				releasePunchFreq_ = 46.0f + (releasePunchFreq_ - 46.0f) * std::exp(-dt * 26.0f);
				const float punch = std::sin(kTwoPi * static_cast<float>(releasePunchPhase_)) * releasePunchEnv_ * 0.42f;
				mixL += punch;
				mixR += punch;
				releasePunchEnv_ *= std::exp(-dt * 11.0f);
				if (releasePunchEnv_ < 0.002f) {
					releasePunchActive_ = false;
				}
			}

			// 10. Master Bus Glue & -0.5 dB Brickwall Safety Limiter
			mixL = BrickwallLimit(SoftKneeGlue(mixL * 0.92f));
			mixR = BrickwallLimit(SoftKneeGlue(mixR * 0.92f));

			outInterleavedStereo[frame * 2u] = mixL;
			outInterleavedStereo[frame * 2u + 1u] = mixR;
		}
	}

} // namespace audio
