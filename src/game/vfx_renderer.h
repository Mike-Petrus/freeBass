#pragma once

#include "audio_engine/telemetry.h"
#include "game/game_meshes.h"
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

	inline constexpr float kArenaHalfW = 14.2f;
	inline constexpr float kArenaHalfH = 7.6f;

	// Color & pixel utilities for 0xRRGGBBAA framebuffer manipulation
	uint32_t PackRgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255u) noexcept;
	uint32_t LerpColor(uint32_t c0, uint32_t c1, float t) noexcept;
	uint32_t ScaleColor(uint32_t c, float factor) noexcept;

	void BlendPixelAdditive(Framebuffer& fb, int x, int y, uint8_t r, uint8_t g, uint8_t b) noexcept;
	void DrawLineClipped(Framebuffer& fb, float x0, float y0, float x1, float y1, uint32_t color, bool additive = false) noexcept;
	void DrawCircle2D(Framebuffer& fb, float cx, float cy, float radius, int segments, uint32_t color, bool additive = true) noexcept;
	void DrawDiamond2D(Framebuffer& fb, int cx, int cy, int radius, uint32_t color, bool additive = false) noexcept;
	void FillRect2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept;
	void DrawRectOutline2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept;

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
	};

	struct WireMesh {
		std::vector<math::Vec3f> vertices;
		std::vector<std::pair<int, int>> edges;
	};

	// Owns prebuilt 3D wireframe/solid meshes, backdrop state, and particle VFX.
	class VfxRenderer {
	public:
		VfxRenderer(int screenWidth, int screenHeight);

		void BeginFrame(Framebuffer& fb, Depthbuffer& db, float decayFactor = 0.84f) noexcept;
		void UpdateBackdrop(float dt, double bpm) noexcept;

		void RenderBackdrop(Framebuffer& fb,
							const audio::AudioTelemetry& telemetry,
							float damageFlash,
							float beatDashFlash) const noexcept;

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
		const WireMesh& OctahedronWire() const noexcept { return octahedronWire_; }
		const WireMesh& PylonWire() const noexcept { return pylonWire_; }
		const WireMesh& ShardWire() const noexcept { return shardWire_; }
		const WireMesh& BoltWire() const noexcept { return boltWire_; }
		const WireMesh& PlayerWire() const noexcept { return playerWire_; }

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

		ArenaCamera camera_;
		ParticlePool particles_{};
		std::array<SpeedStreak, 48> streaks_{};

		WireMesh diamondWire_{};
		WireMesh octahedronWire_{};
		WireMesh pylonWire_{};
		WireMesh shardWire_{};
		WireMesh boltWire_{};
		WireMesh playerWire_{};

		Mesh playerSolidMesh_{};
		Mesh coreCubeMesh_{};
		Mesh coreOctahedronMesh_{};
	};

} // namespace game
