#include "game/special_system.h"

#include "math/transform.h"
#include "music_core/theory_composer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;
		constexpr float kCoreDespawnY = -kArenaHalfH - 1.5f;
		constexpr float kCoreCollectRadius = 1.08f;
		constexpr float kSoloOrbCollectRadius = 1.18f;

		void DrawHudTextShadowed(Framebuffer& fb, int x, int y, const char* text, int scale, uint32_t color, bool additive = false) noexcept {
			DrawPixelText(fb, x + scale, y + scale, text, scale, 0x060810FFu, false);
			DrawPixelText(fb, x, y, text, scale, color, additive);
		}

	} // namespace

	const char* SpecialSystem::SpecialName(music::GenreId genre) noexcept {
		switch (genre) {
		case music::GenreId::MelodicHouse: return "VELVET BRIDGE";
		case music::GenreId::GrooveMetal: return "SHRED SOLO";
		case music::GenreId::SymphonicMetal: return "VIRTUOSO CADENZA";
		case music::GenreId::DarkTechno: return "ACID HYPNOSIS";
		case music::GenreId::Dubstep:
		default: return "RIDDIM OVERLOAD";
		}
	}

	uint32_t SpecialSystem::SpecialColor(music::GenreId genre) noexcept {
		switch (genre) {
		case music::GenreId::MelodicHouse: return 0x48F8FFFFu;
		case music::GenreId::GrooveMetal: return 0xFF5838FFu;
		case music::GenreId::SymphonicMetal: return 0xFFD850FFu;
		case music::GenreId::DarkTechno: return 0x68FF88FFu;
		case music::GenreId::Dubstep:
		default: return 0xC058FFFFu;
		}
	}

	void SpecialSystem::SetMusicContext(music::Key key, const music::ChordProgression& prog) noexcept {
		key_ = key;
		prog_ = prog;
		hasMusicContext_ = true;
	}

	void SpecialSystem::Reset() noexcept {
		charge_ = 0.0f;
		active_ = false;
		activeGenre_ = music::GenreId::DarkTechno;
		elapsedBars_ = 0u;
		lastTelemetryBar_ = 0u;
		hasTelemetryBarBaseline_ = false;
		fallbackBarAccum_ = 0.0;
		activeTimer_ = 0.0f;
		totalDurationEst_ = 14.5f;
		velvetBlend_ = 0.0f;
		soloStreak_ = 0;
		soloNotesHit_ = 0;
		soloNotesMissed_ = 0;
		cores_.fill(SpecialCorePickup{});
		soloOrbs_.fill(SoloRibbonOrb{});
		shockwaves_.fill(SpecialShockwave{});
	}

	void SpecialSystem::Cancel(audio::AudioEngine& audio) noexcept {
		if (active_) {
			active_ = false;
			audio.SetGenreSpecialActive(false, activeGenre_);
		}
		elapsedBars_ = 0u;
		hasTelemetryBarBaseline_ = false;
		fallbackBarAccum_ = 0.0;
		activeTimer_ = 0.0f;
		soloStreak_ = 0;
		soloOrbs_.fill(SoloRibbonOrb{});
		cores_.fill(SpecialCorePickup{});
		shockwaves_.fill(SpecialShockwave{});
	}

	void SpecialSystem::AddCharge(float amount, bool allowed) noexcept {
		if (!allowed || active_ || amount <= 0.0f) {
			return;
		}
		charge_ = std::clamp(charge_ + amount, 0.0f, kMaxCharge);
	}

	void SpecialSystem::InstantCharge() noexcept {
		if (!active_) {
			charge_ = kMaxCharge;
		}
	}

	bool SpecialSystem::SpawnSpecialCore(float x, float y) noexcept {
		for (SpecialCorePickup& c : cores_) {
			if (!c.active) {
				c.x = std::clamp(x, -kArenaHalfW + 1.25f, kArenaHalfW - 1.25f);
				c.y = y;
				c.vx = (c.x >= 0.0f) ? -0.45f : 0.45f;
				c.spin = 0.0f;
				c.active = true;
				return true;
			}
		}
		return false;
	}

	bool SpecialSystem::TryActivate(music::GenreId genre,
									double bpm,
									uint32_t currentBar,
									float baseScrollSpeed,
									bool isFreeFlight,
									bool inBreakdown,
									audio::AudioEngine& audio,
									VfxRenderer& vfx,
									SpecialFrameEvents& outEvents) noexcept {
		if (!isFreeFlight || inBreakdown || active_ || charge_ < kMaxCharge) {
			return false;
		}

		const double clampedBpm = std::clamp(bpm, 40.0, 240.0);
		charge_ = 0.0f;
		active_ = true;
		activeGenre_ = genre;
		elapsedBars_ = 0u;
		lastTelemetryBar_ = currentBar;
		hasTelemetryBarBaseline_ = audio.IsAudioReady();
		fallbackBarAccum_ = 0.0;
		activeTimer_ = 0.0f;
		totalDurationEst_ = static_cast<float>(static_cast<double>(kSpecialDurationBars) * 4.0 * 60.0 / clampedBpm);
		soloStreak_ = 0;
		soloNotesHit_ = 0;
		soloNotesMissed_ = 0;
		soloOrbs_.fill(SoloRibbonOrb{});

		audio.SetGenreSpecialActive(true, genre);
		outEvents.triggerSpecialActivatedBanner = true;

		const uint32_t col = SpecialColor(genre);
		vfx.TriggerRailFlash(col, 1.0f);
		vfx.TriggerWingFlashWave(col);

		if (genre == music::GenreId::GrooveMetal || genre == music::GenreId::SymphonicMetal) {
			outEvents.shouldClearEnemiesForSolo = true;
			SpawnSoloRibbon(genre, baseScrollSpeed, clampedBpm);
		}
		return true;
	}

	void SpecialSystem::EmitSubShockwave(float x, float y, VfxRenderer& vfx) noexcept {
		if (!TriggersSubShockwave()) {
			return;
		}
		SpawnShockwaveInternal(x, y, 4.15f, 0.42f, 0xC058FFFFu, true, true);
		vfx.SpawnShockwave(x, y, 0x38E8FFFFu);
		vfx.Particles().SpawnBurst(x, y, 24, 2.5f, 11.0f, 0.40f, 0xC058FFFFu, 2, 2.8f);
	}

	void SpecialSystem::SpawnSoloRibbon(music::GenreId genre, float baseScrollSpeed, double bpm) noexcept {
		const music::GenrePack& pack = music::GetGenrePack(genre);
		const music::Key useKey = hasMusicContext_ ? key_ : pack.defaultKey;
		const music::ChordProgression& useProg = hasMusicContext_
			? prog_
			: pack.Section(music::SongSection::MainGroove).progression;

		const music::SoloPhrase phrase = music::TheoryComposer::GenerateSoloPhrase(genre, useKey, useProg, ++rngState_);
		const float beatSec = static_cast<float>(60.0 / std::clamp(bpm, 40.0, 240.0));
		const float distPerBeat = std::max(0.85f, baseScrollSpeed * beatSec * 0.85f);
		const float maxX = kArenaHalfW - 1.45f;

		float prevX = 0.0f;
		float prevBeat = 0.0f;
		int phraseDir = 1;
		uint8_t minMidi = 127u;
		uint8_t maxMidi = 0u;
		for (uint8_t i = 0u; i < phrase.count; ++i) {
			minMidi = std::min(minMidi, phrase.notes[i].midiNote);
			maxMidi = std::max(maxMidi, phrase.notes[i].midiNote);
		}
		const float midiSpan = std::max(6.0f, static_cast<float>(maxMidi - minMidi));

		for (uint8_t i = 0u; i < phrase.count && i < static_cast<uint8_t>(soloOrbs_.size()); ++i) {
			const music::SoloNoteEvent& ev = phrase.notes[i];
			SoloRibbonOrb& orb = soloOrbs_[static_cast<size_t>(i)];

			if (i > 0u && (ev.beatOffset - prevBeat) >= 1.35f) {
				phraseDir = -phraseDir; // Sweep cleanly to opposite corridor side across breathing rests
			}
			const float pitchNorm = (static_cast<float>(ev.midiNote - minMidi) / midiSpan) * 2.0f - 1.0f;
			const float zigzag = std::sin(static_cast<float>(i) * 1.15f) * 0.52f;
			float targetX = std::clamp((pitchNorm * 0.65f + zigzag * 0.55f) * static_cast<float>(phraseDir) * maxX, -maxX, maxX);
			if (ev.isSustainedClimax) {
				targetX = std::clamp(targetX * 0.65f, -maxX * 0.72f, maxX * 0.72f);
			}
			if (i > 0u && (ev.beatOffset - prevBeat) < 1.0f) {
				const float maxStep = 1.65f;
				targetX = std::clamp(targetX, prevX - maxStep, prevX + maxStep);
			}

			orb.x = std::clamp(targetX, -maxX, maxX);
			orb.y = kArenaHalfH + 0.55f + ev.beatOffset * distPerBeat;
			orb.spin = static_cast<float>(i) * 0.35f;
			orb.beatOffset = ev.beatOffset;
			orb.durationBeats = ev.durationBeats;
			orb.noteIndex = i;
			orb.midiNote = ev.midiNote;
			orb.isSustainedClimax = ev.isSustainedClimax;
			orb.accent = ev.accent;
			orb.hit = false;
			orb.missed = false;
			orb.active = true;

			prevX = orb.x;
			prevBeat = ev.beatOffset;
		}
	}

	void SpecialSystem::SpawnShockwaveInternal(float x,
											   float y,
											   float maxRadius,
											   float lifetime,
											   uint32_t color,
											   bool clearShards,
											   bool clearEnemyBolts) noexcept {
		SpecialShockwave* slot = &shockwaves_[0];
		for (SpecialShockwave& sw : shockwaves_) {
			if (!sw.active) {
				slot = &sw;
				break;
			}
		}
		slot->x = x;
		slot->y = y;
		slot->radius = 0.45f;
		slot->maxRadius = maxRadius;
		slot->age = 0.0f;
		slot->lifetime = std::max(0.10f, lifetime);
		slot->color = color;
		slot->clearShards = clearShards;
		slot->clearEnemyBolts = clearEnemyBolts;
		slot->active = true;
	}

	void SpecialSystem::Update(float dt,
							   float baseScrollSpeed,
							   double bpm,
							   float playerX,
							   float playerY,
							   bool isFreeFlight,
							   bool inBreakdown,
							   const audio::AudioTelemetry& telemetry,
							   audio::AudioEngine& audio,
							   VfxRenderer& vfx,
							   SpecialFrameEvents& outEvents) noexcept {
		const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
		if (clampedDt <= 0.0f) {
			return;
		}

		// Smooth blend for MelodicHouse VELVET BRIDGE scroll slowdown
		const float targetVelvet = (active_ && activeGenre_ == music::GenreId::MelodicHouse) ? 1.0f : 0.0f;
		velvetBlend_ += (targetVelvet - velvetBlend_) * std::min(1.0f, clampedDt * 5.5f);

		const float effectiveScroll = baseScrollSpeed * ScrollSpeedMultiplier();

		// 1. Update collectible SpecialCore pickups
		for (SpecialCorePickup& c : cores_) {
			if (!c.active) {
				continue;
			}
			c.x += c.vx * clampedDt;
			c.y -= effectiveScroll * 0.72f * clampedDt;
			c.spin += 3.1f * clampedDt;
			if (c.x < -kArenaHalfW + 0.9f || c.x > kArenaHalfW - 0.9f) {
				c.vx = -c.vx;
				c.x = std::clamp(c.x, -kArenaHalfW + 0.9f, kArenaHalfW - 0.9f);
			}
			if (c.y < kCoreDespawnY) {
				c.active = false;
				continue;
			}
			const float dx = playerX - c.x;
			const float dy = playerY - c.y;
			if (dx * dx + dy * dy <= kCoreCollectRadius * kCoreCollectRadius) {
				c.active = false;
				AddCharge(kCorePickupCharge, isFreeFlight && !inBreakdown);
				outEvents.scoreAwarded += 60;
				outEvents.comboAwarded += 2;
				outEvents.progressPoints += 2;
				outEvents.breakdownCharge += 10.0f;
				vfx.Particles().SpawnBurst(c.x, c.y, 44, 2.5f, 11.5f, 0.54f, 0xFFD850FFu, 2, 2.8f);
				vfx.SpawnShockwave(c.x, c.y, 0x48F8FFFFu);
				vfx.TriggerRailFlash(0xFFD850FFu, 0.75f);
				audio.TriggerQuantizedNote(audio::AudioEngine::kLeadChannel, 74u, 110u, 2u, music::GridDivision::Sixteenth);
			}
		}

		// 2. Update expanding SpecialShockwaves
		for (SpecialShockwave& sw : shockwaves_) {
			if (!sw.active) {
				continue;
			}
			sw.age += clampedDt;
			const float frac = std::clamp(sw.age / sw.lifetime, 0.0f, 1.0f);
			sw.radius = 0.45f + (sw.maxRadius - 0.45f) * frac;
			if (sw.age >= sw.lifetime) {
				sw.active = false;
			}
		}

		// 3. Active Genre Special timer, bar-aligned deactivation, and Solo Note Ribbon
		if (!active_) {
			return;
		}
		if (!isFreeFlight || inBreakdown) {
			Cancel(audio);
			return;
		}

		activeTimer_ += clampedDt;
		const double clampedBpm = std::clamp(bpm, 40.0, 240.0);
		if (audio.IsAudioReady()) {
			if (!hasTelemetryBarBaseline_) {
				lastTelemetryBar_ = telemetry.bar;
				hasTelemetryBarBaseline_ = true;
			} else if (telemetry.bar > lastTelemetryBar_) {
				const uint32_t delta = telemetry.bar - lastTelemetryBar_;
				lastTelemetryBar_ = telemetry.bar;
				elapsedBars_ = static_cast<uint8_t>(std::min<uint32_t>(255u, static_cast<uint32_t>(elapsedBars_) + delta));
				fallbackBarAccum_ = 0.0;
			} else {
				fallbackBarAccum_ += static_cast<double>(clampedDt) * (clampedBpm / 240.0);
				while (fallbackBarAccum_ >= 1.0) {
					fallbackBarAccum_ -= 1.0;
					if (elapsedBars_ < 255u) {
						++elapsedBars_;
					}
				}
			}
		} else {
			fallbackBarAccum_ += static_cast<double>(clampedDt) * (clampedBpm / 240.0);
			while (fallbackBarAccum_ >= 1.0) {
				fallbackBarAccum_ -= 1.0;
				if (elapsedBars_ < 255u) {
					++elapsedBars_;
				}
			}
		}

		// Solo Note Ribbon update (GrooveMetal / SymphonicMetal)
		const bool isSymphonic = (activeGenre_ == music::GenreId::SymphonicMetal);
		const uint32_t ribbonCol = SpecialColor(activeGenre_);
		for (SoloRibbonOrb& orb : soloOrbs_) {
			if (!orb.active) {
				continue;
			}
			orb.y -= effectiveScroll * clampedDt;
			orb.spin += 4.2f * clampedDt;

			if (!orb.hit && !orb.missed) {
				const float dx = playerX - orb.x;
				const float dy = playerY - orb.y;
				if (dx * dx + dy * dy <= kSoloOrbCollectRadius * kSoloOrbCollectRadius) {
					orb.hit = true;
					orb.active = false;
					++soloNotesHit_;
					++soloStreak_;
					audio.TriggerSoloRibbonNote(orb.noteIndex, true, orb.midiNote, orb.isSustainedClimax);

					outEvents.scoreAwarded += (orb.isSustainedClimax ? 100 : 40) + std::min(12, soloStreak_) * 15;
					outEvents.comboAwarded += orb.isSustainedClimax ? 2 : 1;
					outEvents.progressPoints += orb.isSustainedClimax ? 2 : 1;
					outEvents.breakdownCharge += orb.isSustainedClimax ? 12.0f : 6.0f;

					if (orb.isSustainedClimax) {
						vfx.Particles().SpawnBurst(orb.x, orb.y, 48, 3.0f, 13.5f, 0.58f, 0xFFD850FFu, 2, 2.6f);
						vfx.Particles().SpawnBurst(orb.x, orb.y, 28, 2.5f, 10.5f, 0.48f, 0xFFFFFFFFu, 2, 2.8f);
						vfx.SpawnShockwave(orb.x, orb.y, 0xFFD850FFu);
						vfx.TriggerRailFlash(0xFFF4B0FFu, 0.90f);
					} else {
						vfx.Particles().SpawnBurst(orb.x, orb.y, 26, 2.2f, 9.5f, 0.40f, ribbonCol, 2, 3.0f);
						vfx.TriggerRailFlash(ribbonCol, 0.55f);
					}

					if (isSymphonic && (soloStreak_ % 4) == 0) {
						SpawnShockwaveInternal(playerX, playerY, 5.40f, 0.55f, 0xFFD850FFu, true, true);
						vfx.SpawnShockwave(playerX, playerY, 0xFFD850FFu);
						vfx.TriggerRailFlash(0xFFD850FFu, 0.95f);
						vfx.TriggerWingFlashWave(0xFFD850FFu);
						outEvents.scoreAwarded += 150;
						outEvents.orchestralShockwaveFired = true;
					}
					continue;
				}
			}

			if (!orb.hit && !orb.missed && orb.y < (playerY - 1.35f)) {
				orb.missed = true;
				++soloNotesMissed_;
				soloStreak_ = 0;
				audio.TriggerSoloRibbonNote(orb.noteIndex, false);
				vfx.Particles().SpawnBurst(orb.x, orb.y, 10, 1.5f, 5.0f, 0.28f, 0xFF3448FFu, 1, 3.6f);
			}

			if (orb.y < kCoreDespawnY) {
				orb.active = false;
			}
		}

		if (elapsedBars_ >= kSpecialDurationBars) {
			active_ = false;
			audio.SetGenreSpecialActive(false, activeGenre_);
			soloOrbs_.fill(SoloRibbonOrb{});
			outEvents.triggerSpecialEndedBanner = true;
			vfx.TriggerRailFlash(SpecialColor(activeGenre_), 0.85f);
		}
	}

	void SpecialSystem::Render(Framebuffer& fb,
							   VfxRenderer& vfx,
							   const audio::AudioTelemetry& telemetry,
							   float elapsedSeconds) const noexcept {
		const float beatDecay = std::pow(1.0f - std::clamp(telemetry.beatPhase, 0.0f, 1.0f), 3.0f);
		const LaneRect lane = vfx.CurrentLaneRect();

		// 1. SpecialCore Pickups (distinct pulsing star-hexagon silhouette + CORE tag)
		for (const SpecialCorePickup& c : cores_) {
			if (!c.active) {
				continue;
			}
			const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 9.0f);
			const float scale = 1.28f + 0.18f * pulse + beatDecay * 0.22f;
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ c.x, c.y, 0.0f }),
				math::RotateZ(c.spin),
				math::RotateY(c.spin * 0.65f),
				math::Scale(math::Vec3f{ scale, scale, scale }));
			const uint32_t starCol = LerpColor(0xFFD850FFu, 0x48F8FFFFu, pulse);
			vfx.DrawWireframe(fb, vfx.HyperStarWire(), model, starCol, true);

			math::Vec3f scr{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ c.x, c.y, 0.0f }, scr)) {
				const float hexR = 17.0f + 4.0f * pulse + beatDecay * 4.0f;
				for (int i = 0; i < 6; ++i) {
					const float a0 = c.spin * 0.6f + static_cast<float>(i) * (kTwoPi / 6.0f);
					const float a1 = c.spin * 0.6f + static_cast<float>(i + 1) * (kTwoPi / 6.0f);
					DrawLineClippedRect(fb,
										scr.x + std::cos(a0) * hexR,
										scr.y + std::sin(a0) * hexR,
										scr.x + std::cos(a1) * hexR,
										scr.y + std::sin(a1) * hexR,
										lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
										0xFFFFFFFFu,
										true);
				}
				const char* tag = "SPEC";
				const int tw = MeasurePixelTextWidth(tag, 1);
				DrawHudTextShadowed(fb, static_cast<int>(scr.x) - tw / 2, static_cast<int>(scr.y - hexR - 11.0f), tag, 1, 0xFFD850FFu, true);
			}
		}

		// 2. Solo Note Ribbon guideline & orbs (Guitar Hero–style stream with phrase breathing gaps)
		const uint32_t ribbonCol = SpecialColor(activeGenre_);
		for (size_t i = 0; i + 1 < soloOrbs_.size(); ++i) {
			const SoloRibbonOrb& a = soloOrbs_[i];
			const SoloRibbonOrb& b = soloOrbs_[i + 1];
			if (!a.active || !b.active || a.missed || b.missed) {
				continue;
			}
			// Leave open space across deliberate >= 1.35-beat breathing rests
			if ((b.beatOffset - a.beatOffset) >= 1.35f) {
				continue;
			}
			if ((a.y < -kArenaHalfH - 1.0f && b.y < -kArenaHalfH - 1.0f) ||
				(a.y > kArenaHalfH + 1.0f && b.y > kArenaHalfH + 1.0f)) {
				continue;
			}
			math::Vec3f sa{}, sb{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ a.x, a.y, 0.0f }, sa) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ b.x, b.y, 0.0f }, sb)) {
				const uint32_t guideCol = LerpColor(ribbonCol, 0xFFFFFFFFu, 0.25f + 0.30f * beatDecay);
				DrawLineClippedRect(fb, sa.x, sa.y, sb.x, sb.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, guideCol, true);
				DrawLineClippedRect(fb, sa.x - 2.0f, sa.y, sb.x - 2.0f, sb.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(guideCol, 0.45f), true);
				DrawLineClippedRect(fb, sa.x + 2.0f, sa.y, sb.x + 2.0f, sb.y, lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2, ScaleColor(guideCol, 0.45f), true);
			}
		}

		for (const SoloRibbonOrb& orb : soloOrbs_) {
			if (!orb.active || orb.y > kArenaHalfH + 1.2f || orb.y < -kArenaHalfH - 1.2f) {
				continue;
			}
			if (orb.isSustainedClimax && !orb.missed) {
				// Larger glowing gold/white starburst orb for sustained bend + vibrato climax notes
				const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 12.0f);
				const float s = 1.62f + 0.24f * pulse + beatDecay * 0.28f;
				const uint32_t climaxCol = LerpColor(0xFFD850FFu, 0xFFFFFFFFu, 0.35f + 0.55f * pulse);
				const math::Mat4f model = mul(
					math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
					math::RotateZ(orb.spin * 1.4f),
					math::RotateY(orb.spin * 0.6f),
					math::Scale(math::Vec3f{ s, s, s }));
				vfx.DrawWireframe(fb, vfx.HyperStarWire(), model, climaxCol, true);

				math::Vec3f scr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ orb.x, orb.y, 0.0f }, scr)) {
					const float haloR = 20.0f + 4.0f * pulse + beatDecay * 5.0f;
					DrawCircle2D(fb, scr.x, scr.y, haloR, 18, 0xFFD850FFu, true);
					DrawCircle2D(fb, scr.x, scr.y, haloR * 0.66f, 14, 0xFFFFFFFFu, true);
					for (int r = 0; r < 8; ++r) {
						const float a = orb.spin + static_cast<float>(r) * (kPi * 0.25f);
						DrawLineClippedRect(fb,
											scr.x + std::cos(a) * (haloR * 0.52f),
											scr.y + std::sin(a) * (haloR * 0.52f),
											scr.x + std::cos(a) * (haloR + 6.0f),
											scr.y + std::sin(a) * (haloR + 6.0f),
											lane.left + 2, lane.top + 2, lane.right - 2, lane.bottom - 2,
											0xFFFFFFFFu,
											true);
					}
				}
				continue;
			}

			const uint32_t orbCol = orb.missed
				? 0x552233FFu
				: LerpColor(ribbonCol, 0xFFFFFFFFu, 0.40f + 0.45f * beatDecay);
			const float s = orb.missed ? 0.72f : (1.18f + beatDecay * 0.26f);
			const math::Mat4f model = mul(
				math::Translate(math::Vec3f{ orb.x, orb.y, 0.0f }),
				math::RotateZ(orb.spin),
				math::Scale(math::Vec3f{ s, s, s }));
			vfx.DrawWireframe(fb, vfx.DiamondWire(), model, orbCol, !orb.missed);

			if (!orb.missed) {
				math::Vec3f scr{};
				if (vfx.Camera().WorldToScreen(math::Vec3f{ orb.x, orb.y, 0.0f }, scr)) {
					DrawCircle2D(fb, scr.x, scr.y, 13.0f + beatDecay * 4.0f, 14, orbCol, true);
					DrawDiamond2D(fb, static_cast<int>(scr.x), static_cast<int>(scr.y), 5, 0xFFFFFFFFu, true);
				}
			}
		}

		// 3. Expanding Special Shockwaves (Orchestral Shockwave / Riddim Sub-Shockwave)
		for (const SpecialShockwave& sw : shockwaves_) {
			if (!sw.active) {
				continue;
			}
			const float rem = 1.0f - std::clamp(sw.age / sw.lifetime, 0.0f, 1.0f);
			math::Vec3f scr{}, edge{};
			if (vfx.Camera().WorldToScreen(math::Vec3f{ sw.x, sw.y, 0.0f }, scr) &&
				vfx.Camera().WorldToScreen(math::Vec3f{ sw.x + sw.radius, sw.y, 0.0f }, edge)) {
				const float rPx = std::max(8.0f, std::abs(edge.x - scr.x));
				const uint32_t col = ScaleColor(sw.color, rem);
				DrawCircle2D(fb, scr.x, scr.y, rPx, 28, col, true);
				DrawCircle2D(fb, scr.x, scr.y, rPx * 0.90f, 24, ScaleColor(0xFFFFFFFFu, rem * 0.75f), true);
			}
		}
	}

	void SpecialSystem::RenderPlayerReadyAura(Framebuffer& fb,
											  const VfxRenderer& vfx,
											  float playerX,
											  float playerY,
											  music::GenreId genre,
											  float elapsedSeconds) const noexcept {
		if (!IsReady() && !active_) {
			return;
		}
		math::Vec3f scr{};
		if (!vfx.Camera().WorldToScreen(math::Vec3f{ playerX, playerY, 0.0f }, scr)) {
			return;
		}
		const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 10.0f);
		const uint32_t col = LerpColor(SpecialColor(active_ ? activeGenre_ : genre), 0xFFFFFFFFu, 0.35f + 0.45f * pulse);
		const float pipR = active_ ? (28.0f + pulse * 5.0f) : (25.0f + pulse * 4.0f);
		DrawCircle2D(fb, scr.x, scr.y, pipR, 20, ScaleColor(col, active_ ? 0.85f : 0.65f), true);
		for (int k = 0; k < 4; ++k) {
			const float a = elapsedSeconds * (active_ ? 3.2f : 1.6f) + static_cast<float>(k) * (kPi * 0.5f);
			DrawDiamond2D(fb,
						  static_cast<int>(scr.x + std::cos(a) * (pipR + 4.0f)),
						  static_cast<int>(scr.y + std::sin(a) * (pipR + 4.0f)),
						  3,
						  col,
						  true);
		}
	}

	void SpecialSystem::RenderHud(Framebuffer& fb,
								  const VfxRenderer& vfx,
								  music::GenreId genre,
								  float elapsedSeconds,
								  int x,
								  int y) const noexcept {
		(void)vfx;
		const music::GenreId showGenre = active_ ? activeGenre_ : genre;
		const char* sName = SpecialName(showGenre);
		const uint32_t baseCol = SpecialColor(showGenre);
		const float pulse = 0.5f + 0.5f * std::sin(elapsedSeconds * 11.0f);

		std::array<char, 48> label{};
		float barFrac = ChargeNorm();
		uint32_t barCol = baseCol;

		if (active_) {
			barFrac = DurationRemainingNorm();
			barCol = LerpColor(baseCol, 0xFFFFFFFFu, 0.35f + 0.45f * pulse);
			if ((showGenre == music::GenreId::GrooveMetal || showGenre == music::GenreId::SymphonicMetal) && soloStreak_ > 0) {
				std::snprintf(label.data(), label.size(), "%s X%d", sName, soloStreak_);
			} else {
				std::snprintf(label.data(), label.size(), "%s", sName);
			}
		} else if (IsReady()) {
			barFrac = 1.0f;
			barCol = LerpColor(baseCol, 0xFFFFFFFFu, 0.35f + 0.55f * pulse);
			std::snprintf(label.data(), label.size(), "%s READY [E / TRIANGLE]", sName);
		} else {
			const int pct = static_cast<int>(std::clamp(charge_, 0.0f, kMaxCharge));
			std::snprintf(label.data(), label.size(), "%s %d%%", sName, pct);
		}

		DrawHudTextShadowed(fb, x, y, label.data(), 1, barCol, active_ || IsReady());

		const int barY = y + 10;
		const int barW = 136;
		const int barH = 6;
		DrawRectOutline2D(fb, x, barY, barW, barH, (active_ || IsReady()) ? barCol : 0x425670FFu);
		const int innerW = static_cast<int>(static_cast<float>(barW - 2) * std::clamp(barFrac, 0.0f, 1.0f));
		if (innerW > 0) {
			FillRect2D(fb, x + 1, barY + 1, innerW, barH - 2, barCol);
		}
	}

	float SpecialSystem::ChargeNorm() const noexcept {
		return std::clamp(charge_ / kMaxCharge, 0.0f, 1.0f);
	}

	float SpecialSystem::DurationRemainingNorm() const noexcept {
		if (!active_) {
			return 0.0f;
		}
		if (totalDurationEst_ > 0.05f) {
			const float timeRem = std::clamp(1.0f - (activeTimer_ / totalDurationEst_), 0.0f, 1.0f);
			const float barRem = std::clamp(1.0f - static_cast<float>(elapsedBars_) / static_cast<float>(kSpecialDurationBars), 0.0f, 1.0f);
			return std::min(timeRem, barRem + (1.0f / static_cast<float>(kSpecialDurationBars)));
		}
		return std::clamp(1.0f - static_cast<float>(elapsedBars_) / static_cast<float>(kSpecialDurationBars), 0.0f, 1.0f);
	}

	int SpecialSystem::ActiveSoloOrbCount() const noexcept {
		int count = 0;
		for (const SoloRibbonOrb& orb : soloOrbs_) {
			if (orb.active) {
				++count;
			}
		}
		return count;
	}

	int SpecialSystem::ActiveSpecialCoreCount() const noexcept {
		int count = 0;
		for (const SpecialCorePickup& c : cores_) {
			if (c.active) {
				++count;
			}
		}
		return count;
	}

	int SpecialSystem::ActiveShockwaveCount() const noexcept {
		int count = 0;
		for (const SpecialShockwave& sw : shockwaves_) {
			if (sw.active) {
				++count;
			}
		}
		return count;
	}

	float SpecialSystem::ScrollSpeedMultiplier() const noexcept {
		return 1.0f - 0.45f * std::clamp(velvetBlend_, 0.0f, 1.0f);
	}

	float SpecialSystem::EnemySpeedMultiplier() const noexcept {
		return (active_ && activeGenre_ == music::GenreId::DarkTechno) ? 0.65f : 1.0f;
	}

	bool SpecialSystem::GrantsPiercingOverclock() const noexcept {
		return active_ && activeGenre_ == music::GenreId::DarkTechno;
	}

	bool SpecialSystem::TriggersSubShockwave() const noexcept {
		return active_ && activeGenre_ == music::GenreId::Dubstep;
	}

	bool SpecialSystem::PauseHazardSpawns() const noexcept {
		return active_ && (activeGenre_ == music::GenreId::MelodicHouse ||
						   activeGenre_ == music::GenreId::GrooveMetal ||
						   activeGenre_ == music::GenreId::SymphonicMetal);
	}

	bool SpecialSystem::PauseNormalCombatClutter() const noexcept {
		return active_ && (activeGenre_ == music::GenreId::GrooveMetal ||
						   activeGenre_ == music::GenreId::SymphonicMetal);
	}

} // namespace game
