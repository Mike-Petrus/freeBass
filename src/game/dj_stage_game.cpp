#include "game/dj_stage_game.h"

#include "math/math_utils.h"
#include "math/transform.h"
#include "music_core/stage_blueprint.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

namespace game {
	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		float DistanceSq(float x0, float y0, float x1, float y1) noexcept {
			const float dx = x1 - x0;
			const float dy = y1 - y0;
			return dx * dx + dy * dy;
		}

		math::Vec3f UnpackRgb01(uint32_t rgba) noexcept {
			const float r = static_cast<float>((rgba >> 24) & 0xFFu) / 255.0f;
			const float g = static_cast<float>((rgba >> 16) & 0xFFu) / 255.0f;
			const float b = static_cast<float>((rgba >> 8) & 0xFFu) / 255.0f;
			return math::Vec3f{ r, g, b };
		}

		const char* MutatorCalloutForBus(uint8_t busIdx, bool newAltState) noexcept {
			switch (busIdx) {
			case 0u: return newAltState ? "RUMBLE SUB+ ON" : "909 KICK ON";
			case 1u: return newAltState ? "INDUSTRIAL PERC" : "909 HATS ON";
			case 2u: return newAltState ? "ACID 303 ON" : "ROLLING SUB ON";
			case 3u: return newAltState ? "SAW ARP ON" : "WAREHOUSE STABS";
			default: return "MUTATOR TOGGLED";
			}
		}

	} // namespace

	DjStageGame::DjStageGame(audio::DjAudioEngine& audioEngine)
		: audio_(audioEngine) {
		BuildShipMeshes();
	}

	void DjStageGame::BuildShipMeshes() {
		// Bus 0: Heavy Wide Hex-Core (Crimson / White-Hot)
		{
			WireMesh m;
			m.vertices = {
				{  0.00f,  0.86f,  0.00f }, // 0: Front ram nose
				{  0.56f,  0.48f,  0.06f }, // 1: Front-right shoulder
				{  0.86f, -0.10f,  0.00f }, // 2: Outer-right hull
				{  0.52f, -0.68f, -0.04f }, // 3: Rear-right thruster
				{ -0.52f, -0.68f, -0.04f }, // 4: Rear-left thruster
				{ -0.86f, -0.10f,  0.00f }, // 5: Outer-left hull
				{ -0.56f,  0.48f,  0.06f }, // 6: Front-left shoulder
				{  0.00f,  0.10f,  0.40f }, // 7: Dorsal hex cap
				{  0.00f, -0.25f, -0.30f }  // 8: Ventral core keel
			};
			m.edges = {
				{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 0 },
				{ 7, 0 }, { 7, 1 }, { 7, 2 }, { 7, 5 }, { 7, 6 }, { 7, 3 }, { 7, 4 },
				{ 8, 0 }, { 8, 2 }, { 8, 3 }, { 8, 4 }, { 8, 5 }, { 1, 6 }
			};
			shipMeshes_[0] = m;
		}

		// Bus 1: Sleek Twin-Needle Dart (Electric Cyan)
		{
			WireMesh m;
			m.vertices = {
				{  0.22f,  1.12f,  0.00f }, // 0: Right needle tip
				{ -0.22f,  1.12f,  0.00f }, // 1: Left needle tip
				{  0.14f,  0.22f,  0.10f }, // 2: Right inner bridge
				{ -0.14f,  0.22f,  0.10f }, // 3: Left inner bridge
				{  0.76f, -0.66f, -0.05f }, // 4: Right swept wingtip
				{ -0.76f, -0.66f, -0.05f }, // 5: Left swept wingtip
				{  0.00f, -0.45f,  0.34f }, // 6: Dorsal spine
				{  0.00f, -0.80f,  0.00f }  // 7: Tail stinger
			};
			m.edges = {
				{ 0, 2 }, { 1, 3 }, { 2, 3 },
				{ 0, 4 }, { 1, 5 }, { 4, 7 }, { 5, 7 },
				{ 2, 4 }, { 3, 5 }, { 2, 6 }, { 3, 6 }, { 6, 7 }, { 4, 6 }, { 5, 6 }
			};
			shipMeshes_[1] = m;
		}

		// Bus 2: Twin-Prong Resonator (Acid Emerald / Gold)
		{
			WireMesh m;
			m.vertices = {
				{  0.42f,  0.96f,  0.00f }, // 0: Right resonator prong tip
				{ -0.42f,  0.96f,  0.00f }, // 1: Left resonator prong tip
				{  0.28f,  0.05f,  0.12f }, // 2: Right fork neck
				{ -0.28f,  0.05f,  0.12f }, // 3: Left fork neck
				{  0.64f, -0.48f, -0.05f }, // 4: Right stabilizer fin
				{ -0.64f, -0.48f, -0.05f }, // 5: Left stabilizer fin
				{  0.00f, -0.78f,  0.00f }, // 6: Rear bass chamber
				{  0.00f,  0.42f,  0.32f }, // 7: Resonance emitter apex
				{  0.00f, -0.22f, -0.28f }  // 8: Sub keel
			};
			m.edges = {
				{ 0, 2 }, { 1, 3 }, { 0, 4 }, { 1, 5 },
				{ 2, 3 }, { 4, 6 }, { 5, 6 }, { 2, 6 }, { 3, 6 },
				{ 7, 0 }, { 7, 1 }, { 7, 2 }, { 7, 3 },
				{ 8, 2 }, { 8, 3 }, { 8, 6 }
			};
			shipMeshes_[2] = m;
		}

		// Bus 3: Angular Delta Prism (Ultraviolet / Magenta)
		{
			WireMesh m;
			m.vertices = {
				{  0.00f,  1.06f,  0.00f }, // 0: Delta nose
				{  0.84f, -0.58f,  0.00f }, // 1: Right wing corner
				{ -0.84f, -0.58f,  0.00f }, // 2: Left wing corner
				{  0.00f, -0.30f,  0.44f }, // 3: Top prism apex
				{  0.00f, -0.30f, -0.38f }, // 4: Bottom prism apex
				{  0.36f, -0.74f,  0.04f }, // 5: Right inner notch
				{ -0.36f, -0.74f,  0.04f }  // 6: Left inner notch
			};
			m.edges = {
				{ 0, 1 }, { 0, 2 }, { 1, 5 }, { 5, 6 }, { 6, 2 },
				{ 3, 0 }, { 3, 1 }, { 3, 2 }, { 3, 5 }, { 3, 6 },
				{ 4, 0 }, { 4, 1 }, { 4, 2 }, { 4, 5 }, { 4, 6 }
			};
			shipMeshes_[3] = m;
		}
	}

	void DjStageGame::Reset(VfxRenderer& vfx) {
		for (auto& p : projectiles_) { p.active = false; }
		for (auto& r : pulseRings_) { r.active = false; }
		for (auto& e : enemies_) { e.active = false; }
		for (auto& o : bonusOrbs_) { o.active = false; }
		for (auto& a : bossAttacks_) { a.active = false; }
		for (auto& s : fillSweeps_) { s.active = false; }
		for (auto& w : peakShockwaves_) { w.active = false; }

		boss_ = DjBossState{};
		outcome_ = StageOutcome::Playing;
		shields_ = kDjMaxShields;
		score_ = 0;
		midBossDefeated_ = false;
		bossesDefeated_ = 0;

		shipX_ = 0.0f;
		shipTilt_ = 0.0f;
		activeBus_ = 0u;
		prevShipBus_ = 0u;
		hasPendingBusSync_ = false;
		pendingBusSyncTarget_ = 0u;
		flipProgress_ = 1.0f;
		flipDir_ = 1.0f;
		lastShipGlow_ = ComputeShipGlow(audio::DjAudioEngine::kDefaultBusVolume, 0.0f, false);

		invulnTimer_ = 0.0f;
		damageFlash_ = 0.0f;
		beatDashFlash_ = 0.0f;
		shakeTimer_ = 0.0f;
		shakeIntensity_ = 0.0f;
		sparkAccum_ = 0.0f;
		filterHoldAmount_ = 0.0f;
		prevLiveFilterHeld_ = false;

		const audio::DjTelemetry initialTel = audio_.ReadTelemetry();
		prevBar_ = initialTel.currentBar;
		prevBarInPhrase_ = initialTel.barInPhrase;
		fillExecutedThisBar_ = false;
		prevSectionKind_ = initialTel.sectionKind;
		telemetryPrimed_ = false;
		bossAttackBeatCounter_ = 0u;
		prevBeatPhase_ = initialTel.beatPhase;
		hasTriggeredBreakdownWing_ = false;

		prevBusUnlocked_ = initialTel.busUnlocked;
		prevBusCoolingDown_ = initialTel.busCoolingDown;
		prevBusHitCounter_ = initialTel.busHitCounter;

		lastSpawnedWeapon_ = DjWeaponKind::AoEPulseRing;
		lastSpawnedDamage_ = 0.0f;
		lastSpawnedAoERadius_ = 0.0f;
		bannerText_[0] = '\0';
		bannerTimer_ = 0.0f;
		calloutText_[0] = '\0';
		calloutTimer_ = 0.0f;

		vfx.Particles().Clear();
		vfx.Camera().SetShake(0.0f, 0.0f);
		vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
		vfx.SetPalette(PaletteId::CyberNeon);
		vfx.TriggerWingMode(WingMode::SpectrumBars);
	}

	float DjStageGame::NextRand01() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = (x == 0u) ? 0x9E3779B9u : x;
		return static_cast<float>(rngState_ & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	void DjStageGame::SetBanner(const char* text, uint32_t color, float duration) noexcept {
		std::snprintf(bannerText_, sizeof(bannerText_), "%s", text != nullptr ? text : "");
		bannerColor_ = color;
		bannerTimer_ = duration;
	}

	void DjStageGame::SetCallout(const char* text, uint32_t color, float duration) noexcept {
		std::snprintf(calloutText_, sizeof(calloutText_), "%s", text != nullptr ? text : "");
		calloutColor_ = color;
		calloutTimer_ = duration;
	}

	void DjStageGame::ClearActiveHazards() noexcept {
		for (DjEnemy& e : enemies_) {
			e.active = false;
		}
		for (DjBossAttack& a : bossAttacks_) {
			a.active = false;
		}
	}

	void DjStageGame::SpawnFillSweepWave(uint32_t color) noexcept {
		for (DjFillSweepWave& sw : fillSweeps_) {
			if (!sw.active) {
				sw.y = kDjRailY;
				sw.speed = 19.0f;
				sw.damage = 3.2f;
				sw.sweepId = nextSweepId_++;
				sw.color = color;
				sw.active = true;
				return;
			}
		}
		fillSweeps_[0] = DjFillSweepWave{ kDjRailY, 19.0f, 3.2f, nextSweepId_++, color, true };
	}

	void DjStageGame::SpawnPeakShockwave(uint32_t color) noexcept {
		for (DjPeakShockwave& pw : peakShockwaves_) {
			if (!pw.active) {
				pw.progress = 0.0f;
				pw.duration = 0.65f;
				pw.color = color;
				pw.active = true;
				return;
			}
		}
		peakShockwaves_[0] = DjPeakShockwave{ 0.0f, 0.65f, color, true };
	}

	void DjStageGame::SpawnBonusOrb(float x, float y, bool highValue) noexcept {
		for (DjBonusOrb& orb : bonusOrbs_) {
			if (!orb.active) {
				orb.x = std::clamp(x, -kDjRailHalfWidth, kDjRailHalfWidth);
				orb.y = y;
				orb.vy = highValue ? -3.3f : -2.8f;
				orb.phase = NextRand01() * kTwoPi;
				orb.value = highValue ? 250 : 100;
				orb.color = highValue ? 0x38FF9CFFu : 0x48E8FFFFu;
				orb.highValue = highValue;
				orb.active = true;
				return;
			}
		}
	}

	bool DjStageGame::SpawnEnemyForTest(DjEnemyKind kind, float x, float y, float hp) noexcept {
		for (DjEnemy& e : enemies_) {
			if (!e.active) {
				e.kind = kind;
				e.x = x;
				e.anchorX = x;
				e.y = y;
				e.hp = hp;
				e.maxHp = hp;
				e.hitFlash = 0.0f;
				e.lastHitPierceId = 0u;
				e.lastHitRingId = 0u;
				e.active = true;
				switch (kind) {
				case DjEnemyKind::SwarmCluster:
					e.vy = -2.6f;
					e.weaveAmp = 0.35f;
					e.weaveFreq = 2.4f;
					e.radius = 0.40f;
					e.scoreValue = 100;
					break;
				case DjEnemyKind::ArmoredCruiser:
					e.vy = -1.75f;
					e.weaveAmp = 0.0f;
					e.weaveFreq = 0.0f;
					e.radius = 0.56f;
					e.scoreValue = 250;
					break;
				case DjEnemyKind::WeavingPhantom:
					e.vy = -2.25f;
					e.weaveAmp = 1.35f;
					e.weaveFreq = 2.8f;
					e.radius = 0.46f;
					e.scoreValue = 200;
					break;
				}
				return true;
			}
		}
		return false;
	}

	void DjStageGame::SetShieldsForTest(int shields) noexcept {
		shields_ = std::clamp(shields, 0, kDjMaxShields);
		if (shields_ == 0) {
			outcome_ = StageOutcome::Failed;
			ClearActiveHazards();
		}
	}

	void DjStageGame::DamageBossForTest(float baseDamage, uint8_t weaponBus, VfxRenderer& vfx) noexcept {
		DamageBoss(baseDamage, weaponBus, vfx);
	}

	void DjStageGame::SpawnWaveForBar(uint32_t bar,
									  music::StageSectionKind sec,
									  const audio::DjTelemetry& telemetry) noexcept {
		if (sec == music::StageSectionKind::MidBoss ||
			sec == music::StageSectionKind::ApexBoss ||
			sec == music::StageSectionKind::Outro) {
			return;
		}

		if (sec == music::StageSectionKind::BreakdownBonus ||
			sec == music::StageSectionKind::BreakdownFallback) {
			const bool bonus = (sec == music::StageSectionKind::BreakdownBonus);
			const int count = bonus ? 5 : 3;
			for (int i = 0; i < count; ++i) {
				const float u = (count > 1)
					? (static_cast<float>(i) / static_cast<float>(count - 1) * 2.0f - 1.0f)
					: 0.0f;
				const float waveShift = std::sin(static_cast<float>(bar) * 0.9f + static_cast<float>(i) * 0.6f) * 1.1f;
				const float ox = std::clamp(u * (kDjRailHalfWidth * 0.72f) + waveShift, -kDjRailHalfWidth, kDjRailHalfWidth);
				const float oy = kArenaHalfH + 0.6f + static_cast<float>(i) * 0.9f;
				SpawnBonusOrb(ox, oy, bonus);
			}
			return;
		}

		const bool peakDrop = (sec == music::StageSectionKind::PeakDrop);
		const int64_t scoreMul = peakDrop ? 2 : 1;

		// Keep enemy density calm and musical — always leave wide dodge lanes on the 1D rail.
		if (sec == music::StageSectionKind::Intro) {
			const int swarmCount = (bar >= 8u) ? 4 : 3;
			const float center = std::sin(static_cast<float>(bar) * 1.15f) * 2.1f;
			for (int i = 0; i < swarmCount; ++i) {
				const float spread = (static_cast<float>(i) - 0.5f * static_cast<float>(swarmCount - 1)) * 1.35f;
				const float sx = std::clamp(center + spread, -kDjRailHalfWidth + 0.35f, kDjRailHalfWidth - 0.35f);
				const float sy = kArenaHalfH + 0.6f + std::abs(spread) * 0.45f;
				if (SpawnEnemyForTest(DjEnemyKind::SwarmCluster, sx, sy, 2.2f)) {
					for (DjEnemy& e : enemies_) {
						if (e.active && std::abs(e.x - sx) < 0.02f && std::abs(e.y - sy) < 0.02f) {
							e.phase = static_cast<float>(i) * 0.65f;
							e.scoreValue = 100 * scoreMul;
							break;
						}
					}
				}
			}
			return;
		}

		// GrooveBuild or PeakDrop: mix SwarmClusters with Cruisers (Bus 2) and Phantoms (Bus 3)
		const float laneSlot = (static_cast<float>(bar % 4u) - 1.5f) * 1.85f;
		const float cruiserX = std::clamp(laneSlot, -kDjRailHalfWidth + 0.5f, kDjRailHalfWidth - 0.5f);
		if (telemetry.busUnlocked[2] || bar >= 16u) {
			SpawnEnemyForTest(DjEnemyKind::ArmoredCruiser, cruiserX, kArenaHalfH + 0.9f, peakDrop ? 8.0f : 6.2f);
		}
		if (telemetry.busUnlocked[3] || bar >= 20u) {
			const float phantomX = std::clamp(-cruiserX * 0.75f, -kDjRailHalfWidth + 1.4f, kDjRailHalfWidth - 1.4f);
			SpawnEnemyForTest(DjEnemyKind::WeavingPhantom, phantomX, kArenaHalfH + 1.5f, peakDrop ? 5.6f : 4.4f);
		}
		const int swarmN = peakDrop ? 4 : 3;
		for (int i = 0; i < swarmN; ++i) {
			const float sx = std::clamp(-kDjRailHalfWidth * 0.68f + static_cast<float>(i) * 2.15f,
										-kDjRailHalfWidth + 0.35f,
										kDjRailHalfWidth - 0.35f);
			SpawnEnemyForTest(DjEnemyKind::SwarmCluster, sx, kArenaHalfH + 2.2f + static_cast<float>(i) * 0.45f, peakDrop ? 2.8f : 2.2f);
		}
		for (DjEnemy& e : enemies_) {
			if (e.active && e.y > kArenaHalfH + 0.4f) {
				e.scoreValue *= scoreMul;
			}
		}
	}

	void DjStageGame::StartBossEncounter(DjBossKind kind,
										  const audio::DjTelemetry& telemetry,
										  VfxRenderer& vfx) noexcept {
		ClearActiveHazards();
		boss_ = DjBossState{};
		boss_.kind = kind;
		boss_.x = 0.0f;
		boss_.y = kArenaHalfH + 1.8f;
		boss_.targetY = 4.65f;
		boss_.maxHp = (kind == DjBossKind::ApexBoss) ? 72.0f : 46.0f;
		boss_.hp = boss_.maxHp;
		boss_.startBar = (kind == DjBossKind::ApexBoss) ? kDjApexBossStartBar : kDjMidBossStartBar;
		boss_.endBar = (kind == DjBossKind::ApexBoss) ? kDjApexBossEndBar : kDjMidBossEndBar;
		boss_.vulnerableBus = ComputeBossVulnerableBus(telemetry.currentBar, boss_.startBar, telemetry.busUnlocked);
		boss_.retreating = false;
		boss_.active = true;

		if (kind == DjBossKind::MidBoss) {
			SetBanner("MID-BOSS: THE GATEKEEPER", 0xFFAE38FFu, 2.4f);
			vfx.SetPalette(PaletteId::MoltenObsidian);
		} else {
			SetBanner("APEX BOSS: THE ARCHITECT", 0xFF2E54FFu, 2.6f);
			vfx.SetPalette(PaletteId::BloodMoonMetal);
		}
		vfx.TriggerRailFlash(GetBusVisualTheme(boss_.vulnerableBus).primaryColor, 0.9f);
		vfx.TriggerWingFlashWave(GetBusVisualTheme(boss_.vulnerableBus).primaryColor);
	}

	void DjStageGame::DamageBoss(float baseDamage, uint8_t weaponBus, VfxRenderer& vfx) noexcept {
		if (!boss_.active || boss_.retreating || outcome_ != StageOutcome::Playing) {
			return;
		}
		const float mul = (weaponBus == boss_.vulnerableBus) ? kDjBossVulnerableMultiplier : 1.0f;
		boss_.hp -= baseDamage * mul;
		boss_.hitFlash = 1.0f;

		if (boss_.hp <= 0.0f) {
			boss_.hp = 0.0f;
			boss_.active = false;
			for (DjBossAttack& a : bossAttacks_) {
				a.active = false;
			}

			const DjBossKind defeatedKind = boss_.kind;
			const int64_t jackpot = (defeatedKind == DjBossKind::ApexBoss) ? kDjApexBossJackpot : kDjMidBossJackpot;
			score_ += jackpot;
			++bossesDefeated_;

			if (shields_ < kDjMaxShields) {
				++shields_;
			}

			const uint32_t themeCol = GetBusVisualTheme(boss_.vulnerableBus).primaryColor;
			vfx.Particles().SpawnBurst(boss_.x, boss_.y, 160, 2.5f, 11.5f, 0.95f, themeCol, 2, 2.2f);
			vfx.Particles().SpawnBurst(boss_.x, boss_.y, 90, 1.5f, 8.5f, 0.75f, 0xFFFFFFFFu, 2, 2.8f);
			vfx.SpawnShockwave(boss_.x, boss_.y, themeCol);
			vfx.SpawnShockwave(boss_.x, boss_.y, 0xFFFFFFFFu);
			SpawnPeakShockwave(themeCol);
			vfx.TriggerRailFlash(0xFFFFFFFFu, 1.0f);
			vfx.TriggerWingFlashWave(themeCol);
			shakeTimer_ = 0.45f;
			shakeIntensity_ = 0.36f;

			if (defeatedKind == DjBossKind::MidBoss) {
				midBossDefeated_ = true;
				audio_.NotifyMidBossDefeated();
				SetBanner("MID-BOSS SHATTERED! +1 SHIELD", 0x38FF9CFFu, 2.6f);
				SetCallout("BREAKDOWN BONUS ARMED", 0x38FF9CFFu, 2.2f);
			} else {
				SetBanner("APEX BOSS SHATTERED! +5000", 0xFFE058FFu, 2.6f);
				SetCallout("+1 SHIELD RESTORED", 0x38FF9CFFu, 2.0f);
			}
		}
	}

	void DjStageGame::DamagePlayer(VfxRenderer& vfx) noexcept {
		if (invulnTimer_ > 0.0f || outcome_ != StageOutcome::Playing) {
			return;
		}
		shields_ = std::max(0, shields_ - 1);
		invulnTimer_ = kDjInvulnDuration;
		damageFlash_ = 1.0f;
		shakeTimer_ = 0.30f;
		shakeIntensity_ = 0.28f;

		vfx.Particles().SpawnBurst(shipX_, kDjRailY, 44, 2.0f, 8.5f, 0.55f, 0xFF2848FFu, 2, 3.0f);
		vfx.TriggerRailFlash(0xFF2848FFu, 1.0f);
		SetCallout("SHIELD HIT!", 0xFF2848FFu, 1.2f);

		if (shields_ == 0) {
			outcome_ = StageOutcome::Failed;
			ClearActiveHazards();
			SetBanner("MIX COLLAPSED — PRESS R TO RETRY", 0xFF2848FFu, 10.0f);
		}
	}

	void DjStageGame::HandleBusUnlockAndSectionEvents(const audio::DjTelemetry& telemetry, VfxRenderer& vfx) noexcept {
		// Detect bus unlocks -> crisp HUD banners
		for (uint8_t b = 1u; b < audio::kDjBusCount; ++b) {
			if (telemetry.busUnlocked[b] && !prevBusUnlocked_[b]) {
				const char* msg = "BUS ONLINE";
				if (b == 1u) msg = "HATS ONLINE [Q/E]";
				else if (b == 2u) msg = "BASS ONLINE [Q/E]";
				else if (b == 3u) msg = "SYNTH ONLINE [Q/E]";
				SetBanner(msg, GetBusVisualTheme(b).primaryColor, 2.2f);
				vfx.TriggerRailFlash(GetBusVisualTheme(b).primaryColor, 0.75f);
			}
		}
		prevBusUnlocked_ = telemetry.busUnlocked;

		// Detect Phrase-Locked Peak Transition (rising edge of busCoolingDown)
		for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
			if (telemetry.busCoolingDown[b] && !prevBusCoolingDown_[b]) {
				const uint32_t col = GetBusVisualTheme(b).primaryColor;
				SpawnPeakShockwave(col);
				vfx.SpawnShockwave(shipX_, kDjRailY, col);
				vfx.TriggerRailFlash(0xFFFFFFFFu, 1.0f);
				vfx.TriggerWingFlashWave(col);
				shakeTimer_ = std::max(shakeTimer_, 0.22f);
				shakeIntensity_ = std::max(shakeIntensity_, 0.18f);
				SetCallout("PEAK SHIFT!", col, 1.6f);
			}
		}
		prevBusCoolingDown_ = telemetry.busCoolingDown;

		const auto sec = static_cast<music::StageSectionKind>(telemetry.sectionKind);

		if (!telemetryPrimed_) {
			telemetryPrimed_ = true;
			prevBar_ = telemetry.currentBar;
			prevBarInPhrase_ = telemetry.barInPhrase;
			prevSectionKind_ = telemetry.sectionKind;
			if (sec == music::StageSectionKind::MidBoss && !midBossDefeated_) {
				StartBossEncounter(DjBossKind::MidBoss, telemetry, vfx);
			} else if (sec == music::StageSectionKind::ApexBoss) {
				StartBossEncounter(DjBossKind::ApexBoss, telemetry, vfx);
			}
			return;
		}

		// Detect stage completion at end of Bar 64 (looping Bar 63 -> 0 or reaching totalBars)
		if ((prevBar_ >= 56u && telemetry.currentBar < 8u) ||
			telemetry.currentBar >= telemetry.totalBars) {
			if (outcome_ == StageOutcome::Playing) {
				outcome_ = StageOutcome::Completed;
				ClearActiveHazards();
				boss_.active = false;
				vfx.TriggerWingFlashWave(0x38FF9CFFu);
				SetBanner("STAGE COMPLETE!", 0x38FF9CFFu, 10.0f);
			}
			prevBar_ = telemetry.currentBar;
			prevSectionKind_ = telemetry.sectionKind;
			return;
		}

		// Section transitions
		if (telemetry.sectionKind != prevSectionKind_) {
			switch (sec) {
			case music::StageSectionKind::GrooveBuild:
				vfx.SetPalette(PaletteId::AstralUltraviolet);
				vfx.TriggerNextNormalWingMode();
				SetBanner("GROOVE BUILD", 0x78FFB8FFu, 1.8f);
				break;
			case music::StageSectionKind::MidBoss:
				if (!boss_.active && !midBossDefeated_) {
					StartBossEncounter(DjBossKind::MidBoss, telemetry, vfx);
				}
				break;
			case music::StageSectionKind::BreakdownBonus:
				ClearActiveHazards();
				vfx.SetBreakdownState(audio::kBreakdownPhaseDrop, 0.0f);
				vfx.TriggerBreakdownWingMode();
				vfx.SetPalette(PaletteId::AcidEmerald);
				hasTriggeredBreakdownWing_ = true;
				SetBanner("BREAKDOWN BONUS — VISUALIZER MERGE", 0x38FF9CFFu, 2.5f);
				break;
			case music::StageSectionKind::BreakdownFallback:
				ClearActiveHazards();
				vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
				vfx.SetPalette(PaletteId::CyberNeon);
				SetBanner("BREAKDOWN BREATHER — REGROUP", 0x70D8FFFFu, 2.2f);
				break;
			case music::StageSectionKind::PeakDrop:
				if (hasTriggeredBreakdownWing_) {
					vfx.TriggerBreakdownExhale();
					hasTriggeredBreakdownWing_ = false;
				} else {
					vfx.TriggerBreakdownDropImpact();
				}
				vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
				vfx.SetPalette(PaletteId::SynthwaveSunset);
				vfx.TriggerNextNormalWingMode();
				SetBanner("PEAK DROP — 2X SCORE", 0xFF4CD8FFu, 2.2f);
				break;
			case music::StageSectionKind::ApexBoss:
				if (!boss_.active) {
					StartBossEncounter(DjBossKind::ApexBoss, telemetry, vfx);
				}
				break;
			case music::StageSectionKind::Outro:
				ClearActiveHazards();
				vfx.SetPalette(PaletteId::GlacialGold);
				SetBanner("OUTRO — FINAL MIX", 0xFFE058FFu, 2.2f);
				break;
			default:
				break;
			}
		}

		// Also allow direct bar entry into Boss sections if jumped via telemetry
		if (!boss_.active && sec == music::StageSectionKind::MidBoss && !midBossDefeated_ &&
			telemetry.currentBar >= kDjMidBossStartBar && telemetry.currentBar < kDjMidBossEndBar) {
			StartBossEncounter(DjBossKind::MidBoss, telemetry, vfx);
		} else if (!boss_.active && sec == music::StageSectionKind::ApexBoss &&
				   telemetry.currentBar >= kDjApexBossStartBar && telemetry.currentBar < kDjApexBossEndBar &&
				   bossesDefeated_ < 2) {
			StartBossEncounter(DjBossKind::ApexBoss, telemetry, vfx);
		}

		// Non-punitive Boss retreat on phrase boundary when section ends
		if (boss_.active && !boss_.retreating) {
			const bool pastMid = (boss_.kind == DjBossKind::MidBoss) &&
								 (telemetry.currentBar >= kDjMidBossEndBar || sec != music::StageSectionKind::MidBoss);
			const bool pastApex = (boss_.kind == DjBossKind::ApexBoss) &&
								  (telemetry.currentBar >= kDjApexBossEndBar || sec != music::StageSectionKind::ApexBoss);
			if (pastMid || pastApex) {
				boss_.retreating = true;
				for (DjBossAttack& a : bossAttacks_) {
					a.active = false;
				}
				SetCallout("BOSS RETREATED — CLEAN TRANSITION", 0x70D8FFFFu, 1.8f);
			}
		}

		// Spawn bar-driven wave on bar change
		if (telemetry.currentBar != prevBar_) {
			fillExecutedThisBar_ = false;
			SpawnWaveForBar(telemetry.currentBar, sec, telemetry);
			if (boss_.active && !boss_.retreating) {
				const uint8_t newVuln = ComputeBossVulnerableBus(telemetry.currentBar, boss_.startBar, telemetry.busUnlocked);
				if (newVuln != boss_.vulnerableBus) {
					boss_.vulnerableBus = newVuln;
					SetCallout(GetBusVisualTheme(newVuln).shortName, GetBusVisualTheme(newVuln).primaryColor, 1.1f);
				}
			}
		}

		prevBar_ = telemetry.currentBar;
		prevBarInPhrase_ = telemetry.barInPhrase;
		prevSectionKind_ = telemetry.sectionKind;
	}

	void DjStageGame::HandleControls(float dt,
									 const InputState& input,
									 const audio::DjTelemetry& telemetry,
									 VfxRenderer& vfx) noexcept {
		// Sync active bus cleanly with telemetry unless we have a local bus switch in flight
		if (hasPendingBusSync_) {
			if (telemetry.activeBus == pendingBusSyncTarget_) {
				hasPendingBusSync_ = false;
			}
		} else {
			activeBus_ = std::min<uint8_t>(telemetry.activeBus, static_cast<uint8_t>(audio::kDjBusCount - 1u));
		}

		if (outcome_ != StageOutcome::Playing) {
			return;
		}

		// 1. 1D Rail movement
		const float moveVx = input.railMoveX * kDjShipSpeed;
		shipX_ = std::clamp(shipX_ + moveVx * dt, -kDjRailHalfWidth, kDjRailHalfWidth);
		const float targetTilt = -input.railMoveX * 0.28f;
		shipTilt_ += (targetTilt - shipTilt_) * std::min(1.0f, dt * 14.0f);

		// 2. Bus Cycling + 3D Barrel-Roll Flip (skipping locked buses)
		if (input.busCycleDelta != 0) {
			const uint8_t nextBus = FindNextUnlockedBus(activeBus_, static_cast<int>(input.busCycleDelta), telemetry.busUnlocked);
			if (nextBus != activeBus_) {
				prevShipBus_ = activeBus_;
				activeBus_ = nextBus;
				hasPendingBusSync_ = true;
				pendingBusSyncTarget_ = nextBus;
				flipProgress_ = 0.0f;
				flipDir_ = (input.busCycleDelta > 0) ? 1.0f : -1.0f;
				audio_.SetActiveBus(nextBus);
				SetCallout(GetBusVisualTheme(nextBus).shipFormName, GetBusVisualTheme(nextBus).primaryColor, 1.0f);
			}
		}

		if (flipProgress_ < 1.0f) {
			flipProgress_ = std::min(1.0f, flipProgress_ + dt / kDjShipFlipDuration);
		}

		// 3. Volume Fader Control (W/S, Up/Down, R2/L2)
		if (std::abs(input.volumeRate) > 1e-4f) {
			audio_.NudgeActiveBusVolume(input.volumeRate * kDjVolumeRatePerSec * dt);
		}

		// 4. Deck Slot 1: Live Filter (Hold)
		if (input.liveFilterHeld != prevLiveFilterHeld_) {
			audio_.SetLiveFilterHeld(input.liveFilterHeld);
			if (!input.liveFilterHeld && prevLiveFilterHeld_) {
				// Release bass-return pulse ring
				const uint32_t col = GetBusVisualTheme(activeBus_).primaryColor;
				vfx.SpawnShockwave(shipX_, kDjRailY, col);
				vfx.TriggerRailFlash(col, 0.65f);
				SetCallout("FILTER DROP!", col, 1.0f);
			} else if (input.liveFilterHeld) {
				SetCallout("LIVE FILTER", 0xFFAE38FFu, 0.9f);
			}
			prevLiveFilterHeld_ = input.liveFilterHeld;
		}
		const float targetFilterVisual = (input.liveFilterHeld || telemetry.liveFilterActive) ? 1.0f : 0.0f;
		filterHoldAmount_ += (targetFilterVisual - filterHoldAmount_) * std::min(1.0f, dt * 8.0f);

		// 5. Deck Slot 2: Pattern / Arp Mutator (Tap)
		if (input.mutatorPressed && telemetry.busUnlocked[activeBus_]) {
			audio_.ToggleActiveBusMutator();
			const bool nextAlt = !telemetry.busAltActive[activeBus_];
			SetCallout(MutatorCalloutForBus(activeBus_, nextAlt), 0x38FF9CFFu, 1.3f);
		}

		// 6. Deck Slot 3: Quantized Bar-4 Fill (Tap to Arm)
		if (input.fillPressed) {
			audio_.ArmQuantizedFill();
			SetCallout("BAR-4 FILL ARMED", 0xFF42D0FFu, 1.4f);
		}

		// Execute quantized fill clearing pulse wave when Bar 4 of phrase fires with fillArmed
		if (telemetry.barInPhrase == 3u && telemetry.fillArmed && !fillExecutedThisBar_) {
			fillExecutedThisBar_ = true;
			SpawnFillSweepWave(0xFF42D0FFu);
			vfx.TriggerRailFlash(0xFF42D0FFu, 0.85f);
			SetCallout("QUANTIZED FILL!", 0xFF42D0FFu, 1.3f);
		}
	}

	void DjStageGame::FireBeatSyncedWeapon(uint8_t busIdx,
										   const audio::DjTelemetry& telemetry,
										   VfxRenderer& vfx) noexcept {
		const float vol = std::clamp(telemetry.busVolume[busIdx], 0.0f, 1.0f);
		if (vol <= kDjMinFireVolume || !telemetry.busUnlocked[busIdx]) {
			return;
		}
		const bool alt = telemetry.busAltActive[busIdx];
		const bool cooling = telemetry.busCoolingDown[busIdx];
		const DjWeaponKind weapon = WeaponForBus(busIdx);
		const float dmg = ComputeWeaponDamage(weapon, vol, alt, cooling);
		const BusVisualTheme& theme = GetBusVisualTheme(busIdx);
		const bool inDrive = (!cooling && vol >= kDjDriveZoneThreshold);
		const uint32_t projColor = inDrive ? LerpColor(theme.primaryColor, theme.overdriveColor, 0.45f) : theme.primaryColor;

		lastSpawnedWeapon_ = weapon;
		lastSpawnedDamage_ = dmg;

		const auto allocProjectile = [&]() noexcept -> DjProjectile* {
			for (DjProjectile& p : projectiles_) {
				if (!p.active) {
					return &p;
				}
			}
			return &projectiles_[0];
		};

		switch (weapon) {
		case DjWeaponKind::AoEPulseRing: {
			const float maxR = ComputeAoERadius(vol, cooling);
			lastSpawnedAoERadius_ = maxR;
			DjPulseRing* slot = &pulseRings_[0];
			for (DjPulseRing& r : pulseRings_) {
				if (!r.active) {
					slot = &r;
					break;
				}
			}
			slot->x = shipX_;
			slot->y = kDjRailY + 0.15f;
			slot->radius = 0.42f;
			slot->maxRadius = maxR;
			slot->age = 0.0f;
			slot->duration = 0.34f + vol * 0.08f;
			slot->damage = dmg;
			slot->color = projColor;
			slot->ringId = nextRingId_++;
			slot->weaponBus = 0u;
			slot->active = true;

			vfx.TriggerRailFlash(projColor, 0.35f + vol * 0.45f);
			vfx.Particles().SpawnBurst(shipX_, kDjRailY + 0.2f, 10, 2.0f, 5.5f, 0.24f, projColor, 1, 3.5f);
			break;
		}

		case DjWeaponKind::RapidPinpointStream: {
			const int count = (alt || inDrive) ? 3 : 2;
			const float speed = 17.5f + vol * 4.5f;
			for (int i = 0; i < count; ++i) {
				DjProjectile* p = allocProjectile();
				*p = DjProjectile{};
				const float offset = (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 0.26f;
				p->x = shipX_ + offset;
				p->baseX = p->x;
				p->y = kDjRailY + 0.65f;
				p->vx = (count == 3) ? offset * 2.2f : 0.0f;
				p->vy = speed;
				p->damage = dmg;
				p->width = 0.11f + vol * 0.07f;
				p->color = projColor;
				p->weaponBus = 1u;
				p->kind = weapon;
				p->active = true;
			}
			vfx.Particles().SpawnDirectional(shipX_, kDjRailY + 0.6f, 0.0f, 1.0f, 0.35f, 5, 3.0f, 7.0f, 0.18f, projColor, 1, 4.0f);
			break;
		}

		case DjWeaponKind::PiercingBassBeam: {
			DjProjectile* p = allocProjectile();
			*p = DjProjectile{};
			p->x = shipX_;
			p->baseX = shipX_;
			p->y = kDjRailY + 0.72f;
			p->vx = 0.0f;
			p->vy = 19.5f + vol * 3.5f;
			p->damage = dmg;
			p->width = 0.22f + vol * 0.18f;
			p->zigAmp = alt ? (0.14f + vol * 0.10f) : 0.0f;
			p->zigFreq = alt ? 26.0f : 0.0f;
			p->color = alt ? 0xFFE058FFu : projColor;
			p->pierceId = nextPierceId_++;
			p->weaponBus = 2u;
			p->kind = weapon;
			p->piercing = true;
			p->jaggedAlt = alt;
			p->active = true;

			vfx.Particles().SpawnDirectional(shipX_, kDjRailY + 0.65f, 0.0f, 1.0f, 0.22f, 8, 3.5f, 8.0f, 0.22f, p->color, 2, 3.2f);
			break;
		}

		case DjWeaponKind::WaveformZigZag: {
			const int count = alt ? 3 : 2;
			const float speed = 14.5f + vol * 3.5f;
			for (int i = 0; i < count; ++i) {
				DjProjectile* p = allocProjectile();
				*p = DjProjectile{};
				const float spread = (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 0.32f;
				p->x = shipX_ + spread;
				p->baseX = p->x;
				p->y = kDjRailY + 0.65f;
				p->vx = alt ? spread * 2.4f : 0.0f;
				p->vy = speed;
				p->damage = dmg;
				p->width = 0.15f + vol * 0.09f;
				p->zigAmp = 0.38f + vol * 0.28f;
				p->zigFreq = 16.0f + vol * 6.0f;
				p->zigPhase = (i % 2 == 0) ? 0.0f : kPi;
				p->color = projColor;
				p->weaponBus = 3u;
				p->kind = weapon;
				p->active = true;
			}
			vfx.Particles().SpawnDirectional(shipX_, kDjRailY + 0.6f, 0.0f, 1.0f, 0.45f, 6, 3.0f, 6.5f, 0.20f, projColor, 1, 3.5f);
			break;
		}
		}
	}

	void DjStageGame::UpdateBoss(float dt,
								 double bpm,
								 const audio::DjTelemetry& telemetry,
								 VfxRenderer& vfx) noexcept {
		if (!boss_.active) {
			return;
		}

		boss_.hitFlash = std::max(0.0f, boss_.hitFlash - dt * 6.5f);
		boss_.spinAngle += dt * (boss_.kind == DjBossKind::ApexBoss ? 2.4f : 1.55f);

		if (boss_.retreating) {
			boss_.y += 6.5f * dt;
			if (boss_.y > kArenaHalfH + 2.5f) {
				boss_.active = false;
			}
			return;
		}

		// Descend smoothly into top corridor and sway gently
		boss_.y += (boss_.targetY - boss_.y) * std::min(1.0f, dt * 3.5f);
		const float swayAmp = (boss_.kind == DjBossKind::ApexBoss) ? 2.6f : 1.9f;
		const float swaySpeed = (boss_.kind == DjBossKind::ApexBoss) ? 1.45f : 1.05f;
		boss_.x = std::sin(boss_.spinAngle * swaySpeed * 0.55f) * swayAmp;

		// Spawn fair telegraphed attacks on beat wraps (every 2 beats for MidBoss, 1.5/2 beats for Apex)
		const bool beatWrap = telemetry.beatPhase < prevBeatPhase_;
		if (beatWrap && boss_.y < kArenaHalfH - 0.5f) {
			++bossAttackBeatCounter_;
			const uint32_t period = (boss_.kind == DjBossKind::ApexBoss) ? 2u : 3u;
			if ((bossAttackBeatCounter_ % period) == 0u) {
				// Fair telegraphed plasma column leaving generous safe rail lanes
				for (DjBossAttack& a : bossAttacks_) {
					if (!a.active) {
						a = DjBossAttack{};
						a.kind = DjBossAttack::Kind::PlasmaColumn;
						// Target near player X with slight offset so player always has wide dodge space
						a.x = std::clamp(shipX_ + ((bossAttackBeatCounter_ & 1u) ? 0.6f : -0.6f),
										 -kDjRailHalfWidth + 0.5f,
										 kDjRailHalfWidth - 0.5f);
						a.y = boss_.y;
						a.halfWidth = 0.44f;
						a.telegraphBeats = 1.5f;
						a.activeDuration = 0.34f;
						a.active = true;
						break;
					}
				}
			} else if (boss_.kind == DjBossKind::ApexBoss && (bossAttackBeatCounter_ % 2u) == 1u) {
				// Sparse slow orb bolt aimed downward
				for (DjBossAttack& a : bossAttacks_) {
					if (!a.active) {
						a = DjBossAttack{};
						a.kind = DjBossAttack::Kind::OrbBolt;
						a.x = boss_.x;
						a.y = boss_.y - 0.9f;
						a.vx = std::clamp((shipX_ - boss_.x) * 0.35f, -1.8f, 1.8f);
						a.vy = -4.6f;
						a.halfWidth = 0.32f;
						a.firing = true;
						a.active = true;
						break;
					}
				}
			}
		}

		// Update boss attacks
		const float beatsPerSec = static_cast<float>(std::clamp(bpm, 40.0, 240.0) / 60.0);
		for (DjBossAttack& a : bossAttacks_) {
			if (!a.active) {
				continue;
			}
			if (a.kind == DjBossAttack::Kind::PlasmaColumn) {
				if (!a.firing) {
					a.elapsedBeats += dt * beatsPerSec;
					if (a.elapsedBeats >= a.telegraphBeats) {
						a.firing = true;
						a.activeTimer = 0.0f;
						vfx.TriggerRailFlash(0xFF4268FFu, 0.35f);
					}
				} else {
					a.activeTimer += dt;
					if (std::abs(shipX_ - a.x) <= (a.halfWidth + 0.42f)) {
						DamagePlayer(vfx);
					}
					if (a.activeTimer >= a.activeDuration) {
						a.active = false;
					}
				}
			} else {
				a.x += a.vx * dt;
				a.y += a.vy * dt;
				if (DistanceSq(a.x, a.y, shipX_, kDjRailY) <= 0.72f * 0.72f) {
					a.active = false;
					DamagePlayer(vfx);
					continue;
				}
				if (a.y < -kArenaHalfH - 1.0f || std::abs(a.x) > kArenaHalfW + 0.5f) {
					a.active = false;
				}
			}
		}
	}

	void DjStageGame::Update(float dt,
							 const InputState& input,
							 const audio::DjTelemetry& telemetry,
							 VfxRenderer& vfx) {
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);

		bannerTimer_ = std::max(0.0f, bannerTimer_ - clampedDt);
		calloutTimer_ = std::max(0.0f, calloutTimer_ - clampedDt);
		invulnTimer_ = std::max(0.0f, invulnTimer_ - clampedDt);
		damageFlash_ = std::max(0.0f, damageFlash_ - clampedDt * 2.8f);
		beatDashFlash_ = std::max(0.0f, beatDashFlash_ - clampedDt * 4.5f);

		if (shakeTimer_ > 0.0f) {
			shakeTimer_ = std::max(0.0f, shakeTimer_ - clampedDt);
			const float mag = shakeIntensity_ * (shakeTimer_ / 0.45f);
			vfx.Camera().SetShake((NextRand01() * 2.0f - 1.0f) * mag,
								  (NextRand01() * 2.0f - 1.0f) * mag);
			if (shakeTimer_ <= 0.0f) {
				vfx.Camera().SetShake(0.0f, 0.0f);
			}
		}

		HandleControls(clampedDt, input, telemetry, vfx);
		HandleBusUnlockAndSectionEvents(telemetry, vfx);

		// Compute volume-linked glow for the active ship bus
		const uint8_t curBus = std::min<uint8_t>(activeBus_, static_cast<uint8_t>(audio::kDjBusCount - 1u));
		lastShipGlow_ = ComputeShipGlow(telemetry.busVolume[curBus],
										telemetry.busPeakGauge[curBus],
										telemetry.busCoolingDown[curBus]);

		// Spawn Overdrive crackling sparks around ship perimeter in Drive Zone
		if (outcome_ == StageOutcome::Playing && lastShipGlow_.sparkRate > 0.1f) {
			sparkAccum_ += clampedDt * lastShipGlow_.sparkRate;
			const BusVisualTheme& theme = GetBusVisualTheme(curBus);
			while (sparkAccum_ >= 1.0f) {
				sparkAccum_ -= 1.0f;
				const float ang = NextRand01() * kTwoPi;
				const float sx = shipX_ + std::cos(ang) * lastShipGlow_.haloRadiusWorld;
				const float sy = kDjRailY + std::sin(ang) * lastShipGlow_.haloRadiusWorld;
				vfx.Particles().Spawn(sx, sy,
									  std::cos(ang) * 1.8f, std::sin(ang) * 1.8f,
									  3.2f, 0.24f,
									  static_cast<uint8_t>((theme.overdriveColor >> 24) & 0xFFu),
									  static_cast<uint8_t>((theme.overdriveColor >> 16) & 0xFFu),
									  static_cast<uint8_t>((theme.overdriveColor >> 8) & 0xFFu),
									  1);
			}
		}

		// Engine thruster trail scaled by busVolume
		if (outcome_ == StageOutcome::Playing && telemetry.playing) {
			const BusVisualTheme& theme = GetBusVisualTheme(curBus);
			const uint32_t trailCol = LerpColor(theme.primaryColor, theme.overdriveColor, lastShipGlow_.trailIntensity01 * 0.5f);
			if (NextRand01() < 0.35f + lastShipGlow_.trailIntensity01 * 0.65f) {
				vfx.Particles().SpawnDirectional(shipX_, kDjRailY - 0.62f,
												 0.0f, -1.0f,
												 0.28f, 1,
												 2.5f, 4.5f + lastShipGlow_.trailIntensity01 * 3.5f,
												 0.16f + lastShipGlow_.trailIntensity01 * 0.10f,
												 trailCol, 1, 3.8f);
			}
		}

		// Beat-synced auto-firing weapon trigger on activeBus hitCounter increment
		for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
			const uint32_t curHit = telemetry.busHitCounter[b];
			if (curHit < prevBusHitCounter_[b]) {
				// Stage restarted or reset — resync without firing
				prevBusHitCounter_[b] = curHit;
				continue;
			}
			if (curHit > prevBusHitCounter_[b]) {
				prevBusHitCounter_[b] = curHit;
				if (b == curBus && outcome_ == StageOutcome::Playing) {
					FireBeatSyncedWeapon(b, telemetry, vfx);
				}
			}
		}

		// Update Peak Shockwaves
		for (DjPeakShockwave& pw : peakShockwaves_) {
			if (!pw.active) continue;
			pw.progress += clampedDt / pw.duration;
			if (pw.progress >= 1.0f) {
				pw.active = false;
			}
		}

		// Update Fill Sweep Waves
		for (DjFillSweepWave& sw : fillSweeps_) {
			if (!sw.active) continue;
			sw.y += sw.speed * clampedDt;
			for (DjEnemy& e : enemies_) {
				if (!e.active || e.lastHitPierceId == sw.sweepId) continue;
				if (std::abs(e.y - sw.y) <= 0.85f) {
					e.lastHitPierceId = sw.sweepId;
					e.hp -= sw.damage;
					e.hitFlash = 1.0f;
					if (e.hp <= 0.0f) {
						e.active = false;
						score_ += e.scoreValue + 100;
						vfx.Particles().SpawnBurst(e.x, e.y, 18, 2.0f, 6.5f, 0.35f, sw.color, 2, 3.0f);
					}
				}
			}
			if (boss_.active && !boss_.retreating && boss_.lastHitPierceId != sw.sweepId &&
				std::abs(boss_.y - sw.y) <= 1.15f) {
				boss_.lastHitPierceId = sw.sweepId;
				DamageBoss(sw.damage, activeBus_, vfx);
			}
			if (sw.y > kArenaHalfH + 1.0f) {
				sw.active = false;
			}
		}

		// Update Pulse Rings (Bus 0 AoE)
		for (DjPulseRing& r : pulseRings_) {
			if (!r.active) continue;
			r.age += clampedDt;
			const float t = std::clamp(r.age / r.duration, 0.0f, 1.0f);
			r.radius = 0.42f + (r.maxRadius - 0.42f) * (1.0f - (1.0f - t) * (1.0f - t));

			for (DjEnemy& e : enemies_) {
				if (!e.active || e.lastHitRingId == r.ringId) continue;
				const float hitDist = r.radius + e.radius;
				if (DistanceSq(r.x, r.y, e.x, e.y) <= hitDist * hitDist) {
					e.lastHitRingId = r.ringId;
					e.hp -= r.damage * ComputeEnemyDamageMultiplier(e.kind, 0u);
					e.hitFlash = 1.0f;
					if (e.hp <= 0.0f) {
						e.active = false;
						score_ += e.scoreValue;
						vfx.Particles().SpawnBurst(e.x, e.y, 16, 1.8f, 6.0f, 0.34f, r.color, 2, 3.0f);
					}
				}
			}

			if (boss_.active && !boss_.retreating && boss_.lastHitRingId != r.ringId) {
				const float hitDist = r.radius + 1.25f;
				if (DistanceSq(r.x, r.y, boss_.x, boss_.y) <= hitDist * hitDist) {
					boss_.lastHitRingId = r.ringId;
					DamageBoss(r.damage, 0u, vfx);
				}
			}

			if (r.age >= r.duration) {
				r.active = false;
			}
		}

		// Update Projectiles
		for (DjProjectile& p : projectiles_) {
			if (!p.active) continue;
			p.age += clampedDt;
			p.baseX += p.vx * clampedDt;
			p.y += p.vy * clampedDt;
			if (p.kind == DjWeaponKind::WaveformZigZag) {
				// Literal sawtooth-wave oscillation
				const float cycle = std::fmod(p.age * p.zigFreq * 0.16f + p.zigPhase / kTwoPi, 1.0f);
				const float saw = (cycle < 0.5f) ? (cycle * 4.0f - 1.0f) : (3.0f - cycle * 4.0f);
				p.x = p.baseX + saw * p.zigAmp;
			} else if (p.jaggedAlt && p.zigFreq > 0.0f) {
				p.x = p.baseX + std::sin(p.age * p.zigFreq) * p.zigAmp;
			} else {
				p.x = p.baseX;
			}

			if (p.y > kArenaHalfH + 1.0f || std::abs(p.x) > kArenaHalfW + 0.8f) {
				p.active = false;
				continue;
			}

			// Enemy hits
			for (DjEnemy& e : enemies_) {
				if (!e.active) continue;
				if (p.piercing && e.lastHitPierceId == p.pierceId) continue;
				const float hitR = e.radius + p.width;
				if (DistanceSq(p.x, p.y, e.x, e.y) <= hitR * hitR) {
					e.hp -= p.damage * ComputeEnemyDamageMultiplier(e.kind, p.weaponBus);
					e.hitFlash = 1.0f;
					vfx.Particles().SpawnBurst(p.x, p.y, 5, 1.0f, 4.0f, 0.18f, p.color, 1, 3.6f);
					if (e.hp <= 0.0f) {
						e.active = false;
						score_ += e.scoreValue;
						vfx.Particles().SpawnBurst(e.x, e.y, 20, 2.0f, 6.8f, 0.36f, p.color, 2, 2.8f);
					}
					if (p.piercing) {
						e.lastHitPierceId = p.pierceId;
					} else {
						p.active = false;
						break;
					}
				}
			}

			if (!p.active) continue;

			// Boss hit
			if (boss_.active && !boss_.retreating) {
				if (!(p.piercing && boss_.lastHitPierceId == p.pierceId)) {
					const float bossHitR = 1.25f + p.width;
					if (DistanceSq(p.x, p.y, boss_.x, boss_.y) <= bossHitR * bossHitR) {
						vfx.Particles().SpawnBurst(p.x, p.y, 7, 1.5f, 5.0f, 0.22f, p.color, 1, 3.2f);
						DamageBoss(p.damage, p.weaponBus, vfx);
						if (p.piercing) {
							boss_.lastHitPierceId = p.pierceId;
						} else {
							p.active = false;
						}
					}
				}
			}
		}

		// Update Enemies (zero penalty when passing bottom boundary)
		for (DjEnemy& e : enemies_) {
			if (!e.active) continue;
			e.hitFlash = std::max(0.0f, e.hitFlash - clampedDt * 6.0f);
			e.phase += clampedDt * e.weaveFreq;
			e.y += e.vy * clampedDt;
			if (e.weaveAmp > 0.0f) {
				e.x = std::clamp(e.anchorX + std::sin(e.phase) * e.weaveAmp,
								 -kDjRailHalfWidth,
								 kDjRailHalfWidth);
			}

			// Collision with player on rail
			if (outcome_ == StageOutcome::Playing) {
				const float hitDist = e.radius + 0.56f;
				if (DistanceSq(e.x, e.y, shipX_, kDjRailY) <= hitDist * hitDist) {
					e.active = false;
					DamagePlayer(vfx);
					continue;
				}
			}

			// Passing bottom boundary carries ZERO score or shield penalty
			if (e.y < -kArenaHalfH - 1.2f) {
				e.active = false;
			}
		}

		// Update Bonus Orbs (Breakdown Bonus / Fallback)
		for (DjBonusOrb& orb : bonusOrbs_) {
			if (!orb.active) continue;
			orb.phase += clampedDt * 3.4f;
			orb.y += orb.vy * clampedDt;
			const float ox = std::clamp(orb.x + std::sin(orb.phase) * 0.25f, -kDjRailHalfWidth, kDjRailHalfWidth);
			if (outcome_ == StageOutcome::Playing &&
				DistanceSq(ox, orb.y, shipX_, kDjRailY) <= 0.92f * 0.92f) {
				score_ += orb.value;
				orb.active = false;
				vfx.Particles().SpawnBurst(ox, orb.y, 12, 1.5f, 5.2f, 0.28f, orb.color, 2, 3.0f);
				continue;
			}
			if (orb.y < -kArenaHalfH - 1.0f) {
				orb.active = false;
			}
		}

		if (outcome_ == StageOutcome::Playing) {
			UpdateBoss(clampedDt, telemetry.bpm, telemetry, vfx);
		}

		prevBeatPhase_ = telemetry.beatPhase;
	}

	void DjStageGame::Render(Framebuffer& fb,
							 Depthbuffer& db,
							 const VfxRenderer& vfx,
							 const audio::DjTelemetry& telemetry,
							 float elapsedSeconds) const {
		const LaneRect lane = vfx.CurrentLaneRect();

		// 1. Live Filter inward corridor warp visual while Slot 1 is held
		if (filterHoldAmount_ > 0.02f) {
			const float inset = filterHoldAmount_ * 34.0f;
			const uint32_t warpCol = ScaleColor(0xFFAE38FFu, filterHoldAmount_ * 0.75f);
			DrawLineClippedRect(fb,
								static_cast<float>(lane.left) + inset, static_cast<float>(lane.top + 8),
								static_cast<float>(lane.left) + inset, static_cast<float>(lane.bottom - 8),
								lane.left, lane.top, lane.right, lane.bottom, warpCol, true);
			DrawLineClippedRect(fb,
								static_cast<float>(lane.right) - inset, static_cast<float>(lane.top + 8),
								static_cast<float>(lane.right) - inset, static_cast<float>(lane.bottom - 8),
								lane.left, lane.top, lane.right, lane.bottom, warpCol, true);
		}

		// 2. Render 1D horizontal mixer rail under the ship
		{
			math::Vec3f railL{};
			math::Vec3f railR{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ -kDjRailHalfWidth, kDjRailY, 0.0f }, railL) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ kDjRailHalfWidth, kDjRailY, 0.0f }, railR)) {
				const uint32_t activeCol = GetBusVisualTheme(activeBus_).primaryColor;
				DrawLineClippedRect(fb, railL.x, railL.y, railR.x, railR.y,
									lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
									ScaleColor(activeCol, 0.42f), true);
				DrawDiamond2D(fb, static_cast<int>(std::lround(railL.x)), static_cast<int>(std::lround(railL.y)), 4, ScaleColor(activeCol, 0.7f), true);
				DrawDiamond2D(fb, static_cast<int>(std::lround(railR.x)), static_cast<int>(std::lround(railR.y)), 4, ScaleColor(activeCol, 0.7f), true);
			}
		}

		// 3. Beat Metronome peripheral rail notches
		vfx.RenderBeatMetronome(fb, ToVisualTelemetry(telemetry), beatDashFlash_, kDjRailY);

		// 4. Boss Telegraphed Attacks & Solid 3D Boss
		for (const DjBossAttack& a : bossAttacks_) {
			if (!a.active) continue;
			if (a.kind == DjBossAttack::Kind::PlasmaColumn) {
				math::Vec3f topP{};
				math::Vec3f botP{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ a.x, boss_.y - 0.5f, 0.0f }, topP) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ a.x, kDjRailY - 1.5f, 0.0f }, botP)) {
					if (!a.firing) {
						// 1.5-beat dotted sightline warning
						const float progress = std::clamp(a.elapsedBeats / std::max(0.1f, a.telegraphBeats), 0.0f, 1.0f);
						const uint32_t warnCol = LerpColor(0xFFAE38FFu, 0xFF2848FFu, progress);
						constexpr int kDashes = 16;
						for (int d = 0; d < kDashes; d += 2) {
							const float u0 = static_cast<float>(d) / static_cast<float>(kDashes);
							const float u1 = static_cast<float>(d + 1) / static_cast<float>(kDashes);
							const float y0 = topP.y + (botP.y - topP.y) * u0;
							const float y1 = topP.y + (botP.y - topP.y) * u1;
							DrawLineClippedRect(fb, topP.x, y0, topP.x, y1,
												lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
												warnCol, true);
						}
					} else {
						const int colHalfPx = 14;
						FillRectAdditive2D(fb,
										   static_cast<int>(std::lround(topP.x)) - colHalfPx,
										   static_cast<int>(std::lround(topP.y)),
										   colHalfPx * 2,
										   static_cast<int>(std::lround(botP.y - topP.y)),
										   0xFF2E54FFu);
						DrawLineClippedRect(fb, topP.x, topP.y, topP.x, botP.y,
											lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
											0xFFFFFFFFu, true);
					}
				}
			} else {
				const math::Mat4f orbModel = mul(math::Translate(math::Vec3f{ a.x, a.y, 0.0f }),
												 math::Scale(math::Vec3f{ 0.42f, 0.42f, 0.42f }));
				vfx.DrawWireframe(fb, vfx.OctahedronWire(), orbModel, 0xFF4268FFu, true);
			}
		}

		if (boss_.active) {
			const BusVisualTheme& vulnTheme = GetBusVisualTheme(boss_.vulnerableBus);
			const uint32_t bossRingCol = (boss_.hitFlash > 0.1f)
				? LerpColor(vulnTheme.primaryColor, 0xFFFFFFFFu, boss_.hitFlash)
				: vulnTheme.primaryColor;
			const math::Vec3f tint = UnpackRgb01(bossRingCol);
			const Material bossMat{
				math::Vec3f{ tint.x * 0.35f, tint.y * 0.35f, tint.z * 0.35f },
				math::Vec3f{ tint.x * 0.90f, tint.y * 0.90f, tint.z * 0.90f },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				32.0f
			};
			const PointLight bossLight{
				math::Vec3f{ 0.0f, boss_.y + 2.0f, 6.0f },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				math::Vec3f{ 0.45f, 0.45f, 0.55f }
			};

			const float pulseScale = 1.05f + telemetry.kickPulse * 0.14f;
			const math::Mat4f coreModel = mul(
				mul(math::Translate(math::Vec3f{ boss_.x, boss_.y, 0.0f }),
					mul(math::RotateY(boss_.spinAngle), math::RotateX(boss_.spinAngle * 0.45f))),
				math::Scale(math::Vec3f{ pulseScale, pulseScale, pulseScale }));
			vfx.DrawSolidMesh(fb, db, vfx.CoreOctahedronMesh(), coreModel, bossMat, bossLight);

			const math::Mat4f outerRingModel = mul(
				mul(math::Translate(math::Vec3f{ boss_.x, boss_.y, 0.0f }),
					math::RotateZ(-boss_.spinAngle * 0.8f)),
				math::Scale(math::Vec3f{ 1.48f, 1.48f, 1.48f }));
			vfx.DrawWireframe(fb, vfx.ArmorPlateWire(), outerRingModel, bossRingCol, true);

			const math::Mat4f innerStarModel = mul(
				mul(math::Translate(math::Vec3f{ boss_.x, boss_.y, 0.0f }),
					math::RotateZ(boss_.spinAngle * 1.3f)),
				math::Scale(math::Vec3f{ 2.15f, 2.15f, 1.0f }));
			vfx.DrawWireframe(fb, vfx.HyperStarWire(), innerStarModel, LerpColor(bossRingCol, 0xFFFFFFFFu, 0.35f), true);
		}

		// 5. Render Enemies (Channel-matched archetypes)
		for (const DjEnemy& e : enemies_) {
			if (!e.active) continue;
			const math::Mat4f trans = math::Translate(math::Vec3f{ e.x, e.y, 0.0f });
			switch (e.kind) {
			case DjEnemyKind::SwarmCluster: {
				const uint32_t col = (e.hitFlash > 0.1f) ? 0xFFFFFFFFu : 0x24F0FFFFu;
				const math::Mat4f m = mul(mul(trans, math::RotateZ(e.phase * 1.4f)),
										  math::Scale(math::Vec3f{ 0.88f, 0.88f, 0.88f }));
				vfx.DrawWireframe(fb, vfx.DiamondWire(), m, col, true);
				break;
			}
			case DjEnemyKind::ArmoredCruiser: {
				const uint32_t col = (e.hitFlash > 0.1f) ? 0xFFFFFFFFu : 0x32FF88FFu;
				const math::Vec3f rgb = UnpackRgb01(col);
				const Material mat{
					math::Vec3f{ rgb.x * 0.3f, rgb.y * 0.3f, rgb.z * 0.3f },
					math::Vec3f{ rgb.x * 0.85f, rgb.y * 0.85f, rgb.z * 0.85f },
					math::Vec3f{ 0.9f, 1.0f, 0.9f },
					24.0f
				};
				const PointLight light{
					math::Vec3f{ 0.0f, e.y + 2.0f, 5.0f },
					math::Vec3f{ 1.0f, 1.0f, 1.0f },
					math::Vec3f{ 0.4f, 0.4f, 0.45f }
				};
				const math::Mat4f solidM = mul(mul(trans, math::RotateY(elapsedSeconds * 1.5f)),
											   math::Scale(math::Vec3f{ 0.48f, 0.48f, 0.48f }));
				vfx.DrawSolidMesh(fb, db, vfx.CoreCubeMesh(), solidM, mat, light);
				const math::Mat4f cageM = mul(mul(trans, math::RotateZ(-elapsedSeconds * 1.2f)),
											  math::Scale(math::Vec3f{ 0.56f, 0.56f, 0.56f }));
				vfx.DrawWireframe(fb, vfx.ArmorPlateWire(), cageM, col, true);
				break;
			}
			case DjEnemyKind::WeavingPhantom: {
				const uint32_t col = (e.hitFlash > 0.1f) ? 0xFFFFFFFFu : 0xD448FFFFu;
				const float bank = std::cos(e.phase) * 0.35f;
				const math::Mat4f m = mul(mul(trans, mul(math::RotateZ(kPi), math::RotateY(bank))),
										  math::Scale(math::Vec3f{ 0.62f, 0.62f, 0.62f }));
				vfx.DrawWireframe(fb, vfx.SentinelWire(), m, col, true);
				break;
			}
			}
		}

		// 6. Render Breakdown Bonus Orbs
		for (const DjBonusOrb& orb : bonusOrbs_) {
			if (!orb.active) continue;
			const float ox = std::clamp(orb.x + std::sin(orb.phase) * 0.25f, -kDjRailHalfWidth, kDjRailHalfWidth);
			math::Vec3f scr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ ox, orb.y, 0.0f }, scr)) {
				const int r = orb.highValue ? 9 : 6;
				DrawCircle2D(fb, scr.x, scr.y, static_cast<float>(r), 12, orb.color, true);
				DrawDiamond2D(fb, static_cast<int>(std::lround(scr.x)), static_cast<int>(std::lround(scr.y)), r - 2, 0xFFFFFFFFu, true);
			}
		}

		// 7. Render Pulse Rings (Bus 0 AoE) & Projectiles
		for (const DjPulseRing& r : pulseRings_) {
			if (!r.active) continue;
			math::Vec3f centerScr{};
			math::Vec3f edgeScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ r.x, r.y, 0.0f }, centerScr) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ r.x + r.radius, r.y, 0.0f }, edgeScr)) {
				const float pxR = std::max(4.0f, std::abs(edgeScr.x - centerScr.x));
				const float fade = 1.0f - (r.age / r.duration);
				const uint32_t c = ScaleColor(r.color, fade);
				DrawCircle2D(fb, centerScr.x, centerScr.y, pxR, 28, c, true);
				DrawCircle2D(fb, centerScr.x, centerScr.y, pxR * 0.88f, 24, ScaleColor(c, 0.6f), true);
			}
		}

		for (const DjProjectile& p : projectiles_) {
			if (!p.active) continue;
			math::Vec3f headScr{};
			math::Vec3f tailScr{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ p.x, p.y, 0.0f }, headScr)) continue;

			if (p.kind == DjWeaponKind::WaveformZigZag) {
				// Draw sawtooth waveform polyline trail
				float prevX = headScr.x;
				float prevY = headScr.y;
				for (int seg = 1; seg <= 4; ++seg) {
					const float sampleAge = std::max(0.0f, p.age - static_cast<float>(seg) * 0.018f);
					const float sampleY = p.y - static_cast<float>(seg) * 0.24f;
					const float cycle = std::fmod(sampleAge * p.zigFreq * 0.16f + p.zigPhase / kTwoPi, 1.0f);
					const float saw = (cycle < 0.5f) ? (cycle * 4.0f - 1.0f) : (3.0f - cycle * 4.0f);
					const float sampleX = p.baseX + saw * p.zigAmp;
					if (vfx.Camera().WorldToScreen(math::Vec3f{ sampleX, sampleY, 0.0f }, tailScr)) {
						DrawLineClippedRect(fb, prevX, prevY, tailScr.x, tailScr.y,
											lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
											p.color, true);
						prevX = tailScr.x;
						prevY = tailScr.y;
					}
				}
				DrawDiamond2D(fb, static_cast<int>(std::lround(headScr.x)), static_cast<int>(std::lround(headScr.y)), 4, 0xFFFFFFFFu, true);
			} else if (p.kind == DjWeaponKind::PiercingBassBeam) {
				if (vfx.Camera().WorldToScreen(math::Vec3f{ p.x, p.y - 1.15f, 0.0f }, tailScr)) {
					const int halfPx = std::max(2, static_cast<int>(std::lround(p.width * 24.0f)));
					for (int ox = -halfPx; ox <= halfPx; ox += 2) {
						const uint32_t col = (ox == 0) ? 0xFFFFFFFFu : p.color;
						DrawLineClippedRect(fb, headScr.x + static_cast<float>(ox), headScr.y,
											tailScr.x + static_cast<float>(ox), tailScr.y,
											lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
											col, true);
					}
				}
			} else {
				if (vfx.Camera().WorldToScreen(math::Vec3f{ p.x, p.y - 0.55f, 0.0f }, tailScr)) {
					DrawLineClippedRect(fb, headScr.x, headScr.y, tailScr.x, tailScr.y,
										lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
										p.color, true);
					DrawLineClippedRect(fb, headScr.x - 1.0f, headScr.y, tailScr.x - 1.0f, tailScr.y,
										lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
										0xFFFFFFFFu, true);
				}
			}
		}

		// 8. Fill Sweep Waves & Peak Shockwaves
		for (const DjFillSweepWave& sw : fillSweeps_) {
			if (!sw.active) continue;
			math::Vec3f wl{};
			math::Vec3f wr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ -kArenaHalfW, sw.y, 0.0f }, wl) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ kArenaHalfW, sw.y, 0.0f }, wr)) {
				DrawLineClippedRect(fb, static_cast<float>(lane.left + 3), wl.y,
									static_cast<float>(lane.right - 3), wr.y,
									lane.left, lane.top, lane.right, lane.bottom, 0xFFFFFFFFu, true);
				DrawLineClippedRect(fb, static_cast<float>(lane.left + 3), wl.y + 3.0f,
									static_cast<float>(lane.right - 3), wr.y + 3.0f,
									lane.left, lane.top, lane.right, lane.bottom, sw.color, true);
			}
		}

		for (const DjPeakShockwave& pw : peakShockwaves_) {
			if (!pw.active) continue;
			const float maxR = static_cast<float>(fb.Width()) * 0.65f;
			const float r = 24.0f + pw.progress * maxR;
			const float fade = (1.0f - pw.progress) * (1.0f - pw.progress);
			const uint32_t col = ScaleColor(pw.color, fade);
			DrawCircle2D(fb, static_cast<float>(fb.Width()) * 0.5f, static_cast<float>(fb.Height()) * 0.5f, r, 48, col, true);
			DrawCircle2D(fb, static_cast<float>(fb.Width()) * 0.5f, static_cast<float>(fb.Height()) * 0.5f, r + 4.0f, 48, ScaleColor(col, 0.55f), true);
		}

		// 9. Render Player Ship (3D Barrel-Roll Morph + Volume-Linked Glow + Halo + I-Frame Blink)
		const bool blinkHide = (invulnTimer_ > 0.0f) && (std::fmod(invulnTimer_, 0.14f) < 0.07f);
		if (!blinkHide) {
			const uint8_t shownBus = (flipProgress_ < 0.5f) ? prevShipBus_ : activeBus_;
			const BusVisualTheme& theme = GetBusVisualTheme(shownBus);
			const float flipAngle = (flipProgress_ < 1.0f) ? (flipDir_ * flipProgress_ * kTwoPi) : 0.0f;
			const float shipScale = 0.72f + lastShipGlow_.emissive01 * 0.12f;

			const uint32_t shipWireCol = lastShipGlow_.inDriveZone
				? LerpColor(theme.primaryColor, theme.overdriveColor, 0.55f + 0.35f * telemetry.busPeakGauge[activeBus_])
				: ScaleColor(LerpColor(theme.primaryColor, 0xFFFFFFFFu, lastShipGlow_.emissive01 * 0.35f),
							 0.55f + lastShipGlow_.emissive01 * 0.45f);

			const math::Mat4f shipModel = mul(
				mul(math::Translate(math::Vec3f{ shipX_, kDjRailY, 0.0f }),
					mul(math::RotateY(flipAngle + shipTilt_), math::RotateZ(shipTilt_ * 0.35f))),
				math::Scale(math::Vec3f{ shipScale, shipScale, shipScale }));

			// Solid inner core scaled by volume
			const math::Vec3f coreRgb = UnpackRgb01(shipWireCol);
			const Material coreMat{
				math::Vec3f{ coreRgb.x * 0.5f, coreRgb.y * 0.5f, coreRgb.z * 0.5f },
				coreRgb,
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				40.0f
			};
			const PointLight coreLight{
				math::Vec3f{ shipX_, kDjRailY + 0.5f, 4.0f },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				math::Vec3f{ 0.65f, 0.65f, 0.7f }
			};
			const math::Mat4f coreModel = mul(
				mul(math::Translate(math::Vec3f{ shipX_, kDjRailY, 0.0f }),
					math::RotateY(flipAngle + elapsedSeconds * 2.4f)),
				math::Scale(math::Vec3f{ lastShipGlow_.coreScale, lastShipGlow_.coreScale, lastShipGlow_.coreScale }));
			vfx.DrawSolidMesh(fb, db, vfx.CoreOctahedronMesh(), coreModel, coreMat, coreLight);

			vfx.DrawWireframe(fb, shipMeshes_[shownBus], shipModel, shipWireCol, true);

			// Volume-linked perimeter halo ring
			math::Vec3f shipScr{};
			math::Vec3f haloEdgeScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ shipX_, kDjRailY, 0.0f }, shipScr) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ shipX_ + lastShipGlow_.haloRadiusWorld, kDjRailY, 0.0f }, haloEdgeScr)) {
				const float haloPx = std::max(10.0f, std::abs(haloEdgeScr.x - shipScr.x));
				const uint32_t haloCol = ScaleColor(shipWireCol, 0.25f + lastShipGlow_.emissive01 * 0.55f);
				DrawCircle2D(fb, shipScr.x, shipScr.y, haloPx, 24, haloCol, true);
				if (lastShipGlow_.inDriveZone) {
					DrawCircle2D(fb, shipScr.x, shipScr.y, haloPx + 4.0f, 24, ScaleColor(theme.overdriveColor, 0.45f), true);
				}
			}
		}

		// 10. Subtle horizontal scanline glitch on shield damage
		if (damageFlash_ > 0.05f) {
			const uint32_t glitchCol = ScaleColor(0xFF2848FFu, damageFlash_ * 0.75f);
			for (int gy = lane.top + 16; gy < lane.bottom - 16; gy += 28) {
				DrawLineClipped(fb, static_cast<float>(lane.left + 4), static_cast<float>(gy),
								static_cast<float>(lane.right - 4), static_cast<float>(gy),
								glitchCol, true);
			}
		}
	}

	size_t DjStageGame::ActiveProjectileCount() const noexcept {
		size_t n = 0u;
		for (const auto& p : projectiles_) if (p.active) ++n;
		return n;
	}

	size_t DjStageGame::ActivePulseRingCount() const noexcept {
		size_t n = 0u;
		for (const auto& r : pulseRings_) if (r.active) ++n;
		return n;
	}

	size_t DjStageGame::ActiveEnemyCount() const noexcept {
		size_t n = 0u;
		for (const auto& e : enemies_) if (e.active) ++n;
		return n;
	}

	size_t DjStageGame::ActiveBonusOrbCount() const noexcept {
		size_t n = 0u;
		for (const auto& o : bonusOrbs_) if (o.active) ++n;
		return n;
	}

	size_t DjStageGame::ActiveBossAttackCount() const noexcept {
		size_t n = 0u;
		for (const auto& a : bossAttacks_) if (a.active) ++n;
		return n;
	}

} // namespace game
