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
		constexpr float kShardHitRadius = 0.48f;
		constexpr float kShardGrazeRadius = 1.44f; // Kept generous for rewarding near-misses
		constexpr float kCoreHitRadius = 0.92f;
		constexpr float kBreakdownCoreHitRadius = 1.12f;
		constexpr float kPylonHitRadius = 0.46f;

		constexpr std::array<int, 5> kOrbMelodyOffsets = { 0, 2, 4, 6, 7 };
		constexpr std::array<int, 6> kCoreHitOffsets = { 0, 2, 4, 7, 9, 11 };
		constexpr std::array<int, 4> kGateChordTargets = { 3, 5, 6, 4 };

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
		chordDegree_ = pack.Section(music::SongSection::MainGroove).progression.DegreeAt(0);

		progression_.inBreakdown = false;
		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseNone;
		breakdownFallbackBeats_ = 0.0;
		vfx.SetBreakdownVisualBoost(false);
		vfx.TriggerRailFlash(0x48F8FFFFu, 0.75f);
		ShowBanner(pack.name, 0x48F8FFFFu, 1.8f);
	}

	void ArenaGame::TriggerTestBreakdown(VfxRenderer& vfx) noexcept {
		if (gameOver_) {
			audio_.TriggerBreakdown();
			return;
		}
		if (!progression_.inBreakdown) {
			StartBreakdownRound(vfx);
		} else {
			breakdownSeenInTelemetry_ = false;
			lastBreakdownPhase_ = audio::kBreakdownPhaseTension;
			breakdownFallbackBeats_ = 0.0;
			audio_.TriggerBreakdown();
			vfx.TriggerRailFlash(0xFFE058FFu, 0.9f);
			ShowBanner("20X BREAKDOWN", 0xFFE058FFu, 2.0f);
		}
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

		progression_.Reset();
		UpdateDroneAudio(false, 0, 0.0f);
		droneUpdateAccum_ = 0.0f;

		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseNone;
		breakdownFallbackBeats_ = 0.0;

		bannerText_.fill('\0');
		bannerTimer_ = 0.0f;

		damageFlash_ = 0.0f;
		beatDashFlash_ = 0.0f;
		shakeTimer_ = 0.0f;
		shakeMagnitude_ = 0.0f;
		hasStepBaseline_ = false;
		fallbackStepAccum_ = 0.0;
		orbWavePhase_ = 0;
		phraseCenterX_ = 0.0f;
		phraseDir_ = 1.0f;
		phraseCounter_ = 0;
		nextChoiceGroupId_ = 1;
		coreHitMelodyStep_ = 0;

		projectiles_.fill(Projectile{});
		orbs_.fill(MelodicOrb{});
		gates_.fill(RhythmGate{});
		tunnels_.fill(DroneTunnel{});
		choiceGroups_.fill(ChoiceGroup{});
		shards_.fill(HazardShard{});
		cores_.fill(HarmonicCore{});
		afterimages_.fill(DashAfterimage{});

		vfx.Particles().Clear();
		vfx.Camera().SetShake(0.0f, 0.0f);
		vfx.SetStageAccentPalette(0u);
		vfx.SetBreakdownVisualBoost(false);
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
		if (progression_.OnGateCompleted()) {
			audio_.TriggerTrackEvolution(progression_.trackSection);
			vfx.SetStageAccentPalette(progression_.trackSection);
			vfx.TriggerNextWingMode();
			vfx.SpawnShockwave(0.0f, 0.0f, 0xFF58E8FFu);
			vfx.SpawnShockwave(playerX_, playerY_, 0xFFD850FFu);
			vfx.TriggerRailFlash(0xFFFFFFFFu, 1.0f);
			vfx.TriggerWingFlashWave(0xFFD850FFu);
			ShowBanner("TRACK EVOLVED", 0xFFD850FFu, 2.0f);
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
		if (progression_.inBreakdown) {
			return;
		}
		progression_.StartBreakdown();
		UpdateDroneAudio(false, chordDegree_, 0.0f);
		audio_.TriggerBreakdown();

		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseTension;
		breakdownFallbackBeats_ = 0.0;

		// Pause active track control entities and clear lingering hazards cleanly
		for (RhythmGate& g : gates_) {
			if (g.active) {
				vfx.Particles().SpawnBurst(g.centerX, g.y, 18, 1.5f, 7.0f, 0.4f, 0xFF48D4FFu, 1, 3.2f);
				g.active = false;
			}
		}
		for (DroneTunnel& t : tunnels_) {
			if (t.active) {
				vfx.Particles().SpawnBurst(t.centerX, 0.5f * (t.topY + t.bottomY), 22, 1.5f, 7.5f, 0.45f, 0x48F8FFFFu, 1, 3.2f);
				t.active = false;
			}
		}
		for (HazardShard& s : shards_) {
			if (s.active) {
				vfx.Particles().SpawnBurst(s.x, s.y, 16, 2.0f, 8.0f, 0.4f, 0xFF5868FFu, 1, 3.2f);
				s.active = false;
			}
		}
		for (HarmonicCore& c : cores_) {
			if (c.active) {
				vfx.Particles().SpawnBurst(c.x, c.y, 32, 2.0f, 10.0f, 0.55f, 0xFFE058FFu, 2, 2.8f);
				c.active = false;
			}
		}

		vfx.SetBreakdownVisualBoost(true);
		vfx.TriggerNextWingMode();
		vfx.SpawnShockwave(0.0f, 0.0f, 0xFFE058FFu);
		vfx.TriggerRailFlash(0xFFE058FFu, 1.0f);
		vfx.TriggerWingFlashWave(0xFFE058FFu);
		shakeTimer_ = 0.42f;
		shakeMagnitude_ = 0.32f;
		ShowBanner("20X BREAKDOWN", 0xFFE058FFu, 2.2f);
	}

	void ArenaGame::FinishBreakdownRound(VfxRenderer& vfx) noexcept {
		if (!progression_.inBreakdown) {
			return;
		}
		progression_.FinishBreakdown(250);
		breakdownSeenInTelemetry_ = false;
		lastBreakdownPhase_ = audio::kBreakdownPhaseNone;
		breakdownFallbackBeats_ = 0.0;

		for (HazardShard& s : shards_) {
			if (s.active) {
				vfx.Particles().SpawnBurst(s.x, s.y, 14, 1.5f, 7.0f, 0.35f, 0xFF66E8FFu, 1, 3.2f);
				s.active = false;
			}
		}

		vfx.SetBreakdownVisualBoost(false);
		vfx.TriggerNextWingMode();
		vfx.SpawnShockwave(0.0f, 0.0f, 0x48F8FFFFu);
		vfx.TriggerRailFlash(0x48F8FFFFu, 0.95f);
		vfx.TriggerWingFlashWave(0x48F8FFFFu);
		ShowBanner("BREAKDOWN CLEAR", 0x48F8FFFFu, 2.0f);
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
			progression_.OnShieldDamage();
			progression_.inBreakdown = false;
			UpdateDroneAudio(false, chordDegree_, 0.0f);
			vfx.SetBreakdownVisualBoost(false);
			shakeTimer_ = 0.65f;
			shakeMagnitude_ = 0.55f;
			vfx.Particles().SpawnBurst(playerX_, playerY_, 220, 2.5f, 15.0f, 1.15f, 0xFF3E6EFFu, 2, 2.2f);
			vfx.Particles().SpawnBurst(playerX_, playerY_, 120, 1.5f, 10.0f, 0.90f, 0xFFE080FFu, 2, 2.6f);
			audio_.TriggerFailPulse();
			ShowBanner("SHIELD DOWN", 0xFF2A48FFu, 2.4f);
			return;
		}

		progression_.OnShieldDamage();
		combo_ = std::max(0, (combo_ / 2) - 4);
		SyncAudioLayer();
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
		const float scrollSpeed = ComputeScrollSpeed(effectiveBpm);

		damageFlash_ = std::max(0.0f, damageFlash_ - clampedDt * 2.8f);
		beatDashFlash_ = std::max(0.0f, beatDashFlash_ - clampedDt * 3.2f);
		bannerTimer_ = std::max(0.0f, bannerTimer_ - clampedDt);
		droneUpdateAccum_ += clampedDt;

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

		// Sync 20x Breakdown phase transitions with AudioTelemetry (or BPM fallback when offline)
		if (progression_.inBreakdown) {
			const music::GenrePack& bdPack = music::GetGenrePack(
				audio_.IsAudioReady() ? music::GenreFromIndex(telemetry.activeGenre) : activeGenre_);
			const double tensionBeats = static_cast<double>(bdPack.breakdownTensionBars) * 4.0;
			const double totalBeats = tensionBeats + static_cast<double>(bdPack.breakdownDropBars) * 4.0;

			breakdownFallbackBeats_ += effectiveBpm * (static_cast<double>(clampedDt) / 60.0);
			if (audio_.IsAudioReady()) {
				if (telemetry.breakdownPhase != audio::kBreakdownPhaseNone) {
					breakdownSeenInTelemetry_ = true;
				}
				if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension &&
					telemetry.breakdownPhase == audio::kBreakdownPhaseDrop) {
					vfx.TriggerRailFlash(0xFFE058FFu, 1.0f);
					vfx.SpawnShockwave(0.0f, 0.0f, 0xFFE058FFu);
					ShowBanner("20X DROP!", 0xFFE058FFu, 1.8f);
				}
				if ((breakdownSeenInTelemetry_ && telemetry.breakdownPhase == audio::kBreakdownPhaseNone) ||
					(!breakdownSeenInTelemetry_ && breakdownFallbackBeats_ >= (totalBeats + 2.0))) {
					FinishBreakdownRound(vfx);
				} else if (telemetry.breakdownPhase != audio::kBreakdownPhaseNone) {
					lastBreakdownPhase_ = telemetry.breakdownPhase;
				}
			} else {
				if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension && breakdownFallbackBeats_ >= tensionBeats) {
					lastBreakdownPhase_ = audio::kBreakdownPhaseDrop;
					vfx.TriggerRailFlash(0xFFE058FFu, 1.0f);
					vfx.SpawnShockwave(0.0f, 0.0f, 0xFFE058FFu);
					ShowBanner("20X DROP!", 0xFFE058FFu, 1.8f);
				} else if (breakdownFallbackBeats_ >= totalBeats) {
					FinishBreakdownRound(vfx);
				}
			}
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
			const float muzzleX = playerX_ + aimX_ * 0.61f;
			const float muzzleY = playerY_ + aimY_ * 0.61f;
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

		// 6. Update projectiles & hit detection vs Solid 3D Harmonic/Breakdown Cores and Hazard Shards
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
				const float hitR = c.isBreakdownCore ? kBreakdownCoreHitRadius : kCoreHitRadius;
				if (PointSegmentDistSq(c.x, c.y, prevX, prevY, p.x, p.y) <= hitR * hitR) {
					c.hp -= p.damage;
					c.hitFlash = 0.14f;
					hitSomething = true;
					const uint32_t hitCol = c.isBreakdownCore ? 0xFFE058FFu : 0x98FFFFFFu;
					vfx.Particles().SpawnBurst(p.x, p.y, 14, 2.0f, 7.5f, 0.30f, hitCol, 1, 3.6f);

					if (c.hp <= 0) {
						const bool wasBreakdownCore = c.isBreakdownCore;
						c.active = false;
						AddCombo(6);
						progression_.AddScore(wasBreakdownCore ? 150 : 100);
						const bool meterTriggeredBreakdown = progression_.AdvanceMultiplierProgress(5, wasBreakdownCore ? 100.0f : 28.0f);

						shakeTimer_ = 0.28f;
						shakeMagnitude_ = 0.25f;
						vfx.Particles().SpawnBurst(c.x, c.y, 84, 2.5f, 14.5f, 0.90f, 0x48FFFFFFu, 2, 2.5f);
						vfx.Particles().SpawnBurst(c.x, c.y, 56, 2.0f, 11.0f, 0.78f, wasBreakdownCore ? 0xFFE058FFu : 0xFF66E0FFu, 2, 2.7f);
						vfx.SpawnShockwave(c.x, c.y, wasBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu);
						vfx.TriggerRailFlash(wasBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu, 0.95f);
						vfx.TriggerWingFlashWave(wasBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu);
						chordDegree_ = (chordDegree_ + 1) % 6;
						audio_.SetChordDegree(chordDegree_);
						audio_.TriggerQuantizedArpBurst(8, music::GridDivision::Sixteenth);

						if (wasBreakdownCore || meterTriggeredBreakdown) {
							StartBreakdownRound(vfx);
						}
					} else {
						// Hit-only quantized rhythmic synth pluck on core impact
						const int offset = kCoreHitOffsets[coreHitMelodyStep_ % kCoreHitOffsets.size()];
						++coreHitMelodyStep_;
						const music::MidiNote hitNote = music::DegreeToMidi(activeKey_, chordDegree_ + offset, 5);
						const uint8_t hitVel = p.beatSynced ? 104u : 84u;
						audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, hitNote, hitVel, 1u, music::GridDivision::Sixteenth);
						vfx.TriggerRailFlash(c.isBreakdownCore ? 0xFFE058FFu : 0x48F0FFFFu, 0.35f);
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
						if (progression_.AdvanceMultiplierProgress(1, 5.0f)) {
							StartBreakdownRound(vfx);
						}
						vfx.Particles().SpawnBurst(s.x, s.y, 32, 2.0f, 9.5f, 0.50f, 0xFF3448FFu, 2, 3.0f);
						audio_.TriggerQuantizedNote(music::kDrumChannel, music::kRimshot, 64u, 1u, music::GridDivision::Sixteenth);
					}
					break;
				}
			}

			if (hitSomething) {
				p.active = false;
			}
		}

		// 7. Update Melodic & Breakdown Bonus Orbs
		const float orbSpeedMul = (progression_.inBreakdown && lastBreakdownPhase_ == audio::kBreakdownPhaseDrop) ? 1.38f : 1.0f;
		for (MelodicOrb& orb : orbs_) {
			if (!orb.active) {
				continue;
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

			if (DistSq(playerX_, playerY_, orb.x, orb.y) <= kOrbCollectRadius * kOrbCollectRadius) {
				orb.active = false;
				AddCombo(1);
				progression_.AddScore(orb.isBonusOrb ? 18 : 10);
				MarkChoiceGroupOrbCollected(orb.choiceGroupId);
				if (progression_.AdvanceMultiplierProgress(1, 10.0f)) {
					StartBreakdownRound(vfx);
				}

				const uint32_t orbBurstCol = orb.isBonusOrb ? 0xFFE058FFu : 0x28F4FFFFu;
				vfx.Particles().SpawnBurst(orb.x, orb.y, 22, 2.0f, 7.5f, 0.42f, orbBurstCol, 2, 3.4f);
				vfx.TriggerRailFlash(orbBurstCol, 0.35f);
				const music::MidiNote note = music::DegreeToMidi(activeKey_, chordDegree_ + orb.scaleOffset, 5);
				audio_.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, note, 98u, 2u, music::GridDivision::Sixteenth);
			}
		}

		// 8. Update Chord Progression Gates
		for (RhythmGate& gate : gates_) {
			if (!gate.active) {
				continue;
			}
			const float prevY = gate.y;
			gate.y -= scrollSpeed * clampedDt;
			if (gate.y < kDespawnY) {
				if (!gate.cleared && !gate.missedEvaluated) {
					gate.missedEvaluated = true;
					HandleGateOrTunnelMissed(gate.choiceGroupId);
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
				if (std::abs(playerX_ - gate.centerX) <= (gate.gapHalfW - 0.16f)) {
					gate.cleared = true;
					gate.missedEvaluated = true;
					AddCombo(4);
					progression_.AddScore(50);
					if (progression_.AdvanceMultiplierProgress(3, 18.0f)) {
						StartBreakdownRound(vfx);
					}
					beatDashFlash_ = std::max(beatDashFlash_, 0.65f);
					vfx.Particles().SpawnBurst(gate.centerX, playerY_, 54, 3.0f, 12.0f, 0.62f, 0xFF48D4FFu, 2, 2.7f);
					vfx.Particles().SpawnBurst(gate.centerX, playerY_, 28, 2.0f, 9.0f, 0.50f, 0xFFD850FFu, 2, 2.9f);
					vfx.TriggerRailFlash(0xFFD850FFu, 0.90f);
					vfx.TriggerWingFlashWave(0xFF48D4FFu);
					chordDegree_ = gate.targetChordDegree;
					audio_.SetChordDegree(chordDegree_);
					audio_.TriggerQuantizedChordStab(chordDegree_, music::GridDivision::Eighth);
					HandleGateCompleted(vfx, gate.choiceGroupId);
				}
			}

			if (!gate.cleared && !gate.missedEvaluated && gate.y < (playerY_ - 1.3f)) {
				gate.missedEvaluated = true;
				HandleGateOrTunnelMissed(gate.choiceGroupId);
			}
		}

		// 8B. Update Drone Tunnel Gates (elongated vertical corridors)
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
					ShowBanner("DRONE LOCK", 0x48F8FFFFu, 1.1f);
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

				if (!t.completed && ratio >= 0.65f) {
					t.completed = true;
					t.missedEvaluated = true;
					AddCombo(5);
					progression_.AddScore(75);
					if (progression_.AdvanceMultiplierProgress(4, 22.0f)) {
						StartBreakdownRound(vfx);
					}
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
		const float shardSpeedMul = (progression_.inBreakdown && lastBreakdownPhase_ == audio::kBreakdownPhaseDrop) ? 1.32f : 1.12f;
		for (HazardShard& s : shards_) {
			if (!s.active) {
				continue;
			}
			s.x += s.vx * clampedDt;
			s.y -= scrollSpeed * shardSpeedMul * clampedDt;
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
					if (progression_.AdvanceMultiplierProgress(1, 8.0f)) {
						StartBreakdownRound(vfx);
					}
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
				if (progression_.AdvanceMultiplierProgress(2, 10.0f)) {
					StartBreakdownRound(vfx);
				}
				vfx.Particles().SpawnBurst((playerX_ + s.x) * 0.5f, (playerY_ + s.y) * 0.5f, 20, 2.5f, 8.5f, 0.36f, 0xFFF8E8FFu, 1, 3.8f);
				audio_.TriggerQuantizedNote(music::kDrumChannel, music::kOpenHat, 86u, 1u, music::GridDivision::Sixteenth);
			}
		}

		// 10. Update Solid 3D Harmonic & Armored Breakdown Cores
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			c.y -= scrollSpeed * (c.isBreakdownCore ? 0.36f : 0.42f) * clampedDt;
			c.rotX += 1.15f * clampedDt;
			c.rotY += 1.45f * clampedDt;
			c.hitFlash = std::max(0.0f, c.hitFlash - clampedDt);

			if (c.y < kDespawnY) {
				c.active = false;
				continue;
			}

			const float coreR = c.isBreakdownCore ? kBreakdownCoreHitRadius : kCoreHitRadius;
			const float hitR = kPlayerHitRadius + coreR;
			if (DistSq(playerX_, playerY_, c.x, c.y) <= hitR * hitR) {
				if (dashTimer_ > 0.0f) {
					const bool wasBreakdownCore = c.isBreakdownCore;
					c.active = false;
					AddCombo(6);
					progression_.AddScore(wasBreakdownCore ? 150 : 100);
					const bool meterTriggered = progression_.AdvanceMultiplierProgress(5, wasBreakdownCore ? 100.0f : 28.0f);

					beatDashFlash_ = 0.80f;
					shakeTimer_ = 0.28f;
					shakeMagnitude_ = 0.25f;
					vfx.Particles().SpawnBurst(c.x, c.y, 84, 3.0f, 14.5f, 0.90f, wasBreakdownCore ? 0xFFE058FFu : 0xFF66E8FFu, 2, 2.5f);
					vfx.SpawnShockwave(c.x, c.y, wasBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu);
					vfx.TriggerRailFlash(wasBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu, 0.95f);
					vfx.TriggerWingFlashWave(wasBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu);
					chordDegree_ = (chordDegree_ + 1) % 6;
					audio_.SetChordDegree(chordDegree_);
					audio_.TriggerQuantizedArpBurst(8, music::GridDivision::Sixteenth);

					if (wasBreakdownCore || meterTriggered) {
						StartBreakdownRound(vfx);
					}
				} else {
					ApplyDamage(vfx);
				}
			}
		}
	}

	void ArenaGame::OnBeatStep(uint64_t step, VfxRenderer& vfx) noexcept {
		const uint64_t stepInBar = step & 15ull;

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
		int activeTunnels = 0;
		for (const DroneTunnel& t : tunnels_) {
			if (t.active) {
				++activeTunnels;
			}
		}
		int activeShards = 0;
		for (const HazardShard& s : shards_) {
			if (s.active) {
				++activeShards;
			}
		}
		int activeCores = 0;
		bool hasBreakdownCore = false;
		for (const HarmonicCore& c : cores_) {
			if (c.active) {
				++activeCores;
				if (c.isBreakdownCore) {
					hasBreakdownCore = true;
				}
			}
		}

		// 1. 20x Breakdown Bonus Round Phrasing (no choice gates or tunnels)
		if (progression_.inBreakdown) {
			if (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) {
				// 2-bar tension buildup: pulse escalating warning flashes on rails
				if ((stepInBar & 3u) == 0u) {
					vfx.TriggerRailFlash(0xFFE058FFu, 0.45f);
				}
				return;
			}

			// 6-bar chaotic 20x drop climax: dense bonus orb streams + weaveable red hazard bursts
			if ((stepInBar & 1u) == 0u && activeOrbs < 20) {
				const float wave = std::sin(static_cast<float>(step) * 0.42f);
				const float ox = std::clamp(wave * (kArenaHalfW - 1.35f), -kArenaHalfW + 0.95f, kArenaHalfW - 0.95f);
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(ox, kSpawnY, 0.0f, offset, 0, true);
			}
			if ((stepInBar == 2ull || stepInBar == 6ull || stepInBar == 10ull || stepInBar == 14ull) && activeShards < 6) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.15f);
				const float drift = (NextRand01() - 0.5f) * 2.4f;
				SpawnShard(sx, kSpawnY, drift, (NextRand01() > 0.5f ? 1.0f : -1.0f) * 3.4f);
			}
			return;
		}

		// 2. Normal Active Track Control Phrasing (2-bar choice cycles)
		const uint64_t phraseBar = (step / 16ull) % 2ull;
		if (stepInBar == 0ull && phraseBar == 0ull) {
			++phraseCounter_;
			phraseDir_ = ((phraseCounter_ & 1u) == 0u) ? 1.0f : -1.0f;
			phraseCenterX_ = phraseDir_ * (1.8f + NextRand01() * 1.4f);
		}

		const float scrollSpeed = ComputeScrollSpeed(bpm_);
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm_, 40.0, 240.0));
		const float tunnelLen = std::clamp(scrollSpeed * beatSec * 6.4f, 6.0f, 8.6f);
		const int nextChord = kGateChordTargets[(phraseCounter_ + progression_.trackSection) % kGateChordTargets.size()];

		// Spawn an Armored Breakdown Core promptly whenever player reaches 8x
		if (progression_.IsAtMaxLadderTier() && !hasBreakdownCore && activeCores < 1 && phraseBar == 1ull && stepInBar == 2ull) {
			const float cx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.3f);
			SpawnCore(cx, kSpawnY + 0.45f, true, 8, true);
		}

		const int choiceType = static_cast<int>(phraseCounter_ % 3u);
		const int shardCap = (activeLayer_ >= 4u) ? 5 : ((activeLayer_ >= 2u) ? 4 : 3);

		if (phraseBar == 0ull) {
			switch (choiceType) {
			case 0: {
				// Choice Type A: Staggered Chord Progression Gate on one side vs. Drone Tunnel on the other
				if (stepInBar == 0ull && activeGates < 2 && activeTunnels < 1) {
					const int groupId = AllocateChoiceGroup(false);
					const float gateX = std::clamp(phraseDir_ * 2.65f, -kArenaHalfW + 2.05f, kArenaHalfW - 2.05f);
					SpawnGate(gateX, kSpawnY, 1.65f, nextChord, groupId);
				}
				if (stepInBar == 6ull && activeTunnels < 2) {
					const int groupId = (nextChoiceGroupId_ > 1) ? (nextChoiceGroupId_ - 1) : 0;
					const float tunnelX = std::clamp(-phraseDir_ * 2.85f, -kArenaHalfW + 1.45f, kArenaHalfW - 1.45f);
					SpawnTunnel(tunnelX, kSpawnY, tunnelLen, 1.18f, (nextChord + 2) % 7, groupId);
				}
				break;
			}

			case 1: {
				// Choice Type B: Chord Gate OR Drone Tunnel on one side vs. Arpeggiator Orb Stream on the opposite side
				const bool useTunnel = ((phraseCounter_ / 3u) & 1u) == 1u;
				if (stepInBar == 0ull) {
					const int groupId = AllocateChoiceGroup(true);
					const float mainX = std::clamp(phraseDir_ * 2.75f, -kArenaHalfW + 2.0f, kArenaHalfW - 2.0f);
					if (useTunnel && activeTunnels < 2) {
						SpawnTunnel(mainX, kSpawnY, tunnelLen, 1.18f, nextChord, groupId);
					} else if (activeGates < 2) {
						SpawnGate(mainX, kSpawnY, 1.65f, nextChord, groupId);
					}
				}
				if ((stepInBar == 0ull || stepInBar == 2ull || stepInBar == 4ull || stepInBar == 6ull || stepInBar == 8ull) && activeOrbs < 12) {
					const int groupId = (nextChoiceGroupId_ > 1) ? (nextChoiceGroupId_ - 1) : 0;
					const float streamIdx = static_cast<float>(stepInBar / 2ull);
					const float orbX = std::clamp(-phraseDir_ * (2.6f + 0.35f * std::sin(streamIdx * 1.1f)), -kArenaHalfW + 1.0f, kArenaHalfW - 1.0f);
					const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
					SpawnOrb(orbX, kSpawnY, 0.0f, offset, groupId, false);
				}
				break;
			}

			case 2:
			default: {
				// Choice Type C: High-focus Drone Tunnel flanked by grazing shards OR Harmonic Core escorted by tight shards
				const bool spawnCoreChoice = ((phraseCounter_ / 3u) & 1u) == 1u;
				if (spawnCoreChoice) {
					if (stepInBar == 0ull && activeCores < 1) {
						const float cx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 2.4f);
						const bool octa = ((phraseCounter_ % 2u) == 1u);
						SpawnCore(cx, kSpawnY + 0.35f, octa, (activeLayer_ >= 3u) ? 7 : 5, false);
					}
					if ((stepInBar == 2ull || stepInBar == 6ull) && activeShards < shardCap) {
						const float side = (stepInBar == 2ull) ? -1.0f : 1.0f;
						const float sx = std::clamp(side * 2.9f, -kArenaHalfW + 1.0f, kArenaHalfW - 1.0f);
						SpawnShard(sx, kSpawnY, 0.0f, side * 2.8f);
					}
				} else {
					if (stepInBar == 0ull && activeTunnels < 2) {
						const int groupId = AllocateChoiceGroup(false);
						const float tx = (NextRand01() * 2.0f - 1.0f) * 1.4f;
						SpawnTunnel(tx, kSpawnY, tunnelLen, 1.16f, nextChord, groupId);
					}
					if ((stepInBar == 4ull || stepInBar == 10ull) && activeShards < shardCap) {
						const float side = (stepInBar == 4ull) ? -1.0f : 1.0f;
						const float sx = std::clamp(side * (kArenaHalfW - 1.3f), -kArenaHalfW + 0.9f, kArenaHalfW - 0.9f);
						SpawnShard(sx, kSpawnY, 0.0f, side * 2.9f);
					}
				}
				break;
			}
			}
		} else {
			// Bar 1 (breathing room + optional melodic orb arc and light tactical shard)
			if ((stepInBar == 0ull || stepInBar == 3ull || stepInBar == 6ull) && activeOrbs < 10) {
				const int idx = static_cast<int>(stepInBar / 3ull);
				const float arcX = std::clamp(
					-phraseCenterX_ * 0.5f + phraseDir_ * static_cast<float>(idx) * 1.25f,
					-kArenaHalfW + 1.05f,
					kArenaHalfW - 1.05f);
				const int offset = kOrbMelodyOffsets[static_cast<size_t>(orbWavePhase_++) % kOrbMelodyOffsets.size()];
				SpawnOrb(arcX, kSpawnY, 0.0f, offset, 0, false);
			}
			if (stepInBar == 8ull && activeShards < shardCap) {
				const float sx = (NextRand01() * 2.0f - 1.0f) * (kArenaHalfW - 1.15f);
				const float drift = (activeLayer_ >= 2u) ? ((NextRand01() - 0.5f) * 1.6f) : 0.0f;
				SpawnShard(sx, kSpawnY, drift, -2.8f);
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

	void ArenaGame::SpawnOrb(float x, float y, float vx, int scaleOffset, int choiceGroupId, bool isBonusOrb) noexcept {
		for (MelodicOrb& o : orbs_) {
			if (!o.active) {
				o.x = x;
				o.y = y;
				o.vx = vx;
				o.spin = 0.0f;
				o.scaleOffset = scaleOffset;
				o.choiceGroupId = choiceGroupId;
				o.isBonusOrb = isBonusOrb;
				o.active = true;
				return;
			}
		}
	}

	void ArenaGame::SpawnGate(float centerX, float y, float gapHalfW, int targetChordDegree, int choiceGroupId) noexcept {
		for (RhythmGate& g : gates_) {
			if (!g.active) {
				g.centerX = centerX;
				g.y = y;
				g.gapHalfW = gapHalfW;
				g.targetChordDegree = targetChordDegree;
				g.choiceGroupId = choiceGroupId;
				g.cleared = false;
				g.hitPylon = false;
				g.missedEvaluated = false;
				g.active = true;
				return;
			}
		}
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

	void ArenaGame::SpawnCore(float x, float y, bool octahedron, int hp, bool isBreakdownCore) noexcept {
		for (HarmonicCore& c : cores_) {
			if (!c.active) {
				c.x = x;
				c.y = y;
				c.rotX = 0.3f;
				c.rotY = 0.5f;
				c.hp = hp;
				c.maxHp = hp;
				c.isOctahedron = octahedron;
				c.isBreakdownCore = isBreakdownCore;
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

		// 2. Full-height procedural visualizer wings, reactive depth corridor & glowing 3:4 rails
		vfx.RenderBackdrop(fb, telemetry, damageFlash_, beatDashFlash_);

		const float beatDecay = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 3.0f);
		const LayerPalette pal = vfx.CurrentPalette();
		const LaneRect lane = vfx.CurrentLaneRect();

		// 2B. Drone Tunnel Gates (glowing vertical corridors with pulsed energy cross-beams)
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

				// Entry & exit endcaps
				DrawLineClippedRect(fb, lb.x, lb.y, rb.x, rb.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(wallCol, 0.75f), true);
				DrawLineClippedRect(fb, lt.x, lt.y, rt.x, rt.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(wallCol, 0.75f), true);
			}

			// Pulsed energy cross-beams spanning the corridor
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

			// Completion progress bar along tunnel outer walls when inside or partially ridden
			if (ratio > 0.02f && !t.completed) {
				const float fillTop = std::min(visTop, visBottom + (visTop - visBottom) * std::clamp(ratio / 0.65f, 0.0f, 1.0f));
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

		// 4. Melodic Orbs (Cyan diamonds; golden-white diamonds during 20x Breakdown)
		for (const MelodicOrb& o : orbs_) {
			if (!o.active) {
				continue;
			}
			const float s = (o.isBonusOrb ? 1.12f : 1.0f) + beatDecay * 0.25f;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ o.x, o.y, 0.0f }),
				math::RotateY(o.spin),
				math::RotateX(0.55f),
				math::Scale(math::Vec3f{ s, s, s }));
			const uint32_t col = o.isBonusOrb
				? LerpColor(0xFFD848FFu, 0xFFFFFFFFu, beatDecay * 0.60f)
				: LerpColor(0x28F4FFFFu, 0xE0FFFFFFu, beatDecay * 0.50f);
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

		// 8. Solid Lit 3D Blinn-Phong Harmonic & Armored Breakdown Cores + Visible Wireframe Lock/Armor Rings
		for (const HarmonicCore& c : cores_) {
			if (!c.active) {
				continue;
			}
			const float baseScale = c.isBreakdownCore ? 1.18f : (c.isOctahedron ? 0.84f : 1.02f);
			const float pulseScale = baseScale * (1.0f + beatDecay * 0.14f);
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
				math::RotateY(c.rotY),
				math::RotateX(c.rotX),
				math::Scale(math::Vec3f{ pulseScale, pulseScale, pulseScale }));

			const float flashT = std::clamp(c.hitFlash / 0.14f, 0.0f, 1.0f);
			const math::Vec3f baseRgb = c.isBreakdownCore
				? math::Vec3f{ 1.0f, 0.78f, 0.22f }
				: (c.isOctahedron ? math::Vec3f{ 0.95f, 0.25f, 0.85f } : math::Vec3f{ 0.22f, 0.90f, 0.98f });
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

			// Visible wireframe lock/health ring + armor pips around the solid 3D core
			math::Vec3f coreScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ c.x, c.y, 0.0f }, coreScreen)) {
				const int totalSegs = std::max(1, c.maxHp);
				const float ringR = (c.isBreakdownCore ? 48.0f : 38.0f) + beatDecay * 5.0f;
				const float segStep = kTwoPi / static_cast<float>(totalSegs);
				const uint32_t activeSegCol = (flashT > 0.1f) ? 0xFFFFFFFFu : (c.isBreakdownCore ? 0xFFE058FFu : 0xFFE46CFFu);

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

					if (c.isBreakdownCore && seg < c.hp) {
						const float midA = 0.5f * (a0 + a1);
						const float pipX = coreScreen.x + std::cos(midA) * (ringR + 9.0f);
						const float pipY = coreScreen.y + std::sin(midA) * (ringR + 9.0f);
						DrawDiamond2D(fb, static_cast<int>(pipX), static_cast<int>(pipY), 4, 0xFF58D8FFu, true);
					}
				}

				if (c.isBreakdownCore) {
					DrawCircle2D(fb, coreScreen.x, coreScreen.y, ringR + 15.0f, 16, 0xFF58D8FFu, true);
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
									c.isBreakdownCore ? 0xFFE058FFu : 0xFF58E8FFu,
									true);
				}
			}
		}

		// 9. Solid Lit 3D Blinn-Phong Player Craft (15% smaller scale) + Diegetic Beat Ring & Aim Reticle
		if (!gameOver_) {
			math::Vec3f playerScreen{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ playerX_, playerY_, 0.0f }, playerScreen)) {
				const bool onBeat = IsOnBeatWindow(telemetry.beatPhase);
				const float ringRadius = 21.0f + (1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f)) * 14.0f;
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
					math::Scale(math::Vec3f{ kPlayerMeshScale, kPlayerMeshScale, kPlayerMeshScale }));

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

		// Top-right inside 3:4 corridor: Live Multiplier + Consecutive Gate Streak chevrons + Breakdown Meter
		if (progression_.inBreakdown) {
			const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 12.0f);
			const uint32_t bdCol = LerpColor(0xFFD850FFu, 0xFFFFFFFFu, pulse);
			const char* bdLabel = "20X BREAKDOWN!";
			const int textW = MeasurePixelTextWidth(bdLabel, 2);
			DrawPixelTextShadowed(fb, lane.right - 14 - textW, lane.top + 12, bdLabel, 2, bdCol, true);
		} else {
			std::snprintf(buf.data(), buf.size(), "%dX", progression_.ActiveMultiplier());
			const uint32_t multCol = progression_.IsAtMaxLadderTier() ? 0xFFD850FFu : pal.peak;
			const int textW = MeasurePixelTextWidth(buf.data(), 2);
			DrawPixelTextShadowed(fb, lane.right - 14 - textW, lane.top + 12, buf.data(), 2, multCol, false);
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

		// Breakdown Charge Bar (visible at 8X or during active Breakdown)
		if (progression_.IsAtMaxLadderTier() || progression_.inBreakdown) {
			const int barW = 132;
			const int barH = 8;
			const int bx = lane.right - 14 - barW;
			const int by = lane.top + 52;
			float fillFrac = 0.0f;
			uint32_t barCol = 0xFFD850FFu;

			if (progression_.inBreakdown) {
				const music::GenrePack& bdPack = music::GetGenrePack(
					audio_.IsAudioReady() ? music::GenreFromIndex(telemetry.activeGenre) : activeGenre_);
				const double tensionBeats = static_cast<double>(bdPack.breakdownTensionBars) * 4.0;
				const double dropBeats = static_cast<double>(bdPack.breakdownDropBars) * 4.0;
				const float p = audio_.IsAudioReady()
					? telemetry.breakdownProgress
					: static_cast<float>(lastBreakdownPhase_ == audio::kBreakdownPhaseTension
						? (breakdownFallbackBeats_ / std::max(1.0, tensionBeats))
						: ((breakdownFallbackBeats_ - tensionBeats) / std::max(1.0, dropBeats)));
				fillFrac = std::clamp(p, 0.0f, 1.0f);
				barCol = (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) ? 0xFF58D8FFu : 0xFFE058FFu;
				std::snprintf(buf.data(), buf.size(), "%s", (lastBreakdownPhase_ == audio::kBreakdownPhaseTension) ? "RISER" : "20X DROP");
			} else {
				fillFrac = std::clamp(progression_.breakdownCharge / kBreakdownChargeTarget, 0.0f, 1.0f);
				std::snprintf(buf.data(), buf.size(), "BD %d%%", static_cast<int>(fillFrac * 100.0f));
			}

			DrawRectOutline2D(fb, bx, by, barW, barH, 0x586A88FFu);
			const int innerW = static_cast<int>(static_cast<float>(barW - 2) * fillFrac);
			if (innerW > 0) {
				FillRect2D(fb, bx + 1, by + 1, innerW, barH - 2, barCol);
			}
			const int lblW = MeasurePixelTextWidth(buf.data(), 1);
			DrawPixelTextShadowed(fb, bx - lblW - 6, by, buf.data(), 1, barCol, false);
		}

		// Subtle active Genre readout in bottom-left margin & Wing Mode badge in bottom-right margin
		const music::GenreId displayGenre = audio_.IsAudioReady()
			? music::GenreFromIndex(telemetry.activeGenre)
			: activeGenre_;
		DrawPixelTextShadowed(fb, 14, fb.Height() - 18, music::GenreName(displayGenre), 1, pal.peak, false);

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
