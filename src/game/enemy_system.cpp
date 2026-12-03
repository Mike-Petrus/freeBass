#include "game/enemy_system.h"

#include "math/transform.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kDespawnY = -kArenaHalfH - 1.5f;
		constexpr float kDroneMarginX = 0.55f;
		constexpr float kSkimmerMarginX = 0.72f;
		constexpr float kTurretMarginX = 1.10f;

		constexpr float kDroneHitRadius = 0.44f;
		constexpr float kSkimmerHitRadius = 0.56f;
		constexpr float kTurretHitRadius = 0.86f;
		constexpr float kBoltHitRadius = 0.28f;
		constexpr float kBoltGrazeRadius = 1.15f;
		constexpr float kEnemyGrazeRadius = 1.48f;
		constexpr float kTurretBoltClearRadius = 6.5f;

		float DistSq(float x0, float y0, float x1, float y1) noexcept {
			const float dx = x1 - x0;
			const float dy = y1 - y0;
			return dx * dx + dy * dy;
		}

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

		float EnemyHitRadius(EnemyType type) noexcept {
			switch (type) {
			case EnemyType::SwarmDrone: return kDroneHitRadius;
			case EnemyType::FlankSkimmer: return kSkimmerHitRadius;
			case EnemyType::BeatTurret: return kTurretHitRadius;
			default: return kDroneHitRadius;
			}
		}

		float EnemyMarginX(EnemyType type) noexcept {
			switch (type) {
			case EnemyType::SwarmDrone: return kDroneMarginX;
			case EnemyType::FlankSkimmer: return kSkimmerMarginX;
			case EnemyType::BeatTurret: return kTurretMarginX;
			default: return kDroneMarginX;
			}
		}

	} // namespace

	void EnemySystem::Reset() noexcept {
		enemies_.fill(Enemy{});
		bolts_.fill(EnemyBolt{});
		rngState_ = 0xD4A7E291u;
	}

	void EnemySystem::Clear(VfxRenderer& vfx, bool spawnParticles) noexcept {
		for (Enemy& e : enemies_) {
			if (e.active && spawnParticles) {
				const uint32_t col = (e.type == EnemyType::BeatTurret)
					? 0xFFE058FFu
					: ((e.type == EnemyType::FlankSkimmer) ? 0xFF58D8FFu : 0xFF6848FFu);
				vfx.Particles().SpawnBurst(e.x, e.y, 12, 1.8f, 7.0f, 0.34f, col, 1, 3.2f);
			}
			e.active = false;
		}
		ClearProjectiles();
	}

	void EnemySystem::ClearProjectiles() noexcept {
		for (EnemyBolt& b : bolts_) {
			b.active = false;
		}
	}

	float EnemySystem::NextRand01() noexcept {
		uint32_t x = rngState_;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		rngState_ = x;
		return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	Enemy* EnemySystem::AllocateEnemySlot() noexcept {
		for (Enemy& e : enemies_) {
			if (!e.active) {
				e = Enemy{};
				return &e;
			}
		}
		return nullptr;
	}

	void EnemySystem::SpawnSwarmFormation(int count, float centerX, float startY, int hp, bool flankArc) noexcept {
		const int clampedCount = std::clamp(count, 3, 5);
		const int clampedHp = std::clamp(hp, 1, 2);
		const float clampedCenter = std::clamp(centerX, -kArenaHalfW + 2.2f, kArenaHalfW - 2.2f);

		for (int i = 0; i < clampedCount; ++i) {
			const float offsetIdx = static_cast<float>(i) - 0.5f * static_cast<float>(clampedCount - 1);
			const float absIdx = std::abs(offsetIdx);
			float sx = clampedCenter + offsetIdx * 1.15f;
			float sy = startY + absIdx * 0.72f;
			if (flankArc) {
				const float sideSign = (clampedCenter >= 0.0f) ? -1.0f : 1.0f;
				sx = clampedCenter + sideSign * (0.4f + static_cast<float>(i) * 0.88f);
				sy = startY + static_cast<float>(i) * 0.58f;
			}
			SpawnSwarmDrone(sx, sy, clampedHp);
		}
	}

	bool EnemySystem::SpawnSwarmDrone(float x, float y, int hp) noexcept {
		Enemy* e = AllocateEnemySlot();
		if (e == nullptr) {
			return false;
		}
		e->type = EnemyType::SwarmDrone;
		e->x = std::clamp(x, -kArenaHalfW + kDroneMarginX, kArenaHalfW - kDroneMarginX);
		e->y = y;
		e->vx = 0.0f;
		e->vy = -3.8f;
		e->angle = kPi;
		e->hp = std::max(1, hp);
		e->maxHp = e->hp;
		e->active = true;
		return true;
	}

	bool EnemySystem::SpawnFlankSkimmer(float x, float y, int hp) noexcept {
		Enemy* e = AllocateEnemySlot();
		if (e == nullptr) {
			return false;
		}
		const float clampedX = std::clamp(x, -kArenaHalfW + kSkimmerMarginX, kArenaHalfW - kSkimmerMarginX);
		const float inwardSign = (clampedX >= 0.0f) ? -1.0f : 1.0f;
		e->type = EnemyType::FlankSkimmer;
		e->x = clampedX;
		e->y = y;
		e->vx = inwardSign * 2.4f;
		e->vy = -5.8f;
		e->angle = std::atan2(e->vy, e->vx) - kPi * 0.5f;
		e->hp = std::max(1, hp);
		e->maxHp = e->hp;
		e->aiPhase = 0u;
		e->stateTimer = 0.58f;
		e->dashDirX = inwardSign;
		e->dashDirY = -0.22f;
		e->active = true;
		return true;
	}

	bool EnemySystem::SpawnBeatTurret(float x, float y, int hp, float hoverY) noexcept {
		Enemy* e = AllocateEnemySlot();
		if (e == nullptr) {
			return false;
		}
		e->type = EnemyType::BeatTurret;
		e->x = std::clamp(x, -kArenaHalfW + kTurretMarginX, kArenaHalfW - kTurretMarginX);
		e->y = y;
		e->targetY = std::clamp(hoverY, 2.8f, kArenaHalfH - 1.4f);
		e->hp = std::max(1, hp);
		e->maxHp = e->hp;
		e->beatsUntilFire = 2u;
		e->rotX = 0.25f;
		e->rotY = 0.45f;
		e->active = true;
		return true;
	}

	void EnemySystem::SpawnBolt(float x, float y, float dirX, float dirY, float speed) noexcept {
		for (EnemyBolt& b : bolts_) {
			if (!b.active) {
				b.x = x;
				b.y = y;
				b.vx = dirX * speed;
				b.vy = dirY * speed;
				b.life = 4.2f;
				b.grazed = false;
				b.active = true;
				return;
			}
		}
	}

	void EnemySystem::EmitOrbDrop(float x, float y, EnemyFrameEvents& outEvents) noexcept {
		if (outEvents.orbDropCount < static_cast<int>(outEvents.orbDrops.size())) {
			outEvents.orbDrops[static_cast<size_t>(outEvents.orbDropCount++)] = BezierPoint2D{ x, y };
		}
	}

	void EnemySystem::KillEnemy(Enemy& enemy, VfxRenderer& vfx, EnemyFrameEvents& outEvents) noexcept {
		const float ex = enemy.x;
		const float ey = enemy.y;
		const EnemyType kind = enemy.type;
		enemy.active = false;

		if (kind == EnemyType::SwarmDrone) {
			outEvents.scoreAwarded += 35;
			outEvents.comboAwarded += 2;
			outEvents.progressPoints += 2;
			outEvents.breakdownCharge += 8.0f;
			outEvents.triggerDroneKillTick = true;
			vfx.Particles().SpawnBurst(ex, ey, 28, 2.2f, 9.8f, 0.44f, 0xFF5848FFu, 2, 3.0f);
			vfx.Particles().SpawnBurst(ex, ey, 14, 1.8f, 7.2f, 0.34f, 0xFFE098FFu, 1, 3.4f);
			if (NextRand01() < 0.40f) {
				EmitOrbDrop(ex, ey, outEvents);
			}
			return;
		}

		if (kind == EnemyType::FlankSkimmer) {
			outEvents.scoreAwarded += 65;
			outEvents.comboAwarded += 3;
			outEvents.progressPoints += 3;
			outEvents.breakdownCharge += 14.0f;
			outEvents.triggerDroneKillTick = true;
			vfx.Particles().SpawnBurst(ex, ey, 42, 2.5f, 11.8f, 0.52f, 0xFF48D8FFu, 2, 2.8f);
			vfx.Particles().SpawnBurst(ex, ey, 20, 2.0f, 8.8f, 0.40f, 0xFFF4B0FFu, 1, 3.2f);
			vfx.TriggerRailFlash(0xFF48D8FFu, 0.55f);
			if (NextRand01() < 0.50f) {
				EmitOrbDrop(ex, ey, outEvents);
			}
			return;
		}

		// BeatTurret destruction: mini shockwave detonates nearby enemy bolts & grants big combo/accent
		outEvents.scoreAwarded += 130;
		outEvents.comboAwarded += 5;
		outEvents.progressPoints += 4;
		outEvents.breakdownCharge += 22.0f;
		outEvents.triggerTurretKillAccent = true;

		vfx.Particles().SpawnBurst(ex, ey, 72, 2.8f, 14.2f, 0.72f, 0xFFE058FFu, 2, 2.6f);
		vfx.Particles().SpawnBurst(ex, ey, 40, 2.2f, 10.5f, 0.56f, 0xFF3A68FFu, 2, 2.9f);
		vfx.SpawnShockwave(ex, ey, 0xFFE058FFu);
		vfx.TriggerRailFlash(0xFFE058FFu, 0.88f);
		vfx.TriggerWingFlashWave(0xFFE058FFu);
		EmitOrbDrop(ex, ey, outEvents);

		const float clearSq = kTurretBoltClearRadius * kTurretBoltClearRadius;
		for (EnemyBolt& b : bolts_) {
			if (!b.active) {
				continue;
			}
			if (DistSq(ex, ey, b.x, b.y) <= clearSq) {
				b.active = false;
				outEvents.scoreAwarded += 15;
				vfx.Particles().SpawnBurst(b.x, b.y, 12, 1.8f, 7.0f, 0.30f, 0xFFF4B0FFu, 1, 3.4f);
			}
		}
	}

	void EnemySystem::Update(float dt,
							 float scrollSpeed,
							 float playerX,
							 float playerY,
							 bool isDashing,
							 float beatPhase,
							 bool quarterBeatPulse,
							 int evolutionCount,
							 VfxRenderer& vfx,
							 EnemyFrameEvents& outEvents) noexcept {
		(void)beatPhase;
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
		if (clampedDt <= 0.0f) {
			return;
		}

		for (Enemy& e : enemies_) {
			if (!e.active) {
				continue;
			}
			e.hitFlash = std::max(0.0f, e.hitFlash - clampedDt);

			if (e.type == EnemyType::SwarmDrone) {
				const float dx = playerX - e.x;
				const float dy = playerY - e.y;
				const float dLenSq = dx * dx + dy * dy;
				const float targetSpeed = 4.65f + std::min(0.85f, static_cast<float>(evolutionCount) * 0.22f);
				float desVx = 0.0f;
				float desVy = -targetSpeed;
				if (dLenSq > 1e-4f) {
					const float invLen = 1.0f / std::sqrt(dLenSq);
					// Gentle steer toward player while keeping natural downward lane pressure
					desVx = dx * invLen * targetSpeed;
					desVy = std::min(dy * invLen * targetSpeed, -1.35f);
				}
				const float steerBlend = std::min(1.0f, clampedDt * 3.4f);
				e.vx += (desVx - e.vx) * steerBlend;
				e.vy += (desVy - e.vy) * steerBlend;
				e.x += e.vx * clampedDt;
				e.y += e.vy * clampedDt;
				e.x = std::clamp(e.x, -kArenaHalfW + kDroneMarginX, kArenaHalfW - kDroneMarginX);
				if (e.vx * e.vx + e.vy * e.vy > 1e-4f) {
					e.angle = std::atan2(e.vy, e.vx) - kPi * 0.5f;
				}
			} else if (e.type == EnemyType::FlankSkimmer) {
				if (e.aiPhase == 0u) {
					// Phase 0: Diagonal entry dive into upper-mid lane
					e.x += e.vx * clampedDt;
					e.y += e.vy * clampedDt;
					e.stateTimer -= clampedDt;
					if (e.x <= -kArenaHalfW + kSkimmerMarginX || e.x >= kArenaHalfW - kSkimmerMarginX) {
						e.vx = -e.vx;
						e.x = std::clamp(e.x, -kArenaHalfW + kSkimmerMarginX, kArenaHalfW - kSkimmerMarginX);
					}
					if (e.stateTimer <= 0.0f || e.y <= 3.6f) {
						e.aiPhase = 1u;
						e.stateTimer = 0.72f;
						const float dx = playerX - e.x;
						const float dy = playerY - e.y;
						const float dLen = std::sqrt(dx * dx + dy * dy);
						if (dLen > 1e-4f) {
							e.dashDirX = dx / dLen;
							e.dashDirY = std::clamp(dy / dLen, -0.75f, 0.25f);
						} else {
							e.dashDirX = (e.x >= 0.0f) ? -1.0f : 1.0f;
							e.dashDirY = -0.25f;
						}
						const float normLen = std::sqrt(e.dashDirX * e.dashDirX + e.dashDirY * e.dashDirY);
						if (normLen > 1e-4f) {
							e.dashDirX /= normLen;
							e.dashDirY /= normLen;
						}
						e.angle = std::atan2(e.dashDirY, e.dashDirX) - kPi * 0.5f;
					}
				} else if (e.aiPhase == 1u) {
					// Phase 1: Brief beat-synced charge telegraph
					e.vx *= std::exp(-8.0f * clampedDt);
					e.vy *= std::exp(-8.0f * clampedDt);
					e.x += e.vx * clampedDt;
					e.y += e.vy * clampedDt;
					e.stateTimer -= clampedDt;
					const bool readyForBeat = (e.stateTimer <= 0.46f) && quarterBeatPulse;
					if (readyForBeat || e.stateTimer <= 0.0f) {
						e.aiPhase = 2u;
						e.stateTimer = 0.62f;
						const float dashSpeed = 11.4f + std::min(2.0f, static_cast<float>(evolutionCount) * 0.45f);
						e.vx = e.dashDirX * dashSpeed;
						e.vy = e.dashDirY * dashSpeed;
						e.angle = std::atan2(e.vy, e.vx) - kPi * 0.5f;
						vfx.Particles().SpawnBurst(e.x, e.y, 14, 2.0f, 8.0f, 0.30f, 0xFF48D8FFu, 1, 3.4f);
					}
				} else if (e.aiPhase == 2u) {
					// Phase 2: Fast cross-corridor dash
					e.x += e.vx * clampedDt;
					e.y += e.vy * clampedDt;
					if (e.x <= -kArenaHalfW + kSkimmerMarginX || e.x >= kArenaHalfW - kSkimmerMarginX) {
						e.vx = -e.vx;
						e.x = std::clamp(e.x, -kArenaHalfW + kSkimmerMarginX, kArenaHalfW - kSkimmerMarginX);
						e.angle = std::atan2(e.vy, e.vx) - kPi * 0.5f;
					}
					if (NextRand01() < std::min(0.85f, clampedDt * 24.0f)) {
						vfx.Particles().SpawnDirectional(e.x, e.y, -e.dashDirX, -e.dashDirY, 0.35f, 1, 2.0f, 5.0f, 0.22f, 0xFF58D8FFu, 1, 4.0f);
					}
					e.stateTimer -= clampedDt;
					if (e.stateTimer <= 0.0f) {
						e.aiPhase = 3u;
						e.vx *= 0.35f;
						e.vy = -scrollSpeed * 1.15f;
						e.angle = kPi;
					}
				} else {
					// Phase 3: Exit drift down corridor
					e.x += e.vx * clampedDt;
					e.y -= scrollSpeed * 1.12f * clampedDt;
					e.x = std::clamp(e.x, -kArenaHalfW + kSkimmerMarginX, kArenaHalfW - kSkimmerMarginX);
				}
			} else {
				// BeatTurret: drifts gently into upper third, pulses on beat, fires beat-synced plasma bolts
				if (e.y > e.targetY) {
					e.y -= std::max(2.2f, scrollSpeed * 0.45f) * clampedDt;
					if (e.y < e.targetY) {
						e.y = e.targetY;
					}
				} else {
					e.stateTimer += clampedDt;
					if (e.stateTimer > 9.0f) {
						// Eventually glides off the bottom if left ignored
						e.y -= scrollSpeed * 0.55f * clampedDt;
					}
				}
				e.rotX += 0.95f * clampedDt;
				e.rotY += 1.35f * clampedDt;

				if (quarterBeatPulse && e.y <= kArenaHalfH - 0.5f && e.y >= 1.2f) {
					if (e.beatsUntilFire > 1u) {
						--e.beatsUntilFire;
					} else {
						e.beatsUntilFire = 2u; // Half-note cadence: clear, readable, never bullet-hell
						const float dx = playerX - e.x;
						const float dy = playerY - e.y;
						const float dLen = std::sqrt(dx * dx + dy * dy);
						const float aimAngle = (dLen > 1e-4f) ? std::atan2(dy, dx) : (-kPi * 0.5f);
						const float boltSpeed = 5.9f + std::min(1.1f, static_cast<float>(evolutionCount) * 0.25f);
						if (evolutionCount >= 2) {
							for (float off : { -0.16f, 0.16f }) {
								const float a = aimAngle + off;
								SpawnBolt(e.x, e.y - 0.55f, std::cos(a), std::sin(a), boltSpeed);
							}
						} else {
							SpawnBolt(e.x, e.y - 0.55f, std::cos(aimAngle), std::sin(aimAngle), boltSpeed);
						}
						vfx.Particles().SpawnBurst(e.x, e.y - 0.45f, 10, 1.8f, 6.2f, 0.26f, 0xFFE058FFu, 1, 3.6f);
					}
				}
			}

			if (e.y < kDespawnY || e.y > kArenaHalfH + 4.5f) {
				e.active = false;
				continue;
			}

			const float hitR = kPlayerHitRadius + EnemyHitRadius(e.type);
			const float dSq = DistSq(playerX, playerY, e.x, e.y);
			if (dSq <= hitR * hitR) {
				if (isDashing) {
					if (e.type == EnemyType::BeatTurret) {
						e.hp -= 2;
						e.hitFlash = 0.16f;
						if (e.hp <= 0) {
							KillEnemy(e, vfx, outEvents);
						} else {
							vfx.Particles().SpawnBurst(e.x, e.y, 18, 2.0f, 8.5f, 0.34f, 0xFFE058FFu, 2, 3.0f);
						}
					} else {
						KillEnemy(e, vfx, outEvents);
					}
				} else {
					if (e.type != EnemyType::BeatTurret) {
						e.active = false;
						vfx.Particles().SpawnBurst(e.x, e.y, 24, 2.0f, 8.5f, 0.40f, 0xFF3448FFu, 2, 3.0f);
					}
					outEvents.playerDamaged = true;
				}
				continue;
			}

			if (!e.grazed && dSq <= kEnemyGrazeRadius * kEnemyGrazeRadius) {
				e.grazed = true;
				outEvents.comboAwarded += 2;
				outEvents.scoreAwarded += 25;
				outEvents.progressPoints += 1;
				outEvents.breakdownCharge += 6.0f;
				outEvents.triggerGrazeTick = true;
				vfx.Particles().SpawnBurst((playerX + e.x) * 0.5f, (playerY + e.y) * 0.5f, 14, 2.0f, 7.2f, 0.30f, 0xFFF4B0FFu, 1, 3.8f);
			}
		}

		// Update beat-synced enemy plasma bolts
		for (EnemyBolt& b : bolts_) {
			if (!b.active) {
				continue;
			}
			b.x += b.vx * clampedDt;
			b.y += b.vy * clampedDt;
			b.life -= clampedDt;
			if (b.life <= 0.0f ||
				std::abs(b.x) > kArenaHalfW + 0.6f ||
				b.y < kDespawnY ||
				b.y > kArenaHalfH + 1.5f) {
				b.active = false;
				continue;
			}

			const float dSq = DistSq(playerX, playerY, b.x, b.y);
			const float hitR = kPlayerHitRadius + kBoltHitRadius;
			if (dSq <= hitR * hitR) {
				b.active = false;
				if (isDashing) {
					outEvents.comboAwarded += 2;
					outEvents.scoreAwarded += 30;
					outEvents.progressPoints += 1;
					outEvents.breakdownCharge += 6.0f;
					outEvents.triggerGrazeTick = true;
					vfx.Particles().SpawnBurst(b.x, b.y, 16, 2.0f, 8.0f, 0.32f, 0xFFE058FFu, 1, 3.4f);
				} else {
					vfx.Particles().SpawnBurst(b.x, b.y, 20, 2.0f, 8.5f, 0.36f, 0xFF3448FFu, 2, 3.0f);
					outEvents.playerDamaged = true;
				}
				continue;
			}

			if (!b.grazed && dSq <= kBoltGrazeRadius * kBoltGrazeRadius) {
				b.grazed = true;
				outEvents.comboAwarded += 1;
				outEvents.scoreAwarded += 20;
				outEvents.progressPoints += 1;
				outEvents.breakdownCharge += 5.0f;
				outEvents.triggerGrazeTick = true;
				vfx.Particles().SpawnBurst((playerX + b.x) * 0.5f, (playerY + b.y) * 0.5f, 10, 1.8f, 6.5f, 0.28f, 0xFFF4B0FFu, 1, 3.8f);
			}
		}
	}

	bool EnemySystem::CheckProjectileHit(float prevX,
										 float prevY,
										 float currX,
										 float currY,
										 int damage,
										 VfxRenderer& vfx,
										 EnemyFrameEvents& outEvents) noexcept {
		for (Enemy& e : enemies_) {
			if (!e.active) {
				continue;
			}
			const float hitR = EnemyHitRadius(e.type) + 0.16f;
			if (PointSegmentDistSq(e.x, e.y, prevX, prevY, currX, currY) <= hitR * hitR) {
				e.hp -= std::max(1, damage);
				e.hitFlash = 0.13f;
				const uint32_t sparkCol = (e.type == EnemyType::BeatTurret)
					? 0xFFE058FFu
					: ((e.type == EnemyType::FlankSkimmer) ? 0xFF58D8FFu : 0xFF7858FFu);
				vfx.Particles().SpawnBurst(currX, currY, 10, 1.8f, 7.0f, 0.25f, sparkCol, 1, 3.8f);
				if (e.hp <= 0) {
					KillEnemy(e, vfx, outEvents);
				}
				return true;
			}
		}
		return false;
	}

	int EnemySystem::DetonateInRadius(float originX,
									  float originY,
									  float radius,
									  VfxRenderer& vfx,
									  EnemyFrameEvents& outEvents) noexcept {
		const float rSq = radius * radius;
		int killed = 0;
		for (Enemy& e : enemies_) {
			if (!e.active) {
				continue;
			}
			if (DistSq(originX, originY, e.x, e.y) <= rSq) {
				KillEnemy(e, vfx, outEvents);
				++killed;
			}
		}
		return killed;
	}

	int EnemySystem::ClearBoltsInRadius(float originX,
										  float originY,
										  float radius,
										  VfxRenderer& vfx) noexcept {
		const float rSq = radius * radius;
		int cleared = 0;
		for (EnemyBolt& b : bolts_) {
			if (!b.active) {
				continue;
			}
			if (DistSq(originX, originY, b.x, b.y) <= rSq) {
				b.active = false;
				++cleared;
				vfx.Particles().SpawnBurst(b.x, b.y, 12, 1.8f, 7.5f, 0.30f, 0x38E8FFFFu, 1, 3.4f);
			}
		}
		return cleared;
	}

	void EnemySystem::Render(Framebuffer& fb,
							 Depthbuffer& db,
							 VfxRenderer& vfx,
							 float beatPhase,
							 float elapsedSeconds) const noexcept {
		float wrapped = beatPhase - std::floor(beatPhase);
		if (wrapped < 0.0f) {
			wrapped += 1.0f;
		}
		const float beatDecay = std::pow(1.0f - std::clamp(wrapped, 0.0f, 1.0f), 3.0f);

		for (const Enemy& e : enemies_) {
			if (!e.active) {
				continue;
			}

			if (e.type == EnemyType::SwarmDrone) {
				const float sc = 0.78f + beatDecay * 0.12f;
				const math::Mat4f model = mul(
					math::Translate(math::Vec3f{ e.x, e.y, 0.0f }),
					math::RotateZ(e.angle),
					math::Scale(math::Vec3f{ sc, sc, sc }));
				const uint32_t col = (e.hitFlash > 0.0f)
					? 0xFFFFFFFFu
					: LerpColor(0xFF4868FFu, 0xFF9848FFu, beatDecay * 0.65f);
				vfx.DrawWireframe(fb, vfx.DroneChevronWire(), model, col, true);
			} else if (e.type == EnemyType::FlankSkimmer) {
				const float sc = 0.76f + (e.aiPhase == 2u ? 0.10f : 0.0f);
				const math::Mat4f model = mul(
					math::Translate(math::Vec3f{ e.x, e.y, 0.0f }),
					math::RotateZ(e.angle),
					math::Scale(math::Vec3f{ sc, sc, sc }));
				const uint32_t col = (e.hitFlash > 0.0f)
					? 0xFFFFFFFFu
					: ((e.aiPhase == 1u)
						? LerpColor(0xFF48D8FFu, 0xFFF4B0FFu, 0.5f + 0.5f * std::sin(elapsedSeconds * 28.0f))
						: 0xFF48D8FFu);
				vfx.DrawWireframe(fb, vfx.FlankSkimmerWire(), model, col, true);

				if (e.aiPhase == 1u) {
					math::Vec3f scr{}, aimScr{};
					if (vfx.Camera().WorldToScreen(math::Vec3f{ e.x, e.y, 0.0f }, scr)) {
						const float ringR = 16.0f + 18.0f * std::clamp(e.stateTimer / 0.72f, 0.0f, 1.0f);
						DrawCircle2D(fb, scr.x, scr.y, ringR, 14, 0xFFF4B0FFu, true);
						if (vfx.Camera().WorldToScreen(math::Vec3f{ e.x + e.dashDirX * 2.2f, e.y + e.dashDirY * 2.2f, 0.0f }, aimScr)) {
							DrawLineClipped(fb, scr.x, scr.y, aimScr.x, aimScr.y, ScaleColor(0xFF48D8FFu, 0.75f), true);
						}
					}
				}
			} else {
				// BeatTurret: armored solid 3D Blinn-Phong core + beat-pulsing outer armor ring
				const float pulse = 0.72f + beatDecay * 0.18f;
				const math::Mat4f solidModel = mul(
					math::Translate(math::Vec3f{ e.x, e.y, 0.0f }),
					math::RotateY(e.rotY),
					math::RotateX(e.rotX),
					math::Scale(math::Vec3f{ pulse, pulse, pulse }));
				const math::Vec3f baseRgb = (e.hitFlash > 0.0f)
					? math::Vec3f{ 1.0f, 0.96f, 0.85f }
					: math::Vec3f{ 0.96f, 0.34f, 0.24f };
				const Material mat{ baseRgb * 0.38f, baseRgb, math::Vec3f{ 1.0f, 0.92f, 0.78f }, 52.0f };
				const PointLight light{ math::Vec3f{ e.x + 1.1f, e.y + 1.3f, 3.0f }, math::Vec3f{ 18.0f, 18.0f, 18.0f }, math::Vec3f{ 0.34f, 0.34f, 0.34f } };
				vfx.DrawSolidMesh(fb, db, vfx.CoreOctahedronMesh(), solidModel, mat, light);

				const float cageScale = 0.72f + beatDecay * 0.16f;
				const math::Mat4f cageModel = mul(
					math::Translate(math::Vec3f{ e.x, e.y, 0.0f }),
					math::RotateZ(-elapsedSeconds * 1.4f),
					math::Scale(math::Vec3f{ cageScale, cageScale, cageScale }));
				const uint32_t cageCol = LerpColor(0xFF5838FFu, 0xFFE058FFu, beatDecay);
				vfx.DrawWireframe(fb, vfx.ArmorPlateWire(), cageModel, cageCol, true);

				math::Vec3f scr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ e.x, e.y + 0.95f, 0.0f }, scr)) {
					const int maxHp = std::max(1, e.maxHp);
					const int startX = static_cast<int>(scr.x) - (maxHp * 6) / 2;
					for (int p = 0; p < maxHp; ++p) {
						const bool lit = (p < e.hp);
						FillRect2D(fb, startX + p * 6, static_cast<int>(scr.y), 4, 3, lit ? 0xFFE058FFu : 0x263448FFu);
					}
				}
			}
		}

		// Render bright readable beat-synced enemy plasma bolts
		for (const EnemyBolt& b : bolts_) {
			if (!b.active) {
				continue;
			}
			math::Vec3f scr{}, tail{};
			if (!vfx.Camera().WorldToScreen(math::Vec3f{ b.x, b.y, 0.0f }, scr)) {
				continue;
			}
			const int sx = static_cast<int>(std::lround(scr.x));
			const int sy = static_cast<int>(std::lround(scr.y));
			const uint32_t outerCol = LerpColor(0xFF3858FFu, 0xFFE058FFu, beatDecay * 0.6f);
			DrawDiamond2D(fb, sx, sy, 6, outerCol, true);
			DrawDiamond2D(fb, sx, sy, 3, 0xFFF4B0FFu, true);
			if (vfx.Camera().WorldToScreen(math::Vec3f{ b.x - b.vx * 0.045f, b.y - b.vy * 0.045f, 0.0f }, tail)) {
				DrawLineClipped(fb, scr.x, scr.y, tail.x, tail.y, outerCol, true);
			}
		}
	}

	int EnemySystem::ActiveEnemyCount() const noexcept {
		int count = 0;
		for (const Enemy& e : enemies_) {
			if (e.active) {
				++count;
			}
		}
		return count;
	}

	int EnemySystem::ActiveBoltCount() const noexcept {
		int count = 0;
		for (const EnemyBolt& b : bolts_) {
			if (b.active) {
				++count;
			}
		}
		return count;
	}

	int EnemySystem::CountByType(EnemyType type) const noexcept {
		int count = 0;
		for (const Enemy& e : enemies_) {
			if (e.active && e.type == type) {
				++count;
			}
		}
		return count;
	}

	bool EnemySystem::AllEnemiesWithinCorridor() const noexcept {
		for (const Enemy& e : enemies_) {
			if (!e.active) {
				continue;
			}
			const float maxX = kArenaHalfW - EnemyMarginX(e.type) + 0.01f;
			if (std::abs(e.x) > maxX) {
				return false;
			}
		}
		return true;
	}

} // namespace game
