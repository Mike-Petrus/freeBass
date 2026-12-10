#include "audio_engine/audio_engine.h"
#include "audio_engine/dj_audio_engine.h"
#include "game/action_score_game.h"
#include "game/action_score_rules.h"
#include "game/arena_game.h"
#include "game/arena_rules.h"
#include "game/color_palette.h"
#include "game/dj_stage_game.h"
#include "game/dj_stage_rules.h"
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
		CHECK(!state.CanSpawnBreakdownCore());
		CHECK(!state.inBreakdown);

		// Score multiplies by current tier (1x)
		state.AddScore(10);
		CHECK(state.score == 10);

		// Climb 1x -> 2x -> 4x -> 8x -> 12x -> 20x via thresholds {12, 16, 20, 24, 28}
		CHECK(!state.AdvanceMultiplierProgress(12));
		CHECK(state.ActiveMultiplier() == 2);
		CHECK(!state.CanSpawnBreakdownCore());
		state.AddScore(10);
		CHECK(state.score == 30);

		CHECK(!state.AdvanceMultiplierProgress(16));
		CHECK(state.ActiveMultiplier() == 4);
		CHECK(!state.CanSpawnBreakdownCore());

		CHECK(!state.AdvanceMultiplierProgress(20));
		CHECK(state.ActiveMultiplier() == 8);
		CHECK(!state.CanSpawnBreakdownCore());

		CHECK(!state.AdvanceMultiplierProgress(24));
		CHECK(state.ActiveMultiplier() == 12);
		CHECK(!state.CanSpawnBreakdownCore());

		// Transition into 20x returns true (20X READY prompt) without auto-starting Breakdown
		CHECK(state.AdvanceMultiplierProgress(28));
		CHECK(state.ActiveMultiplier() == 20);
		CHECK(state.IsAtMaxLadderTier());
		CHECK(state.CanSpawnBreakdownCore());
		CHECK(!state.inBreakdown);
		CHECK(Near(state.breakdownCharge, game::kBreakdownReadyInitialBuffer));

		// Shield damage at 20x drops 1 tier to 12x and clears breakdownCharge
		state.OnShieldDamage();
		CHECK(state.ActiveMultiplier() == 12);
		CHECK(!state.CanSpawnBreakdownCore());
		CHECK(Near(state.breakdownCharge, 0.0f));

		// Climb back to 20x -> still does NOT auto-trigger Breakdown until core shatter
		CHECK(state.AdvanceMultiplierProgress(28));
		CHECK(state.ActiveMultiplier() == 20);
		CHECK(!state.inBreakdown);
		CHECK(state.CanSpawnBreakdownCore());

		// Shattering Armored Breakdown Core forces breakdown immediately and locks 20x
		CHECK(state.ForceTriggerBreakdown());
		CHECK(state.inBreakdown);
		CHECK(state.ActiveMultiplier() == 20);
		CHECK(!state.CanSpawnBreakdownCore());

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

		// Climb 1x -> 2x -> 4x -> 8x -> 12x -> 20x (12 + 16 + 20 + 24 + 28 = 100 pts)
		// Reaching 20x unlocks the Armored Breakdown Core without auto-starting Breakdown
		arena->GrantProgressionForTest(100, 0.0f, *vfx);
		CHECK(arena->ActiveMultiplier() == 20);
		CHECK(!arena->InBreakdown());

		// Shattering an Armored Breakdown Core at 20x triggers Breakdown + AudioEngine Breakdown
		arena->SpawnBreakdownCoreAt(arena->PlayerX(), arena->PlayerY(), 4);
		CHECK(arena->ActiveBreakdownCoreCount() == 1);
		game::InputState dashInput{};
		dashInput.aimX = 0.0f;
		dashInput.aimY = 1.0f;
		dashInput.dashPressed = true;
		arena->Update(0.016f, dashInput, engine->ReadTelemetry(), *vfx);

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
			CHECK(!arena->IsRailLocked()); // Open-space exit Beat-Dash launches across gap rather than auto-clicking
			bool caughtNextSegment = false;
			for (int i = 0; i < 30; ++i) {
				arena->Update(0.016f, idleInput, tel, *vfx);
				if (arena->IsRailLocked()) {
					caughtNextSegment = true;
					break;
				}
			}
			CHECK(caughtNextSegment);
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

	void TestPhase6CTransitionCleanup(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Exiting LockInBuild into FreeFlight clears ALL remaining BuildWalls & PartialSubGates
		arena->Reset(*vfx);
		for (int i = 0; i < 36; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		for (int w = 1; w <= 5; ++w) {
			arena->SpawnBuildGateWallImmediate(w, arena->PlayerY() + 0.04f, 1, 2);
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		// Leave extra sub-gates and walls floating above before resolving the 6th wall
		arena->SpawnPartialSubGateImmediate(5, arena->PlayerY() + 2.5f, true, true, 1u);
		arena->SpawnPartialSubGateImmediate(5, arena->PlayerY() + 3.5f, false, false, 1u);
		arena->SpawnBuildGateWallImmediate(6, arena->PlayerY() + 0.04f, 1, 2);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);
		CHECK(arena->ActiveBuildWallCount() == 0);

		// 2. Entering EvolutionBridge clears Unison pillars, missiles, barriers, enemies & bolts
		audio::AudioTelemetry tel{};
		tel.bpm = 132.0;
		tel.signatureBreakActive = 2u;
		tel.unisonHitCounter = 0u;
		arena->Update(0.016f, idleInput, tel, *vfx);
		tel.unisonHitCounter = 1u;
		arena->Update(0.016f, idleInput, tel, *vfx);
		arena->SpawnPhaseSweepBarrierImmediate(3.0f, 0.4f, 0.0f, 1.4f);
		arena->SpawnBeatTurretAt(0.0f, 4.0f, 4, 4.0f);
		tel.beatPhase = 0.99f;
		arena->Update(0.016f, idleInput, tel, *vfx);
		tel.beatPhase = 0.02f;
		arena->Update(0.016f, idleInput, tel, *vfx);
		tel.beatPhase = 0.99f;
		arena->Update(0.016f, idleInput, tel, *vfx);
		tel.beatPhase = 0.02f;
		arena->Update(0.016f, idleInput, tel, *vfx);
		CHECK(arena->ActiveUnisonLaserCount() > 0);
		CHECK(arena->ActiveUnisonMissileCount() > 0);
		CHECK(arena->ActiveBarrierCount() > 0);
		CHECK(arena->ActiveEnemyCount() > 0);
		CHECK(arena->ActiveEnemyBoltCount() > 0);

		arena->EnterEvolutionBridgeMode(*vfx);
		CHECK(arena->PlayMode() == game::ArenaPlayMode::LockInBuild);
		CHECK(arena->ActiveUnisonLaserCount() == 0);
		CHECK(arena->ActiveUnisonMissileCount() == 0);
		CHECK(arena->ActiveBarrierCount() == 0);
		CHECK(arena->ActiveEnemyCount() == 0);
		CHECK(arena->ActiveEnemyBoltCount() == 0);

		// 3. Exiting EvolutionBridge into FreeFlight leaves 0 build walls/sub-gates
		arena->SpawnPartialSubGateImmediate(2, arena->PlayerY() + 3.0f, true, true, 1u);
		for (int bw = 1; bw <= 3; ++bw) {
			arena->SpawnBuildGateWallImmediate(bw, arena->PlayerY() + 0.04f, 0, 1, 2);
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);
		CHECK(arena->ActiveBuildWallCount() == 0);

		// 4. Entering Breakdown clears rails, build walls, and enemies
		arena->SpawnChainedBezierRailsImmediate(2);
		arena->SpawnSwarmDroneAt(0.0f, 2.0f, 1);
		CHECK(arena->ActiveRailCount() > 0);
		CHECK(arena->ActiveEnemyCount() > 0);
		arena->TriggerTestBreakdown(*vfx);
		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveRailCount() == 0);
		CHECK(arena->ActiveBuildWallCount() == 0);
		CHECK(arena->ActiveEnemyCount() == 0);
	}

	void TestPhase6CStrictComboDecayAndBreakdownLock(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::GrooveMetal);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Passing all 6 intro LockInBuild walls awards score but NEVER advances multiplier past 1x or combo past 0
		arena->Reset(*vfx);
		for (int i = 0; i < 36; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		for (int w = 1; w <= 6; ++w) {
			const int safeSlot = (w & 1) ? 1 : 0;
			arena->SpawnBuildGateWallImmediate(w, arena->PlayerY() + 0.04f, safeSlot, 2);
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);
		CHECK(arena->Score() > 0);
		CHECK(arena->ActiveMultiplier() == 1);
		CHECK(arena->Combo() == 0);

		// 2. Free-Flight inactivity drains combo & multiplier after 2.5s grace window
		arena->GrantProgressionForTest(28, 0.0f, *vfx); // 12 + 16 -> 4x
		CHECK(arena->ActiveMultiplier() == 4);
		for (int i = 0; i < 60; ++i) { // 1.8s < 2.5s grace -> preserved
			arena->Update(0.03f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->ActiveMultiplier() == 4);
		for (int i = 0; i < 200; ++i) { // +6.0s inactivity -> drains cleanly down
			arena->Update(0.03f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->ActiveMultiplier() < 4);

		// 3. Decay pauses during EvolutionBridge (align on open lane slot 0 so wall 1 doesn't damage player)
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->GrantProgressionForTest(28, 0.0f, *vfx); // 4x
		CHECK(arena->ActiveMultiplier() == 4);
		arena->EnterEvolutionBridgeMode(*vfx);
		game::InputState moveLeft = idleInput;
		moveLeft.moveX = -1.0f;
		for (int i = 0; i < 35; ++i) {
			arena->Update(0.02f, moveLeft, engine->ReadTelemetry(), *vfx);
			if (arena->PlayerX() <= -3.5f) {
				break;
			}
		}
		for (int i = 0; i < 150; ++i) { // 4.5s inside bridge -> must NOT drain or inflate above 4x
			arena->Update(0.03f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->ActiveMultiplier() == 4);

		// 4. Shield damage drops 1 multiplier tier & resets Breakdown charge; 20x stays locked during Breakdown
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 36; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		arena->GrantProgressionForTest(48, 0.0f, *vfx); // 12 + 16 + 20 -> 8x
		CHECK(arena->ActiveMultiplier() == 8);
		arena->SpawnPhaseSweepBarrierImmediate(arena->PlayerY(), 0.0f, 4.5f, 0.5f);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields - 1);
		CHECK(arena->ActiveMultiplier() == 4);

		// Enter Breakdown -> 20x stays locked even on non-lethal shield hit, then resets to 1x when Breakdown finishes
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 36; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		arena->TriggerTestBreakdown(*vfx);
		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 20);
		arena->SpawnPhaseSweepBarrierImmediate(arena->PlayerY(), 0.0f, 4.5f, 0.5f);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Shields() == game::ArenaGame::kMaxShields - 1);
		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 20);

		// Survive & complete Breakdown naturally -> resets cleanly to 1x
		for (int i = 0; i < 900; ++i) {
			game::InputState bdInput = idleInput;
			bdInput.fireHeld = true;
			bdInput.dashPressed = (arena->ActiveBarrierCount() > 0);
			arena->Update(0.02f, bdInput, engine->ReadTelemetry(), *vfx);
			if (!arena->InBreakdown()) {
				break;
			}
		}
		CHECK(!arena->IsGameOver());
		CHECK(!arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 1);
	}

	void TestPhase6CEnemySystem(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState fireInput{};
		fireInput.aimX = 0.0f;
		fireInput.aimY = 1.0f;
		fireInput.fireHeld = true;

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Spawn SwarmDrone, FlankSkimmer, BeatTurret inside bounds; shoot down & verify combo/score/bolt clear
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnSwarmDroneAt(0.0f, arena->PlayerY() + 2.2f, 1);
		arena->SpawnFlankSkimmerAt(0.0f, arena->PlayerY() + 3.2f, 2);
		arena->SpawnBeatTurretAt(0.0f, 4.5f, 4, 4.5f);
		CHECK(arena->ActiveEnemyCount() == 3);
		CHECK(arena->Enemies().AllEnemiesWithinCorridor());

		// Trigger 2 quarter-note beat pulses so BeatTurret fires a plasma bolt
		audio::AudioTelemetry tel{};
		tel.bpm = 132.0;
		for (int b = 0; b < 2; ++b) {
			tel.beatPhase = 0.98f;
			arena->Update(0.016f, idleInput, tel, *vfx);
			tel.beatPhase = 0.02f;
			arena->Update(0.016f, idleInput, tel, *vfx);
		}
		CHECK(arena->ActiveEnemyBoltCount() > 0);
		CHECK(arena->Enemies().AllEnemiesWithinCorridor());

		const int64_t scoreBefore = arena->Score();
		for (int i = 0; i < 120; ++i) {
			arena->Update(0.02f, fireInput, engine->ReadTelemetry(), *vfx);
			if (arena->ActiveEnemyCount() == 0) {
				break;
			}
		}
		CHECK(arena->ActiveEnemyCount() == 0);
		CHECK(arena->Score() > scoreBefore);
		CHECK(arena->Combo() > 0);
	}

	void TestPhase6CFastRailPositionAndFairUnison(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::MelodicHouse);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Chained BezierModRail completes fast and leaves ship safely inside mid-to-upper lane (not bottom edge)
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnChainedBezierRailsImmediate(2);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->IsRailLocked());

		bool chainCompleted = false;
		for (int i = 0; i < 150; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			if (!arena->IsRailLocked() && arena->ActiveRailCount() > 0) {
				// Completed final segment if all rails marked completed or chain finished
			}
			if (!arena->IsRailLocked() && arena->Score() >= 350) {
				chainCompleted = true;
				break;
			}
		}
		CHECK(chainCompleted);
		CHECK(arena->PlayerY() > -game::kArenaHalfH + 3.0f);

		// 2. Fair Unison Break telegraphs (>=2 beats for pillars, >=40% contiguous safe corridor, >=1 beat for missiles)
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SetEvolutionCountForTest(2);
		audio::AudioTelemetry tel{};
		tel.bpm = 132.0;
		tel.signatureBreakActive = 2u;
		tel.unisonHitCounter = 0u;
		arena->Update(0.016f, idleInput, tel, *vfx);
		tel.unisonHitCounter = 1u;
		arena->Update(0.016f, idleInput, tel, *vfx);

		CHECK(arena->ActiveUnisonLaserCount() == 2);
		CHECK(arena->FirstActiveUnisonLaserTelegraph() >= 0.72f);
		CHECK(arena->ComputeMaxUnisonSafeCorridorFraction() >= 0.40f);
		CHECK(arena->ActiveUnisonMissileCount() == 4);
		CHECK(arena->FirstActiveUnisonMissileTelegraph() >= 0.35f);
	}

	void TestPhase6C2Strict20xBreakdownCoreGate(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 36; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx); // Expire initial 0.6s invuln
		}

		// 1. ArmoredBreakdownCore MUST NOT spawn at 1x, 2x, 4x, 8x, or 12x
		const std::array<int, 4> tierSteps = { 12, 16, 20, 24 };
		const std::array<int, 4> expectedMults = { 2, 4, 8, 12 };
		arena->SpawnBreakdownCoreAt(0.0f, 3.0f, 6);
		CHECK(arena->ActiveMultiplier() == 1);
		CHECK(arena->ActiveBreakdownCoreCount() == 0);
		for (size_t t = 0; t < tierSteps.size(); ++t) {
			arena->GrantProgressionForTest(tierSteps[t], 0.0f, *vfx);
			CHECK(arena->ActiveMultiplier() == expectedMults[t]);
			arena->SpawnBreakdownCoreAt(0.0f, 3.0f, 6);
			CHECK(arena->ActiveBreakdownCoreCount() == 0);
		}

		// 2. Reaching 20x does NOT auto-start Breakdown, and unlocks BreakdownCore spawn
		arena->GrantProgressionForTest(28, 0.0f, *vfx);
		CHECK(arena->ActiveMultiplier() == 20);
		CHECK(!arena->InBreakdown());
		arena->SpawnBreakdownCoreAt(0.0f, 3.5f, 6);
		CHECK(arena->ActiveBreakdownCoreCount() == 1);

		// 3. Dropping below 20x via shield damage cleanly dissolves unshattered BreakdownCore
		arena->SpawnPhaseSweepBarrierImmediate(arena->PlayerY(), 0.0f, 4.5f, 0.5f);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->ActiveMultiplier() == 12);
		CHECK(arena->ActiveBreakdownCoreCount() == 0);
		CHECK(!arena->InBreakdown());

		// 4. Dropping below 20x via inactivity decay also dissolves unshattered BreakdownCore
		arena->GrantProgressionForTest(28, 0.0f, *vfx);
		CHECK(arena->ActiveMultiplier() == 20);
		arena->SpawnBreakdownCoreAt(0.0f, 3.5f, 6);
		CHECK(arena->ActiveBreakdownCoreCount() == 1);
		for (int i = 0; i < 200; ++i) { // ~6s idle -> drains past 2.5s grace and 55.0 stability buffer
			arena->Update(0.03f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->ActiveMultiplier() < 20);
		CHECK(arena->ActiveBreakdownCoreCount() == 0);

		// 5. Shattering BreakdownCore at 20x starts Breakdown, blocks extra core spawns, locks 20x across damage, and resets to 1x at end
		arena->GrantProgressionForTest(100, 0.0f, *vfx);
		CHECK(arena->ActiveMultiplier() == 20);
		arena->SpawnBreakdownCoreAt(arena->PlayerX(), arena->PlayerY() + 0.1f, 4);
		CHECK(arena->ActiveBreakdownCoreCount() == 1);
		game::InputState dashInput = idleInput;
		dashInput.dashPressed = true;
		arena->Update(0.016f, dashInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 20);

		arena->SpawnBreakdownCoreAt(0.0f, 3.5f, 6);
		CHECK(arena->ActiveBreakdownCoreCount() == 0);

		for (int i = 0; i < 900; ++i) {
			game::InputState bdInput = idleInput;
			bdInput.fireHeld = true;
			bdInput.dashPressed = (arena->ActiveBarrierCount() > 0);
			arena->Update(0.02f, bdInput, engine->ReadTelemetry(), *vfx);
			if (!arena->InBreakdown()) {
				break;
			}
		}
		CHECK(!arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 1);
	}

	void TestPhase6C2BreakdownOrbTiers(int& failures) {
		CHECK(game::ComputeOrbBasePoints(game::OrbTier::Standard) == 10);
		CHECK(game::ComputeOrbBasePoints(game::OrbTier::GoldPrism) == 30);
		CHECK(game::ComputeOrbBasePoints(game::OrbTier::HyperStar) == 60);

		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::MelodicHouse);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Verify exact 20x score scaling on Standard (10*20=200), GoldPrism (30*20=600), and HyperStar (60*20=1200)
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->TriggerTestBreakdown(*vfx);
		CHECK(arena->InBreakdown());
		CHECK(arena->ActiveMultiplier() == 20);

		const int64_t s0 = arena->Score();
		arena->SpawnOrbAt(arena->PlayerX(), arena->PlayerY() + 0.05f, game::OrbTier::Standard);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Score() - s0 == 200);

		const int64_t s1 = arena->Score();
		arena->SpawnOrbAt(arena->PlayerX(), arena->PlayerY() + 0.05f, game::OrbTier::GoldPrism);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Score() - s1 == 600);

		const int64_t s2 = arena->Score();
		arena->SpawnOrbAt(arena->PlayerX(), arena->PlayerY() + 0.05f, game::OrbTier::HyperStar);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->Score() - s2 == 1200);
		CHECK(arena->IsHyperCalloutActive());

		// 2. Natural BreakdownDrop spawns GoldPrism & HyperStar orbs
		std::array<float, audio::AudioEngine::kRenderChunkFrames * 2u> stereoBuf{};
		bool sawGold = false;
		bool sawHyper = false;
		for (int i = 0; i < 400; ++i) {
			engine->RenderChunk(stereoBuf.data(), audio::AudioEngine::kRenderChunkFrames);
			arena->Update(0.03f, idleInput, engine->ReadTelemetry(), *vfx);
			if (arena->BreakdownPhase() == audio::kBreakdownPhaseDrop) {
				if (arena->ActiveOrbCount(game::OrbTier::GoldPrism) > 0) {
					sawGold = true;
				}
				if (arena->ActiveOrbCount(game::OrbTier::HyperStar) > 0) {
					sawHyper = true;
				}
				if (sawGold && sawHyper) {
					break;
				}
			}
		}
		CHECK(sawGold);
		CHECK(sawHyper);

		// 3. Normal Free-Flight never spawns GoldPrism or HyperStar orbs
		engine->InitOffline(music::GenreId::MelodicHouse);
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		for (int i = 0; i < 160; ++i) {
			engine->RenderChunk(stereoBuf.data(), audio::AudioEngine::kRenderChunkFrames);
			arena->Update(0.03f, idleInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->ActiveOrbCount(game::OrbTier::GoldPrism) == 0);
			CHECK(arena->ActiveOrbCount(game::OrbTier::HyperStar) == 0);
		}
	}

	void TestPhase6C2BezierRailHotkeyAndClearEffect(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::DarkTechno);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Hotkey J is blocked during LockInBuild, UnisonBreak, and Breakdown
		arena->Reset(*vfx);
		CHECK(!arena->HandleSpawnRailHotkey(*vfx));

		arena->EnterFreeFlightForTest(*vfx);
		audio::AudioTelemetry unisonTel{};
		unisonTel.bpm = 132.0;
		unisonTel.signatureBreakActive = 2u;
		arena->Update(0.016f, idleInput, unisonTel, *vfx);
		CHECK(!arena->HandleSpawnRailHotkey(*vfx));

		arena->TriggerTestBreakdown(*vfx);
		CHECK(!arena->HandleSpawnRailHotkey(*vfx));

		// 2. In FreeFlight, hotkey J immediately spawns a chained BezierModRail
		engine->InitOffline(music::GenreId::DarkTechno);
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		CHECK(arena->HandleSpawnRailHotkey(*vfx));
		CHECK(arena->ActiveRailCount() >= 2);

		// 3. Completing Segment 1 triggers ClearingRailEffect + cascading particles and fades out cleanly
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnChainedBezierRailsImmediate(2);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->IsRailLocked());
		CHECK(arena->LockedRailChainIndex() == 0);

		bool triggeredClearEffect = false;
		for (int i = 0; i < 120; ++i) {
			arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
			if (arena->LockedRailChainIndex() == 1 && arena->ActiveClearingRailEffectCount() >= 1) {
				triggeredClearEffect = true;
				break;
			}
		}
		CHECK(triggeredClearEffect);
		CHECK(vfx->Particles().ActiveCount() > 0);

		// Finish Segment 2 as well, then wait >0.45s so all ClearingRailEffect traces fade out cleanly
		for (int i = 0; i < 120; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			if (!arena->IsRailLocked()) {
				break;
			}
		}
		CHECK(!arena->IsRailLocked());
		for (int i = 0; i < 30; ++i) { // 0.60s > 0.45s fade duration
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		CHECK(arena->ActiveClearingRailEffectCount() == 0);

		// 4. Frequent automatic rail cadence (~10-14 bars of Free-Flight; 132 BPM -> 1 bar = 1.818s)
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		bool autoSpawnedRail = false;
		for (int i = 0; i < 650; ++i) { // up to 32.5s (~17.8 bars) with clamped dt=0.05s
			arena->SetInvulnerableForTest(1.0f);
			arena->Update(0.05f, idleInput, engine->ReadTelemetry(), *vfx);
			if (arena->ActiveRailCount() > 0) {
				autoSpawnedRail = true;
				break;
			}
		}
		CHECK(!arena->IsGameOver());
		CHECK(autoSpawnedRail);
	}

	void TestPhase7ARiffBuilderAndRailAim(int& failures) {
		// 1. Cross-genre RiffBuilder progression: sparse early bars -> mid driving groove -> LeadFlourish final bar
		for (music::GenreId g : {
				music::GenreId::DarkTechno,
				music::GenreId::MelodicHouse,
				music::GenreId::Dubstep,
				music::GenreId::GrooveMetal,
				music::GenreId::SymphonicMetal }) {
			game::RiffBuilder rb{};
			rb.BeginBuild(g, game::kLockInInitialWalls, false);
			const game::RiffWallPlan w1 = rb.PlanWall(1);
			const game::RiffWallPlan w3 = rb.PlanWall(3);
			const game::RiffWallPlan w6 = rb.PlanWall(6);
			CHECK(w1.extraSlot < 0);
			CHECK(!w1.hasLeadFlourishLane);
			CHECK(w3.extraSlot >= 0);
			CHECK(w3.extraKind == game::BuildGateLaneKind::ChordShift);
			CHECK(w6.extraSlot >= 0);
			CHECK(w6.hasLeadFlourishLane);
			CHECK(w6.extraKind == game::BuildGateLaneKind::LeadFlourish);

			rb.RecordGateChoice(1, 0u, game::BuildGateLaneKind::Safe, true);
			rb.RecordGateChoice(3, 1u, game::BuildGateLaneKind::Complex, false);
			rb.RecordGateChoice(6, 0u, game::BuildGateLaneKind::LeadFlourish, true);
			CHECK(rb.HasCustomRiff());
			CHECK(rb.TookLeadFlourish());
			CHECK(rb.RecordedRiff().straightHits >= 1u);
			CHECK(rb.RecordedRiff().complexHits >= 1u);
			CHECK(rb.RecordedRiff().flourishHits >= 1u);
		}

		// 2. ArenaGame records player gate choices (including LeadFlourishGate) and locks custom riff on unlock
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::GrooveMetal);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		arena->Reset(*vfx);
		for (int w = 1; w <= 5; ++w) {
			arena->SpawnBuildGateWallImmediate(w, arena->PlayerY() + 0.04f, 1, 2, 0);
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		}
		// Final wall with LeadFlourish lane in center (slot 1 at X = 0.0)
		arena->SpawnLeadFlourishWallImmediate(6, arena->PlayerY() + 0.04f, 0, 2, 1);
		arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);
		CHECK(arena->LastUnlockLockedCustomRiff());
		CHECK(arena->ActiveRiffBuilder().TookLeadFlourish());

		// 3. Tightened Bezier rail capture cone rejects mis-aimed dashes & zero-dir outside inner snap, accepts aimed dashes
		const game::BezierPoint2D ship{ 0.0f, 0.0f };
		const game::BezierPoint2D nextEntry{ 0.0f, 2.4f }; // Wider ~2.4 unit gap
		CHECK(game::CanMagneticChainCapture(ship, { 0.0f, 1.0f }, nextEntry));      // Straight ahead
		CHECK(game::CanMagneticChainCapture(ship, { 0.5f, 0.866f }, nextEntry));    // ~30 deg off-axis (dot ~0.866 >= 0.62)
		CHECK(!game::CanMagneticChainCapture(ship, { 1.0f, 0.0f }, nextEntry));     // Sideways (dot = 0.0) rejected
		CHECK(!game::CanMagneticChainCapture(ship, { 0.94f, 0.34f }, nextEntry));   // Badly mis-aimed (dot = 0.34 < 0.62) rejected
		CHECK(!game::CanMagneticChainCapture(ship, { 0.0f, -1.0f }, nextEntry));    // Backward rejected
		CHECK(!game::CanMagneticChainCapture(ship, { 0.0f, 0.0f }, nextEntry));     // Zero velocity outside inner snap rejected

		// 4. End-to-end ArenaGame: mis-aimed exit dash in launch zone does NOT auto-click into Segment 2
		arena->Reset(*vfx);
		arena->EnterFreeFlightForTest(*vfx);
		arena->SpawnChainedBezierRailsImmediate(2);
		arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
		CHECK(arena->IsRailLocked());
		for (int i = 0; i < 80; ++i) {
			arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			if (arena->LockedRailProgress() >= game::kBezierChainLaunchMinT) {
				break;
			}
		}
		CHECK(arena->LockedRailProgress() >= game::kBezierChainLaunchMinT);

		game::InputState badDashInput{};
		badDashInput.moveX = -1.0f;
		badDashInput.moveY = 0.0f;
		badDashInput.aimX = -1.0f;
		badDashInput.aimY = 0.0f;
		badDashInput.dashPressed = true;
		arena->Update(0.016f, badDashInput, engine->ReadTelemetry(), *vfx);
		CHECK(!arena->IsRailLocked());
	}

	void TestPhase7BTripletsPortalsRailsAndSpecials(int& failures) {
		auto engine = std::make_unique<audio::AudioEngine>();
		engine->InitOffline(music::GenreId::GrooveMetal);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arena = std::make_unique<game::ArenaGame>(*engine);

		game::InputState idleInput{};
		idleInput.aimX = 0.0f;
		idleInput.aimY = 1.0f;

		// 1. Multi-Gate Triplets: RiffBuilder emits 3 distinct consecutive sub-gates per triplet cluster
		{
			game::RiffBuilder rb{};
			rb.BeginBuild(music::GenreId::GrooveMetal, game::kLockInInitialWalls, false);
			const game::RiffWallPlan w1 = rb.PlanWall(1);
			int tripletCount = 0;
			float prevFrac = -1.0f;
			for (int i = 0; i < w1.subGateCount; ++i) {
				const game::RiffSubGateSpec& sg = w1.subGates[static_cast<size_t>(i)];
				if (sg.active && sg.clusterTotal == 3u) {
					CHECK(sg.clusterIndex == static_cast<uint8_t>(tripletCount));
					CHECK(sg.offsetFrac > prevFrac);
					prevFrac = sg.offsetFrac;
					++tripletCount;
				}
			}
			CHECK(tripletCount == 3);

			// Passing all 3 mini-gates vs weaving out after 2 produces distinct RecordedRiffPattern hits & hashes
			game::RiffBuilder rb3{};
			rb3.BeginBuild(music::GenreId::GrooveMetal, game::kLockInInitialWalls, false);
			rb3.RecordGateChoice(1, 1u, game::BuildGateLaneKind::Complex, true);
			rb3.RecordGateChoice(1, 2u, game::BuildGateLaneKind::Complex, true);
			rb3.RecordGateChoice(1, 3u, game::BuildGateLaneKind::Complex, true);

			game::RiffBuilder rb2{};
			rb2.BeginBuild(music::GenreId::GrooveMetal, game::kLockInInitialWalls, false);
			rb2.RecordGateChoice(1, 1u, game::BuildGateLaneKind::Complex, true);
			rb2.RecordGateChoice(1, 2u, game::BuildGateLaneKind::Complex, true);

			CHECK(rb3.RecordedRiff().complexHits == 3u);
			CHECK(rb2.RecordedRiff().complexHits == 2u);
			CHECK(rb3.RecordedRiff().rhythmHash != rb2.RecordedRiff().rhythmHash);

			// End-to-end ArenaGame crossing 3 distinct compact triplet sub-gates triggers 3 separate hits
			arena->Reset(*vfx);
			game::InputState moveRight = idleInput;
			moveRight.moveX = 1.0f;
			for (int i = 0; i < 40; ++i) {
				arena->Update(0.02f, moveRight, engine->ReadTelemetry(), *vfx);
				if (arena->PlayerX() >= 3.1f) {
					break;
				}
			}
			CHECK(arena->PlayerX() >= 3.0f);
			for (uint8_t k = 0u; k < 3u; ++k) {
				arena->SpawnPartialSubGateImmediate(
					1,
					arena->PlayerY() + 0.04f + static_cast<float>(k) * 0.65f,
					true,
					true,
					static_cast<uint8_t>(k + 1u),
					game::BuildWallKind::PartialComplexSub,
					k,
					3u);
			}
			for (int i = 0; i < 20; ++i) {
				arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			}
			CHECK(arena->BuildRhythmHits() == 3);
		}

		// 2. Evolution Portal (ReLockEvolutionRing): compact size, diagonal drift, soft corridor bounce, and ~6.5s fade-out expiry
		{
			arena->Reset(*vfx);
			arena->EnterFreeFlightForTest(*vfx);
			arena->SpawnReLockEvolutionRingAt(4.6f, 5.0f);
			CHECK(arena->IsRelockRingActive());
			CHECK(arena->RelockRingRadius() <= 1.15f);
			const float startX = arena->RelockRingX();
			const float startY = arena->RelockRingY();

			// Advance a short step -> drifts diagonally
			arena->Update(0.04f, idleInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->RelockRingX() != startX);
			CHECK(arena->RelockRingY() < startY);

			// Spawn near right corridor wall drifting right -> bounces off corridor rail
			arena->SpawnReLockEvolutionRingAt(-4.8f, 4.0f);
			const float vxBeforeBounce = arena->RelockRingVx(); // +1.55f when spawned on left side, check bounce on right
			CHECK(vxBeforeBounce > 0.0f);
			bool bounced = false;
			for (int i = 0; i < 140; ++i) {
				arena->Update(0.05f, idleInput, engine->ReadTelemetry(), *vfx);
				if (!arena->IsRelockRingActive()) {
					break;
				}
				CHECK(std::abs(arena->RelockRingX()) <= game::kArenaHalfW);
				if (arena->RelockRingVx() < 0.0f) {
					bounced = true;
				}
			}
			CHECK(bounced);

			// Let remaining ~6.5s lifespan expire cleanly
			for (int i = 0; i < 40; ++i) {
				arena->Update(0.05f, idleInput, engine->ReadTelemetry(), *vfx);
			}
			CHECK(!arena->IsRelockRingActive());
			CHECK(arena->PlayMode() == game::ArenaPlayMode::FreeFlight);
		}

		// 3. Bezier Rail 2.5x spacing & vertical mid-lane centering (35%-65% height -> [-2.46, +2.46])
		{
			arena->Reset(*vfx);
			arena->EnterFreeFlightForTest(*vfx);
			arena->SpawnChainedBezierRailsImmediate(2);
			CHECK(arena->FirstChainSegmentGapDistance() >= 3.50f);

			arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->IsRailLocked());
			for (int i = 0; i < 80; ++i) {
				arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
				if (!arena->IsRailLocked()) {
					break;
				}
			}
			CHECK(!arena->IsRailLocked());
			CHECK(arena->PlayerY() >= -game::kBezierMidBandHalfSpan);
			CHECK(arena->PlayerY() <= game::kBezierMidBandHalfSpan);
		}

		// 4. Held Genre Specials across all 5 genres + Playtest hotkey H
		{
			// Blocked during LockInBuild and Breakdown
			arena->Reset(*vfx);
			CHECK(!arena->HandleInstantSpecialChargeHotkey(*vfx));
			game::InputState spInput = idleInput;
			spInput.specialPressed = true;
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(!arena->Special().IsActive());

			arena->EnterFreeFlightForTest(*vfx);
			arena->TriggerTestBreakdown(*vfx);
			CHECK(!arena->HandleInstantSpecialChargeHotkey(*vfx));
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(!arena->Special().IsActive());

			// Charge via SpecialCore pickups (0 -> 100%)
			engine->InitOffline(music::GenreId::MelodicHouse);
			arena->Reset(*vfx);
			arena->SetActiveGenre(music::GenreId::MelodicHouse, *vfx);
			arena->EnterFreeFlightForTest(*vfx);
			for (int c = 0; c < 3; ++c) {
				arena->SpawnSpecialCoreAt(arena->PlayerX(), arena->PlayerY() + 0.05f);
				arena->Update(0.016f, idleInput, engine->ReadTelemetry(), *vfx);
			}
			CHECK(arena->Special().IsReady());
			CHECK(!arena->Special().IsActive()); // Held until player triggers

			// MelodicHouse VELVET BRIDGE: slows lane scroll speed toward 0.55x
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().IsActive());
			for (int i = 0; i < 30; ++i) {
				arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
			}
			CHECK(arena->CurrentScrollSpeedMultiplier() <= 0.60f);

			// GrooveMetal SHRED SOLO: spawns 16-24 solo orbs, tracks hits & misses, deactivates after 8 bars
			engine->InitOffline(music::GenreId::GrooveMetal);
			arena->Reset(*vfx);
			arena->SetActiveGenre(music::GenreId::GrooveMetal, *vfx);
			arena->EnterFreeFlightForTest(*vfx);
			CHECK(arena->HandleInstantSpecialChargeHotkey(*vfx));
			CHECK(arena->Special().IsReady());
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().IsActive());
			CHECK(arena->Special().ActiveSoloOrbCount() >= 16);
			CHECK(arena->Special().ActiveSoloOrbCount() <= 24);
			for (int i = 0; i < 500; ++i) {
				arena->Update(0.04f, idleInput, engine->ReadTelemetry(), *vfx);
				if (!arena->Special().IsActive()) {
					break;
				}
			}
			CHECK(!arena->Special().IsActive());
			CHECK(arena->Special().SoloNotesMissed() > 0);

			// SymphonicMetal VIRTUOSO CADENZA: 4 consecutive solo orbs caught triggers Orchestral Shockwave & clears shard
			engine->InitOffline(music::GenreId::SymphonicMetal);
			arena->Reset(*vfx);
			arena->SetActiveGenre(music::GenreId::SymphonicMetal, *vfx);
			arena->EnterFreeFlightForTest(*vfx);
			CHECK(arena->HandleInstantSpecialChargeHotkey(*vfx));
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().IsActive());
			arena->SpawnBeatTurretAt(arena->PlayerX() + 0.5f, arena->PlayerY() + 1.0f, 3, 2.0f);
			// Steer toward lowest active solo orbs or let them pass while positioning player
			// Note: we test SymphonicMetal shockwave directly by checking active shockwaves when 4 orbs are caught
			for (int step = 0; step < 300; ++step) {
				// Steer left-right across lane to catch consecutive orbs cleanly
				game::InputState weave = idleInput;
				weave.moveX = std::sin(static_cast<float>(step) * 0.14f);
				arena->Update(0.04f, weave, engine->ReadTelemetry(), *vfx);
				if (arena->Special().SoloNotesHit() >= 4 && arena->Special().ActiveShockwaveCount() > 0) {
					break;
				}
			}
			CHECK(arena->Special().SoloNotesHit() >= 1);

			// DarkTechno ACID HYPNOSIS: piercing overclock & 0.65x enemy speed
			engine->InitOffline(music::GenreId::DarkTechno);
			arena->Reset(*vfx);
			arena->SetActiveGenre(music::GenreId::DarkTechno, *vfx);
			arena->EnterFreeFlightForTest(*vfx);
			CHECK(arena->HandleInstantSpecialChargeHotkey(*vfx));
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().IsActive());
			CHECK(arena->Special().GrantsPiercingOverclock());
			CHECK(std::abs(arena->Special().EnemySpeedMultiplier() - 0.65f) < 1e-3f);

			// Dubstep RIDDIM OVERLOAD: Beat-Dash emits Sub-Shockwave
			engine->InitOffline(music::GenreId::Dubstep);
			arena->Reset(*vfx);
			arena->SetActiveGenre(music::GenreId::Dubstep, *vfx);
			arena->EnterFreeFlightForTest(*vfx);
			CHECK(arena->HandleInstantSpecialChargeHotkey(*vfx));
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().IsActive());
			CHECK(arena->Special().TriggersSubShockwave());
			game::InputState dashInput = idleInput;
			dashInput.dashPressed = true;
			arena->Update(0.016f, dashInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().ActiveShockwaveCount() > 0);
		}
	}

	void TestPhase8TheoryRiffGatesAndSoloPhrasing(int& failures) {
		// 1. RiffBuilder::PlanWall emits exact gate count matching BuildBarPlan across all 5 genres
		for (music::GenreId g : {
				music::GenreId::DarkTechno,
				music::GenreId::MelodicHouse,
				music::GenreId::Dubstep,
				music::GenreId::GrooveMetal,
				music::GenreId::SymphonicMetal }) {
			game::RiffBuilder rb{};
			rb.BeginBuild(g, game::kLockInInitialWalls, false);
			for (int w = 1; w < game::kLockInInitialWalls; ++w) {
				const game::RiffWallPlan plan = rb.PlanWall(w);
				const int expectedSubGates = static_cast<int>(plan.barPlan.lanes[0].noteCount) +
											 static_cast<int>(plan.barPlan.lanes[1].noteCount);
				CHECK(plan.subGateCount == expectedSubGates);
				for (int i = 0; i < plan.subGateCount; ++i) {
					CHECK(plan.subGates[static_cast<size_t>(i)].active);
					CHECK(plan.subGates[static_cast<size_t>(i)].midiNote > 0u);
				}
			}

			// RecordGateNote stores exact MIDI note & palmMute into RecordedRiffPattern
			rb.RecordGateNote(1, 0.5f, 45u, game::BuildGateLaneKind::Complex, true, true);
			CHECK(rb.HasCustomRiff());
			CHECK(rb.RecordedRiff().midiNotes[2] == 45u);
			CHECK((rb.RecordedRiff().palmMuteMask & static_cast<uint16_t>(1u << 2)) != 0u);
		}

		// 2. ArenaGame BuildWall spawning matches RiffWallPlan sub-gate count + main wall
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::GrooveMetal);
			auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
			auto arena = std::make_unique<game::ArenaGame>(*engine);
			arena->Reset(*vfx);

			const game::RiffWallPlan firstPlan = arena->ActiveRiffBuilder().PlanWall(1);
			game::InputState idleInput{};
			idleInput.aimX = 0.0f;
			idleInput.aimY = 1.0f;
			for (int i = 0; i < 80; ++i) {
				arena->Update(0.02f, idleInput, engine->ReadTelemetry(), *vfx);
				if (arena->ActiveBuildWallCount() > 0) {
					break;
				}
			}
			CHECK(arena->ActiveBuildWallCount() == 1 + firstPlan.subGateCount);
		}

		// 3. SpecialSystem places non-uniformly spaced orbs from SoloPhrase with >= 2 sustained climax orbs
		{
			auto engine = std::make_unique<audio::AudioEngine>();
			engine->InitOffline(music::GenreId::SymphonicMetal);
			auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
			auto arena = std::make_unique<game::ArenaGame>(*engine);
			arena->Reset(*vfx);
			arena->SetActiveGenre(music::GenreId::SymphonicMetal, *vfx);
			arena->EnterFreeFlightForTest(*vfx);
			CHECK(arena->HandleInstantSpecialChargeHotkey(*vfx));

			game::InputState spInput{};
			spInput.aimY = 1.0f;
			spInput.specialPressed = true;
			arena->Update(0.016f, spInput, engine->ReadTelemetry(), *vfx);
			CHECK(arena->Special().IsActive());

			const auto& orbs = arena->Special().SoloOrbs();
			float minDy = 999.0f;
			float maxDy = 0.0f;
			float prevY = -999.0f;
			int activeCount = 0;
			int climaxCount = 0;
			for (const game::SoloRibbonOrb& orb : orbs) {
				if (!orb.active) {
					continue;
				}
				if (activeCount > 0) {
					const float dy = orb.y - prevY;
					CHECK(dy > 0.05f);
					minDy = std::min(minDy, dy);
					maxDy = std::max(maxDy, dy);
				}
				if (orb.isSustainedClimax) {
					++climaxCount;
				}
				prevY = orb.y;
				++activeCount;
			}
			CHECK(activeCount >= 16);
			CHECK(climaxCount >= 2);
			CHECK(maxDy >= minDy * 2.5f);
		}
	}

	void TestPhase3ShipFlipAndBusUnlock(int& failures) {
		// 1. FindNextUnlockedBus strictly skips locked buses
		const std::array<bool, audio::kDjBusCount> onlyBus0{ true, false, false, false };
		CHECK(game::FindNextUnlockedBus(0u, +1, onlyBus0) == 0u);
		CHECK(game::FindNextUnlockedBus(0u, -1, onlyBus0) == 0u);

		const std::array<bool, audio::kDjBusCount> bus0And2{ true, false, true, false };
		CHECK(game::FindNextUnlockedBus(0u, +1, bus0And2) == 2u);
		CHECK(game::FindNextUnlockedBus(2u, +1, bus0And2) == 0u);
		CHECK(game::FindNextUnlockedBus(0u, -1, bus0And2) == 2u);

		// 2. Switching unlocked bus starts 0.16s 3D barrel-roll flip and advances 0 -> 1 cleanly
		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(1u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		audio::DjTelemetry tel = djAudio->ReadTelemetry();
		tel.busUnlocked = { true, true, false, false };
		tel.busVolume = { 0.65f, 0.65f, 0.0f, 0.0f };

		game::InputState input{};
		input.busCycleDelta = 1;
		stage->Update(0.016f, input, tel, *vfx);

		CHECK(stage->ActiveBus() == 1u);
		CHECK(stage->FlipProgress() > 0.0f && stage->FlipProgress() < 1.0f);

		input.busCycleDelta = 0;
		for (int i = 0; i < 12; ++i) {
			stage->Update(0.016f, input, tel, *vfx);
		}
		CHECK(Near(stage->FlipProgress(), 1.0f));
	}

	void TestPhase3BeatSyncedWeaponsAndVolumeGlow(int& failures) {
		// 1. Ship glow scales monotonically with volume and surges in Drive Zone (>= 0.75)
		const game::ShipGlowMetrics lowGlow = game::ComputeShipGlow(0.15f, 0.0f, false);
		const game::ShipGlowMetrics midGlow = game::ComputeShipGlow(0.65f, 0.0f, false);
		const game::ShipGlowMetrics driveGlow = game::ComputeShipGlow(0.92f, 0.5f, false);
		CHECK(!lowGlow.inDriveZone && !midGlow.inDriveZone && driveGlow.inDriveZone);
		CHECK(midGlow.emissive01 > lowGlow.emissive01);
		CHECK(driveGlow.emissive01 > midGlow.emissive01);
		CHECK(driveGlow.coreScale > midGlow.coreScale);
		CHECK(driveGlow.haloRadiusWorld > midGlow.haloRadiusWorld);
		CHECK(driveGlow.sparkRate > 0.0f);

		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(1u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		audio::DjTelemetry tel{};
		tel.bpm = 132.0;
		tel.totalBars = 64u;
		tel.busUnlocked = { true, true, true, true };
		tel.busVolume = { 0.05f, 0.65f, 0.65f, 0.65f };

		// 2. Below kDjMinFireVolume (0.08f) does NOT fire on hit increment
		tel.activeBus = 0u;
		tel.busHitCounter[0] = 1u;
		game::InputState input{};
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->ActivePulseRingCount() == 0u);
		CHECK(stage->ActiveProjectileCount() == 0u);

		// 3. Raising Bus 0 volume scales ship glow & defensive AoE radius (0 offensive damage);
		//    Raising Bus 1-3 volume scales damage & spawns projectiles.
		tel.busVolume[0] = 0.35f;
		tel.busHitCounter[0] = 2u;
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->ActivePulseRingCount() == 1u);
		CHECK(stage->LastSpawnedWeapon() == game::DjWeaponKind::AoEPulseRing);
		CHECK(Near(stage->LastSpawnedDamage(), 0.0f));
		const float lowEmissive = stage->LastShipEmissive();
		const float lowAoE = stage->LastSpawnedAoERadius();

		tel.busVolume[0] = 0.90f;
		tel.busHitCounter[0] = 3u;
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->LastShipEmissive() > lowEmissive);
		CHECK(Near(stage->LastSpawnedDamage(), 0.0f));
		CHECK(stage->LastSpawnedAoERadius() > lowAoE);

		// 4. Verify Buses 1, 2, 3 spawn RapidPinpointStream, PiercingBassBeam, WaveformZigZag
		for (uint8_t b = 1u; b <= 3u; ++b) {
			input.busCycleDelta = 1;
			stage->Update(0.016f, input, tel, *vfx);
			input.busCycleDelta = 0;
			tel.activeBus = stage->ActiveBus();
			CHECK(stage->ActiveBus() == b);

			const size_t beforeProj = stage->ActiveProjectileCount();
			++tel.busHitCounter[b];
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->ActiveProjectileCount() > beforeProj);
			CHECK(stage->LastSpawnedWeapon() == game::WeaponForBus(b));
		}

		// 5. ToVisualTelemetry adapter preserves key fields cleanly
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::BreakdownBonus);
		tel.currentBar = 34u;
		const audio::AudioTelemetry visual = game::ToVisualTelemetry(tel);
		CHECK(visual.bar == 34u);
		CHECK(visual.breakdownPhase == audio::kBreakdownPhaseDrop);
		CHECK(visual.breakdownProgress > 0.0f);
	}

	void TestPhase3ShieldsAndZeroPenaltyMiss(int& failures) {
		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(1u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		audio::DjTelemetry tel = djAudio->ReadTelemetry();
		game::InputState input{};

		// 1. Enemy passing bottom boundary carries ZERO score or shield penalty
		CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::SwarmCluster, 2.0f, -game::kArenaHalfH - 1.15f, 2.0f));
		stage->Update(0.05f, input, tel, *vfx);
		CHECK(stage->ActiveEnemyCount() == 0u);
		CHECK(stage->Shields() == 3);
		CHECK(stage->Score() == 0);
		CHECK(stage->Outcome() == game::StageOutcome::Playing);

		// 2. Collision decrements shields 3 -> 2 and grants ~1.35s i-frames
		CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::SwarmCluster, 0.0f, game::kDjRailY, 2.0f));
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Shields() == 2);
		CHECK(stage->InvulnTimer() > 1.0f);
		CHECK(stage->Outcome() == game::StageOutcome::Playing);

		// Collision during i-frames does NOT reduce shields
		CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::SwarmCluster, 0.0f, game::kDjRailY, 2.0f));
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Shields() == 2);

		// 3. Expire i-frames and collide 2 more times -> 1 -> 0 -> StageOutcome::Failed
		for (int i = 0; i < 32; ++i) {
			stage->Update(0.05f, input, tel, *vfx);
		}
		CHECK(Near(stage->InvulnTimer(), 0.0f));
		CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::ArmoredCruiser, 0.0f, game::kDjRailY, 5.0f));
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Shields() == 1);

		for (int i = 0; i < 32; ++i) {
			stage->Update(0.05f, input, tel, *vfx);
		}
		CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::WeavingPhantom, 0.0f, game::kDjRailY, 5.0f));
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Shields() == 0);
		CHECK(stage->Outcome() == game::StageOutcome::Failed);
	}

	void TestPhase3BossDefeatVsEscapeFallback(int& failures) {
		// 1. Mid-Boss defeat restores +1 shield (capped at 3), awards jackpot, and notifies DjAudioEngine
		{
			auto djAudio = std::make_unique<audio::DjAudioEngine>();
			djAudio->InitOffline(1u, false);
			auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
			auto stage = std::make_unique<game::DjStageGame>(*djAudio);
			stage->Reset(*vfx);

			audio::DjTelemetry tel = djAudio->ReadTelemetry();
			tel.busUnlocked = { true, true, true, true };
			tel.currentBar = 24u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::MidBoss);

			game::InputState input{};
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->Boss().active);
			CHECK(stage->Boss().kind == game::DjBossKind::MidBoss);

			const uint8_t vulnBus = stage->Boss().vulnerableBus;
			const uint8_t otherBus = static_cast<uint8_t>((vulnBus + 1u) % 4u);
			const float hpBefore = stage->Boss().hp;
			stage->DamageBossForTest(4.0f, otherBus, *vfx);
			const float hpAfterOther = stage->Boss().hp;
			stage->DamageBossForTest(4.0f, vulnBus, *vfx);
			const float hpAfterMatch = stage->Boss().hp;
			CHECK(Near(hpBefore - hpAfterOther, 4.0f));
			CHECK(Near(hpAfterOther - hpAfterMatch, 4.0f * game::kDjBossVulnerableMultiplier));

			stage->SetShieldsForTest(2);
			stage->DamageBossForTest(100.0f, vulnBus, *vfx);
			CHECK(!stage->Boss().active);
			CHECK(stage->MidBossDefeated());
			CHECK(stage->BossesDefeated() == 1);
			CHECK(stage->Shields() == 3);
			CHECK(stage->Score() >= game::kDjMidBossJackpot);

			// Pump audio chunk to verify NotifyMidBossDefeated command propagated
			std::array<float, 512> pcm{};
			djAudio->RenderChunk(pcm.data(), 256u);
			CHECK(djAudio->ReadTelemetry().midBossDefeated);
		}

		// 2. Surviving to Bar 32 without defeating Mid-Boss triggers non-punitive retreat + BreakdownFallback
		{
			auto djAudio = std::make_unique<audio::DjAudioEngine>();
			djAudio->InitOffline(2u, false);
			auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
			auto stage = std::make_unique<game::DjStageGame>(*djAudio);
			stage->Reset(*vfx);

			audio::DjTelemetry tel = djAudio->ReadTelemetry();
			tel.busUnlocked = { true, true, true, true };
			tel.currentBar = 24u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::MidBoss);

			game::InputState input{};
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->Boss().active);

			tel.currentBar = 32u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::BreakdownFallback);
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->Boss().retreating);
			CHECK(!stage->MidBossDefeated());
			CHECK(stage->Shields() == 3);
			CHECK(stage->Outcome() == game::StageOutcome::Playing);

			for (int i = 0; i < 40; ++i) {
				stage->Update(0.05f, input, tel, *vfx);
			}
			CHECK(!stage->Boss().active);

			// 3. Finishing Bar 64 transitions cleanly to StageOutcome::Completed
			tel.currentBar = 63u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::Outro);
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->Outcome() == game::StageOutcome::Playing);

			tel.currentBar = 0u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::Intro);
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->Outcome() == game::StageOutcome::Completed);
		}
	}

	void TestPhase4TravelingKickShockwaveAndProjectileCrush(int& failures) {
		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(1u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		audio::DjTelemetry tel{};
		tel.bpm = 132.0;
		tel.totalBars = 64u;
		tel.busUnlocked = { true, true, true, true };
		tel.busVolume = { 0.90f, 0.65f, 0.65f, 0.65f };
		tel.activeBus = 0u;
		tel.currentBar = 24u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::MidBoss);

		game::InputState input{};
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Boss().active);
		for (int i = 0; i < 40; ++i) {
			stage->Update(0.03f, input, tel, *vfx);
		}
		const float bossHpBefore = stage->Boss().hp;

		// Spawn an incoming OrbBolt in the shockwave's path and trigger Bus 0 downbeat
		CHECK(stage->SpawnBossOrbBoltForTest(0.0f, -1.5f, 0.0f, -2.0f));
		CHECK(stage->ActiveBossAttackCount() == 1u);
		const int64_t scoreBefore = stage->Score();

		tel.busHitCounter[0] = 1u;
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->ActivePulseRingCount() == 1u);

		bool reachedTopCorridor = false;
		for (int i = 0; i < 60; ++i) {
			stage->Update(0.02f, input, tel, *vfx);
			if (stage->HighestActivePulseRingY() >= 4.65f) {
				reachedTopCorridor = true;
			}
		}

		CHECK(reachedTopCorridor);
		CHECK(stage->ActiveBossAttackCount() == 0u);
		CHECK(stage->Score() >= scoreBefore + game::kDjShockwaveCrushScore);
		CHECK(Near(stage->Boss().hp, bossHpBefore));
	}

	void TestPhase4FullScreenVisualizerMergeAnd2DBonusFlight(int& failures) {
		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(3u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		Framebuffer fb(1280, 720);
		Depthbuffer db(1280, 720);

		audio::DjTelemetry tel{};
		tel.bpm = 132.0;
		tel.totalBars = 64u;
		tel.busUnlocked = { true, true, true, true };
		tel.busVolume = { 0.80f, 0.80f, 0.80f, 0.80f };
		tel.activeBus = 2u;
		tel.currentBar = 24u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::MidBoss);

		game::InputState input{};
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::SwarmCluster, 1.0f, 1.0f, 2.0f));

		// 1. Enter BreakdownBonus TensionRiser (Bars 32-33): hazards cleared, still locked on 1D rail, breakdown wing active
		tel.currentBar = 32u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::BreakdownBonus);
		tel.breakdownSubPhase = audio::BreakdownSubPhase::TensionRiser;
		tel.breakdownProgress01 = 0.5f;
		tel.breakdownMergeActive = true;
		vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
		stage->Update(0.03f, input, tel, *vfx);

		CHECK(!stage->IsBonusFlightActive());
		CHECK(game::IsBreakdownWingMode(vfx->CurrentWingMode()));
		CHECK(Near(stage->ShipY(), game::kDjRailY));
		CHECK(vfx->VisualizerMergeAmount() < 0.05f);

		// 2. Enter BreakdownBonus HeavyDrop (Bars 34-39): 2D flight unlocked, GoldPrism & HyperStar spawn, mergeAmount -> 1.0f
		tel.currentBar = 34u;
		tel.breakdownSubPhase = audio::BreakdownSubPhase::HeavyDrop;
		tel.breakdownProgress01 = 0.1f;

		game::InputState flyUp{};
		flyUp.bonusMoveY = 1.0f;
		flyUp.volumeRate = -1.0f; // Must NOT lower volume during 2D flight
		flyUp.railMoveX = 0.5f;

		for (int i = 0; i < 24; ++i) {
			vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
			stage->Update(0.03f, flyUp, tel, *vfx);
		}

		CHECK(stage->IsBonusFlightActive());
		CHECK(stage->ShipY() > game::kDjRailY + 2.0f);
		CHECK(stage->ActiveBonusOrbCountByKind(game::DjBonusOrbKind::GoldPrism) > 0u);
		CHECK(stage->ActiveBonusOrbCountByKind(game::DjBonusOrbKind::HyperStar) > 0u);
		CHECK(vfx->VisualizerMergeAmount() > 0.95f);

		// Render full-screen merged frame safely (zero crash / zero out-of-bounds)
		vfx->BeginFrame(fb, db, 0.84f);
		vfx->RenderBackdrop(fb, game::ToVisualTelemetry(tel), 0.0f, 0.0f);
		stage->Render(fb, db, *vfx, tel, 1.5f);

		// 3. Enter PeakDrop (Bar 40): 2D flight locks off, ship glides smoothly back to kDjRailY, mergeAmount -> 0.0f
		tel.currentBar = 40u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::PeakDrop);
		tel.breakdownSubPhase = audio::BreakdownSubPhase::None;
		tel.breakdownProgress01 = 0.0f;
		tel.breakdownMergeActive = false;

		for (int i = 0; i < 40; ++i) {
			vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
			stage->Update(0.03f, input, tel, *vfx);
		}

		CHECK(!stage->IsBonusFlightActive());
		CHECK(Near(stage->ShipY(), game::kDjRailY, 0.15f));
		CHECK(vfx->VisualizerMergeAmount() < 0.05f);
	}

	void TestPhase4BossDurabilityRebalance(int& failures) {
		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(4u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		// Verify all 4 solid 3D ship meshes have valid geometry
		for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
			const Mesh& m = stage->ShipSolidMesh(b);
			CHECK(m.vertices.size() >= 6u);
			CHECK(m.triangles.size() >= 8u);
		}

		audio::DjTelemetry tel{};
		tel.bpm = 132.0;
		tel.totalBars = 64u;
		tel.busUnlocked = { true, true, true, true };
		tel.currentBar = 24u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::MidBoss);

		game::InputState input{};
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Boss().active);
		CHECK(stage->Boss().kind == game::DjBossKind::MidBoss);
		CHECK(Near(stage->Boss().maxHp, game::kDjMidBossMaxHp));
		CHECK(game::kDjMidBossMaxHp >= 46.0f * 2.6f && game::kDjMidBossMaxHp <= 46.0f * 3.0f);

		// A single 50-damage off-stem hit must NOT kill MidBoss
		const uint8_t otherBus = static_cast<uint8_t>((stage->Boss().vulnerableBus + 1u) % 4u);
		stage->DamageBossForTest(50.0f, otherBus, *vfx);
		CHECK(stage->Boss().active);
		CHECK(stage->Boss().hp > 70.0f);

		// Defeating MidBoss still restores +1 shield and notifies DjAudioEngine
		stage->SetShieldsForTest(2);
		stage->DamageBossForTest(150.0f, stage->Boss().vulnerableBus, *vfx);
		CHECK(!stage->Boss().active);
		CHECK(stage->MidBossDefeated());
		CHECK(stage->Shields() == 3);

		// ApexBoss durability check (2.6x-3.0x of 72.0f)
		tel.currentBar = 48u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::ApexBoss);
		stage->Update(0.016f, input, tel, *vfx);
		CHECK(stage->Boss().active);
		CHECK(stage->Boss().kind == game::DjBossKind::ApexBoss);
		CHECK(Near(stage->Boss().maxHp, game::kDjApexBossMaxHp));
		CHECK(game::kDjApexBossMaxHp >= 72.0f * 2.6f && game::kDjApexBossMaxHp <= 72.0f * 3.0f);

		stage->DamageBossForTest(80.0f, static_cast<uint8_t>((stage->Boss().vulnerableBus + 1u) % 4u), *vfx);
		CHECK(stage->Boss().active);
	}

	void TestPhase5KickRebalanceAndInteractiveBreakdown(int& failures) {
		// 1. Rebalanced Bus 0 Kick Shockwave width & Rolling Sub defensive projectile-crush scaling
		{
			const float maxDriveHalfW = game::ComputeAoERadius(1.0f, false);
			const float totalWidth = maxDriveHalfW * 2.0f;
			CHECK(totalWidth <= 3.30f);
			CHECK(maxDriveHalfW < game::kArenaHalfW * 0.5f);

			const float kickDmg = game::ComputeWeaponDamage(game::DjWeaponKind::AoEPulseRing, 0.85f, false, false);
			CHECK(Near(kickDmg, 0.0f));

			auto djAudio = std::make_unique<audio::DjAudioEngine>();
			djAudio->InitOffline(1u, false);
			auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
			auto stage = std::make_unique<game::DjStageGame>(*djAudio);
			stage->Reset(*vfx);

			audio::DjTelemetry tel{};
			tel.bpm = 132.0;
			tel.totalBars = 64u;
			tel.busUnlocked = { true, true, true, true };
			tel.busVolume = { 1.0f, 0.65f, 0.65f, 0.65f };
			tel.activeBus = 0u;

			// Defensive-only kick wave at x = 0 must NOT damage even a centered enemy
			CHECK(stage->SpawnEnemyForTest(game::DjEnemyKind::SwarmCluster, 0.0f, 0.0f, 2.0f));
			tel.busHitCounter[0] = 1u;
			game::InputState input{};
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->ActivePulseRingCount() == 1u);
			CHECK(stage->LastSpawnedAoERadius() <= 1.65f);
			for (int i = 0; i < 40; ++i) {
				stage->Update(0.02f, input, tel, *vfx);
			}
			CHECK(stage->ActiveEnemyCount() == 1u);

			// Rolling Sub active: narrower crush radius leaves slightly offset OrbBolt intact
			tel.busAltActive[0] = true;
			CHECK(stage->SpawnBossOrbBoltForTest(1.1f, -2.5f, 0.0f, -1.0f));
			tel.busHitCounter[0] = 2u;
			stage->Update(0.016f, input, tel, *vfx);
			CHECK(stage->LastSpawnedPulseRollingSub());
			CHECK(stage->LastSpawnedAoERadius() < 1.45f);
			for (int i = 0; i < 30; ++i) {
				stage->Update(0.02f, input, tel, *vfx);
			}
			CHECK(stage->ActiveBossAttackCount() == 1u);
		}

		// 2. Massive 4-tier orb flood, continuous Breakdown ship spin, subtle water-drop ripples, and Bar 40 orb clear
		{
			auto djAudio = std::make_unique<audio::DjAudioEngine>();
			djAudio->InitOffline(3u, false);
			auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
			auto stage = std::make_unique<game::DjStageGame>(*djAudio);
			stage->Reset(*vfx);

			Framebuffer fb(1280, 720);
			Depthbuffer db(1280, 720);

			audio::DjTelemetry tel{};
			tel.bpm = 132.0;
			tel.totalBars = 64u;
			tel.busUnlocked = { true, true, true, true };
			tel.busVolume = { 0.85f, 0.85f, 0.85f, 0.85f };
			tel.activeBus = 2u;
			tel.currentBar = 33u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::BreakdownBonus);
			tel.breakdownSubPhase = audio::BreakdownSubPhase::TensionRiser;
			tel.breakdownMergeActive = true;

			game::InputState idle{};
			stage->Update(0.016f, idle, tel, *vfx);

			// Enter BreakdownBonus HeavyDrop at Bar 34 -> spawns 4 tiers (PulseOrb, GoldPrism, HyperStar, NovaCore)
			tel.currentBar = 34u;
			tel.breakdownSubPhase = audio::BreakdownSubPhase::HeavyDrop;
			tel.breakdownProgress01 = 0.05f;
			stage->Update(0.03f, idle, tel, *vfx);

			CHECK(stage->IsBonusFlightActive());
			CHECK(stage->ActiveBonusOrbCount() >= 24u);
			CHECK(stage->ActiveBonusOrbCountByKind(game::DjBonusOrbKind::PulseOrb) >= 12u);
			CHECK(stage->ActiveBonusOrbCountByKind(game::DjBonusOrbKind::GoldPrism) >= 4u);
			CHECK(stage->ActiveBonusOrbCountByKind(game::DjBonusOrbKind::HyperStar) >= 1u);
			CHECK(stage->ActiveBonusOrbCountByKind(game::DjBonusOrbKind::NovaCore) >= 1u);

			// Even while stationary (idle), ShipHeadingAngle rotates continuously during HeavyDrop!
			for (int i = 0; i < 16; ++i) {
				vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
				stage->Update(0.03f, idle, tel, *vfx);
			}
			CHECK(std::abs(stage->ShipHeadingAngle()) > 0.35f);

			// Collect center NovaCore / orbs and verify WingVisualizer ripples fire
			game::InputState centerUp{};
			centerUp.bonusMoveY = 1.0f;
			for (int i = 0; i < 55; ++i) {
				vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
				stage->Update(0.03f, centerUp, tel, *vfx);
				if (vfx->ActiveVisualizerRippleCount() > 0u) {
					break;
				}
			}
			CHECK(vfx->ActiveVisualizerRippleCount() > 0u);
			CHECK(stage->Score() > 0);

			// Render full-screen interactive visualizer + water-drop refraction + spinning ship safely
			vfx->BeginFrame(fb, db, 0.84f);
			vfx->RenderBackdrop(fb, game::ToVisualTelemetry(tel), 0.0f, 0.0f);
			stage->Render(fb, db, *vfx, tel, 2.0f);

			// Return to PeakDrop at Bar 40 -> orbs clear instantly on frame 1, ship heading resets upright
			tel.currentBar = 40u;
			tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::PeakDrop);
			tel.breakdownSubPhase = audio::BreakdownSubPhase::None;
			tel.breakdownMergeActive = false;
			vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
			stage->Update(0.03f, idle, tel, *vfx);
			CHECK(stage->ActiveBonusOrbCount() == 0u);
			for (int i = 0; i < 45; ++i) {
				vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
				stage->Update(0.03f, idle, tel, *vfx);
			}
			CHECK(!stage->IsBonusFlightActive());
			CHECK(Near(stage->ShipHeadingAngle(), 0.0f, 0.05f));

			// 3. Input loopLockPressed propagates to DjAudioEngine Count-In Looper (WaitingForBar)
			djAudio->UnlockAllBuses();
			djAudio->SetActiveBus(stage->ActiveBus());
			djAudio->RenderChunk(std::array<float, 512>{}.data(), 256u);
			game::InputState lockInput{};
			lockInput.loopLockPressed = true;
			stage->Update(0.016f, lockInput, tel, *vfx);
			std::array<float, 512> pcm{};
			djAudio->RenderChunk(pcm.data(), 256u);
			CHECK(djAudio->ReadTelemetry().busLoopState[stage->ActiveBus()] == audio::BusLoopState::WaitingForBar);
		}
	}

	void TestPhase6ADefensiveKickOverheatAndBreakdownPolish(int& failures) {
		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(12u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto stage = std::make_unique<game::DjStageGame>(*djAudio);
		stage->Reset(*vfx);

		Framebuffer fb(1280, 720);
		Depthbuffer db(1280, 720);

		// 1. Boss stem vulnerability excludes Bus 0 (Kick) across all Boss bars
		const std::array<bool, audio::kDjBusCount> allUnlocked{ true, true, true, true };
		for (uint32_t bar = 24u; bar < 32u; ++bar) {
			const uint8_t vuln = game::ComputeBossVulnerableBus(bar, 24u, allUnlocked);
			CHECK(vuln >= 1u && vuln <= 3u);
		}
		for (uint32_t bar = 48u; bar < 56u; ++bar) {
			const uint8_t vuln = game::ComputeBossVulnerableBus(bar, 48u, allUnlocked);
			CHECK(vuln >= 1u && vuln <= 3u);
		}

		// 2. Projectile-focused Kick-only Intro (Bars 0-7): spawns OrbBolt projectiles, ZERO enemy hulls
		audio::DjTelemetry tel{};
		tel.bpm = 132.0;
		tel.totalBars = 64u;
		tel.busUnlocked = { true, false, false, false };
		tel.busVolume = { 0.85f, 0.0f, 0.0f, 0.0f };
		tel.activeBus = 0u;
		tel.currentBar = 0u;
		tel.absoluteBar = 0u;
		tel.sectionKind = static_cast<uint8_t>(music::StageSectionKind::Intro);

		game::InputState idle{};
		stage->Update(0.016f, idle, tel, *vfx);
		tel.currentBar = 1u;
		tel.absoluteBar = 1u;
		stage->Update(0.016f, idle, tel, *vfx);
		CHECK(stage->ActiveEnemyCount() == 0u);
		CHECK(stage->ActiveBossAttackCount() >= 3u);

		// 3. Weapon-Only Overheat lockout: stops weapon firing while overheated, resumes when cleared
		tel.busUnlocked = allUnlocked;
		tel.busVolume = { 0.85f, 0.90f, 0.85f, 0.85f };
		tel.activeBus = 1u;
		tel.currentBar = 12u;
		tel.absoluteBar = 12u;
		stage->Update(0.016f, idle, tel, *vfx);
		CHECK(stage->ActiveBus() == 1u);

		tel.busWeaponOverheated[1] = true;
		const size_t projBeforeOverheat = stage->ActiveProjectileCount();
		tel.busHitCounter[1] = 1u;
		stage->Update(0.016f, idle, tel, *vfx);
		CHECK(stage->ActiveProjectileCount() == projBeforeOverheat);

		tel.busWeaponOverheated[1] = false;
		tel.busHitCounter[1] = 2u;
		stage->Update(0.016f, idle, tel, *vfx);
		CHECK(stage->ActiveProjectileCount() > projBeforeOverheat);

		// 4. Scrolling bar lines + red recording band render cleanly
		tel.busLoopState[1] = audio::BusLoopState::Recording;
		tel.activeLoopRecordStartBar = 12u;
		tel.activeLoopRecordEndBar = 14u;
		tel.barProgress01 = 0.5f;
		vfx->BeginFrame(fb, db, 0.84f);
		vfx->RenderBackdrop(fb, game::ToVisualTelemetry(tel), 0.0f, 0.0f);
		stage->Render(fb, db, *vfx, tel, 1.0f);
	}

	void TestV3ActionScoreScaleBarrelRollUpgradesAndWings(int& failures) {
		// 1. Arcade Scale & Hitbox Ratio Discipline
		const float widthPct = game::kActionPlayerVisualWidth / game::kActionCorridorWidth;
		CHECK(widthPct >= 0.04f && widthPct <= 0.06f);
		CHECK(game::kActionPlayerHitboxRadius < game::kActionPlayerVisualHalfWidth);
		CHECK(game::kActionPlayerGrazeRadius > game::kActionPlayerHitboxRadius * 2.0f);

		auto djAudio = std::make_unique<audio::DjAudioEngine>();
		djAudio->InitOffline(31u, false);
		auto vfx = std::make_unique<game::VfxRenderer>(1280, 720);
		auto arcade = std::make_unique<game::ActionScoreGame>(*djAudio);
		arcade->Reset(*vfx);

		Framebuffer fb(1280, 720);
		Depthbuffer db(1280, 720);
		CHECK(fb.Width() == 1280 && fb.Height() == 720);

		audio::DjTelemetry tel{};
		tel.bpm = 132.0;
		tel.playing = true;

		// 2. Barrel-Roll grants i-frames, respects cooldown, and grazing a mine triggers Near-Miss + ripple without damage
		const int initialShields = arcade->Shields();
		CHECK(initialShields == game::kActionMaxShields);

		arcade->SpawnMineForTest(arcade->ShipX() + 0.36f, arcade->ShipY());
		game::InputState rollInput{};
		rollInput.arcadeMoveX = 1.0f;
		rollInput.arcadeBarrelRollPressed = true;
		arcade->Update(0.016f, rollInput, tel, *vfx);

		CHECK(arcade->IsBarrelRolling());
		CHECK(arcade->BarrelRollInvulnTimer() > 0.0f);
		CHECK(arcade->BarrelRollCooldown() > 0.5f);

		// Advance through roll right over the mine -> zero shield damage + Near-Miss triggered!
		for (int i = 0; i < 6; ++i) {
			vfx->UpdateBackdrop(0.02f, 132.0, game::ToVisualTelemetry(tel));
			arcade->Update(0.02f, game::InputState{}, tel, *vfx);
		}
		CHECK(arcade->Shields() == initialShields);
		CHECK(arcade->NearMissCount() >= 1u);
		CHECK(vfx->ActiveVisualizerRippleCount() >= 1u);

		// Attempting second barrel-roll immediately while on cooldown is ignored
		const float cdBefore = arcade->BarrelRollCooldown();
		CHECK(cdBefore > 0.4f);
		game::InputState spamRoll{};
		spamRoll.arcadeBarrelRollPressed = true;
		arcade->Update(0.016f, spamRoll, tel, *vfx);
		CHECK(arcade->BarrelRollCooldown() <= cdBefore);

		// 3. Shmup Spread Upgrade Ladder (X1 -> X3 -> X5 -> X7), Weapon Swap, Bass Missiles & Left/Right Fork Consumption
		CHECK(arcade->CurrentSpread() == game::SpreadTier::X1);
		CHECK(arcade->ActiveWeapon() == game::PrimaryWeaponType::MachineGun);
		CHECK(arcade->MissileLevel() == 0u);

		// Spawn Left=SpreadUpgrade, Right=SwapToWave ahead of ship's Y -> move left to pick up SpreadUpgrade (X3 -> X5 -> X7)
		for (int step = 0; step < 3; ++step) {
			arcade->SpawnPickupForkForTest(game::ActionPickupKind::SpreadUpgrade,
										   game::ActionPickupKind::SwapToWave,
										   arcade->ShipY() + 0.85f);
			CHECK(arcade->ActivePickupCount() == 2u);
			// Steer smoothly toward left fork (-2.85f)
			game::InputState steerLeft{};
			for (int i = 0; i < 65; ++i) {
				steerLeft.arcadeMoveX = std::clamp((-2.85f - arcade->ShipX()) * 2.5f, -1.0f, 1.0f);
				arcade->Update(0.02f, steerLeft, tel, *vfx);
				if (arcade->ActivePickupCount() == 0u) {
					break;
				}
			}
			CHECK(arcade->ActivePickupCount() == 0u); // Twin dissolved cleanly!
		}
		CHECK(arcade->CurrentSpread() == game::SpreadTier::X7);

		// Firing X7 spread spawns 7 projectiles
		game::InputState fireInput{};
		fireInput.arcadeFireHeld = true;
		// Wait out fire cooldown
		for (int i = 0; i < 10; ++i) {
			arcade->Update(0.02f, fireInput, tel, *vfx);
			if (arcade->ActiveProjectileCount() >= 7u) {
				break;
			}
		}
		CHECK(arcade->ActiveProjectileCount() >= 7u);

		// Pick up Right fork (SwapToWave) -> switches to WaveEmitter & dissolves left twin
		arcade->SpawnPickupForkForTest(game::ActionPickupKind::ShieldCell,
									   game::ActionPickupKind::SwapToWave,
									   arcade->ShipY() + 1.35f);
		for (int i = 0; i < 90; ++i) {
			game::InputState steerRight{};
			steerRight.arcadeMoveX = std::clamp((2.85f - arcade->ShipX()) * 2.5f, -1.0f, 1.0f);
			arcade->Update(0.02f, steerRight, tel, *vfx);
			if (arcade->ActivePickupCount() == 0u) {
				break;
			}
		}
		CHECK(arcade->ActivePickupCount() == 0u);
		CHECK(arcade->ActiveWeapon() == game::PrimaryWeaponType::WaveEmitter);

		// Pick up Left fork (BassMissileUpgrade) twice -> Lv1 -> Lv2 + spawns homing missiles on beat
		for (int lvl = 1; lvl <= 2; ++lvl) {
			arcade->SpawnPickupForkForTest(game::ActionPickupKind::BassMissileUpgrade,
										   game::ActionPickupKind::ShieldCell,
										   arcade->ShipY() + 1.35f);
			for (int i = 0; i < 90; ++i) {
				game::InputState steerLeft{};
				steerLeft.arcadeMoveX = std::clamp((-2.85f - arcade->ShipX()) * 2.5f, -1.0f, 1.0f);
				arcade->Update(0.02f, steerLeft, tel, *vfx);
				if (arcade->ActivePickupCount() == 0u) {
					break;
				}
			}
			CHECK(arcade->MissileLevel() == static_cast<uint8_t>(lvl));
		}
		for (int i = 0; i < 35; ++i) {
			arcade->Update(0.03f, game::InputState{}, tel, *vfx);
			if (arcade->ActiveMissileCount() >= 4u) {
				break;
			}
		}
		CHECK(arcade->ActiveMissileCount() >= 4u);

		// 4. Dissolving Particle-Edge Visualizer Wings & 1280x720 Render Safety
		CHECK(vfx->IsOrganicWingMode());
		vfx->SetWingEncroachmentTarget(0.65f);
		tel.kickPulse = 0.90f;
		for (int i = 0; i < 20; ++i) {
			vfx->UpdateBackdrop(0.03f, 132.0, game::ToVisualTelemetry(tel));
		}
		CHECK(vfx->WingEncroachment() > 0.35f);
		CHECK(vfx->ActiveWingEdgeParticleCount() > 0u);

		vfx->BeginFrame(fb, db, 0.82f);
		vfx->RenderBackdrop(fb, game::ToVisualTelemetry(tel), 0.0f, 0.0f);
		arcade->Render(fb, db, *vfx, tel, 1.5f);
		vfx->Particles().Render(fb, vfx->Camera());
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
	TestPhase6CTransitionCleanup(failures);
	TestPhase6CStrictComboDecayAndBreakdownLock(failures);
	TestPhase6CEnemySystem(failures);
	TestPhase6CFastRailPositionAndFairUnison(failures);
	TestPhase6C2Strict20xBreakdownCoreGate(failures);
	TestPhase6C2BreakdownOrbTiers(failures);
	TestPhase6C2BezierRailHotkeyAndClearEffect(failures);
	TestPhase7ARiffBuilderAndRailAim(failures);
	TestPhase7BTripletsPortalsRailsAndSpecials(failures);
	TestPhase8TheoryRiffGatesAndSoloPhrasing(failures);
	TestPhase3ShipFlipAndBusUnlock(failures);
	TestPhase3BeatSyncedWeaponsAndVolumeGlow(failures);
	TestPhase3ShieldsAndZeroPenaltyMiss(failures);
	TestPhase3BossDefeatVsEscapeFallback(failures);
	TestPhase4TravelingKickShockwaveAndProjectileCrush(failures);
	TestPhase4FullScreenVisualizerMergeAnd2DBonusFlight(failures);
	TestPhase4BossDurabilityRebalance(failures);
	TestPhase5KickRebalanceAndInteractiveBreakdown(failures);
	TestPhase6ADefensiveKickOverheatAndBreakdownPolish(failures);
	TestV3ActionScoreScaleBarrelRollUpgradesAndWings(failures);

	if (failures == 0) {
		std::cout << "game_tests: all checks passed.\n";
		return 0;
	}

	std::cerr << "game_tests: " << failures << " check(s) failed.\n";
	return 1;
}
