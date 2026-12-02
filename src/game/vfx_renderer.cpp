#include "game/vfx_renderer.h"

#include "math/math_utils.h"
#include "math/projection.h"
#include "math/transform.h"
#include "renderer/draw.h"
#include "renderer/rasterizer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		enum OutCode : uint8_t {
			kInside = 0,
			kLeft = 1 << 0,
			kRight = 1 << 1,
			kBottom = 1 << 2,
			kTop = 1 << 3
		};

		uint8_t ComputeOutCode(float x, float y, float maxX, float maxY) noexcept {
			uint8_t code = kInside;
			if (x < 0.0f) {
				code |= kLeft;
			} else if (x > maxX) {
				code |= kRight;
			}
			if (y < 0.0f) {
				code |= kTop;
			} else if (y > maxY) {
				code |= kBottom;
			}
			return code;
		}

		bool ClipLineToBounds(float& x0, float& y0, float& x1, float& y1, int width, int height) noexcept {
			if (width <= 0 || height <= 0) {
				return false;
			}
			const float maxX = static_cast<float>(width - 1);
			const float maxY = static_cast<float>(height - 1);

			uint8_t code0 = ComputeOutCode(x0, y0, maxX, maxY);
			uint8_t code1 = ComputeOutCode(x1, y1, maxX, maxY);

			for (int iter = 0; iter < 8; ++iter) {
				if ((code0 | code1) == 0u) {
					return true;
				}
				if ((code0 & code1) != 0u) {
					return false;
				}

				const uint8_t codeOut = (code0 != 0u) ? code0 : code1;
				float x = 0.0f;
				float y = 0.0f;
				const float dx = x1 - x0;
				const float dy = y1 - y0;

				if ((codeOut & kBottom) != 0u) {
					x = (std::abs(dy) > 1e-6f) ? (x0 + dx * (maxY - y0) / dy) : x0;
					y = maxY;
				} else if ((codeOut & kTop) != 0u) {
					x = (std::abs(dy) > 1e-6f) ? (x0 + dx * (0.0f - y0) / dy) : x0;
					y = 0.0f;
				} else if ((codeOut & kRight) != 0u) {
					y = (std::abs(dx) > 1e-6f) ? (y0 + dy * (maxX - x0) / dx) : y0;
					x = maxX;
				} else {
					y = (std::abs(dx) > 1e-6f) ? (y0 + dy * (0.0f - x0) / dx) : y0;
					x = 0.0f;
				}

				if (codeOut == code0) {
					x0 = x;
					y0 = y;
					code0 = ComputeOutCode(x0, y0, maxX, maxY);
				} else {
					x1 = x;
					y1 = y;
					code1 = ComputeOutCode(x1, y1, maxX, maxY);
				}
			}

			return false;
		}

		void DrawLineAdditive(Framebuffer& fb, int x0, int y0, int x1, int y1, uint32_t color) noexcept {
			const uint8_t r = static_cast<uint8_t>((color >> 24) & 0xFFu);
			const uint8_t g = static_cast<uint8_t>((color >> 16) & 0xFFu);
			const uint8_t b = static_cast<uint8_t>((color >> 8) & 0xFFu);

			int dx = std::abs(x1 - x0);
			int dy = std::abs(y1 - y0);
			int sx = (x0 < x1) ? 1 : -1;
			int sy = (y0 < y1) ? 1 : -1;
			int err = dx - dy;

			while (true) {
				BlendPixelAdditive(fb, x0, y0, r, g, b);
				if (x0 == x1 && y0 == y1) {
					break;
				}
				const int e2 = 2 * err;
				if (e2 > -dy) {
					err -= dy;
					x0 += sx;
				}
				if (e2 < dx) {
					err += dx;
					y0 += sy;
				}
			}
		}

		WireMesh CreateDiamondWire() {
			WireMesh m;
			m.vertices = {
				{ 0.0f,  0.42f,  0.0f },
				{ 0.34f, 0.0f,   0.0f },
				{ 0.0f, -0.42f,  0.0f },
				{ -0.34f, 0.0f,  0.0f },
				{ 0.0f,  0.0f,   0.34f },
				{ 0.0f,  0.0f,  -0.34f }
			};
			m.edges = {
				{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
				{ 4, 0 }, { 4, 1 }, { 4, 2 }, { 4, 3 },
				{ 5, 0 }, { 5, 1 }, { 5, 2 }, { 5, 3 }
			};
			return m;
		}

		WireMesh CreateOctahedronWire() {
			WireMesh m;
			m.vertices = {
				{ 0.0f,  0.0f,  0.65f },
				{ 0.0f,  0.0f, -0.65f },
				{ 0.65f, 0.0f,  0.0f },
				{ 0.0f,  0.65f, 0.0f },
				{ -0.65f, 0.0f, 0.0f },
				{ 0.0f, -0.65f, 0.0f }
			};
			m.edges = {
				{ 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 },
				{ 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 },
				{ 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 2 }
			};
			return m;
		}

		WireMesh CreatePylonWire() {
			WireMesh m;
			m.vertices = {
				{ -0.24f, -0.32f,  0.32f },
				{  0.24f, -0.32f,  0.32f },
				{  0.24f,  0.32f,  0.32f },
				{ -0.24f,  0.32f,  0.32f },
				{ -0.24f, -0.32f, -0.32f },
				{  0.24f, -0.32f, -0.32f },
				{  0.24f,  0.32f, -0.32f },
				{ -0.24f,  0.32f, -0.32f }
			};
			m.edges = {
				{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
				{ 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 },
				{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
			};
			return m;
		}

		WireMesh CreateShardWire() {
			WireMesh m;
			// Sharp spiky tetra-bipyramid hazard
			m.vertices = {
				{  0.0f,   0.58f,  0.0f },
				{  0.48f, -0.36f,  0.28f },
				{ -0.48f, -0.36f,  0.28f },
				{  0.0f,  -0.36f, -0.48f },
				{  0.0f,  -0.68f,  0.0f }
			};
			m.edges = {
				{ 0, 1 }, { 0, 2 }, { 0, 3 },
				{ 1, 2 }, { 2, 3 }, { 3, 1 },
				{ 4, 1 }, { 4, 2 }, { 4, 3 }
			};
			return m;
		}

		WireMesh CreateBoltWire() {
			WireMesh m;
			m.vertices = {
				{  0.0f,  0.42f, 0.0f },
				{  0.10f, 0.0f,  0.0f },
				{  0.0f, -0.32f, 0.0f },
				{ -0.10f, 0.0f,  0.0f }
			};
			m.edges = {
				{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 0, 2 }
			};
			return m;
		}

		WireMesh CreatePlayerWire() {
			WireMesh m;
			m.vertices = {
				{  0.0f,   1.15f,  0.0f },
				{  0.0f,  -0.35f,  0.42f },
				{  0.85f, -0.75f, -0.05f },
				{ -0.85f, -0.75f, -0.05f },
				{  0.0f,  -0.82f,  0.05f }
			};
			m.edges = {
				{ 0, 2 }, { 2, 4 }, { 4, 3 }, { 3, 0 },
				{ 0, 1 }, { 1, 2 }, { 1, 3 }, { 1, 4 }
			};
			return m;
		}

	} // namespace

	uint32_t PackRgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) noexcept {
		return (static_cast<uint32_t>(r) << 24) |
			   (static_cast<uint32_t>(g) << 16) |
			   (static_cast<uint32_t>(b) << 8) |
			   static_cast<uint32_t>(a);
	}

	uint32_t LerpColor(uint32_t c0, uint32_t c1, float t) noexcept {
		const float k = std::clamp(t, 0.0f, 1.0f);
		const auto lerpChan = [k](uint8_t a, uint8_t b) -> uint8_t {
			return static_cast<uint8_t>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * k);
		};
		const uint8_t r = lerpChan(static_cast<uint8_t>((c0 >> 24) & 0xFFu), static_cast<uint8_t>((c1 >> 24) & 0xFFu));
		const uint8_t g = lerpChan(static_cast<uint8_t>((c0 >> 16) & 0xFFu), static_cast<uint8_t>((c1 >> 16) & 0xFFu));
		const uint8_t b = lerpChan(static_cast<uint8_t>((c0 >> 8) & 0xFFu), static_cast<uint8_t>((c1 >> 8) & 0xFFu));
		return PackRgba(r, g, b, 255u);
	}

	uint32_t ScaleColor(uint32_t c, float factor) noexcept {
		const float k = std::max(0.0f, factor);
		const auto scaleChan = [k](uint8_t ch) -> uint8_t {
			return static_cast<uint8_t>(std::min(255.0f, static_cast<float>(ch) * k));
		};
		const uint8_t r = scaleChan(static_cast<uint8_t>((c >> 24) & 0xFFu));
		const uint8_t g = scaleChan(static_cast<uint8_t>((c >> 16) & 0xFFu));
		const uint8_t b = scaleChan(static_cast<uint8_t>((c >> 8) & 0xFFu));
		return PackRgba(r, g, b, 255u);
	}

	void BlendPixelAdditive(Framebuffer& fb, int x, int y, uint8_t r, uint8_t g, uint8_t b) noexcept {
		const int w = fb.Width();
		const int h = fb.Height();
		if (x < 0 || x >= w || y < 0 || y >= h) {
			return;
		}
		const uint32_t dst = fb.Data()[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
		const uint32_t sr = ((dst >> 24) & 0xFFu) + static_cast<uint32_t>(r);
		const uint32_t sg = ((dst >> 16) & 0xFFu) + static_cast<uint32_t>(g);
		const uint32_t sb = ((dst >> 8) & 0xFFu) + static_cast<uint32_t>(b);
		const uint8_t outR = static_cast<uint8_t>(sr > 255u ? 255u : sr);
		const uint8_t outG = static_cast<uint8_t>(sg > 255u ? 255u : sg);
		const uint8_t outB = static_cast<uint8_t>(sb > 255u ? 255u : sb);
		fb.DrawPixel(x, y, PackRgba(outR, outG, outB, 255u));
	}

	void DrawLineClipped(Framebuffer& fb, float x0, float y0, float x1, float y1, uint32_t color, bool additive) noexcept {
		if (!ClipLineToBounds(x0, y0, x1, y1, fb.Width(), fb.Height())) {
			return;
		}
		const int ix0 = static_cast<int>(std::lround(x0));
		const int iy0 = static_cast<int>(std::lround(y0));
		const int ix1 = static_cast<int>(std::lround(x1));
		const int iy1 = static_cast<int>(std::lround(y1));
		if (additive) {
			DrawLineAdditive(fb, ix0, iy0, ix1, iy1, color);
		} else {
			gfx::DrawLine(fb, ix0, iy0, ix1, iy1, color);
		}
	}

	void DrawCircle2D(Framebuffer& fb, float cx, float cy, float radius, int segments, uint32_t color, bool additive) noexcept {
		if (segments < 3 || radius <= 0.5f) {
			return;
		}
		const float step = kTwoPi / static_cast<float>(segments);
		float prevX = cx + radius;
		float prevY = cy;
		for (int i = 1; i <= segments; ++i) {
			const float angle = step * static_cast<float>(i);
			const float nextX = cx + std::cos(angle) * radius;
			const float nextY = cy + std::sin(angle) * radius;
			DrawLineClipped(fb, prevX, prevY, nextX, nextY, color, additive);
			prevX = nextX;
			prevY = nextY;
		}
	}

	void DrawDiamond2D(Framebuffer& fb, int cx, int cy, int radius, uint32_t color, bool additive) noexcept {
		const float fx = static_cast<float>(cx);
		const float fy = static_cast<float>(cy);
		const float r = static_cast<float>(radius);
		DrawLineClipped(fb, fx, fy - r, fx + r, fy, color, additive);
		DrawLineClipped(fb, fx + r, fy, fx, fy + r, color, additive);
		DrawLineClipped(fb, fx, fy + r, fx - r, fy, color, additive);
		DrawLineClipped(fb, fx - r, fy, fx, fy - r, color, additive);
	}

	void FillRect2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept {
		if (w <= 0 || h <= 0) {
			return;
		}
		const int x0 = std::max(0, x);
		const int y0 = std::max(0, y);
		const int x1 = std::min(fb.Width(), x + w);
		const int y1 = std::min(fb.Height(), y + h);
		for (int py = y0; py < y1; ++py) {
			for (int px = x0; px < x1; ++px) {
				fb.DrawPixel(px, py, color);
			}
		}
	}

	void DrawRectOutline2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept {
		if (w <= 1 || h <= 1) {
			return;
		}
		const float x0 = static_cast<float>(x);
		const float y0 = static_cast<float>(y);
		const float x1 = static_cast<float>(x + w - 1);
		const float y1 = static_cast<float>(y + h - 1);
		DrawLineClipped(fb, x0, y0, x1, y0, color, false);
		DrawLineClipped(fb, x1, y0, x1, y1, color, false);
		DrawLineClipped(fb, x1, y1, x0, y1, color, false);
		DrawLineClipped(fb, x0, y1, x0, y0, color, false);
	}

	void DecayFramebuffer(Framebuffer& fb, float decayFactor) noexcept {
		const int width = fb.Width();
		const int height = fb.Height();
		const uint32_t* pixels = fb.Data();
		const uint32_t scale256 = static_cast<uint32_t>(std::clamp(decayFactor, 0.0f, 1.0f) * 256.0f);

		for (int y = 0; y < height; ++y) {
			const size_t rowOffset = static_cast<size_t>(y) * static_cast<size_t>(width);
			for (int x = 0; x < width; ++x) {
				const uint32_t c = pixels[rowOffset + static_cast<size_t>(x)];
				// Fast skip for pure background pixels
				if ((c & 0xFFFFFF00u) == 0u) {
					continue;
				}
				const uint32_t r = (((c >> 24) & 0xFFu) * scale256) >> 8;
				const uint32_t g = (((c >> 16) & 0xFFu) * scale256) >> 8;
				const uint32_t b = (((c >> 8) & 0xFFu) * scale256) >> 8;
				const uint32_t decayed = (r << 24) | (g << 16) | (b << 8) | 0x000000FFu;
				fb.DrawPixel(x, y, decayed);
			}
		}
	}

	void ParticlePool::Clear() noexcept {
		activeCount_ = 0;
	}

	float ParticlePool::NextRand01() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = x;
		return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	void ParticlePool::Spawn(float x,
							 float y,
							 float vx,
							 float vy,
							 float drag,
							 float lifetime,
							 uint8_t r,
							 uint8_t g,
							 uint8_t b,
							 uint8_t size) noexcept {
		if (activeCount_ >= kMaxParticles) {
			return;
		}
		Particle& p = particles_[activeCount_++];
		p.x = x;
		p.y = y;
		p.vx = vx;
		p.vy = vy;
		p.drag = drag;
		p.age = 0.0f;
		p.lifetime = std::max(0.02f, lifetime);
		p.r = r;
		p.g = g;
		p.b = b;
		p.size = (size >= 2u) ? 2u : 1u;
	}

	void ParticlePool::SpawnBurst(float x,
								  float y,
								  int count,
								  float minSpeed,
								  float maxSpeed,
								  float lifetime,
								  uint32_t color,
								  uint8_t size,
								  float drag) noexcept {
		const uint8_t r = static_cast<uint8_t>((color >> 24) & 0xFFu);
		const uint8_t g = static_cast<uint8_t>((color >> 16) & 0xFFu);
		const uint8_t b = static_cast<uint8_t>((color >> 8) & 0xFFu);

		for (int i = 0; i < count; ++i) {
			if (activeCount_ >= kMaxParticles) {
				break;
			}
			const float angle = NextRand01() * kTwoPi;
			const float speed = minSpeed + NextRand01() * (maxSpeed - minSpeed);
			const float lifeVar = lifetime * (0.65f + 0.7f * NextRand01());
			const uint8_t sz = (size >= 2u && NextRand01() > 0.35f) ? 2u : 1u;
			Spawn(x, y, std::cos(angle) * speed, std::sin(angle) * speed, drag, lifeVar, r, g, b, sz);
		}
	}

	void ParticlePool::SpawnDirectional(float x,
										float y,
										float dirX,
										float dirY,
										float spreadRad,
										int count,
										float minSpeed,
										float maxSpeed,
										float lifetime,
										uint32_t color,
										uint8_t size,
										float drag) noexcept {
		const uint8_t r = static_cast<uint8_t>((color >> 24) & 0xFFu);
		const uint8_t g = static_cast<uint8_t>((color >> 16) & 0xFFu);
		const uint8_t b = static_cast<uint8_t>((color >> 8) & 0xFFu);
		const float baseAngle = std::atan2(dirY, dirX);

		for (int i = 0; i < count; ++i) {
			if (activeCount_ >= kMaxParticles) {
				break;
			}
			const float offset = (NextRand01() - 0.5f) * 2.0f * spreadRad;
			const float angle = baseAngle + offset;
			const float speed = minSpeed + NextRand01() * (maxSpeed - minSpeed);
			const float lifeVar = lifetime * (0.7f + 0.6f * NextRand01());
			Spawn(x, y, std::cos(angle) * speed, std::sin(angle) * speed, drag, lifeVar, r, g, b, size);
		}
	}

	void ParticlePool::Update(float dt) noexcept {
		size_t i = 0;
		while (i < activeCount_) {
			Particle& p = particles_[i];
			p.age += dt;
			if (p.age >= p.lifetime) {
				particles_[i] = particles_[--activeCount_];
				continue;
			}
			const float damp = std::exp(-p.drag * dt);
			p.vx *= damp;
			p.vy *= damp;
			p.x += p.vx * dt;
			p.y += p.vy * dt;
			++i;
		}
	}

	void ParticlePool::Render(Framebuffer& fb, const ArenaCamera& camera) const noexcept {
		for (size_t i = 0; i < activeCount_; ++i) {
			const Particle& p = particles_[i];
			math::Vec3f screen{};
			if (!camera.WorldToScreen(math::Vec3f{ p.x, p.y, 0.0f }, screen)) {
				continue;
			}
			const float t = 1.0f - (p.age / p.lifetime);
			const float fade = t * t;
			const uint8_t r = static_cast<uint8_t>(static_cast<float>(p.r) * fade);
			const uint8_t g = static_cast<uint8_t>(static_cast<float>(p.g) * fade);
			const uint8_t b = static_cast<uint8_t>(static_cast<float>(p.b) * fade);

			const int sx = static_cast<int>(screen.x);
			const int sy = static_cast<int>(screen.y);
			BlendPixelAdditive(fb, sx, sy, r, g, b);
			if (p.size >= 2u) {
				BlendPixelAdditive(fb, sx + 1, sy, r, g, b);
				BlendPixelAdditive(fb, sx, sy + 1, r, g, b);
				BlendPixelAdditive(fb, sx + 1, sy + 1, r, g, b);
			}
		}
	}

	ArenaCamera::ArenaCamera(int screenWidth, int screenHeight) noexcept
		: screenWidth_(screenWidth),
		  screenHeight_(screenHeight),
		  aspect_(static_cast<float>(std::max(1, screenWidth)) / static_cast<float>(std::max(1, screenHeight))) {
		UpdateMatrices();
	}

	void ArenaCamera::SetShake(float offsetX, float offsetY) noexcept {
		shakeX_ = offsetX;
		shakeY_ = offsetY;
		UpdateMatrices();
	}

	void ArenaCamera::UpdateMatrices() noexcept {
		position_ = math::Vec3f{ shakeX_, shakeY_, 20.0f };
		const math::Vec3f target{ shakeX_, shakeY_, 0.0f };
		const math::Vec3f up{ 0.0f, 1.0f, 0.0f };
		constexpr float kFovRad = 48.0f * kPi / 180.0f;

		view_ = math::LookAt(position_, target, up);
		projection_ = math::Perspective(kFovRad, aspect_, 0.5f, 60.0f);
		viewProj_ = mul(projection_, view_);
	}

	bool ArenaCamera::WorldToScreen(const math::Vec3f& worldPos, math::Vec3f& outScreen) const noexcept {
		const math::Vec4f clip = mul(viewProj_, math::Vec4f{ worldPos.x, worldPos.y, worldPos.z, 1.0f });
		if (clip.w <= 1e-4f) {
			return false;
		}
		const float invW = 1.0f / clip.w;
		const math::Vec3f ndc{ clip.x * invW, clip.y * invW, clip.z * invW };
		outScreen = math::NDCToScreen(ndc, screenWidth_, screenHeight_);
		return true;
	}

	VfxRenderer::VfxRenderer(int screenWidth, int screenHeight)
		: camera_(screenWidth, screenHeight),
		  diamondWire_(CreateDiamondWire()),
		  octahedronWire_(CreateOctahedronWire()),
		  pylonWire_(CreatePylonWire()),
		  shardWire_(CreateShardWire()),
		  boltWire_(CreateBoltWire()),
		  playerWire_(CreatePlayerWire()),
		  playerSolidMesh_(CreatePlayerCraftMesh()),
		  coreCubeMesh_(CreateCube()),
		  coreOctahedronMesh_(CreateOctahedronMesh()) {
		// Initialize deterministic downward-drifting tempo speed streaks across the arena
		uint32_t seed = 0x13579BDFu;
		auto nextRand = [&seed]() -> float {
			seed ^= seed << 13;
			seed ^= seed >> 17;
			seed ^= seed << 5;
			return static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
		};

		for (SpeedStreak& s : streaks_) {
			s.x = (nextRand() * 2.0f - 1.0f) * kArenaHalfW;
			s.y = (nextRand() * 2.0f - 1.0f) * kArenaHalfH;
			s.length = 0.35f + nextRand() * 0.85f;
			s.speedMul = 0.75f + nextRand() * 0.75f;
			s.brightness = static_cast<uint8_t>(26 + static_cast<int>(nextRand() * 34.0f));
		}
	}

	void VfxRenderer::BeginFrame(Framebuffer& fb, Depthbuffer& db, float decayFactor) noexcept {
		DecayFramebuffer(fb, decayFactor);
		db.Clear(1.0f);
	}

	void VfxRenderer::UpdateBackdrop(float dt, double bpm) noexcept {
		const float baseSpeed = 4.6f * static_cast<float>(std::clamp(bpm, 40.0, 240.0) / 128.0);
		for (SpeedStreak& s : streaks_) {
			s.y -= baseSpeed * s.speedMul * dt;
			if (s.y < -kArenaHalfH - s.length) {
				s.y = kArenaHalfH + s.length;
			}
		}
	}

	void VfxRenderer::RenderBackdrop(Framebuffer& fb,
									 const audio::AudioTelemetry& telemetry,
									 float damageFlash,
									 float beatDashFlash) const noexcept {
		// 1. Subtle downward-drifting tempo speed-streaks
		for (const SpeedStreak& s : streaks_) {
			math::Vec3f p0{};
			math::Vec3f p1{};
			if (camera_.WorldToScreen(math::Vec3f{ s.x, s.y, -0.3f }, p0) &&
				camera_.WorldToScreen(math::Vec3f{ s.x, s.y - s.length, -0.3f }, p1)) {
				const uint8_t b = s.brightness;
				const uint32_t col = PackRgba(static_cast<uint8_t>(b / 3u), static_cast<uint8_t>(b / 2u), b, 255u);
				DrawLineClipped(fb, p0.x, p0.y, p1.x, p1.y, col, true);
			}
		}

		// 2. Centered radial oscilloscope ring warped by 256 waveform samples + bassEnergy
		math::Vec3f centerScreen{};
		if (camera_.WorldToScreen(math::Vec3f{ 0.0f, 0.0f, -0.4f }, centerScreen)) {
			const float beatDecay = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 3.0f);
			const float baseRadius = 118.0f + telemetry.bassEnergy * 42.0f + beatDecay * 14.0f;
			const float warpAmp = 24.0f + telemetry.rmsEnergy * 38.0f;
			const uint32_t ringColor = LerpColor(0x164460FFu, 0x2E84A8FFu, std::clamp(telemetry.bassEnergy + beatDecay * 0.35f, 0.0f, 1.0f));

			constexpr int kRingSamples = 256;
			const float angleStep = kTwoPi / static_cast<float>(kRingSamples);
			const float r0 = baseRadius + telemetry.waveform[0] * warpAmp;
			float prevX = centerScreen.x + r0;
			float prevY = centerScreen.y;

			for (int i = 1; i <= kRingSamples; ++i) {
				const size_t idx = static_cast<size_t>(i & 255);
				const float r = baseRadius + telemetry.waveform[idx] * warpAmp;
				const float theta = angleStep * static_cast<float>(i);
				const float nextX = centerScreen.x + std::cos(theta) * r;
				const float nextY = centerScreen.y + std::sin(theta) * r;
				DrawLineClipped(fb, prevX, prevY, nextX, nextY, ringColor, true);
				prevX = nextX;
				prevY = nextY;
			}
		}

		// 3. Thin perimeter arena border pulsing gently on quarter notes & flashing on damage/dash
		const float quarterPulse = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 4.0f);
		uint32_t borderCol = LerpColor(0x1E3A5CFFu, 0x4CA8E0FFu, quarterPulse * 0.7f);
		if (beatDashFlash > 0.0f) {
			borderCol = LerpColor(borderCol, 0xA8FFFFFFu, std::clamp(beatDashFlash, 0.0f, 1.0f));
		}
		if (damageFlash > 0.0f) {
			borderCol = LerpColor(borderCol, 0xFF2E5EFFu, std::clamp(damageFlash, 0.0f, 1.0f));
		}

		math::Vec3f tl{};
		math::Vec3f tr{};
		math::Vec3f br{};
		math::Vec3f bl{};
		if (camera_.WorldToScreen(math::Vec3f{ -kArenaHalfW,  kArenaHalfH, 0.0f }, tl) &&
			camera_.WorldToScreen(math::Vec3f{  kArenaHalfW,  kArenaHalfH, 0.0f }, tr) &&
			camera_.WorldToScreen(math::Vec3f{  kArenaHalfW, -kArenaHalfH, 0.0f }, br) &&
			camera_.WorldToScreen(math::Vec3f{ -kArenaHalfW, -kArenaHalfH, 0.0f }, bl)) {
			DrawLineClipped(fb, tl.x, tl.y, tr.x, tr.y, borderCol, true);
			DrawLineClipped(fb, tr.x, tr.y, br.x, br.y, borderCol, true);
			DrawLineClipped(fb, br.x, br.y, bl.x, bl.y, borderCol, true);
			DrawLineClipped(fb, bl.x, bl.y, tl.x, tl.y, borderCol, true);
		}
	}

	void VfxRenderer::DrawWireframe(Framebuffer& fb,
									const WireMesh& mesh,
									const math::Mat4f& model,
									uint32_t color,
									bool additive) const noexcept {
		constexpr size_t kMaxVerts = 64;
		if (mesh.vertices.size() > kMaxVerts) {
			return;
		}

		std::array<math::Vec3f, kMaxVerts> screenVerts{};
		std::array<bool, kMaxVerts> validVerts{};
		const math::Mat4f mvp = mul(camera_.ViewProjectionMatrix(), model);

		for (size_t i = 0; i < mesh.vertices.size(); ++i) {
			const math::Vec3f& v = mesh.vertices[i];
			const math::Vec4f clip = mul(mvp, math::Vec4f{ v.x, v.y, v.z, 1.0f });
			if (clip.w <= 1e-4f) {
				validVerts[i] = false;
				continue;
			}
			const float invW = 1.0f / clip.w;
			const math::Vec3f ndc{ clip.x * invW, clip.y * invW, clip.z * invW };
			screenVerts[i] = math::NDCToScreen(ndc, camera_.ScreenWidth(), camera_.ScreenHeight());
			validVerts[i] = true;
		}

		for (const auto& edge : mesh.edges) {
			const size_t i0 = static_cast<size_t>(edge.first);
			const size_t i1 = static_cast<size_t>(edge.second);
			if (i0 < mesh.vertices.size() && i1 < mesh.vertices.size() && validVerts[i0] && validVerts[i1]) {
				DrawLineClipped(fb,
								screenVerts[i0].x,
								screenVerts[i0].y,
								screenVerts[i1].x,
								screenVerts[i1].y,
								color,
								additive);
			}
		}
	}

	void VfxRenderer::DrawSolidMesh(Framebuffer& fb,
									Depthbuffer& db,
									const Mesh& mesh,
									const math::Mat4f& model,
									const Material& material,
									const PointLight& light) const noexcept {
		gfx::RenderMesh(fb,
						db,
						mesh,
						model,
						camera_.ViewMatrix(),
						camera_.ProjectionMatrix(),
						camera_.Position(),
						material,
						light);
	}

} // namespace game
