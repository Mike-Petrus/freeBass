#include "game/arena_game.h"

#include "math/transform.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kPlayerMarginX = 0.85f;
		constexpr float kPlayerMarginY = 0.85f;
		constexpr float kSpawnY = kArenaHalfH + 1.15f;
		constexpr float kDespawnY = -kArenaHalfH - 1.6f;

		constexpr float kPlayerRadius = 0.44f;
		constexpr float kOrbCollectRadius = 0.88f;
		constexpr float kShardHitRadius = 0.48f;
		constexpr float kShardGrazeRadius = 1.42f;
		constexpr float kCoreHitRadius = 0.85f;
		constexpr float kPylonHitRadius = 0.48f;

		constexpr std::array<int, 5> kOrbMelodyOffsets = { 0, 2, 4, 6, 7 };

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

		uint32_t LayerAccentColor(uint8_t layer) noexcept {
			switch (layer) {
			case 0:
				return 0x3A88B8FFu;
			case 1:
				return 0x32E0FFFFu;
			case 2:
				return 0x38FFAAFFu;
			case 3:
				return 0xFFD24CFFu;
			default:
				return 0xFF4CE0FFu;
			}
		}

	} // namespace

	ArenaGame::ArenaGame(audio::AudioEngine& audioEngine) noexcept
		: audio_(audioEngine) {
		SyncAudioLayer();
	}

	void ArenaGame::Reset(VfxRenderer& vfx) noexcept {
		playerX_ = 0.0f;
		playerY_ = -3.6f;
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

		damageFlash_ = 0.0f;
		beatDashFlash_ = 0.0f;
		shakeTimer_ = 0.0f;
		shakeMagnitude_ = 0.0f;
		hasStepBaseline_ = false;
		fallbackStepAccum_ = 0.0;
		orbWavePhase_ = 0;

		projectiles_.fill(Projectile{});
		orbs_.fill(MelodicOrb{});
		gates_.fill(RhythmGate{});
		shards_.fill(HazardShard{});
		cores_.fill(HarmonicCore{});
		afterimages_.fill(DashAfterimage{});

		vfx.Particles().Clear();
		vfx.Camera().SetShake(0.0f, 0.0f);
		SyncAudioLayer();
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

	void ArenaGame::AddCombo(int amount) noexcept {
		combo_ += amount;
		comboDecayGrace_ = 6.0f;
		comboDecayTick_ = 0.0f;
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

		if (shields_ <= 0) {
			shields_ = 0;
			gameOver_ = true;
			combo_ = 0;
			activeLayer_ = 0;
			lastSentLayer_ = 0;
			shakeTimer_ = 0.65f;
			shakeMagnitude_ = 0.55f;
			vfx.Particles().SpawnBurst(playerX_, playerY_, 220, 2.5f, 15.0f, 1.15f, 0xFF3E6EFFu, 2, 2.2f);
			vfx.Particles().SpawnBurst(playerX_, playerY_, 120, 1.5f, 10.0f, 0.90f, 0xFFE080FFu, 2, 2.6f);
			audio_.TriggerFailPulse();
			return;
		}

		// Drop combo enough to step down 1-2 intensity layers cleanly
		combo_ = std::max(0, (combo_ / 2) - 4);
		SyncAudioLayer();
		vfx.Particles().SpawnBurst(playerX_, playerY_, 65, 2.0f, 10.0f, 0.65f, 0xFF3A5EFFu, 2, 3.0f);

		const music::MidiNote thudNote = music::DegreeToMidi(activeKey_, chordDegree_, 2);
		audio_.TriggerQuantizedNote(audio::AudioEngine::kBassChannel, thudNote, 118u, 2u, music::GridDivision::Sixteenth);
	}

	void ArenaGame::Update(float dt,
						   const InputState& input,
						   const audio::AudioTelemetry& telemetry,
						   VfxRenderer& vfx) noexcept {
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
		const double effectiveBpm = (telemetry.bpm >= 40.0) ? telemetry.bpm : bpm_;
		const float scrollSpeed = ComputeScrollSpeed(effectiveBpm);

		damageFlash_ = std::max(0.0f, damageFlash_ - clampedDt * 2.8f);
		beatDashFlash_ = std::max(0.0f, beatDashFlash_ - clampedDt * 3.2f);

		if (shakeTimer_ > 0.0f) {
			shakeTimer_ = std::max(0.0f, shakeTimer_ - clampedDt);
			const float shakeEnv = shakeMagnitude_ * (shakeTimer_ / 0.36f);
			const float ox = (NextRand01() * 2.0f - 1.0f) * shakeEnv;
			const float oy = (NextRand01() * 2.0f - 1.0f) * shakeEnv;
			vfx.Camera().SetShake(ox, oy);
		} else {
			vfx.Camera().SetShake(0.0f, 0.0f);
		}

		vfx.Particles().Update(clampedDt);

		if (gameOver_) {
			if (input.restartPressed) {
				Reset(vfx);
			}
			return;
		}

		// 1. Timers & gentle combo inactivity decay
		invulnTimer_ = std::max(0.0f, invulnTimer_ - clampedDt);
		shootCooldown_ = std::max(0.0f, shootCooldown_ - clampedDt);
		dashCooldown_ = std::max(0.0f, dashCooldown_ - clampedDt);

		if (combo_ > 0) {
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

		// 2. Player movement, Beat-Dash, and Aiming
		aimX_ = input.aimX;
		aimY_ = input.aimY;
		playerAngle_ = std::atan2(aimY_, aimX_) - (kPi * 0.5f);

		const bool onBeat = IsOnBeatWindow(telemetry.beatPhase);

		if (input.dashPressed && dashCooldown_ <= 0.0f && dashTimer_ <= 0.0f) {
			const Vec2f moveDir = NormalizeVec2(input.moveX, input.moveY);
			if (moveDir.x != 0.0f || moveDir.y != 0.0f) {
				dashDirX_ = moveDir.x;
				dashDirY_ = moveDir.y;
			} else {
				dashDirX_ = aimX_;
				dashDirY_ = aimY_;
			}

			dashBeatSynced_ = onBeat;
			dashTimer_ = dashBeatSynced_ ? 0.19f : 0.15f;
			dashCooldown_ = 0.72f;
			afterimageAccum_ = 0.0f;
			SpawnAfterimage(playerX_, playerY_, playerAngle_, dashBeatSynced_);

			if (dashBeatSynced_) {
				beatDashFlash_ = 0.85f;
				vfx.Particles().SpawnBurst(playerX_, playerY_, 36, 3.0f, 11.0f, 0.48f, 0x80FFFFFFu, 2, 3.4f);
				const music::MidiNote dashNote = music::DegreeToMidi(activeKey_, chordDegree_ + 4, 4);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kPadChannel, dashNote, 96u, 2u, music::GridDivision::Sixteenth);
			} else {
				vfx.Particles().SpawnDirectional(playerX_, playerY_, -dashDirX_, -dashDirY_, 0.55f, 16, 2.5f, 7.5f, 0.35f, 0x42D8FFFFu, 1, 3.8f);
			}
		}

		if (dashTimer_ > 0.0f) {
			dashTimer_ = std::max(0.0f, dashTimer_ - clampedDt);
			const float dashSpeed = dashBeatSynced_ ? 34.0f : 26.5f;
			playerVx_ = dashDirX_ * dashSpeed;
			playerVy_ = dashDirY_ * dashSpeed;

			afterimageAccum_ += clampedDt;
			if (afterimageAccum_ >= 0.032f) {
				afterimageAccum_ -= 0.032f;
				SpawnAfterimage(playerX_, playerY_, playerAngle_, dashBeatSynced_);
			}
		} else {
			constexpr float kAccel = 62.0f;
			constexpr float kDamping = 7.2f;
			playerVx_ += input.moveX * kAccel * clampedDt;
			playerVy_ += input.moveY * kAccel * clampedDt;
			const float damp = std::exp(-kDamping * clampedDt);
			playerVx_ *= damp;
			playerVy_ *= damp;
		}

		playerX_ = std::clamp(playerX_ + playerVx_ * clampedDt, -kArenaHalfW + kPlayerMarginX, kArenaHalfW - kPlayerMarginX);
		playerY_ = std::clamp(playerY_ + playerVy_ * clampedDt, -kArenaHalfH + kPlayerMarginY, kArenaHalfH - kPlayerMarginY);

		// 3. Beat-Pulse Shot
		if (input.fireHeld && shootCooldown_ <= 0.0f) {
			const bool beatShot = onBeat;
			shootCooldown_ = 0.145f;
			const float muzzleX = playerX_ + aimX_ * 0.72f;
			const float muzzleY = playerY_ + aimY_ * 0.72f;
			SpawnProjectile(muzzleX, muzzleY, aimX_, aimY_, beatShot);

			const uint32_t muzzleCol = beatShot ? 0xB8FFFFFFu : 0x38D8FFFFu;
			vfx.Particles().SpawnDirectional(muzzleX, muzzleY, aimX_, aimY_, 0.42f, beatShot ? 10 : 5, 2.5f, 7.5f, 0.24f, muzzleCol, 1, 4.2f);

			const int deg = chordDegree_ + (beatShot ? 7 : 4);
			const music::MidiNote shotNote = music::DegreeToMidi(activeKey_, deg, 5);
			const uint8_t shotVel = beatShot ? 86u : 52u;
			audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, shotNote, shotVel, 1u, music::GridDivision::Sixteenth);
		}

		// 4. Beat-synced spawning driven by telemetry.globalStep (with fallback step timer if audio is offline)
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

		// 6. Update projectiles & hit detection vs Shards and Harmonic Cores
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
				std::abs(p.x) > kArenaHalfW + 1.5f ||
				std::abs(p.y) > kArenaHalfH + 1.5f) {
				p.active = false;
				continue;
			}

			bool hitSomething = false;
			for (HarmonicCore& c : cores_) {
				if (!c.active) {
					continue;
				}
				if (PointSegmentDistSq(c.x, c.y, prevX, prevY, p.x, p.y) <= kCoreHitRadius * kCoreHitRadius) {
					c.hp -= p.damage;
					c.hitFlash = 0.14f;
					hitSomething = true;
					vfx.Particles().SpawnBurst(p.x, p.y, 12, 2.0f, 7.0f, 0.30f, 0x88FFFFFFu, 1, 3.6f);

					if (c.hp <= 0) {
						c.active = false;
						AddCombo(6);
						shakeTimer_ = 0.25f;
						shakeMagnitude_ = 0.22f;
						vfx.Particles().SpawnBurst(c.x, c.y, 72, 2.5f, 13.5f, 0.85f, 0x48FFFFFFu, 2, 2.6f);
						vfx.Particles().SpawnBurst(c.x, c.y, 48, 2.0f, 10.5f, 0.72f, 0xFF66E0FFu, 2, 2.8f);
						chordDegree_ = (chordDegree_ + 1) % 6;
						audio_.SetChordDegree(chordDegree_);
						audio_.TriggerQuantizedArpBurst(8, music::GridDivision::Sixteenth);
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
					vfx.Particles().SpawnBurst(p.x, p.y, 10, 2.0f, 6.5f, 0.26f, 0xFF9044FFu, 1, 3.8f);
					if (s.hp <= 0) {
						s.active = false;
						AddCombo(1);
						vfx.Particles().SpawnBurst(s.x, s.y, 28, 2.0f, 9.0f, 0.48f, 0xFF5538FFu, 2, 3.0f);
					}
					break;
				}
			}

			if (hitSomething) {
				p.active = false;
			}
		}

		// 7. Update Melodic Orbs
		for (MelodicOrb& orb : orbs_) {
			if (!orb.active) {
				continue;
			}
			orb.x += orb.vx * clampedDt;
			orb.y -= scrollSpeed * clampedDt;
			orb.spin += 3.2f * clampedDt;

			if (orb.x < -kArenaHalfW + 0.6f || orb.x > kArenaHalfW - 0.6f) {
				orb.vx = -orb.vx;
			}
			if (orb.y < kDespawnY) {
				orb.active = false;
				continue;
			}

			if (DistSq(playerX_, playerY_, orb.x, orb.y) <= kOrbCollectRadius * kOrbCollectRadius) {
				orb.active = false;
				AddCombo(1);
				vfx.Particles().SpawnBurst(orb.x, orb.y, 20, 2.0f, 7.5f, 0.42f, 0x44FFCCFFu, 2, 3.4f);
				const music::MidiNote note = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset, 5);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, note, 98u, 2u, music::GridDivision::Sixteenth);
			}
		}

		// 8. Update Rhythm Gates
		for (RhythmGate& gate : gates_) {
			if (!gate.active) {
				continue;
			}
			const float prevY = gate.y;
			gate.y -= scrollSpeed * clampedDt;
			if (gate.y < kDespawnY) {
				gate.active = false;
				continue;
			}

			const float leftPylonX = gate.centerX - gate.gapHalfW;
			const float rightPylonX = gate.centerX + gate.gapHalfW;
			const float pylonHitR = kPlayerRadius + kPylonHitRadius;

			if (!gate.hitPylon &&
				(DistSq(playerX_, playerY_, leftPylonX, gate.y) <= pylonHitR * pylonHitR ||
				 DistSq(playerX_, playerY_, rightPylonX, gate.y) <= pylonHitR * pylonHitR)) {
				gate.hitPylon = true;
				ApplyDamage(vfx);
			}

			if (!gate.cleared && !gate.hitPylon && prevY >= playerY_ && gate.y < playerY_) {
				if (std::abs(playerX_ - gate.centerX) <= (gate.gapHalfW - 0.25f)) {
					gate.cleared = true;
					AddCombo(4);
					beatDashFlash_ = std::max(beatDashFlash_, 0.55f);
					vfx.Particles().SpawnBurst(gate.centerX, playerY_, 48, 3.0f, 11.5f, 0.58f, 0x38FFEAFFu, 2, 2.8f);
					audio_.TriggerQuantizedChordStab(chordDegree_, music::GridDivision::Eighth);
				}
			}
		}

		// 9. Update Hazard Shards (Direct hit + Graze halo)
		for (HazardShard& s : shards_) {
			if (!s.active) {
				continue;
			}
			s.x += s.vx * clampedDt;
			s.y -= scrollSpeed * 1.12f * clampedDt;
			s.rot += s.rotSpeed * clampedDt;

			if (s.x < -kArenaHalfW + 0.5f || s.x > kArenaHalfW - 0.5f) {
				s.vx = -s.vx;
			}
			if (s.y < kDespawnY) {
				s.active = false;
				continue;
			}

			const float dSq = DistSq(playerX_, playerY_, s.x, s.y);
			const float hitR = kPlayerRadius + kShardHitRadius;
			if (dSq <= hitR * hitR) {
				if (dashTimer_ > 0.0f && dashBeatSynced_) {
					// Beat-synced dash shatters shards cleanly
					s.active = false;
					AddCombo(2);
					vfx.Particles().SpawnBurst(s.x, s.y, 24, 2.5f, 9.0f, 0.45f, 0xFF8844FFu, 2, 3.0f);
				} else {
					s.active = false;
					ApplyDamage(vfx);
				}
				continue;
			}

			if (!s.grazed && dSq <= kShardGrazeRadius * kShardGrazeRadius) {
				s.grazed = true;
				AddCombo(2);
				vfx.Particles().SpawnBurst((playerX_ + s.x) * 0.5f, (playerY_ + s.y) * 0.5f, 18, 2.0f, 8.0f, 0.36f, 0xFFE66DFFu, 1, 3.8f);
				audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 82u, 1u, music::GridDivision::Sixteenth);
				const music::MidiNote sparkle = music::DegreeToMidi(activeKey_, chordDegree_ + 9, 6);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, sparkle, 68u, 1u, music::GridDivision::Sixteenth);
			}
		}

		// 10. Update Harmonic Cores (Solid 3D Blinn-Phong targets)
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			c.y -= scrollSpeed * 0.56f * clampedDt;
			c.rotX += 1.15f * clampedDt;
			c.rotY += 1.45f * clampedDt;
			c.hitFlash = std::max(0.0f, c.hitFlash - clampedDt);

			if (c.y < kDespawnY) {
				c.active = false;
				continue;
			}

			const float hitR = kPlayerRadius + kCoreHitRadius;
			if (DistSq(playerX_, playerY_, c.x, c.y) <= hitR * hitR) {
				if (dashTimer_ > 0.0f) {
					// Dashing through a Harmonic Core shatters it!
					c.active = false;
					AddCombo(6);
					beatDashFlash_ = 0.75f;
					shakeTimer_ = 0.25f;
					shakeMagnitude_ = 0.24f;
					vfx.Particles().SpawnBurst(c.x, c.y, 76, 3.0f, 14.0f, 0.88f, 0xFF66E8FFu, 2, 2.6f);
					chordDegree_ = (chordDegree_ + 1) % 6;
					audio_.SetChordDegree(chordDegree_);
					audio_.TriggerQuantizedArpBurst(8, music::GridDivision::Sixteenth);
				} else {
					ApplyDamage(vfx);
				}
			}
		}
	}

	void ArenaGame::OnBeatStep(uint64_t step, VfxRenderer& /*vfx*/) noexcept {
		const uint64_t stepInBar = step & 15ull;

		// Rhythmic lines/arcs of Melodic Orbs
		if (stepInBar == 0ull || stepInBar == 4ull || stepInBar == 8ull || stepInBar == 12ull) {
			++orbWavePhase_;
			const float arcX = std::sin(static_cast<float>(orbWavePhase_) * 0.72f) * (kArenaHalfW - 2.6f);
			const int noteOffset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_) % kOrbMelodyOffsets.size()];
			SpawnOrb(arcX, kSpawnY, 0.0f, noteOffset);
		}

		// Rhythm Gate every 16 steps (every bar, alternating sides smoothly)
		if (stepInBar == 2ull) {
			const float maxGateCenter = kArenaHalfW - 2.9f;
			const float centerX = (NextRand01() * 2.0f - 1.0f) * maxGateCenter;
			SpawnGate(centerX, kSpawnY, 1.65f);
		}

		// Hazard Shards synced to off-beats; density scales slightly with active intensity layer
		const bool spawnPrimaryShard = (stepInBar == 3ull || stepInBar == 11ull);
		const bool spawnExtraShard = (activeLayer_ >= 2u && stepInBar == 7ull) ||
									 (activeLayer_ >= 3u && stepInBar == 15ull);
		if (spawnPrimaryShard || spawnExtraShard) {
			const float x = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.2f);
			const float drift = (activeLayer_ >= 2u) ? ((NextRand01() - 0.5f) * 2.4f) : 0.0f;
			const float spin = (NextRand01() > 0.5f ? 1.0f : -1.0f) * (2.2f + NextRand01() * 2.0f);
			SpawnShard(x, kSpawnY, drift, spin);
		}

		// Solid 3D Harmonic Cores on major phrase boundaries
		if ((step % 24ull) == 8ull) {
			int activeCoreCount = 0;
			for (const HarmonicCore& c : cores_) {
				if (c.active) {
					++activeCoreCount;
				}
			}
			if (activeCoreCount < 3) {
				const float x = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.4f);
				const bool octa = ((step / 24ull) % 2ull) == 1ull;
				const int hp = 4 + static_cast<int>(activeLayer_ >= 3u ? 1 : 0);
				SpawnCore(x, kSpawnY + 0.35f, octa, hp);
			}
		}
	}

	void ArenaGame::SpawnProjectile(float x, float y, float dirX, float dirY, bool beatSynced) noexcept {
		for (Projectile& p : projectiles_) {
			if (!p.active) {
				const float speed = beatSynced ? 28.0f : 23.0f;
				p.x = x;
				p.y = y;
				p.vx = dirX * speed;
				p.vy = dirY * speed;
				p.life = 1.4f;
				p.damage = beatSynced ? 2 : 1;
				p.beatSynced = beatSynced;
				p.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnOrb(float x, float y, float vx, int scaleOffset) noexcept {
		for (MelodicOrb& o : orbs_) {
			if (!o.active) {
				o.x = x;
				o.y = y;
				o.vx = vx;
				o.spin = 0.0f;
				o.scaleOffset = scaleOffset;
				o.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnGate(float centerX, float y, float gapHalfW) noexcept {
		for (RhythmGate& g : gates_) {
			if (!g.active) {
				g.centerX = centerX;
				g.y = y;
				g.gapHalfW = gapHalfW;
				g.cleared = false;
				g.hitPylon = false;
				g.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnShard(float x, float y, float vx, float rotSpeed) noexcept {
		for (HazardShard& s : shards_) {
			if (!s.active) {
				s.x = x;
				s.y = y;
				s.vx = vx;
				s.rot = 0.0f;
				s.rotSpeed = rotSpeed;
				s.hp = 2;
				s.grazed = false;
				s.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnCore(float x, float y, bool octahedron, int hp) noexcept {
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				c.x = x;
				c.y = y;
				c.rotX = 0.3f;
				c.rotY = 0.5f;
				c.hp = hp;
				c.maxHp = hp;
				c.isOctahedron = octahedron;
				c.hitFlash = 0.0f;
				c.active = true;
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
		vfx.BeginFrame(fb, db, 0.84f);

		// 2. Non-grid visualizer backdrop (radial oscilloscope ring, tempo streaks, reactive border)
		vfx.RenderBackdrop(fb, telemetry, damageFlash_, beatDashFlash_);

		const float beatDecay = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 3.0f);

		// 3. Wireframe Rhythm Gates (paired pylons + pulsing beam)
		for (const RhythmGate& g : gates_) {
			if (!g.active) {
				continue;
			}
			const float leftX = g.centerX - g.gapHalfW;
			const float rightX = g.centerX + g.gapHalfW;
			const uint32_t pylonCol = g.cleared ? 0x44FFCCFFu : (g.hitPylon ? 0xFF3E6EFFu : 0x38D2FFFFu);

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
				if (vfx.Camera().WorldToScreen(math::Vec3f{ leftX + 0.25f, g.y, 0.0f }, sLeft) &&
					vfx.Camera().WorldToScreen(math::Vec3f{ rightX - 0.25f, g.y, 0.0f }, sRight)) {
					const uint32_t beamCol = LerpColor(0x2890C8FFu, 0x9EFFFFFFu, beatDecay);
					DrawLineClipped(fb, sLeft.x, sLeft.y, sRight.x, sRight.y, beamCol, true);
				}
			}
		}

		// 4. Wireframe Melodic Orbs
		for (const MelodicOrb& o : orbs_) {
			if (!o.active) {
				continue;
			}
			const float s = 1.0f + beatDecay * 0.25f;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ o.x, o.y, 0.0f }),
				math::RotateY(o.spin),
				math::RotateX(0.55f),
				math::Scale(math::Vec3f{ s, s, s }));
			const uint32_t col = LerpColor(0x2EFFB4FFu, 0xCCFFFFFFu, beatDecay * 0.55f);
			vfx.DrawWireframe(fb, vfx.DiamondWire(), model, col, true);
		}

		// 5. Wireframe Hazard Shards
		for (const HazardShard& s : shards_) {
			if (!s.active) {
				continue;
			}
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ s.x, s.y, 0.0f }),
				math::RotateZ(s.rot),
				math::RotateX(s.rot * 0.6f));
			const uint32_t col = s.grazed ? 0xFF9A4AFFu : 0xFF345EFFu;
			vfx.DrawWireframe(fb, vfx.ShardWire(), model, col, true);
		}

		// 6. Wireframe Projectiles (Beat-Pulse Shots)
		for (const Projectile& p : projectiles_) {
			if (!p.active) {
				continue;
			}
			const float angle = std::atan2(p.vy, p.vx) - (kPi * 0.5f);
			const float scale = p.beatSynced ? 1.25f : 0.85f;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ p.x, p.y, 0.0f }),
				math::RotateZ(angle),
				math::Scale(math::Vec3f{ scale, scale, scale }));
			const uint32_t col = p.beatSynced ? 0xA8FFFFFFu : 0x38D4FFFFu;
			vfx.DrawWireframe(fb, vfx.BoltWire(), model, col, true);
		}

		// 7. Dash Afterimages
		for (const DashAfterimage& g : afterimages_) {
			if (!g.active) {
				continue;
			}
			const float fade = 1.0f - (g.age / g.lifetime);
			const uint32_t baseCol = g.beatSynced ? 0x9EFFFFFFu : 0x38C8FFFFu;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ g.x, g.y, 0.0f }),
				math::RotateZ(g.angle),
				math::Scale(math::Vec3f{ 0.75f, 0.75f, 0.75f }));
			vfx.DrawWireframe(fb, vfx.PlayerWire(), model, ScaleColor(baseCol, fade), true);
		}

		// 8. Solid Lit 3D Blinn-Phong Harmonic Cores
		for (const HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			const float baseScale = c.isOctahedron ? 0.78f : 0.96f;
			const float pulseScale = baseScale * (1.0f + beatDecay * 0.14f);
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
				math::RotateY(c.rotY),
				math::RotateX(c.rotX),
				math::Scale(math::Vec3f{ pulseScale, pulseScale, pulseScale }));

			const float flashT = std::clamp(c.hitFlash / 0.14f, 0.0f, 1.0f);
			const math::Vec3f baseRgb = c.isOctahedron
				? math::Vec3f{ 0.95f, 0.25f, 0.85f }
				: math::Vec3f{ 0.20f, 0.88f, 0.95f };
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
		}

		// 9. Solid Lit 3D Blinn-Phong Player Craft + Diegetic Beat Ring & Aim Reticle
		if (!gameOver_) {
			math::Vec3f playerScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ playerX_, playerY_, 0.0f }, playerScreen)) {
				const bool onBeat = IsOnBeatWindow(telemetry.beatPhase);
				const float ringRadius = 26.0f + (1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f)) * 18.0f;
				const uint32_t ringCol = onBeat ? 0x9EFFFFFFu : 0x266A90FFu;
				DrawCircle2D(fb, playerScreen.x, playerScreen.y, ringRadius, 24, ringCol, true);

				// Subtle twin-stick aim reticle
				math::Vec3f aimScreen{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ playerX_ + aimX_ * 2.1f, playerY_ + aimY_ * 2.1f, 0.0f }, aimScreen)) {
					DrawDiamond2D(fb, static_cast<int>(aimScreen.x), static_cast<int>(aimScreen.y), 5, onBeat ? 0xC8FFFFFFu : 0x389EC8FFu, true);
				}
			}

			// Blink gently during invulnerability frames
			const bool blinkHide = (invulnTimer_ > 0.0f) && (dashTimer_ <= 0.0f) && (static_cast<int>(elapsedSeconds * 18.0f) % 2 == 0);
			if (!blinkHide) {
				const float bankAngle = std::clamp(-playerVx_ * 0.032f, -0.42f, 0.42f);
				const math::Mat4f playerModel = mul(
					math::Translate(math::Vec3f{ playerX_, playerY_, 0.0f }),
					math::RotateZ(playerAngle_),
					math::RotateY(bankAngle),
					math::Scale(math::Vec3f{ 0.78f, 0.78f, 0.78f }));

				const math::Vec3f hullRgb = (dashTimer_ > 0.0f)
					? math::Vec3f{ 0.65f, 0.98f, 1.0f }
					: math::Vec3f{ 0.18f, 0.78f, 0.98f };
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

		// 11. Minimal geometric HUD (no font engine)
		RenderHud(fb, telemetry, elapsedSeconds);
	}

	void ArenaGame::RenderHud(Framebuffer& fb, const audio::AudioTelemetry& telemetry, float elapsedSeconds) const noexcept {
		const int w = fb.Width();
		const int h = fb.Height();

		// Top-left: 4 shield diamond pips
		for (int i = 0; i < kMaxShields; ++i) {
			const int px = 34 + i * 28;
			const int py = 28;
			const bool lit = (i < shields_);
			const uint32_t col = lit ? 0x62E8FFFFu : 0x26384EFFu;
			DrawDiamond2D(fb, px, py, 9, col, lit);
			if (lit) {
				DrawDiamond2D(fb, px, py, 5, 0xC8FFFFFFu, true);
			}
		}

		// Bottom edge: 5-segment Audio Layer / Combo meter (Layers 0..4)
		const int meterMarginX = 48;
		const int meterW = w - meterMarginX * 2;
		const int segGap = 8;
		const int segW = (meterW - segGap * 4) / 5;
		const int meterY = h - 36;
		const int meterH = 8;
		const float tierProgress = ComboProgressInTier(combo_);

		for (int seg = 0; seg < 5; ++seg) {
			const int sx = meterMarginX + seg * (segW + segGap);
			const uint32_t segColor = LayerAccentColor(static_cast<uint8_t>(seg));

			DrawRectOutline2D(fb, sx, meterY, segW, meterH, 0x263850FFu);

			if (seg < static_cast<int>(activeLayer_)) {
				FillRect2D(fb, sx + 1, meterY + 1, segW - 2, meterH - 2, segColor);
			} else if (seg == static_cast<int>(activeLayer_)) {
				const int fillW = static_cast<int>(static_cast<float>(segW - 2) * tierProgress);
				if (fillW > 0) {
					FillRect2D(fb, sx + 1, meterY + 1, fillW, meterH - 2, segColor);
				}
				// Subtle active-tier indicator bar
				FillRect2D(fb, sx + 1, meterY + 1, std::min(4, segW - 2), meterH - 2, 0xE0FFFFFFu);
			}
		}

		// Bottom-most edge: 16-step beat progress ticks
		const int stepY = h - 16;
		const int cellW = meterW / 16;
		for (int step = 0; step < 16; ++step) {
			const int x0 = meterMarginX + step * cellW + 3;
			const int x1 = meterMarginX + (step + 1) * cellW - 3;
			const bool isCurrent = (static_cast<uint8_t>(step) == telemetry.stepInBar);
			const bool isQuarter = (step % 4) == 0;
			const uint32_t col = isCurrent ? 0xFFFFFFFFu : (isQuarter ? 0x3878AAFFu : 0x1E2C42FFu);
			DrawLineClipped(fb, static_cast<float>(x0), static_cast<float>(stepY), static_cast<float>(x1), static_cast<float>(stepY), col, isCurrent);
			if (isCurrent) {
				DrawLineClipped(fb, static_cast<float>(x0), static_cast<float>(stepY - 1), static_cast<float>(x1), static_cast<float>(stepY - 1), col, true);
			}
		}

		// Game Over geometric overlay & pulsing restart prompt
		if (gameOver_) {
			const int cx = w / 2;
			const int cy = h / 2;
			const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 5.0f);
			const uint32_t alertCol = LerpColor(0x9E2448FFu, 0xFF4878FFu, pulse);
			const uint32_t promptCol = LerpColor(0x4A789EFFu, 0xB8F4FFFFu, pulse);

			// Broken-diamond emblem
			DrawDiamond2D(fb, cx, cy - 16, 46, alertCol, true);
			DrawDiamond2D(fb, cx, cy - 16, 36, alertCol, true);
			DrawLineClipped(fb, static_cast<float>(cx - 26), static_cast<float>(cy - 42), static_cast<float>(cx + 26), static_cast<float>(cy + 10), alertCol, true);
			DrawLineClipped(fb, static_cast<float>(cx + 26), static_cast<float>(cy - 42), static_cast<float>(cx - 26), static_cast<float>(cy + 10), alertCol, true);

			// Pulsing geometric play/restart chevron + framing bars
			const int py = cy + 56;
			DrawLineClipped(fb, static_cast<float>(cx - 12), static_cast<float>(py - 12), static_cast<float>(cx + 14), static_cast<float>(py), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx + 14), static_cast<float>(py), static_cast<float>(cx - 12), static_cast<float>(py + 12), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx - 12), static_cast<float>(py + 12), static_cast<float>(cx - 12), static_cast<float>(py - 12), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx - 48), static_cast<float>(py), static_cast<float>(cx - 24), static_cast<float>(py), promptCol, true);
			DrawLineClipped(fb, static_cast<float>(cx + 24), static_cast<float>(py), static_cast<float>(cx + 48), static_cast<float>(py), promptCol, true);
		}
	}

} // namespace game
