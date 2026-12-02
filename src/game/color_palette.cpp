#include "game/color_palette.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace game {

	namespace {

		constexpr float kPi = std::numbers::pi_v<float>;
		constexpr float kTwoPi = 2.0f * kPi;

		constexpr std::array<ColorPalette, kColorPaletteCount> kCuratedPalettes = { {
			// 0: CyberNeon (electric cyan / hot magenta / deep indigo)
			{
				"CYBER NEON",
				0x24F0FFFFu,
				0xFF34C8FFu,
				0x161252FFu,
				0x1ED8FFFFu,
				0xFF4CD8FFu,
				0x0A0E26FFu,
				0xE8FFFFFFu
			},
			// 1: MoltenObsidian (obsidian crimson / burning amber / white-gold)
			{
				"MOLTEN OBSIDIAN",
				0xFF2E3CFFu,
				0xFF9E1EFFu,
				0x320810FFu,
				0xFF6A1CFFu,
				0xFFF0A8FFu,
				0x1A060AFFu,
				0xFFF8D0FFu
			},
			// 2: AcidEmerald (toxic lime / electric teal / dark violet)
			{
				"ACID EMERALD",
				0x64FF2EFFu,
				0x18E8C4FFu,
				0x1E0D40FFu,
				0x14D8A8FFu,
				0x9AFF48FFu,
				0x090C1CFFu,
				0xE4FFCCFFu
			},
			// 3: AstralUltraviolet (royal violet / lavender / ice blue)
			{
				"ASTRAL UV",
				0x9E42FFFFu,
				0x68DCFFFFu,
				0x1C0C4EFFu,
				0xC478FFFFu,
				0xA8F0FFFFu,
				0x0E0822FFu,
				0xF0E4FFFFu
			},
			// 4: BloodMoonMetal (scarlet / gunmetal silver / ember orange)
			{
				"BLOOD MOON",
				0xE81C30FFu,
				0x9EAAB8FFu,
				0x2E060CFFu,
				0xFF5A24FFu,
				0xDCE6F0FFu,
				0x140609FFu,
				0xFFC8A0FFu
			},
			// 5: GlacialGold (arctic cobalt / crisp cyan / warm champagne gold)
			{
				"GLACIAL GOLD",
				0x2C78FFFFu,
				0xF4D078FFu,
				0x0C1C4EFFu,
				0x44E4FFFFu,
				0xFFE6A4FFu,
				0x071022FFu,
				0xFFF6DCFFu
			},
			// 6: SynthwaveSunset (coral pink / sunset orange / midnight purple)
			{
				"SYNTHWAVE",
				0xFF4A8CFFu,
				0xFF8C32FFu,
				0x240A44FFu,
				0xFF5688FFu,
				0xFFB448FFu,
				0x140724FFu,
				0xFFE4D8FFu
			},
			// 7: SymphonicCrimson (ivory white / imperial gold / deep crimson)
			{
				"SYMPHONIC",
				0xFFD452FFu,
				0xC81C38FFu,
				0x340814FFu,
				0xF0B838FFu,
				0xFFF6E8FFu,
				0x18060CFFu,
				0xFFFBF0FFu
			}
		} };

		float SafeUnitT(float t) noexcept {
			if (!std::isfinite(t)) {
				return 0.0f;
			}
			return std::clamp(t, 0.0f, 1.0f);
		}

		uint8_t ClampChannel(float v) noexcept {
			if (!std::isfinite(v) || v <= 0.0f) {
				return 0u;
			}
			if (v >= 255.0f) {
				return 255u;
			}
			return static_cast<uint8_t>(std::lround(v));
		}

		uint32_t PackColor(uint8_t r, uint8_t g, uint8_t b) noexcept {
			return (static_cast<uint32_t>(r) << 24) |
				   (static_cast<uint32_t>(g) << 16) |
				   (static_cast<uint32_t>(b) << 8) |
				   0xFFu;
		}

		uint32_t BoostBrightness(uint32_t c, float mul, float addWhite) noexcept {
			const float m = std::max(0.0f, std::isfinite(mul) ? mul : 1.0f);
			const float w = std::max(0.0f, std::isfinite(addWhite) ? addWhite : 0.0f);
			const float r = static_cast<float>((c >> 24) & 0xFFu) * m + w;
			const float g = static_cast<float>((c >> 16) & 0xFFu) * m + w;
			const float b = static_cast<float>((c >> 8) & 0xFFu) * m + w;
			return PackColor(ClampChannel(r), ClampChannel(g), ClampChannel(b));
		}

		uint32_t NextRng(uint32_t& state) noexcept {
			if (state == 0u) {
				state = 0x9E3779B9u;
			}
			uint32_t x = state;
			x ^= x << 13;
			x ^= x >> 17;
			x ^= x << 5;
			state = x;
			return x;
		}

	} // namespace

	const ColorPalette& GetColorPalette(PaletteId id) noexcept {
		const size_t idx = static_cast<size_t>(id) % kColorPaletteCount;
		return kCuratedPalettes[idx];
	}

	PaletteId PaletteFromIndex(size_t index) noexcept {
		return static_cast<PaletteId>(index % kColorPaletteCount);
	}

	const char* PaletteName(PaletteId id) noexcept {
		return GetColorPalette(id).name;
	}

	PaletteId DefaultPaletteForGenre(music::GenreId genre) noexcept {
		switch (genre) {
		case music::GenreId::DarkTechno:     return PaletteId::CyberNeon;
		case music::GenreId::MelodicHouse:   return PaletteId::GlacialGold;
		case music::GenreId::Dubstep:        return PaletteId::AcidEmerald;
		case music::GenreId::GrooveMetal:    return PaletteId::BloodMoonMetal;
		case music::GenreId::SymphonicMetal: return PaletteId::SymphonicCrimson;
		default:                             return PaletteId::CyberNeon;
		}
	}

	uint32_t LerpRgbaClamped(uint32_t c0, uint32_t c1, float t) noexcept {
		const float k = SafeUnitT(t);
		const auto lerpChan = [k](uint8_t a, uint8_t b) noexcept -> uint8_t {
			const float fa = static_cast<float>(a);
			const float fb = static_cast<float>(b);
			return ClampChannel(fa + (fb - fa) * k);
		};
		const uint8_t r = lerpChan(static_cast<uint8_t>((c0 >> 24) & 0xFFu), static_cast<uint8_t>((c1 >> 24) & 0xFFu));
		const uint8_t g = lerpChan(static_cast<uint8_t>((c0 >> 16) & 0xFFu), static_cast<uint8_t>((c1 >> 16) & 0xFFu));
		const uint8_t b = lerpChan(static_cast<uint8_t>((c0 >> 8) & 0xFFu), static_cast<uint8_t>((c1 >> 8) & 0xFFu));
		return PackColor(r, g, b);
	}

	ColorPalette LerpColorPalette(const ColorPalette& a, const ColorPalette& b, float t) noexcept {
		const float k = SafeUnitT(t);
		ColorPalette out{};
		out.name = (k < 0.5f) ? a.name : b.name;
		out.primaryRail = LerpRgbaClamped(a.primaryRail, b.primaryRail, k);
		out.secondaryGlow = LerpRgbaClamped(a.secondaryGlow, b.secondaryGlow, k);
		out.wingLow = LerpRgbaClamped(a.wingLow, b.wingLow, k);
		out.wingMid = LerpRgbaClamped(a.wingMid, b.wingMid, k);
		out.wingHigh = LerpRgbaClamped(a.wingHigh, b.wingHigh, k);
		out.bgPulseTint = LerpRgbaClamped(a.bgPulseTint, b.bgPulseTint, k);
		out.accentFlash = LerpRgbaClamped(a.accentFlash, b.accentFlash, k);
		return out;
	}

	ColorPalette ApplyBreakdownOverdrive(const ColorPalette& base,
										 uint8_t breakdownPhase,
										 float breakdownProgress,
										 float cycleTime) noexcept {
		if (breakdownPhase == 0u) {
			return base;
		}
		const float prog = SafeUnitT(breakdownProgress);
		ColorPalette out = base;

		if (breakdownPhase == 1u) {
			// BreakdownTension: intensify electric gold/hot contrast while preserving palette identity
			const float charge = 0.25f + 0.50f * prog;
			out.primaryRail = LerpRgbaClamped(BoostBrightness(base.primaryRail, 1.12f, 10.0f), 0xFFE068FFu, charge * 0.45f);
			out.secondaryGlow = LerpRgbaClamped(BoostBrightness(base.secondaryGlow, 1.15f, 8.0f), 0xFF58D8FFu, charge * 0.35f);
			out.wingLow = BoostBrightness(base.wingLow, 1.18f, 6.0f);
			out.wingMid = LerpRgbaClamped(BoostBrightness(base.wingMid, 1.18f, 12.0f), base.accentFlash, charge * 0.30f);
			out.wingHigh = LerpRgbaClamped(BoostBrightness(base.wingHigh, 1.22f, 16.0f), 0xFFF8D8FFu, charge * 0.40f);
			out.bgPulseTint = BoostBrightness(base.bgPulseTint, 1.35f, 4.0f);
			out.accentFlash = LerpRgbaClamped(base.accentFlash, 0xFFF8DCFFu, charge * 0.55f);
			return out;
		}

		// BreakdownDrop (phase == 2): strobe-safe 0.65 Hz high-contrast overdrive shimmer
		const float phase = (std::isfinite(cycleTime) ? cycleTime : 0.0f) * 0.65f * kTwoPi;
		const float swing = 0.5f + 0.5f * std::sin(phase);
		const uint32_t swappedRail = LerpRgbaClamped(base.primaryRail, base.secondaryGlow, swing * 0.55f);
		const uint32_t swappedGlow = LerpRgbaClamped(base.secondaryGlow, base.wingHigh, (1.0f - swing) * 0.55f);

		out.primaryRail = LerpRgbaClamped(BoostBrightness(swappedRail, 1.24f, 24.0f), base.accentFlash, 0.22f);
		out.secondaryGlow = BoostBrightness(swappedGlow, 1.22f, 18.0f);
		out.wingLow = BoostBrightness(base.wingLow, 1.28f, 12.0f);
		out.wingMid = BoostBrightness(LerpRgbaClamped(base.wingMid, base.secondaryGlow, 0.32f * swing), 1.26f, 20.0f);
		out.wingHigh = LerpRgbaClamped(BoostBrightness(base.wingHigh, 1.30f, 28.0f), 0xFFFFFFFFu, 0.25f);
		out.bgPulseTint = BoostBrightness(base.bgPulseTint, 1.55f, 8.0f);
		out.accentFlash = 0xFFFFFFFFu;
		return out;
	}

	void PaletteController::Reset(PaletteId initial) noexcept {
		targetId_ = PaletteFromIndex(static_cast<size_t>(initial));
		fromPalette_ = GetColorPalette(targetId_);
		toPalette_ = fromPalette_;
		transitioning_ = false;
		elapsed_ = 0.0f;
		duration_ = kDefaultTransitionSec;
	}

	void PaletteController::TransitionTo(PaletteId target, float durationSec) noexcept {
		const PaletteId normalized = PaletteFromIndex(static_cast<size_t>(target));
		if (normalized == targetId_ && !transitioning_) {
			return;
		}
		fromPalette_ = CurrentPalette();
		targetId_ = normalized;
		toPalette_ = GetColorPalette(normalized);
		duration_ = std::max(0.05f, std::isfinite(durationSec) ? durationSec : kDefaultTransitionSec);
		elapsed_ = 0.0f;
		transitioning_ = true;
	}

	void PaletteController::CycleNext(float durationSec) noexcept {
		const size_t nextIdx = (static_cast<size_t>(targetId_) + 1u) % kColorPaletteCount;
		TransitionTo(PaletteFromIndex(nextIdx), durationSec);
	}

	void PaletteController::AdvanceDistinct(uint32_t& rngState, float durationSec) noexcept {
		const size_t currentIdx = static_cast<size_t>(targetId_);
		const size_t offset = 1u + static_cast<size_t>(NextRng(rngState) % static_cast<uint32_t>(kColorPaletteCount - 1u));
		TransitionTo(PaletteFromIndex((currentIdx + offset) % kColorPaletteCount), durationSec);
	}

	void PaletteController::Update(float dt) noexcept {
		if (!transitioning_) {
			return;
		}
		const float clampedDt = std::clamp(dt, 0.0f, 0.1f);
		elapsed_ += clampedDt;
		if (elapsed_ >= duration_) {
			elapsed_ = duration_;
			transitioning_ = false;
			fromPalette_ = toPalette_;
		}
	}

	ColorPalette PaletteController::CurrentPalette() const noexcept {
		if (!transitioning_ || duration_ <= 0.0f) {
			return toPalette_;
		}
		const float rawT = SafeUnitT(elapsed_ / duration_);
		const float smoothT = rawT * rawT * (3.0f - 2.0f * rawT);
		return LerpColorPalette(fromPalette_, toPalette_, smoothT);
	}

} // namespace game
