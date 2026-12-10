#pragma once

#include "audio_engine/telemetry.h"
#include "game/color_palette.h"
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
		AudioFractals = 3,
		HypnoticVortex = 4,
		HarmonicInterference = 5,
		AuroraRibbons = 6,
		SupernovaKaleidoscope = 7,
		HyperStormGrid = 8
	};

	inline constexpr uint8_t kNormalWingModeCount = 7u;
	inline constexpr uint8_t kBreakdownWingModeCount = 2u;
	inline constexpr uint8_t kTotalWingModeCount = 9u;

	constexpr bool IsBreakdownWingMode(WingMode mode) noexcept {
		return static_cast<uint8_t>(mode) >= kNormalWingModeCount;
	}

	inline constexpr const char* WingModeName(WingMode mode) noexcept {
		switch (mode) {
		case WingMode::SpectrumBars:          return "BARS";
		case WingMode::MetaballBlobs:         return "BLOBS";
		case WingMode::PlasmaClouds:          return "PLASMA";
		case WingMode::AudioFractals:         return "FRACTAL";
		case WingMode::HypnoticVortex:        return "VORTEX";
		case WingMode::HarmonicInterference:  return "MOIRE";
		case WingMode::AuroraRibbons:         return "AURORA";
		case WingMode::SupernovaKaleidoscope: return "SUPERNOVA";
		case WingMode::HyperStormGrid:        return "HYPERSTORM";
		default:                              return "BARS";
		}
	}

	WingMode SelectNextNormalWingMode(WingMode current, uint32_t& rngState) noexcept;
	WingMode SelectBreakdownWingMode(WingMode lastBreakdownMode, uint32_t& rngState) noexcept;

	// Zero-allocation (after construction) quarter-resolution procedural wing visualizer
	// rendering 7 normal + 2 breakdown-exclusive mirrored audio-reactive modes with ~0.8s wipes.
	class WingVisualizer {
	public:
		static constexpr int kBlockSize = 4;
		static constexpr float kTransitionDuration = 0.80f;
		static constexpr size_t kMaxRipples = 16;
		static constexpr size_t kMaxEdgeParticles = 256;

		struct EdgeParticle {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float vy = 0.0f;
			float age = 0.0f;
			float lifetime = 0.65f;
			uint8_t r = 255u;
			uint8_t g = 255u;
			uint8_t b = 255u;
			uint8_t size = 1u;
			bool active = false;
		};

		struct VisualizerRipple {
			float normX = 0.5f;
			float normY = 0.5f;
			float radius = 0.0f;
			float maxRadius = 0.45f;
			float strength = 1.0f;
			float age = 0.0f;
			float duration = 0.85f;
			uint32_t colorRgb = 0xFFFFFFFFu;
			bool active = false;
		};

		WingVisualizer(int screenWidth, int screenHeight, const LaneRect& initialLane);

		void Reset() noexcept;
		void Update(float dt, const audio::AudioTelemetry& telemetry) noexcept;

		void SetBreakdownVisualState(uint8_t phase, float progress) noexcept;
		void SetMergeTarget(float target01) noexcept { targetMergeAmount01_ = std::clamp(target01, 0.0f, 1.0f); }
		void SetMergeAmountImmediate(float amount01) noexcept {
			mergeAmount01_ = targetMergeAmount01_ = std::clamp(amount01, 0.0f, 1.0f);
		}
		float MergeAmount() const noexcept { return mergeAmount01_; }
		void SetOrganicEdgeMode(bool enabled) noexcept;
		bool IsOrganicEdgeEnabled() const noexcept { return organicEdgeEnabled_; }
		void SetEncroachmentTarget(float target01) noexcept {
			targetEncroachment01_ = std::clamp(target01, 0.0f, 1.0f);
		}
		void SetEncroachmentImmediate(float amount01) noexcept {
			encroachment01_ = targetEncroachment01_ = std::clamp(amount01, 0.0f, 1.0f);
		}
		float Encroachment() const noexcept { return encroachment01_; }
		void SetCorridorLumCapTarget(float lum01) noexcept {
			targetCorridorLumCap_ = std::clamp(lum01, 0.15f, 1.0f);
		}
		float CorridorLumCap() const noexcept { return corridorLumCap_; }
		size_t ActiveEdgeParticleCount() const noexcept;
		void SetShipInteraction(bool active,
								float normX,
								float normY,
								float velX,
								float velY,
								float glowIntensity) noexcept;
		void TriggerVisualizerRipple(float normX,
									   float normY,
									   float strength,
									   uint32_t colorRgb) noexcept;
		size_t ActiveRippleCount() const noexcept;
		void TriggerTransition(WingMode nextMode) noexcept;
		void TriggerNextNormalMode() noexcept;
		void TriggerBreakdownMode() noexcept;
		void ExitBreakdownToNormalMode() noexcept;
		void TriggerNextMode() noexcept { TriggerNextNormalMode(); }
		void CycleMode() noexcept;

		WingMode CurrentMode() const noexcept { return currentMode_; }
		bool IsTransitioning() const noexcept { return transitioning_; }

		void Render(Framebuffer& fb,
					const LaneRect& lane,
					const ColorPalette& pal,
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

		struct ShipWakePoint {
			float normX = 0.5f;
			float normY = 0.5f;
			float velX = 0.0f;
			float velY = 0.0f;
			float age = 0.0f;
			bool active = false;
		};

		void RenderModeToBuffer(WingMode mode,
								std::vector<RgbaPixel>& outBuf,
								int qW,
								int qH,
								const ColorPalette& pal,
								const audio::AudioTelemetry& telemetry,
								float wingWaveTimer,
								uint32_t wingWaveColor) const noexcept;

		void RenderSpectrumBars(std::vector<RgbaPixel>& outBuf,
								int qW,
								int qH,
								const ColorPalette& pal,
								const audio::AudioTelemetry& telemetry,
								float wingWaveTimer,
								uint32_t wingWaveColor) const noexcept;

		void RenderMetaballs(std::vector<RgbaPixel>& outBuf,
							 int qW,
							 int qH,
							 const ColorPalette& pal,
							 const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderPlasma(std::vector<RgbaPixel>& outBuf,
						  int qW,
						  int qH,
						  const ColorPalette& pal,
						  const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderFractals(std::vector<RgbaPixel>& outBuf,
							int qW,
							int qH,
							const ColorPalette& pal,
							const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderHypnoticVortex(std::vector<RgbaPixel>& outBuf,
								  int qW,
								  int qH,
								  const ColorPalette& pal,
								  const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderHarmonicInterference(std::vector<RgbaPixel>& outBuf,
										int qW,
										int qH,
										const ColorPalette& pal,
										const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderAuroraRibbons(std::vector<RgbaPixel>& outBuf,
								 int qW,
								 int qH,
								 const ColorPalette& pal,
								 const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderSupernovaKaleidoscope(std::vector<RgbaPixel>& outBuf,
										 int qW,
										 int qH,
										 const ColorPalette& pal,
										 const audio::AudioTelemetry& telemetry) const noexcept;

		void RenderHyperStormGrid(std::vector<RgbaPixel>& outBuf,
								  int qW,
								  int qH,
								  const ColorPalette& pal,
								  const audio::AudioTelemetry& telemetry) const noexcept;

		float EvaluateOrganicEdgeOffset(int qy, bool rightSide) const noexcept;
		void RenderOrganicWingsPass(Framebuffer& fb,
									const LaneRect& lane,
									const ColorPalette& effectivePal,
									int qHalfW,
									int qFullH,
									float wingWaveTimer) const noexcept;

		int screenWidth_ = 1280;
		int screenHeight_ = 720;
		LaneRect lane_{};
		int qMaxW_ = 128;
		int qMaxH_ = 180;
		mutable std::vector<RgbaPixel> primaryBuf_{};
		mutable std::vector<RgbaPixel> prevBuf_{};
		std::vector<float> edgePhaseTable_{};
		std::vector<uint8_t> edgeNoiseTable_{};

		WingMode currentMode_ = WingMode::SpectrumBars;
		WingMode prevMode_ = WingMode::SpectrumBars;
		WingMode lastNormalMode_ = WingMode::SpectrumBars;
		WingMode lastBreakdownMode_ = WingMode::HyperStormGrid;
		uint8_t prevBreakdownPhase_ = 0u;
		uint32_t rngState_ = 0x7A39C5D1u;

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
		float mergeAmount01_ = 0.0f;
		float targetMergeAmount01_ = 0.0f;

		std::array<float, 32> peakHold_{};
		std::array<float, 32> peakHoldTimers_{};

		std::array<VisualizerRipple, kMaxRipples> ripples_{};
		std::array<ShipWakePoint, 8> shipWake_{};
		size_t shipWakeWritePos_ = 0u;
		float shipWakeAccum_ = 0.0f;
		bool shipActive_ = false;
		float shipNormX_ = 0.5f;
		float shipNormY_ = 0.5f;
		float shipVelX_ = 0.0f;
		float shipVelY_ = 0.0f;
		float shipGlow_ = 0.0f;

		bool organicEdgeEnabled_ = false;
		float encroachment01_ = 0.12f;
		float targetEncroachment01_ = 0.12f;
		float corridorLumCap_ = 0.36f;
		float targetCorridorLumCap_ = 0.36f;
		float edgeParticleSpawnAccum_ = 0.0f;
		uint32_t edgeColorSeed_ = 0x3C6EF372u;
		std::array<EdgeParticle, kMaxEdgeParticles> edgeParticles_{};
	};

} // namespace game
