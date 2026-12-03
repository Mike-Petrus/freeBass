#include "audio_engine/audio_engine.h"
#include "game/arena_game.h"
#include "game/arena_rules.h"
#include "game/color_palette.h"
#include "game/game_meshes.h"
#include "game/input_state.h"
#include "game/vfx_renderer.h"
#include "game/wing_visualizer.h"
#include "renderer/framebuffer.h"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>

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

	void TestPowerUpTimersAndWeaponStats(int& failures) {
		game::PowerUpState state;
		state.Reset();
		CHECK(!state.IsOverclockActive());
		CHECK(!state.IsMagnetActive());

		// Baseline starter gun: ~5.0 shots/sec, single center bolt
		const game::WeaponStats base = state.CurrentWeaponStats();
		CHECK(Near(base.fireInterval, 0.20f));
		CHECK(base.projectileCount == 1);
		CHECK(base.baseDamage == 1);
		CHECK(base.beatSyncedDamage == 2);

		// Activate Overclock (12s) -> faster fire rate + 3-bolt spread volley
		state.ActivateOverclock();
		CHECK(state.IsOverclockActive());
		CHECK(Near(state.overclockTimer, 12.0f));
		CHECK(!state.IsOverclockWarning());
		const game::WeaponStats oc = state.CurrentWeaponStats();
		CHECK(oc.fireInterval < base.fireInterval);
		CHECK(oc.projectileCount == 3);
		CHECK(oc.spreadAngleRad > 0.0f);

		// Countdown into last 2s warning window, then refresh/extend via second pickup
		state.Update(10.5f);
		CHECK(Near(state.overclockTimer, 1.5f));
		CHECK(state.IsOverclockWarning());
		state.ActivateOverclock();
		CHECK(Near(state.overclockTimer, 12.0f));
		CHECK(!state.IsOverclockWarning());

		// Extending while plenty of time remains caps at 1.5x (18.0s)
		state.ActivateOverclock();
		CHECK(Near(state.overclockTimer, 18.0f));

		// Expiration restores baseline starter gun
		state.Update(18.5f);
		CHECK(!state.IsOverclockActive());
		CHECK(Near(state.overclockTimer, 0.0f));
		const game::WeaponStats expired = state.CurrentWeaponStats();
		CHECK(Near(expired.fireInterval, base.fireInterval));
		CHECK(expired.projectileCount == 1);

		// PulseMagnet 10s lifecycle + last-2s warning + refresh
		state.ActivatePulseMagnet();
		CHECK(state.IsMagnetActive());
		CHECK(Near(state.magnetTimer, 10.0f));
		state.Update(8.5f);
		CHECK(state.IsMagnetWarning());
		state.ActivatePulseMagnet();
		CHECK(Near(state.magnetTimer, 10.0f));
		state.Update(10.5f);
		CHECK(!state.IsMagnetActive());
	}

	void TestChordGateSequenceTracking(int& failures) {
		// 3-step chord sequence
		game::ChordGateSequenceState seq3;
		seq3.Start(1, 3);
		CHECK(seq3.active && seq3.totalSteps == 3 && seq3.nextExpectedStep == 0);
		CHECK(!seq3.OnGateCleared(0));
		CHECK(seq3.nextExpectedStep == 1);
		// Duplicate step is ignored safely
		CHECK(!seq3.OnGateCleared(0));
		CHECK(seq3.clearedCount == 1);
		CHECK(!seq3.OnGateCleared(1));
		CHECK(seq3.nextExpectedStep == 2);
		CHECK(seq3.OnGateCleared(2));
		CHECK(seq3.completed);

		// 4-step chord sequence with a missed gate prevents completion and only fires miss once
		game::ChordGateSequenceState seq4;
		seq4.Start(2, 4);
		CHECK(!seq4.OnGateCleared(0));
		CHECK(seq4.OnGateMissed());
		CHECK(!seq4.OnGateMissed()); // Second miss in same sequence does not double-reset streak
		CHECK(!seq4.OnGateCleared(1));
		CHECK(!seq4.OnGateCleared(2));
		CHECK(!seq4.OnGateCleared(3));
		CHECK(!seq4.completed);
	}

	void TestPulseMineBlastRadiusClearing(int& failures) {
		struct MockHazard {
			float x = 0.0f;
			float y = 0.0f;
			bool active = true;
		};
		std::array<MockHazard, 4> hazards = {{
			{ 0.5f, 0.5f, true },   // Inside radius
			{ 3.0f, 1.5f, true },   // sqrt(9 + 2.25) = 3.35 <= 3.85 (inside)
			{ 4.5f, 0.0f, true },   // Outside radius
			{ 0.0f, 0.0f, false }   // Already inactive
		}};

		const int cleared = game::DetonatePulseMineBlast(0.0f, 0.0f, hazards);
		CHECK(cleared == 2);
		CHECK(!hazards[0].active);
		CHECK(!hazards[1].active);
		CHECK(hazards[2].active);
		CHECK(!hazards[3].active);
	}

	void TestNaturalBreakdownTriggersAudio(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);

		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);

		std::array<float, audio::AudioEngine::kRenderChunkFrames * 2u> stereoBuf{};

		// Path A: Natural 1x -> 2x -> 4x -> 8x -> fill breakdown charge to 100% -> 20x
		arena->GrantProgressionForTest(30, 0.0f, *vfx); // 6 + 10 + 14 = 30 -> 8x
		CHECK(arena->ActiveMultiplier() == 8);
		CHECK(!arena->InBreakdown());

		arena->GrantProgressionForTest(0, 100.0f, *vfx);
		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 20);
		CHECK(game::IsBreakdownWingMode(vfx->CurrentWingMode()));

		engine->RenderChunk(stereoBuf.data(), audio::AudioEngine::kRenderChunkFrames);
		CHECK(engine->IsBreakdownActive());
		CHECK(engine->ReadTelemetry().breakdownPhase == audio::kBreakdownPhaseTension);

		// Subsequent gameplay audio commands must NOT cancel the active breakdown
		engine->SetIntensityLayer(1u);
		engine->SetChordDegree(3);
		engine->TriggerTrackEvolution(1u);
		for (int c = 0; c < 12; ++c) {
			engine->RenderChunk(stereoBuf.data(), audio::AudioEngine::kRenderChunkFrames);
		}
		CHECK(engine->IsBreakdownActive());
		CHECK(engine->ReadTelemetry().breakdownPhase == audio::kBreakdownPhaseTension);

		// Path B: Shattering an Armored Breakdown Core also triggers 20x + AudioEngine Breakdown
		engine->InitOffline(music::GenreId::DarkTechno);
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		CHECK(!arena->InBreakdown());

		arena->SpawnBreakdownCoreAt(arena->PlayerX(), arena->PlayerY(), 4);
		game::InputState dashInput{};
		dashInput.aimX = 0.0f;
		dashInput.aimY = 1.0f;
		dashInput.dashPressed = true;
		arena->Update(0.016f, dashInput, engine->ReadTelemetry(), *vfx);

		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 20);
		engine->RenderChunk(stereoBuf.data(), audio::AudioEngine::kRenderChunkFrames);
		CHECK(engine->IsBreakdownActive());
		CHECK(engine->ReadTelemetry().breakdownPhase == audio::kBreakdownPhaseTension);
	}

	void TestPhaseSweepBarrierCollisionAndDash(int& failures) {
		// Pure gapped barrier collision rule checks (outside gap vs inside gap)
		CHECK(game::EvaluatePhaseBarrierCollision(0.0f, 0.0f, -4.8f, -4.8f, 0.37f, -4.8f, -4.8f, 0.34f, -3.0f, 1.0f, true, false, false, false, false) ==
			  game::BarrierCollisionResult::None);
		CHECK(game::EvaluatePhaseBarrierCollision(0.0f, 0.0f, -4.8f, -4.8f, 0.37f, -4.8f, -4.8f, 0.34f, -3.0f, 1.0f, false, false, false, false, false) ==
			  game::BarrierCollisionResult::DamagedPlayer);
		CHECK(game::EvaluatePhaseBarrierCollision(0.0f, 0.0f, -4.8f, -4.8f, 0.37f, -4.8f, -4.8f, 0.34f, -3.0f, 1.0f, false, false, false, false, true) ==
			  game::BarrierCollisionResult::ShatteredByDash);
		CHECK(game::EvaluatePhaseBarrierCollision(0.0f, 0.0f, -4.8f, -4.8f, 0.37f, -4.8f, -4.8f, 0.34f, 0.0f, 1.4f, false, false, false, false, false) ==
			  game::BarrierCollisionResult::CleanWeaveThroughGap);
		// Swept crossing in one fast dash step
		CHECK(game::EvaluatePhaseBarrierCollision(-5.2f, -4.1f, 0.37f, -4.5f, -4.6f, 0.34f, false, false, false, true) ==
			  game::BarrierCollisionResult::ShatteredByDash);

		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Non-dashing collision with solid beam segment deals 1 shield damage
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 45; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx); // Expire initial 0.6s invuln
		}
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);
		arena->SpawnPhaseSweepBarrierImmediate(arena->PlayerY() + 0.05f, 0.0f, -3.2f, 1.1f);
		CHECK(arena->ActiveBarrierCount() == 1);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields - 1);

		// 2. Dashing through a solid beam segment takes zero damage, shatters it, and awards high bonus score
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 45; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		const int64_t scoreBeforeDash = arena->Score();
		arena->SpawnPhaseSweepBarrierImmediate(arena->PlayerY() + 0.15f, 0.0f, -3.2f, 1.1f);
		CHECK(arena->ActiveBarrierCount() == 1);

		game::InputState dashInput{};
		dashInput.moveY = 1.0f;
		dashInput.aimX = 0.0f;
		dashInput.aimY = 1.0f;
		dashInput.dashPressed = true;
		arena->Update(0.016f, dashInput, engine->ReadTelemetry(), *vfx);

		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);
		CHECK(arena->ActiveBarrierCount() == 0);
		const int64_t dashDelta = arena->Score() - scoreBeforeDash;
		CHECK(dashDelta > 0);

		// 3. Weaving cleanly through the open gap requires no dash, deals no damage, and awards weave score
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 45; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		const int64_t scoreBeforeWeave = arena->Score();
		arena->SpawnPhaseSweepBarrierImmediate(arena->PlayerY() + 0.10f, 0.0f, 0.0f, 1.5f);
		arena->Update(0.032f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);
		CHECK(arena->Score() > scoreBeforeWeave);
		CHECK(dashDelta >= (arena->Score() - scoreBeforeWeave));
	}

	void TestColorPalettesAndWingModes(int& failures) {
		// Verify all 8 curated palettes and clamped channel interpolation
		CHECK(game::kColorPaletteCount == 8u);
		for (size_t i = 0; i < game::kColorPaletteCount; ++i) {
			const game::ColorPalette& p = game::GetColorPalette(game::PaletteFromIndex(i));
			CHECK(p.name != nullptr && p.name[0] != '\0');
			CHECK((p.primaryRail & 0xFFu) == 0xFFu);
			CHECK((p.secondaryGlow & 0xFFu) == 0xFFu);
			CHECK((p.wingLow & 0xFFu) == 0xFFu);
			CHECK((p.wingMid & 0xFFu) == 0xFFu);
			CHECK((p.wingHigh & 0xFFu) == 0xFFu);
			CHECK((p.accentFlash & 0xFFu) == 0xFFu);
		}

		// Edge / NaN / overdrive clamp safety
		const uint32_t cNeg = game::LerpRgbaClamped(0x102030FFu, 0xF0E0D0FFu, -2.5f);
		const uint32_t cOver = game::LerpRgbaClamped(0x102030FFu, 0xF0E0D0FFu, 3.5f);
		const uint32_t cNan = game::LerpRgbaClamped(0x102030FFu, 0xF0E0D0FFu, std::numeric_limits<float>::quiet_NaN());
		CHECK(cNeg == 0x102030FFu);
		CHECK(cOver == 0xF0E0D0FFu);
		CHECK(cNan == 0x102030FFu);

		const game::ColorPalette& pA = game::GetColorPalette(game::PaletteId::CyberNeon);
		const game::ColorPalette& pB = game::GetColorPalette(game::PaletteId::MoltenObsidian);
		const game::ColorPalette pMid = game::LerpColorPalette(pA, pB, 0.5f);
		CHECK((pMid.primaryRail & 0xFFu) == 0xFFu);
		const game::ColorPalette pOver = game::ApplyBreakdownOverdrive(pB, audio::kBreakdownPhaseDrop, 0.5f, 1.25f);
		CHECK((pOver.primaryRail & 0xFFu) == 0xFFu);
		CHECK((pOver.wingHigh & 0xFFu) == 0xFFu);

		game::PaletteController ctrl;
		ctrl.Reset(game::PaletteId::CyberNeon);
		CHECK(ctrl.TargetId() == game::PaletteId::CyberNeon);
		ctrl.CycleNext(1.5f);
		CHECK(ctrl.IsTransitioning());
		CHECK(ctrl.TargetId() == game::PaletteId::MoltenObsidian);
		for (int step = 0; step < 15; ++step) {
			ctrl.Update(0.05f); // 0.75s
		}
		CHECK(ctrl.IsTransitioning());
		for (int step = 0; step < 16; ++step) {
			ctrl.Update(0.05f); // +0.80s -> 1.55s >= 1.5s
		}
		CHECK(!ctrl.IsTransitioning());
		CHECK(ctrl.CurrentPalette().primaryRail == pB.primaryRail);

		// Wing mode counts, non-repeating normal selection, and breakdown-exclusive enforcement
		CHECK(game::kNormalWingModeCount == 7u);
		CHECK(game::kBreakdownWingModeCount == 2u);
		CHECK(game::kTotalWingModeCount == 9u);

		game::WingVisualizer wings(1280, 720, game::LaneRect{});
		wings.Reset();
		CHECK(!game::IsBreakdownWingMode(wings.CurrentMode()));

		for (int i = 0; i < 25; ++i) {
			const game::WingMode prev = wings.CurrentMode();
			wings.TriggerNextNormalMode();
			const game::WingMode next = wings.CurrentMode();
			CHECK(next != prev);
			CHECK(!game::IsBreakdownWingMode(next));
		}

		// Entering breakdown strictly picks a breakdown-exclusive mode
		wings.SetBreakdownVisualState(audio::kBreakdownPhaseTension, 0.25f);
		CHECK(game::IsBreakdownWingMode(wings.CurrentMode()));
		wings.SetBreakdownVisualState(audio::kBreakdownPhaseDrop, 0.5f);
		CHECK(game::IsBreakdownWingMode(wings.CurrentMode()));
		wings.SetBreakdownVisualState(audio::kBreakdownPhaseNone, 0.0f);
		CHECK(!game::IsBreakdownWingMode(wings.CurrentMode()));

		// Smoke-render all 9 wing modes into a framebuffer
		Framebuffer fb(320, 180);
		const game::LaneRect smallLane{ 100, 10, 220, 170, 120, 160 };
		audio::AudioTelemetry tel{};
		tel.rmsEnergy = 0.65f;
		tel.bassEnergy = 0.72f;
		tel.midEnergy = 0.55f;
		tel.highEnergy = 0.48f;
		tel.kickPulse = 0.80f;
		tel.beatPhase = 0.25f;
		tel.spectrum.fill(0.5f);
		for (size_t i = 0; i < tel.waveform.size(); ++i) {
			tel.waveform[i] = std::sin(static_cast<float>(i) * 0.15f) * 0.5f;
		}

		for (uint8_t m = 0; m < game::kTotalWingModeCount; ++m) {
			fb.Clear(0x000000FFu);
			const game::WingMode mode = static_cast<game::WingMode>(m);
			wings.TriggerTransition(mode);
			wings.SetBreakdownVisualState(game::IsBreakdownWingMode(mode) ? audio::kBreakdownPhaseDrop : audio::kBreakdownPhaseNone, 0.5f);
			wings.Update(0.016f, tel);
			wings.Render(fb, smallLane, pA, tel, 0.5f, pA.accentFlash);

			bool hasLitPixel = false;
			const uint32_t* pixels = fb.Data();
			const size_t pixelCount = static_cast<size_t>(fb.Width()) * static_cast<size_t>(fb.Height());
			for (size_t pxIdx = 0; pxIdx < pixelCount; ++pxIdx) {
				if ((pixels[pxIdx] & 0xFFFFFF00u) != 0u) {
					hasLitPixel = true;
					break;
				}
			}
			CHECK(hasLitPixel);
		}
	}

	void TestBezierModRailMechanics(int& failures) {
		// Pure cubic Bezier math checks
		const game::BezierPoint2D p0{ 0.0f, -4.8f };
		const game::BezierPoint2D p1{ 1.8f, -1.6f };
		const game::BezierPoint2D p2{ -1.8f, 1.6f };
		const game::BezierPoint2D p3{ 0.5f, 4.8f };
		const game::BezierPoint2D bStart = game::EvalCubicBezier(p0, p1, p2, p3, 0.0f);
		const game::BezierPoint2D bEnd = game::EvalCubicBezier(p0, p1, p2, p3, 1.0f);
		CHECK(std::abs(bStart.x - p0.x) < 1e-4f && std::abs(bStart.y - p0.y) < 1e-4f);
		CHECK(std::abs(bEnd.x - p3.x) < 1e-4f && std::abs(bEnd.y - p3.y) < 1e-4f);
		const game::BezierPoint2D tanMid = game::EvalCubicBezierTangent(p0, p1, p2, p3, 0.5f);
		CHECK(tanMid.y > 1.0f);

		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::MelodicHouse);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Lock onto entry ring, fire while riding (clearing a hazard ahead), advance along t, and complete cleanly
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnBezierModRailImmediate(
			{ arena->PlayerX(), arena->PlayerY() + 0.1f },
			{ 0.4f, arena->PlayerY() + 3.0f },
			{ 0.2f, arena->PlayerY() + 6.0f },
			{ 0.0f, arena->PlayerY() + 9.0f });
		arena->SpawnSweepingSentinelAt(arena->PlayerX(), arena->PlayerY() + 2.2f, 0.05f, 0.0f);
		CHECK(arena->ActiveRailCount() == 1);
		CHECK(arena->ActiveSentinelCount() == 1);

		game::InputState shootInput = idleInput;
		shootInput.fireHeld = true;
		arena->Update(0.016f, shootInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->IsRailLocked());

		bool reachedCompletion = false;
		const int64_t scoreAtLock = arena->Score();
		for (int i = 0; i < 200; ++i) {
			arena->Update(0.02f, shootInput, engine->ReadTelemetry(), *vfx);
			if (!arena->IsRailLocked()) {
				reachedCompletion = true;
				break;
			}
		}
		CHECK(arena->ActiveSentinelCount() == 0);
		CHECK(reachedCompletion);
		CHECK(arena->Score() > scoreAtLock);

		// 2. Chained Bezier Rails: mid-rail Dash does NOT eject; off-beat & on-beat Dash in exit launch zone (>= 0.72) chain to Segment 2
		auto runDashChainWithPhase = [&](float beatPhase, bool& outPerf, int& outChainIdx) -> int64_t {
			arena->Reset(*vfx);
			arena->EnterFreeFlightForTest(*vfx);
			arena->SpawnChainedBezierRailsImmediate(2);
			audio::AudioTelemetry tel = engine->ReadTelemetry();
			tel.beatPhase = beatPhase;
			arena->Update(0.016f, idleInput, tel, *vfx);
			CHECK(arena->IsRailLocked());
			CHECK(arena->LockedRailChainIndex() == 0);

			// Mid-rail dash must keep ship committed on Segment 0
			game::InputState dashInput = idleInput;
			dashInput.dashPressed = true;
			arena->Update(0.016f, dashInput, tel, *vfx);
			CHECK(arena->LockedRailChainIndex() == 0);

			for (int i = 0; i < 80; ++i) {
				arena->Update(0.02f, idleInput, tel, *vfx);
				if (arena->LockedRailProgress() >= game::kBezierChainLaunchMinT) {
					break;
				}
			}
			CHECK(arena->LockedRailProgress() >= game::kBezierChainLaunchMinT);
			arena->Update(0.016f, dashInput, tel, *vfx);
			outPerf = arena->LastRailChainWasPerfect();
			outChainIdx = arena->LockedRailChainIndex();
			CHECK(arena->IsRailLocked());
			CHECK(arena->LockedRailChainProgress() >= 0.50f);
			for (int i = 0; i < 15; ++i) {
				arena->Update(0.02f, idleInput, tel, *vfx);
			}
			CHECK(arena->LockedRailChainProgress() > 0.55f);
			return arena->Score();
		};

		bool perfOff = true;
		int idxOff = -1;
		const int64_t offBeatScore = runDashChainWithPhase(0.25f, perfOff, idxOff);
		CHECK(!perfOff);
		CHECK(idxOff == 1);

		bool perfOn = false;
		int idxOn = -1;
		const int64_t onBeatScore = runDashChainWithPhase(0.02f, perfOn, idxOn);
		CHECK(perfOn);
		CHECK(idxOn == 1);
		CHECK(onBeatScore > offBeatScore);

		// 3. Natural exit launch (no Dash pressed) still magnetically captures Segment 2 cleanly
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnChainedBezierRailsImmediate(2);
		bool capturedNaturally = false;
		for (int i = 0; i < 120; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			if (arena->IsRailLocked() && arena->LockedRailChainIndex() == 1) {
				capturedNaturally = true;
				break;
			}
		}
		CHECK(capturedNaturally);
	}

	void TestHeavyJuggernautAndSweepingSentinel(int& failures) {
		// Pure Sentinel sweep oscillation stays strictly inside lane bounds
		for (int step = 0; step < 32; ++step) {
			const float sx = game::EvaluateSentinelSweepX(3.5f, 3.0f, 0.4f, static_cast<float>(step) * 0.25f, 5.3f);
			CHECK(sx >= -5.3f && sx <= 5.3f);
		}

		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::GrooveMetal);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState fireInput{};
		fireInput.aimX = 0.0f;
		fireInput.aimY = 1.0f;
		fireInput.fireHeld = true;

		// 1. HeavyJuggernaut withstands single hit and shatters after enough shots for big bonus score
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnHeavyJuggernautAt(arena->PlayerX(), arena->PlayerY() + 2.4f, 5);
		const int64_t scoreBeforeJug = arena->Score();
		for (int i = 0; i < 65; ++i) {
			arena->Update(0.016f, fireInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->Score() > scoreBeforeJug + 200);

		// 2. SweepingSentinel oscillates horizontally and can be destroyed by player fire
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnSweepingSentinelAt(0.0f, arena->PlayerY() + 2.8f, 2.2f, 0.2f);
		CHECK(arena->ActiveSentinelCount() == 1);
		const float initialX = arena->GetFirstSentinelX();
		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;
		arena->Update(0.18f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(std::abs(arena->GetFirstSentinelX() - initialX) > 0.01f);

		// Center sentinel and shoot it down
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnSweepingSentinelAt(0.0f, arena->PlayerY() + 2.0f, 0.1f, 0.0f);
		const int64_t scoreBeforeSen = arena->Score();
		for (int i = 0; i < 40; ++i) {
			arena->Update(0.016f, fireInput, engine->ReadTelemetry(), *vfx);
			if (arena->ActiveSentinelCount() == 0) {
				break;
			}
		}
		CHECK(arena->ActiveSentinelCount() == 0);
		CHECK(arena->Score() > scoreBeforeSen);
	}

	void TestLockInBuildAndRelockRing(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		arena->Reset(*vfx);
		CHECK(arena->PlayMode() == game::ArenaPlayMode::LockInBuild);
		CHECK(!arena->IsEvolutionBridge());
		CHECK(arena->ActiveBuildTargetWalls() == game::kLockInInitialWalls);
		CHECK(arena->BuildWallsResolved() == 0);

		// Shooting is disabled during LockInBuild
		game::InputState fireDuringLock{};
		fireDuringLock.aimX = 0.0f;
		fireDuringLock.aimY = 1.0f;
		fireDuringLock.fireHeld = true;
		for (int i = 0; i < 36; ++i) {
			arena->Update(0.02f, fireDuringLock, engine->ReadTelemetry(), *vfx); // Also expires initial 0.6s invuln
			CHECK(arena->ActiveProjectileCount() == 0);
		}

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// Wall 1: pass Safe center lane (slot 1 at X = 0.0)
		arena->SpawnBuildGateWallImmediate(1, arena->PlayerY() + 0.04f, 1, 2);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->BuildWallsResolved() == 1);
		CHECK(arena->SwitchBonusStreak() == 0);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);

		// Partial-width Complex sub-gate on right side while player is on Left (Simple) -> ZERO shield penalty & no buildWallsResolved increment
		arena->SpawnPartialSubGateImmediate(1, arena->PlayerY() + 0.04f, true, true, 1u);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);
		CHECK(arena->BuildWallsResolved() == 1);
		CHECK(arena->BuildRhythmHits() == 0);

		// Move right toward slot 2 (X = +3.70) and pass Complex partial sub-gate & full wall -> triggers rhythm hit & SWITCH BONUS
		game::InputState moveRight = idleInput;
		moveRight.moveX = 1.0f;
		for (int i = 0; i < 35; ++i) {
			arena->Update(0.02f, moveRight, engine->ReadTelemetry(), *vfx);
			if (arena->PlayerX() >= 3.2f) {
				break;
			}
		}
		CHECK(arena->PlayerX() >= 3.0f);
		arena->SpawnPartialSubGateImmediate(1, arena->PlayerY() + 0.04f, true, true, 2u);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->BuildRhythmHits() == 1);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);

		arena->SpawnBuildGateWallImmediate(2, arena->PlayerY() + 0.04f, 0, 2, 1);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->BuildWallsResolved() == 2);
		CHECK(arena->SwitchBonusStreak() == 1);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields);

		// Wall 3: hit solid wall segment (openings only at slots 0 & 1 while player is at slot 2) -> -1 shield & resets switch streak
		arena->SpawnBuildGateWallImmediate(3, arena->PlayerY() + 0.04f, 0, 1);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->BuildWallsResolved() == 3);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields - 1);
		CHECK(arena->SwitchBonusStreak() == 0);

		// Walls 4..6 unlock FreeFlight cleanly
		for (int wNum = 4; wNum <= 6; ++wNum) {
			arena->SpawnBuildGateWallImmediate(wNum, arena->PlayerY() + 0.04f, 0, 1, 2);
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->BuildWallsResolved() == wNum);
		}
		CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);

		// Re-Lock Evolution Ring triggers 3-wall Seamless Evolution Bridge
		arena->SpawnReLockEvolutionRingAt(arena->PlayerX(), arena->PlayerY() + 0.04f);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->PlayMode() == game::ArenaPlayMode::LockInBuild);
		CHECK(arena->IsEvolutionBridge());
		CHECK(arena->ActiveBuildTargetWalls() == game::kEvolutionBridgeWalls);
		CHECK(arena->BuildWallsResolved() == 0);
		CHECK(arena->EvolutionCount() >= 1);

		for (int bw = 1; bw <= 3; ++bw) {
			arena->SpawnBuildGateWallImmediate(bw, arena->PlayerY() + 0.04f, 0, 1, 2);
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);
	}

	void TestUnisonBreakSyncAndOnBeatWindow(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::GrooveMetal);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		// 1. Destroying UnisonBreakCore awards score & triggers Unison Break
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnUnisonBreakCoreAt(arena->PlayerX(), arena->PlayerY() + 1.6f, 2);
		const int64_t scoreBefore = arena->Score();
		game::InputState fireInput{};
		fireInput.aimX = 0.0f;
		fireInput.aimY = 1.0f;
		fireInput.fireHeld = true;
		for (int i = 0; i < 30; ++i) {
			arena->Update(0.016f, fireInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->Score() > scoreBefore);

		// 2. Incrementing unisonHitCounter while signatureBreakActive == 2 spawns vertical-only pillars & scaling vertical missiles
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SetEvolutionCountForTest(0);
		audio::AudioTelemetry tel{};
		tel.bpm = 132.0;
		tel.signatureBreakActive = 2u;
		tel.unisonHitCounter = 0u;
		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;
		arena->Update(0.016f, idleInput, tel, *vfx);

		tel.unisonHitCounter = 1u;
		arena->Update(0.016f, idleInput, tel, *vfx);
		CHECK(arena->ActiveUnisonLaserCount() == 1);
		CHECK(arena->ActiveUnisonMissileCount() == 2);
		CHECK(arena->AllActiveUnisonLasersAreVertical());
		CHECK(arena->AllActiveUnisonMissilesAreVertical());

		// Scaling check at higher evolution wave
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SetEvolutionCountForTest(2);
		tel.unisonHitCounter = 0u;
		arena->Update(0.016f, idleInput, tel, *vfx);
		tel.unisonHitCounter = 1u;
		arena->Update(0.016f, idleInput, tel, *vfx);
		CHECK(arena->ActiveUnisonLaserCount() == 2);
		CHECK(arena->ActiveUnisonMissileCount() == 4);
		CHECK(arena->AllActiveUnisonLasersAreVertical());
		CHECK(arena->AllActiveUnisonMissilesAreVertical());

		// 3. On-Beat window (+50% bonus score) vs off-beat
		CHECK(game::IsOnBeatWindow(0.02f));
		CHECK(!game::IsOnBeatWindow(0.25f));

		auto runShatterWithPhase = [&](float beatPhase) -> int64_t {
			arena->Reset(*vfx);
			arena->EnterFreeFlightForTest(*vfx);
			arena->SpawnUnisonBreakCoreAt(arena->PlayerX(), arena->PlayerY() + 0.1f, 2);
			audio::AudioTelemetry beatTel{};
			beatTel.bpm = 132.0;
			beatTel.beatPhase = beatPhase;
			game::InputState dash{};
			dash.aimX = 0.0f;
			dash.aimY = 1.0f;
			dash.dashPressed = true;
			arena->Update(0.016f, dash, beatTel, *vfx);
			return arena->Score();
		};

		const int64_t onBeatScore = runShatterWithPhase(0.02f);
		const int64_t offBeatScore = runShatterWithPhase(0.25f);
		CHECK(onBeatScore > offBeatScore);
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
	TestPowerUpTimersAndWeaponStats(failures);
	TestChordGateSequenceTracking(failures);
	TestPulseMineBlastRadiusClearing(failures);
	TestNaturalBreakdownTriggersAudio(failures);
	TestPhaseSweepBarrierCollisionAndDash(failures);
	TestColorPalettesAndWingModes(failures);
	TestBezierModRailMechanics(failures);
	TestHeavyJuggernautAndSweepingSentinel(failures);
	TestLockInBuildAndRelockRing(failures);
	TestUnisonBreakSyncAndOnBeatWindow(failures);

	if (failures == 0) {
		std::cout << "game_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "game_tests: " << failures << " check(s) failed.\n";
	return 1;
}
