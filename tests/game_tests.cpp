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

	void TestMultiplierLadderAndBreakdownReset(int& failures) {
		game::TrackProgressionState state;
		state.Reset();
		CHECK(state.ActiveMultiplier() == 1);
		CHECK(!state.IsAtMaxLadderTier());
		CHECK(!state.inBreakdown);

		// Score multiplies by current tier (1x)
		state.AddScore(10);
		CHECK(state.score == 10);

		// Climb 1x -> 2x -> 4x -> 8x via thresholds {6, 10, 14}
		CHECK(!state.AdvanceMultiplierProgress(6));
		CHECK(state.ActiveMultiplier() == 2);
		state.AddScore(10);
		CHECK(state.score == 30);

		CHECK(!state.AdvanceMultiplierProgress(10));
		CHECK(state.ActiveMultiplier() == 4);

		CHECK(!state.AdvanceMultiplierProgress(14));
		CHECK(state.ActiveMultiplier() == 8);
		CHECK(state.IsAtMaxLadderTier());
		CHECK(Near(state.breakdownCharge, 0.0f));

		// Charge breakdown at 8x, then verify damage drops 1 tier and clears charge
		CHECK(!state.AdvanceMultiplierProgress(0, 45.0f));
		CHECK(Near(state.breakdownCharge, 45.0f));
		state.OnShieldDamage();
		CHECK(state.ActiveMultiplier() == 4);
		CHECK(Near(state.breakdownCharge, 0.0f));

		// Climb back to 8x and fill meter to 100% -> triggers 20x Breakdown
		CHECK(!state.AdvanceMultiplierProgress(14));
		CHECK(state.ActiveMultiplier() == 8);
		CHECK(!state.AdvanceMultiplierProgress(0, 60.0f));
		CHECK(state.AdvanceMultiplierProgress(0, 40.0f));
		CHECK(state.inBreakdown);
		CHECK(state.ActiveMultiplier() == 20);

		const int64_t scoreBefore = state.score;
		state.AddScore(10);
		CHECK(state.score == scoreBefore + 200);

		// Preserve trackSection across breakdown finish and reset multiplier to 1x
		state.trackSection = 2u;
		state.FinishBreakdown(250);
		CHECK(!state.inBreakdown);
		CHECK(state.ActiveMultiplier() == 1);
		CHECK(state.score == scoreBefore + 200 + 250 * 20);
		CHECK(state.trackSection == 2u);
		CHECK(Near(state.breakdownCharge, 0.0f));

		// Shattering Armored Breakdown Core forces breakdown immediately
		CHECK(state.ForceTriggerBreakdown());
		CHECK(state.inBreakdown);
		CHECK(state.ActiveMultiplier() == 20);
	}

	void TestGateStreakAndTrackEvolution(int& failures) {
		game::TrackProgressionState state;
		state.Reset();
		CHECK(state.consecutiveGates == 0);
		CHECK(state.trackSection == 0u);

		CHECK(!state.OnGateCompleted());
		CHECK(state.consecutiveGates == 1);
		CHECK(!state.OnGateCompleted());
		CHECK(state.consecutiveGates == 2);

		// Missing a gate resets the streak cleanly
		state.OnGateMissed();
		CHECK(state.consecutiveGates == 0);

		// 3 consecutive gates trigger Track Evolution & advance section 0 -> 1 -> 2 -> 3 -> 0
		for (uint8_t expectedSection = 1u; expectedSection <= 4u; ++expectedSection) {
			CHECK(!state.OnGateCompleted());
			CHECK(!state.OnGateCompleted());
			CHECK(state.OnGateCompleted());
			CHECK(state.consecutiveGates == 0);
			CHECK(state.trackSection == (expectedSection % game::kTrackSectionCount));
		}
		CHECK(state.totalEvolutions == 4);
	}

	void TestPlayerScaleTuning(int& failures) {
		CHECK(Near(game::kPlayerScaleFactor, 0.85f));
		CHECK(Near(game::kPlayerHitRadius, 0.44f * 0.85f));
		CHECK(Near(game::kPlayerMeshScale, 0.78f * 0.85f));
		CHECK(Near(game::kPlayerAfterimageScale, 0.75f * 0.85f));
	}

} // namespace

int main() {
	int failures = 0;

	TestDeadzoneAndNormalization(failures);
	TestComboLayersAndBeatWindow(failures);
	TestCustomSolidMeshWindings(failures);
	TestMultiplierLadderAndBreakdownReset(failures);
	TestGateStreakAndTrackEvolution(failures);
	TestPlayerScaleTuning(failures);

	if (failures == 0) {
		std::cout << "game_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "game_tests: " << failures << " check(s) failed.\n";
	return 1;
}
