#include "game/arena_game.h"

#include "math/transform.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;
		constexpr float kPlayerMarginX = 0.72f;
		constexpr float kPlayerMarginY = 0.85f;
		constexpr float kSpawnY = kArenaHalfH + 1.05f;
		constexpr float kDespawnY = -kArenaHalfH - 1.5f;

		constexpr float kPlayerRadius = 0.44f;
		constexpr float kOrbCollectRadius = 0.90f;
		constexpr float kShardHitRadius = 0.48f;
		constexpr float kShardGrazeRadius = 1.44f;
		constexpr float kCoreHitRadius = 0.90f;
		constexpr float kPylonHitRadius = 0.48f;

		constexpr std::array<int, 5> kOrbMelodyOffsets = { 0, 2, 4, 6, 7 };
		constexpr std::array<int, 6> kCoreHitOffsets = { 0, 2, 4, 7, 9, 11 };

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

	} // namespace

	ArenaGame::ArenaGame(audio::AudioEngine& audioEngine) noexcept
		: audio_(audioEngine) {
		SyncAudioLayer();
	}

	void ArenaGame::Reset(VfxRenderer& vfx) noexcept {
		playerX_ = 0.0f;
		playerY_ = -4.8f;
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
		phraseCenterX_ = 0.0f;
		phraseDir_ = 1.0f;
		coreHitMelodyStep_ = 0;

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
		vfx.TriggerRailFlash(0xFF2848FFu, 1.0f);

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

		// 2. Player movement, Beat-Dash, and Aiming (clamped cleanly inside 3:4 corridor)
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
			audio_.TriggerDashWhoosh(dashBeatSynced_);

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

		if (dashTimer_ > 0.0f) {
			dashTimer_ = std::max(0.0f, dashTimer_ - clampedDt);
			const float dashSpeed = dashBeatSynced_ ? 30.0f : 23.5f;
			playerVx_ = dashDirX_ * dashSpeed;
			playerVy_ = dashDirY_ * dashSpeed;

			afterimageAccum_ += clampedDt;
			if (afterimageAccum_ >= 0.032f) {
				afterimageAccum_ -= 0.032f;
				SpawnAfterimage(playerX_, playerY_, playerAngle_, dashBeatSynced_);
			}
		} else {
			constexpr float kAccel = 60.0f;
			constexpr float kDamping = 7.4f;
			playerVx_ += input.moveX * kAccel * clampedDt;
			playerVy_ += input.moveY * kAccel * clampedDt;
			const float damp = std::exp(-kDamping * clampedDt);
			playerVx_ *= damp;
			playerVy_ *= damp;
		}

		playerX_ = std::clamp(playerX_ + playerVx_ * clampedDt, -kArenaHalfW + kPlayerMarginX, kArenaHalfW - kPlayerMarginX);
		playerY_ = std::clamp(playerY_ + playerVy_ * clampedDt, -kArenaHalfH + kPlayerMarginY, kArenaHalfH - kPlayerMarginY);

		// 3. Beat-Pulse Shot (SILENT on empty trigger; musical payoff occurs strictly on impacts/shatters)
		if (input.fireHeld && shootCooldown_ <= 0.0f) {
			const bool beatShot = onBeat;
			shootCooldown_ = 0.145f;
			const float muzzleX = playerX_ + aimX_ * 0.72f;
			const float muzzleY = playerY_ + aimY_ * 0.72f;
			SpawnProjectile(muzzleX, muzzleY, aimX_, aimY_, beatShot);

			const uint32_t muzzleCol = beatShot ? 0xB8FFFFFFu : 0x38D8FFFFu;
			vfx.Particles().SpawnDirectional(muzzleX, muzzleY, aimX_, aimY_, 0.42f, beatShot ? 10 : 5, 2.5f, 7.5f, 0.24f, muzzleCol, 1, 4.2f);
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

		// 6. Update projectiles & hit detection vs Solid 3D Harmonic Cores and Hazard Shards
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
				if (PointSegmentDistSq(c.x, c.y, prevX, prevY, p.x, p.y) <= kCoreHitRadius * kCoreHitRadius) {
					c.hp -= p.damage;
					c.hitFlash = 0.14f;
					hitSomething = true;
					vfx.Particles().SpawnBurst(p.x, p.y, 14, 2.0f, 7.5f, 0.30f, 0x98FFFFFFu, 1, 3.6f);

					if (c.hp <= 0) {
						c.active = false;
						AddCombo(6);
						shakeTimer_ = 0.28f;
						shakeMagnitude_ = 0.25f;
						vfx.Particles().SpawnBurst(c.x, c.y, 84, 2.5f, 14.5f, 0.90f, 0x48FFFFFFu, 2, 2.5f);
						vfx.Particles().SpawnBurst(c.x, c.y, 56, 2.0f, 11.0f, 0.78f, 0xFF66E0FFu, 2, 2.7f);
						vfx.SpawnShockwave(c.x, c.y, 0xFF58E8FFu);
						vfx.TriggerRailFlash(0xFF58E8FFu, 0.95f);
						vfx.TriggerWingFlashWave(0xFF58E8FFu);
						chordDegree_ = (chordDegree_ + 1) % 6;
						audio_.SetChordDegree(chordDegree_);
						audio_.TriggerQuantizedArpBurst(8, music::GridDivision::Sixteenth);
					} else {
						// Hit-only quantized rhythmic synth pluck on core impact
						const int offset = kCoreHitOffsets[coreHitMelodyStep_ % kCoreHitOffsets.size()];
						++coreHitMelodyStep_;
						const music::MidiNote hitNote = music::DegreeToMidi(activeKey_, chordDegree_ + offset, 5);
						const uint8_t hitVel = p.beatSynced ? 104u : 84u;
						audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, hitNote, hitVel, 1u, music::GridDivision::Sixteenth);
						vfx.TriggerRailFlash(0x48F0FFFFu, 0.35f);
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
						vfx.Particles().SpawnBurst(s.x, s.y, 32, 2.0f, 9.5f, 0.50f, 0xFF3448FFu, 2, 3.0f);
						// Subtle short quantized percussion tick on shard shatter (zero melodic spam)
						audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 64u, 1u, music::GridDivision::Sixteenth);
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
				orb.x = std::clamp(orb.x, -kArenaHalfW + 0.6f, kArenaHalfW - 0.6f);
			}
			if (orb.y < kDespawnY) {
				orb.active = false;
				continue;
			}

			if (DistSq(playerX_, playerY_, orb.x, orb.y) <= kOrbCollectRadius * kOrbCollectRadius) {
				orb.active = false;
				AddCombo(1);
				vfx.Particles().SpawnBurst(orb.x, orb.y, 22, 2.0f, 7.5f, 0.42f, 0x28F4FFFFu, 2, 3.4f);
				vfx.TriggerRailFlash(0x28F4FFFFu, 0.35f);
				const music::MidiNote note = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset, 5);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, note, 98u, 2u, music::GridDivision::Sixteenth);
			}
		}

		// 8. Update Chord Gates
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
				if (std::abs(playerX_ - gate.centerX) <= (gate.gapHalfW - 0.20f)) {
					gate.cleared = true;
					AddCombo(4);
					beatDashFlash_ = std::max(beatDashFlash_, 0.65f);
					vfx.Particles().SpawnBurst(gate.centerX, playerY_, 54, 3.0f, 12.0f, 0.62f, 0xFF48D4FFu, 2, 2.7f);
					vfx.Particles().SpawnBurst(gate.centerX, playerY_, 28, 2.0f, 9.0f, 0.50f, 0xFFD850FFu, 2, 2.9f);
					vfx.TriggerRailFlash(0xFFD850FFu, 0.90f);
					vfx.TriggerWingFlashWave(0xFF48D4FFu);
					chordDegree_ = (chordDegree_ + 1) % 6;
					audio_.SetChordDegree(chordDegree_);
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

			if (s.x < -kArenaHalfW + 0.55f || s.x > kArenaHalfW - 0.55f) {
				s.vx = -s.vx;
				s.x = std::clamp(s.x, -kArenaHalfW + 0.55f, kArenaHalfW - 0.55f);
			}
			if (s.y < kDespawnY) {
				s.active = false;
				continue;
			}

			const float dSq = DistSq(playerX_, playerY_, s.x, s.y);
			const float hitR = kPlayerRadius + kShardHitRadius;
			if (dSq <= hitR * hitR) {
				if (dashTimer_ > 0.0f && dashBeatSynced_) {
					s.active = false;
					AddCombo(2);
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
				vfx.Particles().SpawnBurst((playerX_ + s.x) * 0.5f, (playerY_ + s.y) * 0.5f, 20, 2.5f, 8.5f, 0.36f, 0xFFF8E8FFu, 1, 3.8f);
				// Crisp quantized metallic hi-hat/percussion accent on close graze
				audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 86u, 1u, music::GridDivision::Sixteenth);
			}
		}

		// 10. Update Solid 3D Harmonic Cores
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			c.y -= scrollSpeed * 0.42f * clampedDt;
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
					c.active = false;
					AddCombo(6);
					beatDashFlash_ = 0.80f;
					shakeTimer_ = 0.28f;
					shakeMagnitude_ = 0.25f;
					vfx.Particles().SpawnBurst(c.x, c.y, 84, 3.0f, 14.5f, 0.90f, 0xFF66E8FFu, 2, 2.5f);
					vfx.SpawnShockwave(c.x, c.y, 0xFF58E8FFu);
					vfx.TriggerRailFlash(0xFF58E8FFu, 0.95f);
					vfx.TriggerWingFlashWave(0xFF58E8FFu);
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
		const uint64_t cycleBar = (step / 16ull) % 4ull;

		// Count active entities to enforce clean 3:4 corridor readability caps
		int activeOrbs = 0;
		for (const MelodicOrb& o : orbs_) {
			if (o.active) {
				++activeOrbs;
			}
		}
		int activeGates = 0;
		for (const RhythmGate& g : gates_) {
			if (g.active) {
				++activeGates;
			}
		}
		int activeShards = 0;
		for (const HazardShard& s : shards_) {
			if (s.active) {
				++activeShards;
			}
		}
		int activeCores = 0;
		for (const HarmonicCore& c : cores_) {
			if (c.active) {
				++activeCores;
			}
		}

		const int shardCap = (activeLayer_ >= 4u) ? 5 : ((activeLayer_ >= 2u) ? 4 : 3);

		// Choose phrase anchor & arc direction at each bar boundary
		if (stepInBar == 0ull) {
			phraseCenterX_ = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.6f);
			phraseDir_ = (phraseCenterX_ >= 0.0f) ? -1.0f : 1.0f;
		}

		// Structured 4-bar musical phrasing with intentional breathing room (steps 10..15 clear)
		switch (cycleBar) {
		case 0ull: {
			// Bar 0: 4-orb melodic arc + sparse counter-side hazard shard
			if ((stepInBar == 0ull || stepInBar == 3ull || stepInBar == 6ull || stepInBar == 9ull) &&
				activeOrbs < 8) {
				const int idx = static_cast<int>(stepInBar / 3ull);
				const float arcX = std::clamp(
					phraseCenterX_ + phraseDir_ * static_cast<float>(idx) * 1.15f,
					-kArenaHalfW + 1.05f,
					kArenaHalfW - 1.05f);
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(arcX, kSpawnY, 0.0f, offset);
			}
			if (stepInBar == 4ull && activeShards < shardCap) {
				const float sx = std::clamp(-phraseCenterX_, -kArenaHalfW + 1.0f, kArenaHalfW - 1.0f);
				const float spin = (NextRand01() > 0.5f ? 1.0f : -1.0f) * 2.6f;
				SpawnShard(sx, kSpawnY, 0.0f, spin);
			}
			if (stepInBar == 10ull && activeLayer_ >= 2u && activeShards < shardCap) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.1f);
				SpawnShard(sx, kSpawnY, (NextRand01() - 0.5f) * 1.6f, -3.0f);
			}
			break;
		}

		case 1ull: {
			// Bar 1: Wide Chord Gate at bar start + off-beat hazard after beat 2
			if (stepInBar == 0ull && activeGates < 1) {
				const float maxGateCenter = kArenaHalfW - 2.55f;
				const float centerX = (NextRand01() * 2.0f - 1.0f) * maxGateCenter;
				SpawnGate(centerX, kSpawnY, 1.90f);
			}
			if ((stepInBar == 8ull || (stepInBar == 10ull && activeLayer_ >= 3u)) && activeShards < shardCap) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.1f);
				const float drift = (activeLayer_ >= 2u) ? ((NextRand01() - 0.5f) * 1.8f) : 0.0f;
				SpawnShard(sx, kSpawnY, drift, 2.8f);
			}
			break;
		}

		case 2ull: {
			// Bar 2: Clean 3-orb melodic line + 1-2 tactical hazard shards
			if ((stepInBar == 0ull || stepInBar == 3ull || stepInBar == 6ull) && activeOrbs < 8) {
				const int idx = static_cast<int>(stepInBar / 3ull);
				const float x = std::clamp(
					phraseCenterX_ + phraseDir_ * static_cast<float>(idx) * 1.35f,
					-kArenaHalfW + 1.05f,
					kArenaHalfW - 1.05f);
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(x, kSpawnY, 0.0f, offset);
			}
			if ((stepInBar == 4ull || stepInBar == 9ull) && activeShards < shardCap) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.1f);
				const float drift = (activeLayer_ >= 3u) ? ((NextRand01() - 0.5f) * 2.0f) : 0.0f;
				SpawnShard(sx, kSpawnY, drift, -3.1f);
			}
			break;
		}

		case 3ull:
		default: {
			// Bar 3: Rare high-significance Solid 3D Harmonic Core + generous breathing room
			if (stepInBar == 0ull && activeCores < 1) {
				const float cx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.3f);
				const bool octa = ((step / 64ull) % 2ull) == 1ull;
				const int hp = (activeLayer_ >= 3u) ? 7 : 5;
				SpawnCore(cx, kSpawnY + 0.35f, octa, hp);
			}
			if (stepInBar == 6ull && activeLayer_ >= 4u && activeShards < shardCap) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.2f);
				SpawnShard(sx, kSpawnY, 0.0f, 3.2f);
			}
			break;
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

		// 2. Full-height FFT visualizer wings, reactive depth corridor & glowing 3:4 rails
		vfx.RenderBackdrop(fb, telemetry, damageFlash_, beatDashFlash_);

		const float beatDecay = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 3.0f);
		const LayerPalette pal = vfx.CurrentPalette();

		// 3. Chord Gates (Distinct neon magenta/gold pylons + multi-strand glowing beam)
		for (const RhythmGate& g : gates_) {
			if (!g.active) {
				continue;
			}
			const float leftX = g.centerX - g.gapHalfW;
			const float rightX = g.centerX + g.gapHalfW;
			const uint32_t pylonCol = g.cleared
				? 0x44FFCCFFu
				: (g.hitPylon ? 0xFF2848FFu : LerpColor(0xFF34B8FFu, 0xFFD850FFu, 0.35f + 0.45f * beatDecay));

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
					const uint32_t coreBeam = LerpColor(0xFFD850FFu, 0xFFFFFFFFu, beatDecay);
					const uint32_t auraBeam = LerpColor(0xD828A8FFu, 0xFF58D8FFu, beatDecay);
					DrawLineClipped(fb, sLeft.x, sLeft.y, sRight.x, sRight.y, coreBeam, true);
					DrawLineClipped(fb, sLeft.x, sLeft.y - 2.0f, sRight.x, sRight.y - 2.0f, auraBeam, true);
					DrawLineClipped(fb, sLeft.x, sLeft.y + 2.0f, sRight.x, sRight.y + 2.0f, auraBeam, true);
				}
			}
		}

		// 4. Melodic Orbs (Bright cyan wireframe diamonds)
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
			const uint32_t col = LerpColor(0x28F4FFFFu, 0xE0FFFFFFu, beatDecay * 0.50f);
			vfx.DrawWireframe(fb, vfx.DiamondWire(), model, col, true);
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
			const uint32_t col = p.beatSynced ? 0xB8FFFFFFu : pal.peak;
			vfx.DrawWireframe(fb, vfx.BoltWire(), model, col, true);
		}

		// 7. Dash Afterimages
		for (const DashAfterimage& g : afterimages_) {
			if (!g.active) {
				continue;
			}
			const float fade = 1.0f - (g.age / g.lifetime);
			const uint32_t baseCol = g.beatSynced ? 0xB8FFFFFFu : pal.primary;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ g.x, g.y, 0.0f }),
				math::RotateZ(g.angle),
				math::Scale(math::Vec3f{ 0.75f, 0.75f, 0.75f }));
			vfx.DrawWireframe(fb, vfx.PlayerWire(), model, ScaleColor(baseCol, fade), true);
		}

		// 8. Solid Lit 3D Blinn-Phong Harmonic Cores + Visible Wireframe Lock/Health Ring
		for (const HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			const float baseScale = c.isOctahedron ? 0.84f : 1.02f;
			const float pulseScale = baseScale * (1.0f + beatDecay * 0.14f);
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
				math::RotateY(c.rotY),
				math::RotateX(c.rotX),
				math::Scale(math::Vec3f{ pulseScale, pulseScale, pulseScale }));

			const float flashT = std::clamp(c.hitFlash / 0.14f, 0.0f, 1.0f);
			const math::Vec3f baseRgb = c.isOctahedron
				? math::Vec3f{ 0.95f, 0.25f, 0.85f }
				: math::Vec3f{ 0.22f, 0.90f, 0.98f };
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

			// Visible wireframe lock/health ring around the solid 3D core
			math::Vec3f coreScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ c.x, c.y, 0.0f }, coreScreen)) {
				const int totalSegs = std::max(1, c.maxHp);
				const float ringR = 38.0f + beatDecay * 5.0f;
				const float segStep = kTwoPi / static_cast<float>(totalSegs);
				const uint32_t activeSegCol = (flashT > 0.1f) ? 0xFFFFFFFFu : 0xFFE46CFFu;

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
									0xFF58E8FFu,
									true);
				}
			}
		}

		// 9. Solid Lit 3D Blinn-Phong Player Craft + Diegetic Beat Ring & Aim Reticle
		if (!gameOver_) {
			math::Vec3f playerScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ playerX_, playerY_, 0.0f }, playerScreen)) {
				const bool onBeat = IsOnBeatWindow(telemetry.beatPhase);
				const float ringRadius = 24.0f + (1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f)) * 16.0f;
				const uint32_t ringCol = onBeat ? 0xB0FFFFFFu : ScaleColor(pal.primary, 0.72f);
				DrawCircle2D(fb, playerScreen.x, playerScreen.y, ringRadius, 24, ringCol, true);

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
					math::Scale(math::Vec3f{ 0.78f, 0.78f, 0.78f }));

				const math::Vec3f hullRgb = (dashTimer_ > 0.0f)
					? math::Vec3f{ 0.72f, 0.98f, 1.0f }
					: math::Vec3f{ 0.22f, 0.82f, 0.98f };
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

		// 11. Minimal geometric HUD framed inside the 3:4 corridor
		RenderHud(fb, vfx, telemetry, elapsedSeconds);
	}

	void ArenaGame::RenderHud(Framebuffer& fb,
							  const VfxRenderer& vfx,
							  const audio::AudioTelemetry& telemetry,
							  float elapsedSeconds) const noexcept {
		const LaneRect lane = vfx.CurrentLaneRect();
		const LayerPalette pal = vfx.CurrentPalette();

		// Top-left inside 3:4 corridor: 4 shield diamond pips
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

		// Game Over geometric overlay centered in 3:4 corridor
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
		}
	}

} // namespace game
