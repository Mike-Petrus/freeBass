#include "game/wing_visualizer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		uint8_t ClampByte(float v) noexcept {
			const int iv = static_cast<int>(v);
			if (iv <= 0) {
				return 0u;
			}
			if (iv >= 255) {
				return 255u;
			}
			return static_cast<uint8_t>(iv);
		}

		void UnpackColor(uint32_t c, float& r, float& g, float& b) noexcept {
			r = static_cast<float>((c >> 24) & 0xFFu);
			g = static_cast<float>((c >> 16) & 0xFFu);
			b = static_cast<float>((c >> 8) & 0xFFu);
		}

		uint32_t PackBytes(uint8_t r, uint8_t g, uint8_t b) noexcept {
			return (static_cast<uint32_t>(r) << 24) |
				   (static_cast<uint32_t>(g) << 16) |
				   (static_cast<uint32_t>(b) << 8) |
				   0xFFu;
		}

		void LerpRgb(float r0, float g0, float b0, float r1, float g1, float b1, float t, float& outR, float& outG, float& outB) noexcept {
			const float k = std::clamp(t, 0.0f, 1.0f);
			outR = r0 + (r1 - r0) * k;
			outG = g0 + (g1 - g0) * k;
			outB = b0 + (b1 - b0) * k;
		}

		// Phosphor-friendly additive blend that keeps trail warmth without saturating to pure white
		void BlendWingPixel(Framebuffer& fb, int x, int y, uint8_t r, uint8_t g, uint8_t b) noexcept {
			const int w = fb.Width();
			const int h = fb.Height();
			if (x < 0 || x >= w || y < 0 || y >= h) {
				return;
			}
			const uint32_t dst = fb.Data()[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
			const uint32_t dr = ((dst >> 24) & 0xFFu) * 96u >> 8;
			const uint32_t dg = ((dst >> 16) & 0xFFu) * 96u >> 8;
			const uint32_t db = ((dst >> 8) & 0xFFu) * 96u >> 8;
			const uint32_t sr = dr + static_cast<uint32_t>(r);
			const uint32_t sg = dg + static_cast<uint32_t>(g);
			const uint32_t sb = db + static_cast<uint32_t>(b);
			fb.DrawPixel(x, y, PackBytes(
				static_cast<uint8_t>(sr > 255u ? 255u : sr),
				static_cast<uint8_t>(sg > 255u ? 255u : sg),
				static_cast<uint8_t>(sb > 255u ? 255u : sb)));
		}

	} // namespace

	WingVisualizer::WingVisualizer(int screenWidth, int screenHeight, const LaneRect& initialLane) {
		const int leftSpan = std::max(32, initialLane.left - 8);
		const int rightSpan = std::max(32, screenWidth - initialLane.right - 8);
		const int maxWingW = std::max({ leftSpan, rightSpan, screenWidth / 3 });
		const int maxWingH = std::max(64, std::max(initialLane.height, screenHeight));
		qMaxW_ = (maxWingW + kBlockSize - 1) / kBlockSize;
		qMaxH_ = (maxWingH + kBlockSize - 1) / kBlockSize;
		const size_t totalPixels = static_cast<size_t>(qMaxW_) * static_cast<size_t>(qMaxH_);
		primaryBuf_.assign(totalPixels, RgbaPixel{});
		prevBuf_.assign(totalPixels, RgbaPixel{});
	}

	void WingVisualizer::Reset() noexcept {
		currentMode_ = WingMode::SpectrumBars;
		prevMode_ = WingMode::SpectrumBars;
		transitioning_ = false;
		transitionTimer_ = 0.0f;
		animTime_ = 0.0f;
		smoothedBass_ = 0.0f;
		smoothedMid_ = 0.0f;
		smoothedHigh_ = 0.0f;
		smoothedKick_ = 0.0f;
		breakdownPhase_ = 0u;
		breakdownProgress_ = 0.0f;
		peakHold_.fill(0.0f);
		peakHoldTimers_.fill(0.0f);
	}

	void WingVisualizer::Update(float dt, const audio::AudioTelemetry& telemetry) noexcept {
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
		animTime_ += clampedDt * (1.0f + telemetry.rmsEnergy * 0.65f);

		const float smooth = std::min(1.0f, clampedDt * 14.0f);
		smoothedBass_ += smooth * (telemetry.bassEnergy - smoothedBass_);
		smoothedMid_ += smooth * (telemetry.midEnergy - smoothedMid_);
		smoothedHigh_ += smooth * (telemetry.highEnergy - smoothedHigh_);
		smoothedKick_ += std::min(1.0f, clampedDt * 20.0f) * (telemetry.kickPulse - smoothedKick_);

		for (size_t b = 0; b < 32; ++b) {
			const float val = std::clamp(telemetry.spectrum[b], 0.0f, 1.0f);
			if (val >= peakHold_[b]) {
				peakHold_[b] = val;
				peakHoldTimers_[b] = 0.24f;
			} else if (peakHoldTimers_[b] > 0.0f) {
				peakHoldTimers_[b] = std::max(0.0f, peakHoldTimers_[b] - clampedDt);
			} else {
				peakHold_[b] = std::max(val, peakHold_[b] - clampedDt * 0.62f);
			}
		}

		if (transitioning_) {
			transitionTimer_ += clampedDt;
			if (transitionTimer_ >= kTransitionDuration) {
				transitionTimer_ = 0.0f;
				transitioning_ = false;
				prevMode_ = currentMode_;
			}
		}
	}

	void WingVisualizer::SetBreakdownVisualState(uint8_t phase, float progress) noexcept {
		breakdownPhase_ = phase;
		breakdownProgress_ = std::clamp(progress, 0.0f, 1.0f);
	}

	void WingVisualizer::TriggerTransition(WingMode nextMode) noexcept {
		if (nextMode == currentMode_ && !transitioning_) {
			return;
		}
		prevMode_ = currentMode_;
		currentMode_ = nextMode;
		transitioning_ = true;
		transitionTimer_ = 0.0f;
		wipeRadial_ = !wipeRadial_;
	}

	void WingVisualizer::TriggerNextMode() noexcept {
		const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(currentMode_) + 1u) & 3u);
		TriggerTransition(static_cast<WingMode>(next));
	}

	void WingVisualizer::CycleMode() noexcept {
		TriggerNextMode();
	}

	void WingVisualizer::RenderModeToBuffer(WingMode mode,
											  std::vector<RgbaPixel>& outBuf,
											  int qW,
											  int qH,
											  const LayerPalette& pal,
											  const audio::AudioTelemetry& telemetry,
											  float wingWaveTimer,
											  uint32_t wingWaveColor) const noexcept {
		switch (mode) {
		case WingMode::SpectrumBars:
			RenderSpectrumBars(outBuf, qW, qH, pal, telemetry, wingWaveTimer, wingWaveColor);
			break;
		case WingMode::MetaballBlobs:
			RenderMetaballs(outBuf, qW, qH, pal, telemetry);
			break;
		case WingMode::PlasmaClouds:
			RenderPlasma(outBuf, qW, qH, pal, telemetry);
			break;
		case WingMode::AudioFractals:
			RenderFractals(outBuf, qW, qH, pal, telemetry);
			break;
		}
	}

	void WingVisualizer::RenderSpectrumBars(std::vector<RgbaPixel>& outBuf,
											int qW,
											int qH,
											const LayerPalette& pal,
											const audio::AudioTelemetry& telemetry,
											float wingWaveTimer,
											uint32_t wingWaveColor) const noexcept {
		float secR = 0.0f, secG = 0.0f, secB = 0.0f;
		float priR = 0.0f, priG = 0.0f, priB = 0.0f;
		float peakR = 0.0f, peakG = 0.0f, peakB = 0.0f;
		float waveR = 0.0f, waveG = 0.0f, waveB = 0.0f;
		UnpackColor(pal.secondary, secR, secG, secB);
		UnpackColor(pal.primary, priR, priG, priB);
		UnpackColor(pal.peak, peakR, peakG, peakB);
		UnpackColor(wingWaveColor, waveR, waveG, waveB);

		const float waveProgress = 1.0f - wingWaveTimer;
		const float ribbonAmp = 0.08f + smoothedHigh_ * 0.24f + telemetry.rmsEnergy * 0.12f;

		for (int qy = 0; qy < qH; ++qy) {
			const float v = static_cast<float>(qy) / static_cast<float>(std::max(1, qH - 1));
			const float bandPos = (1.0f - v) * 32.0f;
			const size_t band = static_cast<size_t>(std::clamp(static_cast<int>(bandPos), 0, 31));
			const float bandCell = bandPos - static_cast<float>(band);
			const bool inBarGap = (bandCell < 0.14f || bandCell > 0.86f);
			const float bandFrac = static_cast<float>(band) / 31.0f;

			float waveBoost = 0.0f;
			if (wingWaveTimer > 0.0f) {
				const float dist = std::abs(bandFrac - waveProgress);
				if (dist < 0.22f) {
					waveBoost = (1.0f - dist / 0.22f) * wingWaveTimer;
				}
			}

			const float energy = std::clamp(telemetry.spectrum[band] + waveBoost * 0.35f, 0.0f, 1.0f);
			const float peak = std::clamp(std::max(energy, peakHold_[band]), 0.0f, 1.0f);

			const int barLenQx = static_cast<int>(energy * static_cast<float>(qW) * 0.88f);
			const int peakQx = std::clamp(static_cast<int>(peak * static_cast<float>(qW) * 0.88f), 0, qW - 1);

			// Vertical waveform ribbon sample mapped along wing height
			const size_t waveIdx = static_cast<size_t>(std::clamp(static_cast<int>(v * 255.0f), 0, 255));
			const float ribbonNormX = 0.50f + telemetry.waveform[waveIdx] * ribbonAmp;
			const int ribbonQx = static_cast<int>(ribbonNormX * static_cast<float>(qW));

			float barR = 0.0f, barG = 0.0f, barB = 0.0f;
			LerpRgb(secR, secG, secB, priR, priG, priB, bandFrac * 0.85f + energy * 0.15f, barR, barG, barB);
			const float barScale = 0.42f + 0.58f * energy;
			barR *= barScale;
			barG *= barScale;
			barB *= barScale;
			if (waveBoost > 0.0f) {
				LerpRgb(barR, barG, barB, waveR, waveG, waveB, waveBoost * 0.7f, barR, barG, barB);
			}
			const float capScale = 0.48f + 0.52f * peak;

			for (int qx = 0; qx < qW; ++qx) {
				float r = secR * 0.06f;
				float g = secG * 0.06f;
				float b = secB * 0.08f;

				if (!inBarGap) {
					if (qx < barLenQx) {
						const float edgeFade = 0.72f + 0.28f * (static_cast<float>(qx) / static_cast<float>(std::max(1, barLenQx)));
						r += barR * edgeFade;
						g += barG * edgeFade;
						b += barB * edgeFade;
					} else if (qx == peakQx || qx == peakQx + 1) {
						r += peakR * capScale;
						g += peakG * capScale;
						b += peakB * capScale;
					}
				}

				const int distRibbon = std::abs(qx - ribbonQx);
				if (distRibbon <= 1) {
					const float ribBright = (distRibbon == 0 ? 0.55f : 0.24f) * (0.35f + 0.65f * std::max(smoothedHigh_, telemetry.rmsEnergy));
					r += peakR * ribBright;
					g += peakG * ribBright;
					b += peakB * ribBright;
				}

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderMetaballs(std::vector<RgbaPixel>& outBuf,
										 int qW,
										 int qH,
										 const LayerPalette& pal,
										 const audio::AudioTelemetry& telemetry) const noexcept {
		float secR = 0.0f, secG = 0.0f, secB = 0.0f;
		float priR = 0.0f, priG = 0.0f, priB = 0.0f;
		float peakR = 0.0f, peakG = 0.0f, peakB = 0.0f;
		UnpackColor(pal.secondary, secR, secG, secB);
		UnpackColor(pal.primary, priR, priG, priB);
		UnpackColor(pal.peak, peakR, peakG, peakB);

		constexpr int kNumBalls = 7;
		struct Ball {
			float cx;
			float cy;
			float r2;
		};
		std::array<Ball, kNumBalls> balls{};

		const float aspect = static_cast<float>(qW) / static_cast<float>(std::max(1, qH));
		const float speed = 1.0f + smoothedMid_ * 1.1f + smoothedKick_ * 0.45f;
		const float t = animTime_ * speed;
		const float radiusScale = 0.16f + smoothedBass_ * 0.12f + smoothedKick_ * 0.08f;

		for (int i = 0; i < kNumBalls; ++i) {
			const float fi = static_cast<float>(i);
			const float freqA = 0.72f + fi * 0.21f;
			const float freqB = 0.91f + fi * 0.17f;
			const float phase = fi * 1.13f + telemetry.beatPhase * 0.25f;
			const float bx = (0.50f + 0.34f * std::sin(t * freqA + phase)) * aspect;
			const float by = 0.50f + 0.40f * std::cos(t * freqB + phase * 1.4f);
			const float r = radiusScale * (0.72f + 0.45f * telemetry.spectrum[static_cast<size_t>((i * 4 + 1) & 31)]);
			balls[static_cast<size_t>(i)] = Ball{ bx, by, r * r };
		}

		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));

		for (int qy = 0; qy < qH; ++qy) {
			const float v = static_cast<float>(qy) * invQH;
			for (int qx = 0; qx < qW; ++qx) {
				const float u = static_cast<float>(qx) * invQW * aspect;

				float field = 0.0f;
				for (int i = 0; i < kNumBalls; ++i) {
					const Ball& b = balls[static_cast<size_t>(i)];
					const float dx = u - b.cx;
					const float dy = v - b.cy;
					field += b.r2 / (dx * dx + dy * dy + 0.0045f);
				}

				// Glow halo + bright threshold membrane contour
				const float core = std::clamp((field - 0.85f) * 1.15f, 0.0f, 1.0f);
				const float contour = std::exp(-std::abs(field - 1.05f) * 8.5f);
				const float aura = std::clamp(field * 0.28f, 0.0f, 0.55f);

				float r = secR * aura;
				float g = secG * aura;
				float b = secB * aura;
				r += priR * core * 0.85f + peakR * contour * 0.95f;
				g += priG * core * 0.85f + peakG * contour * 0.95f;
				b += priB * core * 0.85f + peakB * contour * 0.95f;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderPlasma(std::vector<RgbaPixel>& outBuf,
									  int qW,
									  int qH,
									  const LayerPalette& pal,
									  const audio::AudioTelemetry& telemetry) const noexcept {
		float secR = 0.0f, secG = 0.0f, secB = 0.0f;
		float priR = 0.0f, priG = 0.0f, priB = 0.0f;
		float peakR = 0.0f, peakG = 0.0f, peakB = 0.0f;
		UnpackColor(pal.secondary, secR, secG, secB);
		UnpackColor(pal.primary, priR, priG, priB);
		UnpackColor(pal.peak, peakR, peakG, peakB);

		const float t = animTime_ * 1.35f;
		const float beatWarp = std::sin(telemetry.beatPhase * kTwoPi) * (0.28f + 0.45f * smoothedBass_);
		const float bright = 0.55f + telemetry.rmsEnergy * 0.70f + smoothedHigh_ * 0.45f;
		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));

		for (int qy = 0; qy < qH; ++qy) {
			const float y = static_cast<float>(qy) * invQH * 5.2f;
			for (int qx = 0; qx < qW; ++qx) {
				const float x = static_cast<float>(qx) * invQW * 3.0f;

				const float wx = x + 0.55f * std::sin(y * 1.4f + t * 0.9f + beatWarp);
				const float wy = y + 0.55f * std::cos(x * 1.7f - t * 0.8f);

				const float v1 = std::sin(wx * 2.3f + t);
				const float v2 = std::sin(wy * 2.1f - t * 1.2f);
				const float v3 = std::sin((wx + wy) * 1.6f + t * 0.7f);
				const float v4 = std::sin(std::sqrt(wx * wx + wy * wy) * 2.4f - t * 1.4f);

				const float norm = std::clamp((v1 + v2 + v3 + v4) * 0.125f + 0.5f, 0.0f, 1.0f);
				const float ridge = std::pow(std::sin(norm * kPi), 2.0f);

				float r = 0.0f, g = 0.0f, b = 0.0f;
				LerpRgb(secR, secG, secB, priR, priG, priB, norm, r, g, b);
				r = (r * 0.65f + peakR * ridge * 0.55f) * bright;
				g = (g * 0.65f + peakG * ridge * 0.55f) * bright;
				b = (b * 0.65f + peakB * ridge * 0.55f) * bright;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderFractals(std::vector<RgbaPixel>& outBuf,
										int qW,
										int qH,
										const LayerPalette& pal,
										const audio::AudioTelemetry& telemetry) const noexcept {
		float secR = 0.0f, secG = 0.0f, secB = 0.0f;
		float priR = 0.0f, priG = 0.0f, priB = 0.0f;
		float peakR = 0.0f, peakG = 0.0f, peakB = 0.0f;
		UnpackColor(pal.secondary, secR, secG, secB);
		UnpackColor(pal.primary, priR, priG, priB);
		UnpackColor(pal.peak, peakR, peakG, peakB);

		const float orbitAngle = animTime_ * 0.62f + telemetry.beatPhase * 0.35f;
		const float cr = -0.72f + 0.14f * std::cos(orbitAngle) + smoothedBass_ * 0.06f;
		const float ci = 0.27f + 0.16f * std::sin(orbitAngle * 1.18f) + smoothedHigh_ * 0.08f;

		const float zoom = 1.45f - smoothedKick_ * 0.18f;
		const float aspect = static_cast<float>(qW) / static_cast<float>(std::max(1, qH));
		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float energyGlow = 0.65f + telemetry.rmsEnergy * 0.65f + smoothedKick_ * 0.35f;

		constexpr int kMaxIter = 16;

		for (int qy = 0; qy < qH; ++qy) {
			// Kaleidoscope vertical symmetry
			const float ny = std::abs(static_cast<float>(qy) * invQH * 2.0f - 1.0f);
			for (int qx = 0; qx < qW; ++qx) {
				const float nx = (static_cast<float>(qx) * invQW * 2.0f - 1.0f) * aspect;
				float zr = nx * zoom;
				float zi = ny * zoom;

				float minTrap = 1e9f;
				int iter = 0;
				for (; iter < kMaxIter; ++iter) {
					const float zr2 = zr * zr;
					const float zi2 = zi * zi;
					if (zr2 + zi2 > 4.0f) {
						break;
					}
					const float trap = std::min(std::abs(zr), std::abs(zi));
					if (trap < minTrap) {
						minTrap = trap;
					}
					zi = 2.0f * zr * zi + ci;
					zr = zr2 - zi2 + cr;
				}

				const float iterFrac = static_cast<float>(iter) / static_cast<float>(kMaxIter);
				const float filament = std::exp(-minTrap * 9.0f);
				const float lum = std::clamp((iterFrac * 0.72f + filament * 0.58f) * energyGlow, 0.0f, 1.35f);

				float r = 0.0f, g = 0.0f, b = 0.0f;
				LerpRgb(secR, secG, secB, priR, priG, priB, iterFrac, r, g, b);
				r = r * lum + peakR * filament * 0.50f * energyGlow;
				g = g * lum + peakG * filament * 0.50f * energyGlow;
				b = b * lum + peakB * filament * 0.50f * energyGlow;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::Render(Framebuffer& fb,
								const LaneRect& lane,
								const LayerPalette& pal,
								const audio::AudioTelemetry& telemetry,
								float wingWaveTimer,
								uint32_t wingWaveColor) const noexcept {
		const int leftWingW = lane.left - 8;
		const int rightWingW = fb.Width() - (lane.right + 8);
		const int wingW = std::min(leftWingW, rightWingW);
		if (wingW < 16 || lane.height < 16) {
			return;
		}

		const int qW = std::clamp((wingW + kBlockSize - 1) / kBlockSize, 4, qMaxW_);
		const int qH = std::clamp((lane.height + kBlockSize - 1) / kBlockSize, 4, qMaxH_);

		const bool isTension = (breakdownPhase_ == audio::kBreakdownPhaseTension);
		const bool isDrop = (breakdownPhase_ == audio::kBreakdownPhaseDrop);

		LayerPalette effectivePal = pal;
		audio::AudioTelemetry effectiveTelemetry = telemetry;

		if (isDrop) {
			// Strobe-safe 0.65 Hz overdrive neon sweep across Gold -> Magenta -> Cyan
			const float phase = animTime_ * 0.65f * kTwoPi;
			const float w0 = 0.5f + 0.5f * std::sin(phase);
			const float w1 = 0.5f + 0.5f * std::sin(phase + 2.094395f);
			const float w2 = 0.5f + 0.5f * std::sin(phase + 4.188790f);
			const float wSum = std::max(0.001f, w0 + w1 + w2);
			const float cycR = (255.0f * w0 + 255.0f * w1 + 40.0f * w2) / wSum;
			const float cycG = (216.0f * w0 + 52.0f * w1 + 244.0f * w2) / wSum;
			const float cycB = (72.0f * w0 + 200.0f * w1 + 255.0f * w2) / wSum;

			float pR = 0.0f, pG = 0.0f, pB = 0.0f;
			float sR = 0.0f, sG = 0.0f, sB = 0.0f;
			UnpackColor(pal.primary, pR, pG, pB);
			UnpackColor(pal.secondary, sR, sG, sB);
			LerpRgb(pR, pG, pB, cycR, cycG, cycB, 0.58f, pR, pG, pB);
			LerpRgb(sR, sG, sB, cycB, cycR * 0.6f, cycG, 0.52f, sR, sG, sB);
			effectivePal.primary = PackBytes(ClampByte(pR), ClampByte(pG), ClampByte(pB));
			effectivePal.secondary = PackBytes(ClampByte(sR), ClampByte(sG), ClampByte(sB));
			effectivePal.peak = PackBytes(
				ClampByte(cycR * 0.85f + 38.0f),
				ClampByte(cycG * 0.85f + 38.0f),
				ClampByte(cycB * 0.85f + 38.0f));

			effectiveTelemetry.rmsEnergy = std::min(1.0f, telemetry.rmsEnergy * 1.26f);
			effectiveTelemetry.bassEnergy = std::min(1.0f, telemetry.bassEnergy * 1.26f);
			effectiveTelemetry.midEnergy = std::min(1.0f, telemetry.midEnergy * 1.24f);
			effectiveTelemetry.highEnergy = std::min(1.0f, telemetry.highEnergy * 1.26f);
			effectiveTelemetry.kickPulse = std::min(1.0f, telemetry.kickPulse * 1.25f);
			for (float& s : effectiveTelemetry.spectrum) {
				s = std::min(1.0f, s * 1.26f);
			}
		} else if (isTension) {
			float pR = 0.0f, pG = 0.0f, pB = 0.0f;
			UnpackColor(pal.primary, pR, pG, pB);
			LerpRgb(pR, pG, pB, 255.0f, 168.0f, 72.0f, 0.35f * breakdownProgress_, pR, pG, pB);
			effectivePal.primary = PackBytes(ClampByte(pR), ClampByte(pG), ClampByte(pB));
		}

		RenderModeToBuffer(currentMode_, primaryBuf_, qW, qH, effectivePal, effectiveTelemetry, wingWaveTimer, wingWaveColor);

		if (transitioning_) {
			RenderModeToBuffer(prevMode_, prevBuf_, qW, qH, effectivePal, effectiveTelemetry, wingWaveTimer, wingWaveColor);
			const float progress = std::clamp(transitionTimer_ / kTransitionDuration, 0.0f, 1.0f);
			const float easeP = progress * progress * (3.0f - 2.0f * progress);

			float flashR = 0.0f, flashG = 0.0f, flashB = 0.0f;
			UnpackColor(effectivePal.peak, flashR, flashG, flashB);

			for (int qy = 0; qy < qH; ++qy) {
				const float v = static_cast<float>(qy) / static_cast<float>(std::max(1, qH - 1));
				for (int qx = 0; qx < qW; ++qx) {
					const float u = static_cast<float>(qx) / static_cast<float>(std::max(1, qW - 1));
					const float coord = wipeRadial_
						? std::sqrt(u * u + (v - 0.5f) * (v - 0.5f) * 2.2f) * 0.72f
						: v;
					const float front = easeP * 1.24f - 0.12f;
					const float blend = std::clamp((front - coord + 0.12f) / 0.24f, 0.0f, 1.0f);
					const float scanFlare = std::exp(-std::abs(coord - front) * 18.0f) * (1.0f - progress * 0.35f);

					const size_t idx = static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx);
					const RgbaPixel& oldP = prevBuf_[idx];
					RgbaPixel& newP = primaryBuf_[idx];

					const float mr = static_cast<float>(oldP.r) + (static_cast<float>(newP.r) - static_cast<float>(oldP.r)) * blend + flashR * scanFlare;
					const float mg = static_cast<float>(oldP.g) + (static_cast<float>(newP.g) - static_cast<float>(oldP.g)) * blend + flashG * scanFlare;
					const float mb = static_cast<float>(oldP.b) + (static_cast<float>(newP.b) - static_cast<float>(oldP.b)) * blend + flashB * scanFlare;

					newP.r = ClampByte(mr);
					newP.g = ClampByte(mg);
					newP.b = ClampByte(mb);
				}
			}
		}

		// Breakdown Drop Overdrive contrast & kick luminosity boost (strobe-safe)
		if (isDrop) {
			const float dropLum = 1.15f + 0.16f * smoothedKick_;
			for (int qy = 0; qy < qH; ++qy) {
				const size_t rowBase = static_cast<size_t>(qy) * static_cast<size_t>(qW);
				for (int qx = 0; qx < qW; ++qx) {
					RgbaPixel& px = primaryBuf_[rowBase + static_cast<size_t>(qx)];
					const float fr = static_cast<float>(px.r) / 255.0f;
					const float fg = static_cast<float>(px.g) / 255.0f;
					const float fbVal = static_cast<float>(px.b) / 255.0f;
					const float cR = std::clamp((fr - 0.10f) * 1.20f + 0.10f, 0.0f, 1.0f) * dropLum * 255.0f;
					const float cG = std::clamp((fg - 0.10f) * 1.20f + 0.10f, 0.0f, 1.0f) * dropLum * 255.0f;
					const float cB = std::clamp((fbVal - 0.10f) * 1.20f + 0.10f, 0.0f, 1.0f) * dropLum * 255.0f;
					px.r = ClampByte(cR);
					px.g = ClampByte(cG);
					px.b = ClampByte(cB);
				}
			}
		}

		// Symmetrically upscale & mirror quarter-res wing image onto Left & Right wings
		const int leftAnchorX = lane.left - 8;
		const int rightAnchorX = lane.right + 8;
		const float compressScale = isTension ? (1.0f - 0.28f * breakdownProgress_) : 1.0f;
		const float tensionBright = isTension ? (1.0f + 0.42f * breakdownProgress_) : 1.0f;

		for (int qy = 0; qy < qH; ++qy) {
			const int py0 = lane.top + qy * kBlockSize;
			const int py1 = std::min(lane.bottom, py0 + kBlockSize);
			const size_t rowBase = static_cast<size_t>(qy) * static_cast<size_t>(qW);
			const float bottomUpFrac = 1.0f - static_cast<float>(qy) / static_cast<float>(std::max(1, qH - 1));

			for (int qx = 0; qx < qW; ++qx) {
				RgbaPixel px{};
				if (isTension) {
					const float normX = static_cast<float>(qx) / static_cast<float>(std::max(1, qW - 1));
					const float srcNormX = normX / std::max(0.4f, compressScale);
					if (srcNormX <= 1.0f) {
						const int srcQx = std::clamp(static_cast<int>(srcNormX * static_cast<float>(qW - 1)), 0, qW - 1);
						px = primaryBuf_[rowBase + static_cast<size_t>(srcQx)];
						const float edgeAtten = (1.0f - normX * 0.25f * breakdownProgress_) * tensionBright;
						px.r = ClampByte(static_cast<float>(px.r) * edgeAtten);
						px.g = ClampByte(static_cast<float>(px.g) * edgeAtten);
						px.b = ClampByte(static_cast<float>(px.b) * edgeAtten);
					}
					// Rising inner rail-adjacent electric charge glow matching breakdownProgress_
					if (normX < 0.28f && bottomUpFrac <= breakdownProgress_) {
						const float innerFade = (1.0f - normX / 0.28f);
						const float tipBoost = (std::abs(bottomUpFrac - breakdownProgress_) < 0.08f) ? 1.55f : 0.75f;
						const float charge = innerFade * tipBoost * (0.45f + 0.55f * breakdownProgress_);
						px.r = ClampByte(static_cast<float>(px.r) + 255.0f * charge);
						px.g = ClampByte(static_cast<float>(px.g) + 175.0f * charge);
						px.b = ClampByte(static_cast<float>(px.b) + 75.0f * charge);
					}
				} else {
					px = primaryBuf_[rowBase + static_cast<size_t>(qx)];
				}

				if (px.r < 3u && px.g < 3u && px.b < 3u) {
					continue;
				}

				const int lx0 = std::max(4, leftAnchorX - (qx + 1) * kBlockSize);
				const int lx1 = leftAnchorX - qx * kBlockSize;
				const int rx0 = rightAnchorX + qx * kBlockSize;
				const int rx1 = std::min(fb.Width() - 4, rx0 + kBlockSize);

				for (int py = py0; py < py1; ++py) {
					for (int lx = lx0; lx < lx1; ++lx) {
						BlendWingPixel(fb, lx, py, px.r, px.g, px.b);
					}
					for (int rx = rx0; rx < rx1; ++rx) {
						BlendWingPixel(fb, rx, py, px.r, px.g, px.b);
					}
				}
			}
		}
	}

} // namespace game
