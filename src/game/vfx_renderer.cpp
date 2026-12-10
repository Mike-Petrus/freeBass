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

		constexpr std::array<LayerPalette, 5> kLayerPalettes = { {
			// Layer 0: Deep indigo / cold steel blue
			{ 0x3A6AB4FFu, 0x1D366EFFu, 0x8AB8F4FFu, 0x040712FFu },
			// Layer 1: Dark techno cyan / slate violet
			{ 0x24CCE0FFu, 0x5C42A8FFu, 0x90F6FFFFu, 0x040914FFu },
			// Layer 2: Electric teal / ultraviolet
			{ 0x18F2BCFFu, 0x9236F4FFu, 0xA8FFE8FFu, 0x060916FFu },
			// Layer 3: Neon magenta / acid cyan
			{ 0xFF30C4FFu, 0x24F4FFFFu, 0xFFB8F2FFu, 0x0C0516FFu },
			// Layer 4: High-contrast crimson / white-hot amber overdrive
			{ 0xFF2A46FFu, 0xFFB832FFu, 0xFFF4D0FFu, 0x120508FFu }
		} };

		enum OutCode : uint8_t {
			kInside = 0,
			kLeft = 1 << 0,
			kRight = 1 << 1,
			kBottom = 1 << 2,
			kTop = 1 << 3
		};

		uint8_t ComputeOutCodeRect(float x, float y, float minX, float minY, float maxX, float maxY) noexcept {
			uint8_t code = kInside;
			if (x < minX) {
				code |= kLeft;
			} else if (x > maxX) {
				code |= kRight;
			}
			if (y < minY) {
				code |= kTop;
			} else if (y > maxY) {
				code |= kBottom;
			}
			return code;
		}

		bool ClipLineToRectBounds(float& x0,
								  float& y0,
								  float& x1,
								  float& y1,
								  float minX,
								  float minY,
								  float maxX,
								  float maxY) noexcept {
			if (maxX < minX || maxY < minY) {
				return false;
			}

			uint8_t code0 = ComputeOutCodeRect(x0, y0, minX, minY, maxX, maxY);
			uint8_t code1 = ComputeOutCodeRect(x1, y1, minX, minY, maxX, maxY);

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
					x = (std::abs(dy) > 1e-6f) ? (x0 + dx * (minY - y0) / dy) : x0;
					y = minY;
				} else if ((codeOut & kRight) != 0u) {
					y = (std::abs(dx) > 1e-6f) ? (y0 + dy * (maxX - x0) / dx) : y0;
					x = maxX;
				} else {
					y = (std::abs(dx) > 1e-6f) ? (y0 + dy * (minX - x0) / dx) : y0;
					x = minX;
				}

				if (codeOut == code0) {
					x0 = x;
					y0 = y;
					code0 = ComputeOutCodeRect(x0, y0, minX, minY, maxX, maxY);
				} else {
					x1 = x;
					y1 = y;
					code1 = ComputeOutCodeRect(x1, y1, minX, minY, maxX, maxY);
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

		WireMesh CreateHyperStarWire() {
			WireMesh m;
			// 8-point pulsing star wireframe: 16 equatorial alternating outer/inner vertices + 2 Z-apexes (18 total <= 64)
			constexpr int kPoints = 8;
			constexpr float kOuterR = 0.56f;
			constexpr float kInnerR = 0.24f;
			for (int i = 0; i < kPoints * 2; ++i) {
				const float angle = static_cast<float>(i) * (kPi / static_cast<float>(kPoints));
				const float r = ((i & 1) == 0) ? kOuterR : kInnerR;
				m.vertices.push_back(math::Vec3f{ std::cos(angle) * r, std::sin(angle) * r, 0.0f });
			}
			const int frontApex = 16;
			const int backApex = 17;
			m.vertices.push_back(math::Vec3f{ 0.0f, 0.0f, 0.26f });
			m.vertices.push_back(math::Vec3f{ 0.0f, 0.0f, -0.26f });

			for (int i = 0; i < kPoints * 2; ++i) {
				const int next = (i + 1) % (kPoints * 2);
				m.edges.push_back({ i, next });
				if ((i & 1) == 0) {
					m.edges.push_back({ frontApex, i });
					m.edges.push_back({ backApex, i });
				}
			}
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

		WireMesh CreateSpikedOctahedronWire() {
			WireMesh m;
			m.vertices = {
				{ 0.0f,  0.0f,  0.48f },  // 0..5: inner octahedron
				{ 0.0f,  0.0f, -0.48f },
				{ 0.48f, 0.0f,  0.0f },
				{ 0.0f,  0.48f, 0.0f },
				{ -0.48f, 0.0f, 0.0f },
				{ 0.0f, -0.48f, 0.0f },
				{ 0.0f,  0.0f,  0.96f },  // 6..11: 6 outward spikes
				{ 0.0f,  0.0f, -0.96f },
				{ 0.96f, 0.0f,  0.0f },
				{ 0.0f,  0.96f, 0.0f },
				{ -0.96f, 0.0f, 0.0f },
				{ 0.0f, -0.96f, 0.0f }
			};
			m.edges = {
				{ 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 },
				{ 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 },
				{ 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 2 },
				{ 0, 6 }, { 1, 7 }, { 2, 8 }, { 3, 9 }, { 4, 10 }, { 5, 11 },
				{ 8, 9 }, { 9, 10 }, { 10, 11 }, { 11, 8 }
			};
			return m;
		}

		WireMesh CreatePylonWire() {
			WireMesh m;
			m.vertices = {
				{ -0.26f, -0.36f,  0.34f },
				{  0.26f, -0.36f,  0.34f },
				{  0.26f,  0.36f,  0.34f },
				{ -0.26f,  0.36f,  0.34f },
				{ -0.26f, -0.36f, -0.34f },
				{  0.26f, -0.36f, -0.34f },
				{  0.26f,  0.36f, -0.34f },
				{ -0.26f,  0.36f, -0.34f }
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
			m.vertices = {
				{  0.0f,   0.62f,  0.0f },
				{  0.50f, -0.36f,  0.28f },
				{ -0.50f, -0.36f,  0.28f },
				{  0.0f,  -0.36f, -0.50f },
				{  0.0f,  -0.72f,  0.0f }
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

		WireMesh CreateArmorPlateWire() {
			WireMesh m;
			// Octagonal heavy crimson armor cage with raised beveled ribs
			constexpr int kSides = 8;
			for (int i = 0; i < kSides; ++i) {
				const float a = static_cast<float>(i) * (kTwoPi / static_cast<float>(kSides));
				const float c = std::cos(a);
				const float s = std::sin(a);
				m.vertices.push_back(math::Vec3f{ c * 1.15f, s * 1.15f, 0.28f });
				m.vertices.push_back(math::Vec3f{ c * 1.15f, s * 1.15f, -0.28f });
			}
			for (int i = 0; i < kSides; ++i) {
				const int next = (i + 1) % kSides;
				const int f0 = i * 2;
				const int b0 = i * 2 + 1;
				const int f1 = next * 2;
				const int b1 = next * 2 + 1;
				m.edges.push_back({ f0, f1 });
				m.edges.push_back({ b0, b1 });
				m.edges.push_back({ f0, b0 });
				if ((i & 1) == 0) {
					m.edges.push_back({ f0, b1 });
				}
			}
			return m;
		}

		WireMesh CreateSentinelWire() {
			WireMesh m;
			// Angular dual-winged crimson/orange wireframe drone
			m.vertices = {
				{  0.0f,  0.52f,  0.0f },  // 0: Nose
				{  0.0f, -0.45f,  0.0f },  // 1: Tail
				{  0.0f,  0.0f,   0.32f }, // 2: Dorsal crest
				{  0.92f, 0.14f,  0.0f },  // 3: Right wingtip
				{ -0.92f, 0.14f,  0.0f },  // 4: Left wingtip
				{  0.58f,-0.34f, -0.10f }, // 5: Right swept fin
				{ -0.58f,-0.34f, -0.10f }, // 6: Left swept fin
				{  0.30f, 0.08f,  0.0f },  // 7: Right inner joint
				{ -0.30f, 0.08f,  0.0f }   // 8: Left inner joint
			};
			m.edges = {
				{ 0, 7 }, { 7, 3 }, { 3, 5 }, { 5, 1 },
				{ 0, 8 }, { 8, 4 }, { 4, 6 }, { 6, 1 },
				{ 0, 2 }, { 2, 1 }, { 2, 7 }, { 2, 8 },
				{ 7, 1 }, { 8, 1 }, { 3, 2 }, { 4, 2 }
			};
			return m;
		}

		WireMesh CreateDroneChevronWire() {
			WireMesh m;
			// Crisp wireframe diamond/chevron drone pointing +Y
			m.vertices = {
				{  0.0f,   0.46f,  0.0f },  // 0: Nose
				{  0.38f, -0.22f,  0.0f },  // 1: Right wingtip
				{  0.0f,  -0.06f,  0.18f }, // 2: Center dorsal notch
				{ -0.38f, -0.22f,  0.0f },  // 3: Left wingtip
				{  0.0f,  -0.38f, -0.10f }  // 4: Rear tail vertex
			};
			m.edges = {
				{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
				{ 0, 2 }, { 1, 4 }, { 3, 4 }, { 2, 4 }
			};
			return m;
		}

		WireMesh CreateFlankSkimmerWire() {
			WireMesh m;
			// Fast angular twin-wing raider silhouette pointing +Y
			m.vertices = {
				{  0.0f,   0.62f,  0.0f },  // 0: Spear nose
				{  0.22f,  0.10f,  0.0f },  // 1: Right shoulder
				{ -0.22f,  0.10f,  0.0f },  // 2: Left shoulder
				{  0.76f, -0.34f,  0.06f }, // 3: Right swept wingtip
				{ -0.76f, -0.34f,  0.06f }, // 4: Left swept wingtip
				{  0.34f, -0.46f, -0.06f }, // 5: Right twin blade tail
				{ -0.34f, -0.46f, -0.06f }, // 6: Left twin blade tail
				{  0.0f,  -0.22f,  0.22f }  // 7: Cockpit crest
			};
			m.edges = {
				{ 0, 1 }, { 1, 3 }, { 3, 5 }, { 5, 1 },
				{ 0, 2 }, { 2, 4 }, { 4, 6 }, { 6, 2 },
				{ 0, 7 }, { 7, 1 }, { 7, 2 }, { 7, 5 }, { 7, 6 }
			};
			return m;
		}

		constexpr std::array<uint32_t, 4> kSectionAccentColors = {
			0x24F0FFFFu, // Section 0: Electric Cyan
			0xFF42D0FFu, // Section 1: Neon Magenta
			0x38FF9CFFu, // Section 2: Acid Emerald
			0xFFB830FFu  // Section 3: Solar Amber
		};

		struct Glyph5x7 {
			std::array<uint8_t, 7> rows{};
		};

		Glyph5x7 LookupGlyph(char c) noexcept {
			if (c >= 'a' && c <= 'z') {
				c = static_cast<char>(c - 'a' + 'A');
			}
			switch (c) {
			case '0': return { { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } };
			case '1': return { { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } };
			case '2': return { { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } };
			case '3': return { { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } };
			case '4': return { { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } };
			case '5': return { { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } };
			case '6': return { { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } };
			case '7': return { { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } };
			case '8': return { { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } };
			case '9': return { { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } };
			case 'A': return { { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } };
			case 'B': return { { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } };
			case 'C': return { { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } };
			case 'D': return { { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C } };
			case 'E': return { { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } };
			case 'F': return { { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } };
			case 'G': return { { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } };
			case 'H': return { { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } };
			case 'I': return { { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } };
			case 'J': return { { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } };
			case 'K': return { { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } };
			case 'L': return { { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } };
			case 'M': return { { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } };
			case 'N': return { { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } };
			case 'O': return { { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } };
			case 'P': return { { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } };
			case 'Q': return { { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } };
			case 'R': return { { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } };
			case 'S': return { { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } };
			case 'T': return { { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } };
			case 'U': return { { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } };
			case 'V': return { { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } };
			case 'W': return { { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 } };
			case 'X': return { { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } };
			case 'Y': return { { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } };
			case 'Z': return { { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } };
			case '%': return { { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 } };
			case ':': return { { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 } };
			case '+': return { { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } };
			case '-': return { { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } };
			case '!': return { { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } };
			case '/': return { { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } };
			case '.': return { { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } };
			case '#': return { { 0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A } };
			case '[': return { { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E } };
			case ']': return { { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E } };
			case '|': return { { 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } };
			case '_': return { { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F } };
			case '&': return { { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D } };
			case '(': return { { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } };
			case ')': return { { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } };
			case '<': return { { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 } };
			case '>': return { { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 } };
			case ' ':
			default:  return { { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } };
			}
		}

	} // namespace

	LayerPalette SampleLayerPalette(float layerFloat) noexcept {
		const float clamped = std::clamp(layerFloat, 0.0f, 4.0f);
		const size_t i0 = static_cast<size_t>(std::floor(clamped));
		const size_t i1 = std::min<size_t>(i0 + 1u, 4u);
		const float t = clamped - static_cast<float>(i0);

		const LayerPalette& a = kLayerPalettes[i0];
		const LayerPalette& b = kLayerPalettes[i1];
		return LayerPalette{
			LerpColor(a.primary, b.primary, t),
			LerpColor(a.secondary, b.secondary, t),
			LerpColor(a.peak, b.peak, t),
			LerpColor(a.trailTint, b.trailTint, t)
		};
	}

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
		if (fb.Width() <= 0 || fb.Height() <= 0) {
			return;
		}
		DrawLineClippedRect(fb,
							x0,
							y0,
							x1,
							y1,
							0,
							0,
							fb.Width() - 1,
							fb.Height() - 1,
							color,
							additive);
	}

	void DrawLineClippedRect(Framebuffer& fb,
							 float x0,
							 float y0,
							 float x1,
							 float y1,
							 int minX,
							 int minY,
							 int maxX,
							 int maxY,
							 uint32_t color,
							 bool additive) noexcept {
		const int cMinX = std::max(0, minX);
		const int cMinY = std::max(0, minY);
		const int cMaxX = std::min(fb.Width() - 1, maxX);
		const int cMaxY = std::min(fb.Height() - 1, maxY);
		if (!ClipLineToRectBounds(x0,
								  y0,
								  x1,
								  y1,
								  static_cast<float>(cMinX),
								  static_cast<float>(cMinY),
								  static_cast<float>(cMaxX),
								  static_cast<float>(cMaxY))) {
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

	void DrawArc2D(Framebuffer& fb,
				   float cx,
				   float cy,
				   float radius,
				   float startAngle,
				   float endAngle,
				   int segments,
				   uint32_t color,
				   bool additive) noexcept {
		if (segments < 1 || radius <= 0.5f || std::abs(endAngle - startAngle) <= 1e-4f) {
			return;
		}
		const float step = (endAngle - startAngle) / static_cast<float>(segments);
		float prevX = cx + std::cos(startAngle) * radius;
		float prevY = cy + std::sin(startAngle) * radius;
		for (int i = 1; i <= segments; ++i) {
			const float angle = startAngle + step * static_cast<float>(i);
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

	void FillRectAdditive2D(Framebuffer& fb, int x, int y, int w, int h, uint32_t color) noexcept {
		if (w <= 0 || h <= 0) {
			return;
		}
		const uint8_t r = static_cast<uint8_t>((color >> 24) & 0xFFu);
		const uint8_t g = static_cast<uint8_t>((color >> 16) & 0xFFu);
		const uint8_t b = static_cast<uint8_t>((color >> 8) & 0xFFu);
		const int x0 = std::max(0, x);
		const int y0 = std::max(0, y);
		const int x1 = std::min(fb.Width(), x + w);
		const int y1 = std::min(fb.Height(), y + h);
		for (int py = y0; py < y1; ++py) {
			for (int px = x0; px < x1; ++px) {
				BlendPixelAdditive(fb, px, py, r, g, b);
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

	int MeasurePixelTextWidth(const char* text, int scale) noexcept {
		if (text == nullptr || text[0] == '\0' || scale <= 0) {
			return 0;
		}
		int len = 0;
		while (text[len] != '\0') {
			++len;
		}
		return (len * 6 - 1) * scale;
	}

	void DrawPixelText(Framebuffer& fb, int x, int y, const char* text, int scale, uint32_t color, bool additive) noexcept {
		if (text == nullptr || scale <= 0) {
			return;
		}
		const uint8_t r = static_cast<uint8_t>((color >> 24) & 0xFFu);
		const uint8_t g = static_cast<uint8_t>((color >> 16) & 0xFFu);
		const uint8_t b = static_cast<uint8_t>((color >> 8) & 0xFFu);
		const int w = fb.Width();
		const int h = fb.Height();

		int cursorX = x;
		for (int i = 0; text[i] != '\0'; ++i) {
			const Glyph5x7 glyph = LookupGlyph(text[i]);
			for (int row = 0; row < 7; ++row) {
				const uint8_t bits = glyph.rows[static_cast<size_t>(row)];
				if (bits == 0u) {
					continue;
				}
				for (int col = 0; col < 5; ++col) {
					if ((bits & (0x10u >> col)) == 0u) {
						continue;
					}
					const int px0 = cursorX + col * scale;
					const int py0 = y + row * scale;
					for (int sy = 0; sy < scale; ++sy) {
						const int py = py0 + sy;
						if (py < 0 || py >= h) {
							continue;
						}
						for (int sx = 0; sx < scale; ++sx) {
							const int px = px0 + sx;
							if (px < 0 || px >= w) {
								continue;
							}
							if (additive) {
								BlendPixelAdditive(fb, px, py, r, g, b);
							} else {
								fb.DrawPixel(px, py, color);
							}
						}
					}
				}
			}
			cursorX += 6 * scale;
		}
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
		constexpr float kFovRad = 48.0f * kPi / 180.0f;
		const math::Mat4f baseView = math::LookAt(math::Vec3f{ 0.0f, 0.0f, 20.0f },
												  math::Vec3f{ 0.0f, 0.0f, 0.0f },
												  math::Vec3f{ 0.0f, 1.0f, 0.0f });
		const math::Mat4f baseProj = math::Perspective(kFovRad, aspect_, 0.5f, 60.0f);
		baseViewProj_ = mul(baseProj, baseView);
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

	LaneRect ArenaCamera::ComputeLaneRect() const noexcept {
		const auto projectUnshaken = [this](float wx, float wy) -> math::Vec3f {
			const math::Vec4f clip = mul(baseViewProj_, math::Vec4f{ wx, wy, 0.0f, 1.0f });
			const float invW = (clip.w > 1e-4f) ? (1.0f / clip.w) : 1.0f;
			const math::Vec3f ndc{ clip.x * invW, clip.y * invW, clip.z * invW };
			return math::NDCToScreen(ndc, screenWidth_, screenHeight_);
		};

		const math::Vec3f topLeft = projectUnshaken(-kArenaHalfW, kArenaHalfH);
		const math::Vec3f bottomRight = projectUnshaken(kArenaHalfW, -kArenaHalfH);

		LaneRect rect{};
		rect.top = std::max(12, static_cast<int>(std::lround(topLeft.y)));
		rect.bottom = std::min(screenHeight_ - 12, static_cast<int>(std::lround(bottomRight.y)));
		rect.height = std::max(64, rect.bottom - rect.top);
		// Enforce exact 3:4 width-to-height framing centered on screen
		rect.width = (rect.height * 3) / 4;
		rect.left = (screenWidth_ - rect.width) / 2;
		rect.right = rect.left + rect.width;
		return rect;
	}

	VfxRenderer::VfxRenderer(int screenWidth, int screenHeight)
		: camera_(screenWidth, screenHeight),
		  wings_(screenWidth, screenHeight, camera_.ComputeLaneRect()),
		  diamondWire_(CreateDiamondWire()),
		  hyperStarWire_(CreateHyperStarWire()),
		  octahedronWire_(CreateOctahedronWire()),
		  spikedOctahedronWire_(CreateSpikedOctahedronWire()),
		  pylonWire_(CreatePylonWire()),
		  shardWire_(CreateShardWire()),
		  boltWire_(CreateBoltWire()),
		  playerWire_(CreatePlayerWire()),
		  armorPlateWire_(CreateArmorPlateWire()),
		  sentinelWire_(CreateSentinelWire()),
		  droneChevronWire_(CreateDroneChevronWire()),
		  flankSkimmerWire_(CreateFlankSkimmerWire()),
		  playerSolidMesh_(CreatePlayerCraftMesh()),
		  coreCubeMesh_(CreateCube()),
		  coreOctahedronMesh_(CreateOctahedronMesh()) {
		uint32_t seed = 0x13579BDFu;
		auto nextRand = [&seed]() -> float {
			seed ^= seed << 13;
			seed ^= seed >> 17;
			seed ^= seed << 5;
			return static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
		};

		// Hug the inner left and right corridor edges for fast tempo light-streaks
		for (size_t i = 0; i < streaks_.size(); ++i) {
			SpeedStreak& s = streaks_[i];
			const bool leftSide = (i % 2u) == 0u;
			const float edgeInset = 0.22f + nextRand() * 1.15f;
			s.x = leftSide ? (-kArenaHalfW + edgeInset) : (kArenaHalfW - edgeInset);
			s.y = (nextRand() * 2.0f - 1.0f) * kArenaHalfH;
			s.length = 0.45f + nextRand() * 1.10f;
			s.speedMul = 0.85f + nextRand() * 0.85f;
			s.brightness = static_cast<uint8_t>(38 + static_cast<int>(nextRand() * 44.0f));
		}
		paletteCtrl_.Reset(PaletteId::CyberNeon);
	}

	void VfxRenderer::BeginFrame(Framebuffer& fb, Depthbuffer& db, float decayFactor) noexcept {
		DecayFramebuffer(fb, decayFactor);
		db.Clear(1.0f);
	}

	void VfxRenderer::TriggerRailFlash(uint32_t color, float intensity) noexcept {
		railFlashColor_ = color;
		railFlashTimer_ = std::max(railFlashTimer_, std::clamp(intensity, 0.0f, 1.0f));
	}

	void VfxRenderer::TriggerWingFlashWave(uint32_t color) noexcept {
		wingWaveColor_ = color;
		wingWaveTimer_ = 1.0f;
	}

	void VfxRenderer::SpawnShockwave(float worldX, float worldY, uint32_t color) noexcept {
		for (ShockwaveRing& ring : shockwaves_) {
			if (!ring.active) {
				ring.x = worldX;
				ring.y = worldY;
				ring.age = 0.0f;
				ring.lifetime = 0.58f;
				ring.color = color;
				ring.active = true;
				return;
			}
		}
		shockwaves_[0] = ShockwaveRing{ worldX, worldY, 0.0f, 0.58f, color, true };
	}

	void VfxRenderer::SetStageAccentPalette(uint8_t section) noexcept {
		stageSection_ = static_cast<uint8_t>(section & 3u);
	}

	void VfxRenderer::SetBreakdownState(uint8_t phase, float progress) noexcept {
		breakdownPhase_ = phase;
		breakdownProgress_ = std::clamp(progress, 0.0f, 1.0f);
		breakdownVisualActive_ = (phase != audio::kBreakdownPhaseNone);
		wings_.SetBreakdownVisualState(phase, breakdownProgress_);
	}

	void VfxRenderer::TriggerBreakdownDropImpact() noexcept {
		dropWaveTimer_ = 1.0f;
		const ColorPalette cpal = CurrentColorPalette();
		TriggerWingFlashWave(cpal.accentFlash);
		TriggerRailFlash(cpal.primaryRail, 1.0f);
		SpawnShockwave(0.0f, 0.0f, cpal.primaryRail);
		SpawnShockwave(0.0f, 0.0f, cpal.secondaryGlow);
	}

	void VfxRenderer::TriggerBreakdownExhale() noexcept {
		exhaleWaveTimer_ = 1.0f;
		wings_.ExitBreakdownToNormalMode();
		const ColorPalette cpal = CurrentColorPalette();
		TriggerWingFlashWave(cpal.primaryRail);
		TriggerRailFlash(cpal.primaryRail, 0.95f);
		SpawnShockwave(0.0f, 0.0f, cpal.primaryRail);
	}

	ColorPalette VfxRenderer::CurrentColorPalette() const noexcept {
		ColorPalette cpal = paletteCtrl_.CurrentPalette();
		const float layerBoost = std::clamp(smoothedLayer_ / 4.0f, 0.0f, 1.0f) * 0.14f;
		if (layerBoost > 0.001f) {
			cpal.primaryRail = LerpRgbaClamped(cpal.primaryRail, cpal.accentFlash, layerBoost);
			cpal.wingMid = LerpRgbaClamped(cpal.wingMid, cpal.wingHigh, layerBoost);
		}
		if (stageSection_ > 0u) {
			const uint32_t accent = kSectionAccentColors[stageSection_ & 3u];
			cpal.secondaryGlow = LerpRgbaClamped(cpal.secondaryGlow, accent, 0.16f);
		}
		const uint8_t effectiveBdPhase = (breakdownPhase_ != 0u)
			? breakdownPhase_
			: (breakdownVisualActive_ ? audio::kBreakdownPhaseDrop : audio::kBreakdownPhaseNone);
		return ApplyBreakdownOverdrive(cpal, effectiveBdPhase, breakdownProgress_, breakdownCycleTime_);
	}

	LayerPalette VfxRenderer::CurrentPalette() const noexcept {
		const ColorPalette cpal = CurrentColorPalette();
		return LayerPalette{
			cpal.primaryRail,
			cpal.secondaryGlow,
			cpal.accentFlash,
			cpal.bgPulseTint
		};
	}

	void VfxRenderer::UpdateBackdrop(float dt, double bpm, const audio::AudioTelemetry& telemetry) noexcept {
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
		paletteCtrl_.Update(clampedDt);
		const bool isTension = (breakdownPhase_ == audio::kBreakdownPhaseTension);
		const bool isDrop = (breakdownPhase_ == audio::kBreakdownPhaseDrop);
		const float streakSpeedScale = isDrop ? 2.65f : (isTension ? (1.0f + 0.65f * breakdownProgress_) : 1.0f);
		const float baseSpeed = 5.4f * static_cast<float>(std::clamp(bpm, 40.0, 240.0) / 132.0) * streakSpeedScale;

		breakdownCycleTime_ += clampedDt;
		dropWaveTimer_ = std::max(0.0f, dropWaveTimer_ - clampedDt * 1.35f);
		exhaleWaveTimer_ = std::max(0.0f, exhaleWaveTimer_ - clampedDt * 1.18f);

		// Smooth intensity palette transitions
		const float targetLayer = static_cast<float>(telemetry.intensityLayer);
		smoothedLayer_ += std::min(1.0f, clampedDt * 5.0f) * (targetLayer - smoothedLayer_);

		// Scrolling tempo edge-streaks
		for (SpeedStreak& s : streaks_) {
			s.y -= baseSpeed * s.speedMul * clampedDt;
			if (s.y < -kArenaHalfH - s.length) {
				s.y = kArenaHalfH + s.length;
			}
		}

		wings_.Update(clampedDt, telemetry);

		// Converging warp rings during BreakdownTension (accelerating as progress -> 1.0)
		if (isTension) {
			convergingSpawnAccum_ += clampedDt;
			const float spawnInterval = 0.34f - 0.22f * breakdownProgress_;
			if (convergingSpawnAccum_ >= spawnInterval) {
				convergingSpawnAccum_ = 0.0f;
				for (ConvergingRing& cr : convergingRings_) {
					if (!cr.active) {
						cr.progress = 0.0f;
						cr.duration = 0.72f - 0.32f * breakdownProgress_;
						cr.active = true;
						break;
					}
				}
			}
		} else {
			convergingSpawnAccum_ = 0.0f;
		}
		for (ConvergingRing& cr : convergingRings_) {
			if (!cr.active) {
				continue;
			}
			cr.progress += clampedDt / std::max(0.18f, cr.duration);
			if (cr.progress >= 1.0f) {
				cr.active = false;
			}
		}

		// Launch reactive depth pulse on every kick transient (or beat wrap when offline)
		const bool kickRising = (telemetry.kickPulse > 0.35f) && ((telemetry.kickPulse - prevKickPulse_) > 0.14f);
		const bool snarePeak = (telemetry.highEnergy > 0.50f) && ((telemetry.highEnergy - prevHighEnergy_) > 0.12f);
		const bool beatWrap = (telemetry.kickPulse < 0.05f) && (telemetry.beatPhase < prevBeatPhase_);
		if (kickRising || beatWrap) {
			for (DepthPulse& p : depthPulses_) {
				if (!p.active) {
					p.progress = 0.0f;
					p.duration = isDrop ? 0.58f : 0.78f;
					p.chevron = (pulseSpawnCount_ % 2u) == 1u;
					p.active = true;
					++pulseSpawnCount_;
					break;
				}
			}
			if (isDrop) {
				const uint32_t dropShockCol = ((pulseSpawnCount_ & 1u) == 0u) ? 0xFFE058FFu : 0xFF34C8FFu;
				SpawnShockwave(0.0f, 0.0f, dropShockCol);
			}
		} else if (isDrop && snarePeak) {
			SpawnShockwave(0.0f, 0.0f, 0x28F4FFFFu);
		}
		prevKickPulse_ = telemetry.kickPulse;
		prevHighEnergy_ = telemetry.highEnergy;
		prevBeatPhase_ = telemetry.beatPhase;

		for (DepthPulse& p : depthPulses_) {
			if (!p.active) {
				continue;
			}
			p.progress += clampedDt / p.duration;
			if (p.progress >= 1.0f) {
				p.active = false;
			}
		}

		for (ShockwaveRing& ring : shockwaves_) {
			if (!ring.active) {
				continue;
			}
			ring.age += clampedDt;
			if (ring.age >= ring.lifetime) {
				ring.active = false;
			}
		}

		railFlashTimer_ = std::max(0.0f, railFlashTimer_ - clampedDt * 3.2f);
		wingWaveTimer_ = std::max(0.0f, wingWaveTimer_ - clampedDt * 1.9f);
	}

	void VfxRenderer::RenderBackdrop(Framebuffer& fb,
									 const audio::AudioTelemetry& telemetry,
									 float damageFlash,
									 float beatDashFlash) const noexcept {
		const LaneRect lane = camera_.ComputeLaneRect();
		const ColorPalette cpal = CurrentColorPalette();
		const LayerPalette pal{ cpal.primaryRail, cpal.secondaryGlow, cpal.accentFlash, cpal.bgPulseTint };
		const float kickSig = std::max(telemetry.kickPulse, std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 4.0f) * 0.55f);
		const bool isTension = (breakdownPhase_ == audio::kBreakdownPhaseTension);
		const bool isDrop = (breakdownPhase_ == audio::kBreakdownPhaseDrop);

		// 1. Left & Right Full-Height Procedural Visualizer Wings (or full-screen merged backdrop)
		wings_.Render(fb, lane, cpal, telemetry, wingWaveTimer_, wingWaveColor_);

		const float merge = wings_.MergeAmount();
		const bool organicMode = wings_.IsOrganicEdgeEnabled();
		const float corridorAlpha = organicMode ? 0.45f : std::clamp(1.0f - merge * 1.15f, 0.0f, 1.0f);

		// 1B. Subtle palette background pulse wash inside the 3:4 lane
		if (corridorAlpha > 0.01f) {
			const float bgPulseStrength = (0.14f + 0.34f * kickSig + (isDrop ? 0.22f : 0.0f)) * corridorAlpha;
			const uint32_t laneBgTint = ScaleColor(cpal.bgPulseTint, bgPulseStrength);
			FillRectAdditive2D(fb, lane.left + 2, lane.top + 2, lane.width - 4, lane.height - 4, laneBgTint);
		}

		// 2. Dynamic Playfield Atmosphere (Inside the 3:4 Corridor, clipped cleanly to lane rect)
		const float streakLenMul = isDrop ? 2.2f : 1.0f;
		const float streakBrightMul = (isDrop ? 1.55f : 1.0f) * corridorAlpha;
		if (corridorAlpha > 0.01f) {
			for (const SpeedStreak& s : streaks_) {
				math::Vec3f p0{};
				math::Vec3f p1{};
				if (camera_.WorldToScreen(math::Vec3f{ s.x, s.y, -0.3f }, p0) &&
					camera_.WorldToScreen(math::Vec3f{ s.x, s.y - s.length * streakLenMul, -0.3f }, p1)) {
					const float bright = (static_cast<float>(s.brightness) / 255.0f) * (0.65f + 0.65f * kickSig) * streakBrightMul;
					const uint32_t streakBase = isDrop ? pal.primary : pal.secondary;
					const uint32_t col = ScaleColor(streakBase, bright);
					DrawLineClippedRect(fb, p0.x, p0.y, p1.x, p1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, col, true);
				}
			}
		}

		// Expanding kick-launched geometric rings and chevrons inside the 3:4 lane
		const float laneCx = 0.5f * static_cast<float>(lane.left + lane.right);
		const float laneCy = 0.5f * static_cast<float>(lane.top + lane.bottom);
		const float maxRingW = static_cast<float>(lane.width) * 0.48f;
		const float maxRingH = static_cast<float>(lane.height) * 0.46f;

		// 2B. Subtle Horizontal Beat Horizon Wave across the 3:4 playfield (low-alpha peripheral pulse)
		if (corridorAlpha > 0.01f) {
			float beatWrapped = telemetry.beatPhase - std::floor(telemetry.beatPhase);
			if (beatWrapped < 0.0f) {
				beatWrapped += 1.0f;
			}
			const float quarterPunch = std::pow(1.0f - std::clamp(beatWrapped, 0.0f, 1.0f), 5.0f);
			if (quarterPunch > 0.03f) {
				const float minX = static_cast<float>(lane.left + 3);
				const float maxX = static_cast<float>(lane.right - 3);
				const uint32_t horizonCore = ScaleColor(cpal.primaryRail, 0.24f * quarterPunch * corridorAlpha);
				const uint32_t horizonHalo = ScaleColor(cpal.secondaryGlow, 0.12f * quarterPunch * corridorAlpha);
				DrawLineClippedRect(fb, minX, laneCy, maxX, laneCy, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, horizonCore, true);
				const float waveOffset = beatWrapped * 68.0f;
				DrawLineClippedRect(fb, minX, laneCy - waveOffset, maxX, laneCy - waveOffset, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, horizonHalo, true);
				DrawLineClippedRect(fb, minX, laneCy + waveOffset, maxX, laneCy + waveOffset, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, horizonHalo, true);
			}
		}

		// Converging Warp Rings during BreakdownTension (pulling inward toward center)
		for (const ConvergingRing& cr : convergingRings_) {
			if (!cr.active) {
				continue;
			}
			const float shrink = 1.0f - cr.progress * cr.progress;
			const float fade = std::sin(cr.progress * kPi) * (0.45f + 0.50f * breakdownProgress_);
			const uint32_t ringCol = ScaleColor(LerpColor(0xFF4CD4FFu, 0xFFE058FFu, cr.progress), fade);
			const float rx = 18.0f + shrink * maxRingW;
			const float ry = 22.0f + shrink * maxRingH;
			constexpr int kOctSegs = 8;
			const float stepA = kTwoPi / static_cast<float>(kOctSegs);
			float px = laneCx + rx;
			float py = laneCy;
			for (int s = 1; s <= kOctSegs; ++s) {
				const float a = stepA * static_cast<float>(s);
				const float nx = laneCx + std::cos(a) * rx;
				const float ny = laneCy + std::sin(a) * ry;
				DrawLineClippedRect(fb, px, py, nx, ny, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ringCol, true);
				px = nx;
				py = ny;
			}
		}

		if (corridorAlpha > 0.01f) {
			for (const DepthPulse& dp : depthPulses_) {
				if (!dp.active) {
					continue;
				}
				const float ease = 1.0f - (1.0f - dp.progress) * (1.0f - dp.progress);
				const float fade = (1.0f - dp.progress) * (1.0f - dp.progress) * (0.45f + 0.12f * smoothedLayer_ + (isDrop ? 0.25f : 0.0f)) * corridorAlpha;
				const uint32_t col = ScaleColor(LerpColor(pal.secondary, pal.primary, 1.0f - dp.progress), fade);

				if (dp.chevron) {
					const float hw = 36.0f + ease * maxRingW;
					const float hh = 46.0f + ease * maxRingH;
					const float tipY = laneCy - hh * 0.85f;
					const float wingY = laneCy + hh * 0.55f;
					DrawLineClippedRect(fb, laneCx - hw, wingY, laneCx, tipY, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, col, true);
					DrawLineClippedRect(fb, laneCx, tipY, laneCx + hw, wingY, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, col, true);
				} else {
					const float rx = 28.0f + ease * maxRingW;
					const float ry = 36.0f + ease * maxRingH;
					constexpr int kOctSegs = 8;
					const float stepA = kTwoPi / static_cast<float>(kOctSegs);
					float px = laneCx + rx;
					float py = laneCy;
					for (int s = 1; s <= kOctSegs; ++s) {
						const float a = stepA * static_cast<float>(s);
						const float nx = laneCx + std::cos(a) * rx;
						const float ny = laneCy + std::sin(a) * ry;
						DrawLineClippedRect(fb, px, py, nx, ny, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, col, true);
						px = nx;
						py = ny;
					}
				}
			}

			// Centered unobtrusive oscilloscope core scaling with intensityLayer
			const float layerRadiusBoost = smoothedLayer_ * 12.0f;
			const float baseRadius = 46.0f + layerRadiusBoost + telemetry.bassEnergy * 24.0f + kickSig * 14.0f;
			const float warpAmp = 10.0f + telemetry.rmsEnergy * 28.0f + smoothedLayer_ * 3.5f;
			const uint32_t coreCol = ScaleColor(LerpColor(pal.secondary, pal.primary, 0.5f + 0.5f * kickSig), (0.38f + 0.10f * smoothedLayer_) * corridorAlpha);
			constexpr int kCoreSamples = 128;
			const float coreAngleStep = kTwoPi / static_cast<float>(kCoreSamples);
			float prevCx = laneCx + (baseRadius + telemetry.waveform[0] * warpAmp);
			float prevCy = laneCy;
			for (int i = 1; i <= kCoreSamples; ++i) {
				const size_t idx = static_cast<size_t>((i * 2) & 255);
				const float r = baseRadius + telemetry.waveform[idx] * warpAmp;
				const float theta = coreAngleStep * static_cast<float>(i);
				const float nx = laneCx + std::cos(theta) * r;
				const float ny = laneCy + std::sin(theta) * r;
				DrawLineClippedRect(fb, prevCx, prevCy, nx, ny, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, coreCol, true);
				prevCx = nx;
				prevCy = ny;
			}
		}

		// Harmonic Core shatter & Breakdown drop shockwaves
		for (const ShockwaveRing& ring : shockwaves_) {
			if (!ring.active) {
				continue;
			}
			math::Vec3f centerScreen{};
			if (!camera_.WorldToScreen(math::Vec3f{ ring.x, ring.y, 0.0f }, centerScreen)) {
				continue;
			}
			const float t = ring.age / ring.lifetime;
			const float radius = 16.0f + t * 185.0f;
			const float fade = (1.0f - t) * (1.0f - t);
			const uint32_t col = ScaleColor(ring.color, fade);
			DrawCircle2D(fb, centerScreen.x, centerScreen.y, radius, 28, col, true);
		}

		// Full-screen Drop Impact Radial Neon Flash Wave (across both lane & wings, strobe-safe)
		if (dropWaveTimer_ > 0.0f) {
			const float p = 1.0f - dropWaveTimer_;
			const float maxR = static_cast<float>(fb.Width()) * 0.72f;
			const float cx = static_cast<float>(fb.Width()) * 0.5f;
			const float cy = static_cast<float>(fb.Height()) * 0.5f;
			const float fade = dropWaveTimer_ * dropWaveTimer_;
			const std::array<uint32_t, 3> waveCols = { cpal.primaryRail, cpal.secondaryGlow, cpal.accentFlash };
			for (size_t w = 0; w < 3; ++w) {
				const float r = std::max(8.0f, (p - static_cast<float>(w) * 0.08f) * maxR);
				const uint32_t col = ScaleColor(waveCols[w], fade);
				DrawCircle2D(fb, cx, cy, r, 48, col, true);
				DrawCircle2D(fb, cx, cy, r + 3.0f, 48, ScaleColor(col, 0.6f), true);
			}
		}

		// Full-screen Smooth Exhale Shockwave at end of 6-bar drop
		if (exhaleWaveTimer_ > 0.0f) {
			const float p = 1.0f - exhaleWaveTimer_;
			const float maxR = static_cast<float>(fb.Width()) * 0.68f;
			const float cx = static_cast<float>(fb.Width()) * 0.5f;
			const float cy = static_cast<float>(fb.Height()) * 0.5f;
			const float fade = exhaleWaveTimer_ * 0.85f;
			DrawCircle2D(fb, cx, cy, 12.0f + p * maxR, 44, ScaleColor(0x48F8FFFFu, fade), true);
			DrawCircle2D(fb, cx, cy, 12.0f + std::max(0.0f, p - 0.12f) * maxR, 44, ScaleColor(0x38FF9CFFu, fade * 0.75f), true);
		}

		// 3. Glowing 3:4 Side Energy Rails (dissolving outward cleanly as merge -> 1.0f; replaced by subtle corner markers in organic mode)
		if (organicMode) {
			const uint32_t cornerCol = ScaleColor(LerpColor(pal.primary, pal.peak, kickSig * 0.55f), 0.24f);
			const float bracket = 22.0f;
			const float lx = static_cast<float>(lane.left);
			const float rx = static_cast<float>(lane.right);
			const float ty = static_cast<float>(lane.top);
			const float by = static_cast<float>(lane.bottom);
			DrawLineClipped(fb, lx, ty, lx + bracket, ty, cornerCol, true);
			DrawLineClipped(fb, lx, ty, lx, ty + bracket, cornerCol, true);
			DrawLineClipped(fb, rx - bracket, ty, rx, ty, cornerCol, true);
			DrawLineClipped(fb, rx, ty, rx, ty + bracket, cornerCol, true);
			DrawLineClipped(fb, lx, by, lx + bracket, by, cornerCol, true);
			DrawLineClipped(fb, lx, by - bracket, lx, by, cornerCol, true);
			DrawLineClipped(fb, rx - bracket, by, rx, by, cornerCol, true);
			DrawLineClipped(fb, rx, by - bracket, rx, by, cornerCol, true);
			return;
		}
		const float railFade = std::clamp(1.0f - merge, 0.0f, 1.0f);
		if (railFade > 0.01f) {
			uint32_t railCol = LerpColor(pal.primary, pal.peak, kickSig * 0.72f);
			if (railFlashTimer_ > 0.0f) {
				railCol = LerpColor(railCol, railFlashColor_, std::clamp(railFlashTimer_, 0.0f, 1.0f));
			}
			if (beatDashFlash > 0.0f) {
				railCol = LerpColor(railCol, 0xD8FFFFFFu, std::clamp(beatDashFlash, 0.0f, 1.0f));
			}
			if (damageFlash > 0.0f) {
				railCol = LerpColor(railCol, 0xFF2848FFu, std::clamp(damageFlash, 0.0f, 1.0f));
			}
			railCol = ScaleColor(railCol, railFade);
			const uint32_t railGlowCol = ScaleColor(railCol, isDrop ? 0.72f : 0.45f);

			constexpr int kRailSegments = 16;
			const float tensionBow = isTension ? (breakdownProgress_ * 24.0f) : 0.0f;
			const float mergeOutLeft = static_cast<float>(lane.left) * (1.0f - merge);
			const float mergeOutRight = static_cast<float>(lane.right) +
										static_cast<float>(fb.Width() - lane.right) * merge;
			const float bowAmp = kickSig * (isDrop ? 14.0f : 8.5f) + beatDashFlash * 6.0f +
								 tensionBow + (isDrop ? telemetry.bassEnergy * 6.5f : 0.0f);
			const float railTop = static_cast<float>(lane.top) * (1.0f - merge);
			const float railBottom = static_cast<float>(lane.bottom) +
									 static_cast<float>(fb.Height() - lane.bottom) * merge;
			const float railHeight = railBottom - railTop;

			float prevLx = mergeOutLeft;
			float prevRx = mergeOutRight;
			float prevRy = railTop;

			for (int seg = 1; seg <= kRailSegments; ++seg) {
				const float u = static_cast<float>(seg) / static_cast<float>(kRailSegments);
				const float bow = std::sin(kPi * u) * bowAmp;
				const float ny = railTop + u * railHeight;
				const float nlx = mergeOutLeft - bow;
				const float nrx = mergeOutRight + bow;

				DrawLineClipped(fb, prevLx, prevRy, nlx, ny, railCol, true);
				DrawLineClipped(fb, prevLx - 1.0f, prevRy, nlx - 1.0f, ny, railGlowCol, true);
				DrawLineClipped(fb, prevRx, prevRy, nrx, ny, railCol, true);
				DrawLineClipped(fb, prevRx + 1.0f, prevRy, nrx + 1.0f, ny, railGlowCol, true);

				// Subtle outer-rail kick glow on every downbeat
				if (kickSig > 0.05f) {
					const uint32_t kickOuterCol = ScaleColor(cpal.primaryRail, 0.26f * kickSig * railFade);
					DrawLineClipped(fb, prevLx - 4.0f, prevRy, nlx - 4.0f, ny, kickOuterCol, true);
					DrawLineClipped(fb, prevRx + 4.0f, prevRy, nrx + 4.0f, ny, kickOuterCol, true);
				}

				if (isDrop) {
					const uint32_t outerCol = ScaleColor(pal.secondary, (0.55f + 0.45f * kickSig) * railFade);
					DrawLineClipped(fb, prevLx - 5.0f, prevRy, nlx - 5.0f, ny, outerCol, true);
					DrawLineClipped(fb, prevRx + 5.0f, prevRy, nrx + 5.0f, ny, outerCol, true);
				}

				prevLx = nlx;
				prevRx = nrx;
				prevRy = ny;
			}

			// Rising Electric Charge Fill up both 3:4 rails during BreakdownTension
			if (isTension && breakdownProgress_ > 0.01f) {
				const int fillH = static_cast<int>(railHeight * breakdownProgress_);
				const int fillY = lane.bottom - fillH;
				const uint32_t chargeCol = LerpColor(0xFF4CD4FFu, 0xFFE058FFu, breakdownProgress_);
				FillRectAdditive2D(fb, lane.left - 3, fillY, 4, fillH, ScaleColor(chargeCol, 0.85f * railFade));
				FillRectAdditive2D(fb, lane.right - 1, fillY, 4, fillH, ScaleColor(chargeCol, 0.85f * railFade));
				DrawCircle2D(fb, static_cast<float>(lane.left - 1), static_cast<float>(fillY), 5.0f + 3.0f * kickSig, 8, ScaleColor(0xFFE890FFu, railFade), true);
				DrawCircle2D(fb, static_cast<float>(lane.right + 1), static_cast<float>(fillY), 5.0f + 3.0f * kickSig, 8, ScaleColor(0xFFE890FFu, railFade), true);
			}

			// Crisp top/bottom corridor framing caps (fade out before full-screen merge)
			if (merge < 0.75f) {
				const float capLen = isDrop ? 52.0f : 36.0f;
				DrawLineClipped(fb, mergeOutLeft, railTop, mergeOutLeft + capLen, railTop, railCol, true);
				DrawLineClipped(fb, mergeOutRight - capLen, railTop, mergeOutRight, railTop, railCol, true);
				DrawLineClipped(fb, mergeOutLeft, railBottom, mergeOutLeft + capLen, railBottom, railCol, true);
				DrawLineClipped(fb, mergeOutRight - capLen, railBottom, mergeOutRight, railBottom, railCol, true);
			}
		}
	}

	void VfxRenderer::RenderBeatMetronome(Framebuffer& fb,
										  const audio::AudioTelemetry& telemetry,
										  float beatDiamondFlash,
										  float playerWorldY) const noexcept {
		if (wings_.MergeAmount() > 0.35f) {
			return;
		}
		const LaneRect lane = camera_.ComputeLaneRect();
		const ColorPalette cpal = CurrentColorPalette();
		const float phase = telemetry.beatPhase - std::floor(telemetry.beatPhase);
		const float wrapped = (phase < 0.0f) ? (phase + 1.0f) : phase;
		const float remaining = 1.0f - std::clamp(wrapped, 0.0f, 1.0f);
		const float quarterPunch = std::pow(1.0f - std::clamp(wrapped, 0.0f, 1.0f), 4.0f);
		const float downbeatGlow = std::max(
			std::clamp(beatDiamondFlash, 0.0f, 1.0f),
			std::pow(1.0f - std::min(wrapped, 1.0f - wrapped) * 2.0f, 3.0f));

		// Secondary indicator: Bottom-margin converging beat bar + central Beat Diamond
		const int laneCx = (lane.left + lane.right) / 2;
		const int metY = lane.bottom - 40;
		const int trackHalfW = std::max(40, lane.width / 2 - 36);
		const uint32_t trackCol = ScaleColor(cpal.primaryRail, 0.32f);
		DrawLineClipped(fb,
						static_cast<float>(laneCx - trackHalfW),
						static_cast<float>(metY),
						static_cast<float>(laneCx + trackHalfW),
						static_cast<float>(metY),
						trackCol,
						true);

		const float tickOffset = remaining * static_cast<float>(trackHalfW);
		const uint32_t tickCol = LerpColor(cpal.primaryRail, 0xFFF4B0FFu, 0.35f + 0.65f * (1.0f - remaining));
		const int leftTickX = static_cast<int>(std::lround(static_cast<float>(laneCx) - tickOffset));
		const int rightTickX = static_cast<int>(std::lround(static_cast<float>(laneCx) + tickOffset));
		DrawLineClipped(fb, static_cast<float>(leftTickX), static_cast<float>(metY - 5), static_cast<float>(leftTickX), static_cast<float>(metY + 5), tickCol, true);
		DrawLineClipped(fb, static_cast<float>(rightTickX), static_cast<float>(metY - 5), static_cast<float>(rightTickX), static_cast<float>(metY + 5), tickCol, true);
		DrawDiamond2D(fb, leftTickX, metY, 3, tickCol, true);
		DrawDiamond2D(fb, rightTickX, metY, 3, tickCol, true);

		const uint32_t diamondCol = LerpColor(cpal.secondaryGlow, 0xFFF4B0FFu, std::clamp(downbeatGlow, 0.0f, 1.0f));
		const int diamondR = 6 + static_cast<int>(std::lround(downbeatGlow * 4.0f));
		DrawDiamond2D(fb, laneCx, metY, diamondR, diamondCol, true);
		if (downbeatGlow > 0.25f) {
			DrawDiamond2D(fb, laneCx, metY, std::max(2, diamondR - 3), 0xFFFFFFFFu, true);
		}

		// Primary peripheral cue: Eye-Level Side Rail Notches (at player Y band and mid-lane) pulsing inward on quarter beats
		const float laneCy = 0.5f * static_cast<float>(lane.top + lane.bottom);
		float eyeY = laneCy;
		math::Vec3f playerBandScr{};
		if (camera_.WorldToScreen(math::Vec3f{ 0.0f, playerWorldY, 0.0f }, playerBandScr)) {
			eyeY = std::clamp(playerBandScr.y, static_cast<float>(lane.top + 42), static_cast<float>(lane.bottom - 58));
		}

		const uint32_t notchCol = LerpColor(cpal.primaryRail, 0xFFF4B0FFu, 0.35f + 0.65f * quarterPunch);
		const uint32_t notchGlow = ScaleColor(notchCol, 0.52f);
		const float eyeLen = 9.0f + quarterPunch * 18.0f;
		const float midLen = 6.0f + quarterPunch * 12.0f;

		const float railHalfSpan = static_cast<float>(lane.height) * 0.38f;
		const float railTickDy = remaining * railHalfSpan;
		const uint32_t railTickCol = ScaleColor(tickCol, 0.65f);
		for (int side : { -1, 1 }) {
			const float rx = static_cast<float>((side < 0) ? lane.left : lane.right);
			const float inward = (side < 0) ? 1.0f : -1.0f;
			const float topY = laneCy - railTickDy;
			const float botY = laneCy + railTickDy;
			DrawLineClipped(fb, rx, topY, rx - inward * 6.0f, topY, railTickCol, true);
			DrawLineClipped(fb, rx, botY, rx - inward * 6.0f, botY, railTickCol, true);

			// Mid-lane inward notch
			DrawLineClipped(fb, rx, laneCy, rx + inward * midLen, laneCy, notchCol, true);
			DrawLineClipped(fb, rx, laneCy - 1.0f, rx + inward * (midLen * 0.72f), laneCy - 1.0f, notchGlow, true);
			DrawLineClipped(fb, rx, laneCy + 1.0f, rx + inward * (midLen * 0.72f), laneCy + 1.0f, notchGlow, true);

			// Player eye-level inward notch (with diamond tip on beat punch)
			DrawLineClipped(fb, rx, eyeY, rx + inward * eyeLen, eyeY, notchCol, true);
			DrawLineClipped(fb, rx, eyeY - 1.0f, rx + inward * (eyeLen * 0.78f), eyeY - 1.0f, notchGlow, true);
			DrawLineClipped(fb, rx, eyeY + 1.0f, rx + inward * (eyeLen * 0.78f), eyeY + 1.0f, notchGlow, true);
			if (quarterPunch > 0.30f) {
				DrawDiamond2D(fb, static_cast<int>(std::lround(rx + inward * eyeLen)), static_cast<int>(std::lround(eyeY)), 3, 0xFFF4B0FFu, true);
			}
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
