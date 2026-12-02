#pragma once

#include "audio_engine/telemetry.h"
#include "renderer/framebuffer.h"

#include <array>
#include <cstdint>
#include <vector>

namespace game {

	struct LaneRect {
		int left = 390;
		int top = 28;
		int right = 890;
		int bottom = 692;
		int width = 500;
		int height = 664;
	};

	struct LayerPalette {
		uint32_t primary = 0x3A6AB4FFu;
		uint32_t secondary = 0x1D366EFFu;
		uint32_t peak = 0x8AB8F4FFu;
		uint32_t trailTint = 0x040712FFu;
	};

	enum class WingMode : uint8_t {
		SpectrumBars = 0,
		MetaballBlobs = 1,
		PlasmaClouds = 2,
		AudioFractals = 3
	};

	inline constexpr const char* WingModeName(WingMode mode) noexcept {
		switch (mode) {
		case WingMode::SpectrumBars:  return "BARS";
		case WingMode::MetaballBlobs: return "BLOBS";
		case WingMode::PlasmaClouds:  return "PLASMA";
		case WingMode::AudioFractals: return "FRACTAL";
		default:                      return "BARS";
		}
	}

	// Zero-allocation (after construction) quarter-resolution procedural wing visualizer
	// rendering mirrored audio-reactive modes with dramatic ~0.8s wipe+crossfade transitions.
	class WingVisualizer {
	public:
		static constexpr int kBlockSize = 4;
		static constexpr float kTransitionDuration = 0.80f;

		WingVisualizer(int screenWidth, int screenHeight, const LaneRect& initialLane);

		void Reset() noexcept;
		void Update(float dt, const audio::AudioTelemetry& telemetry) noexcept;

		void SetBreakdownVisualState(uint8_t phase, float progress) noexcept;
		void TriggerTransition(WingMode nextMode) noexcept;
		void TriggerNextMode() noexcept;
		void CycleMode() noexcept;

		WingMode CurrentMode() const noexcept { return currentMode_; }
		bool IsTransitioning() const noexcept { return transitioning_; }

		void Render(Framebuffer& fb,
					const LaneRect& lane,
					const LayerPalette& pal,
					const audio::AudioTelemetry& telemetry,
					float wingWaveTimer,
					uint32_t wingWaveColor) const noexcept;

	private:
		struct RgbaPixel {
			uint8_t r = 0;
			uint8_t g = 0;
			uint8_t b = 0;
			uint8_t a = 255;
		};

		void RenderModeToBuffer(WingMode mode,
								std::vector<RgbaPixel>& outBuf,
								int qW,
								int qH,
								const LayerPalette& pal,
								const audio::AudioTelemetry& telemetry,
								float wingWaveTimer,
								uint32_t wingWaveColor) const noexcept;

		void RenderSpectrumBars(std::vector<RgbaPixel>& outBuf,
								int qW,
								int qH,
								const LayerPalette& pal,
								const audio::AudioTelemetry& telemetry,
								float wingWaveTimer,
								uint32_t wingWaveColor) const noexcept;

		void RenderMetaballs(std::vector<RgbaPixel>& outBuf,
							 int qW,
							 int qH,
							 const LayerPalette& pal,
							 const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderPlasma(std::vector<RgbaPixel>& outBuf,
						  int qW,
						  int qH,
						  const LayerPalette& pal,
						  const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderFractals(std::vector<RgbaPixel>& outBuf,
							int qW,
							int qH,
							const LayerPalette& pal,
							const audio::AudioTelemetry& telemetry) const noexcept;

		int qMaxW_ = 128;
		int qMaxH_ = 180;
		mutable std::vector<RgbaPixel> primaryBuf_{};
		mutable std::vector<RgbaPixel> prevBuf_{};

		WingMode currentMode_ = WingMode::SpectrumBars;
		WingMode prevMode_ = WingMode::SpectrumBars;
		bool transitioning_ = false;
		bool wipeRadial_ = false;
		float transitionTimer_ = 0.0f;
		float animTime_ = 0.0f;
		float smoothedBass_ = 0.0f;
		float smoothedMid_ = 0.0f;
		float smoothedHigh_ = 0.0f;
		float smoothedKick_ = 0.0f;
		uint8_t breakdownPhase_ = 0u;
		float breakdownProgress_ = 0.0f;

		std::array<float, 32> peakHold_{};
		std::array<float, 32> peakHoldTimers_{};
	};

} // namespace game
