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

		const char* PerfPadCalloutForBus(uint8_t busIdx) noexcept {
			switch (busIdx) {
			case 0u: return "ROLLING SUB!";
			case 1u: return "OPEN HAT LIFT!";
			case 2u: return "ACID SLIDE!";
			case 3u: return "CHORD LIFT!";
			default: return "PERF PAD!";
			}
		}

		const char* BusFilterCallout(uint8_t busIdx, bool latched) noexcept {
			if (latched) {
				switch (busIdx) {
				case 0u: return "KICK SUB FILTER ON";
				case 1u: return "HATS DUB SHIMMER ON";
				case 2u: return "BASS ACID 303 FX ON";
				case 3u: return "SYNTH DUB WASH ON";
				default: return "BUS FX ON";
				}
			}
			switch (busIdx) {
			case 0u: return "KICK SUB FILTER OFF";
			case 1u: return "HATS DUB SHIMMER OFF";
			case 2u: return "BASS ACID 303 FX OFF";
			case 3u: return "SYNTH DUB WASH OFF";
			default: return "BUS FX OFF";
			}
		}

		const char* BusFillArmedCallout(uint8_t busIdx) noexcept {
			switch (busIdx) {
			case 0u: return "KICK FILL ARMED";
			case 1u: return "HATS FILL ARMED";
			case 2u: return "BASS DIVE FILL ARMED";
			case 3u: return "ARP CLIMAX FILL ARMED";
			default: return "BAR-4 FILL ARMED";
			}
		}

		float WrapAnglePi(float angle) noexcept {
			float a = std::fmod(angle + kPi, kTwoPi);
			if (a < 0.0f) {
				a += kTwoPi;
			}
			return a - kPi;
		}

	} // namespace

	DjStageGame::DjStageGame(audio::DjAudioEngine& audioEngine)
		: audio_(audioEngine) {
		BuildShipMeshes();
	}

	void DjStageGame::BuildShipMeshes() {
		shipSolidMeshes_[0] = CreateHexCoreShipMesh();
		shipSolidMeshes_[1] = CreatePlayerCraftMesh();
		shipSolidMeshes_[2] = CreateResonatorShipMesh();
		shipSolidMeshes_[3] = CreateDeltaPrismShipMesh();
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
		shipY_ = kDjRailY;
		shipTilt_ = 0.0f;
		shipHeadingAngle_ = 0.0f;
		shipBankRoll_ = 0.0f;
		shipVx_ = 0.0f;
		shipVy_ = 0.0f;
		bonusFlightActive_ = false;
		midBarBonusWaveSpawned_ = false;
		bonusBeatInBar_ = 0u;
		prevBreakdownSubPhase_ = audio::BreakdownSubPhase::None;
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
		prevPerfPadHeld_ = false;
		introBeatInBar_ = 0u;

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
		prevBusOverheated_ = initialTel.busWeaponOverheated;
		prevBusHitCounter_ = initialTel.busHitCounter;

		lastSpawnedWeapon_ = DjWeaponKind::AoEPulseRing;
		lastSpawnedDamage_ = 0.0f;
		lastSpawnedAoERadius_ = 0.0f;
		lastSpawnedPulseRollingSub_ = false;
		bannerText_[0] = '\0';
		bannerTimer_ = 0.0f;
		calloutText_[0] = '\0';
		calloutTimer_ = 0.0f;

		vfx.Particles().Clear();
		vfx.Camera().SetShake(0.0f, 0.0f);
		vfx.SetBreakdownState(audio::kBreakdownPhaseNone, 0.0f);
		vfx.SetVisualizerMergeImmediate(0.0f);
		vfx.SetVisualizerShipInteraction(false, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f);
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

	void DjStageGame::SpawnBonusOrb(float x,
									float y,
									DjBonusOrbKind kind,
									bool fullScreen,
									float vx,
									float vy,
									float waveAmp,
									float waveAmpY,
									float waveFreq) noexcept {
		const float boundX = fullScreen ? kDjBonusHalfW : kDjRailHalfWidth;
		for (DjBonusOrb& orb : bonusOrbs_) {
			if (!orb.active) {
				orb = DjBonusOrb{};
				orb.kind = kind;
				orb.x = std::clamp(x, -boundX, boundX);
				orb.anchorX = orb.x;
				orb.y = y;
				orb.anchorY = y;
				orb.vx = vx;
				orb.vy = vy;
				orb.waveAmp = waveAmp;
				orb.waveAmpY = waveAmpY;
				orb.waveFreq = waveFreq;
				orb.phase = NextRand01() * kTwoPi;
				orb.rotAngle = NextRand01() * kTwoPi;
				orb.fullScreen = fullScreen;
				switch (kind) {
				case DjBonusOrbKind::NovaCore:
					orb.value = kDjBonusNovaCorePoints;
					orb.color = 0xFFF498FFu;
					orb.highValue = true;
					break;
				case DjBonusOrbKind::HyperStar:
					orb.value = kDjBonusHyperStarPoints;
					orb.color = 0xFF54E8FFu;
					orb.highValue = true;
					break;
				case DjBonusOrbKind::GoldPrism:
					orb.value = kDjBonusGoldPrismPoints;
					orb.color = 0xFFD840FFu;
					orb.highValue = true;
					break;
				case DjBonusOrbKind::PulseOrb:
				default:
					orb.value = kDjBonusPulseOrbPoints;
					orb.color = 0x38FFD4FFu;
					orb.highValue = false;
					break;
				}
				orb.active = true;
				return;
			}
		}
	}

	void DjStageGame::SpawnBonusConstellation(uint32_t waveIndex) noexcept {
		const float maxW = kDjBonusHalfW * 0.88f;
		const uint32_t pattern = waveIndex % 4u;

		if (pattern == 0u) {
			// Spiral Galaxy Curtain: NovaCore centerpiece + 4 HyperStars + 8 GoldPrisms + 18 PulseOrbs
			SpawnBonusOrb(0.0f, kArenaHalfH + 1.5f, DjBonusOrbKind::NovaCore, true, 0.0f, -3.1f, 0.25f, 0.15f, 2.8f);
			constexpr int kPrisms = 8;
			for (int i = 0; i < kPrisms; ++i) {
				const float u = static_cast<float>(i) / static_cast<float>(kPrisms - 1) * 2.0f - 1.0f;
				const float ox = u * maxW;
				const float oy = kArenaHalfH + 0.6f + (1.0f - u * u) * 2.4f;
				const DjBonusOrbKind kind = (i == 1 || i == 6) ? DjBonusOrbKind::HyperStar : DjBonusOrbKind::GoldPrism;
				SpawnBonusOrb(ox, oy, kind, true, 0.0f, -3.4f, 0.42f, 0.10f, 3.2f);
			}
			constexpr int kPulseCount = 18;
			for (int i = 0; i < kPulseCount; ++i) {
				const float frac = static_cast<float>(i) / static_cast<float>(kPulseCount - 1);
				const float ang = frac * kTwoPi * 1.5f;
				const float ox = std::sin(ang) * (maxW * 0.85f);
				const float oy = kArenaHalfH + 0.4f + frac * 3.8f;
				SpawnBonusOrb(ox, oy, DjBonusOrbKind::PulseOrb, true, std::cos(ang) * 0.35f, -3.7f, 0.48f, 0.12f, 4.0f);
			}
		} else if (pattern == 1u) {
			// Intersecting Figure-Eight Ribbons: 20 PulseOrbs + 8 GoldPrisms + 2 HyperStars
			constexpr int kSideCount = 5;
			for (int i = 0; i < kSideCount; ++i) {
				const float frac = static_cast<float>(i) / static_cast<float>(kSideCount - 1);
				const float offset = 1.6f + frac * (maxW - 1.6f);
				const float oy = kArenaHalfH + 0.5f + frac * 2.6f;
				const DjBonusOrbKind k = (i == 4) ? DjBonusOrbKind::HyperStar : DjBonusOrbKind::GoldPrism;
				SpawnBonusOrb(-offset, oy, k, true, 0.42f, -3.45f, 0.55f, 0.08f, 3.6f);
				SpawnBonusOrb(offset, oy, k, true, -0.42f, -3.45f, 0.55f, 0.08f, 3.6f);
			}
			constexpr int kFigure8 = 20;
			for (int i = 0; i < kFigure8; ++i) {
				const float frac = static_cast<float>(i) / static_cast<float>(kFigure8 - 1);
				const float t = frac * kTwoPi;
				const float ox = std::sin(t) * (maxW * 0.78f);
				const float oy = kArenaHalfH + 0.5f + frac * 3.6f + std::sin(2.0f * t) * 0.35f;
				SpawnBonusOrb(ox, oy, DjBonusOrbKind::PulseOrb, true, 0.0f, -3.65f, 0.42f, 0.18f, 3.8f);
			}
		} else if (pattern == 2u) {
			// Concentric Diamond Mandala: NovaCore apex + 2 HyperStars + 8 GoldPrisms + 18 PulseOrbs
			SpawnBonusOrb(0.0f, kArenaHalfH + 2.0f, DjBonusOrbKind::NovaCore, true, 0.0f, -3.15f, 0.20f, 0.12f, 2.6f);
			SpawnBonusOrb(-4.8f, kArenaHalfH + 2.0f, DjBonusOrbKind::HyperStar, true, 0.25f, -3.25f, 0.30f);
			SpawnBonusOrb(4.8f, kArenaHalfH + 2.0f, DjBonusOrbKind::HyperStar, true, -0.25f, -3.25f, 0.30f);
			constexpr int kRing = 8;
			for (int i = 0; i < kRing; ++i) {
				const float ang = static_cast<float>(i) * (kTwoPi / static_cast<float>(kRing));
				const float ox = std::cos(ang) * 5.2f;
				const float oy = kArenaHalfH + 2.0f + std::sin(ang) * 1.6f;
				SpawnBonusOrb(ox, oy, DjBonusOrbKind::GoldPrism, true, 0.0f, -3.25f, 0.32f, 0.14f, 3.4f);
			}
			constexpr int kOuterCurtain = 18;
			for (int i = 0; i < kOuterCurtain; ++i) {
				const float u = static_cast<float>(i) / static_cast<float>(kOuterCurtain - 1) * 2.0f - 1.0f;
				const float ox = u * maxW;
				const float oy = kArenaHalfH + 0.4f + std::abs(std::sin(u * kPi)) * 2.8f;
				SpawnBonusOrb(ox, oy, DjBonusOrbKind::PulseOrb, true, -u * 0.25f, -3.75f, 0.38f, 0.10f, 4.2f);
			}
		} else {
			// Twin Helix Cascade: 3 HyperStars + 6 GoldPrisms + 22 PulseOrbs
			SpawnBonusOrb(0.0f, kArenaHalfH + 1.6f, DjBonusOrbKind::HyperStar, true, 0.0f, -3.3f, 0.35f);
			SpawnBonusOrb(-6.4f, kArenaHalfH + 2.4f, DjBonusOrbKind::HyperStar, true, 0.30f, -3.4f, 0.35f);
			SpawnBonusOrb(6.4f, kArenaHalfH + 2.4f, DjBonusOrbKind::HyperStar, true, -0.30f, -3.4f, 0.35f);
			for (int i = 0; i < 6; ++i) {
				const float u = static_cast<float>(i) / 5.0f * 2.0f - 1.0f;
				SpawnBonusOrb(u * (maxW * 0.85f), kArenaHalfH + 1.0f + std::abs(u) * 1.6f,
							  DjBonusOrbKind::GoldPrism, true, 0.0f, -3.5f, 0.45f);
			}
			for (int i = 0; i < 22; ++i) {
				const float frac = static_cast<float>(i) / 21.0f;
				const float side = (i % 2 == 0) ? 1.0f : -1.0f;
				const float ox = side * std::sin(frac * kPi * 2.0f) * (maxW * 0.90f);
				const float oy = kArenaHalfH + 0.4f + frac * 4.0f;
				SpawnBonusOrb(ox, oy, DjBonusOrbKind::PulseOrb, true, -side * 0.22f, -3.85f, 0.50f, 0.14f, 4.4f);
			}
		}
	}

	void DjStageGame::SpawnBonusStreamPulse(uint32_t pulseIndex) noexcept {
		const float maxW = kDjBonusHalfW * 0.86f;
		const float dir = (pulseIndex & 1u) ? 1.0f : -1.0f;
		constexpr int kRibbon = 12;
		for (int i = 0; i < kRibbon; ++i) {
			const float frac = static_cast<float>(i) / static_cast<float>(kRibbon - 1);
			const float u = (frac * 2.0f - 1.0f) * dir;
			const float ox = u * maxW;
			const float oy = kArenaHalfH + 0.45f + frac * 1.85f;
			const DjBonusOrbKind kind = (i == 5 || i == 6) ? DjBonusOrbKind::GoldPrism : DjBonusOrbKind::PulseOrb;
			SpawnBonusOrb(ox, oy, kind, true, -dir * 0.30f, -3.8f, 0.36f, 0.10f, 3.8f);
		}
	}

	bool DjStageGame::SpawnBossOrbBoltForTest(float x, float y, float vx, float vy) noexcept {
		for (DjBossAttack& a : bossAttacks_) {
			if (!a.active) {
				a = DjBossAttack{};
				a.kind = DjBossAttack::Kind::OrbBolt;
				a.x = x;
				a.y = y;
				a.vx = vx;
				a.vy = vy;
				a.halfWidth = 0.32f;
				a.firing = true;
				a.active = true;
				return true;
			}
		}
		return false;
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

	void DjStageGame::ClearBonusOrbsWithFadeSparks(VfxRenderer& vfx) noexcept {
		for (DjBonusOrb& orb : bonusOrbs_) {
			if (!orb.active) {
				continue;
			}
			vfx.Particles().SpawnBurst(orb.x, orb.y, 3, 0.8f, 2.6f, 0.22f, orb.color, 1, 4.0f);
			orb.active = false;
		}
	}

	void DjStageGame::SpawnIntroProjectileVolley(uint32_t bar, uint8_t subStep) noexcept {
		// Readable rhythmic pulse-bolt volleys during Kick-only opening (Bars 0-7)
		const float center = std::sin(static_cast<float>(bar) * 1.15f + static_cast<float>(subStep) * 1.4f) * 2.3f;
		for (int i = 0; i < 3; ++i) {
			const float offset = (static_cast<float>(i) - 1.0f) * 1.95f;
			const float bx = std::clamp(center + offset, -kDjRailHalfWidth + 0.45f, kDjRailHalfWidth - 0.45f);
			const float by = kArenaHalfH + 0.45f + static_cast<float>(i) * 0.42f;
			const float vx = (i == 1) ? 0.0f : (static_cast<float>(i - 1) * -0.25f);
			SpawnBossOrbBoltForTest(bx, by, vx, -4.15f);
		}
	}

	void DjStageGame::SpawnWaveForBar(uint32_t bar,
									  music::StageSectionKind sec,
									  const audio::DjTelemetry& telemetry) noexcept {
		if (sec == music::StageSectionKind::MidBoss ||
			sec == music::StageSectionKind::ApexBoss ||
			sec == music::StageSectionKind::Outro) {
			return;
		}

		if (sec == music::StageSectionKind::BreakdownBonus) {
			if (bonusFlightActive_ || telemetry.breakdownSubPhase == audio::BreakdownSubPhase::HeavyDrop || bar >= 34u) {
				SpawnBonusConstellation(bar * 2u);
			} else {
				// Gentle TensionRiser orb ribbon inside corridor
				for (int i = 0; i < 3; ++i) {
					const float u = static_cast<float>(i - 1) * 2.1f;
					SpawnBonusOrb(u, kArenaHalfH + 0.8f + static_cast<float>(i) * 0.6f, DjBonusOrbKind::Standard, false, 0.0f, -2.6f, 0.2f);
				}
			}
			return;
		}
		if (sec == music::StageSectionKind::BreakdownFallback) {
			for (int i = 0; i < 3; ++i) {
				const float u = static_cast<float>(i - 1);
				const float waveShift = std::sin(static_cast<float>(bar) * 0.9f + static_cast<float>(i) * 0.6f) * 1.1f;
				const float ox = std::clamp(u * (kDjRailHalfWidth * 0.65f) + waveShift, -kDjRailHalfWidth, kDjRailHalfWidth);
				const float oy = kArenaHalfH + 0.6f + static_cast<float>(i) * 0.9f;
				SpawnBonusOrb(ox, oy, DjBonusOrbKind::Standard, false, 0.0f, -2.8f, 0.25f);
			}
			return;
		}

		const bool peakDrop = (sec == music::StageSectionKind::PeakDrop);
		const int64_t scoreMul = peakDrop ? 2 : 1;

		// Projectile-focused Kick-only opening (Bars 0-7): spawn incoming pulse bolts instead of unkillable enemy hulls
		if (sec == music::StageSectionKind::Intro && bar < 8u) {
			SpawnIntroProjectileVolley(bar, 0u);
			return;
		}

		// Keep enemy density calm and musical — always leave wide dodge lanes on the 1D rail.
		if (sec == music::StageSectionKind::Intro) {
			const int swarmCount = 4;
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
		boss_.maxHp = (kind == DjBossKind::ApexBoss) ? kDjApexBossMaxHp : kDjMidBossMaxHp;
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

		vfx.Particles().SpawnBurst(shipX_, shipY_, 44, 2.0f, 8.5f, 0.55f, 0xFF2848FFu, 2, 3.0f);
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

		// Detect Weapon-Only Overheat edges (busWeaponOverheated)
		for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
			const bool overheated = telemetry.busWeaponOverheated[b];
			if (overheated && !prevBusOverheated_[b]) {
				const uint32_t col = GetBusVisualTheme(b).primaryColor;
				SpawnPeakShockwave(col);
				vfx.SpawnShockwave(shipX_, kDjRailY, col);
				vfx.TriggerRailFlash(0xFFAE38FFu, 1.0f);
				vfx.TriggerWingFlashWave(col);
				shakeTimer_ = std::max(shakeTimer_, 0.22f);
				shakeIntensity_ = std::max(shakeIntensity_, 0.18f);
				SetCallout("OVERHEAT! COOL <=65%", 0xFFAE38FFu, 1.8f);
			} else if (!overheated && prevBusOverheated_[b]) {
				SetCallout("WEAPON ONLINE!", GetBusVisualTheme(b).primaryColor, 1.3f);
			}
		}
		prevBusOverheated_ = telemetry.busWeaponOverheated;

		const auto sec = static_cast<music::StageSectionKind>(telemetry.sectionKind);
		const audio::AudioTelemetry visualTel = ToVisualTelemetry(telemetry);
		vfx.SetBreakdownState(visualTel.breakdownPhase, visualTel.breakdownProgress);

		audio::BreakdownSubPhase effectiveSubPhase = telemetry.breakdownSubPhase;
		if (effectiveSubPhase == audio::BreakdownSubPhase::None &&
			sec == music::StageSectionKind::BreakdownBonus) {
			effectiveSubPhase = (telemetry.currentBar < 34u)
				? audio::BreakdownSubPhase::TensionRiser
				: audio::BreakdownSubPhase::HeavyDrop;
		}

		if (!telemetryPrimed_) {
			telemetryPrimed_ = true;
			prevBar_ = telemetry.currentBar;
			prevBarInPhrase_ = telemetry.barInPhrase;
			prevSectionKind_ = telemetry.sectionKind;
			prevBreakdownSubPhase_ = effectiveSubPhase;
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
				bonusFlightActive_ = false;
				vfx.SetVisualizerMergeTarget(0.0f);
				ClearActiveHazards();
				boss_.active = false;
				vfx.TriggerWingFlashWave(0x38FF9CFFu);
				SetBanner("STAGE COMPLETE!", 0x38FF9CFFu, 10.0f);
			}
			prevBar_ = telemetry.currentBar;
			prevSectionKind_ = telemetry.sectionKind;
			prevBreakdownSubPhase_ = effectiveSubPhase;
			return;
		}

		// Section transitions
		if (telemetry.sectionKind != prevSectionKind_) {
			const auto prevSec = static_cast<music::StageSectionKind>(prevSectionKind_);
			if ((prevSec == music::StageSectionKind::BreakdownBonus ||
				 prevSec == music::StageSectionKind::BreakdownFallback) &&
				sec != music::StageSectionKind::BreakdownBonus &&
				sec != music::StageSectionKind::BreakdownFallback) {
				// Instantly clear any lingering bonus orbs on breakdown exit
				ClearBonusOrbsWithFadeSparks(vfx);
			}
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
				vfx.TriggerBreakdownWingMode();
				vfx.SetPalette(PaletteId::AcidEmerald);
				hasTriggeredBreakdownWing_ = true;
				break;
			case music::StageSectionKind::BreakdownFallback:
				ClearActiveHazards();
				bonusFlightActive_ = false;
				vfx.SetVisualizerMergeTarget(0.0f);
				vfx.SetPalette(PaletteId::CyberNeon);
				SetBanner("BREAKDOWN BREATHER — REGROUP", 0x70D8FFFFu, 2.2f);
				break;
			case music::StageSectionKind::PeakDrop:
				bonusFlightActive_ = false;
				vfx.SetVisualizerMergeTarget(0.0f);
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
				bonusFlightActive_ = false;
				vfx.SetVisualizerMergeTarget(0.0f);
				if (!boss_.active) {
					StartBossEncounter(DjBossKind::ApexBoss, telemetry, vfx);
				}
				break;
			case music::StageSectionKind::Outro:
				bonusFlightActive_ = false;
				vfx.SetVisualizerMergeTarget(0.0f);
				ClearActiveHazards();
				vfx.SetPalette(PaletteId::GlacialGold);
				SetBanner("OUTRO — FINAL MIX", 0xFFE058FFu, 2.2f);
				break;
			default:
				break;
			}
		}

		// Breakdown sub-phase transitions (2-Bar Tension Riser -> 6-Bar Heavy Drop / Full-Screen Merge)
		if (effectiveSubPhase != prevBreakdownSubPhase_ ||
			(telemetry.sectionKind != prevSectionKind_ && sec == music::StageSectionKind::BreakdownBonus)) {
			if (sec == music::StageSectionKind::BreakdownBonus) {
				if (effectiveSubPhase == audio::BreakdownSubPhase::TensionRiser) {
					ClearActiveHazards();
					bonusFlightActive_ = false;
					vfx.SetVisualizerMergeTarget(0.0f);
					if (!IsBreakdownWingMode(vfx.CurrentWingMode())) {
						vfx.TriggerBreakdownWingMode();
					}
					vfx.SetPalette(PaletteId::AcidEmerald);
					hasTriggeredBreakdownWing_ = true;
					SetBanner("TENSION RISER — BRACE FOR MERGE", 0x48F8FFFFu, 2.2f);
				} else if (effectiveSubPhase == audio::BreakdownSubPhase::HeavyDrop) {
					ClearActiveHazards();
					bonusFlightActive_ = true;
					midBarBonusWaveSpawned_ = false;
					bonusBeatInBar_ = 0u;
					vfx.SetVisualizerMergeTarget(1.0f);
					if (!IsBreakdownWingMode(vfx.CurrentWingMode())) {
						vfx.TriggerBreakdownWingMode();
					}
					vfx.SetPalette(PaletteId::AcidEmerald);
					hasTriggeredBreakdownWing_ = true;
					vfx.TriggerBreakdownDropImpact();
					SpawnPeakShockwave(0x39FF6AFFu);
					shakeTimer_ = 0.45f;
					shakeIntensity_ = 0.34f;
					SetBanner("BREAKDOWN DROP — FULL 2D FLIGHT!", 0x39FF6AFFu, 2.6f);
					SpawnBonusConstellation(telemetry.currentBar * 2u);
				}
			} else if (sec == music::StageSectionKind::BreakdownFallback &&
					   effectiveSubPhase == audio::BreakdownSubPhase::TensionRiser) {
				bonusFlightActive_ = false;
				vfx.SetVisualizerMergeTarget(0.0f);
				SetCallout("INCOMING PEAK DROP", 0xFFAE38FFu, 1.8f);
			}
		}
		prevBreakdownSubPhase_ = effectiveSubPhase;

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
			midBarBonusWaveSpawned_ = false;
			bonusBeatInBar_ = 0u;
			introBeatInBar_ = 0u;
			SpawnWaveForBar(telemetry.currentBar, sec, telemetry);
			if (boss_.active && !boss_.retreating) {
				const uint8_t newVuln = ComputeBossVulnerableBus(telemetry.currentBar, boss_.startBar, telemetry.busUnlocked);
				if (newVuln != boss_.vulnerableBus) {
					boss_.vulnerableBus = newVuln;
					SetCallout(GetBusVisualTheme(newVuln).shortName, GetBusVisualTheme(newVuln).primaryColor, 1.1f);
				}
			}
		} else if (sec == music::StageSectionKind::Intro &&
				   telemetry.currentBar < 8u &&
				   telemetry.beatPhase < prevBeatPhase_) {
			++introBeatInBar_;
			if (introBeatInBar_ == 2u) {
				SpawnIntroProjectileVolley(telemetry.currentBar, 1u);
			}
		} else if (bonusFlightActive_ &&
				   effectiveSubPhase == audio::BreakdownSubPhase::HeavyDrop &&
				   telemetry.beatPhase < prevBeatPhase_) {
			++bonusBeatInBar_;
			if (bonusBeatInBar_ == 2u) {
				midBarBonusWaveSpawned_ = true;
				SpawnBonusConstellation(telemetry.currentBar * 2u + 1u);
			} else if (bonusBeatInBar_ == 1u || bonusBeatInBar_ == 3u) {
				SpawnBonusStreamPulse(telemetry.currentBar * 4u + bonusBeatInBar_);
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

		// 1. Ship Movement: 1D horizontal rail normally, unlocked 2D flight with continuous spin during BreakdownBonus HeavyDrop
		if (bonusFlightActive_) {
			const float moveVx = input.railMoveX * kDjBonusShipSpeed;
			const float rawY = (std::abs(input.bonusMoveY) > 1e-4f) ? input.bonusMoveY : input.moveY;
			const float moveVy = rawY * kDjBonusShipSpeed;
			shipVx_ = moveVx;
			shipVy_ = moveVy;
			shipX_ = std::clamp(shipX_ + moveVx * dt, -kDjBonusHalfW, kDjBonusHalfW);
			shipY_ = std::clamp(shipY_ + moveVy * dt, kDjBonusMinY, kDjBonusMaxY);

			constexpr float kBreakdownSpinRate = 2.85f;
			shipHeadingAngle_ = WrapAnglePi(shipHeadingAngle_ + kBreakdownSpinRate * dt);
			const float targetBank = std::clamp(-input.railMoveX * 0.35f, -0.45f, 0.45f);
			shipBankRoll_ += (targetBank - shipBankRoll_) * std::min(1.0f, dt * 12.0f);
			shipTilt_ += (0.0f - shipTilt_) * std::min(1.0f, dt * 12.0f);
		} else {
			const float moveVx = input.railMoveX * kDjShipSpeed;
			shipVx_ = moveVx;
			shipVy_ = 0.0f;
			shipX_ = std::clamp(shipX_ + moveVx * dt, -kDjRailHalfWidth, kDjRailHalfWidth);
			const float dy = kDjRailY - shipY_;
			if (std::abs(dy) <= 0.02f) {
				shipY_ = kDjRailY;
			} else {
				shipY_ += dy * std::min(1.0f, dt * 8.5f);
			}
			const float headingDiff = WrapAnglePi(0.0f - shipHeadingAngle_);
			if (std::abs(headingDiff) <= 0.005f) {
				shipHeadingAngle_ = 0.0f;
			} else {
				shipHeadingAngle_ = WrapAnglePi(shipHeadingAngle_ + headingDiff * std::min(1.0f, dt * 9.0f));
			}
			shipBankRoll_ += (0.0f - shipBankRoll_) * std::min(1.0f, dt * 12.0f);
			const float targetTilt = -input.railMoveX * 0.28f;
			shipTilt_ += (targetTilt - shipTilt_) * std::min(1.0f, dt * 14.0f);
		}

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
				if (prevPerfPadHeld_) {
					audio_.SetActiveBusPerfPadHeld(true);
				}
				SetCallout(GetBusVisualTheme(nextBus).shipFormName, GetBusVisualTheme(nextBus).primaryColor, 1.0f);
			}
		}

		if (flipProgress_ < 1.0f) {
			flipProgress_ = std::min(1.0f, flipProgress_ + dt / kDjShipFlipDuration);
		}

		// 3. Volume Fader Control (conflict-free: W/S & Up/Down drive 2D flight during bonus, triggers still available)
		const float effectiveVolRate = bonusFlightActive_ ? input.triggerVolumeRate : input.volumeRate;
		if (std::abs(effectiveVolRate) > 1e-4f) {
			audio_.NudgeActiveBusVolume(effectiveVolRate * kDjVolumeRatePerSec * dt);
		}

		// 4. Key 1: Per-Bus Latching Filter/FX Toggle (Tap)
		if (input.filterTogglePressed && telemetry.busUnlocked[activeBus_]) {
			audio_.ToggleActiveBusFilter();
			const bool nextLatched = !telemetry.busFilterLatched[activeBus_];
			const uint32_t col = GetBusVisualTheme(activeBus_).primaryColor;
			if (nextLatched) {
				vfx.TriggerRailFlash(col, 0.55f);
			}
			SetCallout(BusFilterCallout(activeBus_, nextLatched), nextLatched ? 0xFFAE38FFu : 0xA8C8E0FFu, 1.2f);
		}
		const float targetFilterVisual = telemetry.busFilterLatched[activeBus_] ? 0.65f : 0.0f;
		filterHoldAmount_ += (targetFilterVisual - filterHoldAmount_) * std::min(1.0f, dt * 8.0f);

		// 5. Key 2: Momentary Performance Pad (Hold / Tap)
		if (input.perfPadHeld != prevPerfPadHeld_) {
			prevPerfPadHeld_ = input.perfPadHeld;
			if (telemetry.busUnlocked[activeBus_]) {
				audio_.SetActiveBusPerfPadHeld(input.perfPadHeld);
				if (input.perfPadHeld) {
					SetCallout(PerfPadCalloutForBus(activeBus_), 0x38FF9CFFu, 0.85f);
				}
			}
		}

		// 6. Space / 4: 4-Beat Count-In 2-Bar Looper
		if (input.loopLockPressed && telemetry.busUnlocked[activeBus_]) {
			audio_.PressActiveBusLooper();
			const bool arming = (telemetry.busLoopState[activeBus_] == audio::BusLoopState::Idle);
			SetCallout(arming ? "LOOP ARMED — WAIT BAR" : "LOOP CLEARED",
					   arming ? 0xFF2848FFu : 0xA8C8E0FFu, 1.3f);
		}

		// 7. Key 3: Track-Specific Quantized Bar-4 Fill (Tap to Arm)
		if (input.fillPressed) {
			audio_.ArmQuantizedFillForActiveBus();
			SetCallout(BusFillArmedCallout(activeBus_), 0xFF42D0FFu, 1.4f);
		}

		// Execute quantized fill clearing pulse wave when Bar 4 of phrase fires with fillArmed
		if (telemetry.barInPhrase == 3u && telemetry.fillArmed && !fillExecutedThisBar_) {
			fillExecutedThisBar_ = true;
			const uint32_t fillCol = GetBusVisualTheme(telemetry.fillTargetBus).primaryColor;
			SpawnFillSweepWave(fillCol);
			vfx.TriggerRailFlash(fillCol, 0.85f);
			SetCallout("QUANTIZED FILL!", fillCol, 1.3f);
		}
	}

	void DjStageGame::FireBeatSyncedWeapon(uint8_t busIdx,
										   const audio::DjTelemetry& telemetry,
										   VfxRenderer& vfx) noexcept {
		const float vol = std::clamp(telemetry.busVolume[busIdx], 0.0f, 1.0f);
		if (vol <= kDjMinFireVolume || !telemetry.busUnlocked[busIdx] ||
			telemetry.busWeaponOverheated[busIdx]) {
			return;
		}
		const bool alt = telemetry.busAltActive[busIdx];
		const bool overheated = telemetry.busWeaponOverheated[busIdx];
		const DjWeaponKind weapon = WeaponForBus(busIdx);
		const float dmg = ComputeWeaponDamage(weapon, vol, alt, overheated);
		const BusVisualTheme& theme = GetBusVisualTheme(busIdx);
		const bool inDrive = (!overheated && vol >= kDjDriveZoneThreshold);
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
			const float baseMaxHalfW = ComputeAoERadius(vol, overheated);
			const float effectiveMaxHalfW = baseMaxHalfW * (alt ? 0.84f : 1.0f);
			const float startHalfW = std::min(0.68f, effectiveMaxHalfW);
			lastSpawnedAoERadius_ = effectiveMaxHalfW;
			lastSpawnedPulseRollingSub_ = alt;
			DjPulseRing* slot = &pulseRings_[0];
			for (DjPulseRing& r : pulseRings_) {
				if (!r.active) {
					slot = &r;
					break;
				}
			}
			*slot = DjPulseRing{};
			slot->x = shipX_;
			slot->y = shipY_ + 0.35f;
			slot->startY = slot->y;
			slot->speedY = 15.0f + vol * 4.5f;
			slot->halfWidth = startHalfW;
			slot->maxHalfWidth = effectiveMaxHalfW;
			slot->radius = startHalfW;
			slot->maxRadius = effectiveMaxHalfW;
			slot->thickness = 0.40f + vol * 0.24f;
			slot->age = 0.0f;
			slot->duration = 1.25f;
			slot->damage = dmg;
			slot->color = projColor;
			slot->ringId = nextRingId_++;
			slot->weaponBus = 0u;
			slot->inDriveZone = inDrive;
			slot->rollingSubAlt = alt;
			slot->crushRadiusScale = alt ? 0.60f : 1.0f;
			slot->active = true;

			vfx.TriggerRailFlash(projColor, 0.35f + vol * 0.45f);
			vfx.Particles().SpawnBurst(shipX_, shipY_ + 0.25f, 12, 2.0f, 6.0f, 0.24f, projColor, 2, 3.4f);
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
				p->y = shipY_ + 0.65f;
				p->vx = (count == 3) ? offset * 2.2f : 0.0f;
				p->vy = speed;
				p->damage = dmg;
				p->width = 0.11f + vol * 0.07f;
				p->color = projColor;
				p->weaponBus = 1u;
				p->kind = weapon;
				p->active = true;
			}
			vfx.Particles().SpawnDirectional(shipX_, shipY_ + 0.6f, 0.0f, 1.0f, 0.35f, 5, 3.0f, 7.0f, 0.18f, projColor, 1, 4.0f);
			break;
		}

		case DjWeaponKind::PiercingBassBeam: {
			DjProjectile* p = allocProjectile();
			*p = DjProjectile{};
			p->x = shipX_;
			p->baseX = shipX_;
			p->y = shipY_ + 0.60f;
			p->vx = 0.0f;
			p->vy = 19.0f + vol * 3.5f;
			p->damage = dmg;
			p->width = 0.24f + vol * 0.14f;
			p->zigAmp = alt ? (0.12f + vol * 0.08f) : 0.0f;
			p->zigFreq = alt ? 26.0f : 0.0f;
			p->color = 0x39FF6AFFu;
			p->pierceId = nextPierceId_++;
			p->weaponBus = 2u;
			p->kind = weapon;
			p->piercing = true;
			p->jaggedAlt = alt;
			p->active = true;

			const uint32_t sparkCol = alt ? 0xD8FF48FFu : 0x00FF7FFFu;
			vfx.Particles().SpawnDirectional(shipX_, shipY_ + 0.55f, 0.0f, 1.0f, 0.26f, 7, 3.0f, 7.2f, 0.18f, sparkCol, 2, 3.4f);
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
				p->y = shipY_ + 0.65f;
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
			vfx.Particles().SpawnDirectional(shipX_, shipY_ + 0.6f, 0.0f, 1.0f, 0.45f, 6, 3.0f, 6.5f, 0.20f, projColor, 1, 3.5f);
			break;
		}
		}
	}

	void DjStageGame::UpdateBoss(float dt,
								 [[maybe_unused]] double bpm,
								 const audio::DjTelemetry& telemetry,
								 [[maybe_unused]] VfxRenderer& vfx) noexcept {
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
			} else {
				// Rhythmic OrbBolt bursts (rewards flipping briefly to Bus 0 Kick to parry incoming fire)
				const int boltCount = (boss_.kind == DjBossKind::ApexBoss) ? 2 : 1;
				for (int bi = 0; bi < boltCount; ++bi) {
					const float spread = (boltCount == 2) ? (bi == 0 ? -0.95f : 0.95f) : 0.0f;
					for (DjBossAttack& a : bossAttacks_) {
						if (!a.active) {
							a = DjBossAttack{};
							a.kind = DjBossAttack::Kind::OrbBolt;
							a.x = std::clamp(boss_.x + spread, -kDjRailHalfWidth + 0.35f, kDjRailHalfWidth - 0.35f);
							a.y = boss_.y - 0.9f;
							a.vx = std::clamp((shipX_ - boss_.x) * 0.32f + spread * 0.45f, -2.0f, 2.0f);
							a.vy = -4.6f;
							a.halfWidth = 0.32f;
							a.firing = true;
							a.active = true;
							break;
						}
					}
				}
			}
		}
	}

	void DjStageGame::UpdateIncomingAttacks(float dt, double bpm, VfxRenderer& vfx) noexcept {
		const float beatsPerSec = static_cast<float>(std::clamp(bpm, 40.0, 240.0) / 60.0);
		for (DjBossAttack& a : bossAttacks_) {
			if (!a.active) {
				continue;
			}
			if (a.kind == DjBossAttack::Kind::PlasmaColumn) {
				if (!boss_.active) {
					a.active = false;
					continue;
				}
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
				if (DistanceSq(a.x, a.y, shipX_, shipY_) <= 0.72f * 0.72f) {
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
										telemetry.busWeaponOverheated[curBus]);

		// Spawn Overdrive crackling sparks around ship perimeter in Drive Zone
		if (outcome_ == StageOutcome::Playing && lastShipGlow_.sparkRate > 0.1f) {
			sparkAccum_ += clampedDt * lastShipGlow_.sparkRate;
			const BusVisualTheme& theme = GetBusVisualTheme(curBus);
			while (sparkAccum_ >= 1.0f) {
				sparkAccum_ -= 1.0f;
				const float ang = NextRand01() * kTwoPi;
				const float sx = shipX_ + std::cos(ang) * lastShipGlow_.haloRadiusWorld;
				const float sy = shipY_ + std::sin(ang) * lastShipGlow_.haloRadiusWorld;
				vfx.Particles().Spawn(sx, sy,
									  std::cos(ang) * 1.8f, std::sin(ang) * 1.8f,
									  3.2f, 0.24f,
									  static_cast<uint8_t>((theme.overdriveColor >> 24) & 0xFFu),
									  static_cast<uint8_t>((theme.overdriveColor >> 16) & 0xFFu),
									  static_cast<uint8_t>((theme.overdriveColor >> 8) & 0xFFu),
									  1);
			}
		}

		// Update interactive WingVisualizer ship wake while unlocked in BreakdownBonus 2D flight
		if (bonusFlightActive_ && outcome_ == StageOutcome::Playing) {
			math::Vec3f shipScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ shipX_, shipY_, 0.0f }, shipScr)) {
				const float invW = 1.0f / static_cast<float>(std::max(1, vfx.Camera().ScreenWidth()));
				const float invH = 1.0f / static_cast<float>(std::max(1, vfx.Camera().ScreenHeight()));
				vfx.SetVisualizerShipInteraction(
					true,
					shipScr.x * invW,
					shipScr.y * invH,
					shipVx_ / kDjBonusShipSpeed,
					-shipVy_ / kDjBonusShipSpeed,
					lastShipGlow_.emissive01);
			}
		} else {
			vfx.SetVisualizerShipInteraction(false, 0.5f, 0.5f, 0.0f, 0.0f, 0.0f);
		}

		// Engine thruster trail scaled by busVolume (oriented behind dynamic ship heading)
		if (outcome_ == StageOutcome::Playing && telemetry.playing) {
			const BusVisualTheme& theme = GetBusVisualTheme(curBus);
			const uint32_t trailCol = LerpColor(theme.primaryColor, theme.overdriveColor, lastShipGlow_.trailIntensity01 * 0.5f);
			if (NextRand01() < 0.35f + lastShipGlow_.trailIntensity01 * 0.65f) {
				const float fwdX = -std::sin(shipHeadingAngle_);
				const float fwdY = std::cos(shipHeadingAngle_);
				vfx.Particles().SpawnDirectional(shipX_ - fwdX * 0.62f, shipY_ - fwdY * 0.62f,
												 -fwdX, -fwdY,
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

		// Update Bus 0 Defensive Traveling Seismic Shockwaves (purely intercepts/vaporizes incoming projectiles, ZERO enemy/boss damage)
		for (DjPulseRing& r : pulseRings_) {
			if (!r.active) continue;
			r.age += clampedDt;
			r.y += r.speedY * clampedDt;
			const float expandT = std::min(1.0f, r.age / 0.34f);
			const float ease = 1.0f - (1.0f - expandT) * (1.0f - expandT);
			const float startW = std::min(0.68f, r.maxHalfWidth);
			r.halfWidth = startW + (r.maxHalfWidth - startW) * ease;
			r.radius = r.halfWidth;

			// Intercept, block, and vaporize incoming enemy/boss projectiles (scaled by Rolling Sub cadence)
			for (DjBossAttack& a : bossAttacks_) {
				if (!a.active || a.kind != DjBossAttack::Kind::OrbBolt) continue;
				const float crushHalfW = r.halfWidth * r.crushRadiusScale + a.halfWidth * r.crushRadiusScale;
				if (std::abs(a.x - r.x) > crushHalfW) {
					continue;
				}
				const float dxNorm = (a.x - r.x) / std::max(0.15f, r.halfWidth);
				const float waveFrontY = r.y - 0.38f * dxNorm * dxNorm;
				const float crushThick = (r.thickness + a.halfWidth + 0.14f) * r.crushRadiusScale;
				if (std::abs(a.y - waveFrontY) <= crushThick) {
					a.active = false;
					score_ += kDjShockwaveCrushScore;
					vfx.Particles().SpawnBurst(a.x, a.y, 16, 2.2f, 7.2f, 0.30f, 0xFFF6DCFFu, 2, 3.0f);
					vfx.Particles().SpawnBurst(a.x, a.y, 10, 1.8f, 5.8f, 0.25f, r.color, 1, 3.4f);
					vfx.SpawnShockwave(a.x, a.y, 0xFFF6DCFFu);
				}
			}

			if (r.age >= r.duration || r.y > kArenaHalfH + 1.4f) {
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

			// Collision with player
			if (outcome_ == StageOutcome::Playing) {
				const float hitDist = e.radius + 0.56f;
				if (DistanceSq(e.x, e.y, shipX_, shipY_) <= hitDist * hitDist) {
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
			orb.phase += clampedDt * orb.waveFreq;
			orb.rotAngle += clampedDt * (orb.kind == DjBonusOrbKind::NovaCore ? 2.4f
										 : (orb.kind == DjBonusOrbKind::HyperStar ? 3.2f : 2.2f));
			orb.anchorX += orb.vx * clampedDt;
			orb.anchorY += orb.vy * clampedDt;
			const float boundX = orb.fullScreen ? kDjBonusHalfW : kDjRailHalfWidth;
			const float ox = std::clamp(orb.anchorX + std::sin(orb.phase) * orb.waveAmp, -boundX, boundX);
			const float oy = orb.anchorY + std::cos(orb.phase * 1.15f) * orb.waveAmpY;
			orb.x = ox;
			orb.y = oy;
			const float pickupR = (orb.kind == DjBonusOrbKind::NovaCore) ? 1.38f : 1.12f;
			if (outcome_ == StageOutcome::Playing &&
				DistanceSq(ox, oy, shipX_, shipY_) <= pickupR * pickupR) {
				score_ += orb.value;
				orb.active = false;

				math::Vec3f orbScr{};
				const bool hasScr = vfx.Camera().WorldToScreen(math::Vec3f{ ox, oy, 0.0f }, orbScr);
				const float normX = hasScr ? (orbScr.x / static_cast<float>(std::max(1, vfx.Camera().ScreenWidth()))) : 0.5f;
				const float normY = hasScr ? (orbScr.y / static_cast<float>(std::max(1, vfx.Camera().ScreenHeight()))) : 0.5f;

				if (orb.kind == DjBonusOrbKind::NovaCore) {
					vfx.Particles().SpawnBurst(ox, oy, 42, 2.8f, 10.5f, 0.55f, 0xFFF498FFu, 2, 2.4f);
					vfx.Particles().SpawnBurst(ox, oy, 24, 2.0f, 8.2f, 0.44f, 0xFF54E8FFu, 2, 2.8f);
					vfx.SpawnShockwave(ox, oy, 0xFFF498FFu);
					vfx.SpawnShockwave(ox, oy, 0x48F8FFFFu);
					SpawnPeakShockwave(0xFFE068FFu);
					vfx.TriggerVisualizerRipple(normX, normY, 1.55f, 0xFFF078FFu);
					vfx.TriggerVisualizerRipple(normX, normY, 1.20f, 0x48F8FFFFu);
					shakeTimer_ = std::max(shakeTimer_, 0.22f);
					shakeIntensity_ = std::max(shakeIntensity_, 0.20f);
					audio_.TriggerBonusPickup(3u);
					SetCallout("NOVA CORE +1000!", 0xFFF498FFu, 1.25f);
				} else if (orb.kind == DjBonusOrbKind::HyperStar) {
					vfx.Particles().SpawnBurst(ox, oy, 26, 2.2f, 8.0f, 0.42f, 0xFF54E8FFu, 2, 2.6f);
					vfx.Particles().SpawnBurst(ox, oy, 16, 1.5f, 6.0f, 0.34f, 0xFFFFFFFFu, 2, 3.0f);
					vfx.SpawnShockwave(ox, oy, 0xFF54E8FFu);
					vfx.TriggerVisualizerRipple(normX, normY, 1.08f, 0xFF54E8FFu);
					audio_.TriggerBonusPickup(2u);
					SetCallout("HYPER STAR +600!", 0xFF54E8FFu, 0.9f);
				} else if (orb.kind == DjBonusOrbKind::GoldPrism) {
					vfx.Particles().SpawnBurst(ox, oy, 16, 1.8f, 6.2f, 0.32f, 0xFFD840FFu, 2, 2.8f);
					vfx.Particles().SpawnBurst(ox, oy, 8, 1.2f, 4.5f, 0.24f, 0xFFF8C0FFu, 1, 3.2f);
					vfx.TriggerVisualizerRipple(normX, normY, 0.72f, 0xFFD840FFu);
				} else {
					vfx.Particles().SpawnBurst(ox, oy, 10, 1.4f, 4.8f, 0.24f, orb.color, 2, 3.0f);
					vfx.TriggerVisualizerRipple(normX, normY, 0.42f, orb.color);
				}
				continue;
			}
			if (orb.anchorY < -kArenaHalfH - 1.4f) {
				orb.active = false;
			}
		}

		if (outcome_ == StageOutcome::Playing) {
			UpdateBoss(clampedDt, telemetry.bpm, telemetry, vfx);
			UpdateIncomingAttacks(clampedDt, telemetry.bpm, vfx);
		}

		prevBeatPhase_ = telemetry.beatPhase;
	}

	void DjStageGame::RenderScrollingBarLines(Framebuffer& fb,
											  const VfxRenderer& vfx,
											  const audio::DjTelemetry& telemetry,
											  float railVisibility) const noexcept {
		if (railVisibility <= 0.02f) {
			return;
		}
		const LaneRect lane = vfx.CurrentLaneRect();
		math::Vec3f railScr{};
		if (!vfx.Camera().WorldToScreen(math::Vec3f{ 0.0f, kDjRailY, 0.0f }, railScr)) {
			return;
		}

		const int clipMinX = lane.left + 4;
		const int clipMinY = lane.top + 34;
		const int clipMaxX = lane.right - 4;
		const int clipMaxY = lane.bottom - 4;
		if (clipMaxX <= clipMinX || clipMaxY <= clipMinY) {
			return;
		}

		const float barScrollHeight = static_cast<float>(lane.height) * 0.22f;
		const uint32_t baseAbsBar = std::max(telemetry.absoluteBar, telemetry.currentBar);
		const float curBarTime = static_cast<float>(baseAbsBar) + std::clamp(telemetry.barProgress01, 0.0f, 1.0f);
		const auto barScreenY = [&](float barCoord) noexcept -> float {
			return railScr.y - (barCoord - curBarTime) * barScrollHeight;
		};

		const uint8_t curBus = std::min<uint8_t>(activeBus_, static_cast<uint8_t>(audio::kDjBusCount - 1u));
		const audio::BusLoopState loopState = telemetry.busLoopState[curBus];
		const bool showRedRecBand = (loopState == audio::BusLoopState::WaitingForBar ||
									 loopState == audio::BusLoopState::CountIn ||
									 loopState == audio::BusLoopState::Recording);

		// 1. Highlight the exact 2-bar recording band in glowing crimson-red while armed/counting-in/recording
		if (showRedRecBand && telemetry.activeLoopRecordEndBar > telemetry.activeLoopRecordStartBar) {
			const float startBarF = static_cast<float>(telemetry.activeLoopRecordStartBar);
			const float endBarF = static_cast<float>(telemetry.activeLoopRecordEndBar);
			const float bandBotY = barScreenY(startBarF);
			const float bandTopY = barScreenY(endBarF);
			const int ry0 = std::max(clipMinY, static_cast<int>(std::lround(bandTopY)));
			const int ry1 = std::min(clipMaxY, static_cast<int>(std::lround(bandBotY)));
			if (ry1 > ry0) {
				const float recPulse = (loopState == audio::BusLoopState::Recording)
					? (0.85f + 0.15f * std::sin(telemetry.beatPhase * kTwoPi))
					: 0.62f;
				const uint32_t bandTint = ScaleColor(0x520816FFu, recPulse);
				FillRectAdditive2D(fb, clipMinX, ry0, clipMaxX - clipMinX + 1, ry1 - ry0, bandTint);
				// Crisp crimson side border accents along the 2-bar band
				FillRectAdditive2D(fb, clipMinX, ry0, 3, ry1 - ry0, ScaleColor(0xFF2848FFu, 0.78f * recPulse));
				FillRectAdditive2D(fb, clipMaxX - 2, ry0, 3, ry1 - ry0, ScaleColor(0xFF2848FFu, 0.78f * recPulse));
			}
			for (uint32_t rb = telemetry.activeLoopRecordStartBar; rb <= telemetry.activeLoopRecordEndBar; ++rb) {
				const float ly = barScreenY(static_cast<float>(rb));
				if (ly >= static_cast<float>(clipMinY) && ly <= static_cast<float>(clipMaxY)) {
					const uint32_t edgeCol = (rb == telemetry.activeLoopRecordStartBar || rb == telemetry.activeLoopRecordEndBar)
						? 0xFF2848FFu
						: 0xC02040FFu;
					DrawLineClippedRect(fb, static_cast<float>(clipMinX), ly, static_cast<float>(clipMaxX), ly,
										clipMinX, clipMinY, clipMaxX, clipMaxY, edgeCol, true);
				}
			}
		}

		// 2. Subtle, low-alpha horizontal bar lines + ultra-faint beat ticks scrolling down to the ship rail
		const int minBar = std::max(0, static_cast<int>(baseAbsBar) - 1);
		const int maxBar = static_cast<int>(baseAbsBar) + 5;
		for (int b = minBar; b <= maxBar; ++b) {
			const float by = barScreenY(static_cast<float>(b));
			if (by >= static_cast<float>(clipMinY) && by <= static_cast<float>(clipMaxY)) {
				const bool isPhraseDownbeat = ((b % 4) == 0);
				const uint32_t lineCol = ScaleColor(
					isPhraseDownbeat ? 0x3A6898FFu : 0x1E3452FFu,
					(isPhraseDownbeat ? 0.48f : 0.30f) * railVisibility);
				DrawLineClippedRect(fb, static_cast<float>(clipMinX), by, static_cast<float>(clipMaxX), by,
									clipMinX, clipMinY, clipMaxX, clipMaxY, lineCol, true);
			}

			// Ultra-faint beat tick marks along corridor inner edges
			for (int beat = 1; beat <= 3; ++beat) {
				const float ty = barScreenY(static_cast<float>(b) + static_cast<float>(beat) * 0.25f);
				if (ty >= static_cast<float>(clipMinY) && ty <= static_cast<float>(clipMaxY)) {
					const uint32_t tickCol = ScaleColor(0x1C3048FFu, 0.25f * railVisibility);
					DrawLineClippedRect(fb, static_cast<float>(clipMinX), ty, static_cast<float>(clipMinX + 10), ty,
										clipMinX, clipMinY, clipMaxX, clipMaxY, tickCol, true);
					DrawLineClippedRect(fb, static_cast<float>(clipMaxX - 10), ty, static_cast<float>(clipMaxX), ty,
										clipMinX, clipMinY, clipMaxX, clipMaxY, tickCol, true);
				}
			}
		}
	}

	void DjStageGame::Render(Framebuffer& fb,
							 Depthbuffer& db,
							 const VfxRenderer& vfx,
							 const audio::DjTelemetry& telemetry,
							 float elapsedSeconds) const {
		const LaneRect lane = vfx.CurrentLaneRect();
		const float mergeAmt = vfx.VisualizerMergeAmount();
		const bool fullScreenMerged = (mergeAmt > 0.05f);
		const int clipMinX = fullScreenMerged ? 0 : (lane.left + 2);
		const int clipMinY = fullScreenMerged ? 0 : (lane.top + 2);
		const int clipMaxX = fullScreenMerged ? (fb.Width() - 1) : (lane.right - 2);
		const int clipMaxY = fullScreenMerged ? (fb.Height() - 1) : (lane.bottom - 2);

		// 1. Live Filter inward corridor warp visual while Slot 1 is held
		if (filterHoldAmount_ > 0.02f && !fullScreenMerged) {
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

		// 2. Subtle Scrolling Horizontal Bar Grid & Red 2-Bar Looper Highlight
		const float railVisibility = std::clamp(1.0f - mergeAmt * 1.25f, 0.0f, 1.0f);
		if (!fullScreenMerged && railVisibility > 0.02f) {
			RenderScrollingBarLines(fb, vfx, telemetry, railVisibility);
		}

		// 3. Render 1D horizontal mixer rail under the ship (fades out cleanly during full-screen merge)
		if (railVisibility > 0.02f) {
			math::Vec3f railL{};
			math::Vec3f railR{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ -kDjRailHalfWidth, kDjRailY, 0.0f }, railL) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ kDjRailHalfWidth, kDjRailY, 0.0f }, railR)) {
				const uint32_t activeCol = GetBusVisualTheme(activeBus_).primaryColor;
				DrawLineClippedRect(fb, railL.x, railL.y, railR.x, railR.y,
									lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
									ScaleColor(activeCol, 0.42f * railVisibility), true);
				DrawDiamond2D(fb, static_cast<int>(std::lround(railL.x)), static_cast<int>(std::lround(railL.y)), 4, ScaleColor(activeCol, 0.7f * railVisibility), true);
				DrawDiamond2D(fb, static_cast<int>(std::lround(railR.x)), static_cast<int>(std::lround(railR.y)), 4, ScaleColor(activeCol, 0.7f * railVisibility), true);
			}
		}

		// 3. Beat Metronome peripheral rail notches
		vfx.RenderBeatMetronome(fb, ToVisualTelemetry(telemetry), beatDashFlash_, shipY_);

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

		// 6. Render Breakdown Bonus Orbs (PulseOrb 1x, GoldPrism 3x, HyperStar 6x, NovaCore 10x)
		for (const DjBonusOrb& orb : bonusOrbs_) {
			if (!orb.active) continue;
			math::Vec3f scr{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ orb.x, orb.y, 0.0f }, scr)) {
				continue;
			}
			const int sx = static_cast<int>(std::lround(scr.x));
			const int sy = static_cast<int>(std::lround(scr.y));

			if (orb.kind == DjBonusOrbKind::NovaCore) {
				// Multi-ring incandescent NovaCore jackpot centerpiece (10x points)
				const float pulse = 0.78f + 0.18f * std::sin(orb.phase * 2.0f);
				const math::Mat4f starModel = mul(
					mul(math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
						math::RotateZ(orb.rotAngle)),
					math::Scale(math::Vec3f{ pulse, pulse, pulse }));
				vfx.DrawWireframe(fb, vfx.HyperStarWire(), starModel, 0xFFF498FFu, true);
				const math::Mat4f innerModel = mul(
					mul(math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
						mul(math::RotateZ(-orb.rotAngle * 1.4f), math::RotateY(orb.rotAngle * 0.7f))),
					math::Scale(math::Vec3f{ pulse * 0.78f, pulse * 0.78f, pulse * 0.78f }));
				vfx.DrawWireframe(fb, vfx.OctahedronWire(), innerModel, 0x48F8FFFFu, true);
				DrawCircle2D(fb, scr.x, scr.y, 20.0f + 4.0f * std::sin(orb.phase * 2.2f), 20, 0xFF54E8FFu, true);
				DrawCircle2D(fb, scr.x, scr.y, 14.0f, 18, 0xFFF498FFu, true);
				DrawCircle2D(fb, scr.x, scr.y, 8.0f, 14, 0xFFFFFFFFu, true);
			} else if (orb.kind == DjBonusOrbKind::HyperStar) {
				// Pulsing 8-point white/magenta starburst with radial flare spikes
				const float pulse = 0.58f + 0.14f * std::sin(orb.phase * 2.4f);
				const math::Mat4f starModel = mul(
					mul(math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
						math::RotateZ(orb.rotAngle)),
					math::Scale(math::Vec3f{ pulse, pulse, pulse }));
				vfx.DrawWireframe(fb, vfx.HyperStarWire(), starModel, 0xFF54E8FFu, true);
				const math::Mat4f innerModel = mul(
					mul(math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
						math::RotateZ(-orb.rotAngle * 1.4f)),
					math::Scale(math::Vec3f{ pulse * 0.65f, pulse * 0.65f, pulse * 0.65f }));
				vfx.DrawWireframe(fb, vfx.HyperStarWire(), innerModel, 0xFFFFFFFFu, true);
				DrawCircle2D(fb, scr.x, scr.y, 12.5f, 16, 0xFF54E8FFu, true);
				DrawLineClipped(fb, scr.x - 16.0f, scr.y, scr.x + 16.0f, scr.y, 0xFFB0F8FFu, true);
				DrawLineClipped(fb, scr.x, scr.y - 16.0f, scr.x, scr.y + 16.0f, 0xFFB0F8FFu, true);
			} else if (orb.kind == DjBonusOrbKind::GoldPrism) {
				// Rotating double-diamond Gold Prism (3x points)
				const math::Mat4f outerModel = mul(
					mul(math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
						mul(math::RotateZ(orb.rotAngle), math::RotateY(orb.rotAngle * 0.6f))),
					math::Scale(math::Vec3f{ 0.92f, 0.92f, 0.92f }));
				vfx.DrawWireframe(fb, vfx.DiamondWire(), outerModel, 0xFFD840FFu, true);
				const math::Mat4f innerModel = mul(
					mul(math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
						math::RotateZ(-orb.rotAngle * 1.25f)),
					math::Scale(math::Vec3f{ 0.58f, 0.58f, 0.58f }));
				vfx.DrawWireframe(fb, vfx.DiamondWire(), innerModel, 0xFFF8C0FFu, true);
				DrawCircle2D(fb, scr.x, scr.y, 9.0f, 14, 0xFFB830FFu, true);
			} else {
				// Bright cyan/emerald PulseOrb dot
				DrawCircle2D(fb, scr.x, scr.y, 5.5f, 10, orb.color, true);
				DrawCircle2D(fb, scr.x, scr.y, 2.5f, 8, 0xFFFFFFFFu, true);
				DrawDiamond2D(fb, sx, sy, 3, 0xC8FFFFFFu, true);
			}
		}

		// 7. Render Bus 0 Traveling Seismic Shockwave Arcs & Projectiles
		for (const DjPulseRing& r : pulseRings_) {
			if (!r.active) continue;
			const float fade = std::clamp(1.0f - (r.age / r.duration) * 0.55f, 0.25f, 1.0f);
			const uint32_t outerCrimson = ScaleColor(0xB81818FFu, fade * 0.80f);
			const uint32_t bodyCol = ScaleColor(r.color, fade);
			const uint32_t hotEdgeCol = ScaleColor(0xFFF6DCFFu, fade);
			constexpr int kArcSegments = 20;

			auto drawCrescentPass = [&](float yOffsetWorld, uint32_t col) noexcept {
				if ((col & 0xFFFFFF00u) == 0u) return;
				math::Vec3f prevScr{};
				bool hasPrev = false;
				for (int seg = 0; seg <= kArcSegments; ++seg) {
					const float u = static_cast<float>(seg) / static_cast<float>(kArcSegments) * 2.0f - 1.0f;
					const float wx = r.x + u * r.halfWidth;
					const float wy = r.y - 0.38f * u * u + yOffsetWorld;
					math::Vec3f curScr{};
					if (vfx.Camera().WorldToScreen(math::Vec3f{ wx, wy, 0.0f }, curScr)) {
						if (hasPrev) {
							DrawLineClippedRect(fb, prevScr.x, prevScr.y, curScr.x, curScr.y,
												clipMinX, clipMinY, clipMaxX, clipMaxY, col, true);
						}
						prevScr = curScr;
						hasPrev = true;
					} else {
						hasPrev = false;
					}
				}
			};

			drawCrescentPass(-0.18f, outerCrimson);
			drawCrescentPass(-0.08f, bodyCol);
			drawCrescentPass(0.00f, bodyCol);
			drawCrescentPass(+0.06f, hotEdgeCol);
			if (r.inDriveZone) {
				drawCrescentPass(-0.26f, ScaleColor(bodyCol, 0.65f));
				drawCrescentPass(+0.11f, ScaleColor(hotEdgeCol, 0.85f));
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
											clipMinX, clipMinY, clipMaxX, clipMaxY,
											p.color, true);
						prevX = tailScr.x;
						prevY = tailScr.y;
					}
				}
				DrawDiamond2D(fb, static_cast<int>(std::lround(headScr.x)), static_cast<int>(std::lround(headScr.y)), 4, 0xFFFFFFFFu, true);
			} else if (p.kind == DjWeaponKind::PiercingBassBeam) {
				// Shorter, rounder vivid neon-green plasma orb/capsule (~63% shorter trail)
				math::Vec3f edgeScr{};
				float pxR = 7.5f;
				if (vfx.Camera().WorldToScreen(math::Vec3f{ p.x + p.width * 0.72f, p.y, 0.0f }, edgeScr)) {
					pxR = std::clamp(std::abs(edgeScr.x - headScr.x), 5.5f, 12.5f);
				}

				const int cx = static_cast<int>(std::lround(headScr.x));
				const int cy = static_cast<int>(std::lround(headScr.y));

				// Compact neon-green wake (0.42 world units instead of 1.15)
				if (vfx.Camera().WorldToScreen(math::Vec3f{ p.x, p.y - 0.42f, 0.0f }, tailScr)) {
					DrawLineClippedRect(fb, headScr.x, headScr.y, tailScr.x, tailScr.y,
										clipMinX, clipMinY, clipMaxX, clipMaxY, 0x00FF7FFFu, true);
					DrawLineClippedRect(fb, headScr.x - 1.5f, headScr.y, tailScr.x - 1.0f, tailScr.y,
										clipMinX, clipMinY, clipMaxX, clipMaxY, 0x39FF6AFFu, true);
					DrawLineClippedRect(fb, headScr.x + 1.5f, headScr.y, tailScr.x + 1.0f, tailScr.y,
										clipMinX, clipMinY, clipMaxX, clipMaxY, 0x39FF6AFFu, true);
				}

				// Multi-pass additive vivid neon emerald bloom
				DrawCircle2D(fb, headScr.x, headScr.y, pxR * 1.45f, 16, ScaleColor(0x00FF7FFFu, 0.55f), true);
				DrawCircle2D(fb, headScr.x, headScr.y, pxR * 1.15f, 16, 0x00FF7FFFu, true);
				DrawCircle2D(fb, headScr.x, headScr.y, pxR * 0.85f, 16, 0x39FF6AFFu, true);
				DrawCircle2D(fb, headScr.x, headScr.y, pxR * 0.48f, 12, 0xD8FFE8FFu, true);
				DrawDiamond2D(fb, cx, cy, std::max(2, static_cast<int>(pxR * 0.40f)), 0xFFFFFFFFu, true);

				if (p.jaggedAlt) {
					DrawDiamond2D(fb, cx, cy, static_cast<int>(pxR * 1.25f), 0xD8FF48FFu, true);
				}
			} else {
				if (vfx.Camera().WorldToScreen(math::Vec3f{ p.x, p.y - 0.55f, 0.0f }, tailScr)) {
					DrawLineClippedRect(fb, headScr.x, headScr.y, tailScr.x, tailScr.y,
										clipMinX, clipMinY, clipMaxX, clipMaxY,
										p.color, true);
					DrawLineClippedRect(fb, headScr.x - 1.0f, headScr.y, tailScr.x - 1.0f, tailScr.y,
										clipMinX, clipMinY, clipMaxX, clipMaxY,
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

		// 9. Render Clean High-Glow Ship Silhouette (Solid 3D Blinn-Phong + Radial Neon Aura + Rail Glow Strip)
		const bool blinkHide = (invulnTimer_ > 0.0f) && (std::fmod(invulnTimer_, 0.14f) < 0.07f);
		if (!blinkHide) {
			const uint8_t shownBus = (flipProgress_ < 0.5f) ? prevShipBus_ : activeBus_;
			const BusVisualTheme& theme = GetBusVisualTheme(shownBus);
			const float flipAngle = (flipProgress_ < 1.0f) ? (flipDir_ * flipProgress_ * kTwoPi) : 0.0f;
			const float shipScale = 0.80f + lastShipGlow_.emissive01 * 0.14f;
			const float vol = std::clamp(telemetry.busVolume[activeBus_], 0.0f, 1.0f);
			const bool busOverheated = telemetry.busWeaponOverheated[activeBus_];
			const bool overheatBlink = busOverheated && (std::fmod(elapsedSeconds, 0.14f) < 0.07f);

			const uint32_t shipTintCol = busOverheated
				? (overheatBlink ? 0xFF3824FFu : 0xFFAE38FFu)
				: (lastShipGlow_.inDriveZone
					? LerpColor(theme.primaryColor, theme.overdriveColor, 0.50f + 0.38f * telemetry.busPeakGauge[activeBus_])
					: LerpColor(theme.primaryColor, 0xFFFFFFFFu, lastShipGlow_.emissive01 * 0.24f));

			math::Vec3f shipScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ shipX_, shipY_, 0.0f }, shipScr)) {
				const int cx = static_cast<int>(std::lround(shipScr.x));
				const int cy = static_cast<int>(std::lround(shipScr.y));

				// 9A. Color-lit neon glow strip along the horizontal rail directly beneath the ship
				if (railVisibility > 0.02f) {
					const int stripHalfPx = static_cast<int>(std::lround(26.0f + vol * 44.0f + (lastShipGlow_.inDriveZone ? 22.0f : 0.0f)));
					const int rx0 = std::max(clipMinX, cx - stripHalfPx);
					const int rx1 = std::min(clipMaxX, cx + stripHalfPx);
					for (int dy = -2; dy <= 2; ++dy) {
						const int py = cy + dy;
						if (py < clipMinY || py > clipMaxY) continue;
						const float rowFade = (dy == 0 ? 1.0f : (std::abs(dy) == 1 ? 0.65f : 0.32f)) * railVisibility;
						for (int px = rx0; px <= rx1; ++px) {
							const float distNorm = static_cast<float>(std::abs(px - cx)) / static_cast<float>(std::max(1, stripHalfPx));
							const float fall = (1.0f - distNorm * distNorm) * rowFade * (0.45f + vol * 0.55f);
							const uint32_t stripCol = (lastShipGlow_.inDriveZone && distNorm < 0.35f)
								? theme.overdriveColor
								: theme.primaryColor;
							BlendPixelAdditive(fb, px, py,
											   static_cast<uint8_t>(static_cast<float>((stripCol >> 24) & 0xFFu) * fall),
											   static_cast<uint8_t>(static_cast<float>((stripCol >> 16) & 0xFFu) * fall),
											   static_cast<uint8_t>(static_cast<float>((stripCol >> 8) & 0xFFu) * fall));
						}
					}
				}

				// 9B. Multi-pass soft radial neon aura bloom around the ship
				const int auraR = static_cast<int>(std::lround(22.0f + lastShipGlow_.emissive01 * 22.0f + (lastShipGlow_.inDriveZone ? 10.0f : 0.0f)));
				const uint32_t glowBase = busOverheated
					? (overheatBlink ? 0xFF3824FFu : 0xFFAE38FFu)
					: (lastShipGlow_.inDriveZone
						? LerpColor(theme.glowColor, theme.overdriveColor, 0.45f)
						: theme.glowColor);
				const uint8_t gr = static_cast<uint8_t>((glowBase >> 24) & 0xFFu);
				const uint8_t gg = static_cast<uint8_t>((glowBase >> 16) & 0xFFu);
				const uint8_t gb = static_cast<uint8_t>((glowBase >> 8) & 0xFFu);
				const float auraGain = 0.26f + lastShipGlow_.emissive01 * 0.44f + (lastShipGlow_.inDriveZone ? 0.22f : 0.0f);
				const int minPxX = std::max(0, cx - auraR);
				const int maxPxX = std::min(fb.Width() - 1, cx + auraR);
				const int minPxY = std::max(0, cy - auraR);
				const int maxPxY = std::min(fb.Height() - 1, cy + auraR);
				const float invAuraR2 = 1.0f / static_cast<float>(std::max(1, auraR * auraR));
				for (int py = minPxY; py <= maxPxY; ++py) {
					const float dy = static_cast<float>(py - cy);
					for (int px = minPxX; px <= maxPxX; ++px) {
						const float dx = static_cast<float>(px - cx);
						const float d2 = (dx * dx + dy * dy) * invAuraR2;
						if (d2 >= 1.0f) continue;
						const float falloff = (1.0f - d2) * (1.0f - d2) * auraGain;
						BlendPixelAdditive(fb, px, py,
										   static_cast<uint8_t>(static_cast<float>(gr) * falloff),
										   static_cast<uint8_t>(static_cast<float>(gg) * falloff),
										   static_cast<uint8_t>(static_cast<float>(gb) * falloff));
					}
				}
			}

			// 9C. Crisp lit 3D Blinn-Phong ship hull (with dynamic 2D heading & banking) + glowing inner core
			const math::Mat4f shipRot = mul(
				math::RotateZ(shipHeadingAngle_),
				math::RotateY(flipAngle + shipBankRoll_ + shipTilt_));
			const math::Mat4f shipModel = mul(
				mul(math::Translate(math::Vec3f{ shipX_, shipY_, 0.0f }), shipRot),
				math::Scale(math::Vec3f{ shipScale, shipScale, shipScale }));

			const math::Vec3f hullRgb = UnpackRgb01(shipTintCol);
			const float ambBoost = 0.48f + lastShipGlow_.emissive01 * 0.45f;
			const Material shipMat{
				math::Vec3f{ hullRgb.x * ambBoost, hullRgb.y * ambBoost, hullRgb.z * ambBoost },
				math::Vec3f{ std::min(1.0f, hullRgb.x * 1.15f), std::min(1.0f, hullRgb.y * 1.15f), std::min(1.0f, hullRgb.z * 1.15f) },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				48.0f
			};
			const PointLight shipLight{
				math::Vec3f{ shipX_, shipY_ + 1.2f, 5.5f },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				math::Vec3f{ 0.72f, 0.72f, 0.78f }
			};
			vfx.DrawSolidMesh(fb, db, shipSolidMeshes_[shownBus], shipModel, shipMat, shipLight);

			const math::Vec3f coreRgb = UnpackRgb01(lastShipGlow_.inDriveZone ? theme.overdriveColor : 0xFFFFFFFFu);
			const Material coreMat{
				math::Vec3f{ coreRgb.x * 0.85f, coreRgb.y * 0.85f, coreRgb.z * 0.85f },
				coreRgb,
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				64.0f
			};
			const math::Mat4f coreModel = mul(
				mul(math::Translate(math::Vec3f{ shipX_, shipY_, 0.24f }),
					math::RotateY(flipAngle + elapsedSeconds * 2.6f)),
				math::Scale(math::Vec3f{ lastShipGlow_.coreScale * 0.72f, lastShipGlow_.coreScale * 0.72f, lastShipGlow_.coreScale * 0.72f }));
			vfx.DrawSolidMesh(fb, db, vfx.CoreOctahedronMesh(), coreModel, coreMat, shipLight);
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

	size_t DjStageGame::ActiveBonusOrbCountByKind(DjBonusOrbKind kind) const noexcept {
		size_t n = 0u;
		for (const auto& o : bonusOrbs_) {
			if (o.active && o.kind == kind) ++n;
		}
		return n;
	}

	size_t DjStageGame::ActiveBossAttackCount() const noexcept {
		size_t n = 0u;
		for (const auto& a : bossAttacks_) if (a.active) ++n;
		return n;
	}

	float DjStageGame::HighestActivePulseRingY() const noexcept {
		float maxY = -kArenaHalfH - 10.0f;
		for (const auto& r : pulseRings_) {
			if (r.active && r.y > maxY) {
				maxY = r.y;
			}
		}
		return maxY;
	}

} // namespace game
