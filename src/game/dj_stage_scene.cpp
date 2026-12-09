#include "game/dj_stage_scene.h"

#include "music_core/stage_blueprint.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace game {
	namespace {

		constexpr std::array<audio::SampleCategory, 3> kStageBus0Categories = {
			audio::SampleCategory::Kick,
			audio::SampleCategory::Riser,
			audio::SampleCategory::Impact
		};
		constexpr std::array<audio::SampleCategory, 6> kStageBus1Categories = {
			audio::SampleCategory::HatClosed,
			audio::SampleCategory::HatOpen,
			audio::SampleCategory::Clap,
			audio::SampleCategory::Snare,
			audio::SampleCategory::Perc,
			audio::SampleCategory::Cymbal
		};
		constexpr std::array<audio::SampleCategory, 2> kStageBus2Categories = {
			audio::SampleCategory::SubWavetable,
			audio::SampleCategory::BassWavetable
		};
		constexpr std::array<audio::SampleCategory, 2> kStageBus3Categories = {
			audio::SampleCategory::LeadWavetable,
			audio::SampleCategory::PadWavetable
		};

		std::string TruncateUpperStage(std::string_view text, size_t maxChars) {
			std::string out;
			const size_t n = std::min(text.size(), maxChars);
			out.reserve(n);
			for (size_t i = 0u; i < n; ++i) {
				char ch = text[i];
				if (ch >= 'a' && ch <= 'z') {
					ch = static_cast<char>(ch - 'a' + 'A');
				}
				out.push_back(ch);
			}
			return out;
		}

		const char* ShortSectionLabel(uint8_t sectionKind, audio::BreakdownSubPhase subPhase) noexcept {
			switch (static_cast<music::StageSectionKind>(sectionKind)) {
			case music::StageSectionKind::Intro:             return "INTRO";
			case music::StageSectionKind::GrooveBuild:       return "GROOVE BUILD";
			case music::StageSectionKind::MidBoss:           return "MID-BOSS";
			case music::StageSectionKind::BreakdownBonus:
				if (subPhase == audio::BreakdownSubPhase::TensionRiser) return "TENSION RISER";
				if (subPhase == audio::BreakdownSubPhase::HeavyDrop) return "2D BONUS DROP";
				return "BREAKDOWN BONUS";
			case music::StageSectionKind::BreakdownFallback:
				return (subPhase == audio::BreakdownSubPhase::TensionRiser) ? "RISER BUILD" : "BREAKDOWN";
			case music::StageSectionKind::PeakDrop:          return "PEAK DROP";
			case music::StageSectionKind::ApexBoss:          return "APEX BOSS";
			case music::StageSectionKind::Outro:             return "OUTRO";
			default:                                         return "STAGE";
			}
		}

	} // namespace

	DjStageScene::DjStageScene(audio::DjAudioEngine& audioEngine, int screenWidth, int screenHeight)
		: audio_(audioEngine)
		, screenWidth_(screenWidth)
		, screenHeight_(screenHeight)
		, vfx_(screenWidth, screenHeight)
		, game_(audioEngine) {
		input_.Init();
		game_.Reset(vfx_);
		latestTelemetry_ = audio_.ReadTelemetry();
	}

	DjStageScene::~DjStageScene() {
		Shutdown();
	}

	void DjStageScene::Shutdown() {
		input_.Shutdown();
	}

	const char* DjStageScene::Name() const {
		return "v2.0 Ship-as-Mixer: Dark Techno";
	}

	audio::SampleCategory DjStageScene::CurrentCategoryForBus(uint8_t busIdx) const noexcept {
		switch (busIdx) {
		case 0u: return kStageBus0Categories[busCatCursor_[0] % kStageBus0Categories.size()];
		case 1u: return kStageBus1Categories[busCatCursor_[1] % kStageBus1Categories.size()];
		case 2u: return kStageBus2Categories[busCatCursor_[2] % kStageBus2Categories.size()];
		case 3u:
		default: return kStageBus3Categories[busCatCursor_[3] % kStageBus3Categories.size()];
		}
	}

	void DjStageScene::CycleCategoryForActiveBus() noexcept {
		const uint8_t b = std::min<uint8_t>(game_.ActiveBus(), 3u);
		switch (b) {
		case 0u: busCatCursor_[0] = (busCatCursor_[0] + 1u) % kStageBus0Categories.size(); break;
		case 1u: busCatCursor_[1] = (busCatCursor_[1] + 1u) % kStageBus1Categories.size(); break;
		case 2u: busCatCursor_[2] = (busCatCursor_[2] + 1u) % kStageBus2Categories.size(); break;
		case 3u:
		default: busCatCursor_[3] = (busCatCursor_[3] + 1u) % kStageBus3Categories.size(); break;
		}
	}

	void DjStageScene::HandleEvent(const SDL_Event& event) {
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

		case SDLK_U:
			audio_.UnlockAllBuses();
			break;

		case SDLK_P:
			playing_ = !playing_;
			audio_.SetPlaying(playing_);
			break;

		case SDLK_TAB:
			CycleCategoryForActiveBus();
			break;

		case SDLK_LEFTBRACKET:
			audio_.CycleSample(CurrentCategoryForBus(game_.ActiveBus()), -1);
			break;

		case SDLK_RIGHTBRACKET:
			audio_.CycleSample(CurrentCategoryForBus(game_.ActiveBus()), +1);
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

	void DjStageScene::Update(float deltaTime, const bool* keyState) {
		const float dt = std::clamp(deltaTime, 0.0001f, 0.05f);
		latestTelemetry_ = audio_.ReadTelemetry();

		math::Vec3f shipScreen{
			static_cast<float>(screenWidth_) * 0.5f,
			static_cast<float>(screenHeight_) * 0.78f,
			0.0f
		};
		vfx_.Camera().WorldToScreen(math::Vec3f{ game_.ShipX(), game_.ShipY(), 0.0f }, shipScreen);

		const InputState input = input_.Poll(keyState, shipScreen.x, shipScreen.y);

		// Allow gamepad Start or South when game is over to quick-retry
		if (game_.Outcome() != StageOutcome::Playing && input.restartPressed) {
			playing_ = true;
			audio_.StartNewStage(currentSeed_);
			audio_.SetPlaying(true);
			game_.Reset(vfx_);
			latestTelemetry_ = audio_.ReadTelemetry();
		}

		const audio::AudioTelemetry visualTel = ToVisualTelemetry(latestTelemetry_);
		const double activeBpm = (latestTelemetry_.bpm >= 40.0) ? latestTelemetry_.bpm : 132.0;

		vfx_.UpdateBackdrop(dt, activeBpm, visualTel);
		game_.Update(dt, input, latestTelemetry_, vfx_);
		vfx_.Particles().Update(dt);
	}

	void DjStageScene::Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) {
		vfx_.BeginFrame(fb, db, 0.84f);

		const audio::AudioTelemetry visualTel = ToVisualTelemetry(latestTelemetry_);
		const float damageFlash = (game_.InvulnTimer() > (kDjInvulnDuration - 0.25f)) ? 0.85f : 0.0f;
		vfx_.RenderBackdrop(fb, visualTel, damageFlash, 0.0f);

		game_.Render(fb, db, vfx_, latestTelemetry_, elapsedSeconds);
		vfx_.Particles().Render(fb, vfx_.Camera());
		RenderHud(fb);
	}

	void DjStageScene::RenderHud(Framebuffer& fb) const noexcept {
		const audio::DjTelemetry& t = latestTelemetry_;
		const LaneRect lane = vfx_.CurrentLaneRect();

		// 1. Minimal Top Bar inside corridor
		FillRect2D(fb, lane.left + 6, lane.top + 6, lane.width - 12, 24, 0x070B14CCu);
		DrawRectOutline2D(fb, lane.left + 6, lane.top + 6, lane.width - 12, 24, 0x204068FFu);

		char scoreBuf[32]{};
		std::snprintf(scoreBuf, sizeof(scoreBuf), "SCORE %lld", static_cast<long long>(game_.Score()));
		DrawPixelText(fb, lane.left + 14, lane.top + 14, scoreBuf, 1, 0xE6F6FFFFu, false);

		// 3 Glowing Shield Pips
		const int pipStartX = lane.left + lane.width / 2 - 34;
		const int pipY = lane.top + 12;
		for (int s = 0; s < kDjMaxShields; ++s) {
			const int px = pipStartX + s * 24;
			const bool intact = (s < game_.Shields());
			const uint32_t pipCol = intact ? 0x24F0FFFFu : 0x1D2838FFu;
			FillRect2D(fb, px, pipY, 16, 12, pipCol);
			DrawRectOutline2D(fb, px, pipY, 16, 12, intact ? 0xFFFFFFFFu : 0x354B66FFu);
		}

		char barBuf[48]{};
		std::snprintf(barBuf, sizeof(barBuf), "BAR %02u/%02u | %s",
					  static_cast<unsigned>(t.currentBar + 1u),
					  static_cast<unsigned>(t.totalBars),
					  ShortSectionLabel(t.sectionKind, t.breakdownSubPhase));
		const int barW = MeasurePixelTextWidth(barBuf, 1);
		DrawPixelText(fb, lane.right - 14 - barW, lane.top + 14, barBuf, 1, 0x78FFB8FFu, false);

		// 2. Boss HP Bar (only while Boss is active)
		const DjBossState& boss = game_.Boss();
		if (boss.active) {
			const int bx = lane.left + 20;
			const int by = lane.top + 36;
			const int bw = lane.width - 40;
			const int bh = 14;
			const BusVisualTheme& vTheme = GetBusVisualTheme(boss.vulnerableBus);
			const float hpFrac = std::clamp(boss.hp / std::max(1.0f, boss.maxHp), 0.0f, 1.0f);

			FillRect2D(fb, bx, by, bw, bh, 0x0A101BFFu);
			DrawRectOutline2D(fb, bx, by, bw, bh, vTheme.primaryColor);
			const int fillW = static_cast<int>(hpFrac * static_cast<float>(bw - 4));
			if (fillW > 0) {
				FillRectAdditive2D(fb, bx + 2, by + 2, fillW, bh - 4, vTheme.primaryColor);
			}

			char bossLbl[48]{};
			std::snprintf(bossLbl, sizeof(bossLbl), "%s  [WEAK: %s 1.5X]",
						  (boss.kind == DjBossKind::ApexBoss) ? "APEX BOSS" : "MID-BOSS",
						  vTheme.shortName);
			const int lw = MeasurePixelTextWidth(bossLbl, 1);
			DrawPixelText(fb, (lane.left + lane.right - lw) / 2, by + 3, bossLbl, 1, 0xFFFFFFFFu, false);
		}

		// 3. Transient Section Banner / Micro-Callout + Centered Count-In / Recording Looper Cue
		if (game_.BannerTimer() > 0.0f && game_.BannerText()[0] != '\0') {
			const int bw = MeasurePixelTextWidth(game_.BannerText(), 2);
			const int bx = (lane.left + lane.right - bw) / 2;
			const int by = lane.top + (boss.active ? 64 : 46);
			DrawPixelText(fb, bx, by, game_.BannerText(), 2, GetBusVisualTheme(game_.ActiveBus()).overdriveColor, true);
		}
		{
			const uint8_t curBus = std::min<uint8_t>(game_.ActiveBus(), static_cast<uint8_t>(audio::kDjBusCount - 1u));
			const audio::BusLoopState loopState = t.busLoopState[curBus];
			const int cueCenterY = (lane.top + lane.bottom) / 2 - 42;
			if (loopState == audio::BusLoopState::WaitingForBar) {
				const char* waitTxt = "LOOP ARMED — NEXT BAR";
				const int ww = MeasurePixelTextWidth(waitTxt, 1);
				const int wx = (lane.left + lane.right - ww) / 2;
				FillRect2D(fb, wx - 8, cueCenterY - 4, ww + 16, 16, 0x1A060CE0u);
				DrawRectOutline2D(fb, wx - 8, cueCenterY - 4, ww + 16, 16, 0xFF2848FFu);
				DrawPixelText(fb, wx, cueCenterY, waitTxt, 1, 0xFF98A8FFu, true);
			} else if (loopState == audio::BusLoopState::CountIn && t.activeLoopCountInBeat >= 1u) {
				const unsigned countBeat = static_cast<unsigned>(t.activeLoopCountInBeat);
				const unsigned countdown = (countBeat <= 4u) ? (5u - countBeat) : 1u;
				char cntBuf[32]{};
				std::snprintf(cntBuf, sizeof(cntBuf), "LOOP IN: %u", countdown);
				const int cw = MeasurePixelTextWidth(cntBuf, 2);
				const int cx = (lane.left + lane.right - cw) / 2;
				FillRect2D(fb, cx - 14, cueCenterY - 8, cw + 28, 38, 0x22060EE6u);
				DrawRectOutline2D(fb, cx - 14, cueCenterY - 8, cw + 28, 38, 0xFF2848FFu);
				DrawPixelText(fb, cx, cueCenterY - 2, cntBuf, 2, 0xFFFFFFFFu, true);
				for (unsigned p = 1u; p <= 4u; ++p) {
					const int px = (lane.left + lane.right) / 2 - 28 + static_cast<int>(p - 1u) * 16;
					const bool lit = (p <= countBeat);
					FillRect2D(fb, px, cueCenterY + 18, 10, 6, lit ? 0xFF2848FFu : 0x301420FFu);
				}
			} else if (loopState == audio::BusLoopState::Recording) {
				const char* recTxt = "REC 2-BAR LOOP";
				const int rw = MeasurePixelTextWidth(recTxt, 1);
				const int rx = (lane.left + lane.right - rw) / 2;
				const int recBarW = 140;
				const int recBarX = (lane.left + lane.right - recBarW) / 2;
				FillRect2D(fb, recBarX - 6, cueCenterY - 6, recBarW + 12, 26, 0x26060EE0u);
				DrawRectOutline2D(fb, recBarX - 6, cueCenterY - 6, recBarW + 12, 26, 0xFF2848FFu);
				DrawPixelText(fb, rx, cueCenterY - 2, recTxt, 1, 0xFF5870FFu, true);
				FillRect2D(fb, recBarX, cueCenterY + 10, recBarW, 5, 0x180810FFu);
				const int progW = static_cast<int>(std::clamp(t.activeLoopRecProgress01, 0.0f, 1.0f) * static_cast<float>(recBarW));
				if (progW > 0) {
					FillRectAdditive2D(fb, recBarX, cueCenterY + 10, progW, 5, 0xFF2848FFu);
				}
			}
		}
		if (game_.CalloutTimer() > 0.0f && game_.CalloutText()[0] != '\0') {
			const int cw = MeasurePixelTextWidth(game_.CalloutText(), 1);
			const int cx = (lane.left + lane.right - cw) / 2;
			const int cy = lane.bottom - 92;
			DrawPixelText(fb, cx, cy, game_.CalloutText(), 1, 0xFFFFFFFFu, true);
		}

		// 4. Compact Bottom-Left 4-Bus Mixer Strip (in left wing margin, never cluttering corridor)
		const int leftMarginW = std::max(160, lane.left - 24);
		const int meterGap = 6;
		const int meterCardW = std::min(82, (leftMarginW - meterGap * 3) / 4);
		const int mixerX0 = 14;
		const int mixerY0 = screenHeight_ - 184;
		const int mixerH = 168;

		for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
			const int cx = mixerX0 + static_cast<int>(b) * (meterCardW + meterGap);
			const bool isSel = (b == game_.ActiveBus());
			const bool unlocked = t.busUnlocked[b];
			const bool overheated = t.busWeaponOverheated[b];
			const bool filterLatched = t.busFilterLatched[b];
			const audio::BusLoopState loopState = t.busLoopState[b];
			const float vol = std::clamp(t.busVolume[b], 0.0f, 1.0f);
			const float peak = std::clamp(t.busPeakGauge[b], 0.0f, 1.0f);
			const BusVisualTheme& theme = GetBusVisualTheme(b);

			FillRect2D(fb, cx, mixerY0, meterCardW, mixerH, isSel ? 0x0E1828E8u : 0x080D16D8u);
			DrawRectOutline2D(fb, cx, mixerY0, meterCardW, mixerH,
							  overheated ? 0xFFAE38FFu : (isSel ? theme.primaryColor : (unlocked ? ScaleColor(theme.primaryColor, 0.45f) : 0x223044FFu)));

			DrawPixelText(fb, cx + 6, mixerY0 + 6, theme.shortName, 1, unlocked ? theme.primaryColor : 0x5A6A80FFu, false);
			if (unlocked && loopState != audio::BusLoopState::Idle) {
				const float pulse = 0.55f + 0.45f * (1.0f - std::clamp(t.beatPhase, 0.0f, 1.0f));
				const char* loopTxt = "LOOP";
				uint32_t loopBase = t.busAltActive[b] ? 0x38FF9CFFu : 0x48F8FFFFu;
				if (loopState == audio::BusLoopState::WaitingForBar) {
					loopTxt = "ARM";
					loopBase = 0xFFAE38FFu;
				} else if (loopState == audio::BusLoopState::CountIn) {
					loopTxt = "CNT";
					loopBase = 0xFF2848FFu;
				} else if (loopState == audio::BusLoopState::Recording) {
					loopTxt = "REC";
					loopBase = 0xFF2848FFu;
				}
				const uint32_t loopCol = LerpColor(loopBase, 0xFFFFFFFFu, pulse * 0.45f);
				const int lw = MeasurePixelTextWidth(loopTxt, 1);
				const int lx = cx + meterCardW - lw - 7;
				FillRectAdditive2D(fb, lx - 2, mixerY0 + 4, lw + 4, 11, ScaleColor(loopBase, 0.32f));
				DrawPixelText(fb, lx, mixerY0 + 6, loopTxt, 1, loopCol, true);
			} else if (unlocked && filterLatched) {
				const int fw = MeasurePixelTextWidth("FLT", 1);
				const int fx = cx + meterCardW - fw - 7;
				FillRectAdditive2D(fb, fx - 2, mixerY0 + 4, fw + 4, 11, ScaleColor(0xFFAE38FFu, 0.28f));
				DrawPixelText(fb, fx, mixerY0 + 6, "FLT", 1, 0xFFAE38FFu, true);
			}

			const int barTop = mixerY0 + 22;
			const int barH = 104;
			const int barBottom = barTop + barH;
			const int volW = std::max(18, meterCardW - 28);
			const int volX = cx + 8;

			FillRect2D(fb, volX, barTop, volW, barH, 0x05080EFFu);
			DrawRectOutline2D(fb, volX, barTop, volW, barH, 0x243850FFu);

			// 75% Drive Zone line (and 65% cool-off target line when overheated)
			const int driveY = barBottom - static_cast<int>(0.75f * static_cast<float>(barH));
			DrawLineClipped(fb, static_cast<float>(volX - 2), static_cast<float>(driveY),
							static_cast<float>(volX + volW + 2), static_cast<float>(driveY), 0xFFAE38FFu, false);
			if (overheated) {
				const int coolY = barBottom - static_cast<int>(0.65f * static_cast<float>(barH));
				DrawLineClipped(fb, static_cast<float>(volX - 2), static_cast<float>(coolY),
								static_cast<float>(volX + volW + 2), static_cast<float>(coolY), 0x38FF9CFFu, false);
			}

			if (unlocked && vol > 0.0f) {
				const int fillH = static_cast<int>(vol * static_cast<float>(barH - 2));
				const uint32_t fCol = (vol >= kDjDriveZoneThreshold && !overheated)
					? LerpColor(theme.primaryColor, theme.overdriveColor, 0.45f)
					: theme.primaryColor;
				FillRectAdditive2D(fb, volX + 2, barBottom - 1 - fillH, volW - 4, fillH, fCol);
			}

			// Thin Peak Gauge bar
			const int pkX = volX + volW + 4;
			const int pkW = 8;
			FillRect2D(fb, pkX, barTop, pkW, barH, 0x05080EFFu);
			DrawRectOutline2D(fb, pkX, barTop, pkW, barH, 0x243850FFu);
			if (unlocked && peak > 0.0f) {
				const int pkH = static_cast<int>(peak * static_cast<float>(barH - 2));
				FillRectAdditive2D(fb, pkX + 1, barBottom - 1 - pkH, pkW - 2, pkH, overheated ? 0xFF3824FFu : 0xFF42D0FFu);
			}

			const char* stateLbl = !unlocked ? "LOCK"
				: (overheated ? "COOL<=65%"
				: (t.busAltActive[b] ? "PAD" : (filterLatched ? "FX" : "OK")));
			const uint32_t stateCol = !unlocked ? 0x5A6A80FFu
				: (overheated ? 0xFFAE38FFu
				: (t.busAltActive[b] ? 0x38FF9CFFu : (filterLatched ? 0xFFAE38FFu : 0xA8C8E0FFu)));
			DrawPixelText(fb, cx + 6, mixerY0 + mixerH - 34, stateLbl, 1, stateCol, false);

			char pctBuf[16]{};
			std::snprintf(pctBuf, sizeof(pctBuf), "%d%%", static_cast<int>(vol * 100.0f + 0.5f));
			DrawPixelText(fb, cx + 6, mixerY0 + mixerH - 18, pctBuf, 1, 0xE6F6FFFFu, false);
		}

		// 5. Compact Bottom-Right Deck Status Pills + Active .wav Sample Indicator
		const int rightX0 = lane.right + 14;
		const int rightW = std::max(180, screenWidth_ - rightX0 - 14);
		const int rightY0 = screenHeight_ - 130;

		FillRect2D(fb, rightX0, rightY0, rightW, 114, 0x080D16D8u);
		DrawRectOutline2D(fb, rightX0, rightY0, rightW, 114, 0x204068FFu);

		const int pillW = std::max(44, (rightW - 30) / 4);
		const auto drawDeckPill = [&](int idx, const char* lbl, bool active, uint32_t col) {
			const int px = rightX0 + 8 + idx * (pillW + 4);
			const int py = rightY0 + 10;
			FillRect2D(fb, px, py, pillW, 20, active ? ScaleColor(col, 0.35f) : 0x101826FFu);
			DrawRectOutline2D(fb, px, py, pillW, 20, active ? col : 0x2B4058FFu);
			DrawPixelText(fb, px + 4, py + 6, lbl, 1, active ? 0xFFFFFFFFu : 0x7A92AEFFu, false);
		};
		const uint8_t actBus = std::min<uint8_t>(game_.ActiveBus(), static_cast<uint8_t>(audio::kDjBusCount - 1u));
		const audio::BusLoopState actLoopState = t.busLoopState[actBus];
		const uint32_t loopPillCol = (actLoopState == audio::BusLoopState::Recording ||
									  actLoopState == audio::BusLoopState::CountIn)
			? 0xFF2848FFu
			: ((actLoopState == audio::BusLoopState::WaitingForBar) ? 0xFFAE38FFu : 0x48F8FFFFu);
		drawDeckPill(0, "1:FLT", t.busFilterLatched[actBus], 0xFFAE38FFu);
		drawDeckPill(1, "2:PAD", t.busAltActive[actBus], 0x38FF9CFFu);
		drawDeckPill(2, "3:FIL", t.fillArmed, 0xFF42D0FFu);
		drawDeckPill(3, "SPC:LOOP", actLoopState != audio::BusLoopState::Idle, loopPillCol);

		// Active .wav sample name for active bus
		const audio::SampleCategory cat = CurrentCategoryForBus(game_.ActiveBus());
		const std::string cleanSample = TruncateUpperStage(audio_.GetActiveSampleName(cat), 26);
		char catLine[48]{};
		std::snprintf(catLine, sizeof(catLine), "WAV [%s]", audio::SampleCategoryName(cat));
		DrawPixelText(fb, rightX0 + 10, rightY0 + 42, catLine, 1, GetBusVisualTheme(game_.ActiveBus()).primaryColor, false);
		DrawPixelText(fb, rightX0 + 10, rightY0 + 56, cleanSample.c_str(), 1, 0xE6F6FFFFu, false);

		DrawPixelText(fb, rightX0 + 10, rightY0 + 78,
					  game_.IsBonusFlightActive() ? "WASD/ARROWS:2D FLIGHT  SPC:LOOP" : "A/D:MOVE  Q/E:BUS  W/S:VOL",
					  1, 0x84B4D8FFu, false);
		DrawPixelText(fb, rightX0 + 10, rightY0 + 92, "SPC:LOOP  [/]:WAV  U:ALL  R:RETRY", 1, 0x84B4D8FFu, false);

		// 6. Outcome Overlay (Completed / Failed)
		if (game_.Outcome() != StageOutcome::Playing) {
			const int boxW = std::min(420, lane.width - 32);
			const int boxH = 128;
			const int boxX = (lane.left + lane.right - boxW) / 2;
			const int boxY = (lane.top + lane.bottom - boxH) / 2;
			const bool won = (game_.Outcome() == StageOutcome::Completed);
			const uint32_t border = won ? 0x38FF9CFFu : 0xFF2848FFu;

			FillRect2D(fb, boxX, boxY, boxW, boxH, 0x070B14EEu);
			DrawRectOutline2D(fb, boxX, boxY, boxW, boxH, border);

			const char* title = won ? "STAGE COMPLETE!" : "SHIELDS DEPLETED";
			const int tw = MeasurePixelTextWidth(title, 2);
			DrawPixelText(fb, boxX + (boxW - tw) / 2, boxY + 18, title, 2, border, false);

			char statsBuf[64]{};
			std::snprintf(statsBuf, sizeof(statsBuf), "FINAL SCORE: %lld   BOSSES: %d/2",
						  static_cast<long long>(game_.Score()),
						  game_.BossesDefeated());
			const int sw = MeasurePixelTextWidth(statsBuf, 1);
			DrawPixelText(fb, boxX + (boxW - sw) / 2, boxY + 58, statsBuf, 1, 0xE6F6FFFFu, false);

			const char* hint = won ? "PRESS R OR N FOR NEW MIX" : "PRESS R TO RETRY";
			const int hw = MeasurePixelTextWidth(hint, 1);
			DrawPixelText(fb, boxX + (boxW - hw) / 2, boxY + 88, hint, 1, 0x70D8FFFFu, false);
		}
	}

} // namespace game
