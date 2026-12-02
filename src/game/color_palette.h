#pragma once

#include "music_core/genre_library.h"

#include <cstddef>
#include <cstdint>

namespace game {

	enum class PaletteId : uint8_t {
		CyberNeon = 0,
		MoltenObsidian = 1,
		AcidEmerald = 2,
		AstralUltraviolet = 3,
		BloodMoonMetal = 4,
		GlacialGold = 5,
		SynthwaveSunset = 6,
		SymphonicCrimson = 7
	};

	inline constexpr size_t kColorPaletteCount = 8u;

	struct ColorPalette {
		const char* name = "CYBER NEON";
		uint32_t primaryRail = 0x24F0FFFFu;
		uint32_t secondaryGlow = 0xFF34C8FFu;
		uint32_t wingLow = 0x161252FFu;
		uint32_t wingMid = 0x1ED8FFFFu;
		uint32_t wingHigh = 0xFF4CD8FFu;
		uint32_t bgPulseTint = 0x0A0E26FFu;
		uint32_t accentFlash = 0xE8FFFFFFu;
	};

	const ColorPalette& GetColorPalette(PaletteId id) noexcept;
	PaletteId PaletteFromIndex(size_t index) noexcept;
	const char* PaletteName(PaletteId id) noexcept;
	PaletteId DefaultPaletteForGenre(music::GenreId genre) noexcept;

	// Clamps t to [0, 1] (treating NaN as 0) and clamps every RGBA output channel to [0, 255].
	uint32_t LerpRgbaClamped(uint32_t c0, uint32_t c1, float t) noexcept;
	ColorPalette LerpColorPalette(const ColorPalette& a, const ColorPalette& b, float t) noexcept;
	ColorPalette ApplyBreakdownOverdrive(const ColorPalette& base,
										 uint8_t breakdownPhase,
										 float breakdownProgress,
										 float cycleTime) noexcept;

	// Smoothly interpolates between curated color palettes over ~1.5s on evolutions or manual cycling.
	class PaletteController {
	public:
		static constexpr float kDefaultTransitionSec = 1.5f;

		void Reset(PaletteId initial = PaletteId::CyberNeon) noexcept;
		void TransitionTo(PaletteId target, float durationSec = kDefaultTransitionSec) noexcept;
		void CycleNext(float durationSec = kDefaultTransitionSec) noexcept;
		void AdvanceDistinct(uint32_t& rngState, float durationSec = kDefaultTransitionSec) noexcept;
		void Update(float dt) noexcept;

		ColorPalette CurrentPalette() const noexcept;
		PaletteId TargetId() const noexcept { return targetId_; }
		bool IsTransitioning() const noexcept { return transitioning_; }

	private:
		PaletteId targetId_ = PaletteId::CyberNeon;
		ColorPalette fromPalette_{};
		ColorPalette toPalette_{};
		bool transitioning_ = false;
		float elapsed_ = 0.0f;
		float duration_ = kDefaultTransitionSec;
	};

} // namespace game
