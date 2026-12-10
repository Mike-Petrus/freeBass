#include "game/action_score_game.h"

#include "game/game_meshes.h"
#include "math/math_utils.h"
#include "math/transform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

namespace game {
	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		float DistSq(float x0, float y0, float x1, float y1) noexcept {
			const float dx = x1 - x0;
			const float dy = y1 - y0;
			return dx * dx + dy * dy;
		}

		math::Vec3f UnpackRgb01(uint32_t rgba) noexcept {
			return math::Vec3f{
				static_cast<float>((rgba >> 24) & 0xFFu) / 255.0f,
				static_cast<float>((rgba >> 16) & 0xFFu) / 255.0f,
				static_cast<float>((rgba >> 8) & 0xFFu) / 255.0f
			};
		}

		// Subtle dark radial contrast halo behind compact entities so they pop cleanly over encroaching wings.
		void DrawContrastHalo(Framebuffer& fb, int cx, int cy, int radiusPx, float strength = 0.58f) noexcept {
			if (radiusPx <= 1) {
				return;
			}
			const int w = fb.Width();
			const int h = fb.Height();
			const int minX = std::max(0, cx - radiusPx);
			const int maxX = std::min(w - 1, cx + radiusPx);
			const int minY = std::max(0, cy - radiusPx);
			const int maxY = std::min(h - 1, cy + radiusPx);
			const float invR = 1.0f / static_cast<float>(radiusPx);
			const uint32_t* data = fb.Data();

			for (int py = minY; py <= maxY; ++py) {
				const float dy = static_cast<float>(py - cy) * invR;
				const size_t rowBase = static_cast<size_t>(py) * static_cast<size_t>(w);
				for (int px = minX; px <= maxX; ++px) {
					const float dx = static_cast<float>(px - cx) * invR;
					const float d2 = dx * dx + dy * dy;
					if (d2 >= 1.0f) {
						continue;
					}
					const float atten = 1.0f - strength * (1.0f - d2);
					const uint32_t c = data[rowBase + static_cast<size_t>(px)];
					const uint32_t r = static_cast<uint32_t>(static_cast<float>((c >> 24) & 0xFFu) * atten);
					const uint32_t g = static_cast<uint32_t>(static_cast<float>((c >> 16) & 0xFFu) * atten);
					const uint32_t b = static_cast<uint32_t>(static_cast<float>((c >> 8) & 0xFFu) * atten);
					fb.DrawPixel(px, py, PackRgba(static_cast<uint8_t>(r),
												  static_cast<uint8_t>(g),
												  static_cast<uint8_t>(b),
												  255u));
				}
			}
		}

		uint32_t PickupColor(ActionPickupKind kind) noexcept {
			switch (kind) {
			case ActionPickupKind::SpreadUpgrade:      return 0x24F0FFFFu;
			case ActionPickupKind::SwapToWave:         return 0xFF42D8FFu;
			case ActionPickupKind::SwapToMachineGun:   return 0xFFE048FFu;
			case ActionPickupKind::BassMissileUpgrade: return 0x39FF6AFFu;
			case ActionPickupKind::ShieldCell:
			default:                                   return 0x78FFB8FFu;
			}
		}

	} // namespace

	ActionScoreGame::ActionScoreGame(audio::DjAudioEngine& audioEngine)
		: audio_(audioEngine) {
		BuildMeshes();
	}

	void ActionScoreGame::BuildMeshes() {
		playerCraftMesh_ = CreatePlayerCraftMesh();
		scoutMesh_ = CreateDeltaPrismShipMesh();
		raiderMesh_ = CreatePlayerCraftMesh();
		miniBossMesh_ = CreateResonatorShipMesh();
		mineMesh_ = CreateOctahedronMesh();
	}

	float ActionScoreGame::NextRand01() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = (x == 0u) ? 0x8F4C2A91u : x;
		return static_cast<float>(rngState_ & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	void ActionScoreGame::SetBanner(const char* text, uint32_t color, float duration) noexcept {
		if (text == nullptr) {
			bannerText_[0] = '\0';
			bannerTimer_ = 0.0f;
			return;
		}
		std::snprintf(bannerText_.data(), bannerText_.size(), "%s", text);
		bannerColor_ = color;
		bannerTimer_ = duration;
	}

	void ActionScoreGame::ClearHazards() noexcept {
		for (auto& e : enemies_) { e.active = false; }
		for (auto& m : mines_) { m.active = false; }
		for (auto& b : enemyBolts_) { b.active = false; }
	}

	void ActionScoreGame::Reset(VfxRenderer& vfx) {
		for (auto& p : projectiles_) { p.active = false; }
		for (auto& m : missiles_) { m.active = false; }
		for (auto& p : pickups_) { p.active = false; }
		for (auto& a : afterimages_) { a.active = false; }
		ClearHazards();

		shipX_ = 0.0f;
		shipY_ = -5.6f;
		shipVx_ = 0.0f;
		shipVy_ = 0.0f;
		shipTilt_ = 0.0f;

		gameOver_ = false;
		shields_ = kActionMaxShields;
		score_ = 0;
		nearMissCount_ = 0u;
		nearMissStreak_ = 0u;
		grazeFlashTimer_ = 0.0f;

		primaryWeapon_ = PrimaryWeaponType::MachineGun;
		spreadTier_ = SpreadTier::X1;
		missileLevel_ = 0u;
		autoFireEnabled_ = false;
		fireCooldown_ = 0.0f;
		missileBeatCounter_ = 0.0f;
		prevBeatPhase_ = 0.0f;
		prevSixteenthPhase_ = 0.0f;

		barrelRollTimer_ = 0.0f;
		barrelRollDir_ = 1.0f;
		barrelRollInvulnTimer_ = 0.0f;
		barrelRollCooldown_ = 0.0f;
		rollRechargeFlash_ = 0.0f;
		afterimageAccum_ = 0.0f;

		hitInvulnTimer_ = 0.0f;
		shakeTimer_ = 0.0f;
		shakeIntensity_ = 0.0f;

		phase_ = ActionEncounterPhase::OpeningScoutDuel;
		phaseTimer_ = 0.0f;
		waveSpawnTimer_ = 0.25f;
		waveStep_ = 0;
		encounterCycle_ = 0;
		forkCounter_ = 0u;
		nextForkGroupId_ = 1u;
		forkTimer_ = 11.0f;
		audioSyncTimer_ = 0.0f;

		vfx.Camera().SetShake(0.0f, 0.0f);
		vfx.Particles().Clear();
		vfx.SetOrganicWingMode(true);
		vfx.SetWingEncroachmentImmediate(0.12f);
		vfx.SetWingCorridorLumCapTarget(0.34f);
		vfx.SetPalette(PaletteId::CyberNeon);

		audio_.SetAutoMixEnabled(true);
		const AutoMixTargets mix = ComputeAutoMixTargets(primaryWeapon_, spreadTier_, missileLevel_, 0.20f);
		audio_.SetAutoMixTargets(mix.bus0, mix.bus1, mix.bus2, mix.bus3, mix.masterEnergy01);

		SetBanner("ENGAGE: SCOUT DUEL", 0x24F0FFFFu, 2.2f);
	}

	void ActionScoreGame::SyncAudioMix(const audio::DjTelemetry& telemetry) noexcept {
		(void)telemetry;
		float combatIntensity = 0.22f;
		switch (phase_) {
		case ActionEncounterPhase::OpeningScoutDuel:     combatIntensity = 0.24f; break;
		case ActionEncounterPhase::SwarmAndFlankRaiders: combatIntensity = 0.56f; break;
		case ActionEncounterPhase::MinefieldClusters:    combatIntensity = 0.68f; break;
		case ActionEncounterPhase::RivalMiniBoss:        combatIntensity = 0.94f; break;
		case ActionEncounterPhase::Breather:             combatIntensity = 0.34f; break;
		}
		const AutoMixTargets mix = ComputeAutoMixTargets(primaryWeapon_, spreadTier_, missileLevel_, combatIntensity);
		audio_.SetAutoMixTargets(mix.bus0, mix.bus1, mix.bus2, mix.bus3, mix.masterEnergy01);
	}

	void ActionScoreGame::SpawnMineForTest(float x, float y) noexcept {
		SpawnMine(x, y, 0.0f, 0.0f);
	}

	void ActionScoreGame::SpawnEnemyBoltForTest(float x, float y, float vx, float vy) noexcept {
		SpawnEnemyBolt(x, y, vx, vy, 0xFF4268FFu);
	}

	void ActionScoreGame::SpawnPickupForkForTest(ActionPickupKind leftKind, ActionPickupKind rightKind, float y) noexcept {
		SpawnPickupFork(leftKind, rightKind, y);
	}

	const ActionEnemy* ActionScoreGame::ActiveBoss() const noexcept {
		for (const ActionEnemy& e : enemies_) {
			if (e.active && e.kind == ActionEnemyKind::RivalMiniBoss) {
				return &e;
			}
		}
		return nullptr;
	}

	size_t ActionScoreGame::ActiveProjectileCount() const noexcept {
		size_t n = 0u;
		for (const auto& p : projectiles_) { if (p.active) ++n; }
		return n;
	}

	size_t ActionScoreGame::ActiveMissileCount() const noexcept {
		size_t n = 0u;
		for (const auto& m : missiles_) { if (m.active) ++n; }
		return n;
	}

	size_t ActionScoreGame::ActiveEnemyCount() const noexcept {
		size_t n = 0u;
		for (const auto& e : enemies_) { if (e.active) ++n; }
		return n;
	}

	size_t ActionScoreGame::ActiveMineCount() const noexcept {
		size_t n = 0u;
		for (const auto& m : mines_) { if (m.active) ++n; }
		return n;
	}

	size_t ActionScoreGame::ActiveEnemyBoltCount() const noexcept {
		size_t n = 0u;
		for (const auto& b : enemyBolts_) { if (b.active) ++n; }
		return n;
	}

	size_t ActionScoreGame::ActivePickupCount() const noexcept {
		size_t n = 0u;
		for (const auto& p : pickups_) { if (p.active) ++n; }
		return n;
	}

	void ActionScoreGame::Update(float dt,
								 const InputState& input,
								 const audio::DjTelemetry& telemetry,
								 VfxRenderer& vfx) noexcept {
		const float clampedDt = std::clamp(dt, 0.0001f, 0.05f);

		if (bannerTimer_ > 0.0f) {
			bannerTimer_ = std::max(0.0f, bannerTimer_ - clampedDt);
		}
		if (grazeFlashTimer_ > 0.0f) {
			grazeFlashTimer_ = std::max(0.0f, grazeFlashTimer_ - clampedDt);
		}
		if (rollRechargeFlash_ > 0.0f) {
			rollRechargeFlash_ = std::max(0.0f, rollRechargeFlash_ - clampedDt);
		}
		if (hitInvulnTimer_ > 0.0f) {
			hitInvulnTimer_ = std::max(0.0f, hitInvulnTimer_ - clampedDt);
		}

		if (shakeTimer_ > 0.0f) {
			shakeTimer_ = std::max(0.0f, shakeTimer_ - clampedDt);
			const float mag = shakeIntensity_ * (shakeTimer_ / 0.30f);
			vfx.Camera().SetShake((NextRand01() - 0.5f) * 2.0f * mag,
								  (NextRand01() - 0.5f) * 2.0f * mag);
		} else {
			vfx.Camera().SetShake(0.0f, 0.0f);
		}

		// Update barrel-roll phosphor afterimage ribbon
		for (BarrelRollAfterimage& img : afterimages_) {
			if (!img.active) {
				continue;
			}
			img.age += clampedDt;
			if (img.age >= img.lifetime) {
				img.active = false;
			}
		}

		if (gameOver_) {
			return;
		}

		UpdatePlayer(clampedDt, input, telemetry, vfx);
		UpdateProjectilesAndMissiles(clampedDt, vfx);
		UpdateEncounters(clampedDt, telemetry, vfx);
		UpdateEnemiesMinesBoltsPickups(clampedDt, telemetry, vfx);

		audioSyncTimer_ += clampedDt;
		if (audioSyncTimer_ >= 0.40f) {
			audioSyncTimer_ = 0.0f;
			SyncAudioMix(telemetry);
		}

		prevBeatPhase_ = telemetry.beatPhase;
		prevSixteenthPhase_ = telemetry.sixteenthPhase;
	}

	void ActionScoreGame::UpdatePlayer(float dt,
									   const InputState& input,
									   const audio::DjTelemetry& telemetry,
									   VfxRenderer& vfx) noexcept {
		if (input.autoFireTogglePressed) {
			autoFireEnabled_ = !autoFireEnabled_;
			SetBanner(autoFireEnabled_ ? "AUTO-FIRE ON" : "AUTO-FIRE OFF", 0x70E8FFFFu, 1.0f);
		}

		const float prevCooldown = barrelRollCooldown_;
		if (barrelRollCooldown_ > 0.0f) {
			barrelRollCooldown_ = std::max(0.0f, barrelRollCooldown_ - dt);
			if (prevCooldown > 0.0f && barrelRollCooldown_ <= 0.0f) {
				rollRechargeFlash_ = 0.38f;
			}
		}
		if (barrelRollInvulnTimer_ > 0.0f) {
			barrelRollInvulnTimer_ = std::max(0.0f, barrelRollInvulnTimer_ - dt);
		}
		if (barrelRollTimer_ > 0.0f) {
			barrelRollTimer_ = std::max(0.0f, barrelRollTimer_ - dt);
			afterimageAccum_ += dt;
			if (afterimageAccum_ >= 0.036f) {
				afterimageAccum_ = 0.0f;
				for (BarrelRollAfterimage& img : afterimages_) {
					if (!img.active) {
						const float progress = 1.0f - (barrelRollTimer_ / kBarrelRollDuration);
						img.x = shipX_;
						img.y = shipY_;
						img.rollAngle = barrelRollDir_ * progress * kTwoPi;
						img.age = 0.0f;
						img.lifetime = 0.22f;
						img.active = true;
						break;
					}
				}
			}
		}

		// Trigger Barrel-Roll Evade
		if (input.arcadeBarrelRollPressed && barrelRollCooldown_ <= 0.0f && barrelRollTimer_ <= 0.0f) {
			barrelRollTimer_ = kBarrelRollDuration;
			barrelRollInvulnTimer_ = kBarrelRollInvulnDuration;
			barrelRollCooldown_ = kBarrelRollCooldown;
			afterimageAccum_ = 0.04f;

			float bx = input.arcadeMoveX;
			float by = input.arcadeMoveY;
			const float lenSq = bx * bx + by * by;
			if (lenSq < 0.04f) {
				bx = (shipVx_ >= 0.0f) ? 1.0f : -1.0f;
				by = 0.0f;
			} else {
				const float inv = 1.0f / std::sqrt(lenSq);
				bx *= inv;
				by *= inv;
			}
			barrelRollDir_ = (bx >= 0.0f) ? 1.0f : -1.0f;
			shipVx_ = bx * kBarrelRollBurstSpeed;
			shipVy_ = by * kBarrelRollBurstSpeed;
			vfx.Particles().SpawnBurst(shipX_, shipY_, 12, 2.2f, 5.4f, 0.28f, 0x48F8FFFFu, 1u, 3.8f);
		}

		// Crisp 2D top-down velocity with minimal slide
		if (barrelRollTimer_ > 0.0f) {
			const float rollBlend = std::min(1.0f, dt * 6.0f);
			const float targetVx = input.arcadeMoveX * kActionPlayerSpeed;
			const float targetVy = input.arcadeMoveY * kActionPlayerSpeed;
			shipVx_ += (targetVx - shipVx_) * rollBlend;
			shipVy_ += (targetVy - shipVy_) * rollBlend;
		} else {
			const float targetVx = input.arcadeMoveX * kActionPlayerSpeed;
			const float targetVy = input.arcadeMoveY * kActionPlayerSpeed;
			const float dvx = targetVx - shipVx_;
			const float dvy = targetVy - shipVy_;
			const float dvLenSq = dvx * dvx + dvy * dvy;
			const float maxStep = kActionPlayerAccel * dt;
			if (dvLenSq <= maxStep * maxStep) {
				shipVx_ = targetVx;
				shipVy_ = targetVy;
			} else {
				const float inv = maxStep / std::sqrt(dvLenSq);
				shipVx_ += dvx * inv;
				shipVy_ += dvy * inv;
			}
		}

		shipX_ = std::clamp(shipX_ + shipVx_ * dt, kActionPlayMinX, kActionPlayMaxX);
		shipY_ = std::clamp(shipY_ + shipVy_ * dt, kActionPlayMinY, kActionPlayMaxY);

		const float targetTilt = std::clamp(-shipVx_ / kActionPlayerSpeed, -1.0f, 1.0f) * 0.34f;
		shipTilt_ += (targetTilt - shipTilt_) * std::min(1.0f, dt * 14.0f);

		// Feed WingVisualizer ship position in normalized screen coordinates for ripples & wakes
		math::Vec3f shipScr{};
		if (vfx.Camera().WorldToScreen(math::Vec3f{ shipX_, shipY_, 0.0f }, shipScr)) {
			const float nx = std::clamp(shipScr.x / static_cast<float>(std::max(1, vfx.Camera().ScreenWidth())), 0.0f, 1.0f);
			const float ny = std::clamp(shipScr.y / static_cast<float>(std::max(1, vfx.Camera().ScreenHeight())), 0.0f, 1.0f);
			vfx.SetVisualizerShipInteraction(true, nx, ny, shipVx_ * 0.04f, -shipVy_ * 0.04f, 0.85f);
		}

		// Primary Shmup Fire (never blocked off-beat; responsive cadence scaled by BPM)
		const double bpm = (telemetry.bpm >= 40.0) ? telemetry.bpm : 132.0;
		const float sixteenthSec = static_cast<float>(60.0 / (bpm * 4.0));
		fireCooldown_ = std::max(0.0f, fireCooldown_ - dt);
		const bool firing = input.arcadeFireHeld || autoFireEnabled_;
		if (firing && fireCooldown_ <= 0.0f) {
			FirePrimarySpread();
			fireCooldown_ = (primaryWeapon_ == PrimaryWeaponType::MachineGun)
				? sixteenthSec
				: (sixteenthSec * 1.45f);
		}

		// Beat-synced Secondary Bass Missiles
		if (missileLevel_ > 0u) {
			const bool beatWrapped = (telemetry.beatPhase < prevBeatPhase_);
			if (beatWrapped) {
				missileBeatCounter_ += 1.0f;
			} else {
				missileBeatCounter_ += dt * static_cast<float>(bpm / 60.0);
			}
			const float launchBeats = (missileLevel_ >= 2u) ? 1.0f : 2.0f;
			if (missileBeatCounter_ >= launchBeats) {
				missileBeatCounter_ -= launchBeats;
				FireBassMissiles();
			}
		}
	}

	void ActionScoreGame::FirePrimarySpread() noexcept {
		const int shotCount = SpreadShotCount(spreadTier_);
		const float halfIdx = 0.5f * static_cast<float>(shotCount - 1);
		const bool isWave = (primaryWeapon_ == PrimaryWeaponType::WaveEmitter);
		const float fanStepRad = isWave ? 0.115f : 0.088f;
		const float speed = isWave ? 17.5f : 22.0f;
		const float damage = isWave ? 1.25f : 0.95f;
		const uint32_t col = isWave ? 0xFF42E0FFu : 0x24F8FFFFu;

		for (int i = 0; i < shotCount; ++i) {
			const float offset = static_cast<float>(i) - halfIdx;
			const float angle = offset * fanStepRad;
			const float vx = std::sin(angle) * speed;
			const float vy = std::cos(angle) * speed;

			for (ActionProjectile& p : projectiles_) {
				if (!p.active) {
					p.x = shipX_ + offset * 0.06f;
					p.y = shipY_ + 0.30f;
					p.baseX = p.x;
					p.vx = vx;
					p.vy = vy;
					p.age = 0.0f;
					p.damage = damage;
					p.radius = isWave ? 0.14f : 0.10f;
					p.waveAmp = isWave ? 0.34f : 0.0f;
					p.waveFreq = isWave ? 15.0f : 0.0f;
					p.wavePhase = (static_cast<int>(i) & 1) ? kPi : 0.0f;
					p.color = col;
					p.isWave = isWave;
					p.active = true;
					break;
				}
			}
		}
	}

	void ActionScoreGame::FireBassMissiles() noexcept {
		const int pairCount = (missileLevel_ >= 2u) ? 2 : 1;
		for (int pair = 0; pair < pairCount; ++pair) {
			const float sideOffset = 0.24f + static_cast<float>(pair) * 0.16f;
			const float outSpeed = 2.6f + static_cast<float>(pair) * 1.4f;
			for (float sign : { -1.0f, 1.0f }) {
				for (ActionMissile& m : missiles_) {
					if (!m.active) {
						m.x = shipX_ + sign * sideOffset;
						m.y = shipY_ + 0.08f;
						m.vx = sign * outSpeed;
						m.vy = 7.2f;
						m.age = 0.0f;
						m.damage = 2.8f;
						m.turnRate = 8.2f;
						m.active = true;
						break;
					}
				}
			}
		}
	}

	void ActionScoreGame::UpdateProjectilesAndMissiles(float dt, VfxRenderer& vfx) noexcept {
		for (ActionProjectile& p : projectiles_) {
			if (!p.active) {
				continue;
			}
			p.age += dt;
			if (p.isWave) {
				p.baseX += p.vx * dt;
				p.x = p.baseX + std::sin(p.age * p.waveFreq + p.wavePhase) * p.waveAmp;
				p.y += p.vy * dt;
			} else {
				p.x += p.vx * dt;
				p.y += p.vy * dt;
			}

			if (p.y > kArenaHalfH + 0.8f || p.y < -kArenaHalfH - 0.8f ||
				std::abs(p.x) > kArenaHalfW + 0.6f) {
				p.active = false;
				continue;
			}

			// Hit enemies
			bool consumed = false;
			for (ActionEnemy& e : enemies_) {
				if (!e.active) {
					continue;
				}
				const float hitR = p.radius + e.radius;
				if (DistSq(p.x, p.y, e.x, e.y) <= hitR * hitR) {
					e.hp -= p.damage;
					e.hitFlash = 0.22f;
					p.active = false;
					consumed = true;
					vfx.Particles().SpawnBurst(p.x, p.y, 4, 1.5f, 4.0f, 0.18f, p.color, 1u, 4.0f);
					break;
				}
			}
			if (consumed) {
				continue;
			}

			// Player shots can also detonate mines cleanly
			for (ActionMine& mine : mines_) {
				if (!mine.active) {
					continue;
				}
				const float hitR = p.radius + mine.radius;
				if (DistSq(p.x, p.y, mine.x, mine.y) <= hitR * hitR) {
					mine.hp -= p.damage;
					mine.hitFlash = 0.18f;
					p.active = false;
					if (mine.hp <= 0.0f) {
						mine.active = false;
						score_ += 80;
						vfx.Particles().SpawnBurst(mine.x, mine.y, 10, 2.0f, 5.2f, 0.28f, 0xFFAE38FFu, 2u, 3.6f);
					}
					break;
				}
			}
		}

		// Homing Bass Missiles
		for (ActionMissile& m : missiles_) {
			if (!m.active) {
				continue;
			}
			m.age += dt;
			if (m.age >= 3.2f || m.y > kArenaHalfH + 1.0f || std::abs(m.x) > kArenaHalfW + 1.2f) {
				m.active = false;
				continue;
			}

			// Acquire nearest active enemy
			const ActionEnemy* target = nullptr;
			float bestDistSq = 1e9f;
			for (const ActionEnemy& e : enemies_) {
				if (!e.active) {
					continue;
				}
				const float d2 = DistSq(m.x, m.y, e.x, e.y);
				if (d2 < bestDistSq) {
					bestDistSq = d2;
					target = &e;
				}
			}

			if (target != nullptr) {
				const float dx = target->x - m.x;
				const float dy = target->y - m.y;
				const float len = std::sqrt(dx * dx + dy * dy);
				if (len > 1e-4f) {
					const float speed = 13.5f;
					const float desVx = (dx / len) * speed;
					const float desVy = (dy / len) * speed;
					const float steer = std::min(1.0f, m.turnRate * dt);
					m.vx += (desVx - m.vx) * steer;
					m.vy += (desVy - m.vy) * steer;
				}
			}

			m.x += m.vx * dt;
			m.y += m.vy * dt;

			for (ActionEnemy& e : enemies_) {
				if (!e.active) {
					continue;
				}
				const float hitR = e.radius + 0.22f;
				if (DistSq(m.x, m.y, e.x, e.y) <= hitR * hitR) {
					e.hp -= m.damage;
					e.hitFlash = 0.26f;
					m.active = false;
					vfx.Particles().SpawnBurst(m.x, m.y, 12, 2.2f, 5.8f, 0.28f, 0x39FF6AFFu, 2u, 3.4f);
					break;
				}
			}
		}
	}

	void ActionScoreGame::UpdateEncounters(float dt,
										   const audio::DjTelemetry& telemetry,
										   VfxRenderer& vfx) noexcept {
		(void)telemetry;
		phaseTimer_ += dt;
		waveSpawnTimer_ -= dt;
		forkTimer_ -= dt;

		// Periodic Left vs. Right spatial choice fork (~12s cadence)
		if (forkTimer_ <= 0.0f && phase_ != ActionEncounterPhase::RivalMiniBoss) {
			forkTimer_ = 12.0f;
			if (ActivePickupCount() == 0u) {
				SpawnNextChoiceFork(kArenaHalfH + 0.45f);
			}
		}

		const float hpScale = 1.0f + 0.35f * static_cast<float>(encounterCycle_);

		switch (phase_) {
		case ActionEncounterPhase::OpeningScoutDuel:
			vfx.SetWingEncroachmentTarget(0.12f);
			vfx.SetWingCorridorLumCapTarget(0.34f);
			if (waveSpawnTimer_ <= 0.0f && waveStep_ < 3) {
				const float xOff = (waveStep_ == 0) ? 0.0f : ((waveStep_ == 1) ? -2.2f : 2.2f);
				SpawnEnemy(ActionEnemyKind::ScoutDuelist, xOff, kArenaHalfH + 0.5f, 0.0f, -1.6f, 6.0f * hpScale, 200);
				if (waveStep_ == 2) {
					SpawnEnemy(ActionEnemyKind::ScoutDuelist, -2.2f, kArenaHalfH + 0.9f, 0.0f, -1.6f, 6.0f * hpScale, 200);
				}
				++waveStep_;
				waveSpawnTimer_ = 2.6f;
			}
			if (phaseTimer_ >= 8.5f || (waveStep_ >= 3 && ActiveEnemyCount() == 0u && phaseTimer_ >= 4.0f)) {
				phase_ = ActionEncounterPhase::SwarmAndFlankRaiders;
				phaseTimer_ = 0.0f;
				waveSpawnTimer_ = 0.4f;
				waveStep_ = 0;
				SetBanner("SWARM & FLANK RAIDERS", 0xFF54D8FFu, 2.0f);
			}
			break;

		case ActionEncounterPhase::SwarmAndFlankRaiders:
			vfx.SetWingEncroachmentTarget(0.38f);
			vfx.SetWingCorridorLumCapTarget(0.34f);
			if (waveSpawnTimer_ <= 0.0f && waveStep_ < 4) {
				if ((waveStep_ & 1) == 0) {
					// Compact V-wing formation
					const float centerX = (waveStep_ == 0) ? -1.4f : 1.4f;
					for (int k = -2; k <= 2; ++k) {
						const float fk = static_cast<float>(k);
						SpawnEnemy(ActionEnemyKind::SwarmDrone,
								   centerX + fk * 0.85f,
								   kArenaHalfH + 0.5f + std::abs(fk) * 0.45f,
								   0.0f,
								   -2.45f,
								   2.5f * hpScale,
								   100);
					}
				} else {
					// Curving flank raiders
					SpawnEnemy(ActionEnemyKind::FlankRaider, -3.8f, kArenaHalfH + 0.5f, 1.3f, -2.2f, 4.5f * hpScale, 160);
					SpawnEnemy(ActionEnemyKind::FlankRaider,  3.8f, kArenaHalfH + 0.5f, -1.3f, -2.2f, 4.5f * hpScale, 160);
				}
				++waveStep_;
				waveSpawnTimer_ = 2.7f;
			}
			if (phaseTimer_ >= 11.5f || (waveStep_ >= 4 && ActiveEnemyCount() == 0u && phaseTimer_ >= 6.0f)) {
				phase_ = ActionEncounterPhase::MinefieldClusters;
				phaseTimer_ = 0.0f;
				waveSpawnTimer_ = 0.4f;
				waveStep_ = 0;
				SetBanner("MINEFIELD — BARREL ROLL FOR GRAZE!", 0xFFAE38FFu, 2.2f);
			}
			break;

		case ActionEncounterPhase::MinefieldClusters:
			vfx.SetWingEncroachmentTarget(0.54f);
			vfx.SetWingCorridorLumCapTarget(0.32f);
			if (waveSpawnTimer_ <= 0.0f && waveStep_ < 3) {
				const float dir = ((waveStep_ & 1) == 0) ? 1.0f : -1.0f;
				for (int i = 0; i < 6; ++i) {
					const float fi = static_cast<float>(i);
					const float mx = (-3.6f + fi * 1.44f) * dir;
					const float my = kArenaHalfH + 0.4f + fi * 0.55f;
					SpawnMine(mx, my, 0.0f, -2.35f);
				}
				if (waveStep_ == 1) {
					SpawnEnemy(ActionEnemyKind::ScoutDuelist, 0.0f, kArenaHalfH + 0.6f, 0.0f, -1.7f, 6.0f * hpScale, 200);
				}
				++waveStep_;
				waveSpawnTimer_ = 3.0f;
			}
			if (phaseTimer_ >= 10.5f) {
				phase_ = ActionEncounterPhase::RivalMiniBoss;
				phaseTimer_ = 0.0f;
				waveSpawnTimer_ = 0.6f;
				waveStep_ = 0;
				SpawnEnemy(ActionEnemyKind::RivalMiniBoss, 0.0f, kArenaHalfH + 0.8f, 0.0f, -2.1f, 68.0f * hpScale, 1500);
				vfx.SetPalette(PaletteId::MoltenObsidian);
				SetBanner("WARNING: RIVAL MINI-BOSS!", 0xFF3858FFu, 2.5f);
			}
			break;

		case ActionEncounterPhase::RivalMiniBoss:
			vfx.SetWingEncroachmentTarget(0.78f);
			vfx.SetWingCorridorLumCapTarget(0.30f);
			if (ActiveBoss() == nullptr && phaseTimer_ >= 0.8f) {
				phase_ = ActionEncounterPhase::Breather;
				phaseTimer_ = 0.0f;
				waveSpawnTimer_ = 0.0f;
				waveStep_ = 0;
				++encounterCycle_;
				SpawnNextChoiceFork(3.2f);
				vfx.SetWingEncroachmentTarget(0.14f);
				vfx.SetWingCorridorLumCapTarget(0.78f);
				vfx.TriggerNextNormalWingMode();
				vfx.TransitionToNextPalette();
				SetBanner("BOSS CLEARED — CHOOSE YOUR UPGRADE!", 0x39FF6AFFu, 2.5f);
			}
			break;

		case ActionEncounterPhase::Breather:
			vfx.SetWingEncroachmentTarget(0.14f);
			vfx.SetWingCorridorLumCapTarget(0.78f);
			if (phaseTimer_ >= 4.5f) {
				phase_ = ActionEncounterPhase::OpeningScoutDuel;
				phaseTimer_ = 0.0f;
				waveSpawnTimer_ = 0.35f;
				waveStep_ = 0;
				vfx.SetWingCorridorLumCapTarget(0.34f);
				SetBanner("NEXT WAVE INCOMING", 0x24F0FFFFu, 1.8f);
			}
			break;
		}
	}

	void ActionScoreGame::UpdateEnemiesMinesBoltsPickups(float dt,
														 const audio::DjTelemetry& telemetry,
														 VfxRenderer& vfx) noexcept {
		(void)telemetry;

		// 1. Enemies
		for (ActionEnemy& e : enemies_) {
			if (!e.active) {
				continue;
			}
			e.phase += dt * 2.2f;
			e.hitFlash = std::max(0.0f, e.hitFlash - dt * 2.5f);

			if (e.hp <= 0.0f) {
				e.active = false;
				score_ += e.scoreValue;
				const int burstCount = (e.kind == ActionEnemyKind::RivalMiniBoss) ? 42 : 16;
				const uint32_t col = (e.kind == ActionEnemyKind::RivalMiniBoss) ? 0xFF58A0FFu : 0x48F8FFFFu;
				vfx.Particles().SpawnBurst(e.x, e.y, burstCount, 2.5f, 7.5f, 0.42f, col, 2u, 3.0f);
				if (e.kind == ActionEnemyKind::RivalMiniBoss) {
					vfx.SpawnShockwave(e.x, e.y, 0xFFE058FFu);
					shakeTimer_ = 0.32f;
					shakeIntensity_ = 0.30f;
				}
				continue;
			}

			switch (e.kind) {
			case ActionEnemyKind::ScoutDuelist: {
				if (e.y > 4.2f) {
					e.y += e.vy * dt;
				} else {
					e.x += std::cos(e.phase * 0.9f) * 2.4f * dt;
					e.y -= 0.32f * dt;
				}
				e.x = std::clamp(e.x, -kArenaHalfW + 0.7f, kArenaHalfW - 0.7f);
				e.fireTimer -= dt;
				if (e.fireTimer <= 0.0f && e.y > -2.0f) {
					e.fireTimer = 1.35f;
					const float dx = shipX_ - e.x;
					const float dy = shipY_ - e.y;
					const float len = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
					SpawnEnemyBolt(e.x, e.y - 0.2f, (dx / len) * 5.6f, (dy / len) * 5.6f, 0xFF4C7AFFu);
				}
				break;
			}
			case ActionEnemyKind::SwarmDrone: {
				e.x += std::sin(e.phase * 1.4f) * 1.2f * dt;
				e.y += e.vy * dt;
				e.fireTimer -= dt;
				if (e.fireTimer <= 0.0f && e.y > 0.5f && e.y < 6.8f) {
					e.fireTimer = 2.1f;
					SpawnEnemyBolt(e.x, e.y - 0.15f, 0.0f, -5.2f, 0xFFAE38FFu);
				}
				break;
			}
			case ActionEnemyKind::FlankRaider: {
				e.vx += ((e.x > 0.0f) ? -1.4f : 1.4f) * dt;
				e.x += e.vx * dt;
				e.y += e.vy * dt;
				e.fireTimer -= dt;
				if (e.fireTimer <= 0.0f && e.y > -1.0f) {
					e.fireTimer = 1.20f;
					const float dx = shipX_ - e.x;
					const float dy = shipY_ - e.y;
					const float len = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
					SpawnEnemyBolt(e.x, e.y, (dx / len) * 6.0f, (dy / len) * 6.0f, 0xFF34C8FFu);
				}
				break;
			}
			case ActionEnemyKind::RivalMiniBoss: {
				if (e.y > 4.6f) {
					e.y += e.vy * dt;
				} else {
					e.x = std::sin(e.phase * 0.52f) * 3.9f;
					e.y = 4.6f + std::sin(e.phase * 1.1f) * 0.55f;
				}
				e.fireTimer -= dt;
				if (e.fireTimer <= 0.0f) {
					e.fireTimer = 0.85f;
					const int burstStep = static_cast<int>(e.phase * 2.0f) & 1;
					const int fanCount = (burstStep == 0) ? 5 : 4;
					const float halfFan = 0.5f * static_cast<float>(fanCount - 1);
					for (int k = 0; k < fanCount; ++k) {
						const float ang = (static_cast<float>(k) - halfFan) * 0.24f;
						SpawnEnemyBolt(e.x,
									   e.y - 0.4f,
									   std::sin(ang) * 5.8f,
									   -std::cos(ang) * 5.8f,
									   (burstStep == 0) ? 0xFF3858FFu : 0xFF4CD8FFu);
					}
				}
				break;
			}
			}

			if (e.y < -kArenaHalfH - 1.2f) {
				e.active = false;
				continue;
			}

			const float distSq = DistSq(shipX_, shipY_, e.x, e.y);
			const float hitR = kActionPlayerHitboxRadius + e.radius;
			const float grazeR = kActionPlayerGrazeRadius + e.radius;
			if (distSq <= hitR * hitR && barrelRollInvulnTimer_ <= 0.0f && hitInvulnTimer_ <= 0.0f) {
				ApplyPlayerHit(vfx);
			} else if (distSq <= grazeR * grazeR && !e.grazed && hitInvulnTimer_ <= 0.0f) {
				e.grazed = true;
				TriggerNearMiss(e.x, e.y, 0.90f, vfx);
			}
		}

		// 2. Proximity Mines
		for (ActionMine& mine : mines_) {
			if (!mine.active) {
				continue;
			}
			mine.pulsePhase += dt * 4.5f;
			mine.hitFlash = std::max(0.0f, mine.hitFlash - dt * 2.5f);
			mine.x += mine.vx * dt;
			mine.y += mine.vy * dt;
			if (mine.y < -kArenaHalfH - 1.0f) {
				mine.active = false;
				continue;
			}

			const float distSq = DistSq(shipX_, shipY_, mine.x, mine.y);
			const float hitR = kActionPlayerHitboxRadius + mine.radius;
			const float grazeR = kActionPlayerGrazeRadius + mine.radius;
			if (distSq <= hitR * hitR && barrelRollInvulnTimer_ <= 0.0f && hitInvulnTimer_ <= 0.0f) {
				mine.active = false;
				ApplyPlayerHit(vfx);
			} else if (distSq <= grazeR * grazeR && !mine.grazed && hitInvulnTimer_ <= 0.0f) {
				mine.grazed = true;
				TriggerNearMiss(mine.x, mine.y, 0.85f, vfx);
			}
		}

		// 3. Enemy Bolts
		for (ActionEnemyBolt& bolt : enemyBolts_) {
			if (!bolt.active) {
				continue;
			}
			bolt.x += bolt.vx * dt;
			bolt.y += bolt.vy * dt;
			if (bolt.y < -kArenaHalfH - 0.8f || bolt.y > kArenaHalfH + 0.8f ||
				std::abs(bolt.x) > kArenaHalfW + 0.6f) {
				bolt.active = false;
				continue;
			}

			const float distSq = DistSq(shipX_, shipY_, bolt.x, bolt.y);
			const float hitR = kActionPlayerHitboxRadius + bolt.radius;
			const float grazeR = kActionPlayerGrazeRadius + bolt.radius;
			if (distSq <= hitR * hitR && barrelRollInvulnTimer_ <= 0.0f && hitInvulnTimer_ <= 0.0f) {
				bolt.active = false;
				ApplyPlayerHit(vfx);
			} else if (distSq <= grazeR * grazeR && !bolt.grazed && hitInvulnTimer_ <= 0.0f) {
				bolt.grazed = true;
				TriggerNearMiss(bolt.x, bolt.y, 0.72f, vfx);
			}
		}

		// 4. Left/Right Fork Pickups
		for (ActionPickup& pk : pickups_) {
			if (!pk.active) {
				continue;
			}
			pk.rotAngle += dt * 2.8f;
			pk.y += pk.vy * dt;
			if (pk.y < -kArenaHalfH - 0.8f) {
				pk.active = false;
				continue;
			}

			const float grabR = kActionPlayerVisualHalfWidth + pk.radius + 0.14f;
			if (DistSq(shipX_, shipY_, pk.x, pk.y) <= grabR * grabR) {
				const uint32_t grp = pk.forkGroupId;
				const ActionPickupKind kind = pk.kind;
				const float px = pk.x;
				const float py = pk.y;
				pk.active = false;

				// Cleanly consume / dissolve the twin pickup on the opposite side of the fork
				if (grp != 0u) {
					for (ActionPickup& twin : pickups_) {
						if (twin.active && twin.forkGroupId == grp) {
							twin.active = false;
							vfx.Particles().SpawnBurst(twin.x, twin.y, 10, 1.2f, 3.2f, 0.25f, 0x607898FFu, 1u, 3.5f);
						}
					}
				}

				ApplyPickup(kind, px, py, vfx);
			}
		}
	}

	void ActionScoreGame::ApplyPickup(ActionPickupKind kind, float x, float y, VfxRenderer& vfx) noexcept {
		const uint32_t col = PickupColor(kind);
		vfx.Particles().SpawnBurst(x, y, 22, 2.2f, 6.2f, 0.36f, col, 2u, 3.2f);
		score_ += 250;

		switch (kind) {
		case ActionPickupKind::SpreadUpgrade:
			spreadTier_ = NextSpreadTier(spreadTier_);
			SetBanner(SpreadTierTag(spreadTier_), col, 1.8f);
			audio_.TriggerBonusPickup(3u);
			break;
		case ActionPickupKind::SwapToWave:
			primaryWeapon_ = PrimaryWeaponType::WaveEmitter;
			SetBanner("WAVE EMITTER EQUIPPED", col, 1.8f);
			audio_.TriggerBonusPickup(2u);
			break;
		case ActionPickupKind::SwapToMachineGun:
			primaryWeapon_ = PrimaryWeaponType::MachineGun;
			SetBanner("MACHINE GUN EQUIPPED", col, 1.8f);
			audio_.TriggerBonusPickup(2u);
			break;
		case ActionPickupKind::BassMissileUpgrade:
			if (missileLevel_ < kMaxMissileLevel) {
				++missileLevel_;
			}
			SetBanner((missileLevel_ >= 2u) ? "BASS MISSILES LV2" : "BASS MISSILES LV1", col, 1.8f);
			audio_.TriggerBonusPickup(3u);
			break;
		case ActionPickupKind::ShieldCell:
			shields_ = std::min(kActionMaxShields, shields_ + 1);
			SetBanner("SHIELD RESTORED +1", col, 1.8f);
			audio_.TriggerBonusPickup(2u);
			break;
		}

		SyncAudioMix(audio_.ReadTelemetry());
	}

	void ActionScoreGame::TriggerNearMiss(float hazardX, float hazardY, float intensity01, VfxRenderer& vfx) noexcept {
		++nearMissCount_;
		++nearMissStreak_;
		score_ += 150;
		grazeFlashTimer_ = 0.26f;

		audio_.TriggerNearMissFilterDip(intensity01);

		const float midX = 0.5f * (shipX_ + hazardX);
		const float midY = 0.5f * (shipY_ + hazardY);
		vfx.Particles().SpawnBurst(midX, midY, 10, 2.0f, 5.2f, 0.24f, 0x48F8FFFFu, 1u, 3.8f);

		math::Vec3f shipScr{};
		if (vfx.Camera().WorldToScreen(math::Vec3f{ shipX_, shipY_, 0.0f }, shipScr)) {
			const float nx = std::clamp(shipScr.x / static_cast<float>(std::max(1, vfx.Camera().ScreenWidth())), 0.0f, 1.0f);
			const float ny = std::clamp(shipScr.y / static_cast<float>(std::max(1, vfx.Camera().ScreenHeight())), 0.0f, 1.0f);
			vfx.TriggerVisualizerRipple(nx, ny, std::clamp(intensity01 * 1.05f, 0.5f, 1.25f), 0x48F8FFFFu);
		}
	}

	void ActionScoreGame::ApplyPlayerHit(VfxRenderer& vfx) noexcept {
		shields_ = std::max(0, shields_ - 1);
		nearMissStreak_ = 0u;
		hitInvulnTimer_ = kActionHitInvulnDuration;
		shakeTimer_ = 0.30f;
		shakeIntensity_ = 0.32f;
		vfx.Particles().SpawnBurst(shipX_, shipY_, 26, 2.8f, 7.6f, 0.38f, 0xFF3858FFu, 2u, 3.2f);
		vfx.SpawnShockwave(shipX_, shipY_, 0xFF3858FFu);

		if (shields_ <= 0) {
			gameOver_ = true;
			SetBanner("SHIELDS DEPLETED — PRESS R TO RETRY", 0xFF3858FFu, 10.0f);
		} else {
			SetBanner("SHIELD HIT!", 0xFF5868FFu, 1.2f);
		}
	}

	void ActionScoreGame::SpawnEnemy(ActionEnemyKind kind,
									 float x,
									 float y,
									 float vx,
									 float vy,
									 float hp,
									 int64_t scoreVal) noexcept {
		for (ActionEnemy& e : enemies_) {
			if (!e.active) {
				e.kind = kind;
				e.x = x;
				e.y = y;
				e.vx = vx;
				e.vy = vy;
				e.hp = hp;
				e.maxHp = hp;
				e.radius = (kind == ActionEnemyKind::RivalMiniBoss) ? 0.64f
						 : ((kind == ActionEnemyKind::SwarmDrone) ? 0.22f : 0.28f);
				e.phase = NextRand01() * kTwoPi;
				e.fireTimer = 0.65f + NextRand01() * 0.55f;
				e.hitFlash = 0.0f;
				e.scoreValue = scoreVal;
				e.grazed = false;
				e.active = true;
				return;
			}
		}
	}

	void ActionScoreGame::SpawnEnemyBolt(float x, float y, float vx, float vy, uint32_t color) noexcept {
		for (ActionEnemyBolt& b : enemyBolts_) {
			if (!b.active) {
				b.x = x;
				b.y = y;
				b.vx = vx;
				b.vy = vy;
				b.radius = kActionEnemyBulletRadius;
				b.color = color;
				b.grazed = false;
				b.active = true;
				return;
			}
		}
	}

	void ActionScoreGame::SpawnMine(float x, float y, float vx, float vy) noexcept {
		for (ActionMine& m : mines_) {
			if (!m.active) {
				m.x = x;
				m.y = y;
				m.vx = vx;
				m.vy = vy;
				m.radius = kActionMineRadius;
				m.pulsePhase = NextRand01() * kTwoPi;
				m.hp = 2.0f;
				m.hitFlash = 0.0f;
				m.grazed = false;
				m.active = true;
				return;
			}
		}
	}

	void ActionScoreGame::SpawnPickupFork(ActionPickupKind leftKind, ActionPickupKind rightKind, float y) noexcept {
		const uint32_t groupId = nextForkGroupId_++;
		const std::array<std::pair<float, ActionPickupKind>, 2> specs = { {
			{ -2.85f, leftKind },
			{  2.85f, rightKind }
		} };

		for (const auto& spec : specs) {
			for (ActionPickup& pk : pickups_) {
				if (!pk.active) {
					pk.kind = spec.second;
					pk.x = spec.first;
					pk.y = y;
					pk.vy = -1.55f;
					pk.radius = kActionPickupRadius;
					pk.rotAngle = 0.0f;
					pk.forkGroupId = groupId;
					pk.active = true;
					break;
				}
			}
		}
	}

	void ActionScoreGame::SpawnNextChoiceFork(float y) noexcept {
		const uint32_t idx = forkCounter_++;
		const ActionPickupKind altWeapon = (primaryWeapon_ == PrimaryWeaponType::MachineGun)
			? ActionPickupKind::SwapToWave
			: ActionPickupKind::SwapToMachineGun;

		if ((idx % 3u) == 0u) {
			SpawnPickupFork(ActionPickupKind::SpreadUpgrade, altWeapon, y);
		} else if ((idx % 3u) == 1u) {
			const ActionPickupKind rightKind = (shields_ < kActionMaxShields)
				? ActionPickupKind::ShieldCell
				: ActionPickupKind::SpreadUpgrade;
			SpawnPickupFork(ActionPickupKind::BassMissileUpgrade, rightKind, y);
		} else {
			SpawnPickupFork(ActionPickupKind::SpreadUpgrade, ActionPickupKind::BassMissileUpgrade, y);
		}
	}

	void ActionScoreGame::Render(Framebuffer& fb,
								 Depthbuffer& db,
								 VfxRenderer& vfx,
								 const audio::DjTelemetry& telemetry,
								 float elapsedSeconds) const noexcept {
		const PointLight keyLight{
			math::Vec3f{ 1.5f, 3.0f, 10.0f },
			math::Vec3f{ 1.0f, 0.98f, 0.96f },
			math::Vec3f{ 0.34f, 0.36f, 0.42f }
		};

		// 1. Render Left/Right Pickup Forks (connected by faint dashed tether + crisp micro-tags)
		{
			const ActionPickup* forkA = nullptr;
			const ActionPickup* forkB = nullptr;
			for (const ActionPickup& pk : pickups_) {
				if (!pk.active) continue;
				if (forkA == nullptr) forkA = &pk;
				else if (forkB == nullptr && pk.forkGroupId == forkA->forkGroupId) forkB = &pk;
			}
			if (forkA != nullptr && forkB != nullptr) {
				math::Vec3f scrA{}, scrB{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ forkA->x, forkA->y, 0.0f }, scrA) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ forkB->x, forkB->y, 0.0f }, scrB)) {
					for (int seg = 0; seg < 10; seg += 2) {
						const float t0 = static_cast<float>(seg) / 10.0f;
						const float t1 = static_cast<float>(seg + 1) / 10.0f;
						DrawLineClipped(fb,
										scrA.x + (scrB.x - scrA.x) * t0,
										scrA.y + (scrB.y - scrA.y) * t0,
										scrA.x + (scrB.x - scrA.x) * t1,
										scrA.y + (scrB.y - scrA.y) * t1,
										0x7898B880u,
										true);
					}
				}
			}

			for (const ActionPickup& pk : pickups_) {
				if (!pk.active) continue;
				const uint32_t col = PickupColor(pk.kind);
				math::Vec3f scr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ pk.x, pk.y, 0.0f }, scr)) {
					DrawContrastHalo(fb, static_cast<int>(std::lround(scr.x)), static_cast<int>(std::lround(scr.y)), 18, 0.65f);
					DrawCircle2D(fb, scr.x, scr.y, 15.0f, 16, ScaleColor(col, 0.72f), true);
				}

				const math::Vec3f rgb = UnpackRgb01(col);
				const Material pkMat{
					math::Vec3f{ rgb.x * 0.35f, rgb.y * 0.35f, rgb.z * 0.35f },
					math::Vec3f{ rgb.x * 0.92f, rgb.y * 0.92f, rgb.z * 0.92f },
					math::Vec3f{ 1.0f, 1.0f, 1.0f },
					32.0f
				};
				const math::Mat4f model = mul(
					mul(math::Translate(math::Vec3f{ pk.x, pk.y, 0.0f }),
						mul(math::RotateY(pk.rotAngle), math::RotateX(0.45f))),
					math::Scale(math::Vec3f{ 0.24f, 0.28f, 0.24f }));
				vfx.DrawSolidMesh(fb, db, mineMesh_, model, pkMat, keyLight);

				if (scr.x > 0.0f && scr.y > 0.0f) {
					const char* tag = PickupMicroTag(pk.kind, spreadTier_);
					const int tw = MeasurePixelTextWidth(tag, 1);
					const int tx = static_cast<int>(std::lround(scr.x)) - tw / 2;
					const int ty = static_cast<int>(std::lround(scr.y)) + 17;
					FillRect2D(fb, tx - 3, ty - 2, tw + 6, 11, 0x060A12E0u);
					DrawRectOutline2D(fb, tx - 3, ty - 2, tw + 6, 11, col);
					DrawPixelText(fb, tx, ty, tag, 1, 0xFFFFFFFFu, false);
				}
			}
		}

		// 2. Render Proximity Mines (compact pulsing 3D octahedron + dark halo + incandescent core)
		for (const ActionMine& mine : mines_) {
			if (!mine.active) continue;
			math::Vec3f scr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ mine.x, mine.y, 0.0f }, scr)) {
				DrawContrastHalo(fb, static_cast<int>(std::lround(scr.x)), static_cast<int>(std::lround(scr.y)), 14, 0.62f);
			}
			const float pulse = 0.5f + 0.5f * std::sin(mine.pulsePhase);
			const uint32_t col = (mine.hitFlash > 0.05f) ? 0xFFFFFFFFu : LerpColor(0xFF4828FFu, 0xFFCA38FFu, pulse);
			const math::Vec3f rgb = UnpackRgb01(col);
			const Material mat{
				math::Vec3f{ rgb.x * 0.36f, rgb.y * 0.30f, rgb.z * 0.26f },
				math::Vec3f{ rgb.x * 0.92f, rgb.y * 0.88f, rgb.z * 0.80f },
				math::Vec3f{ 1.0f, 0.95f, 0.85f },
				28.0f
			};
			const float s = 0.20f + 0.03f * pulse;
			const math::Mat4f model = mul(
				mul(math::Translate(math::Vec3f{ mine.x, mine.y, 0.0f }),
					mul(math::RotateZ(mine.pulsePhase * 0.4f), math::RotateY(elapsedSeconds * 1.4f))),
				math::Scale(math::Vec3f{ s, s, s }));
			vfx.DrawSolidMesh(fb, db, mineMesh_, model, mat, keyLight);

			if (scr.x > 0.0f && scr.y > 0.0f) {
				DrawCircle2D(fb, scr.x, scr.y, 10.5f + pulse * 2.0f, 12, ScaleColor(col, 0.68f), true);
				DrawCircle2D(fb, scr.x, scr.y, 3.0f, 8, 0xFFF8E0FFu, true);
			}
		}

		// 3. Render Enemies (solid 3D Blinn-Phong craft, scaled down ~40%, zero wireframe cages)
		for (const ActionEnemy& e : enemies_) {
			if (!e.active) continue;
			math::Vec3f scr{};
			const bool onScreen = vfx.Camera().WorldToScreen(math::Vec3f{ e.x, e.y, 0.0f }, scr);
			if (onScreen) {
				const int haloR = (e.kind == ActionEnemyKind::RivalMiniBoss) ? 34 : 15;
				DrawContrastHalo(fb, static_cast<int>(std::lround(scr.x)), static_cast<int>(std::lround(scr.y)), haloR, 0.58f);
			}

			uint32_t baseCol = 0xFF4C7AFFu;
			float meshScale = 0.26f;
			const Mesh* mesh = &scoutMesh_;
			if (e.kind == ActionEnemyKind::SwarmDrone) {
				baseCol = 0xFFAE38FFu;
				meshScale = 0.22f;
				mesh = &mineMesh_;
			} else if (e.kind == ActionEnemyKind::FlankRaider) {
				baseCol = 0xFF34C8FFu;
				meshScale = 0.26f;
				mesh = &raiderMesh_;
			} else if (e.kind == ActionEnemyKind::RivalMiniBoss) {
				baseCol = 0xFF3858FFu;
				meshScale = 0.64f + 0.04f * telemetry.kickPulse;
				mesh = &miniBossMesh_;
			}
			const uint32_t col = (e.hitFlash > 0.05f) ? 0xFFFFFFFFu : baseCol;
			const math::Vec3f rgb = UnpackRgb01(col);
			const Material mat{
				math::Vec3f{ rgb.x * 0.35f, rgb.y * 0.32f, rgb.z * 0.35f },
				math::Vec3f{ rgb.x * 0.90f, rgb.y * 0.88f, rgb.z * 0.92f },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				36.0f
			};

			const float bank = std::cos(e.phase) * 0.26f;
			const math::Mat4f model = mul(
				mul(math::Translate(math::Vec3f{ e.x, e.y, 0.0f }),
					mul(math::RotateZ(kPi), math::RotateY(bank))),
				math::Scale(math::Vec3f{ meshScale, meshScale, meshScale }));
			vfx.DrawSolidMesh(fb, db, *mesh, model, mat, keyLight);

			if (onScreen) {
				const float coreR = (e.kind == ActionEnemyKind::RivalMiniBoss) ? 5.5f : 2.5f;
				DrawCircle2D(fb, scr.x, scr.y, coreR, 10, 0xFFF4F8FFu, true);
			}
		}

		// 4. Render Enemy Bolts (incandescent bright core + dark contrast halo)
		for (const ActionEnemyBolt& bolt : enemyBolts_) {
			if (!bolt.active) continue;
			math::Vec3f scr{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ bolt.x, bolt.y, 0.0f }, scr)) {
				continue;
			}
			DrawContrastHalo(fb, static_cast<int>(std::lround(scr.x)), static_cast<int>(std::lround(scr.y)), 8, 0.65f);
			DrawCircle2D(fb, scr.x, scr.y, 5.0f, 10, bolt.color, true);
			DrawCircle2D(fb, scr.x, scr.y, 2.2f, 8, 0xFFFFFFFFu, true);
		}

		// 5. Render Primary Shmup Projectiles & Secondary Bass Missiles
		for (const ActionProjectile& p : projectiles_) {
			if (!p.active) continue;
			math::Vec3f scr{}, tail{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ p.x, p.y, 0.0f }, scr)) {
				continue;
			}
			vfx.Camera().WorldToScreen(math::Vec3f{ p.x - p.vx * 0.018f, p.y - p.vy * 0.018f, 0.0f }, tail);
			if (p.isWave) {
				DrawCircle2D(fb, scr.x, scr.y, 4.5f, 8, p.color, true);
				DrawLineClipped(fb, tail.x, tail.y, scr.x, scr.y, 0xFFFFFFFFu, true);
			} else {
				DrawLineClipped(fb, tail.x, tail.y, scr.x, scr.y, p.color, true);
				DrawCircle2D(fb, scr.x, scr.y, 2.0f, 6, 0xFFFFFFFFu, true);
			}
		}

		for (const ActionMissile& m : missiles_) {
			if (!m.active) continue;
			math::Vec3f scr{}, tail{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ m.x, m.y, 0.0f }, scr)) {
				continue;
			}
			vfx.Camera().WorldToScreen(math::Vec3f{ m.x - m.vx * 0.032f, m.y - m.vy * 0.032f, 0.0f }, tail);
			DrawLineClipped(fb, tail.x, tail.y, scr.x, scr.y, 0x39FF6AFFu, true);
			DrawCircle2D(fb, scr.x, scr.y, 3.8f, 8, 0x80FF98FFu, true);
			DrawCircle2D(fb, scr.x, scr.y, 1.8f, 6, 0xFFFFFFFFu, true);
		}

		// 6. Render Barrel-Roll Phosphor Afterimage Ribbon
		for (const BarrelRollAfterimage& img : afterimages_) {
			if (!img.active) continue;
			const float fade = 1.0f - std::clamp(img.age / std::max(0.01f, img.lifetime), 0.0f, 1.0f);
			math::Vec3f scr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ img.x, img.y, 0.0f }, scr)) {
				const float rx = std::cos(img.rollAngle) * 14.0f;
				const float ry = std::sin(img.rollAngle) * 5.0f;
				const uint32_t col = ScaleColor(0x48F8FFFFu, fade * 0.72f);
				DrawLineClipped(fb, scr.x - rx, scr.y - ry, scr.x + rx, scr.y + ry, col, true);
				DrawCircle2D(fb, scr.x, scr.y, 9.0f * fade, 10, ScaleColor(0x24F0FFFFu, fade * 0.45f), true);
			}
		}

		// 7. Render Player Ship (Sleek Solid 3D Blinn-Phong Craft, zero wireframe cage!)
		const bool flashBlink = (hitInvulnTimer_ > 0.0f) && ((static_cast<int>(hitInvulnTimer_ * 18.0f) & 1) == 0);
		if (!flashBlink && !gameOver_) {
			float rollAngle = shipTilt_;
			if (barrelRollTimer_ > 0.0f) {
				const float progress = 1.0f - (barrelRollTimer_ / kBarrelRollDuration);
				rollAngle = barrelRollDir_ * progress * kTwoPi;
			}

			const uint32_t shipCol = (primaryWeapon_ == PrimaryWeaponType::WaveEmitter)
				? 0xFF48D8FFu
				: 0x24F0FFFFu;
			const math::Vec3f rgb = UnpackRgb01(shipCol);
			const Material shipMat{
				math::Vec3f{ rgb.x * 0.38f, rgb.y * 0.38f, rgb.z * 0.42f },
				math::Vec3f{ rgb.x * 0.92f, rgb.y * 0.94f, rgb.z * 0.98f },
				math::Vec3f{ 1.0f, 1.0f, 1.0f },
				44.0f
			};

			math::Vec3f shipScr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ shipX_, shipY_, 0.0f }, shipScr)) {
				DrawContrastHalo(fb, static_cast<int>(std::lround(shipScr.x)), static_cast<int>(std::lround(shipScr.y)), 18, 0.45f);
			}

			const math::Mat4f shipModel = mul(
				mul(math::Translate(math::Vec3f{ shipX_, shipY_, 0.0f }),
					math::RotateY(rollAngle)),
				math::Scale(math::Vec3f{ kActionPlayerMeshScale, kActionPlayerMeshScale, kActionPlayerMeshScale }));
			vfx.DrawSolidMesh(fb, db, playerCraftMesh_, shipModel, shipMat, keyLight);

			if (shipScr.x > 0.0f && shipScr.y > 0.0f) {
				// Subtle diegetic thruster & graze halo feedback (no wireframe cage)
				DrawCircle2D(fb, shipScr.x, shipScr.y + 11.0f, 3.0f + telemetry.kickPulse * 1.5f, 8, shipCol, true);

				if (barrelRollInvulnTimer_ > 0.0f) {
					DrawCircle2D(fb, shipScr.x, shipScr.y, 17.0f, 16, 0x70FFFFFFu, true);
				} else if (grazeFlashTimer_ > 0.0f) {
					const float gf = std::clamp(grazeFlashTimer_ / 0.26f, 0.0f, 1.0f);
					DrawCircle2D(fb, shipScr.x, shipScr.y, 19.0f, 16, ScaleColor(0x48F8FFFFu, gf * 0.85f), true);
				}

				if (rollRechargeFlash_ > 0.0f) {
					const float rf = std::clamp(rollRechargeFlash_ / 0.38f, 0.0f, 1.0f);
					DrawCircle2D(fb, shipScr.x - 12.0f, shipScr.y + 6.0f, 3.5f * rf + 1.5f, 8, ScaleColor(0xFFFFFFFFu, rf), true);
					DrawCircle2D(fb, shipScr.x + 12.0f, shipScr.y + 6.0f, 3.5f * rf + 1.5f, 8, ScaleColor(0xFFFFFFFFu, rf), true);
				}
			}
		}
	}

} // namespace game
