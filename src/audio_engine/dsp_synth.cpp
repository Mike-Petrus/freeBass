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

		// 8-oscillator inharmonic metallic cluster for shimmering crash/china/ride cymbals (6-11 kHz sparkle)
		constexpr std::array<float, 8> kCymbalMetalFreqs = {
			418.3f, 642.7f, 953.1f, 1384.6f, 2041.8f, 3119.4f, 4872.5f, 7428.0f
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

		float BleppedPulse(float phase, float dt, float duty) noexcept {
			float v = (phase < duty) ? 1.0f : -1.0f;
			v += PolyBlep(phase, dt);
			float shifted = phase + (1.0f - duty);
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

		SpotlightBusGains TargetGainsForSpotlight(SpotlightMode mode) noexcept {
			SpotlightBusGains g{};
			switch (mode) {
			case SpotlightMode::ChordCut:
				g.drums = 0.22f;
				g.bass = 0.30f;
				g.rhythmGuitar = 0.12f;
				g.chords = 1.35f;
				g.orchestra = 1.35f;
				g.lead = 0.12f;
				g.fgStab = 1.35f;
				break;
			case SpotlightMode::DrumFill:
				g.drums = 1.40f;
				g.bass = 0.20f;
				g.rhythmGuitar = 0.15f;
				g.chords = 0.15f;
				g.orchestra = 0.15f;
				g.lead = 0.10f;
				g.fgStab = 1.0f;
				break;
			case SpotlightMode::BassFill:
				g.drums = 0.35f;
				g.bass = 1.45f;
				g.rhythmGuitar = 0.12f;
				g.chords = 0.15f;
				g.orchestra = 0.15f;
				g.lead = 0.10f;
				g.fgStab = 1.0f;
				break;
			case SpotlightMode::GuitarLeadFill:
				g.drums = 0.85f;
				g.bass = 0.45f;
				g.rhythmGuitar = 0.35f;
				g.chords = 0.20f;
				g.orchestra = 0.45f;
				g.lead = 1.40f;
				g.fgStab = 1.0f;
				break;
			case SpotlightMode::None:
			default:
				break;
			}
			return g;
		}

	} // namespace

	StyleSoundProfile MakeDarkTechnoProfile() noexcept {
		return StyleSoundProfile{};
	}

	StyleSoundProfile MakeGenreProfile(music::GenreId genre) noexcept {
		StyleSoundProfile p{};
		p.genreId = genre;

		switch (genre) {
		case music::GenreId::DarkTechno:
			p.defaultBpm = 132.0;
			p.defaultKey = music::Key{ music::PitchClass::D, music::ScaleType::Phrygian };
			p.defaultDrumPreset = music::DrumPreset::EuclideanTechno;
			p.bassMode = BassSynthMode::AcidSub;
			break;

		case music::GenreId::MelodicHouse:
			p.defaultBpm = 124.0;
			p.defaultKey = music::Key{ music::PitchClass::A, music::ScaleType::NaturalMinor };
			p.defaultDrumPreset = music::DrumPreset::FourOnTheFloor;
			p.bassMode = BassSynthMode::MelodicSub;

			p.kickStartHz = 148.0f;
			p.kickEndHz = 48.0f;
			p.kickPitchDecaySec = 0.045f;
			p.kickAmpDecaySec = 0.26f;
			p.kickClickGain = 0.44f;
			p.kickDrive = 1.45f;
			p.kickLevel = 1.00f;

			p.snareClapLevel = 0.54f;
			p.snareBodyHz = 152.0f;
			p.snareDecaySec = 0.080f;
			p.hatLevel = 0.30f;
			p.hatHpHz = 7800.0f;
			p.cymbalDecaySec = 0.38f;
			p.cymbalLevel = 0.36f;

			p.bassSubMix = 0.72f;
			p.bassSawMix = 0.44f;
			p.bassSquareMix = 0.08f;
			p.bassGlideSec = 0.032f;
			p.bassCutoffMinHz = 180.0f;
			p.bassCutoffMaxHz = 1800.0f;
			p.bassEnvDepthHz = 1650.0f;
			p.bassEnvDecaySec = 0.19f;
			p.bassResonance = 0.34f;
			p.bassDrive = 1.55f;
			p.bassLevel = 0.66f;

			p.polyDetuneCents = 19.0f;
			p.polyStereoSpread = 0.92f;
			p.polyCutoffMinHz = 750.0f;
			p.polyCutoffMaxHz = 11500.0f;
			p.polyResonance = 0.26f;
			p.polyEnvDepthHz = 3200.0f;
			p.polyLeadLevel = 0.46f;
			p.polyPadLevel = 0.52f;

			p.sidechainDepth = 0.72f;
			p.sidechainReleaseBeats = 0.62f;
			p.delaySendLead = 0.42f;
			p.delaySendPad = 0.46f;
			p.delayFeedback = 0.42f;
			p.delayHighCutHz = 4400.0f;
			p.masterDrive = 1.18f;
			break;

		case music::GenreId::Dubstep:
			p.defaultBpm = 140.0;
			p.defaultKey = music::Key{ music::PitchClass::E, music::ScaleType::Phrygian };
			p.defaultDrumPreset = music::DrumPreset::Breakbeat;
			p.bassMode = BassSynthMode::DubstepWobble;

			p.kickStartHz = 158.0f;
			p.kickEndHz = 42.0f;
			p.kickPitchDecaySec = 0.036f;
			p.kickAmpDecaySec = 0.25f;
			p.kickClickGain = 0.50f;
			p.kickDrive = 1.80f;
			p.kickLevel = 1.06f;

			p.snareClapLevel = 0.78f;
			p.snareBodyHz = 200.0f;
			p.snareDecaySec = 0.120f;
			p.hatLevel = 0.34f;
			p.hatHpHz = 7200.0f;
			p.cymbalDecaySec = 0.42f;
			p.cymbalLevel = 0.46f;

			p.bassSubMix = 0.86f;
			p.bassSawMix = 0.45f;
			p.bassSquareMix = 0.20f;
			p.bassGlideSec = 0.020f;
			p.bassCutoffMinHz = 140.0f;
			p.bassCutoffMaxHz = 3500.0f;
			p.bassResonance = 0.74f;
			p.bassDrive = 2.20f;
			p.bassLevel = 0.80f;

			p.wobbleDepthHz = 3400.0f;
			p.wobbleResonance = 0.74f;
			p.wobbleFmAmount = 1.65f;
			p.wobbleGritDrive = 2.65f;

			p.polyDetuneCents = 15.0f;
			p.polyStereoSpread = 0.80f;
			p.polyCutoffMinHz = 520.0f;
			p.polyCutoffMaxHz = 8800.0f;
			p.polyResonance = 0.38f;
			p.polyLeadLevel = 0.40f;
			p.polyPadLevel = 0.38f;

			p.sidechainDepth = 0.58f;
			p.sidechainReleaseBeats = 0.42f;
			p.delaySendLead = 0.36f;
			p.delaySendPad = 0.38f;
			p.delayFeedback = 0.35f;
			p.masterDrive = 1.32f;
			break;

		case music::GenreId::GrooveMetal:
			p.defaultBpm = 126.0;
			p.defaultKey = music::Key{ music::PitchClass::D, music::ScaleType::Phrygian };
			p.defaultDrumPreset = music::DrumPreset::Breakbeat;
			p.bassMode = BassSynthMode::MetalGuitarRiff;
			p.doubleBassKickMode = true;
			p.metalBreakdownMode = true;
			p.metalLeadGuitarMode = true;

			p.kickStartHz = 195.0f;
			p.kickEndHz = 54.0f;
			p.kickPitchDecaySec = 0.024f;
			p.kickAmpDecaySec = 0.122f;
			p.kickClickGain = 0.84f;
			p.kickDrive = 1.85f;
			p.kickLevel = 1.08f;

			p.snareClapLevel = 0.80f;
			p.snareBodyHz = 200.0f;
			p.snareDecaySec = 0.088f;
			p.hatLevel = 0.30f;
			p.hatHpHz = 7200.0f;
			p.cymbalDecaySec = 0.46f;
			p.cymbalLevel = 0.60f;

			p.bassGlideSec = 0.008f;
			p.bassLevel = 0.68f;

			p.guitarDrive = 4.6f;
			p.guitarCabLowHz = 125.0f;
			p.guitarCabHighHz = 2750.0f;
			p.guitarPalmMuteDecaySec = 0.068f;
			p.guitarOpenDecaySec = 0.48f;
			p.guitarLevel = 0.60f;

			p.polyDetuneCents = 8.0f;
			p.polyStereoSpread = 0.65f;
			p.polyCutoffMinHz = 700.0f;
			p.polyCutoffMaxHz = 7200.0f;
			p.polyResonance = 0.24f;
			p.polyLeadLevel = 0.42f;
			p.polyPadLevel = 0.28f;

			p.sidechainDepth = 0.18f;
			p.sidechainReleaseBeats = 0.28f;
			p.delaySendLead = 0.28f;
			p.delaySendPad = 0.18f;
			p.delayFeedback = 0.22f;
			p.delayHighCutHz = 3200.0f;
			p.masterDrive = 1.30f;
			break;

		case music::GenreId::SymphonicMetal:
			p.defaultBpm = 136.0;
			p.defaultKey = music::Key{ music::PitchClass::D, music::ScaleType::HarmonicMinor };
			p.defaultDrumPreset = music::DrumPreset::Breakbeat;
			p.bassMode = BassSynthMode::MetalGuitarRiff;
			p.doubleBassKickMode = true;
			p.metalBreakdownMode = true;
			p.metalLeadGuitarMode = true;

			p.kickStartHz = 198.0f;
			p.kickEndHz = 52.0f;
			p.kickPitchDecaySec = 0.024f;
			p.kickAmpDecaySec = 0.125f;
			p.kickClickGain = 0.82f;
			p.kickDrive = 1.82f;
			p.kickLevel = 1.06f;

			p.snareClapLevel = 0.80f;
			p.snareBodyHz = 200.0f;
			p.snareDecaySec = 0.092f;
			p.hatLevel = 0.30f;
			p.hatHpHz = 7400.0f;
			p.cymbalDecaySec = 0.50f;
			p.cymbalLevel = 0.60f;

			p.bassGlideSec = 0.008f;
			p.bassLevel = 0.60f;

			p.guitarDrive = 4.4f;
			p.guitarCabLowHz = 135.0f;
			p.guitarCabHighHz = 2700.0f;
			p.guitarPalmMuteDecaySec = 0.066f;
			p.guitarOpenDecaySec = 0.46f;
			p.guitarLevel = 0.52f; // Carve room for orchestral strings/choir/brass + lead guitar without clipping drums

			p.polyDetuneCents = 12.0f;
			p.polyStereoSpread = 0.82f;
			p.polyCutoffMinHz = 680.0f;
			p.polyCutoffMaxHz = 8800.0f;
			p.polyResonance = 0.24f;
			p.polyLeadLevel = 0.46f;
			p.polyPadLevel = 0.34f;

			p.sidechainDepth = 0.22f;
			p.sidechainReleaseBeats = 0.30f;
			p.delaySendLead = 0.34f;
			p.delaySendPad = 0.30f;
			p.delayFeedback = 0.28f;
			p.delayHighCutHz = 3600.0f;
			p.masterDrive = 1.24f;
			break;
		}

		return p;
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
		mixSmoothCoeff_ = 1.0f - ExpDecayCoeff(0.075f, sampleRate_);
		kickPulseDecayCoeff_ = ExpDecayCoeff(0.11f, sampleRate_);
		drumTransientDuckDecayCoeff_ = ExpDecayCoeff(0.018f, sampleRate_);
		kickTransientCarveDecayCoeff_ = ExpDecayCoeff(0.030f, sampleRate_);
		snareTransientDuckDecayCoeff_ = ExpDecayCoeff(0.016f, sampleRate_);
		railDropImpactDecayCoeff_ = ExpDecayCoeff(0.090f, sampleRate_);
		spotlightAttackCoeff_ = 1.0f - ExpDecayCoeff(0.018f, sampleRate_);
		spotlightReleaseCoeff_ = 1.0f - ExpDecayCoeff(0.300f, sampleRate_);
		exitRampSmoothCoeff_ = 1.0f - ExpDecayCoeff(0.500f, sampleRate_);
		targetMix_ = music::ArrangementMix{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f };
		smoothedMix_ = targetMix_;
		SetBpm(profile_.defaultBpm);
		Reset();
	}

	void DspSynth::Reset() noexcept {
		smoothedLayer_ = static_cast<float>(targetLayer_);
		targetFilterOpenness_ = 0.5f;
		smoothedFilterOpenness_ = 0.5f;
		targetMix_ = music::ArrangementMix{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f };
		smoothedMix_ = targetMix_;
		doubleBassKickOverride_ = false;
		dubstepCleanSubOnly_ = false;
		coeffUpdateCounter_ = 0;

		kick_ = KickVoice{};
		snareClap_ = SnareClapVoice{};
		tom_ = TomVoice{};
		closedHat_ = HiHatVoice{};
		openHat_ = HiHatVoice{};
		cymbal_ = CymbalVoice{};
		whoosh_ = DashWhooshVoice{};
		bass_ = AcidBassVoice{};
		metalBass_ = MetalBassVoice{};
		metalLead_ = MetalLeadVoice{};
		pinchHarmonic_ = PinchHarmonicVoice{};
		polyVoices_.fill(PolyVoice{});
		drone_ = DroneVoice{};
		breakdown_ = BreakdownState{};
		breakdown_.tensionBeats = static_cast<double>(breakdownTensionBars_) * 4.0;
		breakdown_.dropBeats = static_cast<double>(breakdownDropBars_) * 4.0;

		polyBusFilterL_.Reset();
		polyBusFilterR_.Reset();
		orchHpfL_.Reset();
		orchHpfR_.Reset();
		orchPresenceL_.Reset();
		orchPresenceR_.Reset();
		extGtrBiteFilter_.Reset();
		extGtrBodyFilter_.Reset();
		extGtrCabHpf_.Reset();
		extGtrCabLpf_.Reset();
		extBassGrowlFilter_.Reset();
		extBassCabLpf_.Reset();
		railShimmerL_.Reset();
		railShimmerR_.Reset();
		railHpf1L_.Reset();
		railHpf1R_.Reset();
		railHpf2L_.Reset();
		railHpf2R_.Reset();
		weaveWhooshHp_.Reset();

		sidechainEnv_ = 0.0f;
		kickPulse_ = 0.0f;
		timeSinceLastKickSec_ = 1.0f;
		lastKickIntervalSec_ = 0.5f;
		drumTransientDuckEnv_ = 0.0f;
		kickTransientCarveEnv_ = 0.0f;
		snareTransientDuckEnv_ = 0.0f;
		fgDuckEnv_ = 0.0f;
		fgDuckDepth_ = 0.52f;
		fgDuckDecayCoeff_ = ExpDecayCoeff(0.09f, sampleRate_);

		spotlightMode_ = SpotlightMode::None;
		spotlightGains_ = SpotlightBusGains{};
		spotlightRemainingSec_ = 0.0f;
		smoothedDropBlend_ = 0.0f;
		exitRampTimerSec_ = 0.0f;

		railActive_ = false;
		railProgressTarget_ = 0.0f;
		railProgressSmoothed_ = 0.0f;
		railEnv_ = 0.0f;
		railLfoPhase_ = 0.0f;
		railShimmerPhase_ = 0.0f;
		railReleaseEnv_ = 0.0f;
		railReleasePhase_ = 0.0f;
		railDropImpactEnv_ = 0.0f;
		railDropSubPhase_ = 0.0f;
		flangerWriteIdx_ = 0;
		railEchoWriteIdx_ = 0;

		driveSurgeEnv_ = 0.0f;
		driveSurgeDecayCoeff_ = ExpDecayCoeff(0.11f, sampleRate_);
		weaveWhooshActive_ = false;
		weaveWhooshTimeSec_ = 0.0f;

		if (delayBuffer_ != nullptr) {
			delayBuffer_->left.fill(0.0f);
			delayBuffer_->right.fill(0.0f);
			delayBuffer_->flangerL.fill(0.0f);
			delayBuffer_->flangerR.fill(0.0f);
			delayBuffer_->railEchoL.fill(0.0f);
			delayBuffer_->railEchoR.fill(0.0f);
		}
		delayWriteIdx_ = 0;
		delayLpfL_ = 0.0f;
		delayLpfR_ = 0.0f;

		closedHat_.hpFilter.SetParams(profile_.hatHpHz, 0.2f, sampleRate_);
		openHat_.hpFilter.SetParams(profile_.hatHpHz * 0.92f, 0.2f, sampleRate_);
		cymbal_.bpFilter.SetParams(7800.0f, 0.42f, sampleRate_);
		cymbal_.hpFilter.SetParams(5800.0f, 0.22f, sampleRate_);
		cymbal_.shimmerBpFilter.SetParams(8400.0f, 0.48f, sampleRate_);
		cymbal_.shimmerHpFilter.SetParams(6200.0f, 0.24f, sampleRate_);
		bass_.preHpf.SetParams(95.0f, 0.25f, sampleRate_);
		bass_.formant1Filter.SetParams(420.0f, 0.72f, sampleRate_);
		bass_.formant2Filter.SetParams(1450.0f, 0.76f, sampleRate_);
		bass_.growlHpfL.SetParams(130.0f, 0.24f, sampleRate_);
		bass_.growlHpfR.SetParams(130.0f, 0.24f, sampleRate_);
		bass_.cabHpfL.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
		bass_.cabLpfL.SetParams(profile_.guitarCabHighHz, 0.24f, sampleRate_);
		bass_.cabHpfR.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
		bass_.cabLpfR.SetParams(profile_.guitarCabHighHz, 0.24f, sampleRate_);
		bass_.cabBodyL.SetParams(340.0f, 0.36f, sampleRate_);
		bass_.cabBodyR.SetParams(340.0f, 0.36f, sampleRate_);
		metalLead_.midPreFilter.SetParams(980.0f, 0.38f, sampleRate_);
		metalLead_.bodyFilter.SetParams(380.0f, 0.36f, sampleRate_);
		metalLead_.cabHpf.SetParams(140.0f, 0.32f, sampleRate_);
		metalLead_.cabLpf.SetParams(2800.0f, 0.24f, sampleRate_);
		pinchHarmonic_.screamBpFilter.SetParams(950.0f, 0.40f, sampleRate_);
		pinchHarmonic_.bodyFilter.SetParams(340.0f, 0.38f, sampleRate_);
		pinchHarmonic_.cabHpf.SetParams(135.0f, 0.32f, sampleRate_);
		pinchHarmonic_.cabLpf.SetParams(2750.0f, 0.24f, sampleRate_);
		orchHpfL_.SetParams(95.0f, 0.18f, sampleRate_);
		orchHpfR_.SetParams(95.0f, 0.18f, sampleRate_);
		orchPresenceL_.SetParams(2400.0f, 0.38f, sampleRate_);
		orchPresenceR_.SetParams(2400.0f, 0.38f, sampleRate_);
		extGtrBiteFilter_.SetParams(1100.0f, 0.38f, sampleRate_);
		extGtrBodyFilter_.SetParams(360.0f, 0.38f, sampleRate_);
		extGtrCabHpf_.SetParams(140.0f, 0.32f, sampleRate_);
		extGtrCabLpf_.SetParams(2750.0f, 0.24f, sampleRate_);
		extBassGrowlFilter_.SetParams(430.0f, 0.44f, sampleRate_);
		extBassCabLpf_.SetParams(1450.0f, 0.28f, sampleRate_);
		metalBass_.growlFilter.SetParams(420.0f, 0.44f, sampleRate_);
		metalBass_.cabLpf.SetParams(1400.0f, 0.28f, sampleRate_);
		kick_.beaterClickFilter.SetParams(3800.0f, 0.52f, sampleRate_);
		railShimmerL_.SetParams(900.0f, 0.62f, sampleRate_);
		railShimmerR_.SetParams(960.0f, 0.62f, sampleRate_);
		railHpf1L_.SetParams(55.0f, 0.28f, sampleRate_);
		railHpf1R_.SetParams(55.0f, 0.28f, sampleRate_);
		railHpf2L_.SetParams(55.0f, 0.18f, sampleRate_);
		railHpf2R_.SetParams(55.0f, 0.18f, sampleRate_);
		weaveWhooshHp_.SetParams(2200.0f, 0.48f, sampleRate_);
		UpdateBusFilters(smoothedLayer_ / 4.0f, 0.0f);
	}

	void DspSynth::SetProfile(const StyleSoundProfile& profile) noexcept {
		profile_ = profile;
		SetBpm(bpm_);
		closedHat_.hpFilter.SetParams(profile_.hatHpHz, 0.2f, sampleRate_);
		openHat_.hpFilter.SetParams(profile_.hatHpHz * 0.92f, 0.2f, sampleRate_);
		bass_.cabHpfL.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
		bass_.cabLpfL.SetParams(profile_.guitarCabHighHz, 0.24f, sampleRate_);
		bass_.cabHpfR.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
		bass_.cabLpfR.SetParams(profile_.guitarCabHighHz, 0.24f, sampleRate_);
		bass_.cabBodyL.SetParams(340.0f, 0.36f, sampleRate_);
		bass_.cabBodyR.SetParams(340.0f, 0.36f, sampleRate_);
	}

	void DspSynth::ApplyGenreProfile(music::GenreId genre) noexcept {
		const music::GenrePack& pack = music::GetGenrePack(genre);
		const StyleSoundProfile profile = MakeGenreProfile(genre);
		profile_ = profile;
		doubleBassKickOverride_ = false;
		dubstepCleanSubOnly_ = false;
		SetBreakdownBars(pack.breakdownTensionBars, pack.breakdownDropBars);
		SetBpm(pack.bpm);
		closedHat_.hpFilter.SetParams(profile_.hatHpHz, 0.2f, sampleRate_);
		openHat_.hpFilter.SetParams(profile_.hatHpHz * 0.92f, 0.2f, sampleRate_);
		bass_.cabHpfL.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
		bass_.cabLpfL.SetParams(profile_.guitarCabHighHz, 0.24f, sampleRate_);
		bass_.cabHpfR.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
		bass_.cabLpfR.SetParams(profile_.guitarCabHighHz, 0.24f, sampleRate_);
		bass_.cabBodyL.SetParams(340.0f, 0.36f, sampleRate_);
		bass_.cabBodyR.SetParams(340.0f, 0.36f, sampleRate_);
		bass_.svf.Reset();
		bass_.preHpf.Reset();
		bass_.formant1Filter.Reset();
		bass_.formant2Filter.Reset();
		bass_.growlHpfL.Reset();
		bass_.growlHpfR.Reset();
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

	void DspSynth::SetSectionFilterOpenness(float openness) noexcept {
		targetFilterOpenness_ = std::clamp(openness, 0.0f, 1.0f);
	}

	void DspSynth::SetArrangementMix(const music::ArrangementMix& mix) noexcept {
		targetMix_.drumsGain = std::clamp(mix.drumsGain, 0.0f, 1.35f);
		targetMix_.bassGain = std::clamp(mix.bassGain, 0.0f, 1.35f);
		targetMix_.chordGain = std::clamp(mix.chordGain, 0.0f, 1.35f);
		targetMix_.leadGain = std::clamp(mix.leadGain, 0.0f, 1.35f);
		targetMix_.orchestraGain = std::clamp(mix.orchestraGain, 0.0f, 1.45f);
		targetMix_.filterBias = std::clamp(mix.filterBias, -0.35f, 0.35f);
	}

	void DspSynth::ChokeSustainForStopTime() noexcept {
		if (bass_.stage != AcidBassVoice::Stage::Idle) {
			bass_.stage = AcidBassVoice::Stage::Release;
			bass_.ampEnv *= 0.08f;
		}
		if (metalBass_.stage != MetalBassVoice::Stage::Idle) {
			metalBass_.stage = MetalBassVoice::Stage::Release;
			metalBass_.ampEnv *= 0.08f;
		}
		if (metalLead_.stage != MetalLeadVoice::Stage::Idle) {
			metalLead_.stage = MetalLeadVoice::Stage::Release;
			metalLead_.ampEnv *= 0.08f;
		}
		if (pinchHarmonic_.active) {
			pinchHarmonic_.env *= 0.08f;
			pinchHarmonic_.ageSec = pinchHarmonic_.durationSec;
		}
		for (PolyVoice& v : polyVoices_) {
			if (v.stage != PolyVoice::Stage::Idle && !v.isForeground) {
				v.stage = PolyVoice::Stage::Release;
				v.ampEnv *= 0.10f;
			}
		}
	}

	void DspSynth::ChokeLeadAndPadForUnison() noexcept {
		if (metalLead_.stage != MetalLeadVoice::Stage::Idle) {
			metalLead_.stage = MetalLeadVoice::Stage::Idle;
			metalLead_.ampEnv = 0.0f;
		}
		pinchHarmonic_.active = false;
		pinchHarmonic_.env = 0.0f;
		for (PolyVoice& v : polyVoices_) {
			if (v.stage != PolyVoice::Stage::Idle && !v.isForeground) {
				v.stage = PolyVoice::Stage::Idle;
				v.ampEnv = 0.0f;
			}
		}
	}

	void DspSynth::SetDubstepCleanSubOnly(bool enabled) noexcept {
		dubstepCleanSubOnly_ = enabled;
	}

	void DspSynth::SetDoubleBassKickMode(bool enabled) noexcept {
		doubleBassKickOverride_ = enabled;
	}

	void DspSynth::SetBreakdownBars(uint8_t tensionBars, uint8_t dropBars) noexcept {
		breakdownTensionBars_ = std::clamp<uint8_t>(tensionBars, 1u, 8u);
		breakdownDropBars_ = std::clamp<uint8_t>(dropBars, 2u, 12u);
		if (!breakdown_.active) {
			breakdown_.tensionBeats = static_cast<double>(breakdownTensionBars_) * 4.0;
			breakdown_.dropBeats = static_cast<double>(breakdownDropBars_) * 4.0;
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
		case music::kKick: {
			const bool doubleBass = (profile_.doubleBassKickMode || doubleBassKickOverride_);
			const bool isMetalMode = (profile_.bassMode == BassSynthMode::MetalGuitarRiff);
			lastKickIntervalSec_ = timeSinceLastKickSec_;
			timeSinceLastKickSec_ = 0.0f;
			kick_.active = true;
			kick_.phase = 0.0f;
			kick_.upperThumpPhase = 0.0f;
			kick_.timeSec = 0.0f;
			kick_.ampEnv = 1.0f;
			kick_.velocity = velNorm;
			kick_.beaterClickFilter.Reset();
			kick_.beaterClickFilter.SetParams((doubleBass || isMetalMode) ? 3950.0f : 3200.0f,
											  (doubleBass || isMetalMode) ? 0.56f : 0.48f,
											  sampleRate_);
			sidechainEnv_ = std::max(sidechainEnv_, velNorm);
			kickPulse_ = std::max(kickPulse_, velNorm);
			if (doubleBass) {
				drumTransientDuckEnv_ = std::max(drumTransientDuckEnv_, velNorm * 0.72f);
			}
			kickTransientCarveEnv_ = std::max(kickTransientCarveEnv_, velNorm);
			break;
		}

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
			snareClap_.bodyPhase2 = 0.0f;
			snareClap_.velocity = velNorm;
			snareClap_.noiseFilter.Reset();
			snareClap_.noiseFilter.SetParams(
				(profile_.bassMode == BassSynthMode::MetalGuitarRiff) ? 2850.0f : 2500.0f,
				0.28f,
				sampleRate_);
			snareClap_.crackFilter.Reset();
			snareClap_.crackFilter.SetParams(2200.0f, 0.52f, sampleRate_);
			drumTransientDuckEnv_ = std::max(drumTransientDuckEnv_, velNorm);
			snareTransientDuckEnv_ = std::max(snareTransientDuckEnv_, velNorm);
			break;

		case music::kRimshot:
			snareClap_.active = true;
			snareClap_.kind = SnareClapVoice::Kind::Rimshot;
			snareClap_.timeSec = 0.0f;
			snareClap_.bodyPhase = 0.0f;
			snareClap_.bodyPhase2 = 0.0f;
			snareClap_.velocity = velNorm;
			break;

		case music::kLowTom:
		case music::kMidTom:
		case music::kHighTom: {
			tom_.active = true;
			tom_.phase = 0.0f;
			tom_.timeSec = 0.0f;
			tom_.ampEnv = 1.0f;
			tom_.velocity = velNorm;
			if (gmNote == music::kHighTom) {
				tom_.startHz = 240.0f;
				tom_.endHz = 118.0f;
			} else if (gmNote == music::kMidTom) {
				tom_.startHz = 192.0f;
				tom_.endHz = 92.0f;
			} else {
				tom_.startHz = 152.0f;
				tom_.endHz = 68.0f;
			}
			drumTransientDuckEnv_ = std::max(drumTransientDuckEnv_, velNorm * 0.55f);
			break;
		}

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
		case music::kChina: {
			const bool isRide = (gmNote == music::kRide);
			const bool isChina = (gmNote == music::kChina);
			cymbal_.active = true;
			cymbal_.isRide = isRide;
			cymbal_.isChina = isChina;
			cymbal_.env = 1.0f;
			cymbal_.attackEnv = 1.0f;
			cymbal_.velocity = velNorm;
			const float dec = isRide ? 0.18f : (isChina ? 0.30f : profile_.cymbalDecaySec);
			cymbal_.decayCoeff = ExpDecayCoeff(dec, sampleRate_);
			cymbal_.bpFilter.SetParams(isRide ? 8800.0f : (isChina ? 6400.0f : 7600.0f),
									   isRide ? 0.44f : (isChina ? 0.50f : 0.36f),
									   sampleRate_);
			cymbal_.hpFilter.SetParams(isRide ? 6400.0f : (isChina ? 4600.0f : 5400.0f), 0.22f, sampleRate_);
			cymbal_.shimmerBpFilter.SetParams(isRide ? 9600.0f : (isChina ? 7400.0f : 8600.0f), 0.48f, sampleRate_);
			cymbal_.shimmerHpFilter.SetParams(isRide ? 7000.0f : (isChina ? 5400.0f : 6200.0f), 0.24f, sampleRate_);
			break;
		}

		default:
			break;
		}
	}

	void DspSynth::NoteOn(uint8_t channel, uint8_t midiNote, uint8_t velocity) noexcept {
		if (velocity == 0u) {
			NoteOff(channel, midiNote);
			return;
		}

		if (channel == 0u) {
			const bool accent = (velocity >= 100u);
			NoteOnBassEx(midiNote, velocity, accent, false, music::WobbleRate::None);
			return;
		}

		if (channel == 1u && profile_.metalLeadGuitarMode) {
			NoteOnLeadEx(midiNote, velocity, velocity >= 100u);
			return;
		}

		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.05f, 1.0f);
		const float freqHz = static_cast<float>(music::MidiToFreqHz(clampedNote));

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
		chosen->isForeground = false;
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

	void DspSynth::NoteOnLeadEx(uint8_t midiNote, uint8_t velocity, bool accent) noexcept {
		if (velocity == 0u) {
			NoteOff(1u, midiNote);
			return;
		}

		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.05f, 1.0f);
		const float freqHz = static_cast<float>(music::MidiToFreqHz(clampedNote));
		const bool wasActive = (metalLead_.stage != MetalLeadVoice::Stage::Idle && metalLead_.ampEnv > 0.05f);

		metalLead_.currentNote = clampedNote;
		metalLead_.targetFreqHz = freqHz;
		if (!wasActive) {
			metalLead_.currentFreqHz = freqHz;
			metalLead_.oscPhase = 0.0f;
			metalLead_.subPhase = 0.0f;
			metalLead_.vibratoPhase = 0.0f;
			metalLead_.midPreFilter.Reset();
			metalLead_.bodyFilter.Reset();
			metalLead_.cabHpf.Reset();
			metalLead_.cabLpf.Reset();
		}

		metalLead_.stage = MetalLeadVoice::Stage::Attack;
		metalLead_.accented = accent;
		metalLead_.bendSemitones = accent ? -1.5f : -0.35f;
		metalLead_.sustainTimeSec = 0.0f;
		metalLead_.pluckEnv = 1.0f;
		metalLead_.velocity = velNorm;
	}

	void DspSynth::NoteOnForegroundStab(uint8_t midiNote, uint8_t velocity) noexcept {
		if (velocity == 0u) {
			return;
		}
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.1f, 1.0f);
		const float freqHz = static_cast<float>(music::MidiToFreqHz(clampedNote));

		PolyVoice* chosen = nullptr;
		uint64_t oldestOrder = UINT64_MAX;
		PolyVoice* oldestVoice = &polyVoices_[0];
		for (PolyVoice& v : polyVoices_) {
			if (v.stage == PolyVoice::Stage::Idle) {
				chosen = &v;
				break;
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
		chosen->channel = 2u;
		chosen->note = clampedNote;
		chosen->isForeground = true;
		chosen->fgGenre = profile_.genreId;
		chosen->ageOrder = ++voiceOrderCounter_;
		chosen->baseFreqHz = freqHz;
		chosen->phases = { 0.0f, 0.29f, 0.63f };
		chosen->ampEnv = 0.0f;
		chosen->filterEnv = 1.0f;
		chosen->velocity = velNorm;
		const int panIndex = static_cast<int>(clampedNote % 5u) - 2;
		chosen->pan = static_cast<float>(panIndex) * 0.28f;
	}

	void DspSynth::NoteOnBassEx(uint8_t midiNote,
								uint8_t velocity,
								bool accent,
								bool palmMute,
								music::WobbleRate wobbleRate) noexcept {
		if (velocity == 0u) {
			NoteOff(0u, midiNote);
			return;
		}

		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.05f, 1.0f);
		const float freqHz = static_cast<float>(music::MidiToFreqHz(clampedNote));
		const bool wasActive = (bass_.stage != AcidBassVoice::Stage::Idle && bass_.ampEnv > 0.05f);

		bass_.currentNote = clampedNote;
		bass_.targetFreqHz = freqHz;
		if (!wasActive) {
			bass_.currentFreqHz = freqHz;
			bass_.subPhase = 0.0f;
			bass_.oscPhase = 0.0f;
			bass_.osc2Phase = 0.27f;
			bass_.fmPhase = 0.0f;
			bass_.fifthPhase = 0.13f;
			bass_.octPhase = 0.41f;
			bass_.detuneRootPhase = 0.59f;
			bass_.wobbleLfoPhase = 0.0f;
			bass_.svf.Reset();
			bass_.preHpf.Reset();
			bass_.formant1Filter.Reset();
			bass_.formant2Filter.Reset();
			bass_.growlHpfL.Reset();
			bass_.growlHpfR.Reset();
			bass_.cabBodyL.Reset();
			bass_.cabBodyR.Reset();
			bass_.vowelVariant = static_cast<uint8_t>((bass_.vowelVariant + 1u) % 3u);
		} else if (wobbleRate != bass_.wobbleRate && wobbleRate != music::WobbleRate::None) {
			bass_.wobbleLfoPhase = 0.0f;
			bass_.vowelVariant = static_cast<uint8_t>((bass_.vowelVariant + 1u) % 3u);
		} else if (accent) {
			bass_.vowelVariant = static_cast<uint8_t>((bass_.vowelVariant + 1u) % 3u);
		}

		bass_.stage = AcidBassVoice::Stage::Attack;
		bass_.filterEnv = 1.0f;
		bass_.pickTransientEnv = 1.0f;
		bass_.velocity = velNorm;
		bass_.palmMute = palmMute;
		bass_.wobbleRate = wobbleRate;
		if (accent) {
			bass_.accent = std::max(0.65f, std::clamp((static_cast<float>(velocity) - 85.0f) / 42.0f, 0.0f, 1.0f));
		} else {
			bass_.accent = (velocity >= 100u) ? std::clamp((static_cast<float>(velocity) - 96.0f) / 31.0f, 0.0f, 1.0f) : 0.0f;
		}
	}

	void DspSynth::NoteOnMetalBass(uint8_t midiNote,
								   uint8_t velocity,
								   bool accent,
								   bool palmMute) noexcept {
		if (velocity == 0u) {
			NoteOffMetalBass(midiNote);
			return;
		}
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.08f, 1.0f);
		const float freqHz = std::max(32.0f, static_cast<float>(music::MidiToFreqHz(clampedNote)));
		const bool wasActive = (metalBass_.stage != MetalBassVoice::Stage::Idle && metalBass_.ampEnv > 0.04f);

		metalBass_.currentNote = clampedNote;
		metalBass_.targetFreqHz = freqHz;
		if (!wasActive) {
			metalBass_.currentFreqHz = freqHz;
			metalBass_.subPhase = 0.0f;
			metalBass_.bodyPhase = 0.0f;
			metalBass_.growlFilter.Reset();
			metalBass_.cabLpf.Reset();
		}
		metalBass_.stage = MetalBassVoice::Stage::Attack;
		metalBass_.pickEnv = 1.0f;
		metalBass_.velocity = velNorm;
		metalBass_.accent = accent;
		metalBass_.palmMute = palmMute;
	}

	void DspSynth::NoteOffMetalBass(uint8_t midiNote) noexcept {
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		if (metalBass_.stage != MetalBassVoice::Stage::Idle && metalBass_.currentNote == clampedNote) {
			metalBass_.stage = MetalBassVoice::Stage::Release;
		}
	}

	void DspSynth::NoteOff(uint8_t channel, uint8_t midiNote) noexcept {
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);

		if (channel == 0u) {
			if (bass_.stage != AcidBassVoice::Stage::Idle && bass_.currentNote == clampedNote) {
				bass_.stage = AcidBassVoice::Stage::Release;
			}
			return;
		}

		if (channel == 1u && profile_.metalLeadGuitarMode) {
			if (metalLead_.stage != MetalLeadVoice::Stage::Idle && metalLead_.currentNote == clampedNote) {
				metalLead_.stage = MetalLeadVoice::Stage::Release;
			}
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
		if (metalBass_.stage != MetalBassVoice::Stage::Idle) {
			metalBass_.stage = MetalBassVoice::Stage::Release;
		}
		if (metalLead_.stage != MetalLeadVoice::Stage::Idle) {
			metalLead_.stage = MetalLeadVoice::Stage::Release;
		}
		pinchHarmonic_.active = false;
		pinchHarmonic_.env = 0.0f;
		for (PolyVoice& v : polyVoices_) {
			if (v.stage != PolyVoice::Stage::Idle) {
				v.stage = PolyVoice::Stage::Release;
			}
		}
		drone_.active = false;
	}

	void DspSynth::TriggerPinchHarmonic(uint8_t midiNote, uint8_t velocity, float durationSec) noexcept {
		if (velocity == 0u) {
			return;
		}
		// Musical Heavy Octave / Fifth Power Accent (replaces shrill synthetic squeal)
		const uint8_t clampedNote = music::ClampMidiNote(midiNote);
		const float baseFreq = std::max(90.0f, static_cast<float>(music::MidiToFreqHz(clampedNote)));
		pinchHarmonic_.active = true;
		pinchHarmonic_.baseFreqHz = baseFreq;
		pinchHarmonic_.ageSec = 0.0f;
		pinchHarmonic_.durationSec = std::clamp(durationSec, 0.09f, 0.32f);
		pinchHarmonic_.oscPhase = 0.0f;
		pinchHarmonic_.fifthPhase = 0.14f;
		pinchHarmonic_.octPhase = 0.27f;
		pinchHarmonic_.harmPhase = 0.0f;
		pinchHarmonic_.vibratoPhase = 0.0f;
		pinchHarmonic_.env = 1.0f;
		pinchHarmonic_.velocity = std::clamp(static_cast<float>(velocity) / 127.0f, 0.25f, 1.0f);
		pinchHarmonic_.screamBpFilter.Reset();
		pinchHarmonic_.bodyFilter.Reset();
		pinchHarmonic_.cabHpf.Reset();
		pinchHarmonic_.cabLpf.Reset();
		pinchHarmonic_.screamBpFilter.SetParams(950.0f, 0.40f, sampleRate_);
		pinchHarmonic_.bodyFilter.SetParams(340.0f, 0.38f, sampleRate_);
		pinchHarmonic_.cabHpf.SetParams(135.0f, 0.32f, sampleRate_);
		pinchHarmonic_.cabLpf.SetParams(2750.0f, 0.24f, sampleRate_);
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
		breakdown_.tensionBeats = static_cast<double>(breakdownTensionBars_) * 4.0;
		breakdown_.dropBeats = static_cast<double>(breakdownDropBars_) * 4.0;
		breakdown_.riserFilter.Reset();
		breakdown_.riserFilter.SetParams(220.0f, 0.60f, sampleRate_);
		drone_.active = false;
		ClearSpotlightMode();
		exitRampTimerSec_ = 0.0f;
	}

	void DspSynth::CancelBreakdown() noexcept {
		breakdown_.active = false;
		breakdown_.phase = kBreakdownPhaseNone;
		breakdown_.elapsedBeats = 0.0;
		breakdown_.nextRollBeat = 0.0;
		breakdown_.rollStepCount = 0u;
	}

	void DspSynth::BeginBreakdownExitRamp() noexcept {
		exitRampTimerSec_ = 1.5f;
	}

	bool DspSynth::IsInBreakdownFinalBar() const noexcept {
		if (!breakdown_.active || breakdown_.phase != kBreakdownPhaseDrop) {
			return false;
		}
		const double tensionLen = std::max(4.0, breakdown_.tensionBeats);
		const double dropLen = std::max(8.0, breakdown_.dropBeats);
		const double dropElapsed = breakdown_.elapsedBeats - tensionLen;
		return dropElapsed >= std::max(0.0, dropLen - 4.0);
	}

	float DspSynth::BreakdownProgress() const noexcept {
		if (!breakdown_.active) {
			return 0.0f;
		}
		const double tensionLen = std::max(1.0, breakdown_.tensionBeats);
		const double dropLen = std::max(1.0, breakdown_.dropBeats);
		if (breakdown_.phase == kBreakdownPhaseTension) {
			return std::clamp(static_cast<float>(breakdown_.elapsedBeats / tensionLen), 0.0f, 1.0f);
		}
		if (breakdown_.phase == kBreakdownPhaseDrop) {
			return std::clamp(static_cast<float>((breakdown_.elapsedBeats - tensionLen) / dropLen), 0.0f, 1.0f);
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

	void DspSynth::TriggerForegroundDuck(float durationSec, float depth) noexcept {
		const float clampedDur = std::clamp(durationSec, 0.04f, 0.80f);
		fgDuckDepth_ = std::clamp(depth, 0.0f, 0.85f);
		fgDuckDecayCoeff_ = ExpDecayCoeff(clampedDur * 0.45f, sampleRate_);
		fgDuckEnv_ = 1.0f;
	}

	void DspSynth::SetSpotlightMode(SpotlightMode mode, float durationSec) noexcept {
		if (breakdown_.active || mode == SpotlightMode::None) {
			ClearSpotlightMode();
			return;
		}
		spotlightMode_ = mode;
		spotlightRemainingSec_ = std::clamp(durationSec, 0.08f, 4.0f);
	}

	void DspSynth::ClearSpotlightMode() noexcept {
		spotlightMode_ = SpotlightMode::None;
		spotlightRemainingSec_ = 0.0f;
	}

	void DspSynth::SetRailModulation(bool active, float progress01) noexcept {
		const float clampedProg = std::isfinite(progress01) ? std::clamp(progress01, 0.0f, 1.0f) : 0.0f;
		if (railActive_ && !active && (railProgressTarget_ >= 0.85f || railProgressSmoothed_ >= 0.85f || clampedProg >= 0.85f)) {
			ReleaseRailWithImpact();
			return;
		}
		SetRailModulationHold(active, clampedProg);
	}

	void DspSynth::SetRailModulationHold(bool active, float progress01) noexcept {
		const float clampedProg = std::isfinite(progress01) ? std::clamp(progress01, 0.0f, 1.0f) : 0.0f;
		if (!railActive_ && active) {
			railHpf1L_.Reset();
			railHpf1R_.Reset();
			railHpf2L_.Reset();
			railHpf2R_.Reset();
			if (delayBuffer_ != nullptr) {
				delayBuffer_->railEchoL.fill(0.0f);
				delayBuffer_->railEchoR.fill(0.0f);
			}
			railEchoWriteIdx_ = 0;
		}
		railActive_ = active;
		railProgressTarget_ = clampedProg;
	}

	void DspSynth::ReleaseRailWithImpact() noexcept {
		railActive_ = false;
		railEnv_ = 0.0f;
		railProgressTarget_ = 0.0f;
		railProgressSmoothed_ = 0.0f;
		railHpf1L_.Reset();
		railHpf1R_.Reset();
		railHpf2L_.Reset();
		railHpf2R_.Reset();
		railDropImpactEnv_ = 1.0f;
		railDropSubPhase_ = 0.0f;
		railReleaseEnv_ = 0.68f;
		railReleasePhase_ = 0.0f;
		TriggerDrum(music::kCrash, 125u);
	}

	void DspSynth::TriggerBarrierChoiceFx(bool dashedThrough) noexcept {
		if (dashedThrough) {
			driveSurgeEnv_ = 1.0f;
		} else {
			weaveWhooshActive_ = true;
			weaveWhooshTimeSec_ = 0.0f;
			weaveWhooshHp_.Reset();
			weaveWhooshHp_.SetParams(2200.0f, 0.48f, sampleRate_);
		}
	}

	float DspSynth::RenderKick() noexcept {
		if (!kick_.active) {
			return 0.0f;
		}

		const bool doubleBass = (profile_.doubleBassKickMode || doubleBassKickOverride_);
		const bool rapidRun = doubleBass && (lastKickIntervalSec_ < 0.17f);
		const float t = kick_.timeSec;
		const float pitchDecay = doubleBass ? std::min(profile_.kickPitchDecaySec, 0.020f) : profile_.kickPitchDecaySec;
		const float pitchEnv = std::exp(-t / std::max(0.004f, pitchDecay));
		const float freqHz = profile_.kickEndHz + (profile_.kickStartHz - profile_.kickEndHz) * pitchEnv;

		kick_.phase = WrapPhase(kick_.phase + freqHz * invSampleRate_);
		const float body = std::sin(kTwoPi * kick_.phase);

		// Monitor-audible upper-bass chest punch (165-220 Hz) + crisp bandpassed beater click (2.8-4.5 kHz)
		const bool metalOrDouble = (doubleBass || profile_.bassMode == BassSynthMode::MetalGuitarRiff);
		const float thumpHz = 165.0f + 55.0f * std::exp(-t / 0.016f);
		kick_.upperThumpPhase = WrapPhase(kick_.upperThumpPhase + thumpHz * invSampleRate_);
		const float upperThump = std::sin(kTwoPi * kick_.upperThumpPhase) * std::exp(-t / 0.026f) *
								 (metalOrDouble ? 0.58f : 0.44f);

		const float clickEnv = std::exp(-t / 0.0026f);
		const float rawClick = 0.60f * NextNoise() + 0.40f * std::sin(kTwoPi * WrapPhase(kick_.phase * 8.0f));
		float cLow = 0.0f, cBand = 0.0f, cHigh = 0.0f;
		kick_.beaterClickFilter.Process(rawClick, cLow, cBand, cHigh);
		const float clickGain = metalOrDouble
			? std::max(profile_.kickClickGain, 0.84f)
			: std::max(profile_.kickClickGain, 0.46f);
		const float click = (cBand * 1.75f + 0.38f * cHigh) * clickEnv * clickGain;

		const float ampDecaySec = rapidRun
			? 0.068f
			: (doubleBass ? std::min(profile_.kickAmpDecaySec, 0.105f) : profile_.kickAmpDecaySec);
		kick_.ampEnv *= ExpDecayCoeff(ampDecaySec * 0.35f, sampleRate_);
		kick_.timeSec += invSampleRate_;

		const float maxDur = rapidRun ? 0.16f : (doubleBass ? 0.22f : 0.55f);
		if (kick_.timeSec > maxDur || kick_.ampEnv < 1e-4f) {
			kick_.active = false;
			kick_.ampEnv = 0.0f;
		}

		const float raw = (body * kick_.ampEnv + upperThump + click) * kick_.velocity;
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
			// Punchy 200 Hz resonant shell body + 315 Hz overtone
			const float bodyFreq = 200.0f + 55.0f * std::exp(-t / 0.014f);
			snareClap_.bodyPhase = WrapPhase(snareClap_.bodyPhase + bodyFreq * invSampleRate_);
			snareClap_.bodyPhase2 = WrapPhase(snareClap_.bodyPhase2 + 315.0f * invSampleRate_);
			const float bodyEnv = std::exp(-t / 0.048f);
			const float body = (0.82f * std::sin(kTwoPi * snareClap_.bodyPhase) +
								0.18f * std::sin(kTwoPi * snareClap_.bodyPhase2)) * bodyEnv * 0.78f;

			const float noiseSample = NextNoise();
			float low = 0.0f;
			float band = 0.0f;
			float high = 0.0f;
			snareClap_.noiseFilter.Process(noiseSample, low, band, high);

			// Crisp 2.2 kHz transient snap so backbeats slam forward over heavy guitars
			float cLow = 0.0f;
			float cBand = 0.0f;
			float cHigh = 0.0f;
			snareClap_.crackFilter.Process(noiseSample, cLow, cBand, cHigh);
			const float crackEnv = std::exp(-t / 0.0070f);
			const float crackGain = (profile_.bassMode == BassSynthMode::MetalGuitarRiff) ? 1.15f : 0.65f;

			// Tight gated noise tail
			const float rawNoiseEnv = std::exp(-t / std::max(0.02f, profile_.snareDecaySec));
			const float gatedNoiseEnv = rawNoiseEnv * ((rawNoiseEnv < 0.22f) ? (rawNoiseEnv / 0.22f) : 1.0f);
			out = (body + (band + 0.45f * high) * gatedNoiseEnv * 1.12f + cBand * crackEnv * crackGain) *
				  snareClap_.velocity * profile_.snareClapLevel;
			if (t > std::max(0.20f, profile_.snareDecaySec * 2.4f)) {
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

	float DspSynth::RenderTom() noexcept {
		if (!tom_.active) {
			return 0.0f;
		}
		const float pitchEnv = std::exp(-tom_.timeSec / 0.028f);
		const float freqHz = tom_.endHz + (tom_.startHz - tom_.endHz) * pitchEnv;
		tom_.phase = WrapPhase(tom_.phase + freqHz * invSampleRate_);
		const float body = std::sin(kTwoPi * tom_.phase) * tom_.ampEnv;
		const float stick = NextNoise() * std::exp(-tom_.timeSec / 0.004f) * 0.35f;

		tom_.ampEnv *= ExpDecayCoeff(0.068f, sampleRate_);
		tom_.timeSec += invSampleRate_;
		if (tom_.timeSec > 0.24f || tom_.ampEnv < 1e-4f) {
			tom_.active = false;
			tom_.ampEnv = 0.0f;
		}
		return std::tanh((body + stick) * 1.45f) * tom_.velocity * profile_.snareClapLevel * 0.88f;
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

	void DspSynth::RenderCymbal(float& outL, float& outR) noexcept {
		outL = 0.0f;
		outR = 0.0f;
		if (!cymbal_.active) {
			return;
		}

		float metalOdd = 0.0f;
		float metalEven = 0.0f;
		for (size_t i = 0; i < kCymbalMetalFreqs.size(); ++i) {
			cymbal_.metalPhases[i] = WrapPhase(cymbal_.metalPhases[i] + kCymbalMetalFreqs[i] * invSampleRate_);
			const float sq = (cymbal_.metalPhases[i] < 0.5f) ? 1.0f : -1.0f;
			if ((i & 1u) == 0u) {
				metalEven += sq;
			} else {
				metalOdd += sq;
			}
		}
		const float noise = NextNoise();
		const float exciter = 0.44f * (metalEven + metalOdd) * (1.0f / 8.0f) + 0.56f * noise;

		float bpLow = 0.0f, bpBand = 0.0f, bpHigh = 0.0f;
		cymbal_.bpFilter.Process(exciter, bpLow, bpBand, bpHigh);

		float hpLow = 0.0f, hpBand = 0.0f, hpHigh = 0.0f;
		cymbal_.hpFilter.Process(exciter, hpLow, hpBand, hpHigh);

		float shBpLow = 0.0f, shBpBand = 0.0f, shBpHigh = 0.0f;
		cymbal_.shimmerBpFilter.Process(exciter, shBpLow, shBpBand, shBpHigh);

		float shHpLow = 0.0f, shHpBand = 0.0f, shHpHigh = 0.0f;
		cymbal_.shimmerHpFilter.Process(exciter, shHpLow, shHpBand, shHpHigh);

		cymbal_.attackEnv *= ExpDecayCoeff(0.004f, sampleRate_);
		const float shimmer = 0.65f * shBpBand + 0.55f * shHpHigh;
		const float attackSnap = shimmer * cymbal_.attackEnv * 0.90f;
		const float body = cymbal_.isChina
			? (0.58f * bpBand + 0.42f * hpHigh + 0.52f * shimmer)
			: (0.46f * bpBand + 0.44f * hpHigh + 0.62f * shimmer);
		const float stereoDiff = (metalEven - metalOdd) * 0.055f;
		const float gain = cymbal_.env * cymbal_.velocity * profile_.cymbalLevel *
						   (cymbal_.isRide ? 0.68f : (cymbal_.isChina ? 1.12f : 1.04f));

		outL = std::tanh((body + attackSnap + stereoDiff) * gain);
		outR = std::tanh((body + attackSnap - stereoDiff) * gain);

		cymbal_.env *= cymbal_.decayCoeff;
		if (cymbal_.env < 1e-4f) {
			cymbal_.active = false;
			cymbal_.env = 0.0f;
			cymbal_.attackEnv = 0.0f;
		}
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

	void DspSynth::RenderWobbleBass(float layerNorm,
									bool updateFilterCoeffs,
									float cutoffBoostHz,
									float& outL,
									float& outR) noexcept {
		outL = 0.0f;
		outR = 0.0f;
		if (bass_.stage == AcidBassVoice::Stage::Idle) {
			return;
		}

		const float glideCoeff = 1.0f - ExpDecayCoeff(profile_.bassGlideSec * 0.4f, sampleRate_);
		bass_.currentFreqHz += glideCoeff * (bass_.targetFreqHz - bass_.currentFreqHz);

		// Path A: Pure phase-locked sine sub-bass (42..85 Hz) — NEVER distorted
		float subFreq = std::max(28.0f, bass_.currentFreqHz);
		while (subFreq > 85.0f) {
			subFreq *= 0.5f;
		}
		while (subFreq < 42.0f) {
			subFreq *= 2.0f;
		}

		const float growlBaseHz = (bass_.currentFreqHz < 65.0f) ? (bass_.currentFreqHz * 2.0f) : bass_.currentFreqHz;
		const float modRatio = (bass_.vowelVariant == 1u) ? 3.0f : ((bass_.vowelVariant == 2u) ? 1.5f : 2.0f);
		const float oscDt = growlBaseHz * invSampleRate_;
		const float osc2Dt = (growlBaseHz * 1.0065f) * invSampleRate_;
		const float fmDt = (growlBaseHz * modRatio) * invSampleRate_;
		const float subDt = subFreq * invSampleRate_;

		bass_.subPhase = WrapPhase(bass_.subPhase + subDt);
		bass_.oscPhase = WrapPhase(bass_.oscPhase + oscDt);
		bass_.osc2Phase = WrapPhase(bass_.osc2Phase + osc2Dt);
		bass_.fmPhase = WrapPhase(bass_.fmPhase + fmDt);

		// Tempo-synced LFO rate (1/4, 1/8, 1/8T, 1/16)
		float cyclesPerBeat = 1.0f;
		switch (bass_.wobbleRate) {
		case music::WobbleRate::Quarter:       cyclesPerBeat = 1.0f; break;
		case music::WobbleRate::Eighth:        cyclesPerBeat = 2.0f; break;
		case music::WobbleRate::EighthTriplet: cyclesPerBeat = 3.0f; break;
		case music::WobbleRate::Sixteenth:     cyclesPerBeat = 4.0f; break;
		case music::WobbleRate::None:
		default:                               cyclesPerBeat = 1.0f; break;
		}
		const float lfoFreqHz = static_cast<float>(bpm_ / 60.0) * cyclesPerBeat;
		bass_.wobbleLfoPhase = WrapPhase(bass_.wobbleLfoPhase + lfoFreqHz * invSampleRate_);
		const float lfoShape = 0.5f - 0.5f * std::cos(kTwoPi * bass_.wobbleLfoPhase);

		// Amp ADSR
		const float attackStep = invSampleRate_ / 0.0035f;
		const float releaseCoeff = ExpDecayCoeff(0.045f, sampleRate_);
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
				return;
			}
		}

		bass_.filterEnv *= ExpDecayCoeff(0.20f, sampleRate_);

		const float cleanSubSine = std::sin(kTwoPi * bass_.subPhase) * profile_.bassSubMix * 0.85f;
		const bool enableGrowl = (!dubstepCleanSubOnly_ && bass_.wobbleRate != music::WobbleRate::None);

		float growlOutL = 0.0f;
		float growlOutR = 0.0f;
		if (enableGrowl) {
			const float fmIndex = profile_.wobbleFmAmount * (0.45f + 0.55f * lfoShape) * (0.45f + 0.55f * layerNorm) +
								  0.90f * bass_.filterEnv * bass_.accent;
			const float modSig = std::sin(kTwoPi * bass_.fmPhase);
			const float fmCarL = std::sin(kTwoPi * WrapPhase(bass_.oscPhase + fmIndex * modSig));
			const float fmCarR = std::sin(kTwoPi * WrapPhase(bass_.osc2Phase + fmIndex * 0.92f * modSig));
			const float sawSupport = BleppedSaw(bass_.oscPhase, oscDt) * 0.25f;
			const float fmInputL = fmCarL + sawSupport;
			const float fmInputR = fmCarR + sawSupport;

			if (updateFilterCoeffs) {
				const float openScale = 0.55f + 0.55f * smoothedFilterOpenness_;
				const float sweep = std::clamp((0.20f + 0.80f * lfoShape) * (0.45f + 0.55f * layerNorm) * openScale +
											   0.18f * bass_.accent + cutoffBoostHz * 0.00015f,
											   0.0f,
											   1.0f);
				float f1Hz = 420.0f;
				float f2Hz = 1450.0f;
				if (bass_.vowelVariant == 0u) {
					// "wah"
					f1Hz = 310.0f + 470.0f * sweep;
					f2Hz = 820.0f + 1430.0f * sweep;
				} else if (bass_.vowelVariant == 1u) {
					// "yoi"
					f1Hz = 280.0f + 420.0f * sweep;
					f2Hz = 2450.0f - 1350.0f * sweep;
				} else {
					// "growl"
					f1Hz = 240.0f + 340.0f * sweep;
					f2Hz = 1150.0f + 1650.0f * sweep;
				}
				const float formantRes = std::clamp(profile_.wobbleResonance + 0.10f * bass_.accent, 0.45f, 0.86f);
				bass_.formant1Filter.SetParams(std::clamp(f1Hz, 140.0f, 3500.0f), formantRes, sampleRate_);
				bass_.formant2Filter.SetParams(std::clamp(f2Hz, 220.0f, 3500.0f), formantRes, sampleRate_);
				bass_.growlHpfL.SetParams(130.0f, 0.24f, sampleRate_);
				bass_.growlHpfR.SetParams(130.0f, 0.24f, sampleRate_);
			}

			// Dual parallel resonant formant/vowel bandpass filters
			const float fmMono = 0.5f * (fmInputL + fmInputR);
			float f1Low = 0.0f, f1Band = 0.0f, f1High = 0.0f;
			float f2Low = 0.0f, f2Band = 0.0f, f2High = 0.0f;
			bass_.formant1Filter.Process(fmMono, f1Low, f1Band, f1High);
			bass_.formant2Filter.Process(fmMono, f2Low, f2Band, f2High);

			const float vowelSum = 1.20f * f1Band + 1.00f * f2Band;
			const float stereoSpread = (fmCarL - fmCarR) * 0.22f * lfoShape;

			// Asymmetric waveshaper grit on the mid/high formant path only
			const float gritDrive = profile_.wobbleGritDrive + 0.75f * bass_.accent;
			constexpr float kAsymBias = 0.14f;
			const float biasOff = std::tanh(kAsymBias * gritDrive);
			const float asymL = std::tanh((vowelSum + stereoSpread + kAsymBias) * gritDrive) - biasOff;
			const float asymR = std::tanh((vowelSum - stereoSpread + kAsymBias) * gritDrive) - biasOff;

			// 130 Hz high-pass ensures zero low-end mud interferes with the clean sine sub
			float gLowL = 0.0f, gBandL = 0.0f, gHighL = 0.0f;
			float gLowR = 0.0f, gBandR = 0.0f, gHighR = 0.0f;
			bass_.growlHpfL.Process(asymL, gLowL, gBandL, gHighL);
			bass_.growlHpfR.Process(asymR, gLowR, gBandR, gHighR);

			const float growlLevel = 0.62f * (0.45f + 0.55f * layerNorm);
			growlOutL = gHighL * growlLevel;
			growlOutR = gHighR * growlLevel;
		}

		const float gain = bass_.ampEnv * bass_.velocity * profile_.bassLevel;
		outL = (cleanSubSine + growlOutL) * gain;
		outR = (cleanSubSine + growlOutR) * gain;
	}

	void DspSynth::RenderMetalGuitar(float layerNorm,
									 bool updateFilterCoeffs,
									 float& outL,
									 float& outR) noexcept {
		outL = 0.0f;
		outR = 0.0f;
		if (bass_.stage == AcidBassVoice::Stage::Idle) {
			return;
		}

		// Tight zero-lag pitch tracking for articulated riffing
		const float glideCoeff = 1.0f - ExpDecayCoeff(0.004f, sampleRate_);
		bass_.currentFreqHz += glideCoeff * (bass_.targetFreqHz - bass_.currentFreqHz);

		// Power-chord intervals: root, perfect 5th (~1.4983x), octave (2.0x), and double-track detune (±6 cents)
		const float rootHz = bass_.currentFreqHz;
		const float fifthHz = rootHz * 1.498307f;
		const float octHz = rootHz * 2.0f;
		const float detuneHz = rootHz * 1.00347f;

		const float rootDt = rootHz * invSampleRate_;
		const float fifthDt = fifthHz * invSampleRate_;
		const float octDt = octHz * invSampleRate_;
		const float detuneDt = detuneHz * invSampleRate_;

		bass_.oscPhase = WrapPhase(bass_.oscPhase + rootDt);
		bass_.fifthPhase = WrapPhase(bass_.fifthPhase + fifthDt);
		bass_.octPhase = WrapPhase(bass_.octPhase + octDt);
		bass_.detuneRootPhase = WrapPhase(bass_.detuneRootPhase + detuneDt);
		bass_.subPhase = WrapPhase(bass_.subPhase + rootDt);

		// Fast pick-attack transient for chug definition
		bass_.pickTransientEnv *= ExpDecayCoeff(0.0035f, sampleRate_);
		const float pickClick = NextNoise() * bass_.pickTransientEnv * (bass_.palmMute ? 0.18f : 0.12f);

		// Dynamic palm-mute vs open ringing decay
		const float attackStep = invSampleRate_ / 0.0024f;
		const float decayTime = bass_.palmMute ? profile_.guitarPalmMuteDecaySec : profile_.guitarOpenDecaySec;
		const float sustainFloor = bass_.palmMute ? 0.06f : 0.72f;
		const float decayCoeff = ExpDecayCoeff(decayTime, sampleRate_);
		const float releaseCoeff = ExpDecayCoeff(bass_.palmMute ? 0.018f : 0.045f, sampleRate_);

		if (bass_.stage == AcidBassVoice::Stage::Attack) {
			bass_.ampEnv += attackStep;
			if (bass_.ampEnv >= 1.0f) {
				bass_.ampEnv = 1.0f;
				bass_.stage = AcidBassVoice::Stage::Sustain;
			}
		} else if (bass_.stage == AcidBassVoice::Stage::Sustain) {
			bass_.ampEnv = sustainFloor + (bass_.ampEnv - sustainFloor) * decayCoeff;
		} else if (bass_.stage == AcidBassVoice::Stage::Release) {
			bass_.ampEnv *= releaseCoeff;
			if (bass_.ampEnv < 1e-4f) {
				bass_.ampEnv = 0.0f;
				bass_.stage = AcidBassVoice::Stage::Idle;
				return;
			}
		}

		bass_.filterEnv *= ExpDecayCoeff(bass_.palmMute ? 0.038f : 0.24f, sampleRate_);

		const float warmSine = 0.15f * std::sin(kTwoPi * bass_.oscPhase);
		const float rawRoot = BleppedSaw(bass_.oscPhase, rootDt) + 0.18f * BleppedSquare(bass_.oscPhase, rootDt) + warmSine;
		const float rawFifth = BleppedSaw(bass_.fifthPhase, fifthDt);
		const float rawOct = BleppedSaw(bass_.octPhase, octDt);
		const float rawDetune = BleppedSaw(bass_.detuneRootPhase, detuneDt) + 0.16f * BleppedSquare(bass_.detuneRootPhase, detuneDt) + warmSine;

		// Tight pre-gain chord mix (double-tracked L/R variation)
		const float dryL = (0.58f * rawRoot + 0.40f * rawFifth + 0.18f * rawOct + pickClick) * 0.62f;
		const float dryR = (0.58f * rawDetune + 0.40f * rawFifth + 0.18f * rawOct + pickClick * 0.9f) * 0.62f;

		if (updateFilterCoeffs) {
			const float preCut = bass_.palmMute ? 115.0f : 92.0f;
			bass_.preHpf.SetParams(preCut, 0.24f, sampleRate_);

			const float openBoost = 0.72f + 0.26f * smoothedFilterOpenness_ + 0.12f * layerNorm;
			const float palmCutoff = 380.0f + 1250.0f * bass_.filterEnv;
			const float openCutoff = profile_.guitarCabHighHz * openBoost + 450.0f * bass_.filterEnv;
			const float cabHighHz = std::clamp(bass_.palmMute ? palmCutoff : openCutoff, 380.0f, 2850.0f);

			bass_.cabHpfL.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
			bass_.cabHpfR.SetParams(profile_.guitarCabLowHz, 0.34f, sampleRate_);
			bass_.cabLpfL.SetParams(cabHighHz, 0.24f, sampleRate_);
			bass_.cabLpfR.SetParams(cabHighHz * 1.02f, 0.24f, sampleRate_);
			bass_.cabBodyL.SetParams(340.0f, 0.36f, sampleRate_);
			bass_.cabBodyR.SetParams(340.0f, 0.36f, sampleRate_);
		}

		// Pre-EQ high-pass removes sub mud while adding warm low-mid body (~340 Hz) before saturation
		float preL = 0.0f;
		float preBand = 0.0f;
		float preHighL = 0.0f;
		bass_.preHpf.Process(dryL, preL, preBand, preHighL);
		float bodyLowL = 0.0f, bodyBandL = 0.0f, bodyHighL = 0.0f;
		float bodyLowR = 0.0f, bodyBandR = 0.0f, bodyHighR = 0.0f;
		bass_.cabBodyL.Process(preHighL, bodyLowL, bodyBandL, bodyHighL);
		const float rightRaw = dryR * 0.85f + preHighL * 0.15f;
		bass_.cabBodyR.Process(rightRaw, bodyLowR, bodyBandR, bodyHighR);

		const float preSigL = (preHighL + 0.46f * bodyBandL) * bass_.ampEnv;
		const float preSigR = (rightRaw + 0.46f * bodyBandR) * bass_.ampEnv;

		// Smooth soft-knee asymmetric tanh tube overdrive (zero harsh digital fizz)
		const float softPreL = preSigL / (1.0f + 0.35f * std::abs(preSigL));
		const float softPreR = preSigR / (1.0f + 0.35f * std::abs(preSigR));
		const float drive = profile_.guitarDrive * (bass_.palmMute ? 0.90f : 1.06f) * (1.0f + 0.16f * bass_.accent);
		const float bias = 0.11f;
		const float biasOff = std::tanh(drive * bias);
		const float stage1L = std::tanh(drive * (softPreL + bias)) - biasOff;
		const float stage1R = std::tanh(drive * (softPreR + bias)) - biasOff;
		const float stage2L = std::tanh(1.30f * stage1L);
		const float stage2R = std::tanh(1.30f * stage1R);

		// 4x12 Cabinet bandpass shaping (~125 Hz .. ~2.85 kHz)
		float dummyLow = 0.0f;
		float dummyBand = 0.0f;
		float hpL = 0.0f;
		float hpR = 0.0f;
		bass_.cabHpfL.Process(stage2L, dummyLow, dummyBand, hpL);
		bass_.cabHpfR.Process(stage2R, dummyLow, dummyBand, hpR);

		float cabOutL = 0.0f;
		float cabOutR = 0.0f;
		float dummyHigh = 0.0f;
		bass_.cabLpfL.Process(hpL, cabOutL, dummyBand, dummyHigh);
		bass_.cabLpfR.Process(hpR, cabOutR, dummyBand, dummyHigh);

		// Subtle sub-anchor (dedicated MetalBassVoice carries the full electric bass octave below)
		const float bassGuitarSub = std::sin(kTwoPi * bass_.subPhase) * bass_.ampEnv * (bass_.palmMute ? 0.05f : 0.07f);

		const float gain = bass_.velocity * profile_.guitarLevel;
		outL = std::tanh((cabOutL * 0.86f + bassGuitarSub) * 1.02f) * gain;
		outR = std::tanh((cabOutR * 0.86f + bassGuitarSub) * 1.02f) * gain;
	}

	float DspSynth::RenderMetalBass(bool updateFilterCoeffs) noexcept {
		if (metalBass_.stage == MetalBassVoice::Stage::Idle) {
			return 0.0f;
		}

		const float glideCoeff = 1.0f - ExpDecayCoeff(0.005f, sampleRate_);
		metalBass_.currentFreqHz += glideCoeff * (metalBass_.targetFreqHz - metalBass_.currentFreqHz);

		const float dt = metalBass_.currentFreqHz * invSampleRate_;
		metalBass_.subPhase = WrapPhase(metalBass_.subPhase + dt);
		metalBass_.bodyPhase = WrapPhase(metalBass_.bodyPhase + dt * 2.0f);
		metalBass_.pickEnv *= ExpDecayCoeff(0.0045f, sampleRate_);

		const float attackStep = invSampleRate_ / 0.0025f;
		const float decayTime = metalBass_.palmMute ? 0.062f : 0.42f;
		const float sustainFloor = metalBass_.palmMute ? 0.06f : 0.70f;
		const float decayCoeff = ExpDecayCoeff(decayTime, sampleRate_);
		const float releaseCoeff = ExpDecayCoeff(metalBass_.palmMute ? 0.020f : 0.050f, sampleRate_);

		if (metalBass_.stage == MetalBassVoice::Stage::Attack) {
			metalBass_.ampEnv += attackStep;
			if (metalBass_.ampEnv >= 1.0f) {
				metalBass_.ampEnv = 1.0f;
				metalBass_.stage = MetalBassVoice::Stage::Sustain;
			}
		} else if (metalBass_.stage == MetalBassVoice::Stage::Sustain) {
			metalBass_.ampEnv = sustainFloor + (metalBass_.ampEnv - sustainFloor) * decayCoeff;
		} else if (metalBass_.stage == MetalBassVoice::Stage::Release) {
			metalBass_.ampEnv *= releaseCoeff;
			if (metalBass_.ampEnv < 1e-4f) {
				metalBass_.ampEnv = 0.0f;
				metalBass_.stage = MetalBassVoice::Stage::Idle;
				return 0.0f;
			}
		}

		if (updateFilterCoeffs) {
			metalBass_.growlFilter.SetParams(metalBass_.accent ? 490.0f : 420.0f, 0.44f, sampleRate_);
			metalBass_.cabLpf.SetParams(metalBass_.palmMute ? 920.0f : 1550.0f, 0.28f, sampleRate_);
		}

		const float subFundamental = 0.72f * std::sin(kTwoPi * metalBass_.subPhase) +
									 0.28f * TriangleWave(metalBass_.subPhase);
		const float harmonicBody = BleppedSaw(metalBass_.subPhase, dt) * 0.55f +
								   TriangleWave(metalBass_.bodyPhase) * 0.35f +
								   NextNoise() * metalBass_.pickEnv * 0.24f;

		float gLow = 0.0f, gBand = 0.0f, gHigh = 0.0f;
		metalBass_.growlFilter.Process(harmonicBody, gLow, gBand, gHigh);
		const float drivenGrowl = std::tanh((gBand * 1.85f + gLow * 0.45f) * (metalBass_.accent ? 2.8f : 2.2f));

		float cLow = 0.0f, cBand = 0.0f, cHigh = 0.0f;
		metalBass_.cabLpf.Process(drivenGrowl, cLow, cBand, cHigh);

		const float mix = (subFundamental * 0.76f + cLow * 0.58f) * metalBass_.ampEnv * metalBass_.velocity * profile_.bassLevel;
		return std::tanh(mix * 1.18f) * 0.92f;
	}

	void DspSynth::RenderMetalLead(bool updateFilterCoeffs,
								   float& outL,
								   float& outR,
								   float& outSendL,
								   float& outSendR) noexcept {
		outL = 0.0f;
		outR = 0.0f;
		outSendL = 0.0f;
		outSendR = 0.0f;
		if (metalLead_.stage == MetalLeadVoice::Stage::Idle) {
			return;
		}

		// Smooth legato glide + expressive bend-into-note on accented hits
		const float glideCoeff = 1.0f - ExpDecayCoeff(0.012f, sampleRate_);
		metalLead_.currentFreqHz += glideCoeff * (metalLead_.targetFreqHz - metalLead_.currentFreqHz);
		metalLead_.bendSemitones *= ExpDecayCoeff(0.016f, sampleRate_);
		metalLead_.sustainTimeSec += invSampleRate_;

		// Delayed sinusoidal vibrato (~5.5 Hz, ±18 cents kicking in after ~120 ms sustain)
		metalLead_.vibratoPhase = WrapPhase(metalLead_.vibratoPhase + 5.5f * invSampleRate_);
		const float vibRamp = std::clamp((metalLead_.sustainTimeSec - 0.120f) / 0.080f, 0.0f, 1.0f);
		const float vibSemitones = 0.18f * vibRamp * std::sin(kTwoPi * metalLead_.vibratoPhase);
		const float totalSemis = metalLead_.bendSemitones + vibSemitones;
		const float pitchFactor = std::pow(2.0f, totalSemis / 12.0f);

		const float freqHz = std::clamp(metalLead_.currentFreqHz * pitchFactor, 30.0f, sampleRate_ * 0.42f);
		const float dt = freqHz * invSampleRate_;
		const float subDt = (freqHz * 0.5f) * invSampleRate_;

		metalLead_.oscPhase = WrapPhase(metalLead_.oscPhase + dt);
		metalLead_.subPhase = WrapPhase(metalLead_.subPhase + subDt);

		// Amp ADSR with long singing sustain
		const float attackStep = invSampleRate_ / 0.004f;
		const float sustainDecayCoeff = ExpDecayCoeff(1.35f, sampleRate_);
		const float releaseCoeff = ExpDecayCoeff(0.075f, sampleRate_);

		if (metalLead_.stage == MetalLeadVoice::Stage::Attack) {
			metalLead_.ampEnv += attackStep;
			if (metalLead_.ampEnv >= 1.0f) {
				metalLead_.ampEnv = 1.0f;
				metalLead_.stage = MetalLeadVoice::Stage::Sustain;
			}
		} else if (metalLead_.stage == MetalLeadVoice::Stage::Sustain) {
			metalLead_.ampEnv = 0.68f + (metalLead_.ampEnv - 0.68f) * sustainDecayCoeff;
		} else if (metalLead_.stage == MetalLeadVoice::Stage::Release) {
			metalLead_.ampEnv *= releaseCoeff;
			if (metalLead_.ampEnv < 1e-4f) {
				metalLead_.ampEnv = 0.0f;
				metalLead_.stage = MetalLeadVoice::Stage::Idle;
				return;
			}
		}

		metalLead_.pluckEnv *= ExpDecayCoeff(0.0045f, sampleRate_);
		const float pluckTransient = (NextNoise() * 0.45f + std::sin(kTwoPi * WrapPhase(metalLead_.oscPhase * 3.0f)) * 0.55f) *
									 metalLead_.pluckEnv * (metalLead_.accented ? 0.30f : 0.18f);

		// Bridge-humbucker pickup blend: rich saw + narrow pulse + subtle sub-harmonic
		const float saw = BleppedSaw(metalLead_.oscPhase, dt);
		const float narrowPulse = BleppedPulse(metalLead_.oscPhase, dt, 0.24f);
		const float subHarm = std::sin(kTwoPi * metalLead_.subPhase);
		const float pickupSig = 0.58f * saw + 0.34f * narrowPulse + 0.14f * subHarm + pluckTransient;

		if (updateFilterCoeffs) {
			metalLead_.midPreFilter.SetParams(980.0f, 0.38f, sampleRate_);
			metalLead_.bodyFilter.SetParams(380.0f, 0.36f, sampleRate_);
			metalLead_.cabHpf.SetParams(140.0f, 0.32f, sampleRate_);
			metalLead_.cabLpf.SetParams(2800.0f, 0.24f, sampleRate_);
		}

		// Warm low-mid body (~380 Hz) + gentle mid presence -> smooth soft-knee tube overdrive
		float midL = 0.0f;
		float midB = 0.0f;
		float midH = 0.0f;
		metalLead_.midPreFilter.Process(pickupSig, midL, midB, midH);
		float bodyL = 0.0f;
		float bodyB = 0.0f;
		float bodyH = 0.0f;
		metalLead_.bodyFilter.Process(pickupSig, bodyL, bodyB, bodyH);
		const float preBoosted = (pickupSig + 0.42f * bodyB + 0.48f * midB) * metalLead_.ampEnv;
		const float softPre = preBoosted / (1.0f + 0.32f * std::abs(preBoosted));

		constexpr float kLeadDrive = 3.6f;
		constexpr float kLeadBias = 0.10f;
		const float biasOff = std::tanh(kLeadDrive * kLeadBias);
		const float stage1 = std::tanh(kLeadDrive * (softPre + kLeadBias)) - biasOff;
		const float stage2 = std::tanh(1.35f * stage1);

		// 2-pole guitar cabinet filter (~140 Hz HPF + ~2.8 kHz LPF)
		float dummyLow = 0.0f;
		float dummyBand = 0.0f;
		float hpOut = 0.0f;
		metalLead_.cabHpf.Process(stage2, dummyLow, dummyBand, hpOut);
		float cabOut = 0.0f;
		float dummyHigh = 0.0f;
		metalLead_.cabLpf.Process(hpOut, cabOut, dummyBand, dummyHigh);

		const float gain = metalLead_.velocity * profile_.polyLeadLevel * 0.98f;
		const float mono = std::tanh(cabOut * 1.02f) * gain;
		outL = mono * 0.94f;
		outR = mono * 1.04f;
		const float sendAmt = std::max(profile_.delaySendLead, 0.30f);
		outSendL = outL * sendAmt;
		outSendR = outR * sendAmt;
	}

	void DspSynth::RenderPinchHarmonic(bool updateFilterCoeffs,
										 float& outL,
										 float& outR,
										 float& outSendL,
										 float& outSendR) noexcept {
		outL = 0.0f;
		outR = 0.0f;
		outSendL = 0.0f;
		outSendR = 0.0f;
		if (!pinchHarmonic_.active) {
			return;
		}

		pinchHarmonic_.ageSec += invSampleRate_;

		if (pinchHarmonic_.ageSec <= pinchHarmonic_.durationSec) {
			const float attackTarget = std::clamp(pinchHarmonic_.ageSec / 0.0045f, 0.15f, 1.0f);
			const float sustainCurve = 1.0f - 0.30f * (pinchHarmonic_.ageSec / pinchHarmonic_.durationSec);
			pinchHarmonic_.env = attackTarget * sustainCurve;
		} else {
			pinchHarmonic_.env *= ExpDecayCoeff(0.028f, sampleRate_);
			if (pinchHarmonic_.env < 1e-4f) {
				pinchHarmonic_.env = 0.0f;
				pinchHarmonic_.active = false;
				return;
			}
		}

		// Grounded Heavy Octave / Fifth Power Accent (subtle 14ms pick settle, zero shrill siren bend)
		const float pickSettleSemis = 0.12f * std::exp(-pinchHarmonic_.ageSec / 0.014f);
		const float pitchFactor = std::pow(2.0f, pickSettleSemis / 12.0f);

		const float rootHz = std::clamp(pinchHarmonic_.baseFreqHz * 0.5f * pitchFactor, 65.0f, sampleRate_ * 0.18f);
		const float fifthHz = rootHz * 1.498307f;
		const float octHz = rootHz * 2.0f;

		const float rootDt = rootHz * invSampleRate_;
		const float fifthDt = fifthHz * invSampleRate_;
		const float octDt = octHz * invSampleRate_;
		pinchHarmonic_.oscPhase = WrapPhase(pinchHarmonic_.oscPhase + rootDt);
		pinchHarmonic_.fifthPhase = WrapPhase(pinchHarmonic_.fifthPhase + fifthDt);
		pinchHarmonic_.octPhase = WrapPhase(pinchHarmonic_.octPhase + octDt);

		// Tight palm-muted low root + perfect 5th + crisp upper octave guitar accent
		const float rootSig = BleppedSaw(pinchHarmonic_.oscPhase, rootDt) + 0.18f * std::sin(kTwoPi * pinchHarmonic_.oscPhase);
		const float fifthSig = BleppedSaw(pinchHarmonic_.fifthPhase, fifthDt);
		const float octSig = BleppedSaw(pinchHarmonic_.octPhase, octDt);
		const float pickTransient = NextNoise() * 0.16f * std::exp(-pinchHarmonic_.ageSec / 0.006f);
		const float rawPickup = 0.54f * rootSig + 0.36f * fifthSig + 0.32f * octSig + pickTransient;

		if (updateFilterCoeffs) {
			pinchHarmonic_.screamBpFilter.SetParams(950.0f, 0.40f, sampleRate_);
			pinchHarmonic_.bodyFilter.SetParams(340.0f, 0.38f, sampleRate_);
			pinchHarmonic_.cabHpf.SetParams(135.0f, 0.32f, sampleRate_);
			pinchHarmonic_.cabLpf.SetParams(2750.0f, 0.24f, sampleRate_);
		}

		float bodyLow = 0.0f, bodyBand = 0.0f, bodyHigh = 0.0f;
		pinchHarmonic_.bodyFilter.Process(rawPickup, bodyLow, bodyBand, bodyHigh);
		float bpLow = 0.0f, bpBand = 0.0f, bpHigh = 0.0f;
		pinchHarmonic_.screamBpFilter.Process(rawPickup, bpLow, bpBand, bpHigh);
		const float shaped = (rawPickup * 0.72f + bodyBand * 0.48f + bpBand * 0.28f) * pinchHarmonic_.env;
		const float softPre = shaped / (1.0f + 0.35f * std::abs(shaped));

		constexpr float kAccentDrive = 3.8f;
		constexpr float kAccentBias = 0.10f;
		const float biasOff = std::tanh(kAccentDrive * kAccentBias);
		const float stage1 = std::tanh(kAccentDrive * (softPre + kAccentBias)) - biasOff;
		const float stage2 = std::tanh(1.30f * stage1);

		float hpLow = 0.0f, hpBand = 0.0f, hpOut = 0.0f;
		pinchHarmonic_.cabHpf.Process(stage2, hpLow, hpBand, hpOut);
		float cabOut = 0.0f, lpBand = 0.0f, lpHigh = 0.0f;
		pinchHarmonic_.cabLpf.Process(hpOut, cabOut, lpBand, lpHigh);

		const float gain = pinchHarmonic_.velocity * std::max(profile_.polyLeadLevel, 0.34f) * 0.96f;
		const float mono = std::tanh(cabOut * 1.02f) * gain;
		outL = mono * 0.94f;
		outR = mono * 1.06f;
		outSendL = outL * 0.26f;
		outSendR = outR * 0.26f;
	}

	void DspSynth::RenderBassOrRiff(float layerNorm,
									bool updateFilterCoeffs,
									float cutoffBoostHz,
									float& outL,
									float& outR) noexcept {
		switch (profile_.bassMode) {
		case BassSynthMode::DubstepWobble:
			RenderWobbleBass(layerNorm, updateFilterCoeffs, cutoffBoostHz, outL, outR);
			break;
		case BassSynthMode::MetalGuitarRiff:
			RenderMetalGuitar(layerNorm, updateFilterCoeffs, outL, outR);
			break;
		case BassSynthMode::AcidSub:
		case BassSynthMode::MelodicSub:
		default: {
			const float openDelta = (smoothedFilterOpenness_ - 0.5f) * 320.0f;
			const float mono = RenderAcidBass(layerNorm, updateFilterCoeffs, cutoffBoostHz + openDelta);
			outL = mono;
			outR = mono;
			break;
		}
		}
	}

	void DspSynth::RenderPolyVoices(float& outChordDryL,
									float& outChordDryR,
									float& outLeadDryL,
									float& outLeadDryR,
									float& outFgL,
									float& outFgR,
									float& outFgDuckableL,
									float& outFgDuckableR,
									float& outSendL,
									float& outSendR,
									float& outPeakEnv) noexcept {
		outChordDryL = 0.0f;
		outChordDryR = 0.0f;
		outLeadDryL = 0.0f;
		outLeadDryR = 0.0f;
		outFgL = 0.0f;
		outFgR = 0.0f;
		outFgDuckableL = 0.0f;
		outFgDuckableR = 0.0f;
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
			float attackStep = isPad ? padAttack : leadAttack;
			float decayCoeff = isPad ? padDecayCoeff : leadDecayCoeff;
			float releaseCoeff = isPad ? padReleaseCoeff : leadReleaseCoeff;
			float sustainLevel = v.isForeground ? 0.36f : (isPad ? 0.62f : 0.22f);

			if (v.isForeground) {
				switch (v.fgGenre) {
				case music::GenreId::MelodicHouse:
					attackStep = invSampleRate_ / 0.026f; // Lush sidechained bloom
					decayCoeff = ExpDecayCoeff(0.42f, sampleRate_);
					releaseCoeff = ExpDecayCoeff(0.32f, sampleRate_);
					sustainLevel = 0.66f;
					break;
				case music::GenreId::SymphonicMetal:
					attackStep = invSampleRate_ / 0.018f; // Bow swell
					decayCoeff = ExpDecayCoeff(0.38f, sampleRate_);
					releaseCoeff = ExpDecayCoeff(0.28f, sampleRate_);
					sustainLevel = 0.58f;
					break;
				case music::GenreId::Dubstep:
					attackStep = invSampleRate_ / 0.003f;
					decayCoeff = ExpDecayCoeff(0.18f, sampleRate_);
					releaseCoeff = ExpDecayCoeff(0.14f, sampleRate_);
					sustainLevel = 0.44f;
					break;
				case music::GenreId::GrooveMetal:
					attackStep = invSampleRate_ / 0.0025f;
					decayCoeff = ExpDecayCoeff(0.14f, sampleRate_);
					releaseCoeff = ExpDecayCoeff(0.08f, sampleRate_);
					sustainLevel = 0.28f;
					break;
				case music::GenreId::DarkTechno:
				default:
					attackStep = invSampleRate_ / 0.003f;
					decayCoeff = ExpDecayCoeff(0.11f, sampleRate_);
					releaseCoeff = ExpDecayCoeff(0.14f, sampleRate_);
					sustainLevel = 0.24f;
					break;
				}
			}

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
			if (!v.isForeground && v.filterEnv > outPeakEnv) {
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
			float voiceL = (0.44f * s0 + 0.44f * (1.0f + spread * 0.55f) * s1 + 0.44f * (1.0f - spread * 0.55f) * s2) * 0.48f;
			float voiceR = (0.44f * s0 + 0.44f * (1.0f - spread * 0.55f) * s1 + 0.44f * (1.0f + spread * 0.55f) * s2) * 0.48f;

			if (v.isForeground) {
				if (v.fgGenre == music::GenreId::Dubstep) {
					// Heavy low-mid reese/grit harmonic stab
					const float sq0 = BleppedSquare(v.phases[0], dtCenter) * 0.35f;
					voiceL = std::tanh((voiceL + sq0) * 2.4f) * 0.72f;
					voiceR = std::tanh((voiceR + sq0) * 2.4f) * 0.72f;
				} else if (v.fgGenre == music::GenreId::GrooveMetal) {
					// Crunchy tube-saturated power-chord stab for ChordCut spotlight
					const float sq0 = BleppedSquare(v.phases[0], dtCenter) * 0.32f;
					voiceL = std::tanh((voiceL + sq0) * 2.8f) * 0.80f;
					voiceR = std::tanh((voiceR + sq0) * 2.8f) * 0.80f;
				} else if (v.fgGenre == music::GenreId::SymphonicMetal) {
					// Warm string/choir harmonic blend
					const float tri = TriangleWave(v.phases[0]) * 0.38f;
					voiceL = voiceL * 0.72f + tri;
					voiceR = voiceR * 0.72f + tri;
				} else if (v.fgGenre == music::GenreId::DarkTechno) {
					// Dark resonant stab emphasize odd/filtered edge
					voiceL = std::tanh(voiceL * 1.45f) * 0.78f;
					voiceR = std::tanh(voiceR * 1.45f) * 0.78f;
				}
			}

			const float panL = std::clamp(1.0f - v.pan, 0.25f, 1.35f);
			const float panR = std::clamp(1.0f + v.pan, 0.25f, 1.35f);
			const float level = v.isForeground ? std::max(profile_.polyPadLevel, 0.48f) : (isPad ? profile_.polyPadLevel : profile_.polyLeadLevel);
			const float gain = v.ampEnv * v.velocity * level;

			const float gL = voiceL * gain * panL;
			const float gR = voiceR * gain * panR;

			if (v.isForeground) {
				if (v.fgGenre == music::GenreId::MelodicHouse) {
					outFgDuckableL += gL * 1.20f;
					outFgDuckableR += gR * 1.20f;
					outSendL += gL * 0.58f;
					outSendR += gR * 0.58f;
				} else if (v.fgGenre == music::GenreId::DarkTechno) {
					outFgL += gL * 1.05f;
					outFgR += gR * 1.05f;
					outSendL += gL * 0.72f;
					outSendR += gR * 0.72f;
				} else if (v.fgGenre == music::GenreId::SymphonicMetal) {
					outFgL += gL * 1.15f;
					outFgR += gR * 1.15f;
					outSendL += gL * 0.48f;
					outSendR += gR * 0.48f;
				} else {
					outFgL += gL * 1.15f;
					outFgR += gR * 1.15f;
					outSendL += gL * 0.40f;
					outSendR += gR * 0.40f;
				}
			} else {
				if (isPad) {
					outChordDryL += gL;
					outChordDryR += gR;
				} else {
					outLeadDryL += gL;
					outLeadDryR += gR;
				}
				const float sendAmt = isPad ? profile_.delaySendPad : profile_.delaySendLead;
				outSendL += gL * sendAmt;
				outSendR += gR * sendAmt;
			}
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

	float DspSynth::RenderWeaveWhoosh(bool updateFilterCoeffs) noexcept {
		if (!weaveWhooshActive_) {
			return 0.0f;
		}
		constexpr float kWeaveDur = 0.19f;
		const float normT = std::clamp(weaveWhooshTimeSec_ / kWeaveDur, 0.0f, 1.0f);
		const float env = std::sin(kPi * normT);
		if (updateFilterCoeffs) {
			const float sweepHz = 1800.0f + 5400.0f * normT;
			weaveWhooshHp_.SetParams(sweepHz, 0.48f, sampleRate_);
		}
		float low = 0.0f;
		float band = 0.0f;
		float high = 0.0f;
		weaveWhooshHp_.Process(NextNoise(), low, band, high);

		weaveWhooshTimeSec_ += invSampleRate_;
		if (weaveWhooshTimeSec_ >= kWeaveDur) {
			weaveWhooshActive_ = false;
		}
		return (high * 0.65f + band * 0.45f) * env * 0.22f;
	}

	float DspSynth::RenderBreakdownRiser(bool updateFilterCoeffs) noexcept {
		if (!breakdown_.active || breakdown_.phase != kBreakdownPhaseTension || profile_.metalBreakdownMode) {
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

		const double tensionLen = std::max(4.0, breakdown_.tensionBeats);
		const double totalLen = tensionLen + std::max(8.0, breakdown_.dropBeats);

		if (breakdown_.elapsedBeats < tensionLen) {
			breakdown_.phase = kBreakdownPhaseTension;
			// Accelerating snare/hat roll for electronic genres; Groove-Metal uses heavy half-time chug pattern instead
			if (!profile_.metalBreakdownMode &&
				breakdown_.elapsedBeats < (tensionLen - 0.25) &&
				breakdown_.elapsedBeats >= breakdown_.nextRollBeat) {
				const double p = breakdown_.elapsedBeats / tensionLen;
				double interval = 0.5;
				uint8_t snareVel = 70u;
				if (p < 0.50) {
					interval = 0.5;
					snareVel = static_cast<uint8_t>(60.0 + (p / 0.50) * 28.0);
				} else if (p < 0.8125) {
					interval = 0.25;
					snareVel = static_cast<uint8_t>(88.0 + ((p - 0.50) / 0.3125) * 26.0);
				} else {
					interval = 0.125;
					snareVel = static_cast<uint8_t>(110.0 + ((p - 0.8125) / 0.1875) * 15.0);
				}
				TriggerDrum(music::kSnare, snareVel);
				if ((breakdown_.rollStepCount & 1u) == 0u) {
					TriggerDrum(music::kClosedHat, static_cast<uint8_t>(std::min<int>(120, snareVel + 6)));
				}
				breakdown_.nextRollBeat += interval;
				++breakdown_.rollStepCount;
			}
		} else if (breakdown_.elapsedBeats < totalLen) {
			if (breakdown_.phase != kBreakdownPhaseDrop) {
				breakdown_.phase = kBreakdownPhaseDrop;
				// Slam into the drop climax
				TriggerDrum(music::kKick, 127u);
				TriggerDrum(music::kCrash, 120u);
			}
		} else {
			CancelBreakdown();
		}
	}

	void DspSynth::UpdateBusFilters(float layerNorm, float peakPolyEnv) noexcept {
		const float clampedLayer = std::clamp(layerNorm + (breakdown_.active ? 0.0f : smoothedMix_.filterBias), 0.0f, 1.0f);
		float baseCutoff = profile_.polyCutoffMinHz *
						   std::pow(profile_.polyCutoffMaxHz / profile_.polyCutoffMinHz, clampedLayer);
		float envBoost = profile_.polyEnvDepthHz * peakPolyEnv * (0.35f + 0.65f * clampedLayer);
		float res = profile_.polyResonance;

		if (breakdown_.active) {
			if (breakdown_.phase == kBreakdownPhaseTension && !profile_.metalBreakdownMode) {
				const float p = BreakdownProgress();
				if (p < 0.25f) {
					const float dipT = p / 0.25f;
					baseCutoff = baseCutoff * (1.0f - dipT) + 320.0f * dipT;
				} else {
					const float riseT = (p - 0.25f) / 0.75f;
					baseCutoff = 320.0f * std::pow(13500.0f / 320.0f, riseT);
				}
				res = std::clamp(res + 0.24f, 0.1f, 0.85f);
			} else if (smoothedDropBlend_ > 0.001f) {
				const float dropFloor = baseCutoff + (std::max(baseCutoff, 8500.0f) - baseCutoff) * smoothedDropBlend_;
				baseCutoff = dropFloor;
				envBoost *= (1.0f + 0.35f * smoothedDropBlend_);
			}
		} else if (smoothedDropBlend_ > 0.001f) {
			const float dropFloor = std::max(baseCutoff, 8500.0f);
			baseCutoff = baseCutoff + (dropFloor - baseCutoff) * smoothedDropBlend_;
			envBoost *= (1.0f + 0.35f * smoothedDropBlend_);
		}

		const float cutoffHz = std::clamp(baseCutoff + envBoost, 120.0f, 15000.0f);
		polyBusFilterL_.SetParams(cutoffHz, res, sampleRate_);
		polyBusFilterR_.SetParams(cutoffHz, res, sampleRate_);
	}

	void DspSynth::Render(float* outStereo,
						  uint32_t frameCount,
						  const float* externalOrchStereo,
						  float externalOrchGain,
						  const float* externalGuitarStereo,
						  float externalGuitarGain,
						  const float* externalBassStereo,
						  float externalBassGain) noexcept {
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
		const float railAttackSmoothCoeff = 1.0f - ExpDecayCoeff(0.014f, sampleRate_);
		const float railReleaseDecay = ExpDecayCoeff(0.085f, sampleRate_);
		const bool hasExternalOrch = (externalOrchStereo != nullptr && externalOrchGain > 0.0001f);
		const bool hasExternalGuitar = (externalGuitarStereo != nullptr && externalGuitarGain > 0.0001f);
		const bool hasExternalBass = (externalBassStereo != nullptr && externalBassGain > 0.0001f);
		const bool isMetalRiffMode = (profile_.bassMode == BassSynthMode::MetalGuitarRiff);

		for (uint32_t i = 0; i < frameCount; ++i) {
			UpdateBreakdownState();
			timeSinceLastKickSec_ = std::min(2.0f, timeSinceLastKickSec_ + invSampleRate_);

			if (exitRampTimerSec_ > 0.0f) {
				exitRampTimerSec_ = std::max(0.0f, exitRampTimerSec_ - invSampleRate_);
			}
			const float activeLayerCoeff = (exitRampTimerSec_ > 0.0f) ? exitRampSmoothCoeff_ : layerSmoothCoeff_;
			const float activeMixCoeff = (exitRampTimerSec_ > 0.0f) ? exitRampSmoothCoeff_ : mixSmoothCoeff_;

			smoothedLayer_ += activeLayerCoeff * (targetLayerFloat - smoothedLayer_);
			smoothedFilterOpenness_ += activeLayerCoeff * (targetFilterOpenness_ - smoothedFilterOpenness_);

			const float effDrumsTgt = breakdown_.active ? 1.0f : targetMix_.drumsGain;
			const float effBassTgt = breakdown_.active ? 1.0f : targetMix_.bassGain;
			const float effChordTgt = breakdown_.active ? 1.0f : targetMix_.chordGain;
			const float effLeadTgt = breakdown_.active ? 1.0f : targetMix_.leadGain;
			const float effOrchTgt = breakdown_.active ? 1.0f : targetMix_.orchestraGain;
			const float effBiasTgt = breakdown_.active ? 0.0f : targetMix_.filterBias;

			smoothedMix_.drumsGain += activeMixCoeff * (effDrumsTgt - smoothedMix_.drumsGain);
			smoothedMix_.bassGain += activeMixCoeff * (effBassTgt - smoothedMix_.bassGain);
			smoothedMix_.chordGain += activeMixCoeff * (effChordTgt - smoothedMix_.chordGain);
			smoothedMix_.leadGain += activeMixCoeff * (effLeadTgt - smoothedMix_.leadGain);
			smoothedMix_.orchestraGain += activeMixCoeff * (effOrchTgt - smoothedMix_.orchestraGain);
			smoothedMix_.filterBias += activeMixCoeff * (effBiasTgt - smoothedMix_.filterBias);

			// Spotlight Mix Override timer & asymmetric attack (~18ms) / release (~300ms) smoothing
			if (breakdown_.active) {
				ClearSpotlightMode();
			} else if (spotlightMode_ != SpotlightMode::None) {
				spotlightRemainingSec_ -= invSampleRate_;
				if (spotlightRemainingSec_ <= 0.0f) {
					spotlightMode_ = SpotlightMode::None;
					spotlightRemainingSec_ = 0.0f;
				}
			}
			const SpotlightBusGains tgtSpot = TargetGainsForSpotlight(spotlightMode_);
			const float spotCoeff = (spotlightMode_ != SpotlightMode::None) ? spotlightAttackCoeff_ : spotlightReleaseCoeff_;
			spotlightGains_.drums += spotCoeff * (tgtSpot.drums - spotlightGains_.drums);
			spotlightGains_.bass += spotCoeff * (tgtSpot.bass - spotlightGains_.bass);
			spotlightGains_.rhythmGuitar += spotCoeff * (tgtSpot.rhythmGuitar - spotlightGains_.rhythmGuitar);
			spotlightGains_.chords += spotCoeff * (tgtSpot.chords - spotlightGains_.chords);
			spotlightGains_.orchestra += spotCoeff * (tgtSpot.orchestra - spotlightGains_.orchestra);
			spotlightGains_.lead += spotCoeff * (tgtSpot.lead - spotlightGains_.lead);
			spotlightGains_.fgStab += spotCoeff * (tgtSpot.fgStab - spotlightGains_.fgStab);

			const float layerNorm = std::clamp(smoothedLayer_ / 4.0f, 0.0f, 1.0f);
			const bool updateCoeffs = ((coeffUpdateCounter_++ & 7u) == 0u);
			const bool inDrop = (breakdown_.active && breakdown_.phase == kBreakdownPhaseDrop);
			const float dropBlendTarget = inDrop ? 1.0f : 0.0f;
			const float dropBlendCoeff = inDrop ? mixSmoothCoeff_ : exitRampSmoothCoeff_;
			smoothedDropBlend_ += dropBlendCoeff * (dropBlendTarget - smoothedDropBlend_);

			// 1. Drums + Toms + Cymbals + Whoosh + Weave Whoosh + Breakdown Riser
			const float kick = RenderKick();
			const float snareClap = RenderSnareClap();
			const float tom = RenderTom();
			const float hats = RenderHiHat(closedHat_) + RenderHiHat(openHat_);
			float cymL = 0.0f;
			float cymR = 0.0f;
			RenderCymbal(cymL, cymR);
			const float whoosh = RenderDashWhoosh();
			const float weaveWhoosh = RenderWeaveWhoosh(updateCoeffs);
			const float riser = RenderBreakdownRiser(updateCoeffs);

			// 2. Bass / Wobble / Distorted Rhythm Guitar Riff + Dedicated Metal Bass Guitar + Amp-Modeled Lead Guitar
			const float normalBassBoostHz = smoothedMix_.filterBias * 520.0f;
			const float bassBoostHz = normalBassBoostHz + (1400.0f - normalBassBoostHz) * smoothedDropBlend_;
			float bassL = 0.0f;
			float bassR = 0.0f;
			RenderBassOrRiff(layerNorm, updateCoeffs, bassBoostHz, bassL, bassR);
			if (isMetalRiffMode) {
				bassL *= smoothedMix_.bassGain * spotlightGains_.rhythmGuitar;
				bassR *= smoothedMix_.bassGain * spotlightGains_.rhythmGuitar;
			} else {
				bassL *= smoothedMix_.bassGain * spotlightGains_.bass;
				bassR *= smoothedMix_.bassGain * spotlightGains_.bass;
			}

			// Dedicated Heavy Metal Bass Guitar bus (native DSP MetalBassVoice + optional TSF Picked Bass 34)
			float metalBassSig = RenderMetalBass(updateCoeffs);
			if (hasExternalBass) {
				const float inBass = 0.5f * (externalBassStereo[i * 2u] + externalBassStereo[i * 2u + 1u]) * externalBassGain;
				float bLow = 0.0f, bBand = 0.0f, bHigh = 0.0f;
				extBassGrowlFilter_.Process(inBass, bLow, bBand, bHigh);
				const float satBass = std::tanh((inBass * 0.72f + bBand * 1.15f) * 2.1f);
				float cLow = 0.0f, cBand = 0.0f, cHigh = 0.0f;
				extBassCabLpf_.Process(satBass, cLow, cBand, cHigh);
				metalBassSig += cLow * profile_.bassLevel * 1.05f;
			}
			metalBassSig *= smoothedMix_.bassGain * spotlightGains_.bass;

			float metalLeadL = 0.0f;
			float metalLeadR = 0.0f;
			float metalLeadSendL = 0.0f;
			float metalLeadSendR = 0.0f;
			RenderMetalLead(updateCoeffs, metalLeadL, metalLeadR, metalLeadSendL, metalLeadSendR);
			metalLeadL *= smoothedMix_.leadGain * spotlightGains_.lead;
			metalLeadR *= smoothedMix_.leadGain * spotlightGains_.lead;
			metalLeadSendL *= smoothedMix_.leadGain * spotlightGains_.lead;
			metalLeadSendR *= smoothedMix_.leadGain * spotlightGains_.lead;

			float pinchL = 0.0f;
			float pinchR = 0.0f;
			float pinchSendL = 0.0f;
			float pinchSendR = 0.0f;
			RenderPinchHarmonic(updateCoeffs, pinchL, pinchR, pinchSendL, pinchSendR);
			const float pinchScale = std::max(smoothedMix_.leadGain, 0.78f) * spotlightGains_.lead;
			metalLeadL += pinchL * pinchScale;
			metalLeadR += pinchR * pinchScale;
			metalLeadSendL += pinchSendL * pinchScale;
			metalLeadSendR += pinchSendR * pinchScale;

			// Sampled TSF Electric Guitar -> Warm Tube Amp + Tight Cabinet EQ (140 Hz / 360 Hz body / 2.75 kHz cab LPF)
			float extGtrL = 0.0f;
			float extGtrR = 0.0f;
			if (hasExternalGuitar) {
				const float inL = externalGuitarStereo[i * 2u] * externalGuitarGain;
				const float inR = externalGuitarStereo[i * 2u + 1u] * externalGuitarGain;
				const float gtrMono = 0.5f * (inL + inR);

				float bLow = 0.0f;
				float bBand = 0.0f;
				float bHigh = 0.0f;
				extGtrBiteFilter_.Process(gtrMono, bLow, bBand, bHigh);
				float bodyLow = 0.0f;
				float bodyBand = 0.0f;
				float bodyHigh = 0.0f;
				extGtrBodyFilter_.Process(gtrMono, bodyLow, bodyBand, bodyHigh);
				const float preBoost = gtrMono + 0.45f * bodyBand + 0.38f * bBand;
				const float softPre = preBoost / (1.0f + 0.32f * std::abs(preBoost));

				constexpr float kExtGtrDrive = 3.4f;
				constexpr float kExtGtrBias = 0.09f;
				const float biasOff = std::tanh(kExtGtrDrive * kExtGtrBias);
				const float st1 = std::tanh(kExtGtrDrive * (softPre + kExtGtrBias)) - biasOff;
				const float st2 = std::tanh(1.30f * st1);

				float dummyLow = 0.0f;
				float dummyBand = 0.0f;
				float hpOut = 0.0f;
				extGtrCabHpf_.Process(st2, dummyLow, dummyBand, hpOut);
				float cabOut = 0.0f;
				float dummyHigh = 0.0f;
				extGtrCabLpf_.Process(hpOut, cabOut, dummyBand, dummyHigh);

				const float gtrGain = std::max(profile_.polyLeadLevel, 0.40f) * smoothedMix_.leadGain * spotlightGains_.lead;
				const float amped = std::tanh(cabOut * 1.04f) * gtrGain;
				extGtrL = amped * 0.95f;
				extGtrR = amped * 1.05f;
				const float gtrSend = std::max(profile_.delaySendLead, 0.30f);
				metalLeadSendL += extGtrL * gtrSend;
				metalLeadSendR += extGtrR * gtrSend;
			}

			// 3. Polyphonic Supersaw / Pluck Voices & Continuous Stereo Drone Pad
			float chordDryL = 0.0f;
			float chordDryR = 0.0f;
			float leadDryL = 0.0f;
			float leadDryR = 0.0f;
			float fgPolyL = 0.0f;
			float fgPolyR = 0.0f;
			float fgDuckableL = 0.0f;
			float fgDuckableR = 0.0f;
			float delaySendL = metalLeadSendL;
			float delaySendR = metalLeadSendR;
			float peakPolyEnv = 0.0f;
			RenderPolyVoices(chordDryL,
							 chordDryR,
							 leadDryL,
							 leadDryR,
							 fgPolyL,
							 fgPolyR,
							 fgDuckableL,
							 fgDuckableR,
							 delaySendL,
							 delaySendR,
							 peakPolyEnv);

			const float polyDryL = chordDryL * smoothedMix_.chordGain * spotlightGains_.chords +
								   leadDryL * smoothedMix_.leadGain * spotlightGains_.lead;
			const float polyDryR = chordDryR * smoothedMix_.chordGain * spotlightGains_.chords +
								   leadDryR * smoothedMix_.leadGain * spotlightGains_.lead;

			fgPolyL *= spotlightGains_.fgStab;
			fgPolyR *= spotlightGains_.fgStab;
			fgDuckableL *= spotlightGains_.fgStab;
			fgDuckableR *= spotlightGains_.fgStab;

			float droneDryL = 0.0f;
			float droneDryR = 0.0f;
			float droneSendL = 0.0f;
			float droneSendR = 0.0f;
			RenderDroneVoice(droneDryL, droneDryR, droneSendL, droneSendR, updateCoeffs);
			delaySendL += droneSendL;
			delaySendR += droneSendR;

			// Hybrid Orchestral Bus (GeneralUser-GS.sf2 routed through HPF, 2.4 kHz presence, stereo width & delay)
			float orchDryL = 0.0f;
			float orchDryR = 0.0f;
			if (hasExternalOrch) {
				const float inOrchL = externalOrchStereo[i * 2u] * externalOrchGain * smoothedMix_.orchestraGain * spotlightGains_.orchestra;
				const float inOrchR = externalOrchStereo[i * 2u + 1u] * externalOrchGain * smoothedMix_.orchestraGain * spotlightGains_.orchestra;
				float oLow = 0.0f;
				float oBand = 0.0f;
				float hpL = 0.0f;
				float hpR = 0.0f;
				orchHpfL_.Process(inOrchL, oLow, oBand, hpL);
				orchHpfR_.Process(inOrchR, oLow, oBand, hpR);

				float pLowL = 0.0f, pBandL = 0.0f, pHighL = 0.0f;
				float pLowR = 0.0f, pBandR = 0.0f, pHighR = 0.0f;
				orchPresenceL_.Process(hpL, pLowL, pBandL, pHighL);
				orchPresenceR_.Process(hpR, pLowR, pBandR, pHighR);

				const float presL = hpL + 0.26f * pBandL;
				const float presR = hpR + 0.26f * pBandR;
				const float mid = 0.5f * (presL + presR);
				const float side = 0.5f * (presL - presR) * 1.28f;
				orchDryL = std::tanh((mid + side) * 1.05f);
				orchDryR = std::tanh((mid - side) * 1.05f);
				delaySendL += orchDryL * 0.24f;
				delaySendR += orchDryR * 0.24f;
			}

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

			// 5. Kick-Triggered Sidechain + Drum-Cut Transient Punch (~40ms) + Foreground Duck
			const float duckGain = 1.0f - std::clamp(profile_.sidechainDepth * sidechainEnv_, 0.0f, 0.88f);
			const float orchDuckGain = 1.0f - std::clamp(profile_.sidechainDepth * 0.45f * sidechainEnv_, 0.0f, 0.18f);
			const float droneDuckGain = 1.0f - std::clamp(profile_.sidechainDepth * 0.70f * sidechainEnv_, 0.0f, 0.72f);
			sidechainEnv_ *= sidechainDecayCoeff_;
			if (sidechainEnv_ < 1e-5f) {
				sidechainEnv_ = 0.0f;
			}
			kickPulse_ *= kickPulseDecayCoeff_;
			if (kickPulse_ < 1e-5f) {
				kickPulse_ = 0.0f;
			}

			const float transientCutGain = 1.0f - std::clamp(0.26f * drumTransientDuckEnv_, 0.0f, 0.30f);
			drumTransientDuckEnv_ *= drumTransientDuckDecayCoeff_;
			if (drumTransientDuckEnv_ < 1e-5f) {
				drumTransientDuckEnv_ = 0.0f;
			}

			// Crisp 30ms full-band kick transient duck (~0.55x on guitars/bass/pads) + 35ms snare duck
			const float kickCarveGain = 1.0f - std::clamp(0.45f * kickTransientCarveEnv_, 0.0f, 0.45f);
			kickTransientCarveEnv_ *= kickTransientCarveDecayCoeff_;
			if (kickTransientCarveEnv_ < 1e-5f) {
				kickTransientCarveEnv_ = 0.0f;
			}
			const float snareDuckGain = 1.0f - std::clamp(0.44f * snareTransientDuckEnv_, 0.0f, 0.48f);
			snareTransientDuckEnv_ *= snareTransientDuckDecayCoeff_;
			if (snareTransientDuckEnv_ < 1e-5f) {
				snareTransientDuckEnv_ = 0.0f;
			}

			const float fgDuckGain = 1.0f - std::clamp(fgDuckDepth_ * fgDuckEnv_, 0.0f, 0.85f);
			fgDuckEnv_ *= fgDuckDecayCoeff_;
			if (fgDuckEnv_ < 1e-5f) {
				fgDuckEnv_ = 0.0f;
			}

			const float rhythmDuck = isMetalRiffMode
				? (duckGain * transientCutGain * kickCarveGain * snareDuckGain)
				: (duckGain * kickCarveGain);
			const float metalBassDuck = duckGain * kickCarveGain;
			const float duckedBassL = (bassL * rhythmDuck + metalBassSig * metalBassDuck) * fgDuckGain;
			const float duckedBassR = (bassR * rhythmDuck + metalBassSig * metalBassDuck) * fgDuckGain;
			const float duckedPolyL = ((polyLowL + (metalLeadL + extGtrL) * transientCutGain + delayOutL) * duckGain * kickCarveGain +
									   droneDryL * droneDuckGain * kickCarveGain +
									   orchDryL * orchDuckGain * transientCutGain * kickCarveGain) * fgDuckGain;
			const float duckedPolyR = ((polyLowR + (metalLeadR + extGtrR) * transientCutGain + delayOutR) * duckGain * kickCarveGain +
									   droneDryR * droneDuckGain * kickCarveGain +
									   orchDryR * orchDuckGain * transientCutGain * kickCarveGain) * fgDuckGain;
			const float sidechainedFgL = fgDuckableL * duckGain;
			const float sidechainedFgR = fgDuckableR * duckGain;

			// 6. Sum Drums (pre-saturation kick presence boost + arrangement/spotlight drumsGain + foreground duck) + Ducked Mix
			const float drumScale = smoothedMix_.drumsGain * spotlightGains_.drums * fgDuckGain;
			const float drumMono = (kick * 1.16f + snareClap + tom + hats) * drumScale + (whoosh + riser) * fgDuckGain + weaveWhoosh;
			float rawL = drumMono + cymL * drumScale + duckedBassL + duckedPolyL + fgPolyL + sidechainedFgL;
			float rawR = drumMono + cymR * drumScale + duckedBassR + duckedPolyR + fgPolyR + sidechainedFgR;

			// 7. Aggressive Cascaded 2-Pole Master DJ High-Pass (55 -> 3400 Hz) + Resonant Peak + Tempo-Synced Echo + Slam
			railEnv_ += railAttackSmoothCoeff * ((railActive_ ? 1.0f : 0.0f) - railEnv_);
			railProgressSmoothed_ += railAttackSmoothCoeff * (railProgressTarget_ - railProgressSmoothed_);
			if (railEnv_ > 1e-4f && delayBuffer_ != nullptr) {
				const float p = std::clamp(railProgressSmoothed_, 0.0f, 1.0f);
				if (updateCoeffs) {
					const float hpfHz = 55.0f * std::pow(3400.0f / 55.0f, p);
					const float qRes = std::clamp(0.42f + 0.44f * p, 0.38f, 0.86f);
					const float qRes2 = std::clamp(0.26f + 0.24f * p, 0.22f, 0.52f);
					railHpf1L_.SetParams(hpfHz, qRes, sampleRate_);
					railHpf1R_.SetParams(hpfHz, qRes, sampleRate_);
					railHpf2L_.SetParams(hpfHz, qRes2, sampleRate_);
					railHpf2R_.SetParams(hpfHz, qRes2, sampleRate_);
				}

				float l1 = 0.0f, b1 = 0.0f, h1 = 0.0f;
				float l2 = 0.0f, b2 = 0.0f, h2 = 0.0f;
				railHpf1L_.Process(rawL, l1, b1, h1);
				railHpf2L_.Process(h1, l2, b2, h2);
				const float sweptL = h2 + std::tanh(b1 * (0.42f * p));

				float r1l = 0.0f, r1b = 0.0f, r1h = 0.0f;
				float r2l = 0.0f, r2b = 0.0f, r2h = 0.0f;
				railHpf1R_.Process(rawR, r1l, r1b, r1h);
				railHpf2R_.Process(r1h, r2l, r2b, r2h);
				const float sweptR = r2h + std::tanh(r1b * (0.42f * p));

				// Subtle tempo-synced beat-stutter / echo wash (1/8th -> 1/16th as p rises)
				const float echoBeats = (p > 0.65f) ? 0.25f : 0.50f;
				const size_t echoDelaySamples = std::clamp(
					static_cast<size_t>(std::lround(beatSec * echoBeats * sampleRate_)),
					size_t{ 64 },
					kRailEchoBufSize - 1u);
				const size_t echoReadIdx = (railEchoWriteIdx_ + kRailEchoBufSize - echoDelaySamples) % kRailEchoBufSize;
				const float echoL = delayBuffer_->railEchoL[echoReadIdx];
				const float echoR = delayBuffer_->railEchoR[echoReadIdx];
				const float echoFb = 0.28f + 0.18f * p;
				delayBuffer_->railEchoL[railEchoWriteIdx_] = FlushDenormal(sweptL + echoR * echoFb);
				delayBuffer_->railEchoR[railEchoWriteIdx_] = FlushDenormal(sweptR + echoL * echoFb);
				railEchoWriteIdx_ = (railEchoWriteIdx_ + 1u) % kRailEchoBufSize;

				const float echoWet = 0.18f + 0.22f * p;
				const float djL = sweptL + echoL * echoWet;
				const float djR = sweptR + echoR * echoWet;
				rawL = rawL * (1.0f - railEnv_) + djL * railEnv_;
				rawR = rawR * (1.0f - railEnv_) + djR * railEnv_;
			}

			if (railDropImpactEnv_ > 1e-4f) {
				const float dropChestHz = 50.0f + 115.0f * (railDropImpactEnv_ * railDropImpactEnv_);
				railDropSubPhase_ = WrapPhase(railDropSubPhase_ + dropChestHz * invSampleRate_);
				const float subBoom = (std::sin(kTwoPi * railDropSubPhase_) * 0.65f +
									   std::sin(kTwoPi * WrapPhase(railDropSubPhase_ * 0.5f)) * 0.35f) *
									  railDropImpactEnv_ * 0.44f;
				const float impactBoost = 1.0f + 0.34f * railDropImpactEnv_; // ~ +2.5 dB bass-drop slam
				rawL = rawL * impactBoost + subBoom;
				rawR = rawR * impactBoost + subBoom;
				railDropImpactEnv_ *= railDropImpactDecayCoeff_;
				if (railDropImpactEnv_ < 1e-4f) {
					railDropImpactEnv_ = 0.0f;
				}
			}

			if (railReleaseEnv_ > 1e-4f) {
				railReleasePhase_ = WrapPhase(railReleasePhase_ + 880.0f * invSampleRate_);
				const float chime = (std::sin(kTwoPi * railReleasePhase_) +
									 0.5f * std::sin(kTwoPi * WrapPhase(railReleasePhase_ * 1.5f))) *
									railReleaseEnv_ * 0.14f;
				rawL += chime;
				rawR += chime;
				railReleaseEnv_ *= railReleaseDecay;
				if (railReleaseEnv_ < 1e-4f) {
					railReleaseEnv_ = 0.0f;
				}
			}

			// 8. Master Bus Saturation (with Barrier Dash Drive Surge) & -1 dB Ceiling
			const float surgeBoost = 1.0f + 0.32f * driveSurgeEnv_;
			driveSurgeEnv_ *= driveSurgeDecayCoeff_;
			if (driveSurgeEnv_ < 1e-5f) {
				driveSurgeEnv_ = 0.0f;
			}

			const float drive = profile_.masterDrive * (1.0f + 0.28f * smoothedDropBlend_) * surgeBoost;
			float outL = profile_.masterCeiling * std::tanh(rawL * drive);
			float outR = profile_.masterCeiling * std::tanh(rawR * drive);

			outL = std::isfinite(outL) ? std::clamp(outL, -1.0f, 1.0f) : 0.0f;
			outR = std::isfinite(outR) ? std::clamp(outR, -1.0f, 1.0f) : 0.0f;

			outStereo[i * 2u] = outL;
			outStereo[i * 2u + 1u] = outR;
		}
	}

} // namespace audio
