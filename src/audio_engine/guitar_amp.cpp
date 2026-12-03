#include "audio_engine/guitar_amp.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		float FlushDenormal(float x) noexcept {
			return (std::abs(x) < 1e-20f) ? 0.0f : x;
		}

		float ExpDecayCoeff(float timeConstantSec, float sampleRate) noexcept {
			if (timeConstantSec <= 1e-5f || sampleRate <= 0.0f) {
				return 0.0f;
			}
			return std::exp(-1.0f / (timeConstantSec * sampleRate));
		}

		float EvalCabTargetMag(float freqHz) noexcept {
			const float f = std::max(0.0f, freqHz);
			const float f2 = f * f;

			// Sub-bass cabinet cut below ~95 Hz
			const float hp = f2 / (f2 + 95.0f * 95.0f);

			// 4x12 cabinet resonant EQ curve in dB:
			// +4.5 dB low-mid punch (120-160 Hz), -1.8 dB boxy dip (420 Hz),
			// +5.0 dB upper-mid bite (1.8-2.4 kHz), -9.0 dB speaker cone notch (3.6 kHz)
			const float dLow = (f - 140.0f) / 55.0f;
			const float dBox = (f - 420.0f) / 160.0f;
			const float dBite = (f - 2100.0f) / 520.0f;
			const float dNotch = (f - 3600.0f) / 300.0f;

			const float db = 4.5f * std::exp(-(dLow * dLow))
						   - 1.8f * std::exp(-(dBox * dBox))
						   + 5.0f * std::exp(-(dBite * dBite))
						   - 9.0f * std::exp(-(dNotch * dNotch));

			// Steep speaker roll-off above 4.2 kHz to eliminate digital synth fizz
			const float ratio = f / 4050.0f;
			const float r2 = ratio * ratio;
			const float lp6 = 1.0f / (1.0f + r2 * r2 * r2);

			float taper = 1.0f;
			if (f > 4200.0f) {
				const float u = std::clamp((f - 4200.0f) / 600.0f, 0.0f, 1.0f);
				taper = 0.5f * (1.0f + std::cos(kPi * u));
			}

			return hp * lp6 * taper * std::pow(10.0f, db / 20.0f);
		}

		float TubeSaturate(float x, float drive, float bias) noexcept {
			const float softPre = x / (1.0f + 0.34f * std::abs(x));
			const float biasOff = std::tanh(drive * bias);
			const float st1 = std::tanh(drive * (softPre + bias)) - biasOff;
			return std::tanh(1.32f * st1);
		}

	} // namespace

	void GuitarCabIR::Init(float sampleRate) noexcept {
		const float fs = (sampleRate > 8000.0f) ? sampleRate : 44100.0f;
		const float nyquist = 0.5f * fs;
		constexpr int kFreqBins = 512;
		constexpr float kCenterTap = 0.5f * static_cast<float>(kCabIrTaps - 1u);

		for (size_t n = 0u; n < kCabIrTaps; ++n) {
			const float tau = static_cast<float>(n) - kCenterTap;
			double acc = 0.0;
			for (int m = 0; m < kFreqBins; ++m) {
				const float freqHz = ((static_cast<float>(m) + 0.5f) / static_cast<float>(kFreqBins)) * nyquist;
				const float mag = EvalCabTargetMag(freqHz);
				const float omega = kTwoPi * freqHz / fs;
				acc += static_cast<double>(mag) * std::cos(static_cast<double>(omega * tau));
			}

			// Blackman window keeps stopband sidelobes deeply suppressed above 4.5 kHz
			const float wPhase = static_cast<float>(n) / static_cast<float>(kCabIrTaps - 1u);
			const float win = 0.42f - 0.50f * std::cos(kTwoPi * wPhase) + 0.08f * std::cos(2.0f * kTwoPi * wPhase);
			kernel_[n] = static_cast<float>(acc / static_cast<double>(kFreqBins)) * win;
		}

		// Normalize passband magnitude around 1.5 kHz to ~1.0f so output level stays predictable
		const float refOmega = kTwoPi * 1500.0f / fs;
		double re = 0.0;
		double im = 0.0;
		for (size_t n = 0u; n < kCabIrTaps; ++n) {
			const double angle = static_cast<double>(refOmega) * static_cast<double>(n);
			re += static_cast<double>(kernel_[n]) * std::cos(angle);
			im -= static_cast<double>(kernel_[n]) * std::sin(angle);
		}
		const float refMag = static_cast<float>(std::sqrt(re * re + im * im));
		const float normScale = (refMag > 1e-4f) ? (1.0f / refMag) : 1.0f;
		for (float& tap : kernel_) {
			tap *= normScale;
		}

		Reset();
	}

	void GuitarCabIR::Reset() noexcept {
		ringL_.fill(0.0f);
		ringR_.fill(0.0f);
		writeIdx_ = 0u;
	}

	void GuitarCabIR::CopyKernelFrom(const GuitarCabIR& other) noexcept {
		kernel_ = other.kernel_;
		Reset();
	}

	void GuitarCabIR::ProcessStereo(float inL, float inR, float& outL, float& outR) noexcept {
		ringL_[writeIdx_] = FlushDenormal(inL);
		ringR_[writeIdx_] = FlushDenormal(inR);

		float accL = 0.0f;
		float accR = 0.0f;
		constexpr size_t kMask = kCabIrTaps - 1u;
		for (size_t k = 0u; k < kCabIrTaps; ++k) {
			const size_t idx = (writeIdx_ - k) & kMask;
			const float tap = kernel_[k];
			accL += ringL_[idx] * tap;
			accR += ringR_[idx] * tap;
		}

		writeIdx_ = (writeIdx_ + 1u) & kMask;
		outL = FlushDenormal(accL);
		outR = FlushDenormal(accR);
	}

	void GuitarAmp::AmpSvf::Reset() noexcept {
		ic1eq = 0.0f;
		ic2eq = 0.0f;
	}

	void GuitarAmp::AmpSvf::SetParams(float cutoffHz, float resonance, float sampleRate) noexcept {
		const float nyquistLimit = std::max(100.0f, sampleRate * 0.45f);
		const float fc = std::clamp(cutoffHz, 24.0f, nyquistLimit);
		const float res = std::clamp(resonance, 0.0f, 0.96f);
		const float g = std::tan(kPi * fc / sampleRate);
		k = 2.0f - 2.0f * res;
		a1 = 1.0f / (1.0f + g * (g + k));
		a2 = g * a1;
		a3 = g * a2;
	}

	void GuitarAmp::AmpSvf::Process(float in, float& outLow, float& outBand, float& outHigh) noexcept {
		const float v3 = in - ic2eq;
		const float v1 = a1 * ic1eq + a2 * v3;
		const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
		ic1eq = FlushDenormal(2.0f * v1 - ic1eq);
		ic2eq = FlushDenormal(2.0f * v2 - ic2eq);
		outLow = v2;
		outBand = v1;
		outHigh = in - k * v1 - v2;
	}

	void GuitarAmp::Init(float sampleRate) noexcept {
		sampleRate_ = (sampleRate > 8000.0f) ? sampleRate : 44100.0f;
		invSampleRate_ = 1.0f / sampleRate_;

		rhythmCab_.Init(sampleRate_);
		leadCab_.CopyKernelFrom(rhythmCab_);
		extLeadCab_.CopyKernelFrom(rhythmCab_);

		// ~11 ms right-channel micro-delay for hard-panned double-tracking
		doubleTrackDelaySamples_ = std::clamp(
			static_cast<size_t>(std::lround(0.011f * sampleRate_)),
			size_t{ 64u },
			kDoubleTrackBufSize - 1u);

		// ~8 ms pick-scrape transient and tight damped palm-mute bridge thump
		pickScrapeDecayCoeff_ = ExpDecayCoeff(0.0028f, sampleRate_);
		bridgeThumpDecayCoeff_ = ExpDecayCoeff(0.022f, sampleRate_);

		pickBandFilter_.SetParams(2600.0f, 0.56f, sampleRate_);
		rhythmHpfL_.SetParams(110.0f, 0.30f, sampleRate_);
		rhythmHpfR_.SetParams(110.0f, 0.30f, sampleRate_);
		midCarveFilterL_.SetParams(2000.0f, 0.52f, sampleRate_);
		midCarveFilterR_.SetParams(2000.0f, 0.52f, sampleRate_);
		leadPresenceFilter_.SetParams(1650.0f, 0.42f, sampleRate_);
		extLeadPresenceFilter_.SetParams(1650.0f, 0.42f, sampleRate_);

		Reset();
	}

	void GuitarAmp::Reset() noexcept {
		rhythmCab_.Reset();
		leadCab_.Reset();
		extLeadCab_.Reset();
		doubleTrackBuf_.fill(0.0f);
		doubleTrackWriteIdx_ = 0u;
		pickScrapeEnv_ = 0.0f;
		bridgeThumpEnv_ = 0.0f;
		bridgeThumpPhase_ = 0.0f;
		pickTransientVel_ = 1.0f;
		pickBandFilter_.Reset();
		rhythmHpfL_.Reset();
		rhythmHpfR_.Reset();
		midCarveFilterL_.Reset();
		midCarveFilterR_.Reset();
		leadPresenceFilter_.Reset();
		extLeadPresenceFilter_.Reset();
	}

	void GuitarAmp::TriggerPickTransient(bool palmMute, float velocity) noexcept {
		pickTransientVel_ = std::clamp(velocity, 0.20f, 1.0f);
		pickScrapeEnv_ = palmMute ? 1.0f : 0.65f;
		if (palmMute) {
			bridgeThumpEnv_ = 1.0f;
			bridgeThumpPhase_ = 0.0f;
		}
	}

	void GuitarAmp::ProcessStereo(float inL,
								  float inR,
								  float drive,
								  bool palmMute,
								  float filterEnv,
								  float midCarveAmount,
								  float noiseSample,
								  float& outL,
								  float& outR) noexcept {
		// 1. Damped pick-scrape transient (~8 ms) + palm-mute bridge resonance (~122 Hz)
		float pLow = 0.0f;
		float pBand = 0.0f;
		float pHigh = 0.0f;
		pickBandFilter_.Process(noiseSample, pLow, pBand, pHigh);
		const float pickScrape = pBand * pickScrapeEnv_ * pickTransientVel_ * (palmMute ? 0.36f : 0.22f);
		pickScrapeEnv_ *= pickScrapeDecayCoeff_;
		if (pickScrapeEnv_ < 1e-5f) {
			pickScrapeEnv_ = 0.0f;
		}

		float bridgeThump = 0.0f;
		if (bridgeThumpEnv_ > 1e-5f) {
			const float thumpHz = 115.0f + 18.0f * bridgeThumpEnv_;
			bridgeThumpPhase_ += thumpHz * invSampleRate_;
			if (bridgeThumpPhase_ >= 1.0f) {
				bridgeThumpPhase_ -= std::floor(bridgeThumpPhase_);
			}
			bridgeThump = std::sin(kTwoPi * bridgeThumpPhase_) * bridgeThumpEnv_ * pickTransientVel_ * 0.28f;
			bridgeThumpEnv_ *= bridgeThumpDecayCoeff_;
			if (bridgeThumpEnv_ < 1e-5f) {
				bridgeThumpEnv_ = 0.0f;
			}
		}

		// 2. Micro-delay right track (~11 ms) for genuine hard-panned double-tracking
		const size_t readIdx = (doubleTrackWriteIdx_ + kDoubleTrackBufSize - doubleTrackDelaySamples_) % kDoubleTrackBufSize;
		const float delayedR = doubleTrackBuf_[readIdx];
		doubleTrackBuf_[doubleTrackWriteIdx_] = FlushDenormal(inR + pickScrape * 0.85f);
		doubleTrackWriteIdx_ = (doubleTrackWriteIdx_ + 1u) % kDoubleTrackBufSize;

		const float preL = inL + pickScrape;
		const float preR = delayedR;

		// Subtle palm-mute tightness shaping before saturation
		const float dynDrive = drive * (palmMute ? (0.94f + 0.14f * filterEnv) : 1.06f);
		const float satL = TubeSaturate(preL, dynDrive, 0.11f) + bridgeThump * 0.55f;
		const float satR = TubeSaturate(preR, dynDrive * 1.06f, -0.09f) + bridgeThump * 0.45f;

		// 3. Embedded 64-tap 4x12 Cabinet FIR Impulse Response
		float cabL = 0.0f;
		float cabR = 0.0f;
		rhythmCab_.ProcessStereo(satL, satR, cabL, cabR);

		// 4. Clean ~110 Hz high-pass so kick & bass guitar own the low-end
		float dLow = 0.0f;
		float dBand = 0.0f;
		float hpL = 0.0f;
		float hpR = 0.0f;
		rhythmHpfL_.Process(cabL, dLow, dBand, hpL);
		rhythmHpfR_.Process(cabR, dLow, dBand, hpR);

		// 5. Dynamic ~2.0 kHz mid-pocket carve when Lead Guitar, Strings, or Snare hit
		const float carve = std::clamp(midCarveAmount, 0.0f, 1.0f);
		if (carve > 1e-4f) {
			float mLowL = 0.0f, mBandL = 0.0f, mHighL = 0.0f;
			float mLowR = 0.0f, mBandR = 0.0f, mHighR = 0.0f;
			midCarveFilterL_.Process(hpL, mLowL, mBandL, mHighL);
			midCarveFilterR_.Process(hpR, mLowR, mBandR, mHighR);
			hpL -= mBandL * (carve * 0.48f);
			hpR -= mBandR * (carve * 0.48f);
		}

		// 6. Hard-panned stereo double-tracking (L/R pushed wide, center cleared for kick/snare/bass/lead)
		const float wideL = hpL * 0.94f + hpR * 0.06f;
		const float wideR = hpR * 0.94f + hpL * 0.06f;

		outL = std::isfinite(wideL) ? std::clamp(wideL, -1.0f, 1.0f) : 0.0f;
		outR = std::isfinite(wideR) ? std::clamp(wideR, -1.0f, 1.0f) : 0.0f;
	}

	void GuitarAmp::ProcessLead(float inMono, float drive, float& outL, float& outR) noexcept {
		float pLow = 0.0f;
		float pBand = 0.0f;
		float pHigh = 0.0f;
		leadPresenceFilter_.Process(inMono, pLow, pBand, pHigh);
		const float boosted = inMono + 0.52f * pBand + 0.16f * pHigh;
		const float sat = TubeSaturate(boosted, drive, 0.10f);

		float cabL = 0.0f;
		float cabR = 0.0f;
		leadCab_.ProcessStereo(sat * 0.96f, sat * 1.04f, cabL, cabR);
		outL = std::isfinite(cabL) ? std::clamp(cabL, -1.0f, 1.0f) : 0.0f;
		outR = std::isfinite(cabR) ? std::clamp(cabR, -1.0f, 1.0f) : 0.0f;
	}

	void GuitarAmp::ProcessExternalLead(float inMono, float drive, float& outL, float& outR) noexcept {
		float pLow = 0.0f;
		float pBand = 0.0f;
		float pHigh = 0.0f;
		extLeadPresenceFilter_.Process(inMono, pLow, pBand, pHigh);
		const float boosted = inMono + 0.48f * pBand + 0.14f * pHigh;
		const float sat = TubeSaturate(boosted, drive, 0.09f);

		float cabL = 0.0f;
		float cabR = 0.0f;
		extLeadCab_.ProcessStereo(sat * 0.96f, sat * 1.04f, cabL, cabR);
		outL = std::isfinite(cabL) ? std::clamp(cabL, -1.0f, 1.0f) : 0.0f;
		outR = std::isfinite(cabR) ? std::clamp(cabR, -1.0f, 1.0f) : 0.0f;
	}

	void GuitarAmp::ProcessCabOnly(float inL, float inR, float& outL, float& outR) noexcept {
		rhythmCab_.ProcessStereo(inL, inR, outL, outR);
	}

} // namespace audio
