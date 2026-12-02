#include "audio_engine/dsp_synth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		// Inharmonic metallic frequencies inspired by classic 808/909 hi-hat banks
		constexpr std::array<float, 6> kMetalHatFreqs = {
			205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f
		};

		float FlushDenormal(float x) noexcept {
			return (std::abs(x) < 1e-20f) ? 0.0f : x;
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

		float BleppedSaw(float phase, float dt) noexcept {
			float v = 2.0f * phase - 1.0f;
			v -= PolyBlep(phase, dt);
			return v;
		}

		float BleppedSquare(float phase, float dt) noexcept {
			float v = (phase < 0.5f) ? 1.0f : -1.0f;
			v += PolyBlep(phase, dt);
			float shifted = phase + 0.5f;
			if (shifted >= 1.0f) {
				shifted -= 1.0f;
			}
			v -= PolyBlep(shifted, dt);
			return v;
		}

		float TriangleWave(float phase) noexcept {
			return 1.0f - 4.0f * std::abs(phase - 0.5f);
		}

		float ExpDecayCoeff(float timeConstantSec, float sampleRate) noexcept {
			if (timeConstantSec <= 1e-5f || sampleRate <= 0.0f) {
				return 0.0f;
			}
			return std::exp(-1.0f / (timeConstantSec * sampleRate));
		}

		float WrapPhase(float phase) noexcept {
			if (phase >= 1.0f) {
				phase -= std::floor(phase);
			}
			return phase;
		}

	} // namespace

	StyleSoundProfile MakeDarkTechnoProfile() noexcept {
		return StyleSoundProfile{};
	}

	void DspSynth::SvfFilter::Reset() noexcept {
		ic1eq = 0.0f;
		ic2eq = 0.0f;
	}

	void DspSynth::SvfFilter::SetParams(float cutoffHz, float resonance, float sampleRate) noexcept {
		const float nyquistLimit = std::max(100.0f, sampleRate * 0.45f);
		const float fc = std::clamp(cutoffHz, 24.0f, nyquistLimit);
		const float res = std::clamp(resonance, 0.0f, 0.96f);
		const float g = std::tan(kPi * fc / sampleRate);
		k = 2.0f - 2.0f * res;
		a1 = 1.0f / (1.0f + g * (g + k));
		a2 = g * a1;
		a3 = g * a2;
	}

	void DspSynth::SvfFilter::Process(float in, float& outLow, float& outBand, float& outHigh) noexcept {
		const float v3 = in - ic2eq;
		const float v1 = a1 * ic1eq + a2 * v3;
		const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
		ic1eq = FlushDenormal(2.0f * v1 - ic1eq);
		ic2eq = FlushDenormal(2.0f * v2 - ic2eq);
		outLow = v2;
		outBand = v1;
		outHigh = in - k * v1 - v2;
	}

	DspSynth::DspSynth(int sampleRate)
		: sampleRate_(static_cast<float>((sampleRate > 8000) ? sampleRate : 44100)),
		  invSampleRate_(1.0f / sampleRate_),
		  delayBuffer_(std::make_unique<DelayBuffer>()) {
		profile_ = MakeDarkTechnoProfile();
		layerSmoothCoeff_ = 1.0f - ExpDecayCoeff(0.12f, sampleRate_);
		kickPulseDecayCoeff_ = ExpDecayCoeff(0.11f, sampleRate_);
		SetBpm(profile_.defaultBpm);
		Reset();
	}

	void DspSynth::Reset() noexcept {
		smoothedLayer_ = static_cast<float>(targetLayer_);
		coeffUpdateCounter_ = 0;

		kick_ = KickVoice{};
		snareClap_ = SnareClapVoice{};
		closedHat_ = HiHatVoice{};
		openHat_ = HiHatVoice{};
		whoosh_ = DashWhooshVoice{};
		bass_ = AcidBassVoice{};
		polyVoices_.fill(PolyVoice{});
		drone_ = DroneVoice{};
		breakdown_ = BreakdownState{};

		polyBusFilterL_.Reset();
		polyBusFilterR_.Reset();

		sidechainEnv_ = 0.0f;
		kickPulse_ = 0.0f;

		if (delayBuffer_ != nullptr) {
			delayBuffer_->left.fill(0.0f);
			delayBuffer_->right.fill(0.0f);
		}
		delayWriteIdx_ = 0;
		delayLpfL_ = 0.0f;
		delayLpfR_ = 0.0f;

		closedHat_.hpFilter.SetParams(profile_.hatHpHz, 0.2f, sampleRate_);
		openHat_.hpFilter.SetParams(profile_.hatHpHz * 0.92f, 0.2f, sampleRate_);
		UpdateBusFilters(smoothedLayer_ / 4.0f, 0.0f);
	}

	void DspSynth::SetProfile(const StyleSoundProfile& profile) noexcept {
		profile_ = profile;
		SetBpm(bpm_);
		closedHat_.hpFilter.SetParams(profile_.hatHpHz, 0.2f, sampleRate_);
		openHat_.hpFilter.SetParams(profile_.hatHpHz * 0.92f, 0.2f, sampleRate_);
	}

	void DspSynth::SetBpm(double bpm) noexcept {
		bpm_ = std::clamp(bpm, 40.0, 240.0);
		const float beatSec = static_cast<float>(60.0 / bpm_);
		const float relSec = std::max(0.03f, beatSec * profile_.sidechainReleaseBeats);
		sidechainDecayCoeff_ = ExpDecayCoeff(relSec * 0.42f, sampleRate_);
	}

	void DspSynth::SetIntensityLayer(uint8_t layer, bool snapSmoothing) noexcept {
		targetLayer_ = (layer > 4u) ? 4u : layer;
		if (snapSmoothing) {
			smoothedLayer_ = static_cast<float>(targetLayer_);
		}
	}

	float DspSynth::NextNoise() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = x;
		const float u = static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x00800000u);
		return u - 1.0f;
	}

	void DspSynth::TriggerDrum(uint8_t gmNote, uint8_t velocity) noexcept {
		if (velocity == 0u) {
			return;
		}
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.05f, 1.0f);

		switch (gmNote) {
		case music::kKick:
			kick_.active = true;
			kick_.phase = 0.0f;
			kick_.timeSec = 0.0f;
			kick_.ampEnv = 1.0f;
			kick_.velocity = velNorm;
			sidechainEnv_ = std::max(sidechainEnv_, velNorm);
			kickPulse_ = std::max(kickPulse_, velNorm);
			break;

		case music::kClap:
			snareClap_.active = true;
			snareClap_.kind = SnareClapVoice::Kind::Clap;
			snareClap_.timeSec = 0.0f;
			snareClap_.bodyPhase = 0.0f;
			snareClap_.velocity = velNorm;
			snareClap_.noiseFilter.Reset();
			snareClap_.noiseFilter.SetParams(1380.0f, 0.36f, sampleRate_);
			break;

		case music::kSnare:
		case music::kElectricSnare:
			snareClap_.active = true;
			snareClap_.kind = SnareClapVoice::Kind::Snare;
			snareClap_.timeSec = 0.0f;
			snareClap_.bodyPhase = 0.0f;
			snareClap_.velocity = velNorm;
			snareClap_.noiseFilter.Reset();
			snareClap_.noiseFilter.SetParams(2400.0f, 0.25f, sampleRate_);
			break;

		case music::kRimshot:
			snareClap_.active = true;
			snareClap_.kind = SnareClapVoice::Kind::Rimshot;
			snareClap_.timeSec = 0.0f;
			snareClap_.bodyPhase = 0.0f;
			snareClap_.bodyPhase2 = 0.0f;
			snareClap_.velocity = velNorm;
			break;

		case music::kClosedHat:
			closedHat_.active = true;
			closedHat_.isOpen = false;
			closedHat_.isCymbal = false;
			closedHat_.env = 1.0f;
			closedHat_.velocity = velNorm;
			closedHat_.decayCoeff = ExpDecayCoeff(0.014f + 0.018f * velNorm, sampleRate_);
			closedHat_.hpFilter.SetParams(profile_.hatHpHz, 0.22f, sampleRate_);
			// Closed hat cleanly chokes open hat
			openHat_.active = false;
			openHat_.env = 0.0f;
			break;

		case music::kOpenHat:
			openHat_.active = true;
			openHat_.isOpen = true;
			openHat_.isCymbal = false;
			openHat_.env = 1.0f;
			openHat_.velocity = velNorm;
			openHat_.decayCoeff = ExpDecayCoeff(0.070f + 0.055f * velNorm, sampleRate_);
			openHat_.hpFilter.SetParams(profile_.hatHpHz * 0.90f, 0.24f, sampleRate_);
			break;

		case music::kCrash:
		case music::kRide:
			openHat_.active = true;
			openHat_.isOpen = true;
			openHat_.isCymbal = true;
			openHat_.env = 1.0f;
			openHat_.velocity = velNorm;
			openHat_.decayCoeff = ExpDecayCoeff((gmNote == music::kCrash) ? 0.34f : 0.16f, sampleRate_);
			openHat_.hpFilter.SetParams(4600.0f, 0.18f, sampleRate_);
			break;

		default:
			break;
		}
	}

	void DspSynth::NoteOn(uint8_t channel, uint8_t midiNote, uint8_t velocity) noexcept {
		if (velocity == 0u) {
			NoteOff(channel, midiNote);
			return;
		}

		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.05f, 1.0f);
		const float freqHz = static_cast<float>(music::MidiToFreqHz(clampedNote));

		if (channel == 0u) {
			// Monophonic Acid / Sub Bass with portamento glide when legato
			const bool wasActive = (bass_.stage != AcidBassVoice::Stage::Idle && bass_.ampEnv > 0.05f);
			bass_.currentNote = clampedNote;
			bass_.targetFreqHz = freqHz;
			if (!wasActive) {
				bass_.currentFreqHz = freqHz;
				bass_.subPhase = 0.0f;
				bass_.oscPhase = 0.0f;
				bass_.svf.Reset();
			}
			bass_.stage = AcidBassVoice::Stage::Attack;
			bass_.filterEnv = 1.0f;
			bass_.velocity = velNorm;
			bass_.accent = (velocity >= 100u) ? std::clamp((static_cast<float>(velocity) - 96.0f) / 31.0f, 0.0f, 1.0f) : 0.0f;
			return;
		}

		// Polyphonic Supersaw / Dark Pluck (Channels 1 & 2)
		PolyVoice* chosen = nullptr;
		uint64_t oldestOrder = UINT64_MAX;
		PolyVoice* oldestVoice = &polyVoices_[0];

		for (PolyVoice& v : polyVoices_) {
			if (v.stage != PolyVoice::Stage::Idle && v.channel == channel && v.note == clampedNote) {
				chosen = &v;
				break;
			}
			if (v.stage == PolyVoice::Stage::Idle && chosen == nullptr) {
				chosen = &v;
			}
			if (v.ageOrder < oldestOrder) {
				oldestOrder = v.ageOrder;
				oldestVoice = &v;
			}
		}

		if (chosen == nullptr) {
			chosen = oldestVoice;
		}

		chosen->stage = PolyVoice::Stage::Attack;
		chosen->channel = channel;
		chosen->note = clampedNote;
		chosen->ageOrder = ++voiceOrderCounter_;
		chosen->baseFreqHz = freqHz;
		chosen->phases = { 0.0f, 0.33f, 0.67f };
		chosen->ampEnv = 0.0f;
		chosen->filterEnv = 1.0f;
		chosen->velocity = velNorm;
		// Alternate subtle stereo pan per note for wide chord stabs and arps
		const int panIndex = static_cast<int>(clampedNote % 5u) - 2;
		chosen->pan = static_cast<float>(panIndex) * 0.22f;
	}

	void DspSynth::NoteOff(uint8_t channel, uint8_t midiNote) noexcept {
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);

		if (channel == 0u) {
			if (bass_.stage != AcidBassVoice::Stage::Idle && bass_.currentNote == clampedNote) {
				bass_.stage = AcidBassVoice::Stage::Release;
			}
			return;
		}

		for (PolyVoice& v : polyVoices_) {
			if (v.stage != PolyVoice::Stage::Idle && v.channel == channel && v.note == clampedNote) {
				v.stage = PolyVoice::Stage::Release;
			}
		}
	}

	void DspSynth::AllNotesOff() noexcept {
		if (bass_.stage != AcidBassVoice::Stage::Idle) {
			bass_.stage = AcidBassVoice::Stage::Release;
		}
		for (PolyVoice& v : polyVoices_) {
			if (v.stage != PolyVoice::Stage::Idle) {
				v.stage = PolyVoice::Stage::Release;
			}
		}
		drone_.active = false;
	}

	void DspSynth::SetDroneChord(bool active, music::Key key, int chordDegree, float swellTarget) noexcept {
		const music::Chord chord = music::BuildDiatonicChord(key, chordDegree, 3, true);
		std::array<uint8_t, 4> notes{};
		const uint8_t count = (chord.count < 4u) ? chord.count : 4u;
		for (uint8_t i = 0; i < count; ++i) {
			notes[i] = chord.notes[i];
		}
		SetDroneState(active, notes, count, swellTarget);
	}

	void DspSynth::SetDroneState(bool active, const std::array<uint8_t, 4>& midiNotes, uint8_t noteCount, float swellTarget) noexcept {
		drone_.active = active;
		drone_.targetSwell = active ? std::clamp(swellTarget, 0.0f, 1.0f) : 0.0f;
		if (!active) {
			return;
		}

		const uint8_t clampedCount = std::clamp<uint8_t>(noteCount, 1u, 4u);
		const bool snapFreqs = (drone_.ampEnv < 1e-4f);
		drone_.noteCount = clampedCount;
		for (uint8_t i = 0; i < clampedCount; ++i) {
			const uint8_t n = music::ClampMidiNote(midiNotes[i]);
			const float hz = static_cast<float>(music::MidiToFreqHz(n));
			drone_.targetFreqsHz[i] = hz;
			if (snapFreqs) {
				drone_.currentFreqsHz[i] = hz;
			}
		}
		if (snapFreqs) {
			drone_.svfL.Reset();
			drone_.svfR.Reset();
		}
	}

	void DspSynth::TriggerBreakdown() noexcept {
		breakdown_.active = true;
		breakdown_.phase = kBreakdownPhaseTension;
		breakdown_.elapsedBeats = 0.0;
		breakdown_.nextRollBeat = 0.0;
		breakdown_.rollStepCount = 0u;
		breakdown_.riserFilter.Reset();
		breakdown_.riserFilter.SetParams(220.0f, 0.60f, sampleRate_);
		drone_.active = false;
	}

	void DspSynth::CancelBreakdown() noexcept {
		breakdown_.active = false;
		breakdown_.phase = kBreakdownPhaseNone;
		breakdown_.elapsedBeats = 0.0;
		breakdown_.nextRollBeat = 0.0;
		breakdown_.rollStepCount = 0u;
	}

	float DspSynth::BreakdownProgress() const noexcept {
		if (!breakdown_.active) {
			return 0.0f;
		}
		if (breakdown_.phase == kBreakdownPhaseTension) {
			return std::clamp(static_cast<float>(breakdown_.elapsedBeats / 8.0), 0.0f, 1.0f);
		}
		if (breakdown_.phase == kBreakdownPhaseDrop) {
			return std::clamp(static_cast<float>((breakdown_.elapsedBeats - 8.0) / 24.0), 0.0f, 1.0f);
		}
		return 0.0f;
	}

	void DspSynth::TriggerDashWhoosh(bool onBeat) noexcept {
		whoosh_.active = true;
		whoosh_.onBeat = onBeat;
		whoosh_.timeSec = 0.0f;
		whoosh_.durationSec = onBeat ? 0.21f : 0.16f;
		whoosh_.bpFilter.Reset();
		whoosh_.bpFilter.SetParams(onBeat ? 1400.0f : 950.0f, 0.55f, sampleRate_);
	}

	float DspSynth::RenderKick() noexcept {
		if (!kick_.active) {
			return 0.0f;
		}

		const float t = kick_.timeSec;
		const float pitchEnv = std::exp(-t / std::max(0.004f, profile_.kickPitchDecaySec));
		const float freqHz = profile_.kickEndHz + (profile_.kickStartHz - profile_.kickEndHz) * pitchEnv;

		kick_.phase = WrapPhase(kick_.phase + freqHz * invSampleRate_);
		const float body = std::sin(kTwoPi * kick_.phase);

		// Short punchy transient click (< 4 ms)
		const float clickEnv = std::exp(-t / 0.0018f);
		const float click = (std::sin(kTwoPi * WrapPhase(kick_.phase * 3.5f)) + 0.5f * NextNoise()) * clickEnv * profile_.kickClickGain;

		kick_.ampEnv *= ExpDecayCoeff(profile_.kickAmpDecaySec * 0.35f, sampleRate_);
		kick_.timeSec += invSampleRate_;

		if (kick_.timeSec > 0.55f || kick_.ampEnv < 1e-4f) {
			kick_.active = false;
			kick_.ampEnv = 0.0f;
		}

		const float raw = (body * kick_.ampEnv + click) * kick_.velocity;
		return std::tanh(raw * profile_.kickDrive) * profile_.kickLevel;
	}

	float DspSynth::RenderSnareClap() noexcept {
		if (!snareClap_.active) {
			return 0.0f;
		}

		const float t = snareClap_.timeSec;
		float out = 0.0f;

		if (snareClap_.kind == SnareClapVoice::Kind::Clap) {
			// 4-tap staggered clap transient + decaying filtered noise tail
			float clapEnv = 0.0f;
			constexpr std::array<float, 4> kTapOffsets = { 0.0f, 0.011f, 0.022f, 0.034f };
			for (size_t i = 0; i < kTapOffsets.size(); ++i) {
				const float dt = t - kTapOffsets[i];
				if (dt >= 0.0f && dt < 0.014f) {
					const float burst = std::exp(-dt / 0.0045f);
					if (burst > clapEnv) {
						clapEnv = burst;
					}
				}
			}
			const float tailDt = std::max(0.0f, t - 0.032f);
			const float tailEnv = (t >= 0.032f) ? (0.55f * std::exp(-tailDt / 0.065f)) : 0.0f;
			const float env = std::max(clapEnv, tailEnv);

			float low = 0.0f;
			float band = 0.0f;
			float high = 0.0f;
			snareClap_.noiseFilter.Process(NextNoise(), low, band, high);

			snareClap_.bodyPhase = WrapPhase(snareClap_.bodyPhase + 185.0f * invSampleRate_);
			const float body = std::sin(kTwoPi * snareClap_.bodyPhase) * std::exp(-t / 0.028f) * 0.30f;

			out = (band * 1.45f * env + body) * snareClap_.velocity * profile_.snareClapLevel;
			if (t > 0.28f) {
				snareClap_.active = false;
			}
		} else if (snareClap_.kind == SnareClapVoice::Kind::Snare) {
			const float bodyFreq = 140.0f + 90.0f * std::exp(-t / 0.018f);
			snareClap_.bodyPhase = WrapPhase(snareClap_.bodyPhase + bodyFreq * invSampleRate_);
			const float body = std::sin(kTwoPi * snareClap_.bodyPhase) * std::exp(-t / 0.045f) * 0.65f;

			float low = 0.0f;
			float band = 0.0f;
			float high = 0.0f;
			snareClap_.noiseFilter.Process(NextNoise(), low, band, high);
			const float noiseEnv = std::exp(-t / 0.075f);
			out = (body + (band + 0.5f * high) * noiseEnv * 1.15f) * snareClap_.velocity * profile_.snareClapLevel;
			if (t > 0.24f) {
				snareClap_.active = false;
			}
		} else {
			// Rimshot: tight resonant ping + short click
			snareClap_.bodyPhase = WrapPhase(snareClap_.bodyPhase + 820.0f * invSampleRate_);
			snareClap_.bodyPhase2 = WrapPhase(snareClap_.bodyPhase2 + 1645.0f * invSampleRate_);
			const float ping = (0.65f * std::sin(kTwoPi * snareClap_.bodyPhase) +
								0.35f * std::sin(kTwoPi * snareClap_.bodyPhase2)) *
							   std::exp(-t / 0.016f);
			out = ping * snareClap_.velocity * profile_.snareClapLevel * 0.85f;
			if (t > 0.08f) {
				snareClap_.active = false;
			}
		}

		snareClap_.timeSec += invSampleRate_;
		return std::tanh(out);
	}

	float DspSynth::RenderHiHat(HiHatVoice& hat) noexcept {
		if (!hat.active) {
			return 0.0f;
		}

		float metalSum = 0.0f;
		for (size_t i = 0; i < kMetalHatFreqs.size(); ++i) {
			hat.metalPhases[i] = WrapPhase(hat.metalPhases[i] + kMetalHatFreqs[i] * invSampleRate_);
			metalSum += (hat.metalPhases[i] < 0.5f) ? 1.0f : -1.0f;
		}
		metalSum *= (1.0f / 6.0f);

		const float exciter = 0.62f * metalSum + 0.38f * NextNoise();
		float low = 0.0f;
		float band = 0.0f;
		float high = 0.0f;
		hat.hpFilter.Process(exciter, low, band, high);

		const float levelMul = hat.isCymbal ? 0.72f : 1.0f;
		const float out = high * hat.env * hat.velocity * profile_.hatLevel * levelMul;

		hat.env *= hat.decayCoeff;
		if (hat.env < 1e-4f) {
			hat.active = false;
			hat.env = 0.0f;
		}
		return out;
	}

	float DspSynth::RenderDashWhoosh() noexcept {
		if (!whoosh_.active) {
			return 0.0f;
		}

		const float normT = std::clamp(whoosh_.timeSec / whoosh_.durationSec, 0.0f, 1.0f);
		const float env = std::sin(kPi * normT);
		const float sweepHz = whoosh_.onBeat
			? (520.0f + 2200.0f * env)
			: (420.0f + 1200.0f * env);
		whoosh_.bpFilter.SetParams(sweepHz, 0.45f, sampleRate_);

		float low = 0.0f;
		float band = 0.0f;
		float high = 0.0f;
		whoosh_.bpFilter.Process(NextNoise(), low, band, high);

		whoosh_.timeSec += invSampleRate_;
		if (whoosh_.timeSec >= whoosh_.durationSec) {
			whoosh_.active = false;
		}
		return band * env * (whoosh_.onBeat ? 0.22f : 0.14f);
	}

	float DspSynth::RenderAcidBass(float layerNorm, bool updateFilterCoeffs, float cutoffBoostHz) noexcept {
		if (bass_.stage == AcidBassVoice::Stage::Idle) {
			return 0.0f;
		}

		// Smooth portamento glide
		const float glideCoeff = 1.0f - ExpDecayCoeff(profile_.bassGlideSec * 0.4f, sampleRate_);
		bass_.currentFreqHz += glideCoeff * (bass_.targetFreqHz - bass_.currentFreqHz);

		// Sub sine locked cleanly to sub-bass octave (roughly 35..110 Hz)
		float subFreq = bass_.currentFreqHz;
		while (subFreq > 110.0f) {
			subFreq *= 0.5f;
		}

		const float oscDt = bass_.currentFreqHz * invSampleRate_;
		const float subDt = subFreq * invSampleRate_;
		bass_.subPhase = WrapPhase(bass_.subPhase + subDt);
		bass_.oscPhase = WrapPhase(bass_.oscPhase + oscDt);

		const float subSine = std::sin(kTwoPi * bass_.subPhase);
		const float saw = BleppedSaw(bass_.oscPhase, oscDt);
		const float sqr = BleppedSquare(bass_.oscPhase, oscDt);
		const float oscMix = profile_.bassSubMix * subSine +
							 profile_.bassSawMix * saw +
							 profile_.bassSquareMix * sqr;

		// Amp ADSR
		const float attackStep = invSampleRate_ / 0.004f;
		const float releaseCoeff = ExpDecayCoeff(0.055f, sampleRate_);
		if (bass_.stage == AcidBassVoice::Stage::Attack) {
			bass_.ampEnv += attackStep;
			if (bass_.ampEnv >= 1.0f) {
				bass_.ampEnv = 1.0f;
				bass_.stage = AcidBassVoice::Stage::Sustain;
			}
		} else if (bass_.stage == AcidBassVoice::Stage::Release) {
			bass_.ampEnv *= releaseCoeff;
			if (bass_.ampEnv < 1e-4f) {
				bass_.ampEnv = 0.0f;
				bass_.stage = AcidBassVoice::Stage::Idle;
				return 0.0f;
			}
		}

		// Exponential filter decay envelope
		bass_.filterEnv *= ExpDecayCoeff(profile_.bassEnvDecaySec * (1.0f + 0.35f * bass_.accent), sampleRate_);

		if (updateFilterCoeffs) {
			const float baseCutoff = profile_.bassCutoffMinHz *
									 std::pow(profile_.bassCutoffMaxHz / profile_.bassCutoffMinHz, layerNorm);
			const float envCutoff = profile_.bassEnvDepthHz * bass_.filterEnv * (0.65f + 0.65f * bass_.accent + 0.35f * layerNorm);
			const float cutoffHz = std::clamp(baseCutoff + envCutoff + cutoffBoostHz, 80.0f, 12000.0f);
			const float res = std::clamp(profile_.bassResonance + 0.14f * bass_.accent, 0.1f, 0.90f);
			bass_.svf.SetParams(cutoffHz, res, sampleRate_);
		}

		float low = 0.0f;
		float band = 0.0f;
		float high = 0.0f;
		bass_.svf.Process(oscMix, low, band, high);

		const float driven = std::tanh(low * (profile_.bassDrive + 0.7f * bass_.accent));
		return driven * bass_.ampEnv * bass_.velocity * profile_.bassLevel;
	}

	void DspSynth::RenderPolyVoices(float& outDryL,
									float& outDryR,
									float& outSendL,
									float& outSendR,
									float& outPeakEnv) noexcept {
		outDryL = 0.0f;
		outDryR = 0.0f;
		outSendL = 0.0f;
		outSendR = 0.0f;
		outPeakEnv = 0.0f;

		const float detuneRatio = std::pow(2.0f, profile_.polyDetuneCents / 1200.0f);
		const float invDetuneRatio = 1.0f / detuneRatio;
		const float spread = std::clamp(profile_.polyStereoSpread, 0.0f, 1.0f);

		const float leadAttack = invSampleRate_ / 0.005f;
		const float padAttack = invSampleRate_ / 0.014f;
		const float leadDecayCoeff = ExpDecayCoeff(0.14f, sampleRate_);
		const float padDecayCoeff = ExpDecayCoeff(0.28f, sampleRate_);
		const float leadReleaseCoeff = ExpDecayCoeff(0.11f, sampleRate_);
		const float padReleaseCoeff = ExpDecayCoeff(0.24f, sampleRate_);
		const float filterDecayCoeff = ExpDecayCoeff(0.18f, sampleRate_);

		for (PolyVoice& v : polyVoices_) {
			if (v.stage == PolyVoice::Stage::Idle) {
				continue;
			}

			const bool isPad = (v.channel == 2u);
			const float attackStep = isPad ? padAttack : leadAttack;
			const float decayCoeff = isPad ? padDecayCoeff : leadDecayCoeff;
			const float releaseCoeff = isPad ? padReleaseCoeff : leadReleaseCoeff;
			const float sustainLevel = isPad ? 0.62f : 0.22f;

			switch (v.stage) {
			case PolyVoice::Stage::Attack:
				v.ampEnv += attackStep;
				if (v.ampEnv >= 1.0f) {
					v.ampEnv = 1.0f;
					v.stage = PolyVoice::Stage::Decay;
				}
				break;
			case PolyVoice::Stage::Decay:
				v.ampEnv = sustainLevel + (v.ampEnv - sustainLevel) * decayCoeff;
				if (v.ampEnv <= sustainLevel + 0.005f) {
					v.ampEnv = sustainLevel;
					v.stage = PolyVoice::Stage::Sustain;
				}
				break;
			case PolyVoice::Stage::Sustain:
				v.ampEnv = sustainLevel;
				break;
			case PolyVoice::Stage::Release:
				v.ampEnv *= releaseCoeff;
				if (v.ampEnv < 1e-4f) {
					v.ampEnv = 0.0f;
					v.stage = PolyVoice::Stage::Idle;
					continue;
				}
				break;
			case PolyVoice::Stage::Idle:
				continue;
			}

			v.filterEnv *= filterDecayCoeff;
			if (v.filterEnv > outPeakEnv) {
				outPeakEnv = v.filterEnv;
			}

			const float dtCenter = v.baseFreqHz * invSampleRate_;
			const float dtDown = dtCenter * invDetuneRatio;
			const float dtUp = dtCenter * detuneRatio;

			v.phases[0] = WrapPhase(v.phases[0] + dtCenter);
			v.phases[1] = WrapPhase(v.phases[1] + dtDown);
			v.phases[2] = WrapPhase(v.phases[2] + dtUp);

			const float s0 = BleppedSaw(v.phases[0], dtCenter);
			const float s1 = BleppedSaw(v.phases[1], dtDown);
			const float s2 = BleppedSaw(v.phases[2], dtUp);

			// Stereo supersaw spread: center osc balanced, detuned saws spread L/R
			const float voiceL = (0.44f * s0 + 0.44f * (1.0f + spread * 0.55f) * s1 + 0.44f * (1.0f - spread * 0.55f) * s2) * 0.48f;
			const float voiceR = (0.44f * s0 + 0.44f * (1.0f - spread * 0.55f) * s1 + 0.44f * (1.0f + spread * 0.55f) * s2) * 0.48f;

			const float panL = std::clamp(1.0f - v.pan, 0.25f, 1.35f);
			const float panR = std::clamp(1.0f + v.pan, 0.25f, 1.35f);
			const float level = isPad ? profile_.polyPadLevel : profile_.polyLeadLevel;
			const float gain = v.ampEnv * v.velocity * level;

			const float gL = voiceL * gain * panL;
			const float gR = voiceR * gain * panR;

			outDryL += gL;
			outDryR += gR;

			const float sendAmt = isPad ? profile_.delaySendPad : profile_.delaySendLead;
			outSendL += gL * sendAmt;
			outSendR += gR * sendAmt;
		}
	}

	void DspSynth::RenderDroneVoice(float& outDryL,
									float& outDryR,
									float& outSendL,
									float& outSendR,
									bool updateFilterCoeffs) noexcept {
		outDryL = 0.0f;
		outDryR = 0.0f;
		outSendL = 0.0f;
		outSendR = 0.0f;

		if (drone_.active) {
			const float attackCoeff = 1.0f - ExpDecayCoeff(0.085f, sampleRate_);
			drone_.ampEnv += attackCoeff * (1.0f - drone_.ampEnv);
			const float swellCoeff = 1.0f - ExpDecayCoeff(0.070f, sampleRate_);
			drone_.smoothedSwell += swellCoeff * (drone_.targetSwell - drone_.smoothedSwell);
		} else {
			const float releaseCoeff = ExpDecayCoeff(0.12f, sampleRate_);
			drone_.ampEnv *= releaseCoeff;
			drone_.smoothedSwell *= releaseCoeff;
			if (drone_.ampEnv < 1e-5f) {
				drone_.ampEnv = 0.0f;
				drone_.smoothedSwell = 0.0f;
				return;
			}
		}

		if (drone_.noteCount == 0u) {
			return;
		}

		// Smooth frequency glide (~35 ms) when shifting chord degrees mid-tunnel
		const float glideCoeff = 1.0f - ExpDecayCoeff(0.035f, sampleRate_);
		const float detuneRatio = std::pow(2.0f, 9.0f / 1200.0f);
		const float invDetuneRatio = 1.0f / detuneRatio;

		float sumL = 0.0f;
		float sumR = 0.0f;
		const uint8_t count = std::min<uint8_t>(drone_.noteCount, 4u);
		for (uint8_t n = 0; n < count; ++n) {
			drone_.currentFreqsHz[n] += glideCoeff * (drone_.targetFreqsHz[n] - drone_.currentFreqsHz[n]);
			const float baseHz = drone_.currentFreqsHz[n];
			const float dtL = (baseHz * invDetuneRatio) * invSampleRate_;
			const float dtR = (baseHz * detuneRatio) * invSampleRate_;

			drone_.oscPhases[n][0] = WrapPhase(drone_.oscPhases[n][0] + dtL);
			drone_.oscPhases[n][1] = WrapPhase(drone_.oscPhases[n][1] + dtR);

			const float sawL = BleppedSaw(drone_.oscPhases[n][0], dtL);
			const float sawR = BleppedSaw(drone_.oscPhases[n][1], dtR);
			const float triL = TriangleWave(drone_.oscPhases[n][0]);
			const float triR = TriangleWave(drone_.oscPhases[n][1]);

			const float mixL = 0.62f * sawL + 0.38f * triL;
			const float mixR = 0.62f * sawR + 0.38f * triR;
			sumL += mixL;
			sumR += mixR;
		}

		const float invCount = 1.0f / static_cast<float>(count);
		sumL *= invCount;
		sumR *= invCount;

		// Sub-octave sine anchored to root note
		float subHz = drone_.currentFreqsHz[0] * 0.5f;
		while (subHz > 110.0f) {
			subHz *= 0.5f;
		}
		drone_.subPhase = WrapPhase(drone_.subPhase + subHz * invSampleRate_);
		const float sub = std::sin(kTwoPi * drone_.subPhase) * 0.35f;

		drone_.lfoPhase = WrapPhase(drone_.lfoPhase + 0.28f * invSampleRate_);
		const float lfo = 0.5f + 0.5f * std::sin(kTwoPi * drone_.lfoPhase);

		if (updateFilterCoeffs) {
			const float swell = std::clamp(drone_.smoothedSwell, 0.0f, 1.0f);
			const float cutoffHz = 380.0f + swell * 2900.0f + drone_.ampEnv * 520.0f + lfo * 420.0f;
			const float res = 0.42f + 0.14f * swell;
			drone_.svfL.SetParams(cutoffHz, res, sampleRate_);
			drone_.svfR.SetParams(cutoffHz * 1.03f, res, sampleRate_);
		}

		float lowL = 0.0f;
		float bandL = 0.0f;
		float highL = 0.0f;
		float lowR = 0.0f;
		float bandR = 0.0f;
		float highR = 0.0f;
		drone_.svfL.Process(sumL + sub, lowL, bandL, highL);
		drone_.svfR.Process(sumR + sub, lowR, bandR, highR);

		const float gain = drone_.ampEnv * (0.28f + 0.20f * drone_.smoothedSwell);
		outDryL = std::tanh((lowL + 0.12f * bandL) * 1.35f) * gain;
		outDryR = std::tanh((lowR + 0.12f * bandR) * 1.35f) * gain;
		outSendL = outDryL * 0.25f;
		outSendR = outDryR * 0.25f;
	}

	float DspSynth::RenderBreakdownRiser(bool updateFilterCoeffs) noexcept {
		if (!breakdown_.active || breakdown_.phase != kBreakdownPhaseTension) {
			return 0.0f;
		}
		const float p = BreakdownProgress();
		if (updateFilterCoeffs) {
			const float sweepHz = 220.0f * std::pow(9600.0f / 220.0f, p);
			breakdown_.riserFilter.SetParams(sweepHz, 0.60f, sampleRate_);
		}
		float low = 0.0f;
		float band = 0.0f;
		float high = 0.0f;
		breakdown_.riserFilter.Process(NextNoise(), low, band, high);

		float breathTail = 1.0f;
		if (p > 0.96f) {
			breathTail = std::clamp((1.0f - p) / 0.04f, 0.0f, 1.0f);
		}
		const float env = (0.08f + p * p * 0.44f) * breathTail;
		return (band * 0.85f + low * 0.25f) * env;
	}

	void DspSynth::UpdateBreakdownState() noexcept {
		if (!breakdown_.active) {
			return;
		}

		const double beatsPerSample = bpm_ / (60.0 * static_cast<double>(sampleRate_));
		breakdown_.elapsedBeats += beatsPerSample;

		if (breakdown_.elapsedBeats < 8.0) {
			breakdown_.phase = kBreakdownPhaseTension;
			// Accelerating snare/hat roll across 2 bars (8 beats)
			if (breakdown_.elapsedBeats < 7.75 && breakdown_.elapsedBeats >= breakdown_.nextRollBeat) {
				const double b = breakdown_.elapsedBeats;
				double interval = 0.5;
				uint8_t snareVel = 70u;
				if (b < 4.0) {
					interval = 0.5;
					snareVel = static_cast<uint8_t>(60.0 + (b / 4.0) * 28.0);
				} else if (b < 6.5) {
					interval = 0.25;
					snareVel = static_cast<uint8_t>(88.0 + ((b - 4.0) / 2.5) * 26.0);
				} else {
					interval = 0.125;
					snareVel = static_cast<uint8_t>(110.0 + ((b - 6.5) / 1.25) * 15.0);
				}
				TriggerDrum(music::kSnare, snareVel);
				if ((breakdown_.rollStepCount & 1u) == 0u) {
					TriggerDrum(music::kClosedHat, static_cast<uint8_t>(std::min<int>(120, snareVel + 6)));
				}
				breakdown_.nextRollBeat += interval;
				++breakdown_.rollStepCount;
			}
		} else if (breakdown_.elapsedBeats < 32.0) {
			if (breakdown_.phase != kBreakdownPhaseDrop) {
				breakdown_.phase = kBreakdownPhaseDrop;
				// Slam into the 6-bar chaotic drop climax
				TriggerDrum(music::kKick, 127u);
				TriggerDrum(music::kCrash, 118u);
			}
		} else {
			CancelBreakdown();
		}
	}

	void DspSynth::UpdateBusFilters(float layerNorm, float peakPolyEnv) noexcept {
		const float clampedLayer = std::clamp(layerNorm, 0.0f, 1.0f);
		float baseCutoff = profile_.polyCutoffMinHz *
						   std::pow(profile_.polyCutoffMaxHz / profile_.polyCutoffMinHz, clampedLayer);
		float envBoost = profile_.polyEnvDepthHz * peakPolyEnv * (0.35f + 0.65f * clampedLayer);
		float res = profile_.polyResonance;

		if (breakdown_.active) {
			if (breakdown_.phase == kBreakdownPhaseTension) {
				const float p = BreakdownProgress();
				if (p < 0.25f) {
					const float dipT = p / 0.25f;
					baseCutoff = baseCutoff * (1.0f - dipT) + 320.0f * dipT;
				} else {
					const float riseT = (p - 0.25f) / 0.75f;
					baseCutoff = 320.0f * std::pow(13500.0f / 320.0f, riseT);
				}
				res = std::clamp(res + 0.24f, 0.1f, 0.85f);
			} else if (breakdown_.phase == kBreakdownPhaseDrop) {
				baseCutoff = std::max(baseCutoff, 8500.0f);
				envBoost *= 1.35f;
			}
		}

		const float cutoffHz = std::clamp(baseCutoff + envBoost, 120.0f, 15000.0f);
		polyBusFilterL_.SetParams(cutoffHz, res, sampleRate_);
		polyBusFilterR_.SetParams(cutoffHz, res, sampleRate_);
	}

	void DspSynth::Render(float* outStereo, uint32_t frameCount) noexcept {
		if (outStereo == nullptr || frameCount == 0u) {
			return;
		}

		const float beatSec = static_cast<float>(60.0 / bpm_);
		const size_t delaySamples = std::clamp(
			static_cast<size_t>(std::lround(beatSec * profile_.delayBeats * sampleRate_)),
			size_t{ 64 },
			kMaxDelaySamples - 1u);
		const float delayLpfCoeff = 1.0f - std::exp(-kTwoPi * profile_.delayHighCutHz * invSampleRate_);
		const float targetLayerFloat = static_cast<float>(targetLayer_);

		for (uint32_t i = 0; i < frameCount; ++i) {
			UpdateBreakdownState();

			smoothedLayer_ += layerSmoothCoeff_ * (targetLayerFloat - smoothedLayer_);
			const float layerNorm = std::clamp(smoothedLayer_ / 4.0f, 0.0f, 1.0f);
			const bool updateCoeffs = ((coeffUpdateCounter_++ & 7u) == 0u);
			const bool inDrop = (breakdown_.active && breakdown_.phase == kBreakdownPhaseDrop);

			// 1. Drums + Whoosh + Breakdown Riser
			const float kick = RenderKick();
			const float snareClap = RenderSnareClap();
			const float hats = RenderHiHat(closedHat_) + RenderHiHat(openHat_);
			const float whoosh = RenderDashWhoosh();
			const float riser = RenderBreakdownRiser(updateCoeffs);

			// 2. Acid / Sub Bass
			const float bassBoostHz = inDrop ? 1400.0f : 0.0f;
			const float bass = RenderAcidBass(layerNorm, updateCoeffs, bassBoostHz);

			// 3. Polyphonic Supersaw / Pluck Voices & Continuous Stereo Drone Pad
			float polyDryL = 0.0f;
			float polyDryR = 0.0f;
			float delaySendL = 0.0f;
			float delaySendR = 0.0f;
			float peakPolyEnv = 0.0f;
			RenderPolyVoices(polyDryL, polyDryR, delaySendL, delaySendR, peakPolyEnv);

			float droneDryL = 0.0f;
			float droneDryR = 0.0f;
			float droneSendL = 0.0f;
			float droneSendR = 0.0f;
			RenderDroneVoice(droneDryL, droneDryR, droneSendL, droneSendR, updateCoeffs);
			delaySendL += droneSendL;
			delaySendR += droneSendR;

			if (updateCoeffs) {
				UpdateBusFilters(layerNorm, peakPolyEnv);
			}

			float polyLowL = 0.0f;
			float polyBandL = 0.0f;
			float polyHighL = 0.0f;
			float polyLowR = 0.0f;
			float polyBandR = 0.0f;
			float polyHighR = 0.0f;
			polyBusFilterL_.Process(polyDryL, polyLowL, polyBandL, polyHighL);
			polyBusFilterR_.Process(polyDryR, polyLowR, polyBandR, polyHighR);

			// 4. Dotted-8th Tempo-Synced Stereo Ping-Pong Delay
			float delayOutL = 0.0f;
			float delayOutR = 0.0f;
			if (delayBuffer_ != nullptr) {
				const size_t readIdx = (delayWriteIdx_ + kMaxDelaySamples - delaySamples) % kMaxDelaySamples;
				const float tapL = delayBuffer_->left[readIdx];
				const float tapR = delayBuffer_->right[readIdx];

				// High-cut feedback loop (ping-pong cross-feed)
				delayLpfL_ = FlushDenormal(delayLpfL_ + delayLpfCoeff * (tapR - delayLpfL_));
				delayLpfR_ = FlushDenormal(delayLpfR_ + delayLpfCoeff * (tapL - delayLpfR_));

				const float sendMono = 0.5f * (delaySendL + delaySendR);
				delayBuffer_->left[delayWriteIdx_] = FlushDenormal(sendMono * 0.85f + delayLpfL_ * profile_.delayFeedback);
				delayBuffer_->right[delayWriteIdx_] = FlushDenormal(delaySendR * 0.35f + delayLpfR_ * profile_.delayFeedback);

				delayWriteIdx_ = (delayWriteIdx_ + 1u) % kMaxDelaySamples;
				delayOutL = tapL * 0.55f;
				delayOutR = tapR * 0.55f;
			}

			// 5. Kick-Triggered Sidechain Ducking on Bass + Poly + Drone + Delay
			const float duckGain = 1.0f - std::clamp(profile_.sidechainDepth * sidechainEnv_, 0.0f, 0.88f);
			const float droneDuckGain = 1.0f - std::clamp(profile_.sidechainDepth * 0.70f * sidechainEnv_, 0.0f, 0.72f);
			sidechainEnv_ *= sidechainDecayCoeff_;
			if (sidechainEnv_ < 1e-5f) {
				sidechainEnv_ = 0.0f;
			}
			kickPulse_ *= kickPulseDecayCoeff_;
			if (kickPulse_ < 1e-5f) {
				kickPulse_ = 0.0f;
			}

			const float duckedBass = bass * duckGain;
			const float duckedPolyL = (polyLowL + delayOutL) * duckGain + droneDryL * droneDuckGain;
			const float duckedPolyR = (polyLowR + delayOutR) * duckGain + droneDryR * droneDuckGain;

			// 6. Sum Drums + Ducked Harmonic Mix + Master Bus Saturation & -1 dB Ceiling
			const float drumMono = kick + snareClap + hats + whoosh + riser;
			const float rawL = drumMono + duckedBass + duckedPolyL;
			const float rawR = drumMono + duckedBass + duckedPolyR;

			const float drive = inDrop ? (profile_.masterDrive * 1.28f) : profile_.masterDrive;
			float outL = profile_.masterCeiling * std::tanh(rawL * drive);
			float outR = profile_.masterCeiling * std::tanh(rawR * drive);

			outL = std::isfinite(outL) ? std::clamp(outL, -1.0f, 1.0f) : 0.0f;
			outR = std::isfinite(outR) ? std::clamp(outR, -1.0f, 1.0f) : 0.0f;

			outStereo[i * 2u] = outL;
			outStereo[i * 2u + 1u] = outR;
		}
	}

} // namespace audio
