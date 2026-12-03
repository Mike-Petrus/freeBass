#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace audio {

	// Embedded 64-tap FIR 4x12 guitar cabinet impulse response.
	// 100% allocation-free and real-time safe after Init().
	class GuitarCabIR {
	public:
		static constexpr size_t kCabIrTaps = 64u;

		void Init(float sampleRate = 44100.0f) noexcept;
		void Reset() noexcept;
		void CopyKernelFrom(const GuitarCabIR& other) noexcept;

		void ProcessStereo(float inL, float inR, float& outL, float& outR) noexcept;

		const std::array<float, kCabIrTaps>& Kernel() const noexcept { return kernel_; }

	private:
		std::array<float, kCabIrTaps> kernel_{};
		std::array<float, kCabIrTaps> ringL_{};
		std::array<float, kCabIrTaps> ringR_{};
		size_t writeIdx_ = 0u;
	};

	// Allocation-free dual-stage guitar amp, palm-mute chug physics,
	// hard-panned double-tracking, and dynamic mix-carve processor.
	class GuitarAmp {
	public:
		static constexpr size_t kDoubleTrackBufSize = 1024u;

		void Init(float sampleRate = 44100.0f) noexcept;
		void Reset() noexcept;

		// Triggers pick-attack scrape transient (~8 ms) and palm-mute bridge resonance (~122 Hz).
		void TriggerPickTransient(bool palmMute, float velocity = 1.0f) noexcept;

		// Processes rhythm guitars with palm-mute physics, hard-panned ~11 ms double-tracking,
		// asymmetric tube saturation, 4x12 Cab IR, ~110 Hz HPF, and ~2.0 kHz dynamic mid-carve.
		void ProcessStereo(float inL,
						   float inR,
						   float drive,
						   bool palmMute,
						   float filterEnv,
						   float midCarveAmount,
						   float noiseSample,
						   float& outL,
						   float& outR) noexcept;

		// Dedicated brighter centered lead preamp stage routed through the 4x12 Cab IR.
		void ProcessLead(float inMono, float drive, float& outL, float& outR) noexcept;

		// Dedicated external TSF guitar amp stage using an isolated Cab IR buffer.
		void ProcessExternalLead(float inMono, float drive, float& outL, float& outR) noexcept;

		// Direct 4x12 Cab IR filtering helper (useful for diagnostics & unit testing).
		void ProcessCabOnly(float inL, float inR, float& outL, float& outR) noexcept;

		const GuitarCabIR& RhythmCab() const noexcept { return rhythmCab_; }

	private:
		struct AmpSvf {
			float ic1eq = 0.0f;
			float ic2eq = 0.0f;
			float a1 = 0.0f;
			float a2 = 0.0f;
			float a3 = 0.0f;
			float k = 1.0f;

			void Reset() noexcept;
			void SetParams(float cutoffHz, float resonance, float sampleRate) noexcept;
			void Process(float in, float& outLow, float& outBand, float& outHigh) noexcept;
		};

		float sampleRate_ = 44100.0f;
		float invSampleRate_ = 1.0f / 44100.0f;

		GuitarCabIR rhythmCab_{};
		GuitarCabIR leadCab_{};
		GuitarCabIR extLeadCab_{};

		std::array<float, kDoubleTrackBufSize> doubleTrackBuf_{};
		size_t doubleTrackWriteIdx_ = 0u;
		size_t doubleTrackDelaySamples_ = 485u; // ~11 ms @ 44.1 kHz

		float pickScrapeEnv_ = 0.0f;
		float pickScrapeDecayCoeff_ = 0.99f;
		float bridgeThumpEnv_ = 0.0f;
		float bridgeThumpDecayCoeff_ = 0.99f;
		float bridgeThumpPhase_ = 0.0f;
		float pickTransientVel_ = 1.0f;

		AmpSvf pickBandFilter_{};
		AmpSvf rhythmHpfL_{};
		AmpSvf rhythmHpfR_{};
		AmpSvf midCarveFilterL_{};
		AmpSvf midCarveFilterR_{};
		AmpSvf leadPresenceFilter_{};
		AmpSvf extLeadPresenceFilter_{};
	};

} // namespace audio
