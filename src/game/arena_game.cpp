#include "game/arena_game.h"

#include "math/transform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;
		constexpr float kPlayerMarginX = 0.64f;
		constexpr float kPlayerMarginY = 0.78f;
		constexpr float kSpawnY = kArenaHalfH + 1.05f;
		constexpr float kDespawnY = -kArenaHalfH - 1.5f;

		constexpr float kOrbCollectRadius = 0.90f;
		constexpr float kPowerUpCollectRadius = 0.96f;
		constexpr float kMagnetPullRadius = 5.80f;
		constexpr float kShardHitRadius = 0.48f;
		constexpr float kShardGrazeRadius = 1.44f; // Kept generous for rewarding near-misses
		constexpr float kCoreHitRadius = 0.92f;
		constexpr float kBreakdownCoreHitRadius = 1.12f;
		constexpr float kJuggernautHitRadius = 1.15f;
		constexpr float kJuggernautGrazeRadius = 2.15f;
		constexpr float kMineHitRadius = 0.68f;
		constexpr float kSentinelHitRadius = 0.64f;
		constexpr float kSentinelGrazeRadius = 1.56f;
		constexpr float kPylonHitRadius = 0.44f;

		constexpr std::array<int, 5> kOrbMelodyOffsets = { 0, 2, 4, 6, 7 };
		constexpr std::array<int, 6> kCoreHitOffsets = { 0, 2, 4, 7, 9, 11 };
		constexpr std::array<int, 4> kGateChordTargets = { 3, 5, 6, 4 };
		constexpr std::array<uint32_t, 4> kGateStepColors = {
			0x38E8FFFFu, // Step 1: Electric Cyan
			0xB858FFFFu, // Step 2: Neon Violet
			0xFF4CD4FFu, // Step 3: Hot Magenta
			0xFFD850FFu  // Step 4: Solar Gold
		};

		constexpr music::SongSection SongSectionForTrack(uint8_t sectionIdx) noexcept {
			switch (sectionIdx & 3u) {
			case 0u: return music::SongSection::MainGroove;
			case 1u: return music::SongSection::EvolutionA;
			case 2u: return music::SongSection::EvolutionB;
			case 3u:
			default: return music::SongSection::EvolutionA;
			}
		}

		float DistSq(float x0, float y0, float x1, float y1) noexcept {
			const float dx = x1 - x0;
			const float dy = y1 - y0;
			return dx * dx + dy * dy;
		}

		// Closest distance squared from point (px, py) to segment (ax, ay)->(bx, by).
		float PointSegmentDistSq(float px, float py, float ax, float ay, float bx, float by) noexcept {
			const float vx = bx - ax;
			const float vy = by - ay;
			const float lenSq = vx * vx + vy * vy;
			if (lenSq <= 1e-6f) {
				return DistSq(px, py, ax, ay);
			}
			const float t = std::clamp(((px - ax) * vx + (py - ay) * vy) / lenSq, 0.0f, 1.0f);
			const float cx = ax + t * vx;
			const float cy = ay + t * vy;
			return DistSq(px, py, cx, cy);
		}

		void DrawPixelTextShadowed(Framebuffer& fb, int x, int y, const char* text, int scale, uint32_t color, bool additive = false) noexcept {
			DrawPixelText(fb, x + scale, y + scale, text, scale, 0x060810FFu, false);
			DrawPixelText(fb, x, y, text, scale, color, additive);
		}

	} // namespace

	ArenaGame::ArenaGame(audio::AudioEngine& audioEngine) noexcept
		: audio_(audioEngine) {
		SyncAudioLayer();
	}

	void ArenaGame::SetActiveGenre(music::GenreId genre, VfxRenderer& vfx) noexcept {
		activeGenre_ = genre;
		const music::GenrePack& pack = music::GetGenrePack(genre);
		activeKey_ = pack.defaultKey;
		bpm_ = pack.bpm;
		const music::ChordProgression& prog = pack.Section(music::SongSection::MainGroove).progression;
		chordDegree_ = prog.DegreeAt(0);
		specialSystem_.SetMusicContext(activeKey_, prog);
		if (playMode_ == ArenaPlayMode::LockInBuild) {
			riffBuilder_.BeginBuild(activeGenre_, activeKey_, prog, activeBuildTargetWalls_, isEvolutionBridge_, rngState_ ^ 0x47u);
		}

		breakdownRoundActive_ = false;
		progression_.inBreakdown = false;
		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseNone;
		lastArrangementPhase_ = 0u;
		lastSigBreakActive_ = 0u;
		lastSongMode_ = 1u;
		breakdownFallbackBeats_ = 0.0;
		breakdownProgressDisplay_ = 0.0f;
		specialSystem_.Cancel(audio_);
		vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
		vfx.SetPalette(DefaultPaletteForGenre(genre));
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.TriggerRailFlash(cpal.primaryRail, 0.75f);
		ShowBanner(pack.name, cpal.primaryRail, 1.8f);
	}

	void ArenaGame::TriggerTestBreakdown(VfxRenderer& vfx) noexcept {
		if (gameOver_) {
			audio_.TriggerBreakdown();
			return;
		}
		if (!breakdownRoundActive_) {
			StartBreakdownRound(vfx);
		} else {
			breakdownSeenInTelemetry_ = false;
			lastBreakdownPhase_ = audio::kBreakdownPhaseTension;
			breakdownFallbackBeats_ = 0.0;
			breakdownProgressDisplay_ = 0.0f;
			vfx.SetBreakdownState(audio::kBreakdownPhaseTension, 0.0f);
			audio_.TriggerBreakdown();
			const ColorPalette cpal = vfx.CurrentColorPalette();
			vfx.TriggerRailFlash(cpal.primaryRail, 0.9f);
			ShowBanner("20X BREAKDOWN!", cpal.accentFlash, 2.0f);
		}
	}

	void ArenaGame::TriggerSignatureBreak(VfxRenderer& vfx) noexcept {
		audio_.TriggerSignatureBreak();
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.TriggerRailFlash(cpal.accentFlash, 0.90f);
		vfx.TriggerWingFlashWave(cpal.primaryRail);
		ShowBanner("SIGNATURE BREAK", cpal.accentFlash, 1.5f);
	}

	void ArenaGame::TriggerUnisonBreak(VfxRenderer& vfx) noexcept {
		audio_.TriggerUnisonBreak();
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.TriggerRailFlash(cpal.accentFlash, 0.95f);
		vfx.TriggerWingFlashWave(cpal.accentFlash);
		ShowBanner("UNISON BREAK", cpal.accentFlash, 1.5f);
	}

	void ArenaGame::NotifyBuildAudition(VfxRenderer& vfx, bool enteredBuild, uint8_t stageOrUnlock) noexcept {
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.TriggerRailFlash(enteredBuild ? cpal.secondaryGlow : cpal.primaryRail, 0.72f);
		if (stageOrUnlock >= static_cast<uint8_t>(activeBuildTargetWalls_)) {
			ShowBanner("DROP UNLOCKING", cpal.accentFlash, 1.3f);
		} else {
			std::array<char, 24> banner{};
			std::snprintf(banner.data(),
						  banner.size(),
						  isEvolutionBridge_ ? "BRIDGE %u/%d" : "BUILD %u/%d",
						  static_cast<unsigned>(stageOrUnlock) + 1u,
						  activeBuildTargetWalls_);
			ShowBanner(banner.data(), cpal.primaryRail, 1.2f);
		}
	}

	void ArenaGame::OnPaletteChanged(VfxRenderer& vfx) noexcept {
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.TriggerRailFlash(cpal.primaryRail, 0.85f);
		vfx.TriggerWingFlashWave(cpal.secondaryGlow);
		ShowBanner(vfx.CurrentPaletteName(), cpal.primaryRail, 1.4f);
	}

	int ArenaGame::ActiveProjectileCount() const noexcept {
		int count = 0;
		for (const Projectile& p : projectiles_) {
			if (p.active) {
				++count;
			}
		}
		return count;
	}

	int ArenaGame::ActiveUnisonLaserCount() const noexcept {
		int count = 0;
		for (const UnisonLaser& l : unisonLasers_) {
			if (l.active) {
				++count;
			}
		}
		return count;
	}

	int ArenaGame::ActiveUnisonMissileCount() const noexcept {
		int count = 0;
		for (const UnisonMissile& m : unisonMissiles_) {
			if (m.active) {
				++count;
			}
		}
		return count;
	}

	bool ArenaGame::AllActiveUnisonLasersAreVertical() const noexcept {
		for (const UnisonLaser& l : unisonLasers_) {
			if (!l.active) {
				continue;
			}
			if (std::abs(l.x0 - l.x1) > 0.02f || std::abs(l.y0 - l.y1) < 1.0f) {
				return false;
			}
		}
		return true;
	}

	bool ArenaGame::AllActiveUnisonMissilesAreVertical() const noexcept {
		for (const UnisonMissile& m : unisonMissiles_) {
			if (!m.active) {
				continue;
			}
			if (std::abs(m.vx) > 0.02f || m.vy >= -0.5f) {
				return false;
			}
		}
		return true;
	}

	int ArenaGame::ActiveBarrierCount() const noexcept {
		int count = 0;
		for (const PhaseSweepBarrier& b : barriers_) {
			if (b.active) {
				++count;
			}
		}
		return count;
	}

	int ArenaGame::ActiveBuildWallCount() const noexcept {
		int count = 0;
		for (const BuildGateWall& w : buildWalls_) {
			if (w.active) {
				++count;
			}
		}
		return count;
	}

	void ArenaGame::SpawnSwarmDroneAt(float x, float y, int hp) noexcept {
		enemies_.SpawnSwarmDrone(x, y, hp);
	}

	void ArenaGame::SpawnFlankSkimmerAt(float x, float y, int hp) noexcept {
		enemies_.SpawnFlankSkimmer(x, y, hp);
	}

	void ArenaGame::SpawnBeatTurretAt(float x, float y, int hp, float hoverY) noexcept {
		enemies_.SpawnBeatTurret(x, y, hp, hoverY);
	}

	float ArenaGame::FirstActiveUnisonLaserTelegraph() const noexcept {
		for (const UnisonLaser& l : unisonLasers_) {
			if (l.active) {
				return l.telegraphTimer;
			}
		}
		return 0.0f;
	}

	float ArenaGame::FirstActiveUnisonMissileTelegraph() const noexcept {
		for (const UnisonMissile& m : unisonMissiles_) {
			if (m.active) {
				return m.telegraphTimer;
			}
		}
		return 0.0f;
	}

	float ArenaGame::ComputeMaxUnisonSafeCorridorFraction() const noexcept {
		constexpr float kPillarHalfW = 0.50f;
		std::array<std::pair<float, float>, 8> blocked{};
		int blockedCount = 0;
		for (const UnisonLaser& l : unisonLasers_) {
			if (!l.active) {
				continue;
			}
			const float minX = std::clamp(std::min(l.x0, l.x1) - kPillarHalfW, -kArenaHalfW, kArenaHalfW);
			const float maxX = std::clamp(std::max(l.x0, l.x1) + kPillarHalfW, -kArenaHalfW, kArenaHalfW);
			if (blockedCount < static_cast<int>(blocked.size())) {
				blocked[static_cast<size_t>(blockedCount++)] = { minX, maxX };
			}
		}
		if (blockedCount == 0) {
			return 1.0f;
		}
		std::sort(blocked.begin(), blocked.begin() + blockedCount, [](const auto& a, const auto& b) {
			return a.first < b.first;
		});
		float maxSafe = 0.0f;
		float cursor = -kArenaHalfW;
		for (int i = 0; i < blockedCount; ++i) {
			if (blocked[static_cast<size_t>(i)].first > cursor) {
				maxSafe = std::max(maxSafe, blocked[static_cast<size_t>(i)].first - cursor);
			}
			cursor = std::max(cursor, blocked[static_cast<size_t>(i)].second);
		}
		maxSafe = std::max(maxSafe, kArenaHalfW - cursor);
		return std::clamp(maxSafe / (2.0f * kArenaHalfW), 0.0f, 1.0f);
	}

	void ArenaGame::SpawnPhaseSweepBarrierImmediate(float startY,
												  float warningSec,
												  float gapCenterX,
												  float gapHalfWidth) noexcept {
		for (PhaseSweepBarrier& b : barriers_) {
			if (!b.active) {
				b.y = startY;
				b.halfThickness = 0.34f;
				b.gapHalfWidth = std::clamp(gapHalfWidth, 0.0f, kArenaHalfW * 0.4f);
				const float maxCenter = std::max(0.0f, kArenaHalfW - b.gapHalfWidth - 0.95f);
				b.gapCenterX = std::clamp(gapCenterX, -maxCenter, maxCenter);
				b.gapFlashTimer = 0.0f;
				b.warningDuration = std::max(0.0f, warningSec);
				b.warningTimer = std::max(0.0f, warningSec);
				b.speedMul = 1.05f;
				b.weaved = false;
				b.shattered = false;
				b.hitPlayer = false;
				b.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnBreakdownCoreAt(float x, float y, int hp) noexcept {
		SpawnTarget(x, y, TargetKind::BreakdownCore, true, std::max(1, hp));
	}

	void ArenaGame::SpawnUnisonBreakCoreAt(float x, float y, int hp) noexcept {
		SpawnTarget(x, y, TargetKind::UnisonBreakCore, true, std::max(1, hp));
	}

	void ArenaGame::SpawnHeavyJuggernautAt(float x, float y, int hp) noexcept {
		SpawnTarget(x, y, TargetKind::HeavyJuggernaut, false, std::max(1, hp));
	}

	void ArenaGame::SpawnSweepingSentinelAt(float anchorX, float y, float sweepAmp, float phaseOffset) noexcept {
		SpawnSweepingSentinel(anchorX, y, sweepAmp, phaseOffset, 0.90f);
	}

	int ArenaGame::ActiveSentinelCount() const noexcept {
		int count = 0;
		for (const SweepingSentinel& s : sentinels_) {
			if (s.active) {
				++count;
			}
		}
		return count;
	}

	float ArenaGame::GetFirstSentinelX() const noexcept {
		for (const SweepingSentinel& s : sentinels_) {
			if (s.active) {
				return s.x;
			}
		}
		return 0.0f;
	}

	void ArenaGame::SpawnBezierModRailImmediate(BezierPoint2D p0,
												BezierPoint2D p1,
												BezierPoint2D p2,
												BezierPoint2D p3) noexcept {
		for (BezierModRail& r : rails_) {
			if (!r.active) {
				r.p0 = p0;
				r.p1 = p1;
				r.p2 = p2;
				r.p3 = p3;
				r.riderT = 0.0f;
				r.riderSpeedT = 1.45f;
				r.scoreTickAccum = 0.0f;
				r.sparkAccum = 0.0f;
				r.choiceGroupId = 0;
				r.chainId = nextRailChainId_++;
				r.chainIndex = 0;
				r.chainTotal = 1;
				r.nextRailSlot = -1;
				r.playerLocked = false;
				r.completed = false;
				r.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnChainedBezierRailsImmediate(int segmentCount) noexcept {
		const int count = std::clamp(segmentCount, 2, 3);
		std::array<int, 3> slots{ -1, -1, -1 };
		int found = 0;
		for (size_t i = 0; i < rails_.size() && found < count; ++i) {
			if (!rails_[i].active) {
				slots[static_cast<size_t>(found++)] = static_cast<int>(i);
			}
		}
		if (found < count) {
			return;
		}
		const int cid = nextRailChainId_++;
		const float gapY = kBezierChainGapY;
		const float safeMaxX = kArenaHalfW - 1.45f;
		float curY0 = std::clamp(playerY_ + 0.10f, -5.0f, 1.0f);
		float prevExitX = std::clamp(playerX_, -safeMaxX, safeMaxX);
		for (int s = 0; s < count; ++s) {
			BezierModRail& r = rails_[static_cast<size_t>(slots[static_cast<size_t>(s)])];
			const float segRise = (s == 0) ? 4.4f : ((s == 1) ? 2.5f : 1.8f);
			const float dir = ((s & 1) == 0) ? 1.0f : -1.0f;
			const float xStart = (s == 0) ? prevExitX : std::clamp(prevExitX - dir * 0.35f, -safeMaxX, safeMaxX);
			const float xEnd = std::clamp(dir * 1.10f, -safeMaxX, safeMaxX);
			r.p0 = BezierPoint2D{ xStart, curY0 };
			r.p1 = BezierPoint2D{ xStart + dir * 0.65f, curY0 + segRise * 0.34f };
			r.p2 = BezierPoint2D{ xEnd - dir * 0.22f, curY0 + segRise * 0.68f };
			r.p3 = BezierPoint2D{ xEnd, curY0 + segRise };
			curY0 = r.p3.y + gapY;
			prevExitX = xEnd;
			r.riderT = 0.0f;
			r.riderSpeedT = 1.45f;
			r.scoreTickAccum = 0.0f;
			r.sparkAccum = 0.0f;
			r.choiceGroupId = 0;
			r.chainId = cid;
			r.chainIndex = s;
			r.chainTotal = count;
			r.nextRailSlot = (s + 1 < count) ? slots[static_cast<size_t>(s + 1)] : -1;
			r.playerLocked = false;
			r.completed = false;
			r.active = true;
		}
		railChainFromDash_ = false;
		railChainDashBeatSynced_ = false;
	}

	float ArenaGame::FirstChainSegmentGapDistance() const noexcept {
		for (const BezierModRail& r : rails_) {
			if (r.active && r.chainIndex == 0 && r.nextRailSlot >= 0 &&
				r.nextRailSlot < static_cast<int>(rails_.size())) {
				const BezierModRail& nextR = rails_[static_cast<size_t>(r.nextRailSlot)];
				if (nextR.active) {
					const float dx = nextR.p0.x - r.p3.x;
					const float dy = nextR.p0.y - r.p3.y;
					return std::sqrt(dx * dx + dy * dy);
				}
			}
		}
		return 0.0f;
	}

	int ArenaGame::ActiveRailCount() const noexcept {
		int count = 0;
		for (const BezierModRail& r : rails_) {
			if (r.active) {
				++count;
			}
		}
		return count;
	}

	float ArenaGame::LockedRailProgress() const noexcept {
		if (!railLocked_ || lockedRailIndex_ < 0 || lockedRailIndex_ >= static_cast<int>(rails_.size())) {
			return 0.0f;
		}
		const BezierModRail& r = rails_[static_cast<size_t>(lockedRailIndex_)];
		return r.active ? r.riderT : 0.0f;
	}

	int ArenaGame::LockedRailChainIndex() const noexcept {
		if (!railLocked_ || lockedRailIndex_ < 0 || lockedRailIndex_ >= static_cast<int>(rails_.size())) {
			return -1;
		}
		const BezierModRail& r = rails_[static_cast<size_t>(lockedRailIndex_)];
		return r.active ? r.chainIndex : -1;
	}

	float ArenaGame::LockedRailChainProgress() const noexcept {
		if (!railLocked_ || lockedRailIndex_ < 0 || lockedRailIndex_ >= static_cast<int>(rails_.size())) {
			return 0.0f;
		}
		const BezierModRail& r = rails_[static_cast<size_t>(lockedRailIndex_)];
		if (!r.active) {
			return 0.0f;
		}
		return ComputeRailChainProgress(r.chainIndex, r.chainTotal, r.riderT);
	}

	void ArenaGame::EnterLockInBuildMode(VfxRenderer& vfx, bool evolveNewRiff) noexcept {
		UpdateDroneAudio(false, chordDegree_, 0.0f);
		specialSystem_.Cancel(audio_);
		ClearPhaseScopedEntities(true, true, true, vfx, true);

		playMode_ = ArenaPlayMode::LockInBuild;
		isEvolutionBridge_ = false;
		activeBuildTargetWalls_ = kLockInInitialWalls;
		buildWallsSpawned_ = 0;
		buildWallsResolved_ = 0;
		buildRhythmHits_ = 0;
		lastSubGateSide_ = -1;
		lastBuildLaneSlot_ = -1;
		switchBonusStreak_ = 0;
		nextBuildWallStep_ = (hasStepBaseline_ ? lastGlobalStep_ : fallbackStepCounter_) + 8ull;
		relockRingPendingAfterBreakdown_ = false;
		lastUnlockLockedCustomRiff_ = false;
		const music::ChordProgression& lockProg = music::GetGenrePack(activeGenre_).Section(SongSectionForTrack(progression_.trackSection)).progression;
		riffBuilder_.BeginBuild(activeGenre_, activeKey_, lockProg, activeBuildTargetWalls_, false, rngState_ ^ static_cast<uint32_t>(evolutionCount_ + 1) * 131u);
		specialSystem_.SetMusicContext(activeKey_, lockProg);
		dashTimer_ = 0.0f;
		playerVx_ = 0.0f;
		playerVy_ = 0.0f;

		audio_.EnterLockInBuild(evolveNewRiff);
		if (evolveNewRiff) {
			progression_.trackSection = static_cast<uint8_t>((progression_.trackSection + 1u) % kTrackSectionCount);
			++progression_.totalEvolutions;
			++evolutionCount_;
			vfx.SetStageAccentPalette(progression_.trackSection);
			vfx.TransitionToNextPalette();
			vfx.TriggerNextNormalWingMode();
		}
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.SpawnShockwave(playerX_, playerY_, cpal.secondaryGlow);
		vfx.TriggerRailFlash(cpal.secondaryGlow, 0.85f);
		vfx.TriggerWingFlashWave(cpal.primaryRail);
		std::array<char, 28> bBuf{};
		std::snprintf(bBuf.data(), bBuf.size(), "LOCK-IN BUILD 1/%d", activeBuildTargetWalls_);
		ShowBanner(evolveNewRiff ? "EVOLVE LOCK-IN!" : bBuf.data(), cpal.primaryRail, 1.5f);
	}

	void ArenaGame::EnterEvolutionBridgeMode(VfxRenderer& vfx) noexcept {
		UpdateDroneAudio(false, chordDegree_, 0.0f);
		specialSystem_.Cancel(audio_);
		ClearPhaseScopedEntities(true, true, true, vfx, true);

		playMode_ = ArenaPlayMode::LockInBuild;
		isEvolutionBridge_ = true;
		activeBuildTargetWalls_ = kEvolutionBridgeWalls;
		buildWallsSpawned_ = 0;
		buildWallsResolved_ = 0;
		buildRhythmHits_ = 0;
		lastSubGateSide_ = -1;
		lastBuildLaneSlot_ = -1;
		switchBonusStreak_ = 0;
		nextBuildWallStep_ = (hasStepBaseline_ ? lastGlobalStep_ : fallbackStepCounter_) + 6ull;
		relockRingPendingAfterBreakdown_ = false;
		lastUnlockLockedCustomRiff_ = false;
		const music::ChordProgression& bridgeProg = music::GetGenrePack(activeGenre_).Section(SongSectionForTrack(progression_.trackSection)).progression;
		riffBuilder_.BeginBuild(activeGenre_, activeKey_, bridgeProg, activeBuildTargetWalls_, true, rngState_ ^ static_cast<uint32_t>(evolutionCount_ + 1) * 257u);
		specialSystem_.SetMusicContext(activeKey_, bridgeProg);
		dashTimer_ = 0.0f;
		playerVx_ = 0.0f;
		playerVy_ = 0.0f;
		comboDecayGrace_ = kComboDecayGraceSec;
		progression_.TouchActivity();

		audio_.EnterEvolutionBridge();
		progression_.trackSection = static_cast<uint8_t>((progression_.trackSection + 1u) % kTrackSectionCount);
		++progression_.totalEvolutions;
		++evolutionCount_;
		vfx.SetStageAccentPalette(progression_.trackSection);
		vfx.TransitionToNextPalette();
		vfx.TriggerNextNormalWingMode();

		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.SpawnShockwave(playerX_, playerY_, cpal.accentFlash);
		vfx.TriggerRailFlash(cpal.secondaryGlow, 0.85f);
		vfx.TriggerWingFlashWave(cpal.primaryRail);
		ShowBanner("EVOLUTION BRIDGE 1/3", cpal.accentFlash, 1.5f);
	}

	void ArenaGame::EnterFreeFlightForTest(VfxRenderer& vfx) noexcept {
		ClearPhaseScopedEntities(true, false, false, vfx, false);
		playMode_ = ArenaPlayMode::FreeFlight;
		isEvolutionBridge_ = false;
		buildWallsSpawned_ = activeBuildTargetWalls_;
		buildWallsResolved_ = activeBuildTargetWalls_;
		freeFlightSteps_ = 0u;
		nextRelockSpawnStep_ = 288u;
		nextRailSpawnStep_ = 176u;
		comboDecayGrace_ = kComboDecayGraceSec;
		progression_.TouchActivity();
		vfx.TriggerRailFlash(vfx.CurrentColorPalette().primaryRail, 0.45f);
	}

	int ArenaGame::ActiveBreakdownCoreCount() const noexcept {
		int count = 0;
		for (const HarmonicCore& c : cores_) {
			if (c.active && c.IsBreakdownCore()) {
				++count;
			}
		}
		return count;
	}

	void ArenaGame::SpawnOrbAt(float x, float y, OrbTier tier) noexcept {
		const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
		SpawnOrb(x, y, 0.0f, offset, 0, tier);
	}

	int ArenaGame::ActiveOrbCount(OrbTier tier) const noexcept {
		int count = 0;
		for (const MelodicOrb& o : orbs_) {
			if (o.active && o.tier == tier) {
				++count;
			}
		}
		return count;
	}

	int ArenaGame::ActiveClearingRailEffectCount() const noexcept {
		int count = 0;
		for (const ClearingRailEffect& fx : clearingRails_) {
			if (fx.active) {
				++count;
			}
		}
		return count;
	}

	bool ArenaGame::HandleSpawnRailHotkey(VfxRenderer& vfx) noexcept {
		if (gameOver_ || playMode_ != ArenaPlayMode::FreeFlight || progression_.inBreakdown || unisonBreakActive_) {
			return false;
		}
		if (railLocked_) {
			railLocked_ = false;
			lockedRailIndex_ = -1;
			audio_.SetRailModulation(false, 0.0f);
		}
		railChainTargetSlot_ = -1;
		railChainCaptureTimer_ = 0.0f;
		railChainFromDash_ = false;
		railChainDashBeatSynced_ = false;
		for (BezierModRail& r : rails_) {
			r.active = false;
			r.playerLocked = false;
			r.completed = false;
		}

		const float scrollSpeed = ComputeScrollSpeed(bpm_);
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
		const int segmentCount = ((phraseCounter_ & 1u) == 0u) ? 2 : 3;
		const float safeMaxX = kArenaHalfW - 1.45f;
		const float gapY = kBezierChainGapY;
		const float travelSec = std::clamp(beatSec * 3.0f, 0.72f, 1.35f);
		const float speedT = std::clamp(1.0f / travelSec, 1.18f, 1.72f);
		const int cid = nextRailChainId_++;

		float prevExitX = std::clamp(playerX_, -safeMaxX, safeMaxX);
		float curY0 = std::clamp(playerY_ + 2.4f, -2.5f, kArenaHalfH - 1.2f);

		for (int s = 0; s < segmentCount; ++s) {
			const float dir = (s == 0) ? 1.0f : ((prevExitX >= 0.0f) ? -1.0f : 1.0f);
			const float segLen = (s == 0)
				? std::clamp(scrollSpeed * beatSec * 4.2f, 4.0f, 5.2f)
				: std::clamp(scrollSpeed * beatSec * 2.2f, 2.0f, 2.8f);
			const float x0 = (s == 0)
				? prevExitX
				: std::clamp(prevExitX + dir * 2.65f, -safeMaxX, safeMaxX);
			const float x3 = std::clamp(dir * 1.65f, -safeMaxX, safeMaxX);
			const float x1 = std::clamp(x0 + dir * 1.85f, -safeMaxX, safeMaxX);
			const float x2 = std::clamp(x3 - dir * 1.85f, -safeMaxX, safeMaxX);

			BezierModRail& r = rails_[static_cast<size_t>(s)];
			r.p0 = BezierPoint2D{ x0, curY0 };
			r.p1 = BezierPoint2D{ x1, curY0 + segLen * 0.34f };
			r.p2 = BezierPoint2D{ x2, curY0 + segLen * 0.68f };
			r.p3 = BezierPoint2D{ x3, curY0 + segLen };
			curY0 = r.p3.y + gapY;
			r.riderT = 0.0f;
			r.riderSpeedT = speedT;
			r.scoreTickAccum = 0.0f;
			r.sparkAccum = 0.0f;
			r.choiceGroupId = 0;
			r.chainId = cid;
			r.chainIndex = s;
			r.chainTotal = segmentCount;
			r.nextRailSlot = (s + 1 < segmentCount) ? (s + 1) : -1;
			r.playerLocked = false;
			r.completed = false;
			r.active = true;
			prevExitX = x3;
		}

		nextRailSpawnStep_ = freeFlightSteps_ + 176u;
		vfx.TriggerRailFlash(0xFF2838FFu, 0.85f);
		ShowBanner("RED RAIL!", 0xFF3448FFu, 1.2f);
		return true;
	}

	bool ArenaGame::HandleInstantSpecialChargeHotkey(VfxRenderer& vfx) noexcept {
		if (gameOver_ || playMode_ != ArenaPlayMode::FreeFlight || progression_.inBreakdown) {
			return false;
		}
		if (specialSystem_.IsActive()) {
			return false;
		}
		specialSystem_.InstantCharge();
		const uint32_t col = SpecialSystem::SpecialColor(activeGenre_);
		vfx.TriggerRailFlash(col, 0.75f);
		ShowBanner("SPECIAL READY!", col, 1.2f);
		return true;
	}

	void ArenaGame::HandleLockInHotkey(VfxRenderer& vfx) noexcept {
		if (progression_.inBreakdown || gameOver_) {
			return;
		}
		if (playMode_ != ArenaPlayMode::LockInBuild) {
			EnterEvolutionBridgeMode(vfx);
			return;
		}
		if (buildWallsResolved_ < activeBuildTargetWalls_) {
			const uint8_t nextStage = static_cast<uint8_t>(buildWallsResolved_);
			const music::BuildLaneStyle style = ((buildWallsResolved_ & 1) != 0)
				? music::BuildLaneStyle::Complex
				: music::BuildLaneStyle::Straight;
			audio_.CommitBuildGate(style, true);
			++buildWallsResolved_;
			buildWallsSpawned_ = std::max(buildWallsSpawned_, buildWallsResolved_);
			for (BuildGateWall& w : buildWalls_) {
				if (w.active && w.wallKind == BuildWallKind::FullDownbeat && !w.resolved) {
					w.resolved = true;
					w.passedCleanly = true;
					w.active = false;
					break;
				}
			}
			if (buildWallsResolved_ >= activeBuildTargetWalls_) {
				TriggerUnlockDrop(vfx);
			} else {
				NotifyBuildAudition(vfx, false, nextStage);
			}
		} else {
			TriggerUnlockDrop(vfx);
		}
	}

	void ArenaGame::SpawnBuildGateWallImmediate(int wallNumber,
												float y,
												int safeSlot,
												int complexSlot,
												int chordSlot,
												BuildGateLaneKind extraKind) noexcept {
		constexpr std::array<float, 3> kSlotX = { -3.70f, 0.0f, 3.70f };
		for (BuildGateWall& w : buildWalls_) {
			if (!w.active) {
				w.wallNumber = std::clamp(wallNumber, 1, activeBuildTargetWalls_);
				w.wallKind = BuildWallKind::FullDownbeat;
				w.spanMinX = -kArenaHalfW;
				w.spanMaxX = kArenaHalfW;
				w.subdivisionIndex = 0u;
				w.complexSideIsRight = (complexSlot > safeSlot);
				w.y = y;
				w.halfThickness = 0.36f;
				w.resolved = false;
				w.passedCleanly = false;
				w.passedLaneIndex = -1;
				w.laneCount = 0;
				w.lanes.fill(BuildWallLane{});
				w.laneMidiNotes.fill(0u);
				w.laneVelocities.fill(110u);
				w.lanePalmMute.fill(false);
				w.laneRoles.fill(music::GateGroupRole::QuarterAnchor);
				w.noteBeatOffset = 0.0f;

				auto addLane = [&](int slot, BuildGateLaneKind kind, float hw) {
					if (slot < 0 || slot > 2 || w.laneCount >= 3) {
						return;
					}
					for (int i = 0; i < w.laneCount; ++i) {
						if (w.lanes[static_cast<size_t>(i)].laneSlot == slot) {
							return;
						}
					}
					w.lanes[static_cast<size_t>(w.laneCount++)] = BuildWallLane{ kSlotX[static_cast<size_t>(slot)], hw, kind, slot, true };
				};

				addLane(safeSlot, BuildGateLaneKind::Safe, 1.38f);
				addLane(complexSlot, BuildGateLaneKind::Complex, 1.15f);
				if (chordSlot >= 0) {
					const float extraHw = (extraKind == BuildGateLaneKind::LeadFlourish) ? 1.18f : 1.12f;
					addLane(chordSlot, extraKind, extraHw);
				}
				w.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnLeadFlourishWallImmediate(int wallNumber, float y, int safeSlot, int complexSlot, int flourishSlot) noexcept {
		SpawnBuildGateWallImmediate(wallNumber, y, safeSlot, complexSlot, flourishSlot, BuildGateLaneKind::LeadFlourish);
	}

	void ArenaGame::SpawnPartialSubGateImmediate(int wallNumber,
												  float y,
												  bool isComplex,
												  bool rightSide,
												  uint8_t subdivisionIndex,
												  BuildWallKind overrideKind,
												  uint8_t clusterIndex,
												  uint8_t clusterTotal) noexcept {
		for (BuildGateWall& w : buildWalls_) {
			if (!w.active) {
				const float centerX = rightSide ? 3.25f : -3.25f;
				const float halfW = 1.85f;
				const BuildWallKind resolvedKind = (overrideKind != BuildWallKind::FullDownbeat)
					? overrideKind
					: (isComplex ? BuildWallKind::PartialComplexSub : BuildWallKind::PartialSimpleSub);
				const BuildGateLaneKind resolvedLaneKind = (resolvedKind == BuildWallKind::PartialLeadFlourishSub)
					? BuildGateLaneKind::LeadFlourish
					: ((resolvedKind == BuildWallKind::PartialComplexSub) ? BuildGateLaneKind::Complex : BuildGateLaneKind::Safe);
				w.wallNumber = std::clamp(wallNumber, 1, activeBuildTargetWalls_);
				w.wallKind = resolvedKind;
				w.spanMinX = centerX - halfW;
				w.spanMaxX = centerX + halfW;
				w.subdivisionIndex = subdivisionIndex;
				w.clusterIndex = clusterIndex;
				w.clusterTotal = (clusterTotal > 0u) ? clusterTotal : 1u;
				w.complexSideIsRight = (resolvedKind == BuildWallKind::PartialComplexSub || resolvedKind == BuildWallKind::PartialLeadFlourishSub) ? rightSide : !rightSide;
				w.y = y;
				w.halfThickness = (w.clusterTotal > 1u) ? 0.16f : 0.28f;
				w.resolved = false;
				w.passedCleanly = false;
				w.passedLaneIndex = -1;
				w.lanes.fill(BuildWallLane{});
				w.laneMidiNotes.fill(0u);
				w.laneVelocities.fill(110u);
				w.lanePalmMute.fill(false);
				w.laneRoles.fill(resolvedLaneKind == BuildGateLaneKind::LeadFlourish
					? music::GateGroupRole::LeadFlourish
					: (resolvedLaneKind == BuildGateLaneKind::Complex ? music::GateGroupRole::TripletGallop : music::GateGroupRole::QuarterAnchor));
				w.noteBeatOffset = 0.0f;
				w.laneCount = 1;
				w.lanes[0] = BuildWallLane{
					centerX,
					halfW,
					resolvedLaneKind,
					rightSide ? 2 : 0,
					true
				};
				w.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnReLockEvolutionRingAt(float x, float y) noexcept {
		relockRing_.radius = 1.05f;
		const float marginX = relockRing_.radius + 0.35f;
		relockRing_.x = std::clamp(x, -kArenaHalfW + marginX, kArenaHalfW - marginX);
		relockRing_.y = std::clamp(y, -kArenaHalfH + 1.5f, kArenaHalfH - 1.1f);
		relockRing_.vx = (relockRing_.x >= 0.0f) ? -1.55f : 1.55f;
		relockRing_.vy = -0.82f;
		relockRing_.pulse = 0.0f;
		relockRing_.age = 0.0f;
		relockRing_.lifetime = 6.5f;
		relockRing_.active = true;
	}

	void ArenaGame::SpawnSpecialCoreAt(float x, float y) noexcept {
		specialSystem_.SpawnSpecialCore(x, y);
	}

	void ArenaGame::GrantProgressionForTest(int progressPoints, float breakdownChargeBonus, VfxRenderer& vfx) noexcept {
		AdvanceProgression(progressPoints, breakdownChargeBonus, vfx);
	}

	void ArenaGame::Reset(VfxRenderer& vfx) noexcept {
		playerX_ = 0.0f;
		playerY_ = kLockInRailY;
		playerVx_ = 0.0f;
		playerVy_ = 0.0f;
		aimX_ = 0.0f;
		aimY_ = 1.0f;
		playerAngle_ = 0.0f;

		shields_ = kMaxShields;
		gameOver_ = false;
		invulnTimer_ = 0.6f;
		shootCooldown_ = 0.0f;
		dashCooldown_ = 0.0f;
		dashTimer_ = 0.0f;
		dashBeatSynced_ = false;
		afterimageAccum_ = 0.0f;

		combo_ = 0;
		comboDecayGrace_ = 0.0f;
		comboDecayTick_ = 0.0f;
		activeLayer_ = 0;
		lastSentLayer_ = 255u;

		progression_.Reset();
		powerUpState_.Reset();
		specialSystem_.Reset();
		UpdateDroneAudio(false, 0, 0.0f);
		droneUpdateAccum_ = 0.0f;
		railLocked_ = false;
		lockedRailIndex_ = -1;
		railAudioAccum_ = 0.0f;
		sentinelBeatClock_ = 0.0;
		audio_.SetRailModulation(false, 0.0f);

		breakdownRoundActive_ = false;
		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseNone;
		lastArrangementPhase_ = 0u;
		lastSigBreakActive_ = 0u;
		lastSongMode_ = 0u;
		breakdownFallbackBeats_ = 0.0;
		breakdownProgressDisplay_ = 0.0f;

		bannerText_.fill('\0');
		bannerTimer_ = 0.0f;

		damageFlash_ = 0.0f;
		beatDashFlash_ = 0.0f;
		beatDiamondFlash_ = 0.0f;
		onBeatCalloutTimer_ = 0.0f;
		shakeTimer_ = 0.0f;
		shakeMagnitude_ = 0.0f;
		hasStepBaseline_ = false;
		prevBeatPhase_ = 0.0f;
		beatStepPulsePending_ = false;
		fallbackStepAccum_ = 0.0;
		fallbackStepCounter_ = 0;
		orbWavePhase_ = 0;
		phraseCenterX_ = 0.0f;
		phraseDir_ = 1.0f;
		phraseCounter_ = 0;
		nextPhraseStep_ = 0;
		phrasesSincePowerUp_ = 0;
		phrasesSinceBarrier_ = 0;
		phrasesSinceSpecialCore_ = 0;
		nextChoiceGroupId_ = 1;
		nextSeqGroupId_ = 1;
		coreHitMelodyStep_ = 0;
		activeArpMotif_ = 0;
		powerUpPhraseCooldown_ = 0;

		playMode_ = ArenaPlayMode::LockInBuild;
		isEvolutionBridge_ = false;
		activeBuildTargetWalls_ = kLockInInitialWalls;
		evolutionCount_ = 0;
		buildWallsSpawned_ = 0;
		buildWallsResolved_ = 0;
		buildRhythmHits_ = 0;
		lastSubGateSide_ = -1;
		lastBuildLaneSlot_ = -1;
		switchBonusStreak_ = 0;
		nextBuildWallStep_ = 8ull;
		freeFlightSteps_ = 0u;
		nextRelockSpawnStep_ = 288u;
		nextRailSpawnStep_ = 176u;
		relockRingPendingAfterBreakdown_ = false;
		unisonBreakActive_ = false;
		hyperCalloutTimer_ = 0.0f;
		hyperCalloutX_ = 0.0f;
		hyperCalloutY_ = 0.0f;
		lastUnisonHitCounter_ = 0u;
		hasUnisonHitBaseline_ = false;
		unisonAttackToggle_ = 0u;
		unisonTopMuzzleFlash_ = 0.0f;
		nextRailChainId_ = 1;
		lastRailChainWasPerfect_ = false;
		railChainTargetSlot_ = -1;
		railChainCaptureTimer_ = 0.0f;
		railChainFromDash_ = false;
		railChainDashBeatSynced_ = false;

		ClearPhaseScopedEntities(true, true, true, vfx, false);
		powerUps_.fill(PowerUpPickup{});
		afterimages_.fill(DashAfterimage{});
		enemies_.Reset();

		vfx.Particles().Clear();
		vfx.Camera().SetShake(0.0f, 0.0f);
		vfx.SetStageAccentPalette(0u);
		vfx.SetPalette(DefaultPaletteForGenre(activeGenre_));
		vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
		lastUnlockLockedCustomRiff_ = false;
		const music::ChordProgression& lockProg = music::GetGenrePack(activeGenre_).Section(SongSectionForTrack(progression_.trackSection)).progression;
		riffBuilder_.BeginBuild(activeGenre_, activeKey_, lockProg, activeBuildTargetWalls_, false, rngState_ ^ static_cast<uint32_t>(evolutionCount_ + 1) * 131u);
		specialSystem_.SetMusicContext(activeKey_, lockProg);
		SyncAudioLayer();
		audio_.EnterLockInBuild(false);
	}

	float ArenaGame::NextRand01() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = x;
		return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	void ArenaGame::SyncAudioLayer() noexcept {
		activeLayer_ = ComboToIntensityLayer(combo_);
		if (activeLayer_ != lastSentLayer_) {
			lastSentLayer_ = activeLayer_;
			audio_.SetIntensityLayer(activeLayer_);
		}
	}

	void ArenaGame::AdvanceProgression(int progressPoints, float breakdownChargeBonus, VfxRenderer& vfx) noexcept {
		if (playMode_ == ArenaPlayMode::LockInBuild && !progression_.inBreakdown) {
			if (isEvolutionBridge_) {
				comboDecayGrace_ = std::max(comboDecayGrace_, kComboDecayGraceSec);
				progression_.TouchActivity();
			}
			return;
		}
		if (progression_.AdvanceMultiplierProgress(progressPoints, breakdownChargeBonus)) {
			vfx.TriggerRailFlash(0xFFE058FFu, 0.95f);
			vfx.TriggerWingFlashWave(0xFFE058FFu);
			ShowBanner("20X READY! SHATTER CORE", 0xFFE058FFu, 2.2f);
		}
	}

	void ArenaGame::DissolveInvalidBreakdownCores(VfxRenderer& vfx) noexcept {
		if (progression_.CanSpawnBreakdownCore()) {
			return;
		}
		bool dissolvedAny = false;
		for (HarmonicCore& c : cores_) {
			if (c.active && c.IsBreakdownCore()) {
				c.active = false;
				dissolvedAny = true;
				vfx.Particles().SpawnBurst(c.x, c.y, 44, 2.5f, 11.5f, 0.52f, 0xFF4858FFu, 2, 2.8f);
				vfx.Particles().SpawnBurst(c.x, c.y, 26, 2.0f, 9.0f, 0.42f, 0xFFE058FFu, 1, 3.0f);
				vfx.SpawnShockwave(c.x, c.y, 0xFF5868FFu);
			}
		}
		if (dissolvedAny && !gameOver_ && !progression_.inBreakdown) {
			ShowBanner("CORE DISSOLVED", 0xFF6858FFu, 1.1f);
		}
	}

	void ArenaGame::SpawnClearingRailEffect(const BezierModRail& rail, bool perfectChain, VfxRenderer& vfx) noexcept {
		ClearingRailEffect* slot = nullptr;
		for (ClearingRailEffect& fx : clearingRails_) {
			if (!fx.active) {
				slot = &fx;
				break;
			}
		}
		if (slot == nullptr) {
			slot = &clearingRails_[0];
		}

		slot->p0 = rail.p0;
		slot->p1 = rail.p1;
		slot->p2 = rail.p2;
		slot->p3 = rail.p3;
		slot->duration = 0.45f;
		slot->timer = 0.45f;
		slot->cascadeNextT = 0.14f;
		slot->perfectChain = perfectChain;
		slot->active = true;

		constexpr int kBurstNodes = 8;
		for (int i = 0; i < kBurstNodes; ++i) {
			const float t = static_cast<float>(i) / static_cast<float>(kBurstNodes - 1);
			const BezierPoint2D pt = EvalCubicBezier(rail.p0, rail.p1, rail.p2, rail.p3, t);
			const uint32_t col = ((i & 1) == 0) ? 0xFFD848FFu : 0xB8FFFFFFu;
			vfx.Particles().SpawnBurst(pt.x, pt.y, 12, 2.5f, 10.5f, 0.44f, col, 2, 2.8f);
		}
		vfx.SpawnShockwave(rail.p3.x, rail.p3.y, perfectChain ? 0xFFF4B0FFu : 0xFFD848FFu);
	}

	void ArenaGame::ShowBanner(const char* text, uint32_t color, float duration) noexcept {
		if (text == nullptr) {
			return;
		}
		std::snprintf(bannerText_.data(), bannerText_.size(), "%s", text);
		bannerColor_ = color;
		bannerDuration_ = std::max(0.25f, duration);
		bannerTimer_ = bannerDuration_;
	}

	int ArenaGame::AllocateChoiceGroup(bool isTypeB) noexcept {
		const int id = nextChoiceGroupId_++;
		if (nextChoiceGroupId_ > 1000000) {
			nextChoiceGroupId_ = 1;
		}
		for (ChoiceGroup& cg : choiceGroups_) {
			if (!cg.active) {
				cg = ChoiceGroup{ id, isTypeB, false, 0, true };
				return id;
			}
		}
		choiceGroups_[0] = ChoiceGroup{ id, isTypeB, false, 0, true };
		return id;
	}

	int ArenaGame::AllocateGateSequence(int steps) noexcept {
		const int id = nextSeqGroupId_++;
		if (nextSeqGroupId_ > 1000000) {
			nextSeqGroupId_ = 1;
		}
		for (ChordGateSequenceState& seq : gateSequences_) {
			if (!seq.active) {
				seq.Start(id, steps);
				return id;
			}
		}
		gateSequences_[0].Start(id, steps);
		return id;
	}

	void ArenaGame::MarkChoiceGroupGateTaken(int choiceGroupId) noexcept {
		if (choiceGroupId <= 0) {
			return;
		}
		for (ChoiceGroup& cg : choiceGroups_) {
			if (cg.active && cg.id == choiceGroupId) {
				cg.gateOrTunnelTaken = true;
				return;
			}
		}
	}

	void ArenaGame::MarkChoiceGroupOrbCollected(int choiceGroupId) noexcept {
		if (choiceGroupId <= 0) {
			return;
		}
		for (ChoiceGroup& cg : choiceGroups_) {
			if (cg.active && cg.id == choiceGroupId) {
				++cg.altOrbsCollected;
				return;
			}
		}
	}

	void ArenaGame::HandleGateCompleted(VfxRenderer& vfx, int choiceGroupId) noexcept {
		MarkChoiceGroupGateTaken(choiceGroupId);
		if (breakdownRoundActive_ || progression_.inBreakdown) {
			return;
		}
		if (progression_.OnGateCompleted()) {
			audio_.TriggerTrackEvolution(progression_.trackSection);
			vfx.SetStageAccentPalette(progression_.trackSection);
			vfx.TransitionToNextPalette();
			vfx.TriggerNextNormalWingMode();
			const ColorPalette cpal = vfx.CurrentColorPalette();
			vfx.SpawnShockwave(0.0f, 0.0f, cpal.primaryRail);
			vfx.SpawnShockwave(playerX_, playerY_, cpal.secondaryGlow);
			vfx.TriggerRailFlash(cpal.accentFlash, 1.0f);
			vfx.TriggerWingFlashWave(cpal.secondaryGlow);
			ShowBanner("TRACK EVOLVED", cpal.primaryRail, 2.0f);
		}
	}

	void ArenaGame::HandleGateOrTunnelMissed(int choiceGroupId) noexcept {
		if (progression_.inBreakdown) {
			return;
		}
		if (choiceGroupId > 0) {
			for (ChoiceGroup& cg : choiceGroups_) {
				if (cg.active && cg.id == choiceGroupId) {
					// Taking the other path in a Type A choice or riding >=2 orbs of a Type B arp stream preserves streak
					if (cg.gateOrTunnelTaken || (cg.isTypeB && cg.altOrbsCollected >= 2)) {
						cg.active = false;
						return;
					}
					cg.active = false;
					break;
				}
			}
		}
		progression_.OnGateMissed();
	}

	void ArenaGame::UpdateDroneAudio(bool insideAnyTunnel, int degree, float swellTarget) noexcept {
		if (!insideAnyTunnel) {
			if (droneActive_) {
				droneActive_ = false;
				droneSwell_ = 0.0f;
				audio_.SetDroneState(false, degree, 0.0f);
			}
			return;
		}

		const float clampedSwell = std::clamp(swellTarget, 0.0f, 1.0f);
		if (!droneActive_ || droneDegree_ != degree || droneUpdateAccum_ >= 0.06f) {
			droneActive_ = true;
			droneDegree_ = degree;
			droneSwell_ = clampedSwell;
			droneUpdateAccum_ = 0.0f;
			audio_.SetDroneState(true, degree, clampedSwell);
		}
	}

	void ArenaGame::StartBreakdownRound(VfxRenderer& vfx) noexcept {
		if (breakdownRoundActive_) {
			return;
		}
		breakdownRoundActive_ = true;
		playMode_ = ArenaPlayMode::FreeFlight;
		isEvolutionBridge_ = false;
		specialSystem_.Cancel(audio_);
		progression_.StartBreakdown();
		UpdateDroneAudio(false, chordDegree_, 0.0f);
		audio_.TriggerBreakdown();

		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseTension;
		breakdownFallbackBeats_ = 0.0;
		breakdownProgressDisplay_ = 0.0f;

		// Pause active track control entities and clear lingering build walls, rails, choice gates & combat hazards cleanly
		ClearPhaseScopedEntities(true, true, true, vfx, true);

		vfx.SetBreakdownState(audio::kBreakdownPhaseTension, 0.0f);
		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.SpawnShockwave(0.0f, 0.0f, cpal.primaryRail);
		vfx.TriggerRailFlash(cpal.primaryRail, 0.95f);
		vfx.TriggerWingFlashWave(cpal.secondaryGlow);
		shakeTimer_ = 0.30f;
		shakeMagnitude_ = 0.22f;
		ShowBanner("20X BREAKDOWN!", cpal.accentFlash, 2.0f);
	}

	void ArenaGame::FinishBreakdownRound(VfxRenderer& vfx) noexcept {
		if (!breakdownRoundActive_ && !progression_.inBreakdown) {
			return;
		}
		breakdownRoundActive_ = false;
		progression_.FinishBreakdown(250);
		combo_ = 0;
		comboDecayGrace_ = kComboDecayGraceSec;
		comboDecayTick_ = 0.0f;
		SyncAudioLayer();
		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseNone;
		lastArrangementPhase_ = 0u;
		lastSigBreakActive_ = 0u;
		lastSongMode_ = 1u;
		breakdownFallbackBeats_ = 0.0;
		breakdownProgressDisplay_ = 0.0f;

		ClearPhaseScopedEntities(true, true, true, vfx, true);

		playMode_ = ArenaPlayMode::FreeFlight;
		isEvolutionBridge_ = false;
		relockRingPendingAfterBreakdown_ = true;
		vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
		vfx.TriggerBreakdownExhale();
		ShowBanner("BREAKDOWN CLEAR", 0x48F8FFFFu, 2.0f);
	}

	bool ArenaGame::AwardOnBeatBonus(float beatPhase, int baseScore, float worldX, float worldY, VfxRenderer& vfx) noexcept {
		if (!IsOnBeatWindow(beatPhase)) {
			return false;
		}
		const int bonusScore = std::max(10, baseScore / 2);
		progression_.AddScore(bonusScore);
		AdvanceProgression(2, 10.0f, vfx);
		beatDiamondFlash_ = 1.0f;
		onBeatCalloutTimer_ = 0.85f;
		vfx.Particles().SpawnBurst(worldX, worldY, 24, 2.5f, 9.5f, 0.44f, 0xFFF4B0FFu, 2, 3.0f);
		return true;
	}

	void ArenaGame::ClearPhaseScopedEntities(bool clearBuildWalls,
											 bool clearCombatEntities,
											 bool clearUnisonHazards,
											 VfxRenderer& vfx,
											 bool spawnParticles) noexcept {
		if (clearBuildWalls) {
			for (BuildGateWall& w : buildWalls_) {
				if (w.active && spawnParticles) {
					const float burstX = (w.wallKind == BuildWallKind::FullDownbeat) ? 0.0f : 0.5f * (w.spanMinX + w.spanMaxX);
					vfx.Particles().SpawnBurst(burstX, w.y, 18, 2.0f, 8.5f, 0.36f, 0x38E8FFFFu, 1, 3.2f);
				}
				w.active = false;
			}
			relockRing_.active = false;
		}

		if (clearCombatEntities) {
			for (Projectile& p : projectiles_) {
				p.active = false;
			}
			for (MelodicOrb& o : orbs_) {
				if (o.active && spawnParticles) {
					vfx.Particles().SpawnBurst(o.x, o.y, 8, 1.5f, 5.5f, 0.30f, 0x28F4FFFFu, 1, 3.4f);
				}
				o.active = false;
			}
			for (RhythmGate& g : gates_) {
				if (g.active && spawnParticles) {
					vfx.Particles().SpawnBurst(g.centerX, g.y, 14, 1.5f, 6.5f, 0.36f, 0xFF48D4FFu, 1, 3.2f);
				}
				g.active = false;
			}
			for (ChoiceGroup& cg : choiceGroups_) {
				cg.active = false;
			}
			for (ChordGateSequenceState& seq : gateSequences_) {
				seq.active = false;
			}
			for (DroneTunnel& t : tunnels_) {
				if (t.active && spawnParticles) {
					vfx.Particles().SpawnBurst(t.centerX, 0.5f * (t.topY + t.bottomY), 16, 1.5f, 7.0f, 0.38f, 0x48F8FFFFu, 1, 3.2f);
				}
				t.active = false;
			}
			for (HazardShard& s : shards_) {
				if (s.active && spawnParticles) {
					vfx.Particles().SpawnBurst(s.x, s.y, 10, 1.5f, 6.5f, 0.35f, 0xFF4868FFu, 1, 3.2f);
				}
				s.active = false;
			}
			for (HarmonicCore& c : cores_) {
				if (c.active && spawnParticles) {
					vfx.Particles().SpawnBurst(c.x, c.y, 16, 2.0f, 8.0f, 0.42f, 0xFFE058FFu, 2, 2.8f);
				}
				c.active = false;
			}
			for (PulseMine& m : mines_) {
				if (m.active && spawnParticles) {
					vfx.Particles().SpawnBurst(m.x, m.y, 14, 1.5f, 7.0f, 0.35f, 0xFF9430FFu, 1, 3.2f);
				}
				m.active = false;
			}
			for (SweepingSentinel& sen : sentinels_) {
				if (sen.active && spawnParticles) {
					vfx.Particles().SpawnBurst(sen.x, sen.y, 14, 1.5f, 7.0f, 0.35f, 0xFF6438FFu, 1, 3.2f);
				}
				sen.active = false;
			}
			for (BezierModRail& r : rails_) {
				r.active = false;
				r.playerLocked = false;
			}
			for (ClearingRailEffect& fx : clearingRails_) {
				fx.active = false;
			}
			if (railLocked_) {
				railLocked_ = false;
				lockedRailIndex_ = -1;
				audio_.SetRailModulation(false, 0.0f);
			}
			railChainTargetSlot_ = -1;
			railChainCaptureTimer_ = 0.0f;
			railChainFromDash_ = false;
			railChainDashBeatSynced_ = false;
			for (PhaseSweepBarrier& b : barriers_) {
				if (b.active && spawnParticles) {
					vfx.Particles().SpawnBurst(0.0f, b.y, 16, 1.8f, 7.5f, 0.35f, 0x48F8FFFFu, 1, 3.0f);
				}
				b.active = false;
			}
			enemies_.Clear(vfx, spawnParticles);
		}

		if (clearUnisonHazards) {
			for (UnisonLaser& l : unisonLasers_) {
				l.active = false;
			}
			for (UnisonMissile& um : unisonMissiles_) {
				um.active = false;
			}
			enemies_.ClearProjectiles();
		}
	}

	void ArenaGame::ApplyEnemyEvents(const EnemyFrameEvents& ev, VfxRenderer& vfx, float beatPhase) noexcept {
		(void)beatPhase;
		if (ev.scoreAwarded > 0) {
			progression_.AddScore(ev.scoreAwarded);
		}
		if (ev.comboAwarded > 0) {
			AddCombo(ev.comboAwarded);
			specialSystem_.AddCharge(static_cast<float>(ev.comboAwarded) * 2.5f,
									 playMode_ == ArenaPlayMode::FreeFlight && !progression_.inBreakdown);
		}
		if (ev.progressPoints > 0 || ev.breakdownCharge > 0.0f) {
			AdvanceProgression(ev.progressPoints, ev.breakdownCharge, vfx);
		}
		for (int i = 0; i < ev.orbDropCount; ++i) {
			const BezierPoint2D& pt = ev.orbDrops[static_cast<size_t>(i)];
			const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
			SpawnOrb(pt.x, pt.y, 0.0f, offset, 0, OrbTier::Standard);
		}
		if (ev.triggerTurretKillAccent) {
			shakeTimer_ = std::max(shakeTimer_, 0.24f);
			shakeMagnitude_ = std::max(shakeMagnitude_, 0.22f);
			const music::MidiNote accentNote = music::DegreeToMidi(activeKey_, chordDegree_ + 4, 5);
			audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, accentNote, 108u, 2u, music::GridDivision::Sixteenth);
			audio_.TriggerQuantizedNote(music::kDrumChannel, music::kClap, 102u, 1u, music::GridDivision::Sixteenth);
		} else if (ev.triggerDroneKillTick) {
			audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 76u, 1u, music::GridDivision::Sixteenth);
		}
		if (ev.triggerGrazeTick) {
			audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 86u, 1u, music::GridDivision::Sixteenth);
		}
		if (ev.playerDamaged) {
			ApplyDamage(vfx);
		}
	}

	void ArenaGame::TriggerUnlockDrop(VfxRenderer& vfx) noexcept {
		const bool fromBridge = isEvolutionBridge_;
		playMode_ = ArenaPlayMode::FreeFlight;
		isEvolutionBridge_ = false;
		buildWallsResolved_ = activeBuildTargetWalls_;
		ClearPhaseScopedEntities(true, false, false, vfx, true);
		freeFlightSteps_ = 0u;
		nextRelockSpawnStep_ = 288u; // ~18 bars of Free-Flight before Re-Lock Evolution Ring spawns
		nextRailSpawnStep_ = 176u;
		relockRingPendingAfterBreakdown_ = false;
		const uint64_t curStep = hasStepBaseline_ ? lastGlobalStep_ : fallbackStepCounter_;
		nextPhraseStep_ = curStep + 8ull;

		progression_.AddScore(200);
		if (!fromBridge) {
			// Players always exit the initial Lock-In intro cleanly at 1x
			progression_.multiplierTier = 0;
			progression_.tierProgress = 0.0f;
			progression_.breakdownCharge = 0.0f;
			progression_.TouchActivity();
			combo_ = 0;
			comboDecayGrace_ = kComboDecayGraceSec;
			comboDecayTick_ = 0.0f;
			SyncAudioLayer();
		} else {
			// Exiting Evolution Bridge preserves existing multiplier/combo and pauses decay
			progression_.TouchActivity();
			comboDecayGrace_ = kComboDecayGraceSec;
		}

		const ColorPalette cpal = vfx.CurrentColorPalette();
		vfx.SpawnShockwave(playerX_, playerY_, cpal.accentFlash);
		vfx.SpawnShockwave(0.0f, 0.0f, cpal.primaryRail);
		vfx.Particles().SpawnBurst(playerX_, playerY_, 76, 3.0f, 14.5f, 0.72f, cpal.accentFlash, 2, 2.5f);
		vfx.TriggerRailFlash(cpal.accentFlash, 1.0f);
		vfx.TriggerWingFlashWave(cpal.primaryRail);
		shakeTimer_ = 0.34f;
		shakeMagnitude_ = 0.28f;
		if (riffBuilder_.HasCustomRiff()) {
			audio_.CommitRecordedRiff(riffBuilder_.RecordedRiff());
			lastUnlockLockedCustomRiff_ = true;
			ShowBanner("CUSTOM RIFF LOCKED!", 0xFFD850FFu, 2.0f);
		} else {
			lastUnlockLockedCustomRiff_ = false;
			ShowBanner("UNLOCK DROP!", cpal.accentFlash, 1.7f);
		}
	}

	void ArenaGame::SpawnBuildGateWallAuto(int wallNumber) noexcept {
		const RiffWallPlan plan = riffBuilder_.PlanWall(wallNumber);
		const float baseY = kSpawnY + 0.4f;
		SpawnBuildGateWallImmediate(wallNumber, baseY, plan.safeSlot, plan.complexSlot, plan.extraSlot, plan.extraKind);

		for (int i = static_cast<int>(buildWalls_.size()) - 1; i >= 0; --i) {
			BuildGateWall& dw = buildWalls_[static_cast<size_t>(i)];
			if (dw.active && dw.wallKind == BuildWallKind::FullDownbeat && dw.wallNumber == wallNumber && !dw.resolved) {
				for (int l = 0; l < dw.laneCount && l < 3; ++l) {
					const BuildGateLaneKind lk = dw.lanes[static_cast<size_t>(l)].kind;
					if (lk == BuildGateLaneKind::Safe) {
						dw.laneMidiNotes[static_cast<size_t>(l)] = plan.safeMidiNote;
						dw.laneVelocities[static_cast<size_t>(l)] = plan.safeVelocity;
						dw.lanePalmMute[static_cast<size_t>(l)] = plan.safePalmMute;
						dw.laneRoles[static_cast<size_t>(l)] = plan.safeRole;
					} else if (lk == BuildGateLaneKind::Complex) {
						dw.laneMidiNotes[static_cast<size_t>(l)] = plan.complexMidiNote;
						dw.laneVelocities[static_cast<size_t>(l)] = plan.complexVelocity;
						dw.lanePalmMute[static_cast<size_t>(l)] = plan.complexPalmMute;
						dw.laneRoles[static_cast<size_t>(l)] = plan.complexRole;
					} else {
						dw.laneMidiNotes[static_cast<size_t>(l)] = plan.extraMidiNote;
						dw.laneVelocities[static_cast<size_t>(l)] = plan.extraVelocity;
						dw.lanePalmMute[static_cast<size_t>(l)] = plan.extraPalmMute;
						dw.laneRoles[static_cast<size_t>(l)] = plan.extraRole;
					}
				}
				break;
			}
		}

		if (plan.subGateCount > 0) {
			const float scrollSpeed = ComputeScrollSpeed(bpm_);
			const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
			const float phraseStepsBeats = isEvolutionBridge_ ? 4.0f : 5.0f;
			const float phraseDistY = scrollSpeed * 0.92f * beatSec * phraseStepsBeats;

			for (int i = 0; i < plan.subGateCount; ++i) {
				const RiffSubGateSpec& sg = plan.subGates[static_cast<size_t>(i)];
				if (!sg.active) {
					continue;
				}
				const bool isComplex = (sg.kind == BuildWallKind::PartialComplexSub || sg.kind == BuildWallKind::PartialLeadFlourishSub);
				SpawnPartialSubGateImmediate(wallNumber,
											 baseY + phraseDistY * sg.offsetFrac,
											 isComplex,
											 sg.rightSide,
											 sg.subdivisionIndex,
											 sg.kind,
											 sg.clusterIndex,
											 sg.clusterTotal);
				for (int j = static_cast<int>(buildWalls_.size()) - 1; j >= 0; --j) {
					BuildGateWall& sw = buildWalls_[static_cast<size_t>(j)];
					if (sw.active && sw.wallKind != BuildWallKind::FullDownbeat && sw.wallNumber == wallNumber && sw.laneMidiNotes[0] == 0u) {
						sw.noteBeatOffset = sg.beatOffset;
						sw.laneMidiNotes[0] = sg.midiNote;
						sw.laneVelocities[0] = sg.velocity;
						sw.lanePalmMute[0] = sg.palmMute;
						sw.laneRoles[0] = sg.role;
						break;
					}
				}
			}
		}
	}

	void ArenaGame::SpawnUnisonSyncedAttack(VfxRenderer& vfx) noexcept {
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
		++unisonAttackToggle_;

		// Snap-detonate only if a telegraphing vertical beam pillar is nearly ready (never short-circuit a fresh 2-beat warning)
		for (UnisonLaser& l : unisonLasers_) {
			if (l.active && l.telegraphTimer > 0.0f && l.telegraphTimer <= beatSec * 0.45f) {
				l.telegraphTimer = 0.0f;
				l.activeTimer = 0.22f;
				for (int s = 0; s < 5; ++s) {
					const float sy = -3.8f + static_cast<float>(s) * 1.9f;
					vfx.Particles().SpawnBurst(l.x0, sy, 10, 2.5f, 9.5f, 0.28f, 0xFFE058FFu, 2, 2.8f);
				}
				vfx.TriggerRailFlash(0xFFFFFFFFu, 0.92f);
			}
		}

		unisonTopMuzzleFlash_ = 1.0f;
		shakeTimer_ = std::max(shakeTimer_, 0.16f);
		shakeMagnitude_ = std::max(shakeMagnitude_, 0.14f);

		// 1. Spawn beat-scaled vertical Accent Beam Pillars (full 2-beat warning, >=40% contiguous safe lane space)
		const float pillarTelegraphSec = std::clamp(beatSec * 2.0f, 0.72f, 1.25f);
		const int pillarCount = ComputeUnisonPillarCount(evolutionCount_);
		float firstPillarX = 0.0f;
		for (int p = 0; p < pillarCount; ++p) {
			for (UnisonLaser& l : unisonLasers_) {
				if (!l.active) {
					float colX = 0.0f;
					if (p == 0) {
						const float jitter = ((unisonAttackToggle_ & 1u) == 0u) ? 0.55f : -0.55f;
						colX = std::clamp(playerX_ + jitter, -kArenaHalfW + 1.25f, kArenaHalfW - 1.25f);
						firstPillarX = colX;
					} else {
						// Group second pillar on the same side as the first so >=43% contiguous safe lane remains open
						if (firstPillarX >= 0.0f) {
							colX = (firstPillarX + 2.35f <= kArenaHalfW - 1.15f)
								? (firstPillarX + 2.35f)
								: std::max(0.85f, firstPillarX - 2.35f);
						} else {
							colX = (firstPillarX - 2.35f >= -kArenaHalfW + 1.15f)
								? (firstPillarX - 2.35f)
								: std::min(-0.85f, firstPillarX + 2.35f);
						}
					}
					l.x0 = colX;
					l.x1 = colX;
					l.y0 = kArenaHalfH - 0.12f;
					l.y1 = -kArenaHalfH + 0.12f;
					l.telegraphDuration = pillarTelegraphSec;
					l.telegraphTimer = pillarTelegraphSec;
					l.activeTimer = 0.22f;
					l.fadeTimer = 0.16f;
					l.hitPlayer = false;
					l.grazed = false;
					l.active = true;
					vfx.TriggerRailFlash(0xFFE058FFu, 0.72f);
					break;
				}
			}
		}

		// 2. Spawn strictly vertical downward Staccato Barrage Missiles with a 1-beat top-rail lock-on reticle & fair speed
		const float missileTelegraphSec = std::clamp(beatSec, 0.35f, 0.60f);
		const int missileCount = ComputeUnisonMissileCount(evolutionCount_);
		const float baseSpan = kArenaHalfW - 1.10f;
		const float shift = ((unisonAttackToggle_ % 3u) == 0u)
			? -0.35f
			: (((unisonAttackToggle_ % 3u) == 1u) ? 0.35f : 0.0f);

		for (int m = 0; m < missileCount; ++m) {
			for (UnisonMissile& um : unisonMissiles_) {
				if (!um.active) {
					const float frac = (missileCount <= 1)
						? 0.5f
						: static_cast<float>(m) / static_cast<float>(missileCount - 1);
					const float mx = std::clamp((-baseSpan + frac * 2.0f * baseSpan) + shift, -kArenaHalfW + 0.85f, kArenaHalfW - 0.85f);
					um.x = mx;
					um.y = kArenaHalfH - 0.18f;
					um.vx = 0.0f;
					um.vy = -9.2f;
					um.angle = std::atan2(um.vy, um.vx) - (kPi * 0.5f);
					um.telegraphDuration = missileTelegraphSec;
					um.telegraphTimer = missileTelegraphSec;
					um.life = 3.2f;
					um.grazed = false;
					um.active = true;
					vfx.Particles().SpawnBurst(mx, kArenaHalfH - 0.18f, 10, 1.8f, 6.5f, 0.24f, 0xFFE058FFu, 1, 3.2f);
					break;
				}
			}
		}
	}

	void ArenaGame::DetonatePulseMine(PulseMine& mine, VfxRenderer& vfx) noexcept {
		const float mx = mine.x;
		const float my = mine.y;
		mine.active = false;

		vfx.Particles().SpawnBurst(mx, my, 68, 2.5f, 13.5f, 0.72f, 0xFF9430FFu, 2, 2.6f);
		vfx.Particles().SpawnBurst(mx, my, 36, 3.5f, 15.0f, 0.55f, 0xFFF2A8FFu, 2, 2.8f);
		vfx.SpawnShockwave(mx, my, 0xFF9430FFu);
		vfx.SpawnShockwave(mx, my, 0xFFE890FFu);
		vfx.TriggerRailFlash(0xFF9430FFu, 0.78f);

		audio_.TriggerQuantizedNote(music::kDrumChannel, music::kClap, 112u, 1u, music::GridDivision::Sixteenth);
		audio_.TriggerQuantizedNote(music::kDrumChannel, music::kCrash, 92u, 2u, music::GridDivision::Sixteenth);

		const int vaporized = DetonatePulseMineBlast(mx, my, shards_, [&](const HazardShard& s) noexcept {
			vfx.Particles().SpawnBurst(s.x, s.y, 26, 2.0f, 10.0f, 0.45f, 0xFF5838FFu, 2, 3.0f);
			AddCombo(1);
			progression_.AddScore(25);
		});
		const int vaporizedSentinels = DetonatePulseMineBlast(mx, my, sentinels_, [&](const SweepingSentinel& sen) noexcept {
			vfx.Particles().SpawnBurst(sen.x, sen.y, 30, 2.0f, 11.0f, 0.48f, 0xFF7038FFu, 2, 3.0f);
			AddCombo(2);
			progression_.AddScore(45);
		});
		EnemyFrameEvents mineEnemyEv{};
		const int vaporizedEnemies = enemies_.DetonateInRadius(mx, my, kPulseMineBlastRadius, vfx, mineEnemyEv);
		ApplyEnemyEvents(mineEnemyEv, vfx, 0.25f);

		const int totalVaporized = vaporized + vaporizedSentinels + vaporizedEnemies;
		AddCombo(3);
		progression_.AddScore(60);
		AdvanceProgression(3 + totalVaporized, 16.0f + static_cast<float>(totalVaporized) * 6.0f, vfx);
		if (totalVaporized >= 2) {
			ShowBanner("EMP BLAST!", 0xFF9430FFu, 1.3f);
		}
	}

	void ArenaGame::ShatterTarget(HarmonicCore& target, VfxRenderer& vfx, float beatPhase) noexcept {
		const TargetKind kind = target.kind;
		const float tx = target.x;
		const float ty = target.y;
		target.active = false;

		if (kind == TargetKind::BreakdownCore) {
			if (!progression_.CanSpawnBreakdownCore()) {
				return;
			}
			AddCombo(6);
			progression_.AddScore(150);
			AwardOnBeatBonus(beatPhase, 150, tx, ty, vfx);
			shakeTimer_ = 0.28f;
			shakeMagnitude_ = 0.25f;
			vfx.Particles().SpawnBurst(tx, ty, 84, 2.5f, 14.5f, 0.90f, 0x48FFFFFFu, 2, 2.5f);
			vfx.Particles().SpawnBurst(tx, ty, 56, 2.0f, 11.0f, 0.78f, 0xFFE058FFu, 2, 2.7f);
			vfx.SpawnShockwave(tx, ty, 0xFFE058FFu);
			vfx.TriggerRailFlash(0xFFE058FFu, 0.95f);
			vfx.TriggerWingFlashWave(0xFFE058FFu);
			StartBreakdownRound(vfx);
			return;
		}

		if (kind == TargetKind::UnisonBreakCore) {
			AddCombo(6);
			progression_.AddScore(140);
			AdvanceProgression(5, 28.0f, vfx);
			AwardOnBeatBonus(beatPhase, 140, tx, ty, vfx);
			shakeTimer_ = 0.32f;
			shakeMagnitude_ = 0.28f;
			vfx.Particles().SpawnBurst(tx, ty, 88, 2.8f, 15.0f, 0.88f, 0xFFB830FFu, 2, 2.4f);
			vfx.Particles().SpawnBurst(tx, ty, 52, 2.0f, 11.5f, 0.72f, 0xFF3A48FFu, 2, 2.7f);
			vfx.SpawnShockwave(tx, ty, 0xFFB830FFu);
			vfx.TriggerRailFlash(0xFFB830FFu, 0.95f);
			vfx.TriggerWingFlashWave(0xFF4858FFu);

			// Clear stray minor shards cleanly for the Unison Staccato showcase
			for (HazardShard& s : shards_) {
				if (s.active) {
					vfx.Particles().SpawnBurst(s.x, s.y, 16, 2.0f, 8.5f, 0.38f, 0xFFB830FFu, 1, 3.2f);
					s.active = false;
				}
			}
			audio_.TriggerUnisonBreak();
			ShowBanner("UNISON BREAK!", 0xFFB830FFu, 1.6f);
			return;
		}

		if (kind == TargetKind::ArpPrism) {
			AddCombo(5);
			progression_.AddScore(110);
			AwardOnBeatBonus(beatPhase, 110, tx, ty, vfx);
			shakeTimer_ = 0.22f;
			shakeMagnitude_ = 0.18f;
			vfx.Particles().SpawnBurst(tx, ty, 64, 2.5f, 12.5f, 0.80f, 0x28F4FFFFu, 2, 2.6f);
			vfx.Particles().SpawnBurst(tx, ty, 52, 2.0f, 10.5f, 0.72f, 0xC864FFFFu, 2, 2.8f);
			vfx.SpawnShockwave(tx, ty, 0xC864FFFFu);
			vfx.TriggerRailFlash(0xC864FFFFu, 0.90f);
			vfx.TriggerWingFlashWave(0xC864FFFFu);

			activeArpMotif_ = static_cast<uint8_t>((activeArpMotif_ + 1u) % music::kArpMotifCount);
			audio_.SetArpMotif(activeArpMotif_);
			audio_.TriggerSpotlightFill(audio::FillSpotlightType::GuitarLead);
			ShowBanner("LEAD FILL!", 0xC864FFFFu, 1.6f);
			AdvanceProgression(4, 24.0f, vfx);
			return;
		}

		if (kind == TargetKind::RiffFillNode) {
			AddCombo(6);
			progression_.AddScore(140);
			AwardOnBeatBonus(beatPhase, 140, tx, ty, vfx);
			shakeTimer_ = 0.30f;
			shakeMagnitude_ = 0.26f;
			vfx.Particles().SpawnBurst(tx, ty, 78, 2.5f, 14.0f, 0.86f, 0xFFD850FFu, 2, 2.5f);
			vfx.Particles().SpawnBurst(tx, ty, 44, 2.0f, 10.0f, 0.68f, 0xFF9430FFu, 2, 2.7f);
			vfx.SpawnShockwave(tx, ty, 0xFFD850FFu);
			vfx.TriggerRailFlash(0xFFD850FFu, 0.95f);
			vfx.TriggerWingFlashWave(0xFFD850FFu);

			audio_.TriggerSpotlightFill(audio::FillSpotlightType::Bass);
			for (int i = 0; i < 4; ++i) {
				const float fanVx = -1.8f + static_cast<float>(i) * 1.2f;
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(tx, ty, fanVx, offset, 0, OrbTier::Standard);
			}
			ShowBanner("BASS FILL!", 0xFFD850FFu, 1.6f);
			AdvanceProgression(5, 30.0f, vfx);
			return;
		}

		if (kind == TargetKind::HeavyJuggernaut) {
			AddCombo(7);
			progression_.AddScore(180);
			AwardOnBeatBonus(beatPhase, 180, tx, ty, vfx);
			shakeTimer_ = 0.38f;
			shakeMagnitude_ = 0.32f;
			vfx.Particles().SpawnBurst(tx, ty, 110, 2.8f, 16.0f, 0.92f, 0xFF3A48FFu, 2, 2.3f);
			vfx.Particles().SpawnBurst(tx, ty, 64, 2.0f, 12.0f, 0.78f, 0xFFE058FFu, 2, 2.5f);
			vfx.SpawnShockwave(tx, ty, 0xFF3A48FFu);
			vfx.SpawnShockwave(tx, ty, 0xFFE058FFu);
			vfx.TriggerRailFlash(0xFF4858FFu, 1.0f);
			vfx.TriggerWingFlashWave(0xFF4858FFu);

			audio_.TriggerSpotlightFill(audio::FillSpotlightType::Drum);
			for (int i = 0; i < 4; ++i) {
				const float fanVx = -2.1f + static_cast<float>(i) * 1.4f;
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(tx, ty, fanVx, offset, 0, OrbTier::Standard);
			}
			ShowBanner("DRUM FILL!", 0xFF4858FFu, 1.7f);
			AdvanceProgression(6, 34.0f, vfx);
			return;
		}

		// Standard HarmonicCore
		AddCombo(6);
		specialSystem_.AddCharge(8.0f, playMode_ == ArenaPlayMode::FreeFlight && !progression_.inBreakdown);
		progression_.AddScore(100);
		AwardOnBeatBonus(beatPhase, 100, tx, ty, vfx);
		shakeTimer_ = 0.28f;
		shakeMagnitude_ = 0.25f;
		vfx.Particles().SpawnBurst(tx, ty, 84, 2.5f, 14.5f, 0.90f, 0x48FFFFFFu, 2, 2.5f);
		vfx.Particles().SpawnBurst(tx, ty, 56, 2.0f, 11.0f, 0.78f, 0xFF66E0FFu, 2, 2.7f);
		vfx.SpawnShockwave(tx, ty, 0xFF58E8FFu);
		vfx.TriggerRailFlash(0xFF58E8FFu, 0.95f);
		vfx.TriggerWingFlashWave(0xFF58E8FFu);
		chordDegree_ = (chordDegree_ + 1) % 6;
		audio_.SetChordDegree(chordDegree_);
		audio_.TriggerQuantizedArpBurst(8, music::GridDivision::Sixteenth);
		AdvanceProgression(5, 28.0f, vfx);
	}

	void ArenaGame::AddCombo(int amount) noexcept {
		if (playMode_ == ArenaPlayMode::LockInBuild && !progression_.inBreakdown) {
			if (isEvolutionBridge_) {
				comboDecayGrace_ = std::max(comboDecayGrace_, kComboDecayGraceSec);
				progression_.TouchActivity();
			}
			return;
		}
		combo_ += amount;
		comboDecayGrace_ = kComboDecayGraceSec;
		comboDecayTick_ = 0.0f;
		progression_.TouchActivity();
		SyncAudioLayer();
	}

	void ArenaGame::ApplyDamage(VfxRenderer& vfx) noexcept {
		if (invulnTimer_ > 0.0f || dashTimer_ > 0.0f || gameOver_) {
			return;
		}

		--shields_;
		invulnTimer_ = 1.25f;
		damageFlash_ = 1.0f;
		shakeTimer_ = 0.36f;
		shakeMagnitude_ = 0.34f;
		vfx.TriggerRailFlash(0xFF2848FFu, 1.0f);

		if (shields_ <= 0) {
			shields_ = 0;
			gameOver_ = true;
			specialSystem_.Cancel(audio_);
			combo_ = 0;
			activeLayer_ = 0;
			lastSentLayer_ = 0;
			breakdownRoundActive_ = false;
			progression_.inBreakdown = false;
			progression_.multiplierTier = 0;
			progression_.tierProgress = 0.0f;
			progression_.breakdownCharge = 0.0f;
			progression_.TouchActivity();
			UpdateDroneAudio(false, chordDegree_, 0.0f);
			if (railLocked_) {
				railLocked_ = false;
				lockedRailIndex_ = -1;
				audio_.SetRailModulation(false, 0.0f);
			}
			vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
			shakeTimer_ = 0.65f;
			shakeMagnitude_ = 0.55f;
			vfx.Particles().SpawnBurst(playerX_, playerY_, 220, 2.5f, 15.0f, 1.15f, 0xFF3E6EFFu, 2, 2.2f);
			vfx.Particles().SpawnBurst(playerX_, playerY_, 120, 1.5f, 10.0f, 0.90f, 0xFFE080FFu, 2, 2.6f);
			audio_.TriggerFailPulse();
			ShowBanner("SHIELD DOWN", 0xFF2A48FFu, 2.4f);
			return;
		}

		progression_.OnShieldDamage();
		DissolveInvalidBreakdownCores(vfx);
		if (!progression_.inBreakdown) {
			combo_ = std::max(0, (combo_ / 2) - 4);
			SyncAudioLayer();
		}
		vfx.Particles().SpawnBurst(playerX_, playerY_, 65, 2.0f, 10.0f, 0.65f, 0xFF3A5EFFu, 2, 3.0f);
		ShowBanner("SHIELD DOWN", 0xFF3A5EFFu, 1.4f);

		const music::MidiNote thudNote = music::DegreeToMidi(activeKey_, chordDegree_, 2);
		audio_.TriggerQuantizedNote(audio::AudioEngine::kBassChannel, thudNote, 118u, 2u, music::GridDivision::Sixteenth);
	}

	void ArenaGame::Update(float dt,
						   const InputState& input,
						   const audio::AudioTelemetry& telemetry,
						   VfxRenderer& vfx) noexcept {
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
		const double effectiveBpm = (telemetry.bpm >= 40.0) ? telemetry.bpm : bpm_;
		const float baseScrollSpeed = ComputeScrollSpeed(effectiveBpm);
		unisonBreakActive_ = (telemetry.signatureBreakActive == 2u);
		if (hyperCalloutTimer_ > 0.0f) {
			hyperCalloutTimer_ = std::max(0.0f, hyperCalloutTimer_ - clampedDt);
			hyperCalloutY_ += 1.4f * clampedDt;
		}

		if (audio_.IsAudioReady()) {
			activeKey_ = music::Key{
				static_cast<music::PitchClass>(telemetry.activeKeyRoot % 12u),
				static_cast<music::ScaleType>(telemetry.activeKeyScale % 10u)
			};

			if (telemetry.signatureBreakActive == 2u && lastSigBreakActive_ != 2u) {
				const music::GenrePack& curPack = music::GetGenrePack(music::GenreFromIndex(telemetry.activeGenre));
				const music::SignatureBreak& sb = curPack.Break(telemetry.signatureBreakIndex);
				const ColorPalette cpal = vfx.CurrentColorPalette();
				vfx.TriggerRailFlash(cpal.accentFlash, 0.92f);
				vfx.TriggerWingFlashWave(cpal.primaryRail);
				ShowBanner(sb.unisonStaccato ? "UNISON BREAK" : sb.name, cpal.accentFlash, 1.6f);
			} else if (lastSongMode_ == static_cast<uint8_t>(music::SongMode::LockInBuild) &&
					   telemetry.songMode == static_cast<uint8_t>(music::SongMode::FreeFlightGroove)) {
				const ColorPalette cpal = vfx.CurrentColorPalette();
				vfx.TriggerRailFlash(cpal.accentFlash, 0.95f);
				vfx.TriggerWingFlashWave(cpal.accentFlash);
				ShowBanner("FREE FLIGHT", cpal.accentFlash, 1.6f);
			} else if (!progression_.inBreakdown &&
					   telemetry.signatureBreakActive == 0u &&
					   telemetry.songMode != static_cast<uint8_t>(music::SongMode::LockInBuild) &&
					   telemetry.arrangementPhase != lastArrangementPhase_ &&
					   bannerTimer_ <= 0.1f) {
				const music::ArrangementPhase ph = static_cast<music::ArrangementPhase>(telemetry.arrangementPhase % 4u);
				if (ph == music::ArrangementPhase::Hook || ph == music::ArrangementPhase::StripBack) {
					const ColorPalette cpal = vfx.CurrentColorPalette();
					ShowBanner(music::ArrangementPhaseName(ph),
							   (ph == music::ArrangementPhase::Hook) ? cpal.accentFlash : cpal.secondaryGlow,
							   1.25f);
				}
			}
			lastArrangementPhase_ = telemetry.arrangementPhase;
			lastSigBreakActive_ = telemetry.signatureBreakActive;
			lastSongMode_ = telemetry.songMode;
		}

		damageFlash_ = std::max(0.0f, damageFlash_ - clampedDt * 2.8f);
		beatDashFlash_ = std::max(0.0f, beatDashFlash_ - clampedDt * 3.2f);
		beatDiamondFlash_ = std::max(0.0f, beatDiamondFlash_ - clampedDt * 2.8f);
		unisonTopMuzzleFlash_ = std::max(0.0f, unisonTopMuzzleFlash_ - clampedDt * 4.5f);
		onBeatCalloutTimer_ = std::max(0.0f, onBeatCalloutTimer_ - clampedDt);
		bannerTimer_ = std::max(0.0f, bannerTimer_ - clampedDt);
		droneUpdateAccum_ += clampedDt;
		powerUpState_.Update(clampedDt);

		if (railChainCaptureTimer_ > 0.0f) {
			railChainCaptureTimer_ = std::max(0.0f, railChainCaptureTimer_ - clampedDt);
			if (railChainCaptureTimer_ <= 0.0f) {
				railChainTargetSlot_ = -1;
				railChainFromDash_ = false;
				railChainDashBeatSynced_ = false;
				if (!railLocked_) {
					audio_.SetRailModulation(false, 0.0f);
				}
			}
		}

		vfx.Particles().Update(clampedDt);

		if (gameOver_) {
			if (shakeTimer_ > 0.0f) {
				shakeTimer_ = std::max(0.0f, shakeTimer_ - clampedDt);
				const float shakeEnv = shakeMagnitude_ * (shakeTimer_ / 0.36f);
				vfx.Camera().SetShake((NextRand01() * 2.0f - 1.0f) * shakeEnv, (NextRand01() * 2.0f - 1.0f) * shakeEnv);
			} else {
				vfx.Camera().SetShake(0.0f, 0.0f);
			}
			if (input.restartPressed) {
				Reset(vfx);
			}
			return;
		}

		// Monitor sample-locked Unison Staccato Hit telemetry across both live and offline telemetry
		if (!hasUnisonHitBaseline_) {
			lastUnisonHitCounter_ = telemetry.unisonHitCounter;
			hasUnisonHitBaseline_ = true;
		} else if (telemetry.unisonHitCounter > lastUnisonHitCounter_) {
			const uint32_t delta = std::min<uint32_t>(telemetry.unisonHitCounter - lastUnisonHitCounter_, 2u);
			lastUnisonHitCounter_ = telemetry.unisonHitCounter;
			if (telemetry.signatureBreakActive == 2u && !progression_.inBreakdown) {
				for (uint32_t k = 0; k < delta; ++k) {
					SpawnUnisonSyncedAttack(vfx);
				}
			}
		}

		// Sync 20x Breakdown phase transitions & progress with AudioTelemetry (or BPM fallback)
		if (progression_.inBreakdown) {
			const music::GenrePack& bdPack = music::GetGenrePack(
				audio_.IsAudioReady() ? music::GenreFromIndex(telemetry.activeGenre) : activeGenre_);
			const double tensionBeats = static_cast<double>(bdPack.breakdownTensionBars) * 4.0;
			const double dropBeats = static_cast<double>(bdPack.breakdownDropBars) * 4.0;
			const double totalBeats = tensionBeats + dropBeats;

			breakdownFallbackBeats_ += effectiveBpm * (static_cast<double>(clampedDt) / 60.0);
			if (audio_.IsAudioReady()) {
				if (telemetry.breakdownPhase != audio::kBreakdownPhaseNone) {
					breakdownSeenInTelemetry_ = true;
				}
				if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension &&
					telemetry.breakdownPhase == audio::kBreakdownPhaseDrop) {
					vfx.TriggerBreakdownDropImpact();
					shakeTimer_ = 0.55f;
					shakeMagnitude_ = 0.48f;
					vfx.Particles().SpawnBurst(0.0f, 0.0f, 96, 3.0f, 15.0f, 0.85f, 0xFFE058FFu, 2, 2.3f);
					vfx.Particles().SpawnBurst(0.0f, 0.0f, 64, 2.5f, 12.5f, 0.78f, 0xFF34C8FFu, 2, 2.5f);
					ShowBanner("20X DROP!", 0xFFE058FFu, 1.8f);
				}
				if ((breakdownSeenInTelemetry_ && telemetry.breakdownPhase == audio::kBreakdownPhaseNone) ||
					(!breakdownSeenInTelemetry_ && breakdownFallbackBeats_ >= (totalBeats + 2.0))) {
					FinishBreakdownRound(vfx);
				} else if (telemetry.breakdownPhase != audio::kBreakdownPhaseNone) {
					lastBreakdownPhase_ = telemetry.breakdownPhase;
					breakdownProgressDisplay_ = std::clamp(telemetry.breakdownProgress, 0.0f, 1.0f);
				} else {
					breakdownProgressDisplay_ = static_cast<float>(std::clamp(breakdownFallbackBeats_ / std::max(1.0, tensionBeats), 0.0, 1.0));
				}
			} else {
				if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension && breakdownFallbackBeats_ >= tensionBeats) {
					lastBreakdownPhase_ = audio::kBreakdownPhaseDrop;
					breakdownProgressDisplay_ = 0.0f;
					vfx.TriggerBreakdownDropImpact();
					shakeTimer_ = 0.55f;
					shakeMagnitude_ = 0.48f;
					vfx.Particles().SpawnBurst(0.0f, 0.0f, 96, 3.0f, 15.0f, 0.85f, 0xFFE058FFu, 2, 2.3f);
					vfx.Particles().SpawnBurst(0.0f, 0.0f, 64, 2.5f, 12.5f, 0.78f, 0xFF34C8FFu, 2, 2.5f);
					ShowBanner("20X DROP!", 0xFFE058FFu, 1.8f);
				} else if (breakdownFallbackBeats_ >= totalBeats) {
					FinishBreakdownRound(vfx);
				} else if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) {
					breakdownProgressDisplay_ = static_cast<float>(std::clamp(breakdownFallbackBeats_ / std::max(1.0, tensionBeats), 0.0, 1.0));
				} else {
					breakdownProgressDisplay_ = static_cast<float>(std::clamp((breakdownFallbackBeats_ - tensionBeats) / std::max(1.0, dropBeats), 0.0, 1.0));
				}
			}
		} else {
			breakdownProgressDisplay_ = 0.0f;
		}

		const uint8_t visualBdPhase = progression_.inBreakdown ? lastBreakdownPhase_ : audio::kBreakdownPhaseNone;
		vfx.SetBreakdownState(visualBdPhase, progression_.inBreakdown ? breakdownProgressDisplay_ : 0.0f);

		if (shakeTimer_ > 0.0f) {
			shakeTimer_ = std::max(0.0f, shakeTimer_ - clampedDt);
			const float shakeEnv = shakeMagnitude_ * (shakeTimer_ / 0.36f);
			vfx.Camera().SetShake((NextRand01() * 2.0f - 1.0f) * shakeEnv, (NextRand01() * 2.0f - 1.0f) * shakeEnv);
		} else if (progression_.inBreakdown && lastBreakdownPhase_ == audio::kBreakdownPhaseTension) {
			const float tremor = 0.02f + 0.11f * breakdownProgressDisplay_ * breakdownProgressDisplay_;
			vfx.Camera().SetShake((NextRand01() * 2.0f - 1.0f) * tremor, (NextRand01() * 2.0f - 1.0f) * tremor);
		} else {
			vfx.Camera().SetShake(0.0f, 0.0f);
		}

		// 1. Timers & strict Free-Flight inactivity combo/multiplier decay
		invulnTimer_ = std::max(0.0f, invulnTimer_ - clampedDt);
		shootCooldown_ = std::max(0.0f, shootCooldown_ - clampedDt);
		dashCooldown_ = std::max(0.0f, dashCooldown_ - clampedDt);

		const bool decayAllowed = (playMode_ == ArenaPlayMode::FreeFlight) && !progression_.inBreakdown;
		progression_.UpdateInactivityDecay(clampedDt, decayAllowed);
		DissolveInvalidBreakdownCores(vfx);
		if (decayAllowed && combo_ > 0) {
			if (comboDecayGrace_ > 0.0f) {
				comboDecayGrace_ -= clampedDt;
			} else {
				comboDecayTick_ += clampedDt;
				if (comboDecayTick_ >= 0.75f) {
					comboDecayTick_ -= 0.75f;
					--combo_;
					SyncAudioLayer();
				}
			}
		}

		// 1B. Held Genre Special activation & update (Free-Flight only)
		const bool isFreeFlightNow = (playMode_ == ArenaPlayMode::FreeFlight) && !progression_.inBreakdown;
		{
			SpecialFrameEvents spEvents{};
			if (input.specialPressed && isFreeFlightNow) {
				const music::ChordProgression& activeProg = music::GetGenrePack(activeGenre_).Section(SongSectionForTrack(progression_.trackSection)).progression;
				specialSystem_.SetMusicContext(activeKey_, activeProg);
				specialSystem_.TryActivate(activeGenre_,
										   effectiveBpm,
										   telemetry.bar,
										   baseScrollSpeed,
										   isFreeFlightNow,
										   progression_.inBreakdown,
										   audio_,
										   vfx,
										   spEvents);
			}
			specialSystem_.Update(clampedDt,
								  baseScrollSpeed,
								  effectiveBpm,
								  playerX_,
								  playerY_,
								  isFreeFlightNow,
								  progression_.inBreakdown,
								  telemetry,
								  audio_,
								  vfx,
								  spEvents);
			if (spEvents.shouldClearEnemiesForSolo) {
				enemies_.Clear(vfx, true);
				enemies_.ClearProjectiles();
				for (HazardShard& s : shards_) {
					if (s.active) {
						vfx.Particles().SpawnBurst(s.x, s.y, 12, 2.0f, 7.5f, 0.34f, 0xFFD850FFu, 1, 3.0f);
						s.active = false;
					}
				}
			}
			if (spEvents.scoreAwarded > 0) {
				progression_.AddScore(spEvents.scoreAwarded);
			}
			if (spEvents.comboAwarded > 0) {
				AddCombo(spEvents.comboAwarded);
			}
			if (spEvents.progressPoints > 0 || spEvents.breakdownCharge > 0.0f) {
				AdvanceProgression(spEvents.progressPoints, spEvents.breakdownCharge, vfx);
			}
			if (spEvents.triggerSpecialActivatedBanner) {
				ShowBanner(SpecialSystem::SpecialName(activeGenre_), SpecialSystem::SpecialColor(activeGenre_), 1.8f);
			} else if (spEvents.orchestralShockwaveFired) {
				ShowBanner("CADENZA WAVE!", 0xFFD850FFu, 1.15f);
			} else if (spEvents.triggerSpecialEndedBanner) {
				ShowBanner("SPECIAL CLEAR", SpecialSystem::SpecialColor(specialSystem_.ActiveGenre()), 1.25f);
			}
		}

		// Process active Special Shockwaves (Orchestral Shockwave & Riddim Sub-Shockwave) against shards & enemy bolts
		for (const SpecialShockwave& sw : specialSystem_.Shockwaves()) {
			if (!sw.active) {
				continue;
			}
			const float rSq = sw.radius * sw.radius;
			if (sw.clearShards) {
				for (HazardShard& s : shards_) {
					if (!s.active) {
						continue;
					}
					if (DistSq(sw.x, sw.y, s.x, s.y) <= rSq) {
						s.active = false;
						AddCombo(1);
						progression_.AddScore(25);
						vfx.Particles().SpawnBurst(s.x, s.y, 24, 2.2f, 9.5f, 0.42f, sw.color, 2, 3.0f);
					}
				}
			}
			if (sw.clearEnemyBolts) {
				const int clearedBolts = enemies_.ClearBoltsInRadius(sw.x, sw.y, sw.radius, vfx);
				if (clearedBolts > 0) {
					progression_.AddScore(clearedBolts * 15);
				}
			}
		}

		const float scrollSpeed = baseScrollSpeed * specialSystem_.ScrollSpeedMultiplier();

		// 2. Player movement, Lock-In Rail, Beat-Dash, Chained Bezier Rail Lock-On, and Aiming
		const bool lockInMode = (playMode_ == ArenaPlayMode::LockInBuild) && !progression_.inBreakdown;
		if (lockInMode) {
			aimX_ = 0.0f;
			aimY_ = 1.0f;
			playerAngle_ = 0.0f;
		} else {
			aimX_ = input.aimX;
			aimY_ = input.aimY;
			playerAngle_ = std::atan2(aimY_, aimX_) - (kPi * 0.5f);
		}

		const bool onBeat = IsOnBeatWindow(telemetry.beatPhase);
		const float prevPlayerX = playerX_;
		const float prevPlayerY = playerY_;

		// Helper for snapping onto a rail segment cleanly (initial lock-on, dash chain, or magnetic exit capture)
		auto engageRailSegment = [&](int railIdx, bool isChainJump, bool perfectBeat, float filterPeakBoost) {
			BezierModRail& nextR = rails_[static_cast<size_t>(railIdx)];
			railLocked_ = true;
			lockedRailIndex_ = railIdx;
			railChainTargetSlot_ = -1;
			railChainCaptureTimer_ = 0.0f;
			railChainFromDash_ = false;
			railChainDashBeatSynced_ = false;
			nextR.playerLocked = true;
			nextR.riderT = 0.02f;
			nextR.scoreTickAccum = 0.0f;
			nextR.sparkAccum = 0.0f;
			railAudioAccum_ = 0.0f;
			dashTimer_ = 0.0f;
			playerVx_ = 0.0f;
			playerVy_ = 0.0f;

			const BezierPoint2D dest = EvalCubicBezier(nextR.p0, nextR.p1, nextR.p2, nextR.p3, nextR.riderT);
			if (isChainJump) {
				SpawnAfterimage(playerX_, playerY_, playerAngle_, true);
				SpawnAfterimage(0.5f * (playerX_ + dest.x), 0.5f * (playerY_ + dest.y), playerAngle_, true);
			}
			playerX_ = std::clamp(dest.x, -kArenaHalfW + kPlayerMarginX, kArenaHalfW - kPlayerMarginX);
			playerY_ = std::clamp(dest.y, -kArenaHalfH + kPlayerMarginY, kArenaHalfH - kPlayerMarginY);

			const float chainProg = std::clamp(
				ComputeRailChainProgress(nextR.chainIndex, nextR.chainTotal, nextR.riderT) + filterPeakBoost,
				0.0f,
				1.0f);
			audio_.SetRailModulation(true, chainProg);

			if (isChainJump) {
				lastRailChainWasPerfect_ = perfectBeat;
				dashCooldown_ = 0.24f;
				beatDashFlash_ = perfectBeat ? 1.0f : 0.72f;
				audio_.TriggerDashWhoosh(perfectBeat);

				const int chainScore = perfectBeat ? 165 : 110;
				AddCombo(perfectBeat ? 6 : 4);
				progression_.AddScore(chainScore);
				AdvanceProgression(perfectBeat ? 4 : 3, perfectBeat ? 26.0f : 18.0f, vfx);
				if (perfectBeat) {
					AwardOnBeatBonus(telemetry.beatPhase, 110, playerX_, playerY_, vfx);
					vfx.SpawnShockwave(playerX_, playerY_, 0xFFF4B0FFu);
					vfx.Particles().SpawnBurst(playerX_, playerY_, 54, 3.2f, 13.5f, 0.56f, 0xFFF4B0FFu, 2, 2.6f);
					vfx.TriggerRailFlash(0xFFF4B0FFu, 1.0f);
					ShowBanner("PERFECT CHAIN!", 0xFFF4B0FFu, 1.4f);
				} else {
					vfx.SpawnShockwave(playerX_, playerY_, 0xFFD850FFu);
					vfx.Particles().SpawnBurst(playerX_, playerY_, 36, 2.8f, 11.0f, 0.45f, 0xFFD850FFu, 2, 2.8f);
					vfx.TriggerRailFlash(0xFFD850FFu, 0.85f);
					std::array<char, 24> chainBuf{};
					std::snprintf(chainBuf.data(), chainBuf.size(), "RAIL CHAIN X%d!", nextR.chainIndex + 1);
					ShowBanner(chainBuf.data(), 0xFFD850FFu, 1.3f);
				}
			} else {
				vfx.Particles().SpawnBurst(dest.x, dest.y, 28, 2.0f, 8.5f, 0.42f, 0x38F4FFFFu, 2, 3.2f);
				vfx.TriggerRailFlash(0x38F4FFFFu, 0.72f);
				ShowBanner(nextR.chainTotal > 1 ? "CHAIN RAIL!" : "RAIL LOCK!", 0x38F4FFFFu, 1.1f);
			}
		};

		if (input.dashPressed && dashCooldown_ <= 0.0f && dashTimer_ <= 0.0f) {
			if (railLocked_) {
				// No mid-rail Dash Eject! Dash ONLY launches from exit zone (t >= 0.72) across open space toward next segment.
				if (lockedRailIndex_ >= 0 && lockedRailIndex_ < static_cast<int>(rails_.size())) {
					BezierModRail& lr = rails_[static_cast<size_t>(lockedRailIndex_)];
					if (lr.riderT >= kBezierChainLaunchMinT &&
						lr.nextRailSlot >= 0 &&
						lr.nextRailSlot < static_cast<int>(rails_.size())) {
						BezierModRail& nextR = rails_[static_cast<size_t>(lr.nextRailSlot)];
						if (nextR.active && !nextR.completed) {
							Vec2f dashAim = NormalizeVec2(input.moveX, input.moveY);
							if (dashAim.x == 0.0f && dashAim.y == 0.0f) {
								dashAim = NormalizeVec2(aimX_, aimY_);
							}
							if (dashAim.x == 0.0f && dashAim.y == 0.0f) {
								dashAim = Vec2f{ 0.0f, 1.0f };
							}

							SpawnClearingRailEffect(lr, onBeat, vfx);
							const int nextSlot = lr.nextRailSlot;
							lr.playerLocked = false;
							lr.completed = true;
							lr.active = false;

							railLocked_ = false;
							lockedRailIndex_ = -1;
							dashDirX_ = dashAim.x;
							dashDirY_ = dashAim.y;
							dashBeatSynced_ = onBeat;
							dashTimer_ = onBeat ? 0.24f : 0.20f;
							dashCooldown_ = 0.35f;
							afterimageAccum_ = 0.0f;
							railChainTargetSlot_ = nextSlot;
							railChainCaptureTimer_ = 0.58f;
							railChainFromDash_ = true;
							railChainDashBeatSynced_ = onBeat;
							SpawnAfterimage(playerX_, playerY_, playerAngle_, onBeat);
							audio_.SetRailModulation(false, ComputeRailChainProgress(lr.chainIndex, lr.chainTotal, lr.riderT));
							audio_.TriggerDashWhoosh(onBeat);
							vfx.Particles().SpawnDirectional(playerX_, playerY_, -dashAim.x, -dashAim.y, 0.50f, 20, 2.5f, 8.5f, 0.36f, onBeat ? 0xFFF4B0FFu : 0xFFD850FFu, 1, 3.4f);
						}
					}
				}
			} else if (railChainCaptureTimer_ > 0.0f &&
					   railChainTargetSlot_ >= 0 &&
					   railChainTargetSlot_ < static_cast<int>(rails_.size()) &&
					   rails_[static_cast<size_t>(railChainTargetSlot_)].active &&
					   !rails_[static_cast<size_t>(railChainTargetSlot_)].completed) {
				// Late-dash chain only captures when aimed into next segment's entry cone
				const BezierModRail& nextR = rails_[static_cast<size_t>(railChainTargetSlot_)];
				const BezierPoint2D nextEntry = EvalCubicBezier(nextR.p0, nextR.p1, nextR.p2, nextR.p3, 0.0f);
				Vec2f dashAim = NormalizeVec2(input.moveX, input.moveY);
				if (dashAim.x == 0.0f && dashAim.y == 0.0f) {
					dashAim = NormalizeVec2(aimX_, aimY_);
				}
				if (CanMagneticChainCapture(BezierPoint2D{ playerX_, playerY_ },
											BezierPoint2D{ dashAim.x, dashAim.y },
											nextEntry,
											kBezierChainCaptureRadius * 1.45f,
											kBezierChainCaptureConeDot)) {
					engageRailSegment(railChainTargetSlot_, true, onBeat, onBeat ? 0.14f : 0.0f);
				} else {
					dashDirX_ = (dashAim.x != 0.0f || dashAim.y != 0.0f) ? dashAim.x : 0.0f;
					dashDirY_ = (dashAim.x != 0.0f || dashAim.y != 0.0f) ? dashAim.y : 1.0f;
					dashBeatSynced_ = onBeat;
					dashTimer_ = onBeat ? 0.22f : 0.18f;
					dashCooldown_ = kDashCooldownSec;
					audio_.TriggerDashWhoosh(onBeat);
				}
			} else {
				if (lockInMode) {
					float dirX = input.moveX;
					if (std::abs(dirX) < 0.05f) {
						dirX = (input.aimX >= 0.0f) ? 1.0f : -1.0f;
					}
					dashDirX_ = (dirX >= 0.0f) ? 1.0f : -1.0f;
					dashDirY_ = 0.0f;
				} else {
					const Vec2f moveDir = NormalizeVec2(input.moveX, input.moveY);
					if (moveDir.x != 0.0f || moveDir.y != 0.0f) {
						dashDirX_ = moveDir.x;
						dashDirY_ = moveDir.y;
					} else {
						dashDirX_ = aimX_;
						dashDirY_ = aimY_;
					}
				}

				dashBeatSynced_ = onBeat;
				dashTimer_ = dashBeatSynced_ ? 0.22f : 0.18f;
				dashCooldown_ = kDashCooldownSec;
				afterimageAccum_ = 0.0f;
				for (HarmonicCore& c : cores_) {
					c.dashRammed = false;
				}
				SpawnAfterimage(playerX_, playerY_, playerAngle_, dashBeatSynced_);
				audio_.TriggerDashWhoosh(dashBeatSynced_);
				if (specialSystem_.TriggersSubShockwave()) {
					specialSystem_.EmitSubShockwave(playerX_, playerY_, vfx);
				}

				if (dashBeatSynced_) {
					beatDashFlash_ = 0.85f;
					vfx.TriggerRailFlash(0xA0F8FFFFu, 0.75f);
					vfx.Particles().SpawnBurst(playerX_, playerY_, 36, 3.0f, 11.0f, 0.48f, 0x80FFFFFFu, 2, 3.4f);
					const music::MidiNote dashNote = music::DegreeToMidi(activeKey_, chordDegree_ + 4, 4);
					audio_.TriggerQuantizedNote(audio::AudioEngine::kPadChannel, dashNote, 84u, 2u, music::GridDivision::Sixteenth);
				} else {
					vfx.Particles().SpawnDirectional(playerX_, playerY_, -dashDirX_, -dashDirY_, 0.55f, 16, 2.5f, 7.5f, 0.35f, 0x42D8FFFFu, 1, 3.8f);
				}
			}
		}

		if (!railLocked_) {
			if (dashTimer_ > 0.0f) {
				dashTimer_ = std::max(0.0f, dashTimer_ - clampedDt);
				const float dashSpeed = dashBeatSynced_ ? 30.0f : 23.5f;
				playerVx_ = dashDirX_ * dashSpeed;
				playerVy_ = lockInMode ? 0.0f : (dashDirY_ * dashSpeed);

				afterimageAccum_ += clampedDt;
				if (afterimageAccum_ >= 0.032f) {
					afterimageAccum_ -= 0.032f;
					SpawnAfterimage(playerX_, playerY_, playerAngle_, dashBeatSynced_);
				}
			} else {
				constexpr float kAccel = 60.0f;
				constexpr float kDamping = 7.4f;
				playerVx_ += input.moveX * kAccel * clampedDt;
				if (!lockInMode) {
					playerVy_ += input.moveY * kAccel * clampedDt;
				} else {
					playerVy_ = 0.0f;
				}
				const float damp = std::exp(-kDamping * clampedDt);
				playerVx_ *= damp;
				playerVy_ *= damp;
			}

			playerX_ = std::clamp(playerX_ + playerVx_ * clampedDt, -kArenaHalfW + kPlayerMarginX, kArenaHalfW - kPlayerMarginX);
			if (lockInMode) {
				const float pull = std::min(1.0f, clampedDt * 18.0f);
				playerY_ += (kLockInRailY - playerY_) * pull;
			} else {
				playerY_ = std::clamp(playerY_ + playerVy_ * clampedDt, -kArenaHalfH + kPlayerMarginY, kArenaHalfH - kPlayerMarginY);
			}
		}

		// 2A. Update Lock-In Build Gate Walls, Partial Sub-Gates & Re-Lock Evolution Ring
		if (lockInMode) {
			for (BuildGateWall& w : buildWalls_) {
				if (!w.active) {
					continue;
				}
				const float prevWallY = w.y;
				w.y -= scrollSpeed * 0.92f * clampedDt;

				if (!w.resolved) {
					const bool crossed = (prevWallY >= playerY_ && w.y < playerY_) ||
										 (std::abs(w.y - playerY_) <= (w.halfThickness + kPlayerHitRadius * 0.65f));
					if (crossed) {
						w.resolved = true;
						int hitLaneIdx = -1;

						if (w.wallKind != BuildWallKind::FullDownbeat) {
							const PartialGateEvalResult pEval = EvaluatePartialSubGateCrossing(
								playerX_, kPlayerHitRadius, w.spanMinX, w.spanMaxX, w.lanes, w.laneCount, hitLaneIdx);
							w.passedCleanly = true;
							w.passedLaneIndex = hitLaneIdx;
							if (pEval == PartialGateEvalResult::PassedSubGate && hitLaneIdx >= 0) {
								const bool isFlourishSub = (w.wallKind == BuildWallKind::PartialLeadFlourishSub);
								const bool isComplexSub = (w.wallKind == BuildWallKind::PartialComplexSub);
								const music::BuildLaneStyle style = isFlourishSub
									? music::BuildLaneStyle::LeadFlourish
									: (isComplexSub ? music::BuildLaneStyle::Complex : music::BuildLaneStyle::Straight);
								const BuildGateLaneKind recKind = isFlourishSub
									? BuildGateLaneKind::LeadFlourish
									: (isComplexSub ? BuildGateLaneKind::Complex : BuildGateLaneKind::Safe);
								const uint8_t noteMidi = w.laneMidiNotes[0];
								const music::GateGroupRole noteRole = w.laneRoles[0];
								const bool notePalm = w.lanePalmMute[0];
								const uint8_t noteVel = w.laneVelocities[0];
								if (noteMidi > 0u) {
									riffBuilder_.RecordGateNote(w.wallNumber, w.noteBeatOffset, noteMidi, recKind, notePalm, onBeat);
									audio_.TriggerBuildNote(noteMidi, noteRole, notePalm, noteVel);
								} else {
									riffBuilder_.RecordGateChoice(w.wallNumber, w.subdivisionIndex, recKind, onBeat);
									audio_.TriggerBuildRhythmHit(style, w.subdivisionIndex);
								}
								++buildRhythmHits_;

								const int sideBit = (isComplexSub || isFlourishSub) ? 1 : 0;
								const bool hybridSwitch = (lastSubGateSide_ >= 0 && lastSubGateSide_ != sideBit);
								lastSubGateSide_ = sideBit;

								const int subPts = (isFlourishSub ? 105 : (isComplexSub ? 45 : 35)) + (hybridSwitch ? 45 : 0);
								AddCombo(isFlourishSub ? 4 : (hybridSwitch ? 3 : 2));
								progression_.AddScore(subPts);
								AdvanceProgression(isFlourishSub ? 3 : (hybridSwitch ? 2 : 1), isFlourishSub ? 12.0f : 5.0f, vfx);
								const uint32_t spCol = isFlourishSub ? 0xFFD048FFu : (isComplexSub ? 0xFFD850FFu : 0x38E8FFFFu);
								vfx.Particles().SpawnBurst(playerX_, playerY_, (isFlourishSub || hybridSwitch) ? 38 : 22, 2.2f, 10.5f, 0.42f, spCol, 2, 2.8f);
								if (isFlourishSub) {
									vfx.TriggerRailFlash(0xD060FFFFu, 0.88f);
									ShowBanner("LEAD FLOURISH!", 0xFFD048FFu, 1.35f);
								} else if (hybridSwitch) {
									vfx.TriggerRailFlash(0xFFF4B0FFu, 0.72f);
									ShowBanner("HYBRID RHYTHM!", 0xFFF4B0FFu, 1.15f);
								}
							}
							continue;
						}

						const BuildWallEvalResult eval = EvaluateBuildWallCrossing(
							playerX_, kPlayerHitRadius, w.lanes, w.laneCount, hitLaneIdx);

						if (eval == BuildWallEvalResult::PassedLane && hitLaneIdx >= 0) {
							w.passedCleanly = true;
							w.passedLaneIndex = hitLaneIdx;
							const BuildWallLane& lane = w.lanes[static_cast<size_t>(hitLaneIdx)];
							const bool laneSwitched = (lastBuildLaneSlot_ >= 0 && lane.laneSlot != lastBuildLaneSlot_);
							if (laneSwitched) {
								switchBonusStreak_ = std::min(3, switchBonusStreak_ + 1);
							} else {
								switchBonusStreak_ = 0;
							}
							lastBuildLaneSlot_ = lane.laneSlot;
							lastSubGateSide_ = (lane.kind == BuildGateLaneKind::Complex || lane.kind == BuildGateLaneKind::LeadFlourish) ? 1 : 0;
							const uint8_t laneMidi = w.laneMidiNotes[static_cast<size_t>(hitLaneIdx)];
							const music::GateGroupRole laneRole = w.laneRoles[static_cast<size_t>(hitLaneIdx)];
							const bool lanePalm = w.lanePalmMute[static_cast<size_t>(hitLaneIdx)];
							const uint8_t laneVel = w.laneVelocities[static_cast<size_t>(hitLaneIdx)];
							if (laneMidi > 0u) {
								riffBuilder_.RecordGateNote(w.wallNumber, 0.0f, laneMidi, lane.kind, lanePalm, onBeat);
							} else {
								riffBuilder_.RecordGateChoice(w.wallNumber, 0u, lane.kind, onBeat);
							}

							music::BuildLaneStyle style = music::BuildLaneStyle::Straight;
							int baseScore = 50;
							int progPts = 2;
							uint32_t laneCol = 0x38E8FFFFu;
							const char* laneBanner = "SAFE LOCK";
							if (lane.kind == BuildGateLaneKind::Complex) {
								style = music::BuildLaneStyle::Complex;
								baseScore = 90;
								progPts = 3;
								laneCol = 0xFFD850FFu;
								laneBanner = "COMPLEX LOCK!";
							} else if (lane.kind == BuildGateLaneKind::ChordShift) {
								style = music::BuildLaneStyle::ChordShift;
								baseScore = 75;
								progPts = 3;
								laneCol = 0xB858FFFFu;
								laneBanner = "CHORD SHIFT!";
							} else if (lane.kind == BuildGateLaneKind::LeadFlourish) {
								style = music::BuildLaneStyle::LeadFlourish;
								baseScore = 125;
								progPts = 4;
								laneCol = 0xFFD048FFu;
								laneBanner = "LEAD FLOURISH!";
							}

							const int totalBase = baseScore * (1 + switchBonusStreak_);
							AddCombo(2 + switchBonusStreak_);
							progression_.AddScore(totalBase);
							AdvanceProgression(progPts, 10.0f, vfx);
							AwardOnBeatBonus(telemetry.beatPhase, totalBase, playerX_, playerY_, vfx);
							if (laneMidi > 0u) {
								audio_.TriggerBuildNote(laneMidi, laneRole, lanePalm, laneVel);
							} else {
								audio_.TriggerBuildRhythmHit(style, 0u);
							}
							audio_.CommitBuildGate(style, laneSwitched);

							vfx.Particles().SpawnBurst(lane.centerX, playerY_, 38, 2.5f, 11.0f, 0.50f, laneCol, 2, 2.8f);
							vfx.TriggerRailFlash(laneCol, 0.85f);
							if (laneSwitched) {
								std::array<char, 28> swBuf{};
								std::snprintf(swBuf.data(), swBuf.size(), "SWITCH BONUS X%d!", 1 + switchBonusStreak_);
								ShowBanner(swBuf.data(), 0xFFD850FFu, 1.3f);
							} else {
								ShowBanner(laneBanner, laneCol, 1.15f);
							}
						} else {
							w.passedCleanly = false;
							switchBonusStreak_ = 0;
							lastBuildLaneSlot_ = -1;
							vfx.Particles().SpawnBurst(playerX_, w.y, 34, 2.0f, 9.5f, 0.45f, 0xFF3448FFu, 2, 2.8f);
							ApplyDamage(vfx);
							if (!gameOver_) {
								audio_.CommitBuildGate(music::BuildLaneStyle::Straight, false);
							}
						}

						++buildWallsResolved_;
						if (buildWallsResolved_ >= activeBuildTargetWalls_ && !gameOver_) {
							TriggerUnlockDrop(vfx);
							break;
						}
					}
				}

				if (w.y < kDespawnY) {
					w.active = false;
				}
			}
		} else if (relockRing_.active && !progression_.inBreakdown) {
			relockRing_.x += relockRing_.vx * clampedDt;
			relockRing_.y += relockRing_.vy * clampedDt;
			relockRing_.pulse += clampedDt * 5.0f;
			relockRing_.age += clampedDt;

			const float minX = -kArenaHalfW + relockRing_.radius + 0.35f;
			const float maxX = kArenaHalfW - relockRing_.radius - 0.35f;
			if (relockRing_.x < minX) {
				relockRing_.x = minX;
				relockRing_.vx = std::abs(relockRing_.vx);
				vfx.Particles().SpawnBurst(relockRing_.x, relockRing_.y, 10, 1.5f, 5.5f, 0.28f, 0xFFD850FFu, 1, 3.2f);
			} else if (relockRing_.x > maxX) {
				relockRing_.x = maxX;
				relockRing_.vx = -std::abs(relockRing_.vx);
				vfx.Particles().SpawnBurst(relockRing_.x, relockRing_.y, 10, 1.5f, 5.5f, 0.28f, 0xFFD850FFu, 1, 3.2f);
			}

			const float minY = -kArenaHalfH + 1.45f;
			const float maxY = kArenaHalfH - 1.10f;
			if (relockRing_.y < minY) {
				relockRing_.y = minY;
				relockRing_.vy = std::abs(relockRing_.vy);
			} else if (relockRing_.y > maxY) {
				relockRing_.y = maxY;
				relockRing_.vy = -std::abs(relockRing_.vy);
			}

			const float portalHitR = relockRing_.radius + kPlayerHitRadius * 0.65f;
			if (!railLocked_ && DistSq(playerX_, playerY_, relockRing_.x, relockRing_.y) <= portalHitR * portalHitR) {
				relockRing_.active = false;
				EnterEvolutionBridgeMode(vfx);
			} else if (relockRing_.age >= relockRing_.lifetime) {
				relockRing_.active = false;
				vfx.Particles().SpawnBurst(relockRing_.x, relockRing_.y, 18, 1.5f, 6.5f, 0.40f, 0x38E8FFFFu, 1, 3.2f);
				nextRelockSpawnStep_ = freeFlightSteps_ + 96u; // Respawn another portal ~6 bars later
			}
		}

		// 2B. Update Chained BezierModRails (Centered Mid-Lane Vertical Scroll While Locked, Magnetic Entry Lock-On, Open-Space Chain)
		float railDy = -scrollSpeed * clampedDt;
		if (railLocked_ && lockedRailIndex_ >= 0 && lockedRailIndex_ < static_cast<int>(rails_.size())) {
			const BezierModRail& lr = rails_[static_cast<size_t>(lockedRailIndex_)];
			if (lr.active) {
				const BezierPoint2D curPos = EvalCubicBezier(lr.p0, lr.p1, lr.p2, lr.p3, lr.riderT);
				const float nextT = std::min(1.0f, lr.riderT + lr.riderSpeedT * clampedDt);
				const BezierPoint2D rawNextPos = EvalCubicBezier(lr.p0, lr.p1, lr.p2, lr.p3, nextT);
				if (rawNextPos.y > -0.40f) {
					const float climb = std::max(0.0f, rawNextPos.y - curPos.y);
					const float excess = std::max(0.0f, rawNextPos.y - kBezierExitTargetY);
					railDy = -(climb + excess * std::min(1.0f, clampedDt * 6.5f));
					railDy = std::min(railDy, -scrollSpeed * 0.18f * clampedDt);
				} else {
					railDy = -scrollSpeed * 0.08f * clampedDt;
				}
			}
		}

		for (size_t ri = 0; ri < rails_.size(); ++ri) {
			BezierModRail& r = rails_[ri];
			if (!r.active) {
				continue;
			}
			r.p0.y += railDy;
			r.p1.y += railDy;
			r.p2.y += railDy;
			r.p3.y += railDy;

			if (!r.playerLocked && r.p3.y < kDespawnY) {
				if (!r.completed && r.choiceGroupId > 0 && r.chainIndex == 0) {
					HandleGateOrTunnelMissed(r.choiceGroupId);
				}
				r.active = false;
				continue;
			}

			if (!railLocked_ && !r.completed && !r.playerLocked && !progression_.inBreakdown) {
				const BezierPoint2D entry = EvalCubicBezier(r.p0, r.p1, r.p2, r.p3, 0.0f);
				const bool isMagneticTarget = (railChainCaptureTimer_ > 0.0f && railChainTargetSlot_ == static_cast<int>(ri));
				if (isMagneticTarget) {
					if (CanMagneticChainCapture(BezierPoint2D{ playerX_, playerY_ }, BezierPoint2D{ playerVx_, playerVy_ }, entry)) {
						const bool perf = railChainFromDash_ && railChainDashBeatSynced_;
						engageRailSegment(static_cast<int>(ri), true, perf, perf ? 0.14f : 0.0f);
					}
				} else if (r.chainIndex == 0 &&
						   DistSq(playerX_, playerY_, entry.x, entry.y) <= kBezierEntryRingRadius * kBezierEntryRingRadius) {
					engageRailSegment(static_cast<int>(ri), false, false, 0.0f);
				}
			}

			if (r.playerLocked) {
				r.riderT = std::min(1.0f, r.riderT + r.riderSpeedT * clampedDt);
				const BezierPoint2D pos = EvalCubicBezier(r.p0, r.p1, r.p2, r.p3, r.riderT);
				const float smoothFollow = std::min(1.0f, clampedDt * 24.0f);
				playerX_ = std::clamp(playerX_ + (pos.x - playerX_) * smoothFollow, -kArenaHalfW + kPlayerMarginX, kArenaHalfW - kPlayerMarginX);
				playerY_ = std::clamp(playerY_ + (pos.y - playerY_) * smoothFollow, -kArenaHalfH + kPlayerMarginY, kArenaHalfH - kPlayerMarginY);

				const float chainProg = ComputeRailChainProgress(r.chainIndex, r.chainTotal, r.riderT);
				railAudioAccum_ += clampedDt;
				if (railAudioAccum_ >= 0.03f) {
					railAudioAccum_ = 0.0f;
					audio_.SetRailModulation(true, chainProg);
				}

				r.scoreTickAccum += clampedDt;
				while (r.scoreTickAccum >= 0.10f) {
					r.scoreTickAccum -= 0.10f;
					progression_.AddScore(18);
					comboDecayGrace_ = std::max(comboDecayGrace_, 2.5f);
					AdvanceProgression(0, 1.8f, vfx);
				}

				r.sparkAccum += clampedDt;
				while (r.sparkAccum >= 0.032f) {
					r.sparkAccum -= 0.032f;
					const BezierPoint2D tan = EvalCubicBezierTangent(r.p0, r.p1, r.p2, r.p3, r.riderT);
					const float tLen = std::sqrt(tan.x * tan.x + tan.y * tan.y);
					const float tx = (tLen > 1e-4f) ? (-tan.x / tLen) : 0.0f;
					const float ty = (tLen > 1e-4f) ? (-tan.y / tLen) : -1.0f;
					const uint32_t spCol = (r.riderT >= kBezierChainLaunchMinT && r.nextRailSlot >= 0) ? 0xFFD850FFu : 0x48F8FFFFu;
					vfx.Particles().SpawnDirectional(playerX_, playerY_, tx, ty, 0.45f, 3, 2.5f, 6.5f, 0.34f, spCol, 1, 3.4f);
				}

				if (r.riderT >= kBezierRailCompletionT) {
					SpawnClearingRailEffect(r, false, vfx);
					r.playerLocked = false;
					r.completed = true;
					r.active = false;
					railLocked_ = false;
					lockedRailIndex_ = -1;

					// Natural exit launch across open space along curve tangent + player steering (never auto-clicks on exit)
					if (r.nextRailSlot >= 0 && r.nextRailSlot < static_cast<int>(rails_.size()) &&
						rails_[static_cast<size_t>(r.nextRailSlot)].active &&
						!rails_[static_cast<size_t>(r.nextRailSlot)].completed) {
						const BezierPoint2D exitTan = EvalCubicBezierTangent(r.p0, r.p1, r.p2, r.p3, 1.0f);
						const Vec2f tanDir = NormalizeVec2(exitTan.x, exitTan.y);
						const Vec2f steerDir = NormalizeVec2(input.moveX, input.moveY);
						Vec2f launchDir = NormalizeVec2(tanDir.x + steerDir.x * 0.50f, tanDir.y + steerDir.y * 0.50f);
						if (launchDir.x == 0.0f && launchDir.y == 0.0f) {
							launchDir = Vec2f{ 0.0f, 1.0f };
						}
						playerVx_ = launchDir.x * 16.5f;
						playerVy_ = launchDir.y * 16.5f;
						railChainTargetSlot_ = r.nextRailSlot;
						railChainCaptureTimer_ = 0.65f;
						railChainFromDash_ = false;
						railChainDashBeatSynced_ = false;
						vfx.Particles().SpawnBurst(playerX_, playerY_, 20, 2.0f, 8.5f, 0.36f, 0xFFD850FFu, 1, 3.2f);
					} else {
						const float finalReleaseProg = ComputeRailChainProgress(r.chainIndex, r.chainTotal, 1.0f);
						audio_.SetRailModulation(false, finalReleaseProg);

						const int chainCount = r.chainIndex + 1;
						AddCombo(4 + chainCount * 2);
						specialSystem_.AddCharge(6.0f * static_cast<float>(chainCount), isFreeFlightNow);
						progression_.AddScore(120 * chainCount);
						AdvanceProgression(4 + chainCount, 24.0f * static_cast<float>(chainCount), vfx);
						vfx.Particles().SpawnBurst(playerX_, playerY_, 68, 3.0f, 14.0f, 0.72f, 0x38F4FFFFu, 2, 2.5f);
						vfx.Particles().SpawnBurst(playerX_, playerY_, 36, 2.5f, 11.0f, 0.58f, 0xFFFFFFFFu, 2, 2.8f);
						vfx.SpawnShockwave(playerX_, playerY_, 0x38F4FFFFu);
						vfx.TriggerRailFlash(0x38F4FFFFu, 1.0f);
						vfx.TriggerWingFlashWave(0x38F4FFFFu);
						ShowBanner(chainCount > 1 ? "CHAIN MASTERED!" : "RAIL MASTERED!", 0x38F4FFFFu, 1.6f);
						HandleGateCompleted(vfx, r.choiceGroupId);
					}
				}
			}
		}

		// 2C. Update Explosive ClearingRailEffects (molten gold/white-cyan flash, cascading sparks & smooth fade)
		for (ClearingRailEffect& fx : clearingRails_) {
			if (!fx.active) {
				continue;
			}
			const float dy = -scrollSpeed * 0.45f * clampedDt;
			fx.p0.y += dy;
			fx.p1.y += dy;
			fx.p2.y += dy;
			fx.p3.y += dy;
			fx.timer -= clampedDt;
			const float ageT = 1.0f - std::clamp(fx.timer / std::max(0.05f, fx.duration), 0.0f, 1.0f);
			while (fx.cascadeNextT <= 1.0f && ageT >= fx.cascadeNextT * 0.55f) {
				const BezierPoint2D pt = EvalCubicBezier(fx.p0, fx.p1, fx.p2, fx.p3, fx.cascadeNextT);
				vfx.Particles().SpawnBurst(pt.x, pt.y, 8, 2.0f, 8.5f, 0.34f, fx.perfectChain ? 0xFFF4B0FFu : 0xB8FFFFFFu, 2, 3.0f);
				fx.cascadeNextT += 0.22f;
			}
			if (fx.timer <= 0.0f) {
				fx.active = false;
			}
		}

		// 3. Tuned Starter Gun & Overclock Spread Volley (disabled during LockInBuild; SILENT on empty trigger)
		if (playMode_ == ArenaPlayMode::FreeFlight && input.fireHeld && shootCooldown_ <= 0.0f) {
			const bool specialOverclock = specialSystem_.GrantsPiercingOverclock();
			const WeaponStats wStats = specialOverclock
				? WeaponStats{ 0.115f, 1, 2, 3, 0.135f, 27.5f }
				: powerUpState_.CurrentWeaponStats();
			const bool overclocked = powerUpState_.IsOverclockActive() || specialOverclock;
			const bool beatShot = onBeat || specialOverclock;
			shootCooldown_ = wStats.fireInterval;

			const float muzzleX = playerX_ + aimX_ * 0.61f;
			const float muzzleY = playerY_ + aimY_ * 0.61f;
			const float boltSpeed = beatShot ? (wStats.projectileSpeed + 3.5f) : wStats.projectileSpeed;
			const int boltDmg = beatShot ? wStats.beatSyncedDamage : wStats.baseDamage;

			SpawnProjectile(muzzleX, muzzleY, aimX_, aimY_, boltDmg, boltSpeed, beatShot, overclocked, specialOverclock);
			if (wStats.projectileCount >= 3) {
				const float perpX = -aimY_;
				const float perpY = aimX_;
				const float baseAngle = std::atan2(aimY_, aimX_);
				for (int side : { -1, 1 }) {
					const float ang = baseAngle + static_cast<float>(side) * wStats.spreadAngleRad;
					const float sx = muzzleX + perpX * (0.20f * static_cast<float>(side));
					const float sy = muzzleY + perpY * (0.20f * static_cast<float>(side));
					SpawnProjectile(sx, sy, std::cos(ang), std::sin(ang), boltDmg, boltSpeed, beatShot, true, specialOverclock);
				}
			}

			if (onBeat && specialSystem_.TriggersSubShockwave()) {
				specialSystem_.EmitSubShockwave(playerX_, playerY_, vfx);
			}

			const uint32_t muzzleCol = overclocked ? 0x80FF9EFFu : (beatShot ? 0xB8FFFFFFu : 0x38D8FFFFu);
			vfx.Particles().SpawnDirectional(muzzleX, muzzleY, aimX_, aimY_, overclocked ? 0.55f : 0.40f, overclocked ? 12 : (beatShot ? 8 : 4), 2.5f, 7.5f, 0.24f, muzzleCol, 1, 4.2f);
		}

		// 4. Structured bar-based musical phrasing driven by telemetry.globalStep
		if (audio_.IsAudioReady()) {
			if (!hasStepBaseline_) {
				lastGlobalStep_ = telemetry.globalStep;
				hasStepBaseline_ = true;
			} else if (telemetry.globalStep > lastGlobalStep_) {
				const uint64_t deltaSteps = std::min<uint64_t>(telemetry.globalStep - lastGlobalStep_, 4u);
				for (uint64_t s = 1; s <= deltaSteps; ++s) {
					OnBeatStep(lastGlobalStep_ + s, vfx);
				}
				lastGlobalStep_ = telemetry.globalStep;
			}
		} else {
			const double secPerSixteenth = 15.0 / std::clamp(effectiveBpm, 40.0, 240.0);
			fallbackStepAccum_ += static_cast<double>(clampedDt);
			while (fallbackStepAccum_ >= secPerSixteenth) {
				fallbackStepAccum_ -= secPerSixteenth;
				++fallbackStepCounter_;
				OnBeatStep(fallbackStepCounter_, vfx);
			}
		}

		// 5. Update dash afterimages
		for (DashAfterimage& ghost : afterimages_) {
			if (!ghost.active) {
				continue;
			}
			ghost.age += clampedDt;
			if (ghost.age >= ghost.lifetime) {
				ghost.active = false;
			}
		}

		// 6. Update projectiles & hit detection vs Solid Targets, PulseMines, and Hazard Shards
		for (Projectile& p : projectiles_) {
			if (!p.active) {
				continue;
			}
			const float prevX = p.x;
			const float prevY = p.y;
			p.x += p.vx * clampedDt;
			p.y += p.vy * clampedDt;
			p.life -= clampedDt;
			if (p.life <= 0.0f ||
				std::abs(p.x) > kArenaHalfW + 0.6f ||
				std::abs(p.y) > kArenaHalfH + 1.2f) {
				p.active = false;
				continue;
			}

			bool hitSomething = false;
			for (HarmonicCore& c : cores_) {
				if (!c.active) {
					continue;
				}
				const float hitR = c.IsHeavyJuggernaut()
					? kJuggernautHitRadius
					: (c.IsBreakdownCore() ? kBreakdownCoreHitRadius : kCoreHitRadius);
				if (PointSegmentDistSq(c.x, c.y, prevX, prevY, p.x, p.y) <= hitR * hitR) {
					c.hp -= p.damage;
					c.hitFlash = 0.14f;
					hitSomething = true;
					const uint32_t hitCol = c.IsHeavyJuggernaut()
						? 0xFF4858FFu
						: ((c.kind == TargetKind::BreakdownCore || c.kind == TargetKind::RiffFillNode)
							? 0xFFE058FFu
							: ((c.kind == TargetKind::ArpPrism) ? 0xC864FFFFu : 0x98FFFFFFu));
					vfx.Particles().SpawnBurst(p.x, p.y, 14, 2.0f, 7.5f, 0.30f, hitCol, 1, 3.6f);

					if (c.hp <= 0) {
						ShatterTarget(c, vfx, telemetry.beatPhase);
					} else {
						const int offset = kCoreHitOffsets[coreHitMelodyStep_ % kCoreHitOffsets.size()];
						++coreHitMelodyStep_;
						const int octave = (c.kind == TargetKind::ArpPrism) ? 6 : 5;
						const music::MidiNote hitNote = music::DegreeToMidi(activeKey_, chordDegree_ + offset, octave);
						const uint8_t hitVel = p.beatSynced ? 104u : 84u;
						audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, hitNote, hitVel, 1u, music::GridDivision::Sixteenth);
						if (c.kind == TargetKind::RiffFillNode || c.IsHeavyJuggernaut()) {
							audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 84u, 1u, music::GridDivision::Sixteenth);
						}
						vfx.TriggerRailFlash(hitCol, 0.35f);
					}
					break;
				}
			}

			if (hitSomething) {
				p.active = false;
				continue;
			}

			EnemyFrameEvents projEnemyEv{};
			if (enemies_.CheckProjectileHit(prevX, prevY, p.x, p.y, p.damage, vfx, projEnemyEv)) {
				ApplyEnemyEvents(projEnemyEv, vfx, telemetry.beatPhase);
				if (p.piercing && p.pierceRemaining > 0) {
					--p.pierceRemaining;
				} else {
					p.active = false;
					continue;
				}
			}

			for (SweepingSentinel& sen : sentinels_) {
				if (!sen.active) {
					continue;
				}
				if (PointSegmentDistSq(sen.x, sen.y, prevX, prevY, p.x, p.y) <= (kSentinelHitRadius + 0.16f) * (kSentinelHitRadius + 0.16f)) {
					sen.hp -= p.damage;
					sen.hitFlash = 0.12f;
					hitSomething = true;
					vfx.Particles().SpawnBurst(p.x, p.y, 12, 2.0f, 7.5f, 0.28f, 0xFF7834FFu, 1, 3.6f);
					if (sen.hp <= 0) {
						sen.active = false;
						AddCombo(2);
						progression_.AddScore(40);
						AdvanceProgression(2, 9.0f, vfx);
						vfx.Particles().SpawnBurst(sen.x, sen.y, 38, 2.5f, 11.0f, 0.52f, 0xFF5828FFu, 2, 2.8f);
						audio_.TriggerQuantizedNote(music::kDrumChannel, music::kSnare, 102u, 1u, music::GridDivision::Sixteenth);
					} else {
						audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 82u, 1u, music::GridDivision::Sixteenth);
					}
					break;
				}
			}

			if (hitSomething) {
				if (p.piercing && p.pierceRemaining > 0) {
					--p.pierceRemaining;
					hitSomething = false;
				} else {
					p.active = false;
					continue;
				}
			}

			for (PulseMine& m : mines_) {
				if (!m.active) {
					continue;
				}
				if (PointSegmentDistSq(m.x, m.y, prevX, prevY, p.x, p.y) <= (kMineHitRadius + 0.14f) * (kMineHitRadius + 0.14f)) {
					m.hp -= p.damage;
					m.hitFlash = 0.12f;
					hitSomething = true;
					vfx.Particles().SpawnBurst(p.x, p.y, 12, 2.0f, 7.0f, 0.25f, 0xFF9430FFu, 1, 3.8f);
					if (m.hp <= 0) {
						DetonatePulseMine(m, vfx);
					} else {
						audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 88u, 1u, music::GridDivision::Sixteenth);
					}
					break;
				}
			}

			if (hitSomething) {
				p.active = false;
				continue;
			}

			for (HazardShard& s : shards_) {
				if (!s.active) {
					continue;
				}
				if (PointSegmentDistSq(s.x, s.y, prevX, prevY, p.x, p.y) <= (kShardHitRadius + 0.18f) * (kShardHitRadius + 0.18f)) {
					s.hp -= p.damage;
					hitSomething = true;
					vfx.Particles().SpawnBurst(p.x, p.y, 10, 2.0f, 6.5f, 0.26f, 0xFF8844FFu, 1, 3.8f);
					if (s.hp <= 0) {
						s.active = false;
						AddCombo(1);
						progression_.AddScore(15);
						AdvanceProgression(1, 5.0f, vfx);
						vfx.Particles().SpawnBurst(s.x, s.y, 32, 2.0f, 9.5f, 0.50f, 0xFF3448FFu, 2, 3.0f);
						audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 64u, 1u, music::GridDivision::Sixteenth);
					}
					break;
				}
			}

			if (hitSomething) {
				if (p.piercing && p.pierceRemaining > 0) {
					--p.pierceRemaining;
				} else {
					p.active = false;
				}
			}
		}

		// 7. Update Melodic & Breakdown Bonus Orbs (with PulseMagnet pull)
		const float orbSpeedMul = (progression_.inBreakdown && lastBreakdownPhase_ == audio::kBreakdownPhaseDrop) ? 1.38f : 1.0f;
		const bool magnetActive = powerUpState_.IsMagnetActive();
		for (MelodicOrb& orb : orbs_) {
			if (!orb.active) {
				continue;
			}
			if (magnetActive) {
				const float dx = playerX_ - orb.x;
				const float dy = playerY_ - orb.y;
				const float dSq = dx * dx + dy * dy;
				if (dSq > 1e-4f && dSq <= kMagnetPullRadius * kMagnetPullRadius) {
					const float dist = std::sqrt(dSq);
					const float pullSpeed = 9.0f + (1.0f - dist / kMagnetPullRadius) * 14.0f;
					orb.x += (dx / dist) * pullSpeed * clampedDt;
					orb.y += (dy / dist) * pullSpeed * clampedDt;
				}
			}
			orb.x += orb.vx * clampedDt;
			orb.y -= scrollSpeed * orbSpeedMul * clampedDt;
			orb.spin += 3.2f * clampedDt;

			if (orb.x < -kArenaHalfW + 0.6f || orb.x > kArenaHalfW - 0.6f) {
				orb.vx = -orb.vx;
				orb.x = std::clamp(orb.x, -kArenaHalfW + 0.6f, kArenaHalfW - 0.6f);
			}
			if (orb.y < kDespawnY) {
				orb.active = false;
				continue;
			}

			const float collectRadius = (orb.tier == OrbTier::HyperStar)
				? 1.15f
				: ((orb.tier == OrbTier::GoldPrism) ? 1.05f : kOrbCollectRadius);
			if (DistSq(playerX_, playerY_, orb.x, orb.y) <= collectRadius * collectRadius) {
				orb.active = false;
				AddCombo(1);
				specialSystem_.AddCharge(1.5f, isFreeFlightNow);
				progression_.AddScore(ComputeOrbBasePoints(orb.tier));
				MarkChoiceGroupOrbCollected(orb.choiceGroupId);
				AdvanceProgression(1, 10.0f, vfx);

				if (orb.tier == OrbTier::HyperStar) {
					vfx.Particles().SpawnBurst(orb.x, orb.y, 48, 3.0f, 13.5f, 0.62f, 0xFF58E8FFu, 2, 2.6f);
					vfx.Particles().SpawnBurst(orb.x, orb.y, 36, 2.5f, 11.5f, 0.52f, 0xFFFFFFFFu, 2, 2.8f);
					vfx.SpawnShockwave(orb.x, orb.y, 0xFF58E8FFu);
					vfx.TriggerRailFlash(0xFF80F0FFu, 0.85f);
					hyperCalloutTimer_ = 0.85f;
					hyperCalloutX_ = orb.x;
					hyperCalloutY_ = orb.y + 0.35f;
					audio_.TriggerQuantizedChordStab(chordDegree_, music::GridDivision::Sixteenth);
					const music::MidiNote hyperNote = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset + 7, 6);
					audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, hyperNote, 114u, 2u, music::GridDivision::Sixteenth);
				} else if (orb.tier == OrbTier::GoldPrism) {
					vfx.Particles().SpawnBurst(orb.x, orb.y, 34, 2.5f, 10.5f, 0.50f, 0xFFD848FFu, 2, 2.9f);
					vfx.Particles().SpawnBurst(orb.x, orb.y, 16, 2.0f, 8.0f, 0.40f, 0xFFF4B8FFu, 1, 3.2f);
					vfx.TriggerRailFlash(0xFFD848FFu, 0.55f);
					const music::MidiNote chimeHi = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset, 6);
					const music::MidiNote chimeFifth = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset + 4, 6);
					audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, chimeHi, 108u, 2u, music::GridDivision::Sixteenth);
					audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, chimeFifth, 92u, 2u, music::GridDivision::Sixteenth);
				} else {
					vfx.Particles().SpawnBurst(orb.x, orb.y, 22, 2.0f, 7.5f, 0.42f, 0x28F4FFFFu, 2, 3.4f);
					vfx.TriggerRailFlash(0x28F4FFFFu, 0.35f);
					const music::MidiNote note = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset, 5);
					audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, note, 98u, 2u, music::GridDivision::Sixteenth);
				}
			}
		}

		// 7B. Update Collectible Power-Ups (Overclock, PulseMagnet, ShieldCell)
		for (PowerUpPickup& pu : powerUps_) {
			if (!pu.active) {
				continue;
			}
			pu.y -= scrollSpeed * 0.78f * clampedDt;
			pu.spin += 2.6f * clampedDt;
			if (pu.y < kDespawnY) {
				pu.active = false;
				continue;
			}
			if (DistSq(playerX_, playerY_, pu.x, pu.y) <= kPowerUpCollectRadius * kPowerUpCollectRadius) {
				pu.active = false;
				AddCombo(2);
				progression_.AddScore(40);
				if (pu.type == PowerUpType::Overclock) {
					powerUpState_.ActivateOverclock();
					vfx.Particles().SpawnBurst(pu.x, pu.y, 44, 2.5f, 10.5f, 0.55f, 0x58FF88FFu, 2, 2.8f);
					vfx.SpawnShockwave(pu.x, pu.y, 0x58FF88FFu);
					vfx.TriggerRailFlash(0x58FF88FFu, 0.75f);
					ShowBanner("OVERCLOCK!", 0x78FF98FFu, 1.5f);
				} else if (pu.type == PowerUpType::PulseMagnet) {
					powerUpState_.ActivatePulseMagnet();
					vfx.Particles().SpawnBurst(pu.x, pu.y, 44, 2.5f, 10.5f, 0.55f, 0x3898FFFFu, 2, 2.8f);
					vfx.SpawnShockwave(pu.x, pu.y, 0x3898FFFFu);
					vfx.TriggerRailFlash(0x3898FFFFu, 0.75f);
					ShowBanner("PULSE MAGNET!", 0x48B8FFFFu, 1.5f);
				} else {
					if (shields_ < kMaxShields) {
						++shields_;
						ShowBanner("SHIELD +1", 0x90FFFFFFu, 1.5f);
					} else {
						progression_.AddScore(120);
						AddCombo(3);
						ShowBanner("MAX SHIELD BONUS", 0x90FFFFFFu, 1.5f);
					}
					vfx.Particles().SpawnBurst(pu.x, pu.y, 48, 2.5f, 11.5f, 0.60f, 0xD8FFFFFFu, 2, 2.8f);
					vfx.SpawnShockwave(pu.x, pu.y, 0xD8FFFFFFu);
					vfx.TriggerRailFlash(0xD8FFFFFFu, 0.85f);
				}
				const music::MidiNote chimeNote = music::DegreeToMidi(activeKey_, chordDegree_ + 4, 6);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, chimeNote, 108u, 3u, music::GridDivision::Sixteenth);
			}
		}

		// 8. Update Chord Progression Gates (including Staggered Sequence Tracking)
		auto findSequence = [this](int seqId) noexcept -> ChordGateSequenceState* {
			if (seqId <= 0) {
				return nullptr;
			}
			for (ChordGateSequenceState& seq : gateSequences_) {
				if (seq.active && seq.id == seqId) {
					return &seq;
				}
			}
			return nullptr;
		};

		for (RhythmGate& gate : gates_) {
			if (!gate.active) {
				continue;
			}
			const float prevY = gate.y;
			gate.y -= scrollSpeed * clampedDt;
			if (gate.y < kDespawnY) {
				if (!gate.cleared && !gate.missedEvaluated) {
					gate.missedEvaluated = true;
					if (ChordGateSequenceState* seq = findSequence(gate.seqGroupId)) {
						if (seq->OnGateMissed()) {
							HandleGateOrTunnelMissed(gate.choiceGroupId);
						}
					} else {
						HandleGateOrTunnelMissed(gate.choiceGroupId);
					}
				}
				gate.active = false;
				continue;
			}

			const float leftPylonX = gate.centerX - gate.gapHalfW;
			const float rightPylonX = gate.centerX + gate.gapHalfW;
			const float pylonHitR = kPlayerHitRadius + kPylonHitRadius;

			if (!gate.hitPylon &&
				(DistSq(playerX_, playerY_, leftPylonX, gate.y) <= pylonHitR * pylonHitR ||
				 DistSq(playerX_, playerY_, rightPylonX, gate.y) <= pylonHitR * pylonHitR)) {
				gate.hitPylon = true;
				ApplyDamage(vfx);
			}

			if (!gate.cleared && !gate.hitPylon && prevY >= playerY_ && gate.y < playerY_) {
				if (std::abs(playerX_ - gate.centerX) <= (gate.gapHalfW - 0.14f)) {
					gate.cleared = true;
					gate.missedEvaluated = true;
					AddCombo(3);
					specialSystem_.AddCharge(4.0f, isFreeFlightNow);
					progression_.AddScore(45);
					AdvanceProgression(2, 12.0f, vfx);
					beatDashFlash_ = std::max(beatDashFlash_, 0.55f);
					vfx.Particles().SpawnBurst(gate.centerX, playerY_, 42, 2.5f, 11.0f, 0.55f, gate.accentColor, 2, 2.7f);
					vfx.TriggerRailFlash(gate.accentColor, 0.85f);
					chordDegree_ = gate.targetChordDegree;
					if (gate.seqGroupId > 0) {
						audio_.TriggerStaggeredGateStep(
							chordDegree_,
							static_cast<uint8_t>(std::max(0, gate.seqStepIndex)),
							static_cast<uint8_t>(std::max(1, gate.seqTotalSteps)));
					} else {
						audio_.SetChordDegree(chordDegree_);
						audio_.TriggerQuantizedChordStab(chordDegree_, music::GridDivision::Eighth);
					}

					if (ChordGateSequenceState* seq = findSequence(gate.seqGroupId)) {
						if (seq->OnGateCleared(gate.seqStepIndex)) {
							AddCombo(4);
							progression_.AddScore(110);
							AdvanceProgression(3, 20.0f, vfx);
							vfx.SpawnShockwave(playerX_, playerY_, 0xFFD850FFu);
							vfx.TriggerWingFlashWave(0xFFD850FFu);
							ShowBanner("CHORD PROGRESSION!", 0xFFD850FFu, 1.6f);
							HandleGateCompleted(vfx, gate.choiceGroupId);
						}
					} else {
						vfx.TriggerWingFlashWave(gate.accentColor);
						HandleGateCompleted(vfx, gate.choiceGroupId);
					}
				}
			}

			if (!gate.cleared && !gate.missedEvaluated && gate.y < (playerY_ - 1.3f)) {
				gate.missedEvaluated = true;
				if (ChordGateSequenceState* seq = findSequence(gate.seqGroupId)) {
					if (seq->OnGateMissed()) {
						HandleGateOrTunnelMissed(gate.choiceGroupId);
					}
				} else {
					HandleGateOrTunnelMissed(gate.choiceGroupId);
				}
			}
		}

		// 8B. Update Drone Tunnel Gates (snappy 0.85-bar vertical corridors)
		bool insideAnyTunnel = false;
		int activeTunnelDegree = chordDegree_;
		float activeTunnelSwell = 0.0f;

		for (DroneTunnel& t : tunnels_) {
			if (!t.active) {
				continue;
			}
			t.topY -= scrollSpeed * clampedDt;
			t.bottomY -= scrollSpeed * clampedDt;

			if (t.topY < kDespawnY) {
				if (!t.completed && !t.missedEvaluated) {
					t.missedEvaluated = true;
					HandleGateOrTunnelMissed(t.choiceGroupId);
				}
				t.active = false;
				continue;
			}

			if (!t.completed && !t.missedEvaluated && t.topY < (playerY_ - 1.25f)) {
				t.missedEvaluated = true;
				HandleGateOrTunnelMissed(t.choiceGroupId);
			}

			const bool inside = (std::abs(playerX_ - t.centerX) <= t.halfWidth) &&
								(playerY_ >= t.bottomY) &&
								(playerY_ <= t.topY);
			if (inside) {
				if (!t.playerInside) {
					t.playerInside = true;
					ShowBanner("DRONE LOCK", 0x48F8FFFFu, 1.0f);
				}
				t.distanceRidden += scrollSpeed * clampedDt;
				const float ratio = std::clamp(t.distanceRidden / std::max(0.5f, t.length), 0.0f, 1.0f);

				insideAnyTunnel = true;
				activeTunnelDegree = t.chordDegree;
				activeTunnelSwell = std::max(activeTunnelSwell, 0.35f + 0.65f * ratio);

				t.scoreTickAccum += clampedDt;
				while (t.scoreTickAccum >= 0.12f) {
					t.scoreTickAccum -= 0.12f;
					progression_.AddScore(8);
					comboDecayGrace_ = std::max(comboDecayGrace_, 2.5f);
				}

				t.sparkAccum += clampedDt;
				while (t.sparkAccum >= 0.045f) {
					t.sparkAccum -= 0.045f;
					vfx.Particles().SpawnDirectional(playerX_, playerY_, 0.0f, 1.0f, 0.45f, 3, 2.5f, 5.5f, 0.35f, 0x48F8FFFFu, 1, 3.5f);
					vfx.Particles().SpawnDirectional(t.centerX - t.halfWidth, playerY_, 0.0f, 1.0f, 0.25f, 1, 2.0f, 4.5f, 0.28f, 0xFFD850FFu, 1, 3.5f);
					vfx.Particles().SpawnDirectional(t.centerX + t.halfWidth, playerY_, 0.0f, 1.0f, 0.25f, 1, 2.0f, 4.5f, 0.28f, 0xFFD850FFu, 1, 3.5f);
				}

				if (!t.completed && ratio >= 0.62f) {
					t.completed = true;
					t.missedEvaluated = true;
					AddCombo(5);
					progression_.AddScore(75);
					AdvanceProgression(4, 22.0f, vfx);
					chordDegree_ = t.chordDegree;
					audio_.SetChordDegree(chordDegree_);
					audio_.TriggerQuantizedChordStab(chordDegree_, music::GridDivision::Eighth);
					vfx.SpawnShockwave(playerX_, playerY_, 0x48F8FFFFu);
					vfx.TriggerRailFlash(0x48F8FFFFu, 0.90f);
					vfx.TriggerWingFlashWave(0x48F8FFFFu);
					vfx.Particles().SpawnBurst(playerX_, playerY_, 48, 3.0f, 11.5f, 0.65f, 0x48F8FFFFu, 2, 2.7f);
					HandleGateCompleted(vfx, t.choiceGroupId);
				}
			} else {
				t.playerInside = false;
			}
		}

		UpdateDroneAudio(insideAnyTunnel && !progression_.inBreakdown, activeTunnelDegree, activeTunnelSwell);

		// 9. Update Hazard Shards (Direct hit + generous Graze halo)
		const float enemySlowMul = specialSystem_.EnemySpeedMultiplier();
		const bool inDropSpeed = (progression_.inBreakdown && lastBreakdownPhase_ == audio::kBreakdownPhaseDrop);
		for (HazardShard& s : shards_) {
			if (!s.active) {
				continue;
			}
			const float speedMul = (inDropSpeed ? std::max(s.scrollSpeedMul, 1.32f) : s.scrollSpeedMul) * enemySlowMul;
			s.x += s.vx * enemySlowMul * clampedDt;
			s.y -= scrollSpeed * speedMul * clampedDt;
			s.rot += s.rotSpeed * clampedDt;

			if (s.x < -kArenaHalfW + 0.55f || s.x > kArenaHalfW - 0.55f) {
				s.vx = -s.vx;
				s.x = std::clamp(s.x, -kArenaHalfW + 0.55f, kArenaHalfW - 0.55f);
			}
			if (s.y < kDespawnY) {
				s.active = false;
				continue;
			}

			const float dSq = DistSq(playerX_, playerY_, s.x, s.y);
			const float hitR = kPlayerHitRadius + kShardHitRadius;
			if (dSq <= hitR * hitR) {
				if (dashTimer_ > 0.0f && dashBeatSynced_) {
					s.active = false;
					AddCombo(2);
					progression_.AddScore(30);
					AdvanceProgression(1, 8.0f, vfx);
					vfx.Particles().SpawnBurst(s.x, s.y, 26, 2.5f, 9.0f, 0.45f, 0xFF8844FFu, 2, 3.0f);
					audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 74u, 1u, music::GridDivision::Sixteenth);
				} else {
					s.active = false;
					ApplyDamage(vfx);
				}
				continue;
			}

			if (!s.grazed && dSq <= kShardGrazeRadius * kShardGrazeRadius) {
				s.grazed = true;
				AddCombo(2);
				progression_.AddScore(25);
				AdvanceProgression(2, 10.0f, vfx);
				vfx.Particles().SpawnBurst((playerX_ + s.x) * 0.5f, (playerY_ + s.y) * 0.5f, 20, 2.5f, 8.5f, 0.36f, 0xFFF8E8FFu, 1, 3.8f);
				audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 86u, 1u, music::GridDivision::Sixteenth);
			}
		}

		// 9B. Update Shootable PulseMines
		for (PulseMine& m : mines_) {
			if (!m.active) {
				continue;
			}
			m.x += m.vx * clampedDt;
			m.y -= scrollSpeed * m.scrollSpeedMul * clampedDt;
			m.rotX += 1.6f * clampedDt;
			m.rotY += 2.1f * clampedDt;
			m.hitFlash = std::max(0.0f, m.hitFlash - clampedDt);

			if (m.x < -kArenaHalfW + 0.75f || m.x > kArenaHalfW - 0.75f) {
				m.vx = -m.vx;
				m.x = std::clamp(m.x, -kArenaHalfW + 0.75f, kArenaHalfW - 0.75f);
			}
			if (m.y < kDespawnY) {
				m.active = false;
				continue;
			}

			const float hitR = kPlayerHitRadius + kMineHitRadius;
			if (DistSq(playerX_, playerY_, m.x, m.y) <= hitR * hitR) {
				if (dashTimer_ > 0.0f) {
					DetonatePulseMine(m, vfx);
				} else {
					m.active = false;
					vfx.Particles().SpawnBurst(m.x, m.y, 48, 2.5f, 11.0f, 0.55f, 0xFF5830FFu, 2, 2.8f);
					vfx.SpawnShockwave(m.x, m.y, 0xFF5830FFu);
					ApplyDamage(vfx);
				}
			}
		}

		// 9C. Update SweepingSentinels (beat-synchronized horizontal oscillation inside corridor bounds)
		sentinelBeatClock_ += effectiveBpm * (static_cast<double>(clampedDt) / 60.0);
		const float sentinelPhaseRad = audio_.IsAudioReady()
			? static_cast<float>((static_cast<double>(telemetry.bar * 4u + (telemetry.stepInBar / 4u)) + static_cast<double>(telemetry.beatPhase)) * kPi * 0.5)
			: static_cast<float>(sentinelBeatClock_ * kPi * 0.5);

		for (SweepingSentinel& sen : sentinels_) {
			if (!sen.active) {
				continue;
			}
			sen.prevX = sen.x;
			sen.x = EvaluateSentinelSweepX(sen.anchorX, sen.sweepAmp, sen.phaseOffset, sentinelPhaseRad, kArenaHalfW);
			sen.y -= scrollSpeed * sen.scrollSpeedMul * enemySlowMul * clampedDt;
			sen.hitFlash = std::max(0.0f, sen.hitFlash - clampedDt);

			if (sen.y < kDespawnY) {
				sen.active = false;
				continue;
			}

			const float dSq = DistSq(playerX_, playerY_, sen.x, sen.y);
			const float hitR = kPlayerHitRadius + kSentinelHitRadius;
			if (dSq <= hitR * hitR) {
				if (dashTimer_ > 0.0f) {
					sen.active = false;
					AddCombo(2);
					progression_.AddScore(45);
					AdvanceProgression(2, 10.0f, vfx);
					vfx.Particles().SpawnBurst(sen.x, sen.y, 34, 2.5f, 10.5f, 0.48f, 0xFF7038FFu, 2, 2.8f);
					audio_.TriggerQuantizedNote(music::kDrumChannel, music::kClap, 96u, 1u, music::GridDivision::Sixteenth);
				} else {
					sen.active = false;
					vfx.Particles().SpawnBurst(sen.x, sen.y, 30, 2.0f, 9.0f, 0.44f, 0xFF3448FFu, 2, 2.8f);
					ApplyDamage(vfx);
				}
				continue;
			}

			if (!sen.grazed && dSq <= kSentinelGrazeRadius * kSentinelGrazeRadius) {
				sen.grazed = true;
				AddCombo(2);
				progression_.AddScore(30);
				AdvanceProgression(2, 10.0f, vfx);
				vfx.Particles().SpawnBurst((playerX_ + sen.x) * 0.5f, (playerY_ + sen.y) * 0.5f, 18, 2.5f, 8.5f, 0.36f, 0xFFE8A8FFu, 1, 3.8f);
				audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 88u, 1u, music::GridDivision::Sixteenth);
			}
		}

		// 9D. Update Free-Flight Arcade Enemies (SwarmDrone, FlankSkimmer, BeatTurret) & Beat-Synced Bolts
		float wrappedBeat = telemetry.beatPhase - std::floor(telemetry.beatPhase);
		if (wrappedBeat < 0.0f) {
			wrappedBeat += 1.0f;
		}
		const bool phaseWrapped = (wrappedBeat < prevBeatPhase_);
		prevBeatPhase_ = wrappedBeat;
		const bool quarterBeatPulse = phaseWrapped || beatStepPulsePending_;
		beatStepPulsePending_ = false;

		if (playMode_ == ArenaPlayMode::FreeFlight && !progression_.inBreakdown) {
			EnemyFrameEvents enemyEv{};
			enemies_.Update(clampedDt * enemySlowMul,
							scrollSpeed * enemySlowMul,
							playerX_,
							playerY_,
							dashTimer_ > 0.0f,
							wrappedBeat,
							quarterBeatPulse,
							evolutionCount_,
							vfx,
							enemyEv);
			ApplyEnemyEvents(enemyEv, vfx, wrappedBeat);
		}

		// 10. Update Solid 3D Targets (Harmonic Cores, Breakdown Cores, ArpPrisms, RiffFillNodes, HeavyJuggernaut)
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			const float targetSpeedMul = c.IsHeavyJuggernaut() ? 0.32f : (c.IsBreakdownCore() ? 0.36f : 0.44f);
			c.y -= scrollSpeed * targetSpeedMul * clampedDt;
			c.rotX += (c.IsHeavyJuggernaut() ? 0.65f : 1.15f) * clampedDt;
			c.rotY += (c.IsHeavyJuggernaut() ? 0.85f : 1.45f) * clampedDt;
			c.hitFlash = std::max(0.0f, c.hitFlash - clampedDt);

			if (c.y < kDespawnY) {
				c.active = false;
				continue;
			}

			const float coreR = c.IsHeavyJuggernaut()
				? kJuggernautHitRadius
				: (c.IsBreakdownCore() ? kBreakdownCoreHitRadius : kCoreHitRadius);
			const float dSq = DistSq(playerX_, playerY_, c.x, c.y);
			const float hitR = kPlayerHitRadius + coreR;
			if (dSq <= hitR * hitR) {
				if (dashTimer_ > 0.0f) {
					beatDashFlash_ = 0.80f;
					if (c.IsHeavyJuggernaut()) {
						if (!c.dashRammed) {
							c.dashRammed = true;
							c.hp -= 2;
							c.hitFlash = 0.16f;
							vfx.Particles().SpawnBurst(c.x, c.y, 26, 2.5f, 10.0f, 0.42f, 0xFF4858FFu, 2, 2.8f);
							if (c.hp <= 0) {
								ShatterTarget(c, vfx, telemetry.beatPhase);
							}
						}
					} else {
						ShatterTarget(c, vfx, telemetry.beatPhase);
					}
				} else {
					ApplyDamage(vfx);
				}
				continue;
			}

			if (c.IsHeavyJuggernaut() && !c.grazed && dSq <= kJuggernautGrazeRadius * kJuggernautGrazeRadius) {
				c.grazed = true;
				AddCombo(3);
				progression_.AddScore(45);
				AdvanceProgression(2, 12.0f, vfx);
				vfx.Particles().SpawnBurst((playerX_ + c.x) * 0.5f, (playerY_ + c.y) * 0.5f, 24, 2.5f, 9.5f, 0.40f, 0xFF9078FFu, 1, 3.6f);
				audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 94u, 1u, music::GridDivision::Sixteenth);
			}
		}

		// 11. Update Gapped PhaseSweepBarriers (Clean Gap Weave vs. High-Reward Dash Shatter)
		const ColorPalette cpal = vfx.CurrentColorPalette();
		for (PhaseSweepBarrier& b : barriers_) {
			if (!b.active) {
				continue;
			}
			b.gapFlashTimer = std::max(0.0f, b.gapFlashTimer - clampedDt);
			if (b.warningTimer > 0.0f) {
				b.warningTimer = std::max(0.0f, b.warningTimer - clampedDt);
				continue;
			}

			const float prevBarY = b.y;
			b.y -= scrollSpeed * b.speedMul * clampedDt;
			if (b.y < kDespawnY) {
				b.active = false;
				continue;
			}

			const BarrierCollisionResult colRes = EvaluatePhaseBarrierCollision(
				prevPlayerX,
				playerX_,
				prevPlayerY,
				playerY_,
				kPlayerHitRadius,
				prevBarY,
				b.y,
				b.halfThickness,
				b.gapCenterX,
				b.gapHalfWidth,
				b.IsWarning(),
				b.shattered,
				b.hitPlayer,
				b.weaved,
				dashTimer_ > 0.0f);

			if (colRes == BarrierCollisionResult::CleanWeaveThroughGap) {
				b.weaved = true;
				b.gapFlashTimer = 0.55f;
				AddCombo(2);
				progression_.AddScore(45);
				AdvanceProgression(2, 10.0f, vfx);
				vfx.Particles().SpawnBurst(b.gapCenterX, b.y, 26, 2.0f, 8.5f, 0.44f, 0x48F8FFFFu, 2, 3.2f);
				vfx.TriggerRailFlash(0x48F8FFFFu, 0.65f);
				ShowBanner("CLEAN WEAVE", 0x48F8FFFFu, 1.2f);
				audio_.TriggerBarrierChoice(false);
			} else if (colRes == BarrierCollisionResult::ShatteredByDash) {
				b.shattered = true;
				b.active = false;
				beatDashFlash_ = 0.95f;
				shakeTimer_ = 0.24f;
				shakeMagnitude_ = 0.22f;

				// Explosive horizontal curtain of neon pixels spanning the full 3:4 lane
				constexpr int kCurtainNodes = 14;
				for (int n = 0; n < kCurtainNodes; ++n) {
					const float frac = static_cast<float>(n) / static_cast<float>(kCurtainNodes - 1);
					const float bx = -kArenaHalfW + 0.35f + frac * (2.0f * kArenaHalfW - 0.70f);
					const uint32_t col = ((n & 1) == 0) ? cpal.primaryRail : cpal.accentFlash;
					vfx.Particles().SpawnBurst(bx, b.y, 12, 2.5f, 11.5f, 0.56f, col, 2, 2.8f);
				}
				vfx.SpawnShockwave(playerX_, playerY_, cpal.accentFlash);
				vfx.TriggerRailFlash(cpal.accentFlash, 1.0f);
				vfx.TriggerWingFlashWave(cpal.primaryRail);

				AddCombo(5);
				progression_.AddScore(110);
				AdvanceProgression(4, 22.0f, vfx);
				ShowBanner("PHASE BREAK", cpal.accentFlash, 1.4f);

				audio_.TriggerBarrierChoice(true);
				const music::MidiNote accentNote = music::DegreeToMidi(activeKey_, chordDegree_ + 4, 5);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, accentNote, 112u, 2u, music::GridDivision::Sixteenth);
			} else if (colRes == BarrierCollisionResult::DamagedPlayer) {
				b.hitPlayer = true;
				vfx.Particles().SpawnBurst(playerX_, b.y, 38, 2.5f, 10.5f, 0.50f, 0xFF3448FFu, 2, 2.8f);
				ApplyDamage(vfx);
			}
		}

		// 12. Update Staccato-Synced Vertical Unison Beam Pillars & Staccato Barrage Missiles
		for (UnisonLaser& l : unisonLasers_) {
			if (!l.active) {
				continue;
			}
			if (l.telegraphTimer > 0.0f) {
				l.telegraphTimer = std::max(0.0f, l.telegraphTimer - clampedDt);
				if (l.telegraphTimer <= 0.0f) {
					for (int s = 0; s < 5; ++s) {
						const float sy = -3.8f + static_cast<float>(s) * 1.9f;
						vfx.Particles().SpawnBurst(l.x0, sy, 10, 2.5f, 9.5f, 0.28f, 0xFFE058FFu, 2, 2.8f);
					}
					vfx.TriggerRailFlash(0xFFFFFFFFu, 0.85f);
				}
				continue;
			}
			if (l.activeTimer > 0.0f) {
				l.activeTimer = std::max(0.0f, l.activeTimer - clampedDt);
				const float dSq = PointSegmentDistSq(playerX_, playerY_, l.x0, l.y0, l.x1, l.y1);
				const float hitR = kPlayerHitRadius + 0.16f;
				const float grazeR = kPlayerHitRadius + 1.05f;
				if (!l.hitPlayer && dSq <= hitR * hitR) {
					l.hitPlayer = true;
					if (dashTimer_ > 0.0f) {
						if (!l.grazed) {
							l.grazed = true;
							AddCombo(3);
							progression_.AddScore(85);
							AdvanceProgression(2, 12.0f, vfx);
							vfx.Particles().SpawnBurst(playerX_, playerY_, 28, 2.5f, 10.0f, 0.42f, 0xFFE058FFu, 2, 3.0f);
							ShowBanner("UNISON DODGE!", 0xFFE058FFu, 1.1f);
						}
					} else {
						vfx.Particles().SpawnBurst(playerX_, playerY_, 36, 2.5f, 10.5f, 0.46f, 0xFF3448FFu, 2, 2.8f);
						ApplyDamage(vfx);
					}
				} else if (!l.grazed && dSq <= grazeR * grazeR) {
					l.grazed = true;
					AddCombo(2);
					progression_.AddScore(55);
					AdvanceProgression(1, 8.0f, vfx);
					vfx.Particles().SpawnBurst(playerX_, playerY_, 16, 2.0f, 7.5f, 0.34f, 0xFFE058FFu, 1, 3.4f);
					ShowBanner("UNISON DODGE!", 0xFFE058FFu, 1.0f);
				}
				continue;
			}
			l.fadeTimer -= clampedDt;
			if (l.fadeTimer <= 0.0f) {
				l.active = false;
			}
		}

		for (UnisonMissile& um : unisonMissiles_) {
			if (!um.active) {
				continue;
			}
			if (um.telegraphTimer > 0.0f) {
				um.telegraphTimer = std::max(0.0f, um.telegraphTimer - clampedDt);
				if (um.telegraphTimer <= 0.0f) {
					vfx.Particles().SpawnBurst(um.x, um.y, 14, 2.2f, 8.2f, 0.28f, 0xFFE058FFu, 2, 3.0f);
				}
				continue;
			}
			um.x += um.vx * clampedDt;
			um.y += um.vy * clampedDt;
			um.life -= clampedDt;
			if (um.life <= 0.0f ||
				std::abs(um.x) > kArenaHalfW + 0.8f ||
				um.y < kDespawnY ||
				um.y > kArenaHalfH + 1.6f) {
				um.active = false;
				continue;
			}

			// Phosphor thruster trail sparks drifting upward behind vertical dart
			if (NextRand01() < std::min(0.85f, clampedDt * 24.0f)) {
				vfx.Particles().SpawnDirectional(um.x, um.y + 0.28f, 0.0f, 1.0f, 0.35f, 1, 2.5f, 5.5f, 0.20f, 0xFFE058FFu, 1, 4.2f);
			}

			const float dSq = DistSq(playerX_, playerY_, um.x, um.y);
			const float hitR = kPlayerHitRadius + 0.42f;
			const float grazeR = kPlayerHitRadius + 1.45f;
			if (dSq <= hitR * hitR) {
				um.active = false;
				if (dashTimer_ > 0.0f) {
					AddCombo(3);
					progression_.AddScore(90);
					AdvanceProgression(2, 12.0f, vfx);
					vfx.Particles().SpawnBurst(um.x, um.y, 32, 2.5f, 10.5f, 0.46f, 0xFFE058FFu, 2, 2.8f);
					ShowBanner("UNISON DODGE!", 0xFFE058FFu, 1.1f);
				} else {
					vfx.Particles().SpawnBurst(um.x, um.y, 34, 2.5f, 10.0f, 0.46f, 0xFF3448FFu, 2, 2.8f);
					ApplyDamage(vfx);
				}
				continue;
			}
			if (!um.grazed && dSq <= grazeR * grazeR) {
				um.grazed = true;
				AddCombo(2);
				progression_.AddScore(60);
				AdvanceProgression(1, 8.0f, vfx);
				vfx.Particles().SpawnBurst((playerX_ + um.x) * 0.5f, (playerY_ + um.y) * 0.5f, 18, 2.0f, 8.0f, 0.34f, 0xFFE058FFu, 1, 3.6f);
				ShowBanner("UNISON DODGE!", 0xFFE058FFu, 1.0f);
			}
		}
	}

	void ArenaGame::OnBeatStep(uint64_t step, VfxRenderer& vfx) noexcept {
		const uint64_t stepInBar = step & 15ull;
		if ((stepInBar & 3ull) == 0ull) {
			beatStepPulsePending_ = true;
		}

		// Count active entities in visible/approaching corridor to enforce clean 3:4 readability without stalls
		int activeOrbs = 0;
		for (const MelodicOrb& o : orbs_) {
			if (o.active && o.y > -2.5f) {
				++activeOrbs;
			}
		}
		int activeGates = 0;
		for (const RhythmGate& g : gates_) {
			if (g.active && !g.cleared && g.y > -2.5f) {
				++activeGates;
			}
		}
		int activeTunnels = 0;
		for (const DroneTunnel& t : tunnels_) {
			if (t.active && !t.completed && t.topY > -2.5f) {
				++activeTunnels;
			}
		}
		int activeShards = 0;
		for (const HazardShard& s : shards_) {
			if (s.active && s.y > -2.5f) {
				++activeShards;
			}
		}
		int activeCores = 0;
		bool hasBreakdownCore = false;
		for (const HarmonicCore& c : cores_) {
			if (c.active) {
				++activeCores;
				if (c.IsBreakdownCore()) {
					hasBreakdownCore = true;
				}
			}
		}
		int activeMines = 0;
		for (const PulseMine& m : mines_) {
			if (m.active) {
				++activeMines;
			}
		}
		int activePowerUps = 0;
		for (const PowerUpPickup& pu : powerUps_) {
			if (pu.active) {
				++activePowerUps;
			}
		}
		int activeBarriers = 0;
		for (const PhaseSweepBarrier& b : barriers_) {
			if (b.active && !b.shattered && !b.weaved && !b.hitPlayer && b.y > -2.5f) {
				++activeBarriers;
			}
		}
		int activeSentinels = 0;
		for (const SweepingSentinel& sen : sentinels_) {
			if (sen.active && sen.y > -2.5f) {
				++activeSentinels;
			}
		}
		int activeRails = 0;
		for (const BezierModRail& r : rails_) {
			if (r.active && !r.completed && r.p3.y > -2.5f) {
				++activeRails;
			}
		}

		const float scrollSpeed = ComputeScrollSpeed(bpm_);
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
		const float barrierWarnSec = std::clamp(beatSec, 0.38f, 0.62f);

		// 1. 20x Breakdown Bonus Round Phrasing (GoldPrism ribbons/clusters + HyperStar pickups + periodic PhaseSweepBarrier)
		if (progression_.inBreakdown) {
			if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) {
				if ((stepInBar & 3u) == 0u) {
					vfx.TriggerRailFlash(vfx.CurrentColorPalette().primaryRail, 0.45f + 0.40f * breakdownProgressDisplay_);
				}
				return;
			}

			if ((stepInBar % 3ull) == 0ull && activeOrbs < 14) {
				const float wave = std::sin(static_cast<float>(step) * 0.42f);
				const float ox = std::clamp(wave * (kArenaHalfW - 1.45f), -kArenaHalfW + 1.0f, kArenaHalfW - 1.0f);
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				const OrbTier ribbonTier = ((stepInBar % 9ull) == 6ull) ? OrbTier::Standard : OrbTier::GoldPrism;
				SpawnOrb(ox, kSpawnY, 0.0f, offset, 0, ribbonTier);

				if ((stepInBar == 0ull || stepInBar == 8ull) && activeOrbs < 12) {
					for (float side : { -1.0f, 1.0f }) {
						const float fx = std::clamp(ox + side * 1.05f, -kArenaHalfW + 0.85f, kArenaHalfW - 0.85f);
						const int fOff = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
						SpawnOrb(fx, kSpawnY + 0.45f, 0.0f, fOff, 0, OrbTier::GoldPrism);
					}
				}
			}
			if ((stepInBar == 6ull || stepInBar == 14ull) && activeOrbs < 16) {
				const float hx = std::clamp(std::cos(static_cast<float>(step) * 0.35f) * (kArenaHalfW - 1.85f), -kArenaHalfW + 1.2f, kArenaHalfW - 1.2f);
				const float weaveVx = ((step & 16ull) == 0ull ? 1.0f : -1.0f) * 1.45f;
				const int hOff = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(hx, kSpawnY + 0.25f, weaveVx, hOff, 0, OrbTier::HyperStar);
			}
			if ((stepInBar == 4ull || stepInBar == 12ull) && activeShards < 3 && activeBarriers == 0) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.25f);
				const float drift = (NextRand01() - 0.5f) * 1.8f;
				SpawnShard(sx, kSpawnY, drift, (NextRand01() > 0.5f ? 1.0f : -1.0f) * 3.0f);
			}
			if (stepInBar == 0ull && (step & 31ull) == 16ull && activeBarriers == 0) {
				SpawnPhaseSweepBarrier(barrierWarnSec);
				vfx.TriggerRailFlash(0xFF4878FFu, 0.70f);
			}
			if (stepInBar == 8ull && activeMines < 1 && (step & 31ull) == 0ull) {
				const float mx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.0f);
				SpawnPulseMine(mx, kSpawnY + 0.25f, (NextRand01() - 0.5f) * 1.1f);
			}
			return;
		}

		// 1B. Lock-In Rhythm-Build / Seamless Evolution Bridge: spawn progressive Build Gate Walls + sub-gates
		if (playMode_ == ArenaPlayMode::LockInBuild) {
			if (buildWallsSpawned_ < activeBuildTargetWalls_ && step >= nextBuildWallStep_) {
				++buildWallsSpawned_;
				SpawnBuildGateWallAuto(buildWallsSpawned_);
				nextBuildWallStep_ = step + (isEvolutionBridge_ ? 16ull : 20ull);
			}
			return;
		}

		++freeFlightSteps_;

		// 1C. Spawn Re-Lock Evolution Ring after ~18 bars of Free-Flight (or cleanly after 20x Breakdown)
		if ((relockRingPendingAfterBreakdown_ || freeFlightSteps_ >= nextRelockSpawnStep_) &&
			!relockRing_.active &&
			!specialSystem_.IsActive() &&
			!railLocked_ &&
			activeGates == 0 &&
			activeTunnels == 0 &&
			activeBarriers == 0 &&
			activeRails == 0) {
			relockRingPendingAfterBreakdown_ = false;
			nextRelockSpawnStep_ = freeFlightSteps_ + 192u;
			const float rx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.4f);
			SpawnReLockEvolutionRingAt(rx, kArenaHalfH - 1.2f);
			ShowBanner("EVOLUTION PORTAL", 0xFFD850FFu, 1.4f);
			nextPhraseStep_ = step + 10ull;
			return;
		}

		// Pause normal Free-Flight combat clutter during Metal/Symphonic Solo Ribbon specials
		if (specialSystem_.PauseNormalCombatClutter()) {
			return;
		}

		const bool pauseHazards = specialSystem_.PauseHazardSpawns();

		// 2. Balanced Free-Flight Phrase Scheduler (~1.25-2.0 beats breathing room, no dry lulls)
		if (step < nextPhraseStep_) {
			if (activeOrbs == 0 && activeGates == 0 && activeTunnels == 0 && activeRails == 0 && activeCores == 0 &&
				(stepInBar % 8ull) == 0ull) {
				const float trickleX = std::clamp(phraseDir_ * (1.1f + NextRand01() * 1.4f), -kArenaHalfW + 1.2f, kArenaHalfW - 1.2f);
				for (int i = 0; i < 2; ++i) {
					const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
					SpawnOrb(trickleX, kSpawnY + static_cast<float>(i) * (scrollSpeed * beatSec * 0.55f), 0.0f, offset, 0, OrbTier::Standard);
				}
				if (!pauseHazards && activeShards == 0) {
					SpawnShard(-trickleX * 0.85f, kSpawnY + 0.6f, 0.0f, phraseDir_ * 2.4f);
				}
			}
			return;
		}
		if (activeGates > 0 || activeTunnels > 0 || activeBarriers > 0 || activeRails > 0) {
			nextPhraseStep_ = step + 2ull;
			return;
		}

		++phraseCounter_;
		++phrasesSincePowerUp_;
		++phrasesSinceBarrier_;
		++phrasesSinceSpecialCore_;
		phraseDir_ = ((phraseCounter_ & 1u) == 0u) ? 1.0f : -1.0f;
		phraseCenterX_ = phraseDir_ * (1.2f + NextRand01() * 1.2f);

		// A. Prioritize Armored Breakdown Core cleanly in open space strictly at 20x
		if (!pauseHazards && progression_.CanSpawnBreakdownCore() && !hasBreakdownCore && activeCores == 0) {
			const float cx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.4f);
			SpawnTarget(cx, kSpawnY + 0.45f, TargetKind::BreakdownCore, true, 10);
			ShowBanner("BREAKDOWN CORE!", 0xFFE058FFu, 1.5f);
			nextPhraseStep_ = step + 10ull;
			return;
		}

		// A1. Spawn SpecialCore pickup periodically when Special Meter is not yet full
		if (!specialSystem_.IsReady() &&
			!specialSystem_.IsActive() &&
			specialSystem_.ActiveSpecialCoreCount() == 0 &&
			phrasesSinceSpecialCore_ >= 4u &&
			activeCores == 0) {
			phrasesSinceSpecialCore_ = 0u;
			const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.2f);
			specialSystem_.SpawnSpecialCore(sx, kSpawnY);
			nextPhraseStep_ = step + 8ull;
			return;
		}

		// A2. Frequent Glowing Red Chained BezierModRail (~every 10-14 bars of active Free-Flight)
		if (!pauseHazards &&
			freeFlightSteps_ >= nextRailSpawnStep_ &&
			!progression_.inBreakdown &&
			!unisonBreakActive_ &&
			!railLocked_ &&
			!hasBreakdownCore &&
			activeRails == 0 &&
			activeGates == 0 &&
			activeTunnels == 0 &&
			activeBarriers == 0) {
			const int groupId = AllocateChoiceGroup(true);
			SpawnBezierModRail(groupId);
			nextRailSpawnStep_ = freeFlightSteps_ + 160u + (phraseCounter_ % 3u) * 32u; // 10, 12, or 14 bars
			nextPhraseStep_ = step + 16ull;
			return;
		}

		// B. Deliberate Power-Up Window (isolated in open lane so player consciously chooses it)
		const bool lowShieldWindow = (shields_ <= 2 && phrasesSincePowerUp_ >= 3u);
		if (activePowerUps == 0 && activeCores == 0 && (phrasesSincePowerUp_ >= 5u || lowShieldWindow)) {
			phrasesSincePowerUp_ = 0u;
			PowerUpType puType = PowerUpType::Overclock;
			const float roll = NextRand01();
			if (lowShieldWindow || roll > 0.72f) {
				puType = PowerUpType::ShieldCell;
			} else if (roll > 0.38f) {
				puType = PowerUpType::PulseMagnet;
			}
			const float px = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.5f);
			SpawnPowerUp(px, kSpawnY, puType);
			nextPhraseStep_ = step + 8ull;
			return;
		}

		// C. Dash-Essential Full-Lane Phase Sweep Barrier (~every 4 phrases)
		if (!pauseHazards && phrasesSinceBarrier_ >= 4u && activeCores == 0 && activeMines == 0) {
			phrasesSinceBarrier_ = 0u;
			SpawnPhaseSweepBarrier(barrierWarnSec);
			vfx.TriggerRailFlash(0xFF4878FFu, 0.72f);
			const music::MidiNote warnPing = music::DegreeToMidi(activeKey_, chordDegree_ + 4, 5);
			audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, warnPing, 76u, 1u, music::GridDivision::Sixteenth);
			nextPhraseStep_ = step + 10ull;
			return;
		}

		// D. Balanced Alternating Musical Phrases (cleanly paired rhythmic streams + active hazards/targets)
		const float tunnelLen = std::clamp(scrollSpeed * beatSec * 3.4f, 3.0f, 4.4f);
		const int nextChord = kGateChordTargets[(phraseCounter_ + progression_.trackSection) % kGateChordTargets.size()];
		const int shardCap = (activeLayer_ >= 4u) ? 3 : 2;
		const int phraseKind = static_cast<int>(phraseCounter_ % 6u);

		switch (phraseKind) {
		case 0:
		case 2: {
			// Smooth Staggered 3/4-Gate Chord Progression Slalom Run
			const int groupId = AllocateChoiceGroup(false);
			SpawnStaggeredChordGates(groupId);
			const uint64_t gateCountSteps = (music::GetGenrePack(activeGenre_).Section(SongSectionForTrack(progression_.trackSection)).progression.length <= 3u) ? 14ull : 20ull;
			nextPhraseStep_ = step + gateCountSteps;
			break;
		}

		case 1: {
			const int groupId = AllocateChoiceGroup(true);
			const float mainX = std::clamp(phraseDir_ * 2.55f, -kArenaHalfW + 2.0f, kArenaHalfW - 2.0f);
			SpawnTunnel(mainX, kSpawnY, tunnelLen, 1.22f, nextChord, groupId);

			if (activeOrbs < 5) {
				const float orbBaseX = std::clamp(-phraseDir_ * 2.55f, -kArenaHalfW + 1.1f, kArenaHalfW - 1.1f);
				for (int i = 0; i < 3; ++i) {
					const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
					SpawnOrb(orbBaseX, kSpawnY + static_cast<float>(i) * (scrollSpeed * beatSec * 0.65f), 0.0f, offset, groupId, OrbTier::Standard);
				}
			}
			nextPhraseStep_ = step + 14ull;
			break;
		}

		case 3: {
			// Shootable Spotlight Trigger + paired 3-orb melodic stream & agile hazard
			if (!pauseHazards && activeCores == 0) {
				const float cx = std::clamp(phraseCenterX_ * 0.68f, -kArenaHalfW + 2.3f, kArenaHalfW - 2.3f);
				const uint32_t targetCycle = (phraseCounter_ / 6u) % 4u;
				TargetKind kind = TargetKind::ArpPrism;
				int hp = 4;
				bool octa = true;
				if (targetCycle == 1u) {
					kind = TargetKind::RiffFillNode;
					hp = 6;
					octa = false;
				} else if (targetCycle == 2u) {
					kind = TargetKind::HeavyJuggernaut;
					hp = 7;
					octa = false;
				} else if (targetCycle == 3u) {
					kind = TargetKind::UnisonBreakCore;
					hp = 5;
					octa = true;
				}
				SpawnTarget(cx, kSpawnY + 0.35f, kind, octa, hp);
			}
			if (activeOrbs < 4) {
				const float orbX = std::clamp(-phraseDir_ * 2.55f, -kArenaHalfW + 1.2f, kArenaHalfW - 1.2f);
				for (int i = 0; i < 3; ++i) {
					const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
					SpawnOrb(orbX, kSpawnY + 0.4f + static_cast<float>(i) * (scrollSpeed * beatSec * 0.58f), 0.0f, offset, 0, OrbTier::Standard);
				}
			}
			if (!pauseHazards && activeSentinels == 0 && (phraseCounter_ % 12u) == 3u) {
				const float anchorX = std::clamp(-phraseDir_ * 1.6f, -kArenaHalfW + 2.4f, kArenaHalfW - 2.4f);
				SpawnSweepingSentinel(anchorX, kSpawnY + 1.1f, 2.0f, NextRand01() * kTwoPi, 0.88f);
			} else if (!pauseHazards && activeShards < shardCap) {
				const float sx = std::clamp(-phraseDir_ * 3.1f, -kArenaHalfW + 1.0f, kArenaHalfW - 1.0f);
				SpawnShard(sx, kSpawnY + 0.8f, 0.0f, phraseDir_ * 2.6f);
			}
			nextPhraseStep_ = step + 10ull;
			break;
		}

		case 4: {
			// Drone Tunnel + flanking standard melodic stream (BezierModRails run on 10-14 bar cadence above)
			const int groupId = AllocateChoiceGroup(true);
			const float mainX = std::clamp(-phraseDir_ * 2.35f, -kArenaHalfW + 2.0f, kArenaHalfW - 2.0f);
			SpawnTunnel(mainX, kSpawnY, tunnelLen, 1.22f, nextChord, groupId);
			if (activeOrbs < 4) {
				const float orbX = std::clamp(phraseDir_ * 2.45f, -kArenaHalfW + 1.1f, kArenaHalfW - 1.1f);
				for (int i = 0; i < 3; ++i) {
					const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
					SpawnOrb(orbX, kSpawnY + static_cast<float>(i) * (scrollSpeed * beatSec * 0.60f), 0.0f, offset, groupId, OrbTier::Standard);
				}
			}
			nextPhraseStep_ = step + 14ull;
			break;
		}

		case 5:
		default: {
			// Crisp 3-orb melodic curve + paired SweepingSentinel / PulseMine / Shard
			if (activeOrbs < 5) {
				for (int i = 0; i < 3; ++i) {
					const float ox = std::clamp(-phraseDir_ * 1.4f + phraseDir_ * static_cast<float>(i) * 1.35f, -kArenaHalfW + 1.0f, kArenaHalfW - 1.0f);
					const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
					SpawnOrb(ox, kSpawnY + static_cast<float>(i) * (scrollSpeed * beatSec * 0.60f), 0.0f, offset, 0, OrbTier::Standard);
				}
			}
			if (!pauseHazards && activeSentinels == 0 && ((phraseCounter_ / 6u) % 2u == 1u)) {
				const float anchorX = std::clamp(-phraseDir_ * 1.2f, -kArenaHalfW + 2.5f, kArenaHalfW - 2.5f);
				SpawnSweepingSentinel(anchorX, kSpawnY + 1.0f, 2.35f, NextRand01() * kTwoPi, 0.90f);
			} else if (!pauseHazards && activeMines == 0 && ((phraseCounter_ / 6u) % 2u == 0u)) {
				const float mx = std::clamp(-phraseDir_ * 2.3f, -kArenaHalfW + 1.8f, kArenaHalfW - 1.8f);
				SpawnPulseMine(mx, kSpawnY + 1.2f, phraseDir_ * 0.75f);
			} else if (!pauseHazards && activeShards < shardCap) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.3f);
				SpawnShard(sx, kSpawnY + 1.1f, 0.0f, -2.6f);
			}
			nextPhraseStep_ = step + 8ull;
			break;
		}
		}

		// E. Free-Flight Arcade Enemy Waves (SwarmDrone, FlankSkimmer, BeatTurret) scaled gently with evolutionCount_
		const int activeEnemyCount = enemies_.ActiveEnemyCount();
		if (!pauseHazards && activeEnemyCount <= 4) {
			const int waveKind = static_cast<int>(phraseCounter_ % 3u);
			if (waveKind == 0) {
				const int swarmSize = std::clamp(3 + (evolutionCount_ / 2), 3, 5);
				const int droneHp = (evolutionCount_ >= 3) ? 2 : 1;
				const bool flankArc = ((phraseCounter_ & 1u) != 0u);
				const float cx = std::clamp(phraseDir_ * (1.2f + NextRand01() * 1.6f), -kArenaHalfW + 2.2f, kArenaHalfW - 2.2f);
				enemies_.SpawnSwarmFormation(swarmSize, cx, kSpawnY + 0.35f, droneHp, flankArc);
			} else if (waveKind == 1) {
				const int skimmerHp = (evolutionCount_ >= 2) ? 3 : 2;
				const float sx = (NextRand01() > 0.5f ? 1.0f : -1.0f) * (kArenaHalfW - 1.05f);
				enemies_.SpawnFlankSkimmer(sx, kSpawnY + 0.25f, skimmerHp);
				if (evolutionCount_ >= 2 && activeEnemyCount <= 2) {
					enemies_.SpawnFlankSkimmer(-sx, kSpawnY + 0.95f, skimmerHp);
				}
			} else {
				if (enemies_.CountByType(EnemyType::BeatTurret) == 0) {
					const int turretHp = (evolutionCount_ >= 2) ? 5 : 4;
					const float tx = std::clamp(-phraseDir_ * (1.1f + NextRand01() * 1.8f), -kArenaHalfW + 1.4f, kArenaHalfW - 1.4f);
					const float hoverY = 3.6f + NextRand01() * 1.4f;
					enemies_.SpawnBeatTurret(tx, kSpawnY + 0.30f, turretHp, hoverY);
				} else {
					enemies_.SpawnSwarmFormation(3, -phraseCenterX_, kSpawnY + 0.35f, 1, false);
				}
			}
		}
	}

	void ArenaGame::SpawnProjectile(float x,
									float y,
									float dirX,
									float dirY,
									int damage,
									float speed,
									bool beatSynced,
									bool overclocked,
									bool piercing) noexcept {
		for (Projectile& p : projectiles_) {
			if (!p.active) {
				p.x = x;
				p.y = y;
				p.vx = dirX * speed;
				p.vy = dirY * speed;
				p.life = 1.4f;
				p.damage = damage;
				p.pierceRemaining = piercing ? 2 : 0;
				p.beatSynced = beatSynced;
				p.overclocked = overclocked;
				p.piercing = piercing;
				p.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnOrb(float x, float y, float vx, int scaleOffset, int choiceGroupId, OrbTier tier) noexcept {
		for (MelodicOrb& o : orbs_) {
			if (!o.active) {
				o.x = x;
				o.y = y;
				o.vx = vx;
				o.spin = 0.0f;
				o.scaleOffset = scaleOffset;
				o.choiceGroupId = choiceGroupId;
				o.tier = tier;
				o.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnGate(float centerX,
							  float y,
							  float gapHalfW,
							  int targetChordDegree,
							  int choiceGroupId,
							  int seqGroupId,
							  int seqStepIndex,
							  int seqTotalSteps,
							  uint32_t accentColor) noexcept {
		for (RhythmGate& g : gates_) {
			if (!g.active) {
				g.centerX = centerX;
				g.y = y;
				g.gapHalfW = gapHalfW;
				g.targetChordDegree = targetChordDegree;
				g.choiceGroupId = choiceGroupId;
				g.seqGroupId = seqGroupId;
				g.seqStepIndex = seqStepIndex;
				g.seqTotalSteps = seqTotalSteps;
				g.accentColor = accentColor;
				g.cleared = false;
				g.hitPylon = false;
				g.missedEvaluated = false;
				g.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnStaggeredChordGates(int choiceGroupId) noexcept {
		const music::GenrePack& pack = music::GetGenrePack(activeGenre_);
		const music::ChordProgression& prog = pack.Section(SongSectionForTrack(progression_.trackSection)).progression;
		const int count = (prog.length <= 3u) ? 3 : 4;
		const int seqId = AllocateGateSequence(count);

		const float scrollSpeed = ComputeScrollSpeed(bpm_);
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
		// Smooth 2.25-beat vertical spacing between consecutive gates
		const float staggerY = scrollSpeed * beatSec * 2.25f;
		constexpr float kGateGapHalfW = 1.48f;
		constexpr float kMaxGateX = kArenaHalfW - 1.92f;

		// Max horizontal step <= 2.40f (~19.5% of 12.3 lane width) for silky musical slalom
		const std::array<float, 4> slalom3 = { -1.95f * phraseDir_, 0.0f, 1.95f * phraseDir_, 0.0f };
		const std::array<float, 4> slalom4Diag = { -2.40f * phraseDir_, -0.80f * phraseDir_, 0.80f * phraseDir_, 2.40f * phraseDir_ };
		const std::array<float, 4> slalom4Wave = { -1.80f * phraseDir_, 0.0f, 1.80f * phraseDir_, 0.0f };
		const bool useWave4 = ((phraseCounter_ & 2u) != 0u);

		for (int i = 0; i < count; ++i) {
			const float rawX = (count == 3)
				? slalom3[static_cast<size_t>(i)]
				: (useWave4 ? slalom4Wave[static_cast<size_t>(i)] : slalom4Diag[static_cast<size_t>(i)]);
			const float gx = std::clamp(rawX, -kMaxGateX, kMaxGateX);
			const float gy = kSpawnY + static_cast<float>(i) * staggerY;
			const int degree = static_cast<int>(prog.DegreeAt(static_cast<uint32_t>(i)));
			const uint32_t col = kGateStepColors[static_cast<size_t>(i) % kGateStepColors.size()];
			SpawnGate(gx, gy, kGateGapHalfW, degree, choiceGroupId, seqId, i, count, col);
		}
	}

	void ArenaGame::SpawnPhaseSweepBarrier(float warningDurationSec) noexcept {
		// Randomize open gap (~22-26% of 3:4 lane width = 0.22-0.26 * (2 * kArenaHalfW)), clamped safely away from outer walls
		const float gapHalfW = kArenaHalfW * (0.22f + NextRand01() * 0.04f);
		const float maxCenter = std::max(0.0f, kArenaHalfW - gapHalfW - 1.15f);
		const float gapCenterX = (NextRand01() * 2.0f - 1.0f) * maxCenter;
		SpawnPhaseSweepBarrierImmediate(kArenaHalfH - 0.15f, warningDurationSec, gapCenterX, gapHalfW);
	}

	void ArenaGame::SpawnTunnel(float centerX, float bottomY, float length, float halfWidth, int chordDegree, int choiceGroupId) noexcept {
		for (DroneTunnel& t : tunnels_) {
			if (!t.active) {
				t.centerX = centerX;
				t.bottomY = bottomY;
				t.topY = bottomY + length;
				t.halfWidth = halfWidth;
				t.length = length;
				t.distanceRidden = 0.0f;
				t.scoreTickAccum = 0.0f;
				t.sparkAccum = 0.0f;
				t.chordDegree = chordDegree;
				t.choiceGroupId = choiceGroupId;
				t.playerInside = false;
				t.completed = false;
				t.missedEvaluated = false;
				t.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnShard(float x, float y, float vx, float rotSpeed, float scrollSpeedMul) noexcept {
		for (HazardShard& s : shards_) {
			if (!s.active) {
				s.x = x;
				s.y = y;
				s.vx = vx;
				s.rot = 0.0f;
				s.rotSpeed = rotSpeed;
				s.scrollSpeedMul = scrollSpeedMul;
				s.hp = 2;
				s.grazed = false;
				s.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnTarget(float x, float y, TargetKind kind, bool octahedron, int hp) noexcept {
		if (kind == TargetKind::BreakdownCore && !progression_.CanSpawnBreakdownCore()) {
			return;
		}
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				c.x = x;
				c.y = y;
				c.rotX = 0.3f;
				c.rotY = 0.5f;
				c.hp = hp;
				c.maxHp = hp;
				c.isOctahedron = octahedron;
				c.kind = kind;
				c.hitFlash = 0.0f;
				c.grazed = false;
				c.dashRammed = false;
				c.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnPulseMine(float x, float y, float vx, float scrollSpeedMul) noexcept {
		for (PulseMine& m : mines_) {
			if (!m.active) {
				m.x = x;
				m.y = y;
				m.vx = vx;
				m.rotX = 0.2f;
				m.rotY = 0.4f;
				m.hitFlash = 0.0f;
				m.scrollSpeedMul = scrollSpeedMul;
				m.hp = 2;
				m.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnSweepingSentinel(float anchorX,
										  float y,
										  float sweepAmp,
										  float phaseOffset,
										  float scrollSpeedMul) noexcept {
		for (SweepingSentinel& sen : sentinels_) {
			if (!sen.active) {
				sen.anchorX = std::clamp(anchorX, -kArenaHalfW + 1.2f, kArenaHalfW - 1.2f);
				sen.y = y;
				sen.sweepAmp = std::max(0.4f, sweepAmp);
				sen.phaseOffset = phaseOffset;
				sen.scrollSpeedMul = scrollSpeedMul;
				const float initialX = EvaluateSentinelSweepX(sen.anchorX, sen.sweepAmp, sen.phaseOffset, static_cast<float>(sentinelBeatClock_), kArenaHalfW - 0.85f);
				sen.x = initialX;
				sen.prevX = initialX;
				sen.hitFlash = 0.0f;
				sen.hp = 2;
				sen.grazed = false;
				sen.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnBezierModRail(int choiceGroupId) noexcept {
		const float scrollSpeed = ComputeScrollSpeed(bpm_);
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
		const int segmentCount = ((phraseCounter_ & 1u) == 0u) ? 2 : 3;

		std::array<int, 3> slots{ -1, -1, -1 };
		int found = 0;
		for (size_t i = 0; i < rails_.size() && found < segmentCount; ++i) {
			if (!rails_[i].active) {
				slots[static_cast<size_t>(found++)] = static_cast<int>(i);
			}
		}
		if (found < segmentCount) {
			return;
		}

		// Fast (~2.1x-2.3x speed, ~0.65-0.85 bars per segment) connected 2- or 3-segment chain with 2.5x wider open-space gaps
		const float segLen0 = std::clamp(scrollSpeed * beatSec * 4.4f, 4.2f, 5.6f);
		const float segLenChain = std::clamp(scrollSpeed * beatSec * 2.2f, 2.0f, 3.0f);
		const float gapY = std::clamp(scrollSpeed * beatSec * 2.65f, 3.55f, 4.40f);
		const float safeMaxX = kArenaHalfW - 1.45f;
		const float travelSec = std::clamp(beatSec * 3.0f, 0.72f, 1.35f);
		const float speedT = std::clamp(1.0f / travelSec, 1.18f, 1.72f);
		const int cid = nextRailChainId_++;

		float prevExitX = (NextRand01() > 0.5f ? 1.0f : -1.0f) * (1.2f + NextRand01() * 1.4f);
		prevExitX = std::clamp(prevExitX, -safeMaxX, safeMaxX);
		float curY0 = kSpawnY;

		for (int s = 0; s < segmentCount; ++s) {
			const float dir = (s == 0)
				? ((((s + static_cast<int>(phraseCounter_)) & 1) == 0) ? 1.0f : -1.0f)
				: ((prevExitX >= 0.0f) ? -1.0f : 1.0f);
			const float x0 = (s == 0)
				? prevExitX
				: std::clamp(prevExitX + dir * (2.60f + NextRand01() * 1.40f), -safeMaxX, safeMaxX);
			const float x3 = std::clamp(dir * (1.3f + NextRand01() * 1.8f), -safeMaxX, safeMaxX);
			const float x1 = std::clamp(x0 + dir * (1.8f + NextRand01() * 0.9f), -safeMaxX, safeMaxX);
			const float x2 = std::clamp(x3 - dir * (1.8f + NextRand01() * 0.9f), -safeMaxX, safeMaxX);
			const float segLen = (s == 0) ? segLen0 : segLenChain;
			const float y0 = curY0;
			const float y3 = y0 + segLen;
			curY0 = y3 + gapY;

			BezierModRail& r = rails_[static_cast<size_t>(slots[static_cast<size_t>(s)])];
			r.p0 = BezierPoint2D{ x0, y0 };
			r.p1 = BezierPoint2D{ x1, y0 + segLen * 0.34f };
			r.p2 = BezierPoint2D{ x2, y0 + segLen * 0.68f };
			r.p3 = BezierPoint2D{ x3, y3 };
			r.riderT = 0.0f;
			r.riderSpeedT = speedT;
			r.scoreTickAccum = 0.0f;
			r.sparkAccum = 0.0f;
			r.choiceGroupId = choiceGroupId;
			r.chainId = cid;
			r.chainIndex = s;
			r.chainTotal = segmentCount;
			r.nextRailSlot = (s + 1 < segmentCount) ? slots[static_cast<size_t>(s + 1)] : -1;
			r.playerLocked = false;
			r.completed = false;
			r.active = true;
			prevExitX = x3;

			// Single clearable hazard along curve so riding stays intense while shooting freely
			const BezierPoint2D h1 = EvalCubicBezier(r.p0, r.p1, r.p2, r.p3, 0.56f);
			if ((s & 1) == 0) {
				SpawnSweepingSentinel(h1.x, h1.y, 1.25f, NextRand01() * kTwoPi, 1.0f);
			} else {
				SpawnShard(h1.x, h1.y, 0.0f, dir * 3.0f, 1.0f);
			}
		}
	}

	void ArenaGame::SpawnPowerUp(float x, float y, PowerUpType type) noexcept {
		for (PowerUpPickup& pu : powerUps_) {
			if (!pu.active) {
				pu.x = x;
				pu.y = y;
				pu.spin = 0.0f;
				pu.type = type;
				pu.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnAfterimage(float x, float y, float angle, bool beatSynced) noexcept {
		for (DashAfterimage& g : afterimages_) {
			if (!g.active) {
				g.x = x;
				g.y = y;
				g.angle = angle;
				g.age = 0.0f;
				g.lifetime = beatSynced ? 0.32f : 0.22f;
				g.beatSynced = beatSynced;
				g.active = true;
				return;
			}
		}
	}

	void ArenaGame::Render(Framebuffer& fb,
						   Depthbuffer& db,
						   VfxRenderer& vfx,
						   const audio::AudioTelemetry& telemetry,
						   float elapsedSeconds) const noexcept {
		// 1. Phosphor trail decay + clear Depthbuffer before solid 3D meshes
		const float trailDecay = progression_.inBreakdown
			? ((lastBreakdownPhase_ == audio::kBreakdownPhaseDrop) ? 0.90f : 0.86f)
			: 0.84f;
		vfx.BeginFrame(fb, db, trailDecay);

		// 2. Full-height procedural visualizer wings, reactive depth corridor & glowing 3:4 rails
		vfx.RenderBackdrop(fb, telemetry, damageFlash_, beatDashFlash_);

		const float beatDecay = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 3.0f);
		const LayerPalette pal = vfx.CurrentPalette();
		const LaneRect lane = vfx.CurrentLaneRect();

		// 2A. Lock-In Rhythm-Build Horizontal Rail & Progressive Build Gate Walls (BUILD 1/6..6/6)
		if (playMode_ == ArenaPlayMode::LockInBuild && !progression_.inBreakdown) {
			math::Vec3f railL{}, railR{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ -kArenaHalfW + 0.2f, kLockInRailY, 0.0f }, railL) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ kArenaHalfW - 0.2f, kLockInRailY, 0.0f }, railR)) {
				const uint32_t lockRailCol = LerpColor(pal.primary, 0xFFFFFFFFu, 0.25f + 0.45f * beatDecay);
				DrawLineClippedRect(fb, railL.x, railL.y, railR.x, railR.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, lockRailCol, true);
				DrawLineClippedRect(fb, railL.x, railL.y - 3.0f, railR.x, railR.y - 3.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(lockRailCol, 0.42f), true);
				DrawLineClippedRect(fb, railL.x, railL.y + 3.0f, railR.x, railR.y + 3.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(lockRailCol, 0.42f), true);
			}

			for (const BuildGateWall& w : buildWalls_) {
				if (!w.active || w.y > kArenaHalfH + 1.2f || w.y < -kArenaHalfH - 1.2f) {
					continue;
				}
			math::Vec3f wL{}, wR{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ -kArenaHalfW, w.y, 0.0f }, wL) ||
				!vfx.Camera().WorldToScreen(math::Vec3f{ kArenaHalfW, w.y, 0.0f }, wR)) {
				continue;
			}
			const float sy = std::clamp(wL.y, static_cast<float>(lane.top + 8), static_cast<float>(lane.bottom - 8));
			const float sx0 = static_cast<float>(lane.left + 2);
			const float sx1 = static_cast<float>(lane.right - 2);

			// Partial-width polyrhythmic sub-gates: sleek pass-through bracket ONLY on the active rhythm half
			if (w.wallKind != BuildWallKind::FullDownbeat) {
				math::Vec3f pL{}, pR{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ w.spanMinX, w.y, 0.0f }, pL) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ w.spanMaxX, w.y, 0.0f }, pR)) {
					const float gx0 = std::clamp(pL.x, sx0 + 6.0f, sx1 - 24.0f);
					const float gx1 = std::clamp(pR.x, gx0 + 18.0f, sx1 - 6.0f);
					const bool isFlourishSub = (w.wallKind == BuildWallKind::PartialLeadFlourishSub);
					const bool isComplexSub = (w.wallKind == BuildWallKind::PartialComplexSub);
					const float flourishPulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 10.0f);
					const uint32_t subCol = w.resolved
						? 0x48FF9CFFu
						: (isFlourishSub
							? LerpColor(0xFFD048FFu, 0xD060FFFFu, flourishPulse)
							: (isComplexSub ? 0xFFD850FFu : 0x38E8FFFFu));
					const uint32_t brCol = LerpColor(subCol, 0xFFFFFFFFu, 0.25f + 0.45f * beatDecay);
					const bool isCompactCluster = (w.clusterTotal > 1u);
					const float armH = isCompactCluster ? 6.0f : 9.0f;
					DrawLineClippedRect(fb, gx0, sy, gx1, sy, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(subCol, isFlourishSub ? 0.90f : 0.72f), true);
					DrawLineClippedRect(fb, gx0, sy - armH, gx0, sy + armH, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, brCol, true);
					DrawLineClippedRect(fb, gx1, sy - armH, gx1, sy + armH, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, brCol, true);
					DrawDiamond2D(fb, static_cast<int>(gx0), static_cast<int>(sy), isFlourishSub ? 5 : 3, brCol, true);
					DrawDiamond2D(fb, static_cast<int>(gx1), static_cast<int>(sy), isFlourishSub ? 5 : 3, brCol, true);
					const char* roleLbl = (w.laneMidiNotes[0] > 0u)
						? music::TheoryComposer::GateRoleLabel(w.laneRoles[0])
						: (isFlourishSub ? "FLOURISH" : (isComplexSub ? "TRIPLET" : "PULSE"));
					if (isCompactCluster) {
						std::array<char, 20> cBuf{};
						if (w.clusterIndex == 0u) {
							std::snprintf(cBuf.data(), cBuf.size(), "%s 1/%u", roleLbl, static_cast<unsigned>(w.clusterTotal));
						} else {
							std::snprintf(cBuf.data(), cBuf.size(), "%u/%u", static_cast<unsigned>(w.clusterIndex + 1u), static_cast<unsigned>(w.clusterTotal));
						}
						const int subW = MeasurePixelTextWidth(cBuf.data(), 1);
						DrawPixelTextShadowed(fb, static_cast<int>(0.5f * (gx0 + gx1)) - subW / 2, static_cast<int>(sy) - 11, cBuf.data(), 1, subCol, true);
					} else {
						const int subW = MeasurePixelTextWidth(roleLbl, 1);
						DrawPixelTextShadowed(fb, static_cast<int>(0.5f * (gx0 + gx1)) - subW / 2, static_cast<int>(sy) - 14, roleLbl, 1, subCol, true);
					}
				}
				continue;
			}

			// Collect and sort active lane spans in screen X for Full Downbeat Walls
			struct ScreenGap {
				float x0 = 0.0f;
				float x1 = 0.0f;
				uint32_t col = 0x38E8FFFFu;
				const char* tag = "SAFE";
			};
			std::array<ScreenGap, 3> gaps{};
			int gapCount = 0;
			for (int i = 0; i < w.laneCount && i < 3; ++i) {
				const BuildWallLane& gl = w.lanes[static_cast<size_t>(i)];
				if (!gl.active) {
					continue;
				}
				math::Vec3f gL{}, gR{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ gl.centerX - gl.halfWidth, w.y, 0.0f }, gL) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ gl.centerX + gl.halfWidth, w.y, 0.0f }, gR)) {
					ScreenGap sg{};
					sg.x0 = std::clamp(gL.x, sx0 + 6.0f, sx1 - 18.0f);
					sg.x1 = std::clamp(gR.x, sg.x0 + 12.0f, sx1 - 6.0f);
					if (gl.kind == BuildGateLaneKind::Complex) {
						sg.col = 0xFFD850FFu;
						sg.tag = (w.laneMidiNotes[static_cast<size_t>(i)] > 0u)
							? music::TheoryComposer::GateRoleLabel(w.laneRoles[static_cast<size_t>(i)])
							: "COMPLEX";
					} else if (gl.kind == BuildGateLaneKind::ChordShift) {
						sg.col = 0xB858FFFFu;
						sg.tag = "CHORD";
					} else if (gl.kind == BuildGateLaneKind::LeadFlourish) {
						const float fPulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 11.0f);
						sg.col = LerpColor(0xFFD048FFu, 0xD060FFFFu, fPulse);
						sg.tag = "FLOURISH";
					} else {
						sg.col = 0x38E8FFFFu;
						sg.tag = (w.laneMidiNotes[static_cast<size_t>(i)] > 0u)
							? music::TheoryComposer::GateRoleLabel(w.laneRoles[static_cast<size_t>(i)])
							: "SAFE";
					}
					gaps[static_cast<size_t>(gapCount++)] = sg;
				}
			}
			std::sort(gaps.begin(), gaps.begin() + gapCount, [](const ScreenGap& a, const ScreenGap& b) {
				return a.x0 < b.x0;
			});

			const uint32_t solidCol = w.resolved
				? (w.passedCleanly ? 0x48FF9CFFu : 0xFF3448FFu)
				: LerpColor(0xFF3458FFu, 0xFFE078FFu, 0.25f + 0.35f * beatDecay);
			auto drawWallSpan = [&](float xA, float xB) {
				if (xB <= xA + 3.0f) {
					return;
				}
				DrawLineClippedRect(fb, xA, sy, xB, sy, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, solidCol, true);
				DrawLineClippedRect(fb, xA, sy - 3.0f, xB, sy - 3.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(solidCol, 0.60f), true);
				DrawLineClippedRect(fb, xA, sy + 3.0f, xB, sy + 3.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(solidCol, 0.60f), true);
			};

			float cursorX = sx0;
			for (int i = 0; i < gapCount; ++i) {
				const ScreenGap& sg = gaps[static_cast<size_t>(i)];
				drawWallSpan(cursorX, sg.x0);
				cursorX = std::max(cursorX, sg.x1);

				// Glowing brackets + color-coded lane tag
				const uint32_t brCol = LerpColor(sg.col, 0xFFFFFFFFu, 0.30f + 0.45f * beatDecay);
				DrawLineClippedRect(fb, sg.x0, sy - 11.0f, sg.x0, sy + 11.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, brCol, true);
				DrawLineClippedRect(fb, sg.x1, sy - 11.0f, sg.x1, sy + 11.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, brCol, true);
				DrawDiamond2D(fb, static_cast<int>(sg.x0), static_cast<int>(sy), 4, brCol, true);
				DrawDiamond2D(fb, static_cast<int>(sg.x1), static_cast<int>(sy), 4, brCol, true);
				const int tagW = MeasurePixelTextWidth(sg.tag, 1);
				const int gMidX = static_cast<int>(0.5f * (sg.x0 + sg.x1));
				DrawPixelTextShadowed(fb, gMidX - tagW / 2, static_cast<int>(sy) - 15, sg.tag, 1, sg.col, true);
			}
			drawWallSpan(cursorX, sx1);

			std::array<char, 16> wBuf{};
			std::snprintf(wBuf.data(), wBuf.size(), isEvolutionBridge_ ? "BRIDGE %d/%d" : "BUILD %d/%d", w.wallNumber, activeBuildTargetWalls_);
			const int wTagW = MeasurePixelTextWidth(wBuf.data(), 1);
			DrawPixelTextShadowed(fb, lane.left + 14, static_cast<int>(sy) + 8, wBuf.data(), 1, 0xE8F8FFFFu, true);
			DrawPixelTextShadowed(fb, lane.right - 14 - wTagW, static_cast<int>(sy) + 8, wBuf.data(), 1, 0xE8F8FFFFu, true);
			}
		}

		// 2A-2. Re-Lock Evolution Ring (Compact Drifting & Bouncing Golden/Cyan Portal with Lifespan Fade)
		if (relockRing_.active && relockRing_.y <= kArenaHalfH + 1.2f && relockRing_.y >= -kArenaHalfH - 1.2f) {
			const float remLife = std::max(0.0f, relockRing_.lifetime - relockRing_.age);
			const float fade = std::clamp(remLife / 1.6f, 0.0f, 1.0f);
			const float blinkFreq = (remLife <= 1.0f) ? 14.0f : 7.0f;
			const bool blinkVisible = (remLife > 2.0f) || ((static_cast<int>(elapsedSeconds * blinkFreq) % 2) == 0);
			math::Vec3f rScr{}, rEdge{};
			if (blinkVisible &&
				vfx.Camera().WorldToScreen(math::Vec3f{ relockRing_.x, relockRing_.y, 0.0f }, rScr) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ relockRing_.x + relockRing_.radius, relockRing_.y, 0.0f }, rEdge)) {
				const float rPx = std::clamp(std::abs(rEdge.x - rScr.x), 16.0f, 44.0f) + beatDecay * 4.5f;
				const float p01 = 0.5f + 0.5f * std::sin(relockRing_.pulse);
				const uint32_t portalCol = ScaleColor(LerpColor(0x38E8FFFFu, 0xFFD850FFu, p01), fade);
				DrawCircle2D(fb, rScr.x, rScr.y, rPx, 24, portalCol, true);
				DrawCircle2D(fb, rScr.x, rScr.y, rPx * 0.72f, 20, ScaleColor(0xFFFFFFFFu, fade), true);
				DrawDiamond2D(fb, static_cast<int>(rScr.x), static_cast<int>(rScr.y), 8, portalCol, true);
				const char* evLbl = "EVOLVE";
				const int evW = MeasurePixelTextWidth(evLbl, 1);
				DrawPixelTextShadowed(fb, static_cast<int>(rScr.x) - evW / 2, static_cast<int>(rScr.y - rPx - 12.0f), evLbl, 1, ScaleColor(0xFFD850FFu, fade), true);
			}
		}

		// 2B. Drone Tunnel Gates (snappy glowing vertical corridors with pulsed energy cross-beams)
		for (const DroneTunnel& t : tunnels_) {
			if (!t.active) {
				continue;
			}
			const float visBottom = std::max(t.bottomY, -kArenaHalfH);
			const float visTop = std::min(t.topY, kArenaHalfH);
			if (visTop <= visBottom) {
				continue;
			}

			const float ratio = std::clamp(t.distanceRidden / std::max(0.5f, t.length), 0.0f, 1.0f);
			uint32_t wallCol = t.completed
				? 0x64FFB8FFu
				: (t.playerInside
					? LerpColor(0x48F8FFFFu, 0xFFFFFFFFu, 0.35f + 0.45f * beatDecay)
					: LerpColor(0x289CD8FFu, 0x48F8FFFFu, 0.30f + 0.45f * beatDecay));
			const uint32_t glowCol = ScaleColor(wallCol, t.playerInside ? 0.65f : 0.38f);

			math::Vec3f lb{}, lt{}, rb{}, rt{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX - t.halfWidth, visBottom, 0.0f }, lb) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX - t.halfWidth, visTop, 0.0f }, lt) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX + t.halfWidth, visBottom, 0.0f }, rb) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX + t.halfWidth, visTop, 0.0f }, rt)) {
				DrawLineClippedRect(fb, lb.x, lb.y, lt.x, lt.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, wallCol, true);
				DrawLineClippedRect(fb, lb.x - 2.0f, lb.y, lt.x - 2.0f, lt.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);
				DrawLineClippedRect(fb, rb.x, rb.y, rt.x, rt.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, wallCol, true);
				DrawLineClippedRect(fb, rb.x + 2.0f, rb.y, rt.x + 2.0f, rt.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);

				DrawLineClippedRect(fb, lb.x, lb.y, rb.x, rb.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(wallCol, 0.75f), true);
				DrawLineClippedRect(fb, lt.x, lt.y, rt.x, rt.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(wallCol, 0.75f), true);
			}

			const float beamStep = 0.95f;
			const float firstOffset = std::fmod(std::max(0.0f, visBottom - t.bottomY), beamStep);
			for (float wy = visBottom + (beamStep - firstOffset); wy < visTop; wy += beamStep) {
				math::Vec3f sl{}, sr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX - t.halfWidth + 0.10f, wy, 0.0f }, sl) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX + t.halfWidth - 0.10f, wy, 0.0f }, sr)) {
					const float pulse = 0.5f + 0.5f * std::sin(wy * 2.2f - elapsedSeconds * 9.0f);
					const uint32_t beamCol = ScaleColor(t.playerInside ? 0xB8FFFFFFu : wallCol, 0.25f + 0.45f * pulse + 0.25f * beatDecay);
					DrawLineClippedRect(fb, sl.x, sl.y, sr.x, sr.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, beamCol, true);
				}
			}

			if (ratio > 0.02f && !t.completed) {
				const float fillTop = std::min(visTop, visBottom + (visTop - visBottom) * std::clamp(ratio / 0.62f, 0.0f, 1.0f));
				math::Vec3f fl0{}, fl1{}, fr0{}, fr1{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX - t.halfWidth - 0.12f, visBottom, 0.0f }, fl0) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX - t.halfWidth - 0.12f, fillTop, 0.0f }, fl1) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX + t.halfWidth + 0.12f, visBottom, 0.0f }, fr0) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ t.centerX + t.halfWidth + 0.12f, fillTop, 0.0f }, fr1)) {
					DrawLineClippedRect(fb, fl0.x, fl0.y, fl1.x, fl1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, 0xFFD850FFu, true);
					DrawLineClippedRect(fb, fr0.x, fr0.y, fr1.x, fr1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, 0xFFD850FFu, true);
				}
			}
		}

		// 2C. BezierModRail — Crisp Slim Glowing Crimson-Red Lock-On Modulation Curves
		for (const BezierModRail& r : rails_) {
			if (!r.active) {
				continue;
			}
			const uint32_t coreCol = r.completed
				? 0x64FFB8FFu
				: (r.playerLocked
					? LerpColor(0xFF2E38FFu, 0xFFF2C8FFu, 0.35f + 0.45f * beatDecay)
					: LerpColor(0xFF1828FFu, 0xFF5838FFu, 0.35f + 0.45f * beatDecay));
			const uint32_t innerGlowCol = r.playerLocked
				? LerpColor(0xFF3824FFu, 0xFFAA44FFu, 0.45f)
				: LerpColor(0xE81424FFu, 0xFF4030FFu, 0.35f + 0.35f * beatDecay);
			const uint32_t outerCrimsonCol = ScaleColor(0xB80A1CFFu, r.playerLocked ? 0.78f : 0.62f);
			constexpr int kRailSegs = 28;
			for (int seg = 0; seg < kRailSegs; ++seg) {
				const float t0 = static_cast<float>(seg) / static_cast<float>(kRailSegs);
				const float t1 = static_cast<float>(seg + 1) / static_cast<float>(kRailSegs);
				const BezierPoint2D w0 = EvalCubicBezier(r.p0, r.p1, r.p2, r.p3, t0);
				const BezierPoint2D w1 = EvalCubicBezier(r.p0, r.p1, r.p2, r.p3, t1);
				if ((w0.y < -kArenaHalfH - 1.5f && w1.y < -kArenaHalfH - 1.5f) ||
					(w0.y > kArenaHalfH + 1.5f && w1.y > kArenaHalfH + 1.5f)) {
					continue;
				}
				const BezierPoint2D tan0 = EvalCubicBezierTangent(r.p0, r.p1, r.p2, r.p3, 0.5f * (t0 + t1));
				const float tanLen = std::max(0.001f, std::sqrt(tan0.x * tan0.x + tan0.y * tan0.y));
				const float nx = -tan0.y / tanLen;
				const float ny = tan0.x / tanLen;

				math::Vec3f s0{}, s1{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ w0.x, w0.y, 0.0f }, s0) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ w1.x, w1.y, 0.0f }, s1)) {
					const uint32_t segCol = (r.playerLocked && t0 <= r.riderT) ? 0xFFF4B8FFu : coreCol;
					DrawLineClippedRect(fb, s0.x, s0.y, s1.x, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, segCol, true);
					// Sleek tight crimson-orange aura around crisp 1-2px core
					math::Vec3f il0{}, il1{}, ir0{}, ir1{}, l0{}, l1{}, r0{}, r1{};
					if (vfx.Camera().WorldToScreen(math::Vec3f{ w0.x + nx * 0.065f, w0.y + ny * 0.065f, 0.0f }, il0) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w1.x + nx * 0.065f, w1.y + ny * 0.065f, 0.0f }, il1) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w0.x - nx * 0.065f, w0.y - ny * 0.065f, 0.0f }, ir0) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w1.x - nx * 0.065f, w1.y - ny * 0.065f, 0.0f }, ir1)) {
						DrawLineClippedRect(fb, il0.x, il0.y, il1.x, il1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, innerGlowCol, true);
						DrawLineClippedRect(fb, ir0.x, ir0.y, ir1.x, ir1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, innerGlowCol, true);
					}
					if (vfx.Camera().WorldToScreen(math::Vec3f{ w0.x + nx * 0.15f, w0.y + ny * 0.15f, 0.0f }, l0) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w1.x + nx * 0.15f, w1.y + ny * 0.15f, 0.0f }, l1) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w0.x - nx * 0.15f, w0.y - ny * 0.15f, 0.0f }, r0) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w1.x - nx * 0.15f, w1.y - ny * 0.15f, 0.0f }, r1)) {
						DrawLineClippedRect(fb, l0.x, l0.y, l1.x, l1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, outerCrimsonCol, true);
						DrawLineClippedRect(fb, r0.x, r0.y, r1.x, r1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, outerCrimsonCol, true);
					}
				}
			}

			// Slim high-contrast pulsing red/white directional chevrons marching along the Bezier curve
			for (int c = 0; c < 5; ++c) {
				const float ct = std::fmod(elapsedSeconds * 0.72f + static_cast<float>(c) * 0.20f, 1.0f);
				const BezierPoint2D cp = EvalCubicBezier(r.p0, r.p1, r.p2, r.p3, ct);
				if (cp.y < -kArenaHalfH - 0.5f || cp.y > kArenaHalfH + 0.5f) {
					continue;
				}
				const BezierPoint2D ctan = EvalCubicBezierTangent(r.p0, r.p1, r.p2, r.p3, ct);
				const float len = std::max(0.001f, std::sqrt(ctan.x * ctan.x + ctan.y * ctan.y));
				const float tx = ctan.x / len;
				const float ty = ctan.y / len;
				const float nx = -ty;
				const float ny = tx;
				const float wing = 0.21f;
				math::Vec3f tip{}, leftW{}, rightW{}, innerL{}, innerR{}, innerTip{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ cp.x + tx * 0.20f, cp.y + ty * 0.20f, 0.0f }, tip) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ cp.x - tx * 0.22f + nx * wing, cp.y - ty * 0.22f + ny * wing, 0.0f }, leftW) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ cp.x - tx * 0.22f - nx * wing, cp.y - ty * 0.22f - ny * wing, 0.0f }, rightW)) {
					const uint32_t chevOuter = LerpColor(0xFF2438FFu, 0xFF7048FFu, beatDecay);
					const uint32_t chevInner = r.playerLocked ? 0xFFF8D8FFu : LerpColor(0xFF8888FFu, 0xFFFFFFFFu, 0.45f + 0.55f * beatDecay);
					DrawLineClippedRect(fb, leftW.x, leftW.y, tip.x, tip.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, chevOuter, true);
					DrawLineClippedRect(fb, rightW.x, rightW.y, tip.x, tip.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, chevOuter, true);
					if (vfx.Camera().WorldToScreen(math::Vec3f{ cp.x + tx * 0.12f, cp.y + ty * 0.12f, 0.0f }, innerTip) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ cp.x - tx * 0.16f + nx * (wing * 0.65f), cp.y - ty * 0.16f + ny * (wing * 0.65f), 0.0f }, innerL) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ cp.x - tx * 0.16f - nx * (wing * 0.65f), cp.y - ty * 0.16f - ny * (wing * 0.65f), 0.0f }, innerR)) {
						DrawLineClippedRect(fb, innerL.x, innerL.y, innerTip.x, innerTip.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, chevInner, true);
						DrawLineClippedRect(fb, innerR.x, innerR.y, innerTip.x, innerTip.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, chevInner, true);
					}
				}
			}

			// Bright Glowing Red Magnetic Entry Ring at p0
			if (!r.completed && r.p0.y >= -kArenaHalfH - 1.0f && r.p0.y <= kArenaHalfH + 1.0f) {
				math::Vec3f entryScr{}, edgeScr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ r.p0.x, r.p0.y, 0.0f }, entryScr) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ r.p0.x + kBezierEntryRingRadius * 0.76f, r.p0.y, 0.0f }, edgeScr)) {
					const float ringR = std::clamp(std::abs(edgeScr.x - entryScr.x), 16.0f, 40.0f) + beatDecay * 6.0f;
					const uint32_t ringOuter = r.playerLocked ? 0xFFE058FFu : 0xD81024FFu;
					const uint32_t ringCol = r.playerLocked ? 0xFFF4B8FFu : LerpColor(0xFF2034FFu, 0xFF7058FFu, 0.35f + 0.55f * beatDecay);
					const uint32_t ringInner = r.playerLocked ? 0xFFFFFFFFu : LerpColor(0xFF4858FFu, 0xFFFFFFFFu, 0.35f + 0.55f * beatDecay);
					DrawCircle2D(fb, entryScr.x, entryScr.y, ringR + 4.0f, 22, ringOuter, true);
					DrawCircle2D(fb, entryScr.x, entryScr.y, ringR, 22, ringCol, true);
					DrawCircle2D(fb, entryScr.x, entryScr.y, ringR * 0.62f, 16, ringInner, true);
					for (int k = 0; k < 4; ++k) {
						const float a = static_cast<float>(k) * (kPi * 0.5f) + elapsedSeconds * 2.2f;
						DrawLineClippedRect(fb,
											entryScr.x + std::cos(a) * (ringR - 3.0f),
											entryScr.y + std::sin(a) * (ringR - 3.0f),
											entryScr.x + std::cos(a) * (ringR + 7.0f),
											entryScr.y + std::sin(a) * (ringR + 7.0f),
											lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
											ringInner,
											true);
					}
					if (!r.playerLocked && r.chainIndex == 0) {
						const char* railTag = (r.chainTotal > 1) ? "CHAIN RAIL" : "MOD RAIL";
						const int tagW = MeasurePixelTextWidth(railTag, 1);
						DrawPixelTextShadowed(fb, static_cast<int>(entryScr.x) - tagW / 2, static_cast<int>(entryScr.y + ringR + 5.0f), railTag, 1, 0xFF6878FFu, true);
					}
				}
			}

			// Glowing Dash Launch Ring at p3 + Dotted Neon Vector straight into next chained segment's Entry Ring
			if (!r.completed && r.nextRailSlot >= 0 && r.nextRailSlot < static_cast<int>(rails_.size())) {
				const BezierModRail& nextR = rails_[static_cast<size_t>(r.nextRailSlot)];
				if (nextR.active && !nextR.completed && r.p3.y >= -kArenaHalfH - 1.0f && nextR.p0.y <= kArenaHalfH + 1.5f) {
					math::Vec3f exitScr{}, nextScr{};
					if (vfx.Camera().WorldToScreen(math::Vec3f{ r.p3.x, r.p3.y, 0.0f }, exitScr) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ nextR.p0.x, nextR.p0.y, 0.0f }, nextScr)) {
						const bool inLaunchZone = r.playerLocked && (r.riderT >= kBezierChainLaunchMinT);
						const uint32_t launchCol = inLaunchZone
							? LerpColor(0xFFD850FFu, 0xFFFFFFFFu, 0.45f + 0.55f * beatDecay)
							: LerpColor(0xFF2838FFu, 0xFFD850FFu, 0.45f);
						const float launchR = inLaunchZone ? (24.0f + beatDecay * 6.0f) : 16.0f;
						DrawCircle2D(fb, exitScr.x, exitScr.y, launchR, 18, launchCol, true);
						if (inLaunchZone) {
							const char* dashTag = "DASH!";
							const int dw = MeasurePixelTextWidth(dashTag, 1);
							DrawPixelTextShadowed(fb, static_cast<int>(exitScr.x) - dw / 2, static_cast<int>(exitScr.y - launchR - 10.0f), dashTag, 1, 0xFFF4B0FFu, true);
						}

						// Glowing Quadratic Bezier Magnetic Guide Arc pointing straight into next segment's Entry Ring
						const float midArcX = 0.5f * (exitScr.x + nextScr.x);
						const float midArcY = 0.5f * (exitScr.y + nextScr.y) + 18.0f * ((nextScr.x >= exitScr.x) ? 1.0f : -1.0f) * 0.25f - 14.0f;
						constexpr int kGuideSteps = 10;
						for (int d = 0; d < kGuideSteps; ++d) {
							const float t0 = static_cast<float>(d) / static_cast<float>(kGuideSteps);
							const float t1 = static_cast<float>(d + 1) / static_cast<float>(kGuideSteps);
							const float i0 = 1.0f - t0;
							const float i1 = 1.0f - t1;
							const float ax0 = i0 * i0 * exitScr.x + 2.0f * i0 * t0 * midArcX + t0 * t0 * nextScr.x;
							const float ay0 = i0 * i0 * exitScr.y + 2.0f * i0 * t0 * midArcY + t0 * t0 * nextScr.y;
							const float ax1 = i1 * i1 * exitScr.x + 2.0f * i1 * t1 * midArcX + t1 * t1 * nextScr.x;
							const float ay1 = i1 * i1 * exitScr.y + 2.0f * i1 * t1 * midArcY + t1 * t1 * nextScr.y;
							const uint32_t segCol = ((d & 1) == 0) ? launchCol : ScaleColor(launchCol, 0.55f);
							DrawLineClippedRect(fb, ax0, ay0, ax1, ay1, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, segCol, true);
						}
						DrawCircle2D(fb, nextScr.x, nextScr.y, 17.0f + beatDecay * 4.0f, 16, launchCol, true);
						std::array<char, 8> chBuf{};
						std::snprintf(chBuf.data(), chBuf.size(), "X%d", nextR.chainIndex + 1);
						const int cw = MeasurePixelTextWidth(chBuf.data(), 1);
						DrawPixelTextShadowed(fb, static_cast<int>(nextScr.x) - cw / 2, static_cast<int>(nextScr.y) - 22, chBuf.data(), 1, 0xFFD850FFu, true);
					}
				}
			}
		}

		// 2D. Explosive Segment-Clear Transition Traces (blazing molten gold / white-cyan flash & fade)
		for (const ClearingRailEffect& fx : clearingRails_) {
			if (!fx.active) {
				continue;
			}
			const float remFrac = std::clamp(fx.timer / std::max(0.05f, fx.duration), 0.0f, 1.0f);
			const float ageT = 1.0f - remFrac;
			const float fade = remFrac * remFrac;
			const uint32_t coreFlashCol = ScaleColor(
				LerpColor(0xFFFFFFFFu, fx.perfectChain ? 0xFFF4B0FFu : 0x80F8FFFFu, std::min(1.0f, ageT * 1.4f)),
				fade);
			const uint32_t goldHaloCol = ScaleColor(
				LerpColor(0xFFE058FFu, 0xFF9030FFu, ageT),
				fade * 0.88f);
			const float expandW = 0.13f + ageT * 0.22f;

			constexpr int kClearSegs = 24;
			for (int seg = 0; seg < kClearSegs; ++seg) {
				const float t0 = static_cast<float>(seg) / static_cast<float>(kClearSegs);
				const float t1 = static_cast<float>(seg + 1) / static_cast<float>(kClearSegs);
				const BezierPoint2D w0 = EvalCubicBezier(fx.p0, fx.p1, fx.p2, fx.p3, t0);
				const BezierPoint2D w1 = EvalCubicBezier(fx.p0, fx.p1, fx.p2, fx.p3, t1);
				if ((w0.y < -kArenaHalfH - 1.5f && w1.y < -kArenaHalfH - 1.5f) ||
					(w0.y > kArenaHalfH + 1.5f && w1.y > kArenaHalfH + 1.5f)) {
					continue;
				}
				const BezierPoint2D tan0 = EvalCubicBezierTangent(fx.p0, fx.p1, fx.p2, fx.p3, 0.5f * (t0 + t1));
				const float tanLen = std::max(0.001f, std::sqrt(tan0.x * tan0.x + tan0.y * tan0.y));
				const float nx = -tan0.y / tanLen;
				const float ny = tan0.x / tanLen;

				math::Vec3f s0{}, s1{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ w0.x, w0.y, 0.0f }, s0) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ w1.x, w1.y, 0.0f }, s1)) {
					DrawLineClippedRect(fb, s0.x, s0.y, s1.x, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, coreFlashCol, true);

					math::Vec3f l0{}, l1{}, r0{}, r1{};
					if (vfx.Camera().WorldToScreen(math::Vec3f{ w0.x + nx * expandW, w0.y + ny * expandW, 0.0f }, l0) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w1.x + nx * expandW, w1.y + ny * expandW, 0.0f }, l1) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w0.x - nx * expandW, w0.y - ny * expandW, 0.0f }, r0) &&
						vfx.Camera().WorldToScreen(math::Vec3f{ w1.x - nx * expandW, w1.y - ny * expandW, 0.0f }, r1)) {
						DrawLineClippedRect(fb, l0.x, l0.y, l1.x, l1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, goldHaloCol, true);
						DrawLineClippedRect(fb, r0.x, r0.y, r1.x, r1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, goldHaloCol, true);
					}
				}
			}
		}

		// 3. Staggered Chord-Progression Gates + Connecting Sightline Pulses & Step Pips
		for (const RhythmGate& g : gates_) {
			if (!g.active || g.cleared || g.seqGroupId <= 0) {
				continue;
			}
			for (const RhythmGate& nextG : gates_) {
				if (!nextG.active || nextG.cleared || nextG.seqGroupId != g.seqGroupId || nextG.seqStepIndex != (g.seqStepIndex + 1)) {
					continue;
				}
				const float y0 = std::clamp(g.y, -kArenaHalfH, kArenaHalfH);
				const float y1 = std::clamp(nextG.y, -kArenaHalfH, kArenaHalfH);
				if (g.y > kArenaHalfH + 0.8f && nextG.y > kArenaHalfH + 0.8f) {
					break;
				}
				math::Vec3f s0{}, s1{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ g.centerX, y0, 0.0f }, s0) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ nextG.centerX, y1, 0.0f }, s1)) {
					const uint32_t lineCol = ScaleColor(g.accentColor, 0.30f + 0.20f * beatDecay);
					DrawLineClippedRect(fb, s0.x, s0.y, s1.x, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, lineCol, true);
					const float travel = std::fmod(elapsedSeconds * 1.6f, 1.0f);
					const float px = s0.x + (s1.x - s0.x) * travel;
					const float py = s0.y + (s1.y - s0.y) * travel;
					DrawDiamond2D(fb, static_cast<int>(px), static_cast<int>(py), 4, LerpColor(g.accentColor, 0xFFFFFFFFu, 0.55f), true);
				}
				break;
			}
		}

		for (const RhythmGate& g : gates_) {
			if (!g.active || g.y > kArenaHalfH + 1.25f) {
				continue;
			}
			const float leftX = g.centerX - g.gapHalfW;
			const float rightX = g.centerX + g.gapHalfW;
			const uint32_t pylonCol = g.cleared
				? 0x44FFCCFFu
				: (g.hitPylon ? 0xFF2848FFu : LerpColor(g.accentColor, 0xFFFFFFFFu, 0.25f + 0.40f * beatDecay));

			const math::Mat4f leftModel = mul(
				math::Translate(math::Vec3f{ leftX, g.y, 0.0f }),
				math::RotateZ(elapsedSeconds * 1.4f));
			const math::Mat4f rightModel = mul(
				math::Translate(math::Vec3f{ rightX, g.y, 0.0f }),
				math::RotateZ(-elapsedSeconds * 1.4f));

			vfx.DrawWireframe(fb, vfx.PylonWire(), leftModel, pylonCol, true);
			vfx.DrawWireframe(fb, vfx.PylonWire(), rightModel, pylonCol, true);

			if (!g.cleared) {
				math::Vec3f sLeft{};
				math::Vec3f sRight{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ leftX + 0.28f, g.y, 0.0f }, sLeft) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ rightX - 0.28f, g.y, 0.0f }, sRight)) {
					const uint32_t coreBeam = LerpColor(g.accentColor, 0xFFFFFFFFu, beatDecay * 0.85f);
					const uint32_t auraBeam = ScaleColor(g.accentColor, 0.65f + 0.35f * beatDecay);
					DrawLineClipped(fb, sLeft.x, sLeft.y, sRight.x, sRight.y, coreBeam, true);
					DrawLineClipped(fb, sLeft.x, sLeft.y - 2.0f, sRight.x, sRight.y - 2.0f, auraBeam, true);
					DrawLineClipped(fb, sLeft.x, sLeft.y + 2.0f, sRight.x, sRight.y + 2.0f, auraBeam, true);

					// Step index pips (1..N) above left & right pylons
					if (g.seqGroupId > 0) {
						const int pipCount = g.seqStepIndex + 1;
						for (int pip = 0; pip < pipCount; ++pip) {
							const int offY = -16 - pip * 8;
							DrawDiamond2D(fb, static_cast<int>(sLeft.x) - 10, static_cast<int>(sLeft.y) + offY, 3, g.accentColor, true);
							DrawDiamond2D(fb, static_cast<int>(sRight.x) + 10, static_cast<int>(sRight.y) + offY, 3, g.accentColor, true);
						}
					}
				}
			}
		}

		// 4. Multi-Tier Melodic & Breakdown Bonus Orbs (Standard cyan, GoldPrism double-diamond, HyperStar 8-point)
		for (const MelodicOrb& o : orbs_) {
			if (!o.active) {
				continue;
			}
			if (o.tier == OrbTier::HyperStar) {
				const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 11.0f);
				const float starScale = 1.38f + 0.22f * pulse + beatDecay * 0.25f;
				const math::Mat4f starModel = mul(
					math::Translate(math::Vec3f{ o.x, o.y, 0.0f }),
					math::RotateZ(o.spin * 1.45f),
					math::RotateY(o.spin * 0.65f),
					math::Scale(math::Vec3f{ starScale, starScale, starScale }));
				const uint32_t starCol = LerpColor(0xFF48E8FFu, 0xFFFFFFFFu, 0.45f + 0.55f * beatDecay);
				vfx.DrawWireframe(fb, vfx.HyperStarWire(), starModel, starCol, true);

				math::Vec3f scr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ o.x, o.y, 0.0f }, scr)) {
					const float haloR = 20.0f + 5.0f * pulse + beatDecay * 4.0f;
					DrawCircle2D(fb, scr.x, scr.y, haloR, 18, LerpColor(0xFF38D8FFu, 0xFFFFFFFFu, 0.35f), true);
					DrawCircle2D(fb, scr.x, scr.y, haloR * 0.68f, 14, 0xFFFFFFFFu, true);
					for (int r = 0; r < 8; ++r) {
						const float a = o.spin + static_cast<float>(r) * (kPi * 0.25f);
						DrawLineClippedRect(fb,
											scr.x + std::cos(a) * (haloR * 0.55f),
											scr.y + std::sin(a) * (haloR * 0.55f),
											scr.x + std::cos(a) * (haloR + 5.0f),
											scr.y + std::sin(a) * (haloR + 5.0f),
											lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
											0xFFFFFFFFu,
											true);
					}
				}
			} else if (o.tier == OrbTier::GoldPrism) {
				const float outerS = 1.48f + beatDecay * 0.30f;
				const float innerS = 0.88f + beatDecay * 0.18f;
				const math::Mat4f outerModel = mul(
					math::Translate(math::Vec3f{ o.x, o.y, 0.0f }),
					math::RotateY(o.spin * 1.25f),
					math::RotateX(0.55f),
					math::Scale(math::Vec3f{ outerS, outerS, outerS }));
				const math::Mat4f innerModel = mul(
					math::Translate(math::Vec3f{ o.x, o.y, 0.0f }),
					math::RotateY(-o.spin * 1.65f),
					math::RotateZ(0.45f),
					math::Scale(math::Vec3f{ innerS, innerS, innerS }));
				const uint32_t outerCol = LerpColor(0xFFAA18FFu, 0xFFF280FFu, 0.35f + 0.55f * beatDecay);
				vfx.DrawWireframe(fb, vfx.DiamondWire(), outerModel, outerCol, true);
				vfx.DrawWireframe(fb, vfx.DiamondWire(), innerModel, 0xFFF8C8FFu, true);

				math::Vec3f scr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ o.x, o.y, 0.0f }, scr)) {
					DrawDiamond2D(fb, static_cast<int>(scr.x), static_cast<int>(scr.y), 4, 0xFFF4B8FFu, true);
				}
			} else {
				const float s = 1.0f + beatDecay * 0.25f;
				const math::Mat4f model = mul(
					math::Translate(math::Vec3f{ o.x, o.y, 0.0f }),
					math::RotateY(o.spin),
					math::RotateX(0.55f),
					math::Scale(math::Vec3f{ s, s, s }));
				const uint32_t col = LerpColor(0x28F4FFFFu, 0xE0FFFFFFu, beatDecay * 0.50f);
				vfx.DrawWireframe(fb, vfx.DiamondWire(), model, col, true);
			}
		}

		// 4B. Collectible Power-Ups (Distinct bright pulsing halo + geometric silhouettes + icons)
		for (const PowerUpPickup& pu : powerUps_) {
			if (!pu.active) {
				continue;
			}
			math::Vec3f scr{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ pu.x, pu.y, 0.0f }, scr)) {
				continue;
			}
			const float haloPulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 8.5f);
			const float bob = 1.0f + 0.14f * std::sin(elapsedSeconds * 6.0f);
			const float haloR = 23.0f + 6.0f * haloPulse;
			uint32_t haloCol = 0x58FF88FFu;
			const char* tag = "OC";
			if (pu.type == PowerUpType::PulseMagnet) {
				haloCol = 0x38A8FFFFu;
				tag = "MAG";
			} else if (pu.type == PowerUpType::ShieldCell) {
				haloCol = 0xD8FFFFFFu;
				tag = "SHD";
			}
			DrawCircle2D(fb, scr.x, scr.y, haloR, 20, ScaleColor(haloCol, 0.45f + 0.50f * haloPulse), true);
			DrawCircle2D(fb, scr.x, scr.y, haloR + 4.0f, 20, ScaleColor(0xFFFFFFFFu, 0.25f + 0.35f * haloPulse), true);

			if (pu.type == PowerUpType::Overclock) {
				const uint32_t outerCol = LerpColor(0x38FF88FFu, 0xFFE058FFu, 0.35f + 0.45f * beatDecay);
				const math::Mat4f model = mul(
					math::Translate(math::Vec3f{ pu.x, pu.y, 0.0f }),
					math::RotateZ(pu.spin),
					math::Scale(math::Vec3f{ 1.45f * bob, 1.45f * bob, 1.45f }));
				vfx.DrawWireframe(fb, vfx.DiamondWire(), model, outerCol, true);
				DrawDiamond2D(fb, static_cast<int>(scr.x), static_cast<int>(scr.y), 14, 0x58FF88FFu, true);
				for (int c = 0; c < 2; ++c) {
					const float cy = scr.y - 3.0f + static_cast<float>(c) * 6.0f;
					DrawLineClipped(fb, scr.x - 6.0f, cy + 4.0f, scr.x, cy - 2.0f, 0xFFE878FFu, true);
					DrawLineClipped(fb, scr.x, cy - 2.0f, scr.x + 6.0f, cy + 4.0f, 0xFFE878FFu, true);
				}
			} else if (pu.type == PowerUpType::PulseMagnet) {
				const uint32_t ringCol = LerpColor(0x2898FFFFu, 0x80F4FFFFu, 0.4f + 0.4f * beatDecay);
				DrawCircle2D(fb, scr.x, scr.y, 16.0f * bob, 16, ringCol, true);
				DrawCircle2D(fb, scr.x, scr.y, 11.0f * bob, 16, 0xFFFFFFFFu, true);
				for (int k = 0; k < 4; ++k) {
					const float a = pu.spin + static_cast<float>(k) * (kPi * 0.5f);
					DrawLineClipped(fb,
									scr.x + std::cos(a) * 19.0f,
									scr.y + std::sin(a) * 19.0f,
									scr.x + std::cos(a) * 13.0f,
									scr.y + std::sin(a) * 13.0f,
									0x80F8FFFFu,
									true);
				}
				DrawPixelText(fb, static_cast<int>(scr.x) - 2, static_cast<int>(scr.y) - 3, "M", 1, 0xFFFFFFFFu, true);
			} else {
				const math::Mat4f model = mul(
					math::Translate(math::Vec3f{ pu.x, pu.y, 0.0f }),
					math::RotateZ(pu.spin * 0.8f),
					math::Scale(math::Vec3f{ 1.45f * bob, 1.45f * bob, 1.45f }));
				vfx.DrawWireframe(fb, vfx.DiamondWire(), model, 0x90FFFFFFu, true);
				DrawDiamond2D(fb, static_cast<int>(scr.x), static_cast<int>(scr.y), 14, 0x48F8FFFFu, true);
				DrawLineClipped(fb, scr.x - 5.0f, scr.y, scr.x + 5.0f, scr.y, 0xFFFFFFFFu, true);
				DrawLineClipped(fb, scr.x, scr.y - 5.0f, scr.x, scr.y + 5.0f, 0xFFFFFFFFu, true);
			}
			const int tagW = MeasurePixelTextWidth(tag, 1);
			DrawPixelTextShadowed(fb, static_cast<int>(scr.x) - tagW / 2, static_cast<int>(scr.y - haloR - 10.0f), tag, 1, haloCol, true);
		}

		// 4C. Gapped PhaseSweepBarriers (Clean Weave Gap Portal vs. Beat-Dash Barrier Shatter)
		for (const PhaseSweepBarrier& b : barriers_) {
			if (!b.active) {
				continue;
			}
			math::Vec3f bLeft{}, bRight{}, gLeft{}, gRight{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ -kArenaHalfW, b.y, 0.0f }, bLeft) ||
				!vfx.Camera().WorldToScreen(math::Vec3f{ kArenaHalfW, b.y, 0.0f }, bRight) ||
				!vfx.Camera().WorldToScreen(math::Vec3f{ b.gapCenterX - b.gapHalfWidth, b.y, 0.0f }, gLeft) ||
				!vfx.Camera().WorldToScreen(math::Vec3f{ b.gapCenterX + b.gapHalfWidth, b.y, 0.0f }, gRight)) {
				continue;
			}
			const float sx0 = static_cast<float>(lane.left + 2);
			const float sx1 = static_cast<float>(lane.right - 2);
			const float gx0 = std::clamp(gLeft.x, sx0 + 12.0f, sx1 - 24.0f);
			const float gx1 = std::clamp(gRight.x, gx0 + 14.0f, sx1 - 12.0f);
			const float sy = std::clamp(bLeft.y, static_cast<float>(lane.top + 8), static_cast<float>(lane.bottom - 8));

			const float gapFlashT = std::clamp(b.gapFlashTimer / 0.25f, 0.0f, 1.0f);
			const uint32_t portalCol = LerpColor(0x48F8FFFFu, 0xFFFFFFFFu, std::max(gapFlashT, 0.35f + 0.45f * beatDecay));

			// Left & Right solid hazard beam helper
			auto drawBeamSpan = [&](float xStart, float xEnd) {
				if (xEnd <= xStart + 4.0f) {
					return;
				}
				if (b.IsWarning()) {
					const float warnPulse = 0.45f + 0.55f * std::sin(elapsedSeconds * 28.0f);
					const uint32_t warnCol = LerpColor(0xFF4468FFu, 0xFFE868FFu, warnPulse);
					for (int seg = 0; seg < 6; ++seg) {
						if ((seg & 1) == 0) {
							const float t0 = static_cast<float>(seg) / 6.0f;
							const float t1 = static_cast<float>(seg + 1) / 6.0f;
							const float lx0 = xStart + (xEnd - xStart) * t0;
							const float lx1 = xStart + (xEnd - xStart) * t1;
							DrawLineClippedRect(fb, lx0, sy, lx1, sy, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, warnCol, true);
							DrawLineClippedRect(fb, lx0, sy + 4.0f, lx1, sy + 4.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(warnCol, 0.65f), true);
						}
					}
				} else {
					const uint32_t coreCol = LerpColor(0xFF3878FFu, 0xFFFFFFFFu, 0.45f + 0.45f * beatDecay);
					const uint32_t glowCol = LerpColor(0xFF2858FFu, pal.secondary, 0.40f);
					DrawLineClippedRect(fb, xStart, sy, xEnd, sy, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, coreCol, true);
					DrawLineClippedRect(fb, xStart, sy - 2.0f, xEnd, sy - 2.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);
					DrawLineClippedRect(fb, xStart, sy + 2.0f, xEnd, sy + 2.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);
					DrawLineClippedRect(fb, xStart, sy - 5.0f, xEnd, sy - 5.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(glowCol, 0.45f), true);
					DrawLineClippedRect(fb, xStart, sy + 5.0f, xEnd, sy + 5.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(glowCol, 0.45f), true);
				}
			};
			drawBeamSpan(sx0, gx0);
			drawBeamSpan(gx1, sx1);

			// Bright cyan/white gap portal chevrons flanking the open weave gap
			DrawLineClippedRect(fb, gx0, sy - 11.0f, gx0, sy + 11.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, portalCol, true);
			DrawLineClippedRect(fb, gx1, sy - 11.0f, gx1, sy + 11.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, portalCol, true);
			DrawDiamond2D(fb, static_cast<int>(gx0), static_cast<int>(sy), 6, portalCol, true);
			DrawDiamond2D(fb, static_cast<int>(gx1), static_cast<int>(sy), 6, portalCol, true);
			const float gMidX = 0.5f * (gx0 + gx1);
			for (int c = -1; c <= 1; c += 2) {
				const float cy = sy + static_cast<float>(c) * 6.0f;
				DrawLineClippedRect(fb, gMidX - 10.0f, cy - 3.0f, gMidX, cy + 4.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, portalCol, true);
				DrawLineClippedRect(fb, gMidX + 10.0f, cy - 3.0f, gMidX, cy + 4.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, portalCol, true);
			}
			if (b.IsWarning()) {
				const char* warnLbl = "WEAVE OR DASH";
				const int warnW = MeasurePixelTextWidth(warnLbl, 1);
				DrawPixelTextShadowed(fb, (lane.left + lane.right - warnW) / 2, static_cast<int>(sy) + 12, warnLbl, 1, 0xFFE868FFu, true);
			} else {
				DrawDiamond2D(fb, static_cast<int>(sx0) + 6, static_cast<int>(sy), 5, 0xFFFFFFFFu, true);
				DrawDiamond2D(fb, static_cast<int>(sx1) - 6, static_cast<int>(sy), 5, 0xFFFFFFFFu, true);
			}
		}

		// 5. Hazard Shards (High-contrast crimson-red rotating wireframe spikes)
		for (const HazardShard& s : shards_) {
			if (!s.active) {
				continue;
			}
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ s.x, s.y, 0.0f }),
				math::RotateZ(s.rot),
				math::RotateX(s.rot * 0.6f));
			const uint32_t col = s.grazed ? 0xFF6438FFu : 0xFF1E34FFu;
			vfx.DrawWireframe(fb, vfx.ShardWire(), model, col, true);
		}

		// 5B. Shootable PulseMines (Spiked orange/amber wireframe octahedron + glowing inner core)
		for (const PulseMine& m : mines_) {
			if (!m.active) {
				continue;
			}
			const float pulse = 0.72f + 0.14f * beatDecay;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ m.x, m.y, 0.0f }),
				math::RotateY(m.rotY),
				math::RotateX(m.rotX),
				math::Scale(math::Vec3f{ pulse, pulse, pulse }));
			const uint32_t mineCol = (m.hitFlash > 0.01f)
				? 0xFFFFFFFFu
				: LerpColor(0xFF7824FFu, 0xFFD848FFu, 0.35f + 0.55f * beatDecay);
			vfx.DrawWireframe(fb, vfx.SpikedOctahedronWire(), model, mineCol, true);
			math::Vec3f mineScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ m.x, m.y, 0.0f }, mineScr)) {
				DrawDiamond2D(fb, static_cast<int>(mineScr.x), static_cast<int>(mineScr.y), 6, 0xFFE880FFu, true);
			}
		}

		// 5C. SweepingSentinels (Dual-winged crimson/orange wireframe drones sweeping in rhythm with beats)
		for (const SweepingSentinel& sen : sentinels_) {
			if (!sen.active) {
				continue;
			}
			const float sweepVel = (sen.x - sen.prevX);
			const float bankZ = std::clamp(-sweepVel * 1.4f, -0.38f, 0.38f);
			const float wingPulse = 0.96f + 0.10f * beatDecay;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ sen.x, sen.y, 0.0f }),
				math::RotateZ(bankZ),
				math::Scale(math::Vec3f{ wingPulse, wingPulse, 1.0f }));
			const uint32_t senCol = (sen.hitFlash > 0.01f)
				? 0xFFFFFFFFu
				: LerpColor(0xFF3228FFu, 0xFF9634FFu, 0.35f + 0.45f * beatDecay);
			vfx.DrawWireframe(fb, vfx.SentinelWire(), model, senCol, true);

			// Trailing horizontal motion streaks behind sweep direction
			const float tailX = sen.x - std::clamp(sweepVel * 10.0f, -1.1f, 1.1f);
			math::Vec3f sCur{}, sTail{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ sen.x, sen.y, 0.0f }, sCur) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ tailX, sen.y, 0.0f }, sTail)) {
				const uint32_t streakCol = ScaleColor(senCol, 0.55f);
				DrawLineClippedRect(fb, sCur.x, sCur.y - 3.0f, sTail.x, sTail.y - 3.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, streakCol, true);
				DrawLineClippedRect(fb, sCur.x, sCur.y + 3.0f, sTail.x, sTail.y + 3.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, streakCol, true);
			}
		}

		// 6. Wireframe Projectiles (Beat-Pulse & Overclock Shots)
		for (const Projectile& p : projectiles_) {
			if (!p.active) {
				continue;
			}
			const float angle = std::atan2(p.vy, p.vx) - (kPi * 0.5f);
			const float scale = p.overclocked ? (p.beatSynced ? 1.45f : 1.18f) : (p.beatSynced ? 1.25f : 0.85f);
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ p.x, p.y, 0.0f }),
				math::RotateZ(angle),
				math::Scale(math::Vec3f{ scale, scale, scale }));
			const uint32_t col = p.overclocked
				? (p.beatSynced ? 0xFFE878FFu : 0x68FF98FFu)
				: (p.beatSynced ? 0xB8FFFFFFu : pal.peak);
			vfx.DrawWireframe(fb, vfx.BoltWire(), model, col, true);
		}

		// 7. Dash Afterimages (scaled 15% smaller to match ship)
		for (const DashAfterimage& g : afterimages_) {
			if (!g.active) {
				continue;
			}
			const float fade = 1.0f - (g.age / g.lifetime);
			const uint32_t baseCol = g.beatSynced ? 0xB8FFFFFFu : pal.primary;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ g.x, g.y, 0.0f }),
				math::RotateZ(g.angle),
				math::Scale(math::Vec3f{ kPlayerAfterimageScale, kPlayerAfterimageScale, kPlayerAfterimageScale }));
			vfx.DrawWireframe(fb, vfx.PlayerWire(), model, ScaleColor(baseCol, fade), true);
		}

		// 8. Solid Lit 3D Blinn-Phong Targets (HarmonicCore, BreakdownCore, ArpPrism, RiffFillNode, HeavyJuggernaut, UnisonBreakCore)
		for (const HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			const bool isBreakdown = (c.kind == TargetKind::BreakdownCore);
			const bool isArpPrism = (c.kind == TargetKind::ArpPrism);
			const bool isRiffNode = (c.kind == TargetKind::RiffFillNode);
			const bool isJuggernaut = c.IsHeavyJuggernaut();
			const bool isUnison = c.IsUnisonBreakCore();
			const float baseScale = isJuggernaut
				? 1.28f
				: (isBreakdown ? 1.18f : (isUnison ? 1.12f : (isRiffNode ? 1.06f : (c.isOctahedron ? 0.86f : 1.02f))));
			const float pulseScale = baseScale * (1.0f + beatDecay * 0.14f);
			const float stretchY = isArpPrism ? 1.24f : 1.0f;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
				math::RotateY(c.rotY),
				math::RotateX(c.rotX),
				math::Scale(math::Vec3f{ pulseScale, pulseScale * stretchY, pulseScale }));

			const float flashT = std::clamp(c.hitFlash / 0.14f, 0.0f, 1.0f);
			math::Vec3f baseRgb{ 0.22f, 0.90f, 0.98f };
			if (isJuggernaut) {
				baseRgb = math::Vec3f{ 0.85f, 0.14f, 0.20f };
			} else if (isUnison) {
				baseRgb = math::Vec3f{ 0.98f, 0.44f, 0.16f };
			} else if (isBreakdown || isRiffNode) {
				baseRgb = math::Vec3f{ 1.0f, 0.78f, 0.22f };
			} else if (isArpPrism) {
				baseRgb = math::Vec3f{ 0.62f, 0.35f, 1.0f };
			} else if (c.isOctahedron) {
				baseRgb = math::Vec3f{ 0.95f, 0.25f, 0.85f };
			}
			const math::Vec3f litRgb = baseRgb * (1.0f - flashT) + math::Vec3f{ 1.0f, 1.0f, 1.0f } * flashT;
			const Material coreMat{
				litRgb * 0.45f,
				litRgb,
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				64.0f
			};
			const PointLight coreLight{
				math::Vec3f{ c.x + 1.2f, c.y + 1.5f, 3.0f },
				math::Vec3f{ 18.0f, 18.0f, 18.0f },
				math::Vec3f{ 0.35f, 0.35f, 0.35f }
			};

			const Mesh& mesh = c.isOctahedron ? vfx.CoreOctahedronMesh() : vfx.CoreCubeMesh();
			vfx.DrawSolidMesh(fb, db, mesh, model, coreMat, coreLight);

			if (isJuggernaut) {
				const math::Mat4f armorA = mul(
					math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
					math::RotateY(c.rotY * 1.6f),
					math::RotateZ(elapsedSeconds * 1.9f),
					math::Scale(math::Vec3f{ 1.38f, 1.38f, 1.38f }));
				const math::Mat4f armorB = mul(
					math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
					math::RotateX(-c.rotX * 1.5f),
					math::RotateZ(-elapsedSeconds * 2.3f),
					math::Scale(math::Vec3f{ 1.56f, 1.56f, 1.56f }));
				vfx.DrawWireframe(fb, vfx.ArmorPlateWire(), armorA, (flashT > 0.1f) ? 0xFFFFFFFFu : 0xFF3448FFu, true);
				vfx.DrawWireframe(fb, vfx.ArmorPlateWire(), armorB, 0xFF9838FFu, true);
			}

			math::Vec3f coreScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ c.x, c.y, 0.0f }, coreScreen)) {
				const int totalSegs = std::max(1, c.maxHp);
				const float ringR = (isJuggernaut ? 52.0f : (isBreakdown ? 48.0f : (isRiffNode ? 42.0f : 36.0f))) + beatDecay * 5.0f;
				const float segStep = kTwoPi / static_cast<float>(totalSegs);
				uint32_t accentCol = 0xFF58E8FFu;
				if (isJuggernaut) {
					accentCol = 0xFF3448FFu;
				} else if (isUnison) {
					accentCol = 0xFFB830FFu;
				} else if (isBreakdown || isRiffNode) {
					accentCol = 0xFFE058FFu;
				} else if (isArpPrism) {
					accentCol = 0xC864FFFFu;
				}
				const uint32_t activeSegCol = (flashT > 0.1f) ? 0xFFFFFFFFu : accentCol;

				for (int seg = 0; seg < totalSegs; ++seg) {
					const float a0 = -kPi * 0.5f + segStep * static_cast<float>(seg) + 0.08f;
					const float a1 = -kPi * 0.5f + segStep * static_cast<float>(seg + 1) - 0.08f;
					const uint32_t segCol = (seg < c.hp) ? activeSegCol : 0x3A2848FFu;
					DrawLineClipped(fb,
									coreScreen.x + std::cos(a0) * ringR,
									coreScreen.y + std::sin(a0) * ringR,
									coreScreen.x + std::cos(a1) * ringR,
									coreScreen.y + std::sin(a1) * ringR,
									segCol,
									true);

					if (isBreakdown && seg < c.hp) {
						const float midA = 0.5f * (a0 + a1);
						const float pipX = coreScreen.x + std::cos(midA) * (ringR + 9.0f);
						const float pipY = coreScreen.y + std::sin(midA) * (ringR + 9.0f);
						DrawDiamond2D(fb, static_cast<int>(pipX), static_cast<int>(pipY), 4, 0xFF58D8FFu, true);
					}
				}

				if (isBreakdown) {
					DrawCircle2D(fb, coreScreen.x, coreScreen.y, ringR + 15.0f, 16, 0xFF58D8FFu, true);
				} else if (isArpPrism) {
					DrawCircle2D(fb, coreScreen.x, coreScreen.y, ringR + 8.0f + beatDecay * 3.0f, 12, 0x28F4FFFFu, true);
				} else if (isRiffNode) {
					// Dual counter-rotating outer wireframe rings on RiffFillNode
					for (int ring = 0; ring < 2; ++ring) {
						const float rr = ringR + 7.0f + static_cast<float>(ring) * 6.0f;
						const float dir = (ring == 0) ? 1.8f : -2.4f;
						const float baseA = elapsedSeconds * dir;
						for (int seg = 0; seg < 4; ++seg) {
							const float a0 = baseA + static_cast<float>(seg) * (kPi * 0.5f) + 0.14f;
							const float a1 = baseA + static_cast<float>(seg + 1) * (kPi * 0.5f) - 0.14f;
							DrawArc2D(fb, coreScreen.x, coreScreen.y, rr, a0, a1, 4, (ring == 0) ? 0xFFD850FFu : 0xFF9430FFu, true);
						}
					}
				}

				// 4 diagonal lock reticles
				for (int corner = 0; corner < 4; ++corner) {
					const float ca = kPi * 0.25f + static_cast<float>(corner) * (kPi * 0.5f) + elapsedSeconds * 0.8f;
					const float rIn = ringR + 3.0f;
					const float rOut = ringR + 9.0f;
					DrawLineClipped(fb,
									coreScreen.x + std::cos(ca) * rIn,
									coreScreen.y + std::sin(ca) * rIn,
									coreScreen.x + std::cos(ca) * rOut,
									coreScreen.y + std::sin(ca) * rOut,
									accentCol,
									true);
				}

				if (isUnison) {
					// Pulsing amber/crimson corner brackets + UNISON tag
					const float bOff = ringR + 10.0f + beatDecay * 5.0f;
					const float bArm = 10.0f;
					const uint32_t bCol = LerpColor(0xFF3A48FFu, 0xFFB830FFu, beatDecay);
					for (int sx : { -1, 1 }) {
						for (int sy : { -1, 1 }) {
							const float cx = coreScreen.x + static_cast<float>(sx) * bOff;
							const float cy = coreScreen.y + static_cast<float>(sy) * bOff;
							DrawLineClipped(fb, cx, cy, cx - static_cast<float>(sx) * bArm, cy, bCol, true);
							DrawLineClipped(fb, cx, cy, cx, cy - static_cast<float>(sy) * bArm, bCol, true);
						}
					}
					const char* uTag = "UNISON";
					const int uW = MeasurePixelTextWidth(uTag, 1);
					DrawPixelTextShadowed(fb, static_cast<int>(coreScreen.x) - uW / 2, static_cast<int>(coreScreen.y - bOff - 10.0f), uTag, 1, 0xFFB830FFu, true);
				}
			}
		}

		// 8B. Staccato-Synced Vertical Unison Beam Pillars & Staccato Barrage Missiles
		if (unisonTopMuzzleFlash_ > 0.02f) {
			const uint32_t mFlashCol = ScaleColor(0xFFF4B0FFu, std::min(1.0f, unisonTopMuzzleFlash_));
			DrawLineClippedRect(fb,
								static_cast<float>(lane.left + 8),
								static_cast<float>(lane.top + 6),
								static_cast<float>(lane.right - 8),
								static_cast<float>(lane.top + 6),
								lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
								mFlashCol,
								true);
			DrawLineClippedRect(fb,
								static_cast<float>(lane.left + 12),
								static_cast<float>(lane.top + 9),
								static_cast<float>(lane.right - 12),
								static_cast<float>(lane.top + 9),
								lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
								ScaleColor(0xFFE058FFu, unisonTopMuzzleFlash_ * 0.85f),
								true);
		}

		for (const UnisonLaser& l : unisonLasers_) {
			if (!l.active) {
				continue;
			}
			math::Vec3f s0{}, s1{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ l.x0, l.y0, 0.0f }, s0) ||
				!vfx.Camera().WorldToScreen(math::Vec3f{ l.x1, l.y1, 0.0f }, s1)) {
				continue;
			}
			if (l.telegraphTimer > 0.0f) {
				const float dur = std::max(0.1f, l.telegraphDuration);
				const float charge = 1.0f - std::clamp(l.telegraphTimer / dur, 0.0f, 1.0f);
				const uint32_t telCol = LerpColor(0xFF3A48FFu, 0xFFE058FFu, 0.45f + 0.55f * charge);
				const uint32_t solidWarnCol = LerpColor(telCol, 0xFFFFFFFFu, charge * 0.55f);
				const float emitterR = 14.0f - charge * 4.0f;
				DrawCircle2D(fb, s0.x, s0.y, emitterR, 14, solidWarnCol, true);
				DrawCircle2D(fb, s1.x, s1.y, emitterR * 0.85f, 14, solidWarnCol, true);
				DrawDiamond2D(fb, static_cast<int>(s0.x), static_cast<int>(s0.y), 6, 0xFFF4B0FFu, true);
				DrawDiamond2D(fb, static_cast<int>(s1.x), static_cast<int>(s1.y), 5, 0xFFF4B0FFu, true);

				// Pulsing dotted-to-solid vertical warning corridor edges
				const float edgeHalfPx = 9.0f;
				constexpr int kDashSegs = 16;
				for (int seg = 0; seg < kDashSegs; ++seg) {
					const bool drawSeg = (charge > 0.72f) || ((seg & 1) == 0);
					if (!drawSeg) {
						continue;
					}
					const float t0 = static_cast<float>(seg) / static_cast<float>(kDashSegs);
					const float t1 = static_cast<float>(seg + 1) / static_cast<float>(kDashSegs);
					const float yA = s0.y + (s1.y - s0.y) * t0;
					const float yB = s0.y + (s1.y - s0.y) * t1;
					const uint32_t edgeCol = ScaleColor(solidWarnCol, 0.45f + 0.55f * charge);
					DrawLineClippedRect(fb, s0.x - edgeHalfPx, yA, s1.x - edgeHalfPx, yB, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, edgeCol, true);
					DrawLineClippedRect(fb, s0.x + edgeHalfPx, yA, s1.x + edgeHalfPx, yB, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, edgeCol, true);
				}
				if (charge > 0.55f) {
					DrawLineClippedRect(fb, s0.x, s0.y, s1.x, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(solidWarnCol, charge * 0.75f), true);
				}
			} else {
				const float fade = (l.activeTimer > 0.0f) ? 1.0f : std::clamp(l.fadeTimer / 0.16f, 0.0f, 1.0f);
				const uint32_t coreCol = ScaleColor(0xFFFFFFFFu, fade);
				const uint32_t glowCol = ScaleColor(0xFFE058FFu, fade);
				const uint32_t outerCol = ScaleColor(0xFFB830FFu, fade * 0.72f);
				DrawLineClippedRect(fb, s0.x, s0.y, s1.x, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, coreCol, true);
				DrawLineClippedRect(fb, s0.x - 3.0f, s0.y, s1.x - 3.0f, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);
				DrawLineClippedRect(fb, s0.x + 3.0f, s0.y, s1.x + 3.0f, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);
				DrawLineClippedRect(fb, s0.x - 6.0f, s0.y, s1.x - 6.0f, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, outerCol, true);
				DrawLineClippedRect(fb, s0.x + 6.0f, s0.y, s1.x + 6.0f, s1.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, outerCol, true);
				DrawCircle2D(fb, s0.x, s0.y, 18.0f * fade, 14, glowCol, true);
				DrawCircle2D(fb, s1.x, s1.y, 14.0f * fade, 14, glowCol, true);
				// Crackling vertical side-spark chevrons
				for (int k = 0; k < 5; ++k) {
					const float fy = s0.y + (s1.y - s0.y) * (static_cast<float>(k) + 0.5f) / 5.0f;
					const float sideSign = ((k & 1) == 0) ? 1.0f : -1.0f;
					DrawLineClippedRect(fb, s0.x, fy, s0.x + sideSign * 14.0f * fade, fy + 8.0f, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, glowCol, true);
				}
			}
		}

		for (const UnisonMissile& um : unisonMissiles_) {
			if (!um.active) {
				continue;
			}
			if (um.telegraphTimer > 0.0f) {
				math::Vec3f lockScr{}, aimScr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ um.x, um.y, 0.0f }, lockScr)) {
					const float dur = std::max(0.1f, um.telegraphDuration);
					const float charge = 1.0f - std::clamp(um.telegraphTimer / dur, 0.0f, 1.0f);
					const uint32_t lockCol = LerpColor(0xFFE058FFu, 0xFFFFFFFFu, charge);
					const float ringR = 14.0f - charge * 6.0f;
					DrawCircle2D(fb, lockScr.x, lockScr.y, ringR, 12, lockCol, true);
					DrawDiamond2D(fb, static_cast<int>(lockScr.x), static_cast<int>(lockScr.y), 6, 0xFF4868FFu, true);
					if (vfx.Camera().WorldToScreen(math::Vec3f{ um.x, um.y - 2.6f, 0.0f }, aimScr)) {
						DrawLineClippedRect(fb, lockScr.x, lockScr.y, aimScr.x, aimScr.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(lockCol, 0.55f), true);
					}
				}
				continue;
			}
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ um.x, um.y, 0.0f }),
				math::RotateZ(um.angle),
				math::Scale(math::Vec3f{ 1.35f, 1.55f, 1.35f }));
			const uint32_t mCol = LerpColor(0xFF2848FFu, 0xFFE058FFu, beatDecay * 0.65f);
			vfx.DrawWireframe(fb, vfx.BoltWire(), model, mCol, true);
			math::Vec3f mScr{}, mTail{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ um.x, um.y, 0.0f }, mScr) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ um.x, um.y + 0.85f, 0.0f }, mTail)) {
				DrawLineClippedRect(fb, mScr.x, mScr.y, mTail.x, mTail.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, 0xFFF4B0FFu, true);
				DrawDiamond2D(fb, static_cast<int>(mScr.x), static_cast<int>(mScr.y), 5, 0xFFE058FFu, true);
			}
		}

		// 8C. Free-Flight Arcade Enemies (SwarmDrone, FlankSkimmer, BeatTurret) & Beat-Synced Bolts
		if (playMode_ == ArenaPlayMode::FreeFlight && !progression_.inBreakdown) {
			enemies_.Render(fb, db, vfx, telemetry.beatPhase, elapsedSeconds);
		}

		// 8D. Genre Special Pickups, Solo Note Ribbon & Expanding Shockwaves
		specialSystem_.Render(fb, vfx, telemetry, elapsedSeconds);

		// 9. Solid Lit 3D Blinn-Phong Player Craft + Diegetic Beat Ring, Power-Up Timer Arcs & Aim Reticle
		if (!gameOver_) {
			specialSystem_.RenderPlayerReadyAura(fb, vfx, playerX_, playerY_, activeGenre_, elapsedSeconds);
			math::Vec3f playerScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ playerX_, playerY_, 0.0f }, playerScreen)) {
				const bool onBeat = IsOnBeatWindow(telemetry.beatPhase);
				const float ringRadius = 21.0f + (1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f)) * 14.0f;
				const uint32_t ringCol = onBeat ? 0xB0FFFFFFu : ScaleColor(pal.primary, 0.72f);
				DrawCircle2D(fb, playerScreen.x, playerScreen.y, ringRadius, 24, ringCol, true);

				// Diegetic shrinking power-up timer arcs around player craft (blink in last 2s)
				const bool blinkOn = (static_cast<int>(elapsedSeconds * 10.0f) % 2) == 0;
				if (powerUpState_.IsOverclockActive() && (!powerUpState_.IsOverclockWarning() || blinkOn)) {
					const float span = kTwoPi * powerUpState_.OverclockFrac();
					DrawArc2D(fb, playerScreen.x, playerScreen.y, 30.0f, -kPi * 0.5f, -kPi * 0.5f + span, 20, 0x68FF98FFu, true);
				}
				if (powerUpState_.IsMagnetActive() && (!powerUpState_.IsMagnetWarning() || blinkOn)) {
					const float span = kTwoPi * powerUpState_.MagnetFrac();
					DrawArc2D(fb, playerScreen.x, playerScreen.y, 36.0f, -kPi * 0.5f, -kPi * 0.5f + span, 22, 0x38A8FFFFu, true);
				}
				if (dashCooldown_ > 0.0f) {
					const float readyFrac = std::clamp(1.0f - (dashCooldown_ / kDashCooldownSec), 0.0f, 1.0f);
					DrawArc2D(fb, playerScreen.x, playerScreen.y, 17.0f, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * readyFrac, 14, ScaleColor(pal.peak, 0.65f), true);
				}

				math::Vec3f aimScreen{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ playerX_ + aimX_ * 2.1f, playerY_ + aimY_ * 2.1f, 0.0f }, aimScreen)) {
					DrawDiamond2D(fb, static_cast<int>(aimScreen.x), static_cast<int>(aimScreen.y), 5, onBeat ? 0xD8FFFFFFu : pal.peak, true);
				}
			}

			const bool blinkHide = (invulnTimer_ > 0.0f) && (dashTimer_ <= 0.0f) && (static_cast<int>(elapsedSeconds * 18.0f) % 2 == 0);
			if (!blinkHide) {
				const float bankAngle = std::clamp(-playerVx_ * 0.032f, -0.42f, 0.42f);
				const math::Mat4f playerModel = mul(
					math::Translate(math::Vec3f{ playerX_, playerY_, 0.0f }),
					math::RotateZ(playerAngle_),
					math::RotateY(bankAngle),
					math::Scale(math::Vec3f{ kPlayerMeshScale, kPlayerMeshScale, kPlayerMeshScale }));

				const math::Vec3f hullRgb = (dashTimer_ > 0.0f)
					? math::Vec3f{ 0.72f, 0.98f, 1.0f }
					: (powerUpState_.IsOverclockActive() ? math::Vec3f{ 0.34f, 0.98f, 0.58f } : math::Vec3f{ 0.22f, 0.82f, 0.98f });
				const Material playerMat{
					hullRgb * 0.45f,
					hullRgb,
					math::Vec3f{ 1.0f, 1.0f, 1.0f },
					80.0f
				};
				const PointLight playerLight{
					math::Vec3f{ playerX_ + 1.0f, playerY_ + 1.4f, 3.2f },
					math::Vec3f{ 20.0f, 20.0f, 20.0f },
					math::Vec3f{ 0.40f, 0.40f, 0.40f }
				};
				vfx.DrawSolidMesh(fb, db, vfx.PlayerSolidMesh(), playerModel, playerMat, playerLight);
			}
		}

		// 10. Additive pixel explosions on top of 3D geometry
		vfx.Particles().Render(fb, vfx.Camera());

		// 10B. Unobtrusive Visual Beat Metronome (Eye-level side rail notches + bottom Beat Diamond)
		vfx.RenderBeatMetronome(fb, telemetry, beatDiamondFlash_, playerY_);
		if (onBeatCalloutTimer_ > 0.0f) {
			const float fade = std::clamp(onBeatCalloutTimer_ / 0.35f, 0.0f, 1.0f);
			const char* obText = "ON BEAT!";
			const int obW = MeasurePixelTextWidth(obText, 1);
			DrawPixelTextShadowed(fb, (lane.left + lane.right - obW) / 2, lane.bottom - 56, obText, 1, ScaleColor(0xFFF4B0FFu, fade), true);
		}
		if (hyperCalloutTimer_ > 0.0f) {
			math::Vec3f hScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ hyperCalloutX_, hyperCalloutY_, 0.0f }, hScr)) {
				const float hFade = std::clamp(hyperCalloutTimer_ / 0.35f, 0.0f, 1.0f);
				const char* hText = "+HYPER!";
				const int hw = MeasurePixelTextWidth(hText, 1);
				const int hx = std::clamp(static_cast<int>(hScr.x) - hw / 2, lane.left + 8, lane.right - hw - 8);
				const int hy = std::clamp(static_cast<int>(hScr.y) - 10, lane.top + 18, lane.bottom - 36);
				DrawPixelTextShadowed(fb, hx, hy, hText, 1, ScaleColor(LerpColor(0xFF58E8FFu, 0xFFFFFFFFu, 0.55f), hFade), true);
			}
		}

		// 11. Minimal crisp geometric + 5x7 Pixel-Font HUD
		RenderHud(fb, vfx, telemetry, elapsedSeconds);
	}

	void ArenaGame::RenderHud(Framebuffer& fb,
							  const VfxRenderer& vfx,
							  const audio::AudioTelemetry& telemetry,
							  float elapsedSeconds) const noexcept {
		const LaneRect lane = vfx.CurrentLaneRect();
		const LayerPalette pal = vfx.CurrentPalette();

		// Top-left inside 3:4 corridor: 4 shield diamond pips + Score readout
		for (int i = 0; i < kMaxShields; ++i) {
			const int px = lane.left + 22 + i * 24;
			const int py = lane.top + 18;
			const bool lit = (i < shields_);
			const uint32_t col = lit ? pal.peak : 0x26384EFFu;
			DrawDiamond2D(fb, px, py, 8, col, lit);
			if (lit) {
				DrawDiamond2D(fb, px, py, 4, 0xD8FFFFFFu, true);
			}
		}

		std::array<char, 32> buf{};
		std::snprintf(buf.data(), buf.size(), "SCORE %lld", static_cast<long long>(progression_.score));
		DrawPixelTextShadowed(fb, lane.left + 14, lane.top + 32, buf.data(), 2, 0xE8F8FFFFu, false);

		// Compact Genre Special Charge / Active Bar + Timed Power-Up HUD bars (OVERCLOCK, MAGNET)
		specialSystem_.RenderHud(fb, vfx, activeGenre_, elapsedSeconds, lane.left + 14, lane.top + 54);
		int powerBarY = lane.top + 78;
		const bool hudBlinkOn = (static_cast<int>(elapsedSeconds * 10.0f) % 2) == 0;
		auto drawPowerBar = [&](const char* label, float frac, uint32_t col, bool warn) noexcept {
			if (warn && !hudBlinkOn) {
				powerBarY += 14;
				return;
			}
			DrawPixelTextShadowed(fb, lane.left + 14, powerBarY, label, 1, col, false);
			const int bx = lane.left + 78;
			const int bw = 72;
			const int bh = 6;
			DrawRectOutline2D(fb, bx, powerBarY, bw, bh, 0x425670FFu);
			const int iw = static_cast<int>(static_cast<float>(bw - 2) * std::clamp(frac, 0.0f, 1.0f));
			if (iw > 0) {
				FillRect2D(fb, bx + 1, powerBarY + 1, iw, bh - 2, col);
			}
			powerBarY += 14;
		};
		if (powerUpState_.IsOverclockActive()) {
			drawPowerBar("OVERCLOCK", powerUpState_.OverclockFrac(), 0x68FF98FFu, powerUpState_.IsOverclockWarning());
		}
		if (powerUpState_.IsMagnetActive()) {
			drawPowerBar("MAGNET", powerUpState_.MagnetFrac(), 0x38A8FFFFu, powerUpState_.IsMagnetWarning());
		}

		// Top-right inside 3:4 corridor: Live Multiplier + Consecutive Gate Streak chevrons + Breakdown Meter
		if (progression_.inBreakdown) {
			const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 12.0f);
			const uint32_t bdCol = LerpColor(0xFFD850FFu, 0xFF58D8FFu, pulse);
			const char* bdLabel = (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) ? "BUILDUP" : "20X BREAKDOWN";
			const int textW = MeasurePixelTextWidth(bdLabel, 2);
			DrawPixelTextShadowed(fb, lane.right - 14 - textW, lane.top + 12, bdLabel, 2, bdCol, true);
		} else {
			std::snprintf(buf.data(), buf.size(), "%dX", progression_.ActiveMultiplier());
			const uint32_t multCol = progression_.IsAtMaxLadderTier()
				? LerpColor(0xFFD850FFu, 0xFFFFFFFFu, 0.5f + 0.5f * std::sin(elapsedSeconds * 10.0f))
				: pal.peak;
			const int textW = MeasurePixelTextWidth(buf.data(), 2);
			DrawPixelTextShadowed(fb, lane.right - 14 - textW, lane.top + 12, buf.data(), 2, multCol, progression_.IsAtMaxLadderTier());
		}

		// 3 glowing Consecutive Gate Streak chevrons toward Track Evolution
		for (int g = 0; g < kGatesForEvolution; ++g) {
			const int cx = lane.right - 22 - (kGatesForEvolution - 1 - g) * 20;
			const int cy = lane.top + 38;
			const bool lit = (g < progression_.consecutiveGates);
			const uint32_t col = lit ? 0xFFD850FFu : 0x2A3A52FFu;
			DrawLineClipped(fb, static_cast<float>(cx - 6), static_cast<float>(cy + 4), static_cast<float>(cx), static_cast<float>(cy - 4), col, lit);
			DrawLineClipped(fb, static_cast<float>(cx), static_cast<float>(cy - 4), static_cast<float>(cx + 6), static_cast<float>(cy + 4), col, lit);
			if (lit) {
				DrawLineClipped(fb, static_cast<float>(cx - 4), static_cast<float>(cy + 5), static_cast<float>(cx), static_cast<float>(cy), 0xFFFFFFFFu, true);
				DrawLineClipped(fb, static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cx + 4), static_cast<float>(cy + 5), 0xFFFFFFFFu, true);
			}
		}

		// Breakdown / Multiplier Ladder Charge Bar (clear 1x -> 2x -> 4x -> 8x -> 12x -> 20x / Shatter Core)
		{
			const int barW = 132;
			const int barH = 8;
			const int bx = lane.right - 14 - barW;
			const int by = lane.top + 52;
			float fillFrac = 0.0f;
			uint32_t barCol = pal.primary;

			if (progression_.inBreakdown) {
				fillFrac = std::clamp(breakdownProgressDisplay_, 0.0f, 1.0f);
				barCol = (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) ? 0xFF58D8FFu : 0xFFE058FFu;
				std::snprintf(buf.data(), buf.size(), "%s", (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) ? "RISER" : "20X DROP");
			} else if (progression_.IsAtMaxLadderTier()) {
				fillFrac = std::clamp(progression_.breakdownCharge / kBreakdownChargeTarget, 0.0f, 1.0f);
				barCol = 0xFFD850FFu;
				const bool coreVisible = ActiveBreakdownCoreCount() > 0;
				std::snprintf(buf.data(), buf.size(), coreVisible ? "CORE LIVE" : "20X READY");
			} else {
				fillFrac = progression_.TierProgressNorm();
				const int nextMult = (progression_.multiplierTier + 1 < static_cast<int>(kMultiplierTiers.size()))
					? kMultiplierTiers[static_cast<size_t>(progression_.multiplierTier + 1)]
					: kBreakdownMultiplier;
				std::snprintf(buf.data(), buf.size(), "TO %dX", nextMult);
			}

			DrawRectOutline2D(fb, bx, by, barW, barH, 0x586A88FFu);
			const int innerW = static_cast<int>(static_cast<float>(barW - 2) * fillFrac);
			if (innerW > 0) {
				FillRect2D(fb, bx + 1, by + 1, innerW, barH - 2, barCol);
			}
			const int lblW = MeasurePixelTextWidth(buf.data(), 1);
			DrawPixelTextShadowed(fb, bx - lblW - 6, by, buf.data(), 1, barCol, false);

			if (!progression_.inBreakdown && progression_.IsAtMaxLadderTier()) {
				const float readyPulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 11.0f);
				const uint32_t readyCol = LerpColor(0xFFE058FFu, 0xFFFFFFFFu, readyPulse);
				const char* readyPrompt = "20X READY! SHATTER CORE";
				const int rpW = MeasurePixelTextWidth(readyPrompt, 1);
				DrawPixelTextShadowed(fb, lane.right - 14 - rpW, by + 12, readyPrompt, 1, readyCol, true);
			}
		}

		// Breakdown Choreography Frame Accents & Top-of-Lane Drop Countdown Bar
		if (progression_.inBreakdown) {
			if (lastBreakdownPhase_ == audio::kBreakdownPhaseDrop) {
				const float rem = std::clamp(1.0f - breakdownProgressDisplay_, 0.0f, 1.0f);
				const int topBarW = std::max(24, lane.width - 28);
				const int topBarX = lane.left + 14;
				const int topBarY = lane.top + 3;
				DrawRectOutline2D(fb, topBarX, topBarY, topBarW, 5, 0x7A4868FFu);
				const int fillW = static_cast<int>(static_cast<float>(topBarW - 2) * rem);
				if (fillW > 0) {
					const uint32_t dropBarCol = LerpColor(0xFF34C8FFu, 0xFFE058FFu, rem);
					FillRect2D(fb, topBarX + 1, topBarY + 1, fillW, 3, dropBarCol);
				}

				// Glowing 20X BREAKDOWN corner frame accents
				const float pulse = 0.55f + 0.45f * std::sin(elapsedSeconds * 8.0f);
				const uint32_t frameCol = LerpColor(0xFF34C8FFu, 0xFFE058FFu, pulse);
				DrawLineClipped(fb, static_cast<float>(lane.left - 4), static_cast<float>(lane.top - 4), static_cast<float>(lane.left + 32), static_cast<float>(lane.top - 4), frameCol, true);
				DrawLineClipped(fb, static_cast<float>(lane.right - 32), static_cast<float>(lane.top - 4), static_cast<float>(lane.right + 4), static_cast<float>(lane.top - 4), frameCol, true);
				DrawLineClipped(fb, static_cast<float>(lane.left - 4), static_cast<float>(lane.bottom + 4), static_cast<float>(lane.left + 32), static_cast<float>(lane.bottom + 4), frameCol, true);
				DrawLineClipped(fb, static_cast<float>(lane.right - 32), static_cast<float>(lane.bottom + 4), static_cast<float>(lane.right + 4), static_cast<float>(lane.bottom + 4), frameCol, true);
			}
		}

		// Subtle active Arrangement/Break status + Genre | Key readout in bottom-left margin
		const music::GenreId displayGenre = audio_.IsAudioReady()
			? music::GenreFromIndex(telemetry.activeGenre)
			: activeGenre_;
		const music::Key displayKey = audio_.IsAudioReady()
			? music::Key{ static_cast<music::PitchClass>(telemetry.activeKeyRoot % 12u),
						  static_cast<music::ScaleType>(telemetry.activeKeyScale % 10u) }
			: activeKey_;
		if (telemetry.signatureBreakActive == 2u) {
			const music::SignatureBreak& sb = music::GetGenrePack(displayGenre).Break(telemetry.signatureBreakIndex);
			std::snprintf(buf.data(), buf.size(), sb.unisonStaccato ? "UNISON BREAK: %s" : "BREAK: %s", sb.name);
			DrawPixelTextShadowed(fb, 14, fb.Height() - 30, buf.data(), 1, 0xFFD850FFu, true);
		} else if (telemetry.signatureBreakActive == 1u) {
			const music::SignatureBreak& sb = music::GetGenrePack(displayGenre).Break(telemetry.signatureBreakIndex);
			DrawPixelTextShadowed(fb, 14, fb.Height() - 30, sb.unisonStaccato ? "U:UNISON QUEUED" : "N:BREAK QUEUED", 1, 0xFFD850FFu, false);
		} else if (playMode_ == ArenaPlayMode::LockInBuild ||
				   telemetry.songMode == static_cast<uint8_t>(music::SongMode::LockInBuild)) {
			const bool bridge = isEvolutionBridge_ || (telemetry.evolutionBridgeActive != 0u);
			const int targetWalls = (activeBuildTargetWalls_ > 0)
				? activeBuildTargetWalls_
				: static_cast<int>(std::max<uint8_t>(1u, telemetry.buildTargetSteps));
			const int shownWall = std::clamp(buildWallsResolved_ + 1, 1, targetWalls);
			if (switchBonusStreak_ > 0) {
				std::snprintf(buf.data(), buf.size(), "%s %d/%d | SWITCH X%d", bridge ? "BRIDGE" : "LOCK-IN", shownWall, targetWalls, 1 + switchBonusStreak_);
			} else {
				std::snprintf(buf.data(), buf.size(), "%s %d/%d | L:STEP U:UNISON", bridge ? "BRIDGE" : "LOCK-IN", shownWall, targetWalls);
			}
			DrawPixelTextShadowed(fb, 14, fb.Height() - 30, buf.data(), 1, pal.primary, false);
		} else {
			const music::ArrangementPhase arrPhase = static_cast<music::ArrangementPhase>(telemetry.arrangementPhase % 4u);
			std::snprintf(buf.data(), buf.size(), "FREE FLIGHT | E:SPEC H:100%% L:BUILD U:UNISON | %s", music::ArrangementPhaseName(arrPhase));
			DrawPixelTextShadowed(fb, 14, fb.Height() - 30, buf.data(), 1, pal.primary, false);
		}
		std::array<char, 24> keyNameBuf{};
		music::FormatKeyName(displayKey, keyNameBuf.data(), keyNameBuf.size());
		std::array<char, 56> genreKeyBuf{};
		std::snprintf(genreKeyBuf.data(), genreKeyBuf.size(), "%s | %s", music::GenreName(displayGenre), keyNameBuf.data());
		DrawPixelTextShadowed(fb, 14, fb.Height() - 18, genreKeyBuf.data(), 1, pal.peak, false);

		std::snprintf(buf.data(), buf.size(), "C:%s", vfx.CurrentPaletteName());
		const int palW = MeasurePixelTextWidth(buf.data(), 1);
		DrawPixelTextShadowed(fb, std::max(lane.right + 12, fb.Width() - 14 - palW), fb.Height() - 30, buf.data(), 1, pal.primary, false);

		std::snprintf(buf.data(), buf.size(), "V:%s", WingModeName(vfx.CurrentWingMode()));
		const int modeW = MeasurePixelTextWidth(buf.data(), 1);
		DrawPixelTextShadowed(fb, std::max(lane.right + 12, fb.Width() - 14 - modeW), fb.Height() - 18, buf.data(), 1, pal.peak, false);

		// Fading center/upper banner callout on major events
		if (bannerTimer_ > 0.0f && bannerText_[0] != '\0') {
			const float norm = std::clamp(bannerTimer_ / std::max(0.1f, bannerDuration_), 0.0f, 1.0f);
			const float fade = std::min(1.0f, norm * 2.2f);
			const int textW = MeasurePixelTextWidth(bannerText_.data(), 2);
			const int bx = (lane.left + lane.right - textW) / 2;
			const int by = lane.top + 84;
			DrawPixelTextShadowed(fb, bx, by, bannerText_.data(), 2, ScaleColor(bannerColor_, fade), true);
		}

		// Bottom of 3:4 corridor: 5-segment Audio Layer / Combo meter (Layers 0..4)
		const int meterMarginX = 18;
		const int meterLeft = lane.left + meterMarginX;
		const int meterW = std::max(80, lane.width - meterMarginX * 2);
		const int segGap = 6;
		const int segW = (meterW - segGap * 4) / 5;
		const int meterY = lane.bottom - 26;
		const int meterH = 7;
		const float tierProgress = ComboProgressInTier(combo_);

		for (int seg = 0; seg < 5; ++seg) {
			const int sx = meterLeft + seg * (segW + segGap);
			const LayerPalette segPal = SampleLayerPalette(static_cast<float>(seg));
			const uint32_t segColor = segPal.primary;

			DrawRectOutline2D(fb, sx, meterY, segW, meterH, 0x263850FFu);

			if (seg < static_cast<int>(activeLayer_)) {
				FillRect2D(fb, sx + 1, meterY + 1, segW - 2, meterH - 2, segColor);
			} else if (seg == static_cast<int>(activeLayer_)) {
				const int fillW = static_cast<int>(static_cast<float>(segW - 2) * tierProgress);
				if (fillW > 0) {
					FillRect2D(fb, sx + 1, meterY + 1, fillW, meterH - 2, segColor);
				}
				FillRect2D(fb, sx + 1, meterY + 1, std::min(3, segW - 2), meterH - 2, 0xE0FFFFFFu);
			}
		}

		// Bottom-most corridor edge: 16-step beat progress ticks
		const int stepY = lane.bottom - 10;
		const int cellW = std::max(4, meterW / 16);
		for (int step = 0; step < 16; ++step) {
			const int x0 = meterLeft + step * cellW + 2;
			const int x1 = meterLeft + (step + 1) * cellW - 2;
			const bool isCurrent = (static_cast<uint8_t>(step) == telemetry.stepInBar);
			const bool isQuarter = (step % 4) == 0;
			const uint32_t col = isCurrent ? 0xFFFFFFFFu : (isQuarter ? pal.primary : 0x1E2C42FFu);
			DrawLineClipped(fb, static_cast<float>(x0), static_cast<float>(stepY), static_cast<float>(x1), static_cast<float>(stepY), col, isCurrent);
			if (isCurrent) {
				DrawLineClipped(fb, static_cast<float>(x0), static_cast<float>(stepY - 1), static_cast<float>(x1), static_cast<float>(stepY - 1), col, true);
			}
		}

		// Game Over geometric overlay + crisp Pixel-HUD text centered in 3:4 corridor
		if (gameOver_) {
			const int cx = (lane.left + lane.right) / 2;
			const int cy = (lane.top + lane.bottom) / 2;
			const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 5.0f);
			const uint32_t alertCol = LerpColor(0x9E2448FFu, 0xFF4878FFu, pulse);
			const uint32_t promptCol = LerpColor(0x4A789EFFu, 0xB8F4FFFFu, pulse);

			DrawDiamond2D(fb, cx, cy - 16, 46, alertCol, true);
			DrawDiamond2D(fb, cx, cy - 16, 36, alertCol, true);
			DrawLineClipped(fb, static_cast<float>(cx - 26), static_cast<float>(cy - 42), static_cast<float>(cx + 26), static_cast<float>(cy + 10), alertCol, true);
			DrawLineClipped(fb, static_cast<float>(cx + 26), static_cast<float>(cy - 42), static_cast<float>(cx - 26), static_cast<float>(cy + 10), alertCol, true);

			const int py = cy + 56;
			DrawLineClipped(fb, static_cast<float>(cx - 12), static_cast<float>(py - 12), static_cast<float>(cx + 14), static_cast<float>(py), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx + 14), static_cast<float>(py), static_cast<float>(cx - 12), static_cast<float>(py + 12), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx - 12), static_cast<float>(py + 12), static_cast<float>(cx - 12), static_cast<float>(py - 12), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx - 48), static_cast<float>(py), static_cast<float>(cx - 24), static_cast<float>(py), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx + 24), static_cast<float>(py), static_cast<float>(cx + 48), static_cast<float>(py), promptCol, true);

			const char* restartText = "ENTER / R TO RESTART";
			const int rw = MeasurePixelTextWidth(restartText, 1);
			DrawPixelTextShadowed(fb, cx - rw / 2, py + 24, restartText, 1, promptCol, true);
		}
	}

} // namespace game
