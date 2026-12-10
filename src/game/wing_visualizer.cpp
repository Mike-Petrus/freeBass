#include "game/wing_visualizer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		uint8_t ClampByte(float v) noexcept {
			if (!std::isfinite(v)) {
				return 0u;
			}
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

		uint32_t StepRng(uint32_t& state) noexcept {
			if (state == 0u) {
				state = 0x7A39C5D1u;
			}
			uint32_t x = state;
			x ^= x << 13;
			x ^= x >> 17;
			x ^= x << 5;
			state = x;
			return x;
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

	WingMode SelectNextNormalWingMode(WingMode current, uint32_t& rngState) noexcept {
		const uint8_t curIdx = IsBreakdownWingMode(current)
			? static_cast<uint8_t>(StepRng(rngState) % kNormalWingModeCount)
			: static_cast<uint8_t>(current);
		const uint8_t offset = static_cast<uint8_t>(1u + (StepRng(rngState) % (kNormalWingModeCount - 1u)));
		const uint8_t nextIdx = static_cast<uint8_t>((curIdx + offset) % kNormalWingModeCount);
		return static_cast<WingMode>(nextIdx);
	}

	WingMode SelectBreakdownWingMode(WingMode lastBreakdownMode, uint32_t& rngState) noexcept {
		(void)rngState;
		return (lastBreakdownMode == WingMode::SupernovaKaleidoscope)
			? WingMode::HyperStormGrid
			: WingMode::SupernovaKaleidoscope;
	}

	WingVisualizer::WingVisualizer(int screenWidth, int screenHeight, const LaneRect& initialLane)
		: screenWidth_(std::max(64, screenWidth))
		, screenHeight_(std::max(64, screenHeight))
		, lane_(initialLane) {
		const int fullW = screenWidth_;
		const int fullH = screenHeight_;
		qMaxW_ = (fullW + kBlockSize - 1) / kBlockSize;
		qMaxH_ = (fullH + kBlockSize - 1) / kBlockSize;
		const size_t totalPixels = static_cast<size_t>(qMaxW_) * static_cast<size_t>(qMaxH_);
		primaryBuf_.assign(totalPixels, RgbaPixel{});
		prevBuf_.assign(totalPixels, RgbaPixel{});

		// Pre-allocate deterministic organic edge phase & noise tables (zero per-frame allocations)
		edgePhaseTable_.resize(static_cast<size_t>(qMaxH_));
		for (int y = 0; y < qMaxH_; ++y) {
			const float ny = static_cast<float>(y) / static_cast<float>(std::max(1, qMaxH_ - 1));
			const uint32_t h = static_cast<uint32_t>(y * 747796405u + 2891336453u);
			const float jitter = (static_cast<float>((h >> 16) & 0xFFu) / 255.0f - 0.5f) * 6.0f;
			edgePhaseTable_[static_cast<size_t>(y)] = ny * 7.2f + jitter * 0.14f;
		}
		edgeNoiseTable_.resize(totalPixels);
		for (int y = 0; y < qMaxH_; ++y) {
			for (int x = 0; x < qMaxW_; ++x) {
				uint32_t n = static_cast<uint32_t>(x * 374761393u + y * 668265263u + 1442695041u);
				n = (n ^ (n >> 13)) * 1274126177u;
				n ^= (n >> 16);
				edgeNoiseTable_[static_cast<size_t>(y) * static_cast<size_t>(qMaxW_) + static_cast<size_t>(x)] =
					static_cast<uint8_t>(n & 0xFFu);
			}
		}
	}

	void WingVisualizer::Reset() noexcept {
		currentMode_ = WingMode::SpectrumBars;
		prevMode_ = WingMode::SpectrumBars;
		lastNormalMode_ = WingMode::SpectrumBars;
		lastBreakdownMode_ = WingMode::HyperStormGrid;
		prevBreakdownPhase_ = 0u;
		transitioning_ = false;
		transitionTimer_ = 0.0f;
		animTime_ = 0.0f;
		smoothedBass_ = 0.0f;
		smoothedMid_ = 0.0f;
		smoothedHigh_ = 0.0f;
		smoothedKick_ = 0.0f;
		breakdownPhase_ = 0u;
		breakdownProgress_ = 0.0f;
		mergeAmount01_ = 0.0f;
		targetMergeAmount01_ = 0.0f;
		peakHold_.fill(0.0f);
		peakHoldTimers_.fill(0.0f);
		for (auto& rp : ripples_) rp.active = false;
		for (auto& wp : shipWake_) wp.active = false;
		shipWakeWritePos_ = 0u;
		shipWakeAccum_ = 0.0f;
		shipActive_ = false;
		shipNormX_ = 0.5f;
		shipNormY_ = 0.5f;
		shipVelX_ = 0.0f;
		shipVelY_ = 0.0f;
		shipGlow_ = 0.0f;
		encroachment01_ = 0.12f;
		targetEncroachment01_ = 0.12f;
		corridorLumCap_ = 0.36f;
		targetCorridorLumCap_ = 0.36f;
		edgeParticleSpawnAccum_ = 0.0f;
		for (auto& ep : edgeParticles_) ep.active = false;
	}

	void WingVisualizer::SetOrganicEdgeMode(bool enabled) noexcept {
		organicEdgeEnabled_ = enabled;
		if (!enabled) {
			for (auto& ep : edgeParticles_) {
				ep.active = false;
			}
			edgeParticleSpawnAccum_ = 0.0f;
		}
	}

	size_t WingVisualizer::ActiveEdgeParticleCount() const noexcept {
		size_t count = 0u;
		for (const auto& ep : edgeParticles_) {
			if (ep.active) {
				++count;
			}
		}
		return count;
	}

	float WingVisualizer::EvaluateOrganicEdgeOffset(int qy, bool rightSide) const noexcept {
		const int idx = std::clamp(qy, 0, std::max(0, qMaxH_ - 1));
		const float phase = edgePhaseTable_.empty() ? 0.0f : edgePhaseTable_[static_cast<size_t>(idx)];
		const float sideFlip = rightSide ? 1.35f : 0.0f;
		const float h1 = std::sin(phase * 1.15f - animTime_ * 2.1f + sideFlip) * 18.0f;
		const float h2 = std::sin(phase * 2.70f + animTime_ * 3.4f - sideFlip * 0.7f) * 9.5f;
		const float h3 = std::cos(phase * 4.80f - animTime_ * 4.9f + sideFlip) * 4.5f;
		const float kickScale = 1.0f + smoothedKick_ * 0.45f;
		return (h1 + h2 + h3) * kickScale;
	}

	void WingVisualizer::SetShipInteraction(bool active,
											float normX,
											float normY,
											float velX,
											float velY,
											float glowIntensity) noexcept {
		shipActive_ = active;
		shipNormX_ = std::clamp(normX, 0.0f, 1.0f);
		shipNormY_ = std::clamp(normY, 0.0f, 1.0f);
		shipVelX_ = std::clamp(velX, -2.0f, 2.0f);
		shipVelY_ = std::clamp(velY, -2.0f, 2.0f);
		shipGlow_ = std::clamp(glowIntensity, 0.0f, 1.5f);
	}

	void WingVisualizer::TriggerVisualizerRipple(float normX,
												   float normY,
												   float strength,
												   uint32_t colorRgb) noexcept {
		size_t slot = kMaxRipples;
		float oldestAge = -1.0f;
		size_t oldestIdx = 0u;
		for (size_t i = 0u; i < kMaxRipples; ++i) {
			if (!ripples_[i].active) {
				slot = i;
				break;
			}
			if (ripples_[i].age > oldestAge) {
				oldestAge = ripples_[i].age;
				oldestIdx = i;
			}
		}
		if (slot >= kMaxRipples) {
			slot = oldestIdx;
		}
		const float clampedStrength = std::clamp(strength, 0.1f, 2.0f);
		VisualizerRipple& rp = ripples_[slot];
		rp.normX = std::clamp(normX, 0.0f, 1.0f);
		rp.normY = std::clamp(normY, 0.0f, 1.0f);
		rp.radius = 0.0f;
		rp.maxRadius = 0.24f + 0.28f * std::min(1.6f, clampedStrength);
		rp.strength = clampedStrength;
		rp.age = 0.0f;
		rp.duration = 0.65f + 0.35f * std::min(1.5f, clampedStrength);
		rp.colorRgb = colorRgb;
		rp.active = true;
	}

	size_t WingVisualizer::ActiveRippleCount() const noexcept {
		size_t count = 0u;
		for (const auto& rp : ripples_) {
			if (rp.active) {
				++count;
			}
		}
		return count;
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

		if (mergeAmount01_ < targetMergeAmount01_) {
			mergeAmount01_ = std::min(targetMergeAmount01_, mergeAmount01_ + clampedDt * 4.5f);
		} else if (mergeAmount01_ > targetMergeAmount01_) {
			mergeAmount01_ = std::max(targetMergeAmount01_, mergeAmount01_ - clampedDt * 4.0f);
		}

		for (VisualizerRipple& rp : ripples_) {
			if (!rp.active) {
				continue;
			}
			rp.age += clampedDt;
			if (rp.age >= rp.duration) {
				rp.active = false;
				continue;
			}
			const float t = std::clamp(rp.age / std::max(0.01f, rp.duration), 0.0f, 1.0f);
			const float easeOut = 1.0f - (1.0f - t) * (1.0f - t);
			rp.radius = rp.maxRadius * easeOut;
		}

		for (ShipWakePoint& wp : shipWake_) {
			if (!wp.active) {
				continue;
			}
			wp.age += clampedDt;
			if (wp.age >= 0.42f) {
				wp.active = false;
			}
		}
		if (shipActive_) {
			shipWakeAccum_ += clampedDt;
			if (shipWakeAccum_ >= 0.032f) {
				shipWakeAccum_ = 0.0f;
				ShipWakePoint& wp = shipWake_[shipWakeWritePos_];
				wp.normX = shipNormX_;
				wp.normY = shipNormY_;
				wp.velX = shipVelX_;
				wp.velY = shipVelY_;
				wp.age = 0.0f;
				wp.active = true;
				shipWakeWritePos_ = (shipWakeWritePos_ + 1u) % shipWake_.size();
			}
		}

		// Continuous organic encroachment & edge-dissolve particle shedding
		if (encroachment01_ < targetEncroachment01_) {
			encroachment01_ = std::min(targetEncroachment01_, encroachment01_ + clampedDt * 1.8f);
		} else if (encroachment01_ > targetEncroachment01_) {
			encroachment01_ = std::max(targetEncroachment01_, encroachment01_ - clampedDt * 1.8f);
		}
		if (corridorLumCap_ < targetCorridorLumCap_) {
			corridorLumCap_ = std::min(targetCorridorLumCap_, corridorLumCap_ + clampedDt * 2.2f);
		} else if (corridorLumCap_ > targetCorridorLumCap_) {
			corridorLumCap_ = std::max(targetCorridorLumCap_, corridorLumCap_ - clampedDt * 2.2f);
		}

		if (organicEdgeEnabled_) {
			const float drag = std::exp(-clampedDt * 2.4f);
			for (EdgeParticle& ep : edgeParticles_) {
				if (!ep.active) {
					continue;
				}
				ep.age += clampedDt;
				if (ep.age >= ep.lifetime) {
					ep.active = false;
					continue;
				}
				ep.vx *= drag;
				ep.vy *= drag;
				ep.x += ep.vx * clampedDt;
				ep.y += ep.vy * clampedDt;
			}

			const float spawnRate = 24.0f + 78.0f * encroachment01_ + 96.0f * smoothedKick_;
			edgeParticleSpawnAccum_ += spawnRate * clampedDt;
			const float halfLaneW = 0.5f * static_cast<float>(std::max(64, lane_.width));
			while (edgeParticleSpawnAccum_ >= 1.0f) {
				edgeParticleSpawnAccum_ -= 1.0f;
				size_t slot = kMaxEdgeParticles;
				for (size_t i = 0u; i < kMaxEdgeParticles; ++i) {
					if (!edgeParticles_[i].active) {
						slot = i;
						break;
					}
				}
				if (slot >= kMaxEdgeParticles) {
					break;
				}

				const uint32_t r0 = StepRng(edgeColorSeed_);
				const uint32_t r1 = StepRng(edgeColorSeed_);
				const bool rightSide = (r0 & 1u) != 0u;
				const float yFrac = static_cast<float>((r0 >> 8) & 0xFFFFu) / 65535.0f;
				const float py = static_cast<float>(lane_.top) + yFrac * static_cast<float>(std::max(1, lane_.height));
				const int qy = std::clamp(static_cast<int>(py) / kBlockSize, 0, std::max(0, qMaxH_ - 1));
				const float wave = EvaluateOrganicEdgeOffset(qy, rightSide);
				const float jitterX = (static_cast<float>((r1 >> 8) & 0xFFu) / 255.0f - 0.5f) * 26.0f;

				const float edgeX = rightSide
					? (static_cast<float>(lane_.right) - encroachment01_ * (halfLaneW * 1.04f) - wave + jitterX)
					: (static_cast<float>(lane_.left) + encroachment01_ * (halfLaneW * 1.04f) + wave + jitterX);

				const float inwardSpeed = (28.0f + 56.0f * smoothedKick_ + 44.0f * encroachment01_) *
										  (0.65f + 0.70f * (static_cast<float>((r1 >> 16) & 0xFFu) / 255.0f));
				const float vyDrift = (static_cast<float>((r1 >> 24) & 0xFFu) / 255.0f - 0.5f) * 34.0f;

				EdgeParticle& ep = edgeParticles_[slot];
				ep.x = std::clamp(edgeX, 4.0f, static_cast<float>(screenWidth_ - 4));
				ep.y = std::clamp(py, 4.0f, static_cast<float>(screenHeight_ - 4));
				ep.vx = rightSide ? -inwardSpeed : inwardSpeed;
				ep.vy = vyDrift;
				ep.age = 0.0f;
				ep.lifetime = 0.42f + 0.36f * (static_cast<float>((r0 >> 24) & 0xFFu) / 255.0f);
				ep.size = ((r1 & 7u) == 0u) ? 2u : 1u;
				ep.active = true;
			}
		}
	}

	void WingVisualizer::SetBreakdownVisualState(uint8_t phase, float progress) noexcept {
		breakdownPhase_ = phase;
		breakdownProgress_ = std::clamp(progress, 0.0f, 1.0f);

		if (phase != audio::kBreakdownPhaseNone && prevBreakdownPhase_ == audio::kBreakdownPhaseNone) {
			if (!IsBreakdownWingMode(currentMode_)) {
				TriggerBreakdownMode();
			}
		} else if (phase == audio::kBreakdownPhaseNone && prevBreakdownPhase_ != audio::kBreakdownPhaseNone) {
			if (IsBreakdownWingMode(currentMode_)) {
				ExitBreakdownToNormalMode();
			}
		}
		prevBreakdownPhase_ = phase;
	}

	void WingVisualizer::TriggerTransition(WingMode nextMode) noexcept {
		if (nextMode == currentMode_ && !transitioning_) {
			return;
		}
		if (!IsBreakdownWingMode(currentMode_)) {
			lastNormalMode_ = currentMode_;
		} else {
			lastBreakdownMode_ = currentMode_;
		}
		prevMode_ = currentMode_;
		currentMode_ = nextMode;
		if (!IsBreakdownWingMode(nextMode)) {
			lastNormalMode_ = nextMode;
		} else {
			lastBreakdownMode_ = nextMode;
		}
		transitioning_ = true;
		transitionTimer_ = 0.0f;
		wipeRadial_ = !wipeRadial_;
	}

	void WingVisualizer::TriggerNextNormalMode() noexcept {
		const WingMode reference = IsBreakdownWingMode(currentMode_) ? lastNormalMode_ : currentMode_;
		TriggerTransition(SelectNextNormalWingMode(reference, rngState_));
	}

	void WingVisualizer::TriggerBreakdownMode() noexcept {
		TriggerTransition(SelectBreakdownWingMode(lastBreakdownMode_, rngState_));
	}

	void WingVisualizer::ExitBreakdownToNormalMode() noexcept {
		TriggerTransition(SelectNextNormalWingMode(lastNormalMode_, rngState_));
	}

	void WingVisualizer::CycleMode() noexcept {
		const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(currentMode_) + 1u) % kTotalWingModeCount);
		TriggerTransition(static_cast<WingMode>(next));
	}

	void WingVisualizer::RenderModeToBuffer(WingMode mode,
											  std::vector<RgbaPixel>& outBuf,
											  int qW,
											  int qH,
											  const ColorPalette& pal,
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
		case WingMode::HypnoticVortex:
			RenderHypnoticVortex(outBuf, qW, qH, pal, telemetry);
			break;
		case WingMode::HarmonicInterference:
			RenderHarmonicInterference(outBuf, qW, qH, pal, telemetry);
			break;
		case WingMode::AuroraRibbons:
			RenderAuroraRibbons(outBuf, qW, qH, pal, telemetry);
			break;
		case WingMode::SupernovaKaleidoscope:
			RenderSupernovaKaleidoscope(outBuf, qW, qH, pal, telemetry);
			break;
		case WingMode::HyperStormGrid:
			RenderHyperStormGrid(outBuf, qW, qH, pal, telemetry);
			break;
		}
	}

	void WingVisualizer::RenderSpectrumBars(std::vector<RgbaPixel>& outBuf,
											int qW,
											int qH,
											const ColorPalette& pal,
											const audio::AudioTelemetry& telemetry,
											float wingWaveTimer,
											uint32_t wingWaveColor) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		float waveR = 0.0f, waveG = 0.0f, waveB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);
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

			const size_t waveIdx = static_cast<size_t>(std::clamp(static_cast<int>(v * 255.0f), 0, 255));
			const float ribbonNormX = 0.50f + telemetry.waveform[waveIdx] * ribbonAmp;
			const int ribbonQx = static_cast<int>(ribbonNormX * static_cast<float>(qW));

			float barR = 0.0f, barG = 0.0f, barB = 0.0f;
			LerpRgb(lowR, lowG, lowB, midR, midG, midB, bandFrac * 0.85f + energy * 0.15f, barR, barG, barB);
			const float barScale = 0.48f + 0.58f * energy;
			barR *= barScale;
			barG *= barScale;
			barB *= barScale;
			if (waveBoost > 0.0f) {
				LerpRgb(barR, barG, barB, waveR, waveG, waveB, waveBoost * 0.7f, barR, barG, barB);
			}
			const float capScale = 0.52f + 0.48f * peak;

			for (int qx = 0; qx < qW; ++qx) {
				float r = lowR * 0.08f;
				float g = lowG * 0.08f;
				float b = lowB * 0.10f;

				if (!inBarGap) {
					if (qx < barLenQx) {
						const float edgeFade = 0.72f + 0.28f * (static_cast<float>(qx) / static_cast<float>(std::max(1, barLenQx)));
						r += barR * edgeFade;
						g += barG * edgeFade;
						b += barB * edgeFade;
					} else if (qx == peakQx || qx == peakQx + 1) {
						r += highR * capScale;
						g += highG * capScale;
						b += highB * capScale;
					}
				}

				const int distRibbon = std::abs(qx - ribbonQx);
				if (distRibbon <= 1) {
					const float ribBright = (distRibbon == 0 ? 0.55f : 0.24f) * (0.35f + 0.65f * std::max(smoothedHigh_, telemetry.rmsEnergy));
					r += highR * ribBright;
					g += highG * ribBright;
					b += highB * ribBright;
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
										 const ColorPalette& pal,
										 const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);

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

				const float core = std::clamp((field - 0.85f) * 1.15f, 0.0f, 1.0f);
				const float contour = std::exp(-std::abs(field - 1.05f) * 8.5f);
				const float aura = std::clamp(field * 0.30f, 0.0f, 0.58f);

				float r = lowR * aura + midR * core * 0.85f + highR * contour * 0.95f;
				float g = lowG * aura + midG * core * 0.85f + highG * contour * 0.95f;
				float b = lowB * aura + midB * core * 0.85f + highB * contour * 0.95f;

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
									  const ColorPalette& pal,
									  const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);

		const float t = animTime_ * 1.35f;
		const float beatWarp = std::sin(telemetry.beatPhase * kTwoPi) * (0.28f + 0.45f * smoothedBass_);
		const float bright = 0.58f + telemetry.rmsEnergy * 0.70f + smoothedHigh_ * 0.45f;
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
				LerpRgb(lowR, lowG, lowB, midR, midG, midB, norm, r, g, b);
				r = (r * 0.65f + highR * ridge * 0.55f) * bright;
				g = (g * 0.65f + highG * ridge * 0.55f) * bright;
				b = (b * 0.65f + highB * ridge * 0.55f) * bright;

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
										const ColorPalette& pal,
										const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);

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
				LerpRgb(lowR, lowG, lowB, midR, midG, midB, iterFrac, r, g, b);
				r = r * lum + highR * filament * 0.52f * energyGlow;
				g = g * lum + highG * filament * 0.52f * energyGlow;
				b = b * lum + highB * filament * 0.52f * energyGlow;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderHypnoticVortex(std::vector<RgbaPixel>& outBuf,
											  int qW,
											  int qH,
											  const ColorPalette& pal,
											  const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);

		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float aspect = static_cast<float>(qW) / static_cast<float>(std::max(1, qH));

		const float spin = animTime_ * (1.8f + smoothedMid_ * 1.4f) + telemetry.beatPhase * kTwoPi * 0.25f;
		const float pulseAmp = 1.0f + smoothedKick_ * 0.42f + smoothedBass_ * 0.28f;
		const float bright = 0.56f + telemetry.rmsEnergy * 0.55f + smoothedKick_ * 0.35f;

		for (int qy = 0; qy < qH; ++qy) {
			const float ny = (static_cast<float>(qy) * invQH - 0.5f) * 2.0f;
			for (int qx = 0; qx < qW; ++qx) {
				// Center vortex origin near the playfield rail so mirrored wings form a giant symmetric portal
				const float nx = static_cast<float>(qx) * invQW * aspect * 1.85f;
				const float rDist = std::sqrt(nx * nx + ny * ny) + 0.045f;
				const float theta = std::atan2(ny, nx);

				const float logR = std::log(rDist);
				const float spiralA = std::sin(theta * 5.0f - logR * (7.5f + smoothedBass_ * 2.0f) + spin);
				const float spiralB = std::sin(theta * 3.0f + logR * 5.0f - spin * 0.7f);
				const float ringWave = 0.5f + 0.5f * std::sin(logR * 12.0f * pulseAmp - animTime_ * 4.2f);

				const float armIntensity = std::clamp((spiralA * 0.62f + spiralB * 0.38f) * 0.5f + 0.5f, 0.0f, 1.0f);
				const float ridge = std::pow(armIntensity, 2.2f);
				const float coreGlow = std::exp(-rDist * 1.65f) * (0.45f + 0.55f * smoothedKick_);

				float r = 0.0f, g = 0.0f, b = 0.0f;
				LerpRgb(lowR, lowG, lowB, midR, midG, midB, std::clamp(ringWave * 0.65f + armIntensity * 0.35f, 0.0f, 1.0f), r, g, b);
				r = (r * (0.35f + 0.75f * ridge) + highR * (ridge * 0.60f + coreGlow * 0.65f)) * bright;
				g = (g * (0.35f + 0.75f * ridge) + highG * (ridge * 0.60f + coreGlow * 0.65f)) * bright;
				b = (b * (0.35f + 0.75f * ridge) + highB * (ridge * 0.60f + coreGlow * 0.65f)) * bright;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderHarmonicInterference(std::vector<RgbaPixel>& outBuf,
													int qW,
													int qH,
													const ColorPalette& pal,
													const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);

		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float aspect = static_cast<float>(qW) / static_cast<float>(std::max(1, qH));

		const float t = animTime_ * 1.4f;
		const float freq1 = 18.0f + smoothedMid_ * 16.0f;
		const float freq2 = 22.0f + smoothedHigh_ * 18.0f;
		const float phaseShift = telemetry.beatPhase * kTwoPi * 0.5f;

		const float s0x = (0.35f + 0.18f * std::sin(t * 0.7f)) * aspect;
		const float s0y = 0.30f + 0.14f * std::cos(t * 0.9f);
		const float s1x = (0.58f + 0.20f * std::cos(t * 0.6f)) * aspect;
		const float s1y = 0.70f + 0.14f * std::sin(t * 0.8f);
		const float s2x = 0.12f * aspect;
		const float s2y = 0.50f + 0.16f * std::sin(t * 1.1f);

		const float lumScale = 0.54f + telemetry.rmsEnergy * 0.62f + smoothedHigh_ * 0.30f;

		for (int qy = 0; qy < qH; ++qy) {
			const float v = static_cast<float>(qy) * invQH;
			for (int qx = 0; qx < qW; ++qx) {
				const float u = static_cast<float>(qx) * invQW * aspect;

				const float d0 = std::sqrt((u - s0x) * (u - s0x) + (v - s0y) * (v - s0y));
				const float d1 = std::sqrt((u - s1x) * (u - s1x) + (v - s1y) * (v - s1y));
				const float d2 = std::sqrt((u - s2x) * (u - s2x) + (v - s2y) * (v - s2y));

				const float w0 = std::sin(d0 * freq1 - t * 2.2f);
				const float w1 = std::sin(d1 * freq2 - t * 2.6f + phaseShift);
				const float w2 = std::sin(d2 * (freq1 * 0.85f) + t * 1.9f);

				const float sum = (w0 + w1 + w2) / 3.0f;
				const float interference = std::abs(sum);
				const float crest = std::pow(std::clamp(1.0f - std::abs(w0 - w1) * 0.5f, 0.0f, 1.0f), 3.0f);

				float r = 0.0f, g = 0.0f, b = 0.0f;
				LerpRgb(lowR, lowG, lowB, midR, midG, midB, interference, r, g, b);
				r = (r * (0.35f + 0.85f * interference) + highR * crest * 0.65f) * lumScale;
				g = (g * (0.35f + 0.85f * interference) + highG * crest * 0.65f) * lumScale;
				b = (b * (0.35f + 0.85f * interference) + highB * crest * 0.65f) * lumScale;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderAuroraRibbons(std::vector<RgbaPixel>& outBuf,
											 int qW,
											 int qH,
											 const ColorPalette& pal,
											 const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);

		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float t = animTime_ * 1.15f;
		const float waveScale = 0.14f + telemetry.rmsEnergy * 0.22f + smoothedMid_ * 0.14f;
		const float shimmer = 0.58f + telemetry.rmsEnergy * 0.65f + smoothedHigh_ * 0.35f;

		for (int qy = 0; qy < qH; ++qy) {
			const float v = static_cast<float>(qy) * invQH;
			const size_t waveIdx0 = static_cast<size_t>(std::clamp(static_cast<int>(v * 255.0f), 0, 255));
			const size_t waveIdx1 = (waveIdx0 + 64u) & 255u;
			const size_t waveIdx2 = (waveIdx0 + 148u) & 255u;

			const float disp0 = telemetry.waveform[waveIdx0] * waveScale;
			const float disp1 = telemetry.waveform[waveIdx1] * waveScale * 0.85f;
			const float disp2 = telemetry.waveform[waveIdx2] * waveScale * 0.70f;

			const float cx0 = 0.26f + 0.10f * std::sin(v * 4.2f - t * 1.4f) + disp0;
			const float cx1 = 0.52f + 0.13f * std::cos(v * 3.5f + t * 1.1f) + disp1;
			const float cx2 = 0.76f + 0.10f * std::sin(v * 5.0f - t * 1.7f + 1.2f) + disp2;

			const float vertStreak = 0.72f + 0.28f * std::sin(v * 14.0f - t * 3.2f);

			for (int qx = 0; qx < qW; ++qx) {
				const float u = static_cast<float>(qx) * invQW;

				const float b0 = std::exp(-std::abs(u - cx0) * 14.0f);
				const float b1 = std::exp(-std::abs(u - cx1) * 12.0f);
				const float b2 = std::exp(-std::abs(u - cx2) * 15.0f);

				const float curtain = std::clamp((b0 * 0.90f + b1 * 0.95f + b2 * 0.80f) * vertStreak, 0.0f, 1.35f);
				const float coreLine = std::clamp(b0 * b0 + b1 * b1 + b2 * b2, 0.0f, 1.0f);

				float r = lowR * (0.18f + 0.45f * (1.0f - u)) + (midR * b0 + highR * b1 + midR * b2) * 0.58f * shimmer;
				float g = lowG * (0.18f + 0.45f * (1.0f - u)) + (midG * b0 + highG * b1 + midG * b2) * 0.58f * shimmer;
				float b = lowB * (0.18f + 0.45f * (1.0f - u)) + (midB * b0 + highB * b1 + midB * b2) * 0.58f * shimmer;

				r += highR * coreLine * 0.45f * curtain;
				g += highG * coreLine * 0.45f * curtain;
				b += highB * coreLine * 0.45f * curtain;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderSupernovaKaleidoscope(std::vector<RgbaPixel>& outBuf,
													 int qW,
													 int qH,
													 const ColorPalette& pal,
													 const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		float flashR = 0.0f, flashG = 0.0f, flashB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);
		UnpackColor(pal.accentFlash, flashR, flashG, flashB);

		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float aspect = static_cast<float>(qW) / static_cast<float>(std::max(1, qH));

		const bool isTension = (breakdownPhase_ == audio::kBreakdownPhaseTension);
		const bool isDrop = (breakdownPhase_ == audio::kBreakdownPhaseDrop);

		const float rot = animTime_ * (isTension ? (1.2f + 2.6f * breakdownProgress_) : 2.1f) + telemetry.beatPhase * 0.25f;
		const float radialScale = isTension
			? (1.0f + 1.85f * breakdownProgress_)
			: (0.85f - 0.24f * smoothedKick_);
		const float burstDir = isTension ? (animTime_ * 3.5f) : (-animTime_ * (5.2f + 2.8f * smoothedKick_));
		const float overdrive = isDrop
			? (0.95f + 0.55f * smoothedKick_ + 0.20f * telemetry.rmsEnergy)
			: (0.72f + 0.55f * breakdownProgress_ + 0.18f * telemetry.rmsEnergy);

		constexpr float kSector = kTwoPi / 8.0f;

		for (int qy = 0; qy < qH; ++qy) {
			const float ny = (static_cast<float>(qy) * invQH - 0.5f) * 2.0f;
			for (int qx = 0; qx < qW; ++qx) {
				const float nx = static_cast<float>(qx) * invQW * aspect * 1.8f;
				const float rDist = std::sqrt(nx * nx + ny * ny) * radialScale;
				float ang = std::atan2(ny, nx) + rot;
				ang = std::fmod(ang + kTwoPi * 4.0f, kSector);
				const float foldAng = std::abs(ang - kSector * 0.5f);

				const float kx = std::cos(foldAng) * rDist;
				const float ky = std::sin(foldAng) * rDist;

				const float ray = std::exp(-std::abs(ky) * (isDrop ? 8.5f : 11.0f));
				const float star = 0.5f + 0.5f * std::sin((kx * 10.0f + burstDir) + std::cos(ky * 12.0f));
				const float shock = std::exp(-std::abs(rDist - (0.35f + 0.65f * smoothedKick_)) * 7.0f) * (isDrop ? 1.0f : 0.4f);

				float r = 0.0f, g = 0.0f, b = 0.0f;
				LerpRgb(lowR, lowG, lowB, midR, midG, midB, std::clamp(star * 0.7f + ray * 0.3f, 0.0f, 1.0f), r, g, b);
				const float energy = (0.32f + 0.72f * star * ray + shock * 0.65f) * overdrive;
				r = r * energy + highR * ray * 0.52f * overdrive + flashR * shock * 0.45f;
				g = g * energy + highG * ray * 0.52f * overdrive + flashG * shock * 0.45f;
				b = b * energy + highB * ray * 0.52f * overdrive + flashB * shock * 0.45f;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderHyperStormGrid(std::vector<RgbaPixel>& outBuf,
											  int qW,
											  int qH,
											  const ColorPalette& pal,
											  const audio::AudioTelemetry& telemetry) const noexcept {
		float lowR = 0.0f, lowG = 0.0f, lowB = 0.0f;
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		float flashR = 0.0f, flashG = 0.0f, flashB = 0.0f;
		UnpackColor(pal.wingLow, lowR, lowG, lowB);
		UnpackColor(pal.wingMid, midR, midG, midB);
		UnpackColor(pal.wingHigh, highR, highG, highB);
		UnpackColor(pal.accentFlash, flashR, flashG, flashB);

		const float invQW = 1.0f / static_cast<float>(std::max(1, qW - 1));
		const float invQH = 1.0f / static_cast<float>(std::max(1, qH - 1));
		const float aspect = static_cast<float>(qW) / static_cast<float>(std::max(1, qH));

		const bool isTension = (breakdownPhase_ == audio::kBreakdownPhaseTension);
		const bool isDrop = (breakdownPhase_ == audio::kBreakdownPhaseDrop);
		const float warpSpeed = isTension
			? (animTime_ * (2.6f + 4.4f * breakdownProgress_))
			: (-animTime_ * (6.2f + 2.8f * smoothedKick_));
		const float overdrive = isDrop ? (1.0f + 0.45f * smoothedKick_) : (0.76f + 0.48f * breakdownProgress_);

		for (int qy = 0; qy < qH; ++qy) {
			const float ny = (static_cast<float>(qy) * invQH - 0.5f) * 2.0f;
			const size_t waveIdx = static_cast<size_t>(std::clamp(static_cast<int>((static_cast<float>(qy) * invQH) * 255.0f), 0, 255));
			const float boltWarp = telemetry.waveform[waveIdx] * (0.22f + 0.30f * smoothedHigh_);

			for (int qx = 0; qx < qW; ++qx) {
				const float nx = static_cast<float>(qx) * invQW * aspect * 1.65f + 0.05f;
				const float rDist = std::sqrt(nx * nx + ny * ny) + 0.08f;
				const float depth = 1.15f / rDist;
				const float theta = std::atan2(ny, nx);

				const float gridZ = std::abs(std::sin((depth * 2.4f + warpSpeed) * kPi));
				const float gridA = std::abs(std::sin((theta * 6.0f + animTime_ * 1.4f) * kPi));
				const float cellLine = std::max(
					std::exp(-gridZ * 10.0f),
					std::exp(-gridA * 9.0f));

				// Crackling lightning vein
				const float veinOffset = std::sin(nx * 14.0f - animTime_ * 9.5f) * 0.16f + boltWarp;
				const float lightning = std::exp(-std::abs(ny - veinOffset) * 18.0f) * (0.55f + 0.45f * smoothedHigh_);
				const float horizon = std::clamp(rDist * 0.72f, 0.0f, 1.0f);

				float r = lowR * 0.25f + midR * cellLine * horizon * overdrive;
				float g = lowG * 0.25f + midG * cellLine * horizon * overdrive;
				float b = lowB * 0.25f + midB * cellLine * horizon * overdrive;

				r += highR * lightning * 0.85f * overdrive + flashR * cellLine * lightning * 0.45f;
				g += highG * lightning * 0.85f * overdrive + flashG * cellLine * lightning * 0.45f;
				b += highB * lightning * 0.85f * overdrive + flashB * cellLine * lightning * 0.45f;

				RgbaPixel& px = outBuf[static_cast<size_t>(qy) * static_cast<size_t>(qW) + static_cast<size_t>(qx)];
				px.r = ClampByte(r);
				px.g = ClampByte(g);
				px.b = ClampByte(b);
				px.a = 255u;
			}
		}
	}

	void WingVisualizer::RenderOrganicWingsPass(Framebuffer& fb,
												const LaneRect& lane,
												const ColorPalette& effectivePal,
												int qHalfW,
												int qFullH,
												[[maybe_unused]] float wingWaveTimer) const noexcept {
		std::array<size_t, kMaxRipples> activeRipples{};
		size_t activeRippleN = 0u;
		for (size_t i = 0u; i < kMaxRipples; ++i) {
			if (ripples_[i].active) {
				activeRipples[activeRippleN++] = i;
			}
		}

		const float fbW = static_cast<float>(fb.Width());
		const float fbH = static_cast<float>(fb.Height());
		const float invFbW = 1.0f / std::max(1.0f, fbW);
		const float invFbH = 1.0f / std::max(1.0f, fbH);
		const float screenCx = fbW * 0.5f;
		const float screenAspect = fbW / std::max(1.0f, fbH);
		const int fullQW = (fb.Width() + kBlockSize - 1) / kBlockSize;
		const float halfLaneW = 0.5f * static_cast<float>(std::max(64, lane.width));
		const float featherPx = 36.0f + 28.0f * encroachment01_ + 16.0f * smoothedKick_;
		const float invFeather = 1.0f / std::max(8.0f, featherPx);

		for (int qy = 0; qy < qFullH; ++qy) {
			const int py0 = qy * kBlockSize;
			const int py1 = std::min(fb.Height(), py0 + kBlockSize);
			const float sy = (static_cast<float>(py0) + 0.5f * static_cast<float>(kBlockSize)) * invFbH;
			const float waveL = EvaluateOrganicEdgeOffset(qy, false);
			const float waveR = EvaluateOrganicEdgeOffset(qy, true);
			const float leftEdgeX = static_cast<float>(lane.left) + encroachment01_ * (halfLaneW * 1.06f) + waveL;
			const float rightEdgeX = static_cast<float>(lane.right) - encroachment01_ * (halfLaneW * 1.06f) - waveR;

			for (int fx = 0; fx < fullQW; ++fx) {
				const int px0 = fx * kBlockSize;
				const int px1 = std::min(fb.Width(), px0 + kBlockSize);
				const float cellCx = static_cast<float>(px0) + 0.5f * static_cast<float>(kBlockSize);
				const float sx = cellCx * invFbW;

				const float dL = (leftEdgeX - cellCx) * invFeather;
				const float dR = (cellCx - rightEdgeX) * invFeather;
				const float signedSpan = std::max(dL, dR);

				const float noise = edgeNoiseTable_.empty()
					? 0.5f
					: static_cast<float>(edgeNoiseTable_[static_cast<size_t>(qy) * static_cast<size_t>(qMaxW_) +
														 static_cast<size_t>(std::min(fx, qMaxW_ - 1))]) / 255.0f;
				const float rawMask = std::clamp(0.5f + signedSpan + (noise - 0.5f) * 0.42f, 0.0f, 1.0f);
				const float edgeAlpha = rawMask * rawMask * (3.0f - 2.0f * rawMask);
				if (edgeAlpha <= 0.02f) {
					continue;
				}

				float dispX = 0.0f;
				float dispY = 0.0f;
				float addR = 0.0f;
				float addG = 0.0f;
				float addB = 0.0f;

				for (size_t ri = 0u; ri < activeRippleN; ++ri) {
					const VisualizerRipple& rp = ripples_[activeRipples[ri]];
					const float maxBox = rp.radius + 0.20f;
					if (std::abs(sx - rp.normX) > maxBox || std::abs(sy - rp.normY) > maxBox) {
						continue;
					}
					const float dx = (sx - rp.normX) * screenAspect;
					const float dy = sy - rp.normY;
					const float dist = std::sqrt(dx * dx + dy * dy) + 1e-4f;
					const float bandW = 0.055f + 0.016f * rp.strength;
					const float delta = dist - rp.radius;
					if (std::abs(delta) > bandW * 2.6f) {
						continue;
					}
					const float lifeT = std::clamp(rp.age / std::max(0.01f, rp.duration), 0.0f, 1.0f);
					const float lifeFade = (1.0f - lifeT) * (1.0f - lifeT);
					const float envelope = std::exp(-(delta * delta) / (bandW * bandW)) * lifeFade;
					const float wave = std::sin(dist * 46.0f - rp.age * 16.0f);
					const float radialOffset = 0.022f * std::min(1.25f, rp.strength) * wave * envelope;
					dispX += (dx / dist) * radialOffset;
					dispY += (dy / dist) * radialOffset;

					float rr = 0.0f, rg = 0.0f, rb = 0.0f;
					UnpackColor(rp.colorRgb, rr, rg, rb);
					const float shimmer = std::max(0.0f, wave) * envelope * std::min(0.10f, 0.065f * rp.strength);
					addR += rr * shimmer;
					addG += rg * shimmer;
					addB += rb * shimmer;
				}

				addR = std::min(addR, 30.0f);
				addG = std::min(addG, 30.0f);
				addB = std::min(addB, 30.0f);

				const float srcScreenX = std::clamp(sx + dispX, 0.0f, 1.0f) * fbW;
				const float srcScreenY = std::clamp(sy + dispY, 0.0f, 1.0f) * fbH;
				const float distFromCenter = std::abs(srcScreenX - screenCx);
				const float wingFracX = std::clamp(1.0f - distFromCenter / std::max(1.0f, screenCx), 0.0f, 1.0f);
				const int srcQx = std::clamp(static_cast<int>(wingFracX * static_cast<float>(qHalfW - 1)), 0, qHalfW - 1);
				const int srcQy = std::clamp(static_cast<int>(srcScreenY / static_cast<float>(kBlockSize)), 0, qFullH - 1);

				const RgbaPixel& basePx = primaryBuf_[static_cast<size_t>(srcQy) * static_cast<size_t>(qHalfW) + static_cast<size_t>(srcQx)];

				// Combat readability veil inside the active 3:4 corridor
				const bool inCorridor = (cellCx >= static_cast<float>(lane.left) && cellCx <= static_cast<float>(lane.right));
				float lumScale = edgeAlpha;
				if (inCorridor) {
					lumScale *= corridorLumCap_;
				}

				const uint8_t outR = ClampByte((static_cast<float>(basePx.r) + addR) * lumScale);
				const uint8_t outG = ClampByte((static_cast<float>(basePx.g) + addG) * lumScale);
				const uint8_t outB = ClampByte((static_cast<float>(basePx.b) + addB) * lumScale);
				if (outR < 3u && outG < 3u && outB < 3u) {
					continue;
				}

				for (int py = py0; py < py1; ++py) {
					for (int px = px0; px < px1; ++px) {
						BlendWingPixel(fb, px, py, outR, outG, outB);
					}
				}
			}
		}

		// Render shedding edge particles drifting inward into the corridor
		float midR = 0.0f, midG = 0.0f, midB = 0.0f;
		float highR = 0.0f, highG = 0.0f, highB = 0.0f;
		UnpackColor(effectivePal.wingMid, midR, midG, midB);
		UnpackColor(effectivePal.wingHigh, highR, highG, highB);

		for (size_t i = 0u; i < kMaxEdgeParticles; ++i) {
			const EdgeParticle& ep = edgeParticles_[i];
			if (!ep.active) {
				continue;
			}
			const float lifeFrac = 1.0f - std::clamp(ep.age / std::max(0.01f, ep.lifetime), 0.0f, 1.0f);
			const float fade = lifeFrac * lifeFrac;
			const float colorMix = ((i & 1u) == 0u) ? 0.25f : 0.78f;
			const uint8_t pr = ClampByte((midR + (highR - midR) * colorMix) * fade);
			const uint8_t pg = ClampByte((midG + (highG - midG) * colorMix) * fade);
			const uint8_t pb = ClampByte((midB + (highB - midB) * colorMix) * fade);
			if (pr < 2u && pg < 2u && pb < 2u) {
				continue;
			}
			const int ix = static_cast<int>(std::lround(ep.x));
			const int iy = static_cast<int>(std::lround(ep.y));
			BlendWingPixel(fb, ix, iy, pr, pg, pb);
			if (ep.size >= 2u) {
				BlendWingPixel(fb, ix + 1, iy, pr, pg, pb);
				BlendWingPixel(fb, ix, iy + 1, pr, pg, pb);
				BlendWingPixel(fb, ix + 1, iy + 1, pr, pg, pb);
			}
		}
	}

	void WingVisualizer::Render(Framebuffer& fb,
								const LaneRect& lane,
								const ColorPalette& pal,
								const audio::AudioTelemetry& telemetry,
								float wingWaveTimer,
								uint32_t wingWaveColor) const noexcept {
		if (organicEdgeEnabled_) {
			const int qHalfW = std::clamp((fb.Width() / 2 + kBlockSize - 1) / kBlockSize, 4, qMaxW_);
			const int qFullH = std::clamp((fb.Height() + kBlockSize - 1) / kBlockSize, 4, qMaxH_);
			const ColorPalette effectivePal = ApplyBreakdownOverdrive(pal, breakdownPhase_, breakdownProgress_, animTime_);
			RenderModeToBuffer(currentMode_, primaryBuf_, qHalfW, qFullH, effectivePal, telemetry, wingWaveTimer, wingWaveColor);
			if (transitioning_) {
				RenderModeToBuffer(prevMode_, prevBuf_, qHalfW, qFullH, effectivePal, telemetry, wingWaveTimer, wingWaveColor);
				const float progress = std::clamp(transitionTimer_ / kTransitionDuration, 0.0f, 1.0f);
				const float easeP = progress * progress * (3.0f - 2.0f * progress);
				float flashR = 0.0f, flashG = 0.0f, flashB = 0.0f;
				UnpackColor(effectivePal.accentFlash, flashR, flashG, flashB);
				for (int qy = 0; qy < qFullH; ++qy) {
					const float v = static_cast<float>(qy) / static_cast<float>(std::max(1, qFullH - 1));
					for (int qx = 0; qx < qHalfW; ++qx) {
						const float u = static_cast<float>(qx) / static_cast<float>(std::max(1, qHalfW - 1));
						const float coord = wipeRadial_
							? std::sqrt(u * u + (v - 0.5f) * (v - 0.5f) * 2.2f) * 0.72f
							: v;
						const float front = easeP * 1.24f - 0.12f;
						const float blend = std::clamp((front - coord + 0.12f) / 0.24f, 0.0f, 1.0f);
						const float scanFlare = std::exp(-std::abs(coord - front) * 18.0f) * (1.0f - progress * 0.35f);
						const size_t idx = static_cast<size_t>(qy) * static_cast<size_t>(qHalfW) + static_cast<size_t>(qx);
						const RgbaPixel& oldP = prevBuf_[idx];
						RgbaPixel& newP = primaryBuf_[idx];
						newP.r = ClampByte(static_cast<float>(oldP.r) + (static_cast<float>(newP.r) - static_cast<float>(oldP.r)) * blend + flashR * scanFlare);
						newP.g = ClampByte(static_cast<float>(oldP.g) + (static_cast<float>(newP.g) - static_cast<float>(oldP.g)) * blend + flashG * scanFlare);
						newP.b = ClampByte(static_cast<float>(oldP.b) + (static_cast<float>(newP.b) - static_cast<float>(oldP.b)) * blend + flashB * scanFlare);
					}
				}
			}
			RenderOrganicWingsPass(fb, lane, effectivePal, qHalfW, qFullH, wingWaveTimer);
			return;
		}
		const bool isMerged = (mergeAmount01_ > 0.001f);
		const int cx = fb.Width() / 2;
		const int curTop = isMerged
			? static_cast<int>(std::lround(static_cast<float>(lane.top) * (1.0f - mergeAmount01_)))
			: lane.top;
		const int curBottom = isMerged
			? static_cast<int>(std::lround(static_cast<float>(lane.bottom) +
										   static_cast<float>(fb.Height() - lane.bottom) * mergeAmount01_))
			: lane.bottom;
		const int curLeftInner = isMerged
			? static_cast<int>(std::lround(static_cast<float>(lane.left - 8) +
										   static_cast<float>(cx - (lane.left - 8)) * mergeAmount01_))
			: (lane.left - 8);
		const int curRightInner = isMerged
			? static_cast<int>(std::lround(static_cast<float>(lane.right + 8) -
										   static_cast<float>((lane.right + 8) - cx) * mergeAmount01_))
			: (lane.right + 8);
		const int curSpanH = std::max(16, curBottom - curTop);
		const int leftWingW = curLeftInner;
		const int rightWingW = fb.Width() - curRightInner;
		const int wingW = isMerged ? std::max(leftWingW, rightWingW) : std::min(leftWingW, rightWingW);
		if (wingW < 16 || curSpanH < 16) {
			return;
		}

		const int qW = std::clamp((wingW + kBlockSize - 1) / kBlockSize, 4, qMaxW_);
		const int qH = std::clamp((curSpanH + kBlockSize - 1) / kBlockSize, 4, qMaxH_);

		const bool isTension = (breakdownPhase_ == audio::kBreakdownPhaseTension);
		const bool isDrop = (breakdownPhase_ == audio::kBreakdownPhaseDrop);

		const ColorPalette effectivePal = ApplyBreakdownOverdrive(pal, breakdownPhase_, breakdownProgress_, animTime_);
		audio::AudioTelemetry effectiveTelemetry = telemetry;

		if (isDrop) {
			effectiveTelemetry.rmsEnergy = std::min(1.0f, telemetry.rmsEnergy * 1.26f);
			effectiveTelemetry.bassEnergy = std::min(1.0f, telemetry.bassEnergy * 1.26f);
			effectiveTelemetry.midEnergy = std::min(1.0f, telemetry.midEnergy * 1.24f);
			effectiveTelemetry.highEnergy = std::min(1.0f, telemetry.highEnergy * 1.26f);
			effectiveTelemetry.kickPulse = std::min(1.0f, telemetry.kickPulse * 1.25f);
			for (float& s : effectiveTelemetry.spectrum) {
				s = std::min(1.0f, s * 1.26f);
			}
		}

		RenderModeToBuffer(currentMode_, primaryBuf_, qW, qH, effectivePal, effectiveTelemetry, wingWaveTimer, wingWaveColor);

		if (transitioning_) {
			RenderModeToBuffer(prevMode_, prevBuf_, qW, qH, effectivePal, effectiveTelemetry, wingWaveTimer, wingWaveColor);
			const float progress = std::clamp(transitionTimer_ / kTransitionDuration, 0.0f, 1.0f);
			const float easeP = progress * progress * (3.0f - 2.0f * progress);

			float flashR = 0.0f, flashG = 0.0f, flashB = 0.0f;
			UnpackColor(effectivePal.accentFlash, flashR, flashG, flashB);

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

		// Symmetrically upscale & mirror quarter-res wing image onto Left & Right wings (or full screen when merged)
		const int leftAnchorX = curLeftInner;
		const int rightAnchorX = curRightInner;
		const int minEdgePx = isMerged ? 0 : 4;
		const int maxEdgePx = isMerged ? fb.Width() : (fb.Width() - 4);
		const float compressScale = (isTension && !isMerged) ? (1.0f - 0.28f * breakdownProgress_) : 1.0f;
		const float tensionBright = isTension ? (1.0f + 0.42f * breakdownProgress_) : 1.0f;

		float chargeR = 0.0f, chargeG = 0.0f, chargeB = 0.0f;
		UnpackColor(effectivePal.primaryRail, chargeR, chargeG, chargeB);

		// Interactive full-screen merged pass with ship flight wake & expanding orb ripples (zero allocations)
		if (isMerged && (shipActive_ || ActiveRippleCount() > 0u)) {
			std::array<size_t, kMaxRipples> activeRipples{};
			size_t activeRippleN = 0u;
			for (size_t i = 0u; i < kMaxRipples; ++i) {
				if (ripples_[i].active) {
					activeRipples[activeRippleN++] = i;
				}
			}

			const float fbW = static_cast<float>(fb.Width());
			const float fbH = static_cast<float>(fb.Height());
			const float screenCx = fbW * 0.5f;
			const float screenAspect = fbW / std::max(1.0f, fbH);
			const int fullQW = (fb.Width() + kBlockSize - 1) / kBlockSize;
			const float invFbW = 1.0f / std::max(1.0f, fbW);
			const float invFbH = 1.0f / std::max(1.0f, fbH);
			const float curHalfGap = 0.5f * static_cast<float>(std::max(0, curRightInner - curLeftInner));

			float shipR = 0.0f, shipG = 0.0f, shipB = 0.0f;
			UnpackColor(effectivePal.accentFlash, shipR, shipG, shipB);

			for (int fy = 0; fy < qH; ++fy) {
				const int py0 = curTop + fy * kBlockSize;
				const int py1 = std::min(curBottom, py0 + kBlockSize);
				const float sy = (static_cast<float>(py0) + 0.5f * static_cast<float>(kBlockSize)) * invFbH;
				const float nyNorm = (static_cast<float>(fy) / static_cast<float>(std::max(1, qH - 1))) * 2.0f - 1.0f;

				for (int fx = 0; fx < fullQW; ++fx) {
					const int px0 = fx * kBlockSize;
					const int px1 = std::min(fb.Width(), px0 + kBlockSize);
					const float cellCx = static_cast<float>(px0) + 0.5f * static_cast<float>(kBlockSize);
					if (cellCx >= static_cast<float>(curLeftInner) && cellCx < static_cast<float>(curRightInner)) {
						continue;
					}

					const float sx = cellCx * invFbW;
					float dispX = 0.0f;
					float dispY = 0.0f;
					float addR = 0.0f;
					float addG = 0.0f;
					float addB = 0.0f;

					if (shipActive_) {
						const float dx = (sx - shipNormX_) * screenAspect;
						const float dy = sy - shipNormY_;
						const float d2 = dx * dx + dy * dy;
						if (d2 < 0.0400f) { // radius < 0.20
							const float dist = std::sqrt(d2) + 1e-4f;
							const float fall = (1.0f - dist / 0.20f);
							const float fall2 = fall * fall;
							const float swirl = 0.022f * fall2 * (0.45f + shipGlow_);
							dispX += (-dy / dist) * swirl - shipVelX_ * 0.014f * fall2;
							dispY += (dx / dist) * swirl - shipVelY_ * 0.014f * fall2;
							const float aura = fall2 * std::min(0.09f, 0.045f + 0.035f * shipGlow_);
							addR += shipR * aura;
							addG += shipG * aura;
							addB += shipB * aura;
						}

						for (const ShipWakePoint& wp : shipWake_) {
							if (!wp.active) continue;
							const float wx = (sx - wp.normX) * screenAspect;
							const float wy = sy - wp.normY;
							const float wd2 = wx * wx + wy * wy;
							if (wd2 >= 0.0169f) continue; // radius < 0.13
							const float ageFade = 1.0f - wp.age / 0.42f;
							const float wDist = std::sqrt(wd2) + 1e-4f;
							const float wFall = (1.0f - wDist / 0.13f) * ageFade;
							dispX -= wp.velX * 0.012f * wFall;
							dispY -= wp.velY * 0.012f * wFall;
							const float wakeShimmer = wFall * 0.06f;
							addR += chargeR * wakeShimmer;
							addG += chargeG * wakeShimmer;
							addB += chargeB * wakeShimmer;
						}
					}

					// Subtle water-drop UV refraction: damped sine wave displacing procedural coordinates
					// with whisper-subtle <= 0.12 luminance shimmer so underlying fractals stay crisp.
					for (size_t ri = 0u; ri < activeRippleN; ++ri) {
						const VisualizerRipple& rp = ripples_[activeRipples[ri]];
						const float maxBox = rp.radius + 0.18f;
						if (std::abs(sx - rp.normX) > maxBox || std::abs(sy - rp.normY) > maxBox) {
							continue;
						}
						const float dx = (sx - rp.normX) * screenAspect;
						const float dy = sy - rp.normY;
						const float dist = std::sqrt(dx * dx + dy * dy) + 1e-4f;
						const float bandW = 0.055f + 0.015f * rp.strength;
						const float delta = dist - rp.radius;
						if (std::abs(delta) > bandW * 2.6f) {
							continue;
						}
						const float lifeT = std::clamp(rp.age / std::max(0.01f, rp.duration), 0.0f, 1.0f);
						const float lifeFade = (1.0f - lifeT) * (1.0f - lifeT);
						const float envelope = std::exp(-(delta * delta) / (bandW * bandW)) * lifeFade;
						const float wave = std::sin(dist * 46.0f - rp.age * 16.0f);
						const float radialOffset = 0.022f * std::min(1.25f, rp.strength) * wave * envelope;
						dispX += (dx / dist) * radialOffset;
						dispY += (dy / dist) * radialOffset;

						float rr = 0.0f, rg = 0.0f, rb = 0.0f;
						UnpackColor(rp.colorRgb, rr, rg, rb);
						const float shimmer = std::max(0.0f, wave) * envelope * std::min(0.10f, 0.065f * rp.strength);
						addR += rr * shimmer;
						addG += rg * shimmer;
						addB += rb * shimmer;
					}

					// Clamp total ripple/wake additive shimmer strictly <= 0.12 (30/255)
					addR = std::min(addR, 30.0f);
					addG = std::min(addG, 30.0f);
					addB = std::min(addB, 30.0f);

					const float srcScreenX = std::clamp(sx + dispX, 0.0f, 1.0f) * fbW;
					const float srcScreenY = std::clamp(sy + dispY, 0.0f, 1.0f) * fbH;
					const float distFromCenter = std::max(0.0f, std::abs(srcScreenX - screenCx) - curHalfGap);
					const int srcQx = std::clamp(static_cast<int>(distFromCenter / static_cast<float>(kBlockSize)), 0, qW - 1);
					const int srcQy = std::clamp(static_cast<int>((srcScreenY - static_cast<float>(curTop)) / static_cast<float>(kBlockSize)), 0, qH - 1);

					const RgbaPixel& basePx = primaryBuf_[static_cast<size_t>(srcQy) * static_cast<size_t>(qW) + static_cast<size_t>(srcQx)];
					const float nxNorm = static_cast<float>(srcQx) / static_cast<float>(std::max(1, qW - 1));
					const float radial = std::min(1.0f, std::sqrt(nxNorm * nxNorm * 0.75f + nyNorm * nyNorm * 0.55f));
					const float vignette = 1.0f - mergeAmount01_ * (0.44f - 0.14f * radial);

					const uint8_t outR = ClampByte(static_cast<float>(basePx.r) * vignette + addR);
					const uint8_t outG = ClampByte(static_cast<float>(basePx.g) * vignette + addG);
					const uint8_t outB = ClampByte(static_cast<float>(basePx.b) * vignette + addB);
					if (outR < 3u && outG < 3u && outB < 3u) {
						continue;
					}

					for (int py = py0; py < py1; ++py) {
						for (int px = px0; px < px1; ++px) {
							if (px >= curLeftInner && px < curRightInner) continue;
							BlendWingPixel(fb, px, py, outR, outG, outB);
						}
					}
				}
			}
			return;
		}

		for (int qy = 0; qy < qH; ++qy) {
			const int py0 = curTop + qy * kBlockSize;
			const int py1 = std::min(curBottom, py0 + kBlockSize);
			const size_t rowBase = static_cast<size_t>(qy) * static_cast<size_t>(qW);
			const float bottomUpFrac = 1.0f - static_cast<float>(qy) / static_cast<float>(std::max(1, qH - 1));
			const float nyNorm = (static_cast<float>(qy) / static_cast<float>(std::max(1, qH - 1))) * 2.0f - 1.0f;

			for (int qx = 0; qx < qW; ++qx) {
				RgbaPixel px{};
				if (isTension && !isMerged) {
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
						px.r = ClampByte(static_cast<float>(px.r) + chargeR * charge);
						px.g = ClampByte(static_cast<float>(px.g) + chargeG * charge);
						px.b = ClampByte(static_cast<float>(px.b) + chargeB * charge);
					}
				} else {
					px = primaryBuf_[rowBase + static_cast<size_t>(qx)];
				}

				// Subtle dark readability vignette in merged full-screen mode so ship & bonus orbs pop crisply
				if (isMerged) {
					const float nxNorm = static_cast<float>(qx) / static_cast<float>(std::max(1, qW - 1));
					const float radial = std::min(1.0f, std::sqrt(nxNorm * nxNorm * 0.75f + nyNorm * nyNorm * 0.55f));
					const float vignette = 1.0f - mergeAmount01_ * (0.44f - 0.14f * radial);
					px.r = ClampByte(static_cast<float>(px.r) * vignette);
					px.g = ClampByte(static_cast<float>(px.g) * vignette);
					px.b = ClampByte(static_cast<float>(px.b) * vignette);
				}

				if (px.r < 3u && px.g < 3u && px.b < 3u) {
					continue;
				}

				const int lx0 = std::max(minEdgePx, leftAnchorX - (qx + 1) * kBlockSize);
				const int lx1 = leftAnchorX - qx * kBlockSize;
				const int rx0 = rightAnchorX + qx * kBlockSize;
				const int rx1 = std::min(maxEdgePx, rx0 + kBlockSize);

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
