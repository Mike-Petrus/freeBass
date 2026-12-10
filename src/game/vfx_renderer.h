#pragma once

#include "audio_engine/telemetry.h"
#include "game/color_palette.h"
#include "game/game_meshes.h"
#include "game/wing_visualizer.h"
#include "math/math_types.h"
#include "renderer/depthbuffer.h"
#include "renderer/framebuffer.h"
#include "scene/light.h"
#include "scene/material.h"
#include "scene/mesh.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace game {

	// 3:4 width-to-height vertical corridor in world units (6.15 / 8.20 = 0.75).
	inline constexpr float kArenaHalfH = 8.2f;
	inline constexpr float kArenaHalfW = 6.15f;

	// Smoothly interpolates scene neon palette across intensity layers [0.0, 4.0].
	LayerPalette SampleLayerPalette(float layerFloat) noexcept;

	// Color & pixel utilities for 0xRRGGBBAA framebuffer manipulation
	uint32_t PackRgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255u) noexcept;
	uint32_t LerpColor(uint32_t c0, uint32_t c1, float t) noexcept;
	uint32_t ScaleColor(uint32_t c, float factor) noexcept;

	void BlendPixelAdditive(Framebuffer& fb, int x, int y, uint8_t r, uint8_t g, uint8_t b) noexcept;
	void DrawLineClipped(Framebuffer& fb, float x0, float y0, float x1, float y1, uint32_t color, bool additive = false) noexcept;
	void DrawLineClippedRect(Framebuffer& fb, float x0, float y0, float x1, float y1, int minX, int minY, int maxX, int maxY, uint32_t color, bool additive = true) noexcept;
	void DrawCircle2D(Framebuffer& fb, float cx, float cy, float radius, int segments, uint32_t color, bool additive = true) noexcept;
	void DrawArc2D(Framebuffer& fb, float cx, float cy, float radius, float startAngle, float endAngle, int segments, uint32_t color, bool additive = true) noexcept;
	void DrawDiamond2D(Framebuffer& fb, int cx, int cy, int radius, uint32_t color, bool additive = false) noexcept;
	void FillRect2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept;
	void FillRectAdditive2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept;
	void DrawRectOutline2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept;

	// Zero-dependency 5x7 bitmap pixel font (A-Z, 0-9, X, %, :, +, -, !, /, ., space)
	int MeasurePixelTextWidth(const char* text, int scale = 1) noexcept;
	void DrawPixelText(Framebuffer& fb, int x, int y, const char* text, int scale, uint32_t color, bool additive = false) noexcept;

	// Phosphor trail pass: multiplies all framebuffer RGB channels by decayFactor, preserving alpha.
	void DecayFramebuffer(Framebuffer& fb, float decayFactor) noexcept;

	// Fixed-capacity additive pixel particle pool (4096 particles, zero per-frame allocations).
	class ParticlePool {
	public:
		static constexpr size_t kMaxParticles = 4096;

		struct Particle {
			float x = 0.0f;
			float y = 0.0f;
			float vx = 0.0f;
			float vy = 0.0f;
			float drag = 3.0f;
			float age = 0.0f;
			float lifetime = 0.5f;
			uint8_t r = 255;
			uint8_t g = 255;
			uint8_t b = 255;
			uint8_t size = 1; // 1 or 2
		};

		void Clear() noexcept;
		void Spawn(float x, float y, float vx, float vy, float drag, float lifetime, uint8_t r, uint8_t g, uint8_t b, uint8_t size) noexcept;
		void SpawnBurst(float x, float y, int count, float minSpeed, float maxSpeed, float lifetime, uint32_t color, uint8_t size = 2, float drag = 3.2f) noexcept;
		void SpawnDirectional(float x, float y, float dirX, float dirY, float spreadRad, int count, float minSpeed, float maxSpeed, float lifetime, uint32_t color, uint8_t size = 1, float drag = 3.6f) noexcept;

		void Update(float dt) noexcept;
		void Render(Framebuffer& fb, const class ArenaCamera& camera) const noexcept;
		size_t ActiveCount() const noexcept { return activeCount_; }

	private:
		std::array<Particle, kMaxParticles> particles_{};
		size_t activeCount_ = 0;
		uint32_t rngState_ = 0x9E3779B9u;

		float NextRand01() noexcept;
	};

	// Fixed overhead perspective camera looking down onto the Z = 0 playfield.
	class ArenaCamera {
	public:
		ArenaCamera(int screenWidth, int screenHeight) noexcept;

		void SetShake(float offsetX, float offsetY) noexcept;
		void UpdateMatrices() noexcept;

		const math::Mat4f& ViewMatrix() const noexcept { return view_; }
		const math::Mat4f& ProjectionMatrix() const noexcept { return projection_; }
		const math::Mat4f& ViewProjectionMatrix() const noexcept { return viewProj_; }
		const math::Vec3f& Position() const noexcept { return position_; }

		int ScreenWidth() const noexcept { return screenWidth_; }
		int ScreenHeight() const noexcept { return screenHeight_; }

		bool WorldToScreen(const math::Vec3f& worldPos, math::Vec3f& outScreen) const noexcept;
		LaneRect ComputeLaneRect() const noexcept;

	private:
		int screenWidth_ = 1280;
		int screenHeight_ = 720;
		float aspect_ = 16.0f / 9.0f;
		float shakeX_ = 0.0f;
		float shakeY_ = 0.0f;
		math::Vec3f position_{ 0.0f, 0.0f, 20.0f };
		math::Mat4f view_{};
		math::Mat4f projection_{};
		math::Mat4f viewProj_{};
		math::Mat4f baseViewProj_{};
	};

	struct WireMesh {
		std::vector<math::Vec3f> vertices;
		std::vector<std::pair<int, int>> edges;
	};

	// Owns prebuilt 3D wireframe/solid meshes, 3:4 lane framing, FFT wing state, and particle VFX.
	class VfxRenderer {
	public:
		VfxRenderer(int screenWidth, int screenHeight);

		void BeginFrame(Framebuffer& fb, Depthbuffer& db, float decayFactor = 0.84f) noexcept;
		void UpdateBackdrop(float dt, double bpm, const audio::AudioTelemetry& telemetry) noexcept;

		void TriggerRailFlash(uint32_t color, float intensity = 0.85f) noexcept;
		void TriggerWingFlashWave(uint32_t color) noexcept;
		void SpawnShockwave(float worldX, float worldY, uint32_t color) noexcept;

		void CycleWingMode() noexcept { wings_.CycleMode(); }
		void TriggerNextWingMode() noexcept { wings_.TriggerNextNormalMode(); }
		void TriggerNextNormalWingMode() noexcept { wings_.TriggerNextNormalMode(); }
		void TriggerBreakdownWingMode() noexcept { wings_.TriggerBreakdownMode(); }
		void ExitBreakdownWingMode() noexcept { wings_.ExitBreakdownToNormalMode(); }
		void TriggerWingMode(WingMode mode) noexcept { wings_.TriggerTransition(mode); }
		WingMode CurrentWingMode() const noexcept { return wings_.CurrentMode(); }

		void CyclePalette() noexcept { paletteCtrl_.CycleNext(); }
		void SetPalette(PaletteId id) noexcept { paletteCtrl_.TransitionTo(id); }
		void TransitionToNextPalette() noexcept { paletteCtrl_.AdvanceDistinct(paletteRng_); }
		PaletteId CurrentPaletteId() const noexcept { return paletteCtrl_.TargetId(); }
		const char* CurrentPaletteName() const noexcept { return PaletteName(paletteCtrl_.TargetId()); }

		void SetStageAccentPalette(uint8_t section) noexcept;
		void SetBreakdownVisualBoost(bool active) noexcept { breakdownVisualActive_ = active; }
		void SetBreakdownState(uint8_t phase, float progress) noexcept;
		void SetVisualizerMergeTarget(float target01) noexcept { wings_.SetMergeTarget(target01); }
		void SetVisualizerMergeImmediate(float amount01) noexcept { wings_.SetMergeAmountImmediate(amount01); }
		float VisualizerMergeAmount() const noexcept { return wings_.MergeAmount(); }
		void SetOrganicWingMode(bool enabled) noexcept { wings_.SetOrganicEdgeMode(enabled); }
		bool IsOrganicWingMode() const noexcept { return wings_.IsOrganicEdgeEnabled(); }
		void SetWingEncroachmentTarget(float target01) noexcept { wings_.SetEncroachmentTarget(target01); }
		void SetWingEncroachmentImmediate(float amount01) noexcept { wings_.SetEncroachmentImmediate(amount01); }
		float WingEncroachment() const noexcept { return wings_.Encroachment(); }
		void SetWingCorridorLumCapTarget(float lum01) noexcept { wings_.SetCorridorLumCapTarget(lum01); }
		size_t ActiveWingEdgeParticleCount() const noexcept { return wings_.ActiveEdgeParticleCount(); }
		void SetVisualizerShipInteraction(bool active,
										  float normX,
										  float normY,
										  float velX,
										  float velY,
										  float glowIntensity) noexcept {
			wings_.SetShipInteraction(active, normX, normY, velX, velY, glowIntensity);
		}
		void TriggerVisualizerRipple(float normX,
									   float normY,
									   float strength,
									   uint32_t colorRgb) noexcept {
			wings_.TriggerVisualizerRipple(normX, normY, strength, colorRgb);
		}
		size_t ActiveVisualizerRippleCount() const noexcept { return wings_.ActiveRippleCount(); }
		void TriggerBreakdownDropImpact() noexcept;
		void TriggerBreakdownExhale() noexcept;

		ColorPalette CurrentColorPalette() const noexcept;
		LayerPalette CurrentPalette() const noexcept;
		LaneRect CurrentLaneRect() const noexcept { return camera_.ComputeLaneRect(); }

		void RenderBackdrop(Framebuffer& fb,
							const audio::AudioTelemetry& telemetry,
							float damageFlash,
							float beatDashFlash) const noexcept;
		void RenderBeatMetronome(Framebuffer& fb,
								 const audio::AudioTelemetry& telemetry,
								 float beatDiamondFlash,
								 float playerWorldY = -4.6f) const noexcept;

		void DrawWireframe(Framebuffer& fb,
						   const WireMesh& mesh,
						   const math::Mat4f& model,
						   uint32_t color,
						   bool additive = true) const noexcept;

		void DrawSolidMesh(Framebuffer& fb,
						   Depthbuffer& db,
						   const Mesh& mesh,
						   const math::Mat4f& model,
						   const Material& material,
						   const PointLight& light) const noexcept;

		ArenaCamera& Camera() noexcept { return camera_; }
		const ArenaCamera& Camera() const noexcept { return camera_; }
		ParticlePool& Particles() noexcept { return particles_; }
		const ParticlePool& Particles() const noexcept { return particles_; }

		const WireMesh& DiamondWire() const noexcept { return diamondWire_; }
		const WireMesh& HyperStarWire() const noexcept { return hyperStarWire_; }
		const WireMesh& OctahedronWire() const noexcept { return octahedronWire_; }
		const WireMesh& SpikedOctahedronWire() const noexcept { return spikedOctahedronWire_; }
		const WireMesh& PylonWire() const noexcept { return pylonWire_; }
		const WireMesh& ShardWire() const noexcept { return shardWire_; }
		const WireMesh& BoltWire() const noexcept { return boltWire_; }
		const WireMesh& PlayerWire() const noexcept { return playerWire_; }
		const WireMesh& ArmorPlateWire() const noexcept { return armorPlateWire_; }
		const WireMesh& SentinelWire() const noexcept { return sentinelWire_; }
		const WireMesh& DroneChevronWire() const noexcept { return droneChevronWire_; }
		const WireMesh& FlankSkimmerWire() const noexcept { return flankSkimmerWire_; }

		const Mesh& PlayerSolidMesh() const noexcept { return playerSolidMesh_; }
		const Mesh& CoreCubeMesh() const noexcept { return coreCubeMesh_; }
		const Mesh& CoreOctahedronMesh() const noexcept { return coreOctahedronMesh_; }

	private:
		struct SpeedStreak {
			float x = 0.0f;
			float y = 0.0f;
			float length = 0.6f;
			float speedMul = 1.0f;
			uint8_t brightness = 80;
		};

		struct DepthPulse {
			float progress = 0.0f;
			float duration = 0.85f;
			bool chevron = false;
			bool active = false;
		};

		struct ShockwaveRing {
			float x = 0.0f;
			float y = 0.0f;
			float age = 0.0f;
			float lifetime = 0.55f;
			uint32_t color = 0xFFFFFFFFu;
			bool active = false;
		};

		struct ConvergingRing {
			float progress = 0.0f;
			float duration = 0.65f;
			bool active = false;
		};

		ArenaCamera camera_;
		WingVisualizer wings_;
		PaletteController paletteCtrl_{};
		uint32_t paletteRng_ = 0x51A7BEEFu;
		ParticlePool particles_{};
		std::array<SpeedStreak, 36> streaks_{};
		std::array<DepthPulse, 8> depthPulses_{};
		std::array<ShockwaveRing, 12> shockwaves_{};
		std::array<ConvergingRing, 8> convergingRings_{};

		float smoothedLayer_ = 0.0f;
		float prevKickPulse_ = 0.0f;
		float prevHighEnergy_ = 0.0f;
		float prevBeatPhase_ = 0.0f;
		uint32_t pulseSpawnCount_ = 0;

		uint8_t stageSection_ = 0;
		bool breakdownVisualActive_ = false;
		uint8_t breakdownPhase_ = 0u;
		float breakdownProgress_ = 0.0f;
		float breakdownCycleTime_ = 0.0f;
		float convergingSpawnAccum_ = 0.0f;
		float dropWaveTimer_ = 0.0f;
		float exhaleWaveTimer_ = 0.0f;
		float railFlashTimer_ = 0.0f;
		uint32_t railFlashColor_ = 0xFFFFFFFFu;
		float wingWaveTimer_ = 0.0f;
		uint32_t wingWaveColor_ = 0xFF48D4FFu;

		WireMesh diamondWire_{};
		WireMesh hyperStarWire_{};
		WireMesh octahedronWire_{};
		WireMesh spikedOctahedronWire_{};
		WireMesh pylonWire_{};
		WireMesh shardWire_{};
		WireMesh boltWire_{};
		WireMesh playerWire_{};
		WireMesh armorPlateWire_{};
		WireMesh sentinelWire_{};
		WireMesh droneChevronWire_{};
		WireMesh flankSkimmerWire_{};

		Mesh playerSolidMesh_{};
		Mesh coreCubeMesh_{};
		Mesh coreOctahedronMesh_{};
	};

} // namespace game
