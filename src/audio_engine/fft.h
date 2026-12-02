#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace audio {

	inline constexpr size_t kFftSize = 256;
	inline constexpr size_t kFftBins = kFftSize / 2;
	inline constexpr size_t kSpectrumBands = 32;

	// Allocation-free iterative radix-2 256-point FFT with Hann windowing
	// and 32-band log-spaced magnitude mapping.
	class Fft256 {
	public:
		Fft256() noexcept {
			constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
			for (size_t i = 0; i < kFftSize; ++i) {
				const float phase = kTwoPi * static_cast<float>(i) / static_cast<float>(kFftSize - 1u);
				hannWindow_[i] = 0.5f * (1.0f - std::cos(phase));

				uint8_t rev = 0u;
				uint8_t val = static_cast<uint8_t>(i);
				for (int bit = 0; bit < 8; ++bit) {
					rev = static_cast<uint8_t>((rev << 1) | (val & 1u));
					val >>= 1;
				}
				bitRev_[i] = rev;
			}

			for (size_t k = 0; k < kFftBins; ++k) {
				const float angle = -kTwoPi * static_cast<float>(k) / static_cast<float>(kFftSize);
				cosTable_[k] = std::cos(angle);
				sinTable_[k] = std::sin(angle);
			}
		}

		void ComputeMagnitudes(const std::array<float, kFftSize>& timeSamples,
							   std::array<float, kFftBins>& outMagnitudes) const noexcept {
			std::array<float, kFftSize> re{};
			std::array<float, kFftSize> im{};

			for (size_t i = 0; i < kFftSize; ++i) {
				const float s = timeSamples[i];
				const float safeSample = std::isfinite(s) ? s : 0.0f;
				re[bitRev_[i]] = safeSample * hannWindow_[i];
				im[bitRev_[i]] = 0.0f;
			}

			for (size_t len = 2; len <= kFftSize; len <<= 1) {
				const size_t halfLen = len >> 1;
				const size_t step = kFftSize / len;

				for (size_t start = 0; start < kFftSize; start += len) {
					for (size_t j = 0; j < halfLen; ++j) {
						const size_t twIdx = j * step;
						const float wr = cosTable_[twIdx];
						const float wi = sinTable_[twIdx];

						const size_t evenIdx = start + j;
						const size_t oddIdx = evenIdx + halfLen;

						const float tr = wr * re[oddIdx] - wi * im[oddIdx];
						const float ti = wr * im[oddIdx] + wi * re[oddIdx];

						re[oddIdx] = re[evenIdx] - tr;
						im[oddIdx] = im[evenIdx] - ti;
						re[evenIdx] += tr;
						im[evenIdx] += ti;
					}
				}
			}

			// Hann window coherent gain = 0.5, single-sided scaling = 2 / N (4 / N for bins > 0).
			constexpr float kDcScale = 2.0f / static_cast<float>(kFftSize);
			constexpr float kAcScale = 4.0f / static_cast<float>(kFftSize);

			const float dcMag = std::sqrt(re[0] * re[0] + im[0] * im[0]) * kDcScale;
			outMagnitudes[0] = std::isfinite(dcMag) ? dcMag : 0.0f;

			for (size_t k = 1; k < kFftBins; ++k) {
				const float mag = std::sqrt(re[k] * re[k] + im[k] * im[k]) * kAcScale;
				outMagnitudes[k] = std::isfinite(mag) ? mag : 0.0f;
			}
		}

		void ComputeLogSpectrumBands(const std::array<float, kFftBins>& magnitudes,
									 float sampleRate,
									 std::array<float, kSpectrumBands>& outBands) const noexcept {
			if (sampleRate <= 0.0f) {
				outBands.fill(0.0f);
				return;
			}

			constexpr float fMin = 100.0f;
			constexpr float fMax = 16000.0f;
			const float binHz = sampleRate / static_cast<float>(kFftSize);
			const float ratio = fMax / fMin;
			const float logNormDenom = std::log1p(12.0f);

			for (size_t b = 0; b < kSpectrumBands; ++b) {
				const float t0 = static_cast<float>(b) / static_cast<float>(kSpectrumBands);
				const float t1 = static_cast<float>(b + 1u) / static_cast<float>(kSpectrumBands);
				const float f0 = fMin * std::pow(ratio, t0);
				const float f1 = fMin * std::pow(ratio, t1);

				const float b0 = std::clamp(f0 / binHz, 1.0f, static_cast<float>(kFftBins - 2u));
				const float b1 = std::clamp(f1 / binHz, b0, static_cast<float>(kFftBins - 1u));

				const size_t i0 = static_cast<size_t>(std::floor(b0));
				const size_t i1 = static_cast<size_t>(std::floor(b1));

				float bandMag = 0.0f;
				if (i1 <= i0) {
					const float mid = 0.5f * (b0 + b1);
					const size_t lo = static_cast<size_t>(std::floor(mid));
					const size_t hi = std::min(lo + 1u, kFftBins - 1u);
					const float frac = mid - static_cast<float>(lo);
					bandMag = magnitudes[lo] * (1.0f - frac) + magnitudes[hi] * frac;
				} else {
					const size_t iEnd = std::min<size_t>(static_cast<size_t>(std::ceil(b1)), kFftBins - 1u);
					float sum = 0.0f;
					float peak = 0.0f;
					size_t count = 0;
					for (size_t k = i0; k <= iEnd; ++k) {
						const float m = magnitudes[k];
						sum += m;
						peak = (m > peak) ? m : peak;
						++count;
					}
					const float mean = (count > 0u) ? (sum / static_cast<float>(count)) : 0.0f;
					bandMag = 0.6f * peak + 0.4f * mean;
				}

				const float tilt = 1.0f + 0.035f * static_cast<float>(b);
				const float scaled = std::max(0.0f, bandMag * tilt);
				const float compressed = std::log1p(scaled * 12.0f) / logNormDenom;
				outBands[b] = std::isfinite(compressed) ? std::clamp(compressed, 0.0f, 1.0f) : 0.0f;
			}
		}

	private:
		std::array<float, kFftSize> hannWindow_{};
		std::array<uint8_t, kFftSize> bitRev_{};
		std::array<float, kFftBins> cosTable_{};
		std::array<float, kFftBins> sinTable_{};
	};

} // namespace audio
