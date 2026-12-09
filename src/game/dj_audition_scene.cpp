#include "game/dj_audition_scene.h"

#include "game/vfx_renderer.h"
#include "music_core/pitch.h"
#include "music_core/stage_blueprint.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace game {
	namespace {

		constexpr std::array<audio::SampleCategory, 3> kBus0Categories = {
			audio::SampleCategory::Kick,
			audio::SampleCategory::Riser,
			audio::SampleCategory::Impact
		};
		constexpr std::array<audio::SampleCategory, 6> kBus1Categories = {
			audio::SampleCategory::Snare,
			audio::SampleCategory::Clap,
			audio::SampleCategory::HatClosed,
			audio::SampleCategory::HatOpen,
			audio::SampleCategory::Perc,
			audio::SampleCategory::Cymbal
		};
		constexpr std::array<audio::SampleCategory, 2> kBus2Categories = {
			audio::SampleCategory::SubWavetable,
			audio::SampleCategory::BassWavetable
		};
		constexpr std::array<audio::SampleCategory, 2> kBus3Categories = {
			audio::SampleCategory::PadWavetable,
			audio::SampleCategory::LeadWavetable
		};

		constexpr std::array<uint32_t, 4> kBusColors = {
			0xFF4268FFu, // Bus 0: Kick & Rumble (Crimson Neon)
			0x24F0FFFFu, // Bus 1: Hats & Perc (Electric Cyan)
			0x38FF9CFFu, // Bus 2: Acid / Sub (Acid Emerald)
			0xC864FFFFu  // Bus 3: Warehouse Synth (Ultraviolet)
		};

		const char* BusShortTitle(uint8_t busIdx) noexcept {
			switch (busIdx) {
			case 0u: return "BUS 1: KICK+RUMBLE";
			case 1u: return "BUS 2: HATS+PERC";
			case 2u: return "BUS 3: ACID/SUB";
			case 3u: return "BUS 4: WAREHOUSE";
			default: return "BUS";
			}
		}

		const char* BusMutatorLabel(uint8_t busIdx, bool altActive) noexcept {
			switch (busIdx) {
			case 0u: return altActive ? "PAD: ROLLING SUB" : "MODE: 909 KICK";
			case 1u: return altActive ? "PAD: OPEN HAT LIFT" : "MODE: 909 HATS";
			case 2u: return altActive ? "PAD: ACID SLIDE" : "MODE: ROLLING SUB";
			case 3u: return altActive ? "PAD: CHORD LIFT" : "MODE: HYPNOTIC ARP";
			default: return "MODE: DEFAULT";
			}
		}

		const char* SectionTitle(uint8_t kind) noexcept {
			return music::StageSectionKindName(static_cast<music::StageSectionKind>(kind));
		}

		std::string TruncateUpper(std::string_view text, size_t maxChars) {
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

	} // namespace

	DjAuditionScene::DjAuditionScene(audio::DjAudioEngine& audioEngine, int screenWidth, int screenHeight)
		: audio_(audioEngine)
		, screenWidth_(screenWidth)
		, screenHeight_(screenHeight) {
		TryAttachFirstGamepad();
		latestTelemetry_ = audio_.ReadTelemetry();
		prevHitCounts_ = latestTelemetry_.busHitCounter;
	}

	DjAuditionScene::~DjAuditionScene() {
		Shutdown();
	}

	void DjAuditionScene::Shutdown() {
		DetachGamepad();
	}

	const char* DjAuditionScene::Name() const {
		return "v2.0 Dark Techno Mixer Audition";
	}

	void DjAuditionScene::TryAttachFirstGamepad() {
		if (gamepad_ != nullptr) {
			return;
		}
		int count = 0;
		SDL_JoystickID* ids = SDL_GetGamepads(&count);
		if (ids != nullptr) {
			for (int i = 0; i < count; ++i) {
				SDL_Gamepad* pad = SDL_OpenGamepad(ids[i]);
				if (pad != nullptr) {
					gamepad_ = pad;
					gamepadId_ = static_cast<uint32_t>(ids[i]);
					break;
				}
			}
			SDL_free(ids);
		}
	}

	void DjAuditionScene::DetachGamepad() {
		if (gamepad_ != nullptr) {
			SDL_CloseGamepad(gamepad_);
			gamepad_ = nullptr;
			gamepadId_ = 0u;
		}
	}

	audio::SampleCategory DjAuditionScene::CurrentCategoryForBus(uint8_t busIdx) const noexcept {
		switch (busIdx) {
		case 0u: return kBus0Categories[busCatCursor_[0] % kBus0Categories.size()];
		case 1u: return kBus1Categories[busCatCursor_[1] % kBus1Categories.size()];
		case 2u: return kBus2Categories[busCatCursor_[2] % kBus2Categories.size()];
		case 3u:
		default: return kBus3Categories[busCatCursor_[3] % kBus3Categories.size()];
		}
	}

	void DjAuditionScene::CycleCategoryForActiveBus() noexcept {
		const uint8_t b = std::min<uint8_t>(selectedBus_, 3u);
		switch (b) {
		case 0u: busCatCursor_[0] = (busCatCursor_[0] + 1u) % kBus0Categories.size(); break;
		case 1u: busCatCursor_[1] = (busCatCursor_[1] + 1u) % kBus1Categories.size(); break;
		case 2u: busCatCursor_[2] = (busCatCursor_[2] + 1u) % kBus2Categories.size(); break;
		case 3u:
		default: busCatCursor_[3] = (busCatCursor_[3] + 1u) % kBus3Categories.size(); break;
		}
	}

	void DjAuditionScene::HandleEvent(const SDL_Event& event) {
		if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
			TryAttachFirstGamepad();
			return;
		}
		if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
			if (gamepad_ != nullptr && event.gdevice.which == gamepadId_) {
				DetachGamepad();
				TryAttachFirstGamepad();
			}
			return;
		}
		if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
			if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
				selectedBus_ = static_cast<uint8_t>((selectedBus_ + 3u) % 4u);
				audio_.SetActiveBus(selectedBus_);
			} else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
				selectedBus_ = static_cast<uint8_t>((selectedBus_ + 1u) % 4u);
				audio_.SetActiveBus(selectedBus_);
			} else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_WEST) {
				audio_.ToggleActiveBusFilter();
			} else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) {
				audio_.ArmQuantizedFillForActiveBus();
			} else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) {
				audio_.PressActiveBusLooper();
			}
			return;
		}

		if (event.type == SDL_EVENT_KEY_UP) {
			if (event.key.key == SDLK_2) {
				perfPadHeld_ = false;
				audio_.SetActiveBusPerfPadHeld(false);
			}
			return;
		}

		if (event.type != SDL_EVENT_KEY_DOWN) {
			return;
		}

		const SDL_Keycode key = event.key.key;
		const bool isRepeat = event.key.repeat;

		switch (key) {
		case SDLK_Q:
			if (!isRepeat) {
				selectedBus_ = static_cast<uint8_t>((selectedBus_ + 3u) % 4u);
				audio_.SetActiveBus(selectedBus_);
			}
			break;

		case SDLK_E:
			if (!isRepeat) {
				selectedBus_ = static_cast<uint8_t>((selectedBus_ + 1u) % 4u);
				audio_.SetActiveBus(selectedBus_);
			}
			break;

		case SDLK_1:
			if (!isRepeat) {
				audio_.ToggleActiveBusFilter();
			}
			break;

		case SDLK_2:
			if (!isRepeat) {
				perfPadHeld_ = true;
				audio_.SetActiveBusPerfPadHeld(true);
			}
			break;

		case SDLK_3:
			if (!isRepeat) {
				audio_.ArmQuantizedFillForActiveBus();
			}
			break;

		case SDLK_SPACE:
		case SDLK_4:
			if (!isRepeat) {
				audio_.PressActiveBusLooper();
			}
			break;

		case SDLK_B:
			if (!isRepeat) {
				audio_.NotifyMidBossDefeated();
				transitionFlash_ = 1.0f;
			}
			break;

		case SDLK_N:
			if (!isRepeat) {
				++currentSeed_;
				audio_.StartNewStage(currentSeed_);
				transitionFlash_ = 1.0f;
			}
			break;

		case SDLK_U:
			if (!isRepeat) {
				audio_.UnlockAllBuses();
			}
			break;

		case SDLK_TAB:
			if (!isRepeat) {
				CycleCategoryForActiveBus();
			}
			break;

		case SDLK_LEFTBRACKET:
			if (!isRepeat) {
				audio_.CycleSample(CurrentCategoryForBus(selectedBus_), -1);
			}
			break;

		case SDLK_RIGHTBRACKET:
			if (!isRepeat) {
				audio_.CycleSample(CurrentCategoryForBus(selectedBus_), +1);
			}
			break;

		case SDLK_P:
			if (!isRepeat) {
				playing_ = !playing_;
				audio_.SetPlaying(playing_);
			}
			break;

		default:
			break;
		}
	}

	void DjAuditionScene::Update(float deltaTime, const bool* keyState) {
		const float dt = std::clamp(deltaTime, 0.0001f, 0.05f);

		// Continuous volume fader control via W/S, Up/Down, or Gamepad R2/L2
		float volDelta = 0.0f;
		if (keyState != nullptr) {
			if (keyState[SDL_SCANCODE_W] || keyState[SDL_SCANCODE_UP]) {
				volDelta += 0.65f * dt;
			}
			if (keyState[SDL_SCANCODE_S] || keyState[SDL_SCANCODE_DOWN]) {
				volDelta -= 0.65f * dt;
			}
		}

		if (gamepad_ != nullptr) {
			const float r2 = static_cast<float>(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) / 32767.0f;
			const float l2 = static_cast<float>(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767.0f;
			if (r2 > 0.15f) {
				volDelta += r2 * 0.70f * dt;
			}
			if (l2 > 0.15f) {
				volDelta -= l2 * 0.70f * dt;
			}
			const bool key2Held = (keyState != nullptr) && keyState[SDL_SCANCODE_2];
			const bool padNorthHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_NORTH);
			const bool nextPerfHeld = key2Held || padNorthHeld;
			if (nextPerfHeld != perfPadHeld_) {
				perfPadHeld_ = nextPerfHeld;
				audio_.SetActiveBusPerfPadHeld(perfPadHeld_);
			}
		}

		if (std::abs(volDelta) > 1e-5f) {
			audio_.NudgeActiveBusVolume(volDelta);
		}

		latestTelemetry_ = audio_.ReadTelemetry();
		selectedBus_ = latestTelemetry_.activeBus;

		for (size_t b = 0u; b < audio::kDjBusCount; ++b) {
			if (latestTelemetry_.busHitCounter[b] != prevHitCounts_[b]) {
				prevHitCounts_[b] = latestTelemetry_.busHitCounter[b];
				busHitFlashes_[b] = 1.0f;
			} else {
				busHitFlashes_[b] = std::max(0.0f, busHitFlashes_[b] - dt * 5.2f);
			}
		}

		transitionFlash_ = std::max(0.0f, transitionFlash_ - dt * 2.4f);
	}

	void DjAuditionScene::Render(Framebuffer& fb, Depthbuffer& db, [[maybe_unused]] float elapsedSeconds) {
		DecayFramebuffer(fb, 0.80f);
		db.Clear(1.0f);

		const audio::DjTelemetry& t = latestTelemetry_;
		const int w = screenWidth_;
		const int h = screenHeight_;

		// Outer kick-reactive warehouse frame
		const uint32_t frameColor = t.breakdownMergeActive
			? LerpColor(0x38FF9CFFu, 0xFFFFFFFFu, t.rmsEnergy * 0.6f)
			: LerpColor(0x1E324CFFu, 0x24F0FFFFu, t.kickPulse * 0.85f + transitionFlash_ * 0.5f);
		DrawRectOutline2D(fb, 12, 12, w - 24, h - 24, frameColor);
		DrawRectOutline2D(fb, 14, 14, w - 28, h - 28, ScaleColor(frameColor, 0.45f));

		// Header Panel
		FillRect2D(fb, 24, 22, w - 48, 66, 0x0A101BFFu);
		DrawRectOutline2D(fb, 24, 22, w - 48, 66, 0x204068FFu);

		const music::Key activeKey{
			static_cast<music::PitchClass>(t.keyRoot % 12u),
			static_cast<music::ScaleType>(t.keyScale % 10u)
		};
		std::array<char, 64> keyBuf{};
		music::FormatKeyName(activeKey, keyBuf.data(), keyBuf.size());

		char headerLeft[160]{};
		std::snprintf(headerLeft, sizeof(headerLeft),
					  "V2.0 DARK TECHNO | %s | %.0f BPM | SEED %u",
					  keyBuf.data(),
					  t.bpm,
					  t.stageSeed);
		DrawPixelText(fb, 36, 32, headerLeft, 2, 0xE6F6FFFFu, false);

		char headerSub[160]{};
		std::snprintf(headerSub, sizeof(headerSub),
					  "BAR %02u/%02u | PHRASE %u/4 | %s%s%s",
					  static_cast<unsigned>(t.currentBar + 1u),
					  static_cast<unsigned>(t.totalBars),
					  static_cast<unsigned>(t.barInPhrase + 1u),
					  SectionTitle(t.sectionKind),
					  t.breakdownMergeActive ? " [MERGE]" : (t.midBossDefeated ? " [BOSS OK]" : ""),
					  t.playing ? "" : " [PAUSED]");
		const uint32_t subColor = t.breakdownMergeActive ? 0x38FF9CFFu : 0x70D8FFFFu;
		DrawPixelText(fb, 36, 58, headerSub, 2, subColor, false);

		// 4-Bar Phrase LED indicator on top right
		for (int b = 0; b < 4; ++b) {
			const int bx = w - 210 + b * 24;
			const int by = 34;
			const bool isCurrentBarInPhrase = (b == static_cast<int>(t.barInPhrase));
			const uint32_t ledCol = isCurrentBarInPhrase
				? LerpColor(0x3080C0FFu, 0xFF4268FFu, std::max(0.4f, t.kickPulse))
				: (b < static_cast<int>(t.barInPhrase) ? 0x204A6EFFu : 0x121E30FFu);
			FillRect2D(fb, bx, by, 16, 16, ledCol);
			DrawRectOutline2D(fb, bx, by, 16, 16, isCurrentBarInPhrase ? 0xFFFFFFFFu : 0x4078A8FFu);
		}
		DrawPixelText(fb, w - 102, 37, "KICK", 1, 0x9AC8E8FFu, false);
		FillRectAdditive2D(fb, w - 102, 48, static_cast<int>(64.0f * t.kickPulse), 6, 0xFF4268FFu);

		// FX Deck Status Pills (Top Right Row 2)
		const auto drawPill = [&](int px, int py, int pw, const char* label, bool active, uint32_t activeCol) {
			FillRect2D(fb, px, py, pw, 18, active ? ScaleColor(activeCol, 0.35f) : 0x101826FFu);
			DrawRectOutline2D(fb, px, py, pw, 18, active ? activeCol : 0x2B4058FFu);
			DrawPixelText(fb, px + 8, py + 5, label, 1, active ? 0xFFFFFFFFu : 0x6A829EFFu, false);
		};
		drawPill(w - 436, 62, 130, "[1] BUS FX LATCH", t.busFilterLatched[selectedBus_], 0xFFAE38FFu);
		drawPill(w - 298, 62, 130, "[2] PERF PAD", t.busAltActive[selectedBus_], 0x38FF9CFFu);
		drawPill(w - 160, 62, 124, "[3] TRACK FILL", t.fillArmed, 0xFF42D0FFu);

		// Spectrum & Waveform Row (y: 100..250)
		const int specX = 24;
		const int specY = 100;
		const int specW = (w - 64) / 2;
		const int specH = 148;
		FillRect2D(fb, specX, specY, specW, specH, 0x070B14FFu);
		DrawRectOutline2D(fb, specX, specY, specW, specH, 0x1E3450FFu);
		DrawPixelText(fb, specX + 10, specY + 8, "32-BAND FFT SPECTRUM", 1, 0x7AB2D8FFu, false);

		const int barPlotX = specX + 12;
		const int barPlotW = specW - 24;
		const int barPlotBottom = specY + specH - 12;
		const int barMaxH = specH - 34;
		const int slotW = std::max(4, barPlotW / static_cast<int>(audio::kSpectrumBands));
		for (size_t b = 0u; b < audio::kSpectrumBands; ++b) {
			const float val = std::clamp(t.spectrum[b], 0.0f, 1.0f);
			const int bh = std::max(2, static_cast<int>(val * static_cast<float>(barMaxH)));
			const int bx = barPlotX + static_cast<int>(b) * slotW;
			const int by = barPlotBottom - bh;
			const float frac = static_cast<float>(b) / static_cast<float>(audio::kSpectrumBands - 1u);
			const uint32_t col = LerpColor(0xFF4268FFu, 0x24F0FFFFu, frac);
			FillRectAdditive2D(fb, bx, by, std::max(2, slotW - 3), bh, col);
		}

		const int waveX = specX + specW + 16;
		const int waveY = specY;
		const int waveW = w - 24 - waveX;
		const int waveH = specH;
		FillRect2D(fb, waveX, waveY, waveW, waveH, 0x070B14FFu);
		DrawRectOutline2D(fb, waveX, waveY, waveW, waveH, 0x1E3450FFu);
		DrawPixelText(fb, waveX + 10, waveY + 8, "STEREO MASTER WAVEFORM", 1, 0x7AB2D8FFu, false);

		const int midY = waveY + waveH / 2 + 6;
		const float waveAmp = static_cast<float>(waveH / 2 - 22);
		DrawLineClipped(fb,
						static_cast<float>(waveX + 10),
						static_cast<float>(midY),
						static_cast<float>(waveX + waveW - 10),
						static_cast<float>(midY),
						0x182A3EFFu,
						false);
		for (size_t i = 1u; i < t.waveform.size(); ++i) {
			const float x0 = static_cast<float>(waveX + 10) +
							 (static_cast<float>(i - 1u) / 255.0f) * static_cast<float>(waveW - 20);
			const float x1 = static_cast<float>(waveX + 10) +
							 (static_cast<float>(i) / 255.0f) * static_cast<float>(waveW - 20);
			const float y0 = static_cast<float>(midY) - std::clamp(t.waveform[i - 1u], -1.0f, 1.0f) * waveAmp;
			const float y1 = static_cast<float>(midY) - std::clamp(t.waveform[i], -1.0f, 1.0f) * waveAmp;
			DrawLineClipped(fb, x0, y0, x1, y1, 0x38FF9CFFu, true);
		}

		// 4-Bus Mixer Console (y: 264..660)
		const int deckTop = 264;
		const int deckH = 394;
		const int totalGap = 16 * 3;
		const int busW = (w - 48 - totalGap) / 4;

		for (uint8_t b = 0u; b < audio::kDjBusCount; ++b) {
			const int bx = 24 + static_cast<int>(b) * (busW + 16);
			const int by = deckTop;
			const bool isSelected = (b == selectedBus_);
			const bool unlocked = t.busUnlocked[b];
			const bool overheated = t.busWeaponOverheated[b];
			const float vol = std::clamp(t.busVolume[b], 0.0f, 1.0f);
			const float peak = std::clamp(t.busPeakGauge[b], 0.0f, 1.0f);
			const uint32_t busCol = kBusColors[b];

			const uint32_t panelBg = isSelected ? 0x0E1828FFu : 0x090F19FFu;
			const uint32_t borderCol = isSelected
				? LerpColor(busCol, 0xFFFFFFFFu, busHitFlashes_[b] * 0.55f)
				: (unlocked ? ScaleColor(busCol, 0.45f) : 0x202838FFu);

			FillRect2D(fb, bx, by, busW, deckH, panelBg);
			DrawRectOutline2D(fb, bx, by, busW, deckH, borderCol);
			if (isSelected) {
				DrawRectOutline2D(fb, bx + 2, by + 2, busW - 4, deckH - 4, ScaleColor(busCol, 0.65f));
			}

			// Title + Active Marker
			DrawPixelText(fb, bx + 12, by + 12, BusShortTitle(b), 1, unlocked ? busCol : 0x566478FFu, false);
			if (isSelected) {
				DrawPixelText(fb, bx + busW - 54, by + 12, "[ACTIVE]", 1, 0xFFFFFFFFu, false);
			}

			// Mutator / Filter / Overheat / Lock Status
			const uint8_t unlockBar = audio_.CurrentBlueprint().mixer.buses[b].unlockBar;
			char statusBuf[48]{};
			if (!unlocked) {
				std::snprintf(statusBuf, sizeof(statusBuf), "LOCKED (BAR %u)", static_cast<unsigned>(unlockBar + 1u));
			} else if (overheated) {
				std::snprintf(statusBuf, sizeof(statusBuf), "OVERHEAT (COOL <=65%%)");
			} else {
				std::snprintf(statusBuf, sizeof(statusBuf), "%s%s",
							  BusMutatorLabel(b, t.busAltActive[b]),
							  t.busFilterLatched[b] ? " +FX" : "");
			}
			const uint32_t statusCol = !unlocked ? 0x5E6E82FFu
				: (overheated ? 0xFFAE38FFu : (t.busAltActive[b] ? 0x38FF9CFFu : 0xA8C8E0FFu));
			DrawPixelText(fb, bx + 12, by + 28, statusBuf, 1, statusCol, false);

			// Beat Hit Flash LED + Hit Counter
			const int ledX = bx + 12;
			const int ledY = by + 46;
			const uint32_t hitLed = LerpColor(0x162232FFu, busCol, busHitFlashes_[b]);
			FillRect2D(fb, ledX, ledY, 20, 12, hitLed);
			DrawRectOutline2D(fb, ledX, ledY, 20, 12, ScaleColor(busCol, 0.7f));
			char hitsBuf[32]{};
			std::snprintf(hitsBuf, sizeof(hitsBuf), "HITS: %u", static_cast<unsigned>(t.busHitCounter[b]));
			DrawPixelText(fb, ledX + 28, ledY + 2, hitsBuf, 1, 0x8EB4D4FFu, false);

			// Vertical Volume Fader + Peak Gauge Bars
			const int meterTop = by + 72;
			const int meterH = 220;
			const int meterBottom = meterTop + meterH;
			const int faderX = bx + 28;
			const int faderW = 74;

			FillRect2D(fb, faderX, meterTop, faderW, meterH, 0x05080EFFu);
			DrawRectOutline2D(fb, faderX, meterTop, faderW, meterH, 0x263A54FFu);

			// Drive Zone (75%+) highlight region & marker line
			const int driveY = meterBottom - static_cast<int>(0.75f * static_cast<float>(meterH));
			FillRect2D(fb, faderX + 1, meterTop + 1, faderW - 2, driveY - meterTop, 0x1D1018FFu);
			DrawLineClipped(fb,
							static_cast<float>(faderX - 6),
							static_cast<float>(driveY),
							static_cast<float>(faderX + faderW + 6),
							static_cast<float>(driveY),
							0xFFAE38FFu,
							false);
			DrawPixelText(fb, faderX + faderW + 10, driveY - 3, "75% DRV", 1, 0xFFAE38FFu, false);

			if (unlocked && vol > 0.0f) {
				const int fillH = static_cast<int>(vol * static_cast<float>(meterH - 2));
				const uint32_t faderCol = (vol >= 0.75f && !overheated)
					? LerpColor(busCol, 0xFFFFFFFFu, 0.35f)
					: busCol;
				FillRectAdditive2D(fb, faderX + 2, meterBottom - 1 - fillH, faderW - 4, fillH, faderCol);
			}

			char volPct[16]{};
			std::snprintf(volPct, sizeof(volPct), "%3d%%", static_cast<int>(vol * 100.0f + 0.5f));
			DrawPixelText(fb, faderX + 18, meterBottom + 8, volPct, 1, 0xFFFFFFFFu, false);
			DrawPixelText(fb, faderX + 16, meterBottom + 20, "FADER", 1, 0x7090B0FFu, false);

			// Peak Gauge Bar
			const int peakX = faderX + faderW + 76;
			const int peakW = 28;
			FillRect2D(fb, peakX, meterTop, peakW, meterH, 0x05080EFFu);
			DrawRectOutline2D(fb, peakX, meterTop, peakW, meterH, 0x263A54FFu);
			if (unlocked && peak > 0.0f) {
				const int pFillH = static_cast<int>(peak * static_cast<float>(meterH - 2));
				const uint32_t pCol = overheated ? 0xFFAE38FFu : 0xFF42D0FFu;
				FillRectAdditive2D(fb, peakX + 2, meterBottom - 1 - pFillH, peakW - 4, pFillH, pCol);
			}
			DrawPixelText(fb, peakX - 2, meterBottom + 8, "PEAK", 1, 0xFF42D0FFu, false);
			char peakPct[16]{};
			std::snprintf(peakPct, sizeof(peakPct), "%3d%%", static_cast<int>(peak * 100.0f + 0.5f));
			DrawPixelText(fb, peakX - 2, meterBottom + 20, peakPct, 1, 0xA8C8E0FFu, false);

			// Loaded Sample Category + Filename Footer inside Bus Card
			const audio::SampleCategory cat = CurrentCategoryForBus(b);
			const size_t catCount = audio_.GetCategorySampleCount(cat);
			const std::string_view sampleName = audio_.GetActiveSampleName(cat);
			const std::string cleanName = TruncateUpper(sampleName, 34);

			FillRect2D(fb, bx + 10, by + deckH - 54, busW - 20, 42, 0x060A12FFu);
			DrawRectOutline2D(fb, bx + 10, by + deckH - 54, busW - 20, 42, 0x1E3048FFu);

			char catLine[48]{};
			std::snprintf(catLine, sizeof(catLine), "%s (%u)", audio::SampleCategoryName(cat), static_cast<unsigned>(catCount));
			DrawPixelText(fb, bx + 16, by + deckH - 46, catLine, 1, busCol, false);
			DrawPixelText(fb, bx + 16, by + deckH - 28, cleanName.c_str(), 1, 0xE6F6FFFFu, false);
		}

		// Controls Footer
		DrawPixelText(fb,
					  26,
					  h - 42,
					  "Q/E:BUS  W/S:VOL  1:FX(LATCH)  2:PERF(HOLD)  3:FILL  SPC:LOOP  B:BOSS  U:UNLOCK  N:SEED  [/]:SAMPLE  P:PAUSE  F1:MODE",
					  1,
					  0x84B4D8FFu,
					  false);
	}

} // namespace game
