#include "game/action_score_scene.h"

#include "game/dj_stage_rules.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>

namespace game {

	ActionScoreScene::ActionScoreScene(audio::DjAudioEngine& audioEngine, int screenWidth, int screenHeight)
		: audio_(audioEngine)
		, screenWidth_(screenWidth)
		, screenHeight_(screenHeight)
		, vfx_(screenWidth, screenHeight)
		, game_(audioEngine) {
		input_.Init();
		game_.Reset(vfx_);
		latestTelemetry_ = audio_.ReadTelemetry();
	}

	ActionScoreScene::~ActionScoreScene() {
		Shutdown();
	}

	void ActionScoreScene::Shutdown() {
		input_.Shutdown();
	}

	void ActionScoreScene::OnActivated() noexcept {
		audio_.SetAutoMixEnabled(true);
		const AutoMixTargets mix = ComputeAutoMixTargets(
			game_.ActiveWeapon(),
			game_.CurrentSpread(),
			game_.MissileLevel(),
			0.35f);
		audio_.SetAutoMixTargets(mix.bus0, mix.bus1, mix.bus2, mix.bus3, mix.masterEnergy01);
	}

	const char* ActionScoreScene::Name() const {
		return "v3.0 Action-Score Arcade";
	}

	void ActionScoreScene::HandleEvent(const SDL_Event& event) {
		input_.HandleEvent(event);

		if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) {
			return;
		}

		switch (event.key.key) {
		case SDLK_R:
			playing_ = true;
			audio_.StartNewStage(currentSeed_);
			audio_.SetPlaying(true);
			game_.Reset(vfx_);
			break;

		case SDLK_N:
			++currentSeed_;
			playing_ = true;
			audio_.StartNewStage(currentSeed_);
			audio_.SetPlaying(true);
			game_.Reset(vfx_);
			break;

		case SDLK_P:
			playing_ = !playing_;
			audio_.SetPlaying(playing_);
			break;

		case SDLK_V:
			vfx_.CycleWingMode();
			break;

		case SDLK_C:
			vfx_.CyclePalette();
			break;

		default:
			break;
		}
	}

	void ActionScoreScene::Update(float deltaTime, const bool* keyState) {
		const float dt = std::clamp(deltaTime, 0.0001f, 0.05f);
		latestTelemetry_ = audio_.ReadTelemetry();

		math::Vec3f shipScreen{
			static_cast<float>(screenWidth_) * 0.5f,
			static_cast<float>(screenHeight_) * 0.78f,
			0.0f
		};
		vfx_.Camera().WorldToScreen(math::Vec3f{ game_.ShipX(), game_.ShipY(), 0.0f }, shipScreen);

		const InputState input = input_.Poll(keyState, shipScreen.x, shipScreen.y);

		if (game_.IsGameOver() && input.restartPressed) {
			playing_ = true;
			audio_.StartNewStage(currentSeed_);
			audio_.SetPlaying(true);
			game_.Reset(vfx_);
			latestTelemetry_ = audio_.ReadTelemetry();
		}

		const audio::AudioTelemetry visualTel = ToVisualTelemetry(latestTelemetry_);
		const double activeBpm = (latestTelemetry_.bpm >= 40.0) ? latestTelemetry_.bpm : 132.0;

		vfx_.UpdateBackdrop(dt, activeBpm, visualTel);
		if (playing_) {
			game_.Update(dt, input, latestTelemetry_, vfx_);
		}
		vfx_.Particles().Update(dt);
	}

	void ActionScoreScene::Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) {
		vfx_.BeginFrame(fb, db, 0.82f);

		const audio::AudioTelemetry visualTel = ToVisualTelemetry(latestTelemetry_);
		const float damageFlash = (game_.HitInvulnTimer() > (kActionHitInvulnDuration - 0.25f)) ? 0.85f : 0.0f;
		vfx_.RenderBackdrop(fb, visualTel, damageFlash, 0.0f);

		game_.Render(fb, db, vfx_, latestTelemetry_, elapsedSeconds);
		vfx_.Particles().Render(fb, vfx_.Camera());
		RenderHud(fb);
	}

	void ActionScoreScene::RenderHud(Framebuffer& fb) const noexcept {
		const LaneRect lane = vfx_.CurrentLaneRect();

		// 1. Compact Top Arcade HUD Bar inside 3:4 corridor
		FillRect2D(fb, lane.left + 6, lane.top + 6, lane.width - 12, 26, 0x060A12CCu);
		DrawRectOutline2D(fb, lane.left + 6, lane.top + 6, lane.width - 12, 26, 0x244872FFu);

		char scoreBuf[48]{};
		std::snprintf(scoreBuf, sizeof(scoreBuf), "SCR %lld  GRZ %u",
					  static_cast<long long>(game_.Score()),
					  static_cast<unsigned>(game_.NearMissCount()));
		DrawPixelText(fb, lane.left + 12, lane.top + 15, scoreBuf, 1, 0xE8F8FFFFu, false);

		// 5 Shield Pips
		const int pipW = 10;
		const int pipStep = 14;
		const int pipStartX = lane.left + lane.width / 2 - (kActionMaxShields * pipStep) / 2;
		const int pipY = lane.top + 13;
		for (int s = 0; s < kActionMaxShields; ++s) {
			const int px = pipStartX + s * pipStep;
			const bool intact = (s < game_.Shields());
			FillRect2D(fb, px, pipY, pipW, 12, intact ? 0x24F0FFFFu : 0x182230FFu);
			DrawRectOutline2D(fb, px, pipY, pipW, 12, intact ? 0xFFFFFFFFu : 0x354B66FFu);
		}

		// Weapon / Spread / Missile Badge
		char gearBuf[48]{};
		if (game_.MissileLevel() > 0u) {
			std::snprintf(gearBuf, sizeof(gearBuf), "%s %s MSL%u",
						  PrimaryWeaponName(game_.ActiveWeapon()),
						  SpreadTierTag(game_.CurrentSpread()),
						  static_cast<unsigned>(game_.MissileLevel()));
		} else {
			std::snprintf(gearBuf, sizeof(gearBuf), "%s %s",
						  PrimaryWeaponName(game_.ActiveWeapon()),
						  SpreadTierTag(game_.CurrentSpread()));
		}
		const int gearW = MeasurePixelTextWidth(gearBuf, 1);
		DrawPixelText(fb, lane.right - 12 - gearW, lane.top + 15, gearBuf, 1, 0x78FFB8FFu, false);

		// 2. Rival Mini-Boss HP Bar
		if (const ActionEnemy* boss = game_.ActiveBoss()) {
			const int bx = lane.left + 24;
			const int by = lane.top + 38;
			const int bw = lane.width - 48;
			const int bh = 12;
			const float hpFrac = std::clamp(boss->hp / std::max(1.0f, boss->maxHp), 0.0f, 1.0f);
			FillRect2D(fb, bx, by, bw, bh, 0x0A0E18DDu);
			DrawRectOutline2D(fb, bx, by, bw, bh, 0xFF3858FFu);
			const int fillW = static_cast<int>(hpFrac * static_cast<float>(bw - 4));
			if (fillW > 0) {
				FillRectAdditive2D(fb, bx + 2, by + 2, fillW, bh - 4, 0xFF3858FFu);
			}
		}

		// 3. Center-Top Banner Callout
		if (game_.BannerTimer() > 0.0f && game_.BannerText()[0] != '\0') {
			const int tw = MeasurePixelTextWidth(game_.BannerText(), 1);
			const int bx = lane.left + lane.width / 2 - tw / 2;
			const int by = lane.top + 58;
			FillRect2D(fb, bx - 8, by - 4, tw + 16, 15, 0x060A12CCu);
			DrawRectOutline2D(fb, bx - 8, by - 4, tw + 16, 15, game_.BannerColor());
			DrawPixelText(fb, bx, by, game_.BannerText(), 1, game_.BannerColor(), false);
		}

		// 4. Game Over Overlay
		if (game_.IsGameOver()) {
			const char* title = "SHIELDS DEPLETED";
			const char* prompt = "PRESS R OR START TO RETRY";
			const int tw1 = MeasurePixelTextWidth(title, 2);
			const int tw2 = MeasurePixelTextWidth(prompt, 1);
			const int cx = lane.left + lane.width / 2;
			const int cy = lane.top + lane.height / 2;
			FillRect2D(fb, cx - 140, cy - 36, 280, 72, 0x070A12E8u);
			DrawRectOutline2D(fb, cx - 140, cy - 36, 280, 72, 0xFF3858FFu);
			DrawPixelText(fb, cx - tw1 / 2, cy - 22, title, 2, 0xFF5870FFu, false);
			DrawPixelText(fb, cx - tw2 / 2, cy + 12, prompt, 1, 0xE6F6FFFFu, false);
		}

		// 5. Subtle Bottom Arcade Controls & Visualizer Strip
		const char* hint = "WASD:FLY  SPACE/LMB:FIRE  SHIFT/RMB:ROLL  F:AUTO  V:WING  C:PAL";
		const int hw = MeasurePixelTextWidth(hint, 1);
		DrawPixelText(fb, lane.left + lane.width / 2 - hw / 2, lane.bottom - 14, hint, 1, 0x7090B0FFu, false);
	}

} // namespace game
