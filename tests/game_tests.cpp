#include "game/arena_rules.h"
#include "game/game_meshes.h"
#include "game/input_state.h"

#include <cmath>
#include <iostream>

namespace {

	void CheckImpl(bool cond, const char* expr, const char* file, int line, int& failures) {
		if (!cond) {
			std::cerr << "FAIL: " << expr << " (" << file << ":" << line << ")\n";
			++failures;
		}
	}

	bool Near(float a, float b, float eps = 1e-4f) {
		return std::abs(a - b) <= eps;
	}

} // namespace

#define CHECK(cond) CheckImpl(static_cast<bool>(cond), #cond, __FILE__, __LINE__, failures)

namespace {

	void TestDeadzoneAndNormalization(int& failures) {
		// Inside radial deadzone (0.15)
		const game::Vec2f d0 = game::ApplyRadialDeadzone(0.0f, 0.0f);
		CHECK(Near(d0.x, 0.0f) && Near(d0.y, 0.0f));

		const game::Vec2f d1 = game::ApplyRadialDeadzone(0.10f, 0.10f); // mag ~ 0.1414 <= 0.15
		CHECK(Near(d1.x, 0.0f) && Near(d1.y, 0.0f));

		// Outside deadzone: rescaled linearly from [0.15, 1.0] -> [0.0, 1.0]
		const game::Vec2f d2 = game::ApplyRadialDeadzone(0.575f, 0.0f); // halfway between 0.15 and 1.0
		CHECK(Near(d2.x, 0.5f) && Near(d2.y, 0.0f));

		// Corner saturation clamped to unit circle
		const game::Vec2f d3 = game::ApplyRadialDeadzone(1.0f, 1.0f);
		const float mag3 = std::sqrt(d3.x * d3.x + d3.y * d3.y);
		CHECK(Near(mag3, 1.0f));
		CHECK(Near(d3.x, d3.y));

		// NormalizeVec2 zero guard & unit length
		const game::Vec2f z = game::NormalizeVec2(0.0f, 0.0f);
		CHECK(Near(z.x, 0.0f) && Near(z.y, 0.0f));
		const game::Vec2f n = game::NormalizeVec2(3.0f, 4.0f);
		CHECK(Near(n.x, 0.6f) && Near(n.y, 0.8f));

		// Mouse aim converts screen Y-down to world Y-up
		const game::Vec2f aimUp = game::ComputeMouseAimWorld(500.0f, 200.0f, 500.0f, 400.0f);
		CHECK(Near(aimUp.x, 0.0f) && Near(aimUp.y, 1.0f));
		const game::Vec2f aimRightDown = game::ComputeMouseAimWorld(600.0f, 500.0f, 500.0f, 400.0f);
		CHECK(Near(aimRightDown.x, 0.70710678f) && Near(aimRightDown.y, -0.70710678f));
	}

	void TestComboLayersAndBeatWindow(int& failures) {
		CHECK(game::ComboToIntensityLayer(-1) == 0u);
		CHECK(game::ComboToIntensityLayer(0) == 0u);
		CHECK(game::ComboToIntensityLayer(4) == 0u);
		CHECK(game::ComboToIntensityLayer(5) == 1u);
		CHECK(game::ComboToIntensityLayer(11) == 1u);
		CHECK(game::ComboToIntensityLayer(12) == 2u);
		CHECK(game::ComboToIntensityLayer(21) == 2u);
		CHECK(game::ComboToIntensityLayer(22) == 3u);
		CHECK(game::ComboToIntensityLayer(34) == 3u);
		CHECK(game::ComboToIntensityLayer(35) == 4u);
		CHECK(game::ComboToIntensityLayer(120) == 4u);

		CHECK(Near(game::ComboProgressInTier(0), 0.0f));
		CHECK(Near(game::ComboProgressInTier(5), 0.0f));
		CHECK(Near(game::ComboProgressInTier(35), 1.0f));

		// Beat window near 0.0, wrapping near 1.0, and near 0.5
		CHECK(game::IsOnBeatWindow(0.0f));
		CHECK(game::IsOnBeatWindow(0.10f));
		CHECK(game::IsOnBeatWindow(0.92f));
		CHECK(game::IsOnBeatWindow(0.50f));
		CHECK(game::IsOnBeatWindow(0.41f));
		CHECK(!game::IsOnBeatWindow(0.25f));
		CHECK(!game::IsOnBeatWindow(0.75f));

		// Scroll speed scales with BPM and clamps safely
		CHECK(Near(game::ComputeScrollSpeed(128.0), 4.6f));
		CHECK(Near(game::ComputeScrollSpeed(64.0), 2.3f));
		CHECK(game::ComputeScrollSpeed(10.0) == game::ComputeScrollSpeed(40.0));
		CHECK(game::ComputeScrollSpeed(999.0) == game::ComputeScrollSpeed(240.0));
	}

	void VerifyOutwardWinding(const Mesh& mesh, const math::Vec3f& interiorCenter, int& failures) {
		CHECK(!mesh.vertices.empty());
		CHECK(!mesh.triangles.empty());
		for (const Triangle& t : mesh.triangles) {
			const math::Vec3f& p0 = mesh.vertices[static_cast<size_t>(t.i0)];
			const math::Vec3f& p1 = mesh.vertices[static_cast<size_t>(t.i1)];
			const math::Vec3f& p2 = mesh.vertices[static_cast<size_t>(t.i2)];
			const math::Vec3f normal = linalg::cross(p1 - p0, p2 - p0);
			const math::Vec3f centroid = (p0 + p1 + p2) * (1.0f / 3.0f);
			const math::Vec3f outwardDir = centroid - interiorCenter;
			CHECK(linalg::dot(normal, outwardDir) > 0.0f);
		}
	}

	void TestCustomSolidMeshWindings(int& failures) {
		const Mesh craft = game::CreatePlayerCraftMesh();
		VerifyOutwardWinding(craft, math::Vec3f{ 0.0f, -0.25f, 0.0f }, failures);

		const Mesh oct = game::CreateOctahedronMesh();
		VerifyOutwardWinding(oct, math::Vec3f{ 0.0f, 0.0f, 0.0f }, failures);
	}

} // namespace

int main() {
	int failures = 0;

	TestDeadzoneAndNormalization(failures);
	TestComboLayersAndBeatWindow(failures);
	TestCustomSolidMeshWindings(failures);

	if (failures == 0) {
		std::cout << "game_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "game_tests: " << failures << " check(s) failed.\n";
	return 1;
}
